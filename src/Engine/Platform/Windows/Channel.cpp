#include "Engine/MCP/Channel.hpp"

#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/System.hpp"
#include "Engine/Platform/Windows/Base.hpp"
#include "Engine/Platform/Windows/Unicode.hpp"

#include <fcntl.h>
#include <io.h>
#include <sddl.h>
#include <iostream>

namespace IzEngine::MCP
{
	static constexpr DWORD PipeBuffer = 1 << 20;
	// How long a program that stops reading may hold this one.
	static constexpr DWORD SendTime = 5000;

	struct HandleCloser
	{
		using pointer = HANDLE;

		void operator()(HANDLE handle) const
		{
			if (handle && handle != INVALID_HANDLE_VALUE)
				CloseHandle(handle);
		}
	};

	using Handle = std::unique_ptr<HANDLE, HandleCloser>;

	class Lines
	{
	public:
		void Add(std::string_view text)
		{
			const std::scoped_lock lock(Guard);
			if (Skipping)
			{
				const size_t end = text.find('\n');
				if (end == std::string_view::npos)
					return;

				text.remove_prefix(end + 1);
				Skipping = false;
			}
			Rest += text;
			size_t start = 0;
			for (size_t end; (end = Rest.find('\n', start)) != std::string::npos; start = end + 1)
			{
				if (end > start)
					Whole.push_back(Rest.substr(start, end - start));
			}
			Rest.erase(0, start);
			if (Rest.size() > Channel::MaxLine)
			{
				Rest.resize(1);
				Whole.push_back(std::exchange(Rest, {}));
				Skipping = true;
			}
			Came.notify_all();
		}

		void Restart(uint64_t sender)
		{
			const std::scoped_lock lock(Guard);
			Rest.clear();
			Whole.clear();
			Skipping = false;
			Sender = sender;
		}

		std::vector<std::string> Take(std::chrono::milliseconds wait, uint64_t& sender)
		{
			std::unique_lock lock(Guard);
			Came.wait_for(lock, wait, [this] { return !Whole.empty(); });
			sender = Sender;
			return std::exchange(Whole, {});
		}

	private:
		std::mutex Guard;
		std::condition_variable Came;
		std::string Rest;
		std::vector<std::string> Whole;
		uint64_t Sender = 0;
		bool Skipping = false;
	};

	static bool WriteAll(HANDLE file, std::string_view text)
	{
		while (!text.empty())
		{
			DWORD done = 0;
			if (!WriteFile(file, text.data(), static_cast<DWORD>(std::min<size_t>(text.size(), PipeBuffer)), &done,
					nullptr))
				return false;

			text.remove_prefix(done);
		}
		return true;
	}

	// Takes standard output for itself: what the rest of the program prints goes to the errors from here on.
	static HANDLE TakeOutput()
	{
		HANDLE own = nullptr;
		DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_OUTPUT_HANDLE), GetCurrentProcess(), &own, 0, FALSE,
			DUPLICATE_SAME_ACCESS);
		std::fflush(stdout);

		if (_dup2(_fileno(stderr), _fileno(stdout)) != 0)
			std::fclose(stdout);

		SetStdHandle(STD_OUTPUT_HANDLE, GetStdHandle(STD_ERROR_HANDLE));
		return own;
	}

	class StandardChannel : public Channel
	{
	public:
		StandardChannel() : Out(TakeOutput()), In(GetStdHandle(STD_INPUT_HANDLE))
		{
			Reader = std::thread(
				[this]
				{
					std::vector<char> buffer(1 << 16);
					DWORD done = 0;

					while (ReadFile(In, buffer.data(), static_cast<DWORD>(buffer.size()), &done, nullptr) && done)
						Read.Add({ buffer.data(), done });

					Read.Add("\n");
					Open = false;
				});
		}

		~StandardChannel() override
		{
			while (Open)
			{
				CancelSynchronousIo(Reader.native_handle());
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
			Reader.join();
		}

		std::vector<std::string> Take(std::chrono::milliseconds wait) override
		{
			uint64_t sender = 0;
			return Read.Take(wait, sender);
		}

		void Send(const std::string& line) override
		{
			WriteAll(Out.get(), line + '\n');
		}

		bool IsOpen() const override
		{
			return Open;
		}

	private:
		Handle Out;
		HANDLE In = nullptr;
		Lines Read;
		std::atomic<bool> Open = true;
		std::thread Reader;
	};

	static bool Finish(HANDLE pipe, OVERLAPPED& state, BOOL started, HANDLE stop, DWORD time, DWORD& done)
	{
		if (!started && GetLastError() != ERROR_IO_PENDING)
			return false;

		const HANDLE events[] = { state.hEvent, stop };
		if (WaitForMultipleObjects(2, events, FALSE, time) != WAIT_OBJECT_0)
			CancelIoEx(pipe, &state);
		return GetOverlappedResult(pipe, &state, &done, TRUE) != FALSE;
	}

	static bool ReadPipe(HANDLE pipe, HANDLE event, HANDLE stop, std::span<char> buffer, DWORD& done)
	{
		OVERLAPPED state = {};
		state.hEvent = event;
		const BOOL started = ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), nullptr, &state);
		return Finish(pipe, state, started, stop, INFINITE, done) && done;
	}

	static bool WritePipe(HANDLE pipe, HANDLE event, HANDLE stop, std::string_view text, DWORD time)
	{
		while (!text.empty())
		{
			OVERLAPPED state = {};
			state.hEvent = event;
			DWORD done = 0;
			const BOOL started = WriteFile(pipe, text.data(),
				static_cast<DWORD>(std::min<size_t>(text.size(), PipeBuffer)), nullptr, &state);

			if (!Finish(pipe, state, started, stop, time, done) || !done)
				return false;

			text.remove_prefix(done);
		}
		return true;
	}

	static Handle MakeEvent()
	{
		return Handle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
	}

	// Rights for the user this process runs as and for nobody else, an administrator's other programs included.
	static std::wstring OnlyThisUser()
	{
		HANDLE opened = nullptr;
		if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &opened))
			return {};

		const Handle token(opened);
		DWORD size = 0;

		GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
		std::vector<uint8_t> user(size);
		LPWSTR name = nullptr;

		if (!GetTokenInformation(token.get(), TokenUser, user.data(), size, &size)
			|| !ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid, &name))
			return {};

		const std::wstring rights = std::format(L"D:P(A;;GA;;;{})", name);
		LocalFree(name);
		return rights;
	}

	// The pipes of all open programs of this name start with it.
	static std::wstring PipePrefix(const std::string& name)
	{
		return std::format(L"IzEngine.{}.", Unicode::Widen(name));
	}

	static Handle MakePipe(const std::string& program)
	{
		const std::wstring rights = OnlyThisUser();
		SECURITY_ATTRIBUTES security = { sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE };

		if (rights.empty()
			|| !ConvertStringSecurityDescriptorToSecurityDescriptorW(rights.c_str(), SDDL_REVISION_1,
				&security.lpSecurityDescriptor, nullptr))
			throw std::runtime_error("the pipe could not be closed to others");

		const std::wstring name = std::format(L"\\\\.\\pipe\\{}{}", PipePrefix(program), System::ProcessId());
		Handle pipe(
			CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
				PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, PipeBuffer, PipeBuffer,
				0, &security));

		LocalFree(security.lpSecurityDescriptor);
		if (pipe.get() == INVALID_HANDLE_VALUE)
			throw std::runtime_error("the pipe could not be made");
		return pipe;
	}

	class PipeChannel : public Channel
	{
	public:
		explicit PipeChannel(const std::string& program) : Pipe(MakePipe(program)), Stop(MakeEvent()), Writing(MakeEvent())
		{
			Reader = std::thread([this] { Serve(); });
		}

		~PipeChannel() override
		{
			SetEvent(Stop.get());
			Reader.join();
		}

		std::vector<std::string> Take(std::chrono::milliseconds wait) override
		{
			return Read.Take(wait, Served);
		}

		void Send(const std::string& line) override
		{
			if (Served == Client && !WritePipe(Pipe.get(), Writing.get(), Stop.get(), line + '\n', SendTime))
				DisconnectNamedPipe(Pipe.get());
		}

		bool IsOpen() const override
		{
			return true;
		}

	private:
		Handle Pipe;
		Handle Stop;
		Handle Writing;
		Lines Read;
		std::atomic<uint64_t> Client = 0;
		uint64_t Served = 0;
		std::thread Reader;

		void Serve()
		{
			const Handle event = MakeEvent();
			std::vector<char> buffer(1 << 16);

			while (WaitForSingleObject(Stop.get(), 0) != WAIT_OBJECT_0)
			{
				OVERLAPPED state = {};
				state.hEvent = event.get();
				DWORD done = 0;
				const BOOL started = ConnectNamedPipe(Pipe.get(), &state);
				const bool here = !started && GetLastError() == ERROR_PIPE_CONNECTED;

				if (here || Finish(Pipe.get(), state, started, Stop.get(), INFINITE, done))
				{
					Read.Restart(++Client);
					while (ReadPipe(Pipe.get(), event.get(), Stop.get(), buffer, done))
						Read.Add({ buffer.data(), done });
				}
				Read.Restart(++Client);
				DisconnectNamedPipe(Pipe.get());
			}
		}
	};

	Scope<Channel> Channel::Standard()
	{
		return CreateScope<StandardChannel>();
	}

	// To other programs, which find this one by its name.
	Scope<Channel> Channel::Listen(const std::string& name)
	{
		return CreateScope<PipeChannel>(name);
	}

	static std::vector<uint32_t> FindOpen(const std::wstring& prefix)
	{
		std::vector<uint32_t> found;
		WIN32_FIND_DATAW entry;
		const HANDLE search = FindFirstFileW(L"\\\\.\\pipe\\*", &entry);

		if (search == INVALID_HANDLE_VALUE)
			return found;

		do
		{
			const std::wstring_view name = entry.cFileName;
			if (name.starts_with(prefix))
				found.push_back(std::wcstoul(name.data() + prefix.size(), nullptr, 10));
		} while (FindNextFileW(search, &entry));
		FindClose(search);
		return found;
	}

	// Any program can make a pipe of that name, so the one behind it has to be this very program.
	static bool IsThisProgram(HANDLE pipe)
	{
		ULONG id = 0;
		if (!GetNamedPipeServerProcessId(pipe, &id))
			return false;

		const Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id));
		std::wstring path(32768, L'\0');
		auto size = static_cast<DWORD>(path.size());

		if (!process || !QueryFullProcessImageNameW(process.get(), 0, path.data(), &size))
			return false;

		path.resize(size);
		std::error_code code;
		return std::filesystem::equivalent(path, Environment::Executable(), code);
	}

	// Joins standard input and output to an open program of this name until either side ends.
	int Channel::Bridge(const std::string& name, uint32_t process)
	{
		const std::wstring prefix = PipePrefix(name);
		const std::vector<uint32_t> found = FindOpen(prefix);

		if (!process && found.size() == 1)
			process = found.front();
		if (!std::ranges::contains(found, process))
		{
			std::cerr << std::format("{} open {} listens; choose one by its process id\n",
				found.empty() ? "No" : "More than one", name);
			for (const uint32_t id : found)
				std::cerr << "  " << id << '\n';
			return 1;
		}
		const Handle pipe(CreateFileW(std::format(L"\\\\.\\pipe\\{}{}", prefix, process).c_str(),
			GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
			FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
		if (pipe.get() == INVALID_HANDLE_VALUE || !IsThisProgram(pipe.get()))
		{
			std::cerr << std::format("{} {} is busy with another program, or is not this one\n", name, process);
			return 1;
		}
		const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
		const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
		const Handle stop = MakeEvent();

		std::thread(
			[&]
			{
				const Handle event = MakeEvent();
				std::vector<char> buffer(1 << 16);
				DWORD done = 0;

				while (ReadFile(in, buffer.data(), static_cast<DWORD>(buffer.size()), &done, nullptr) && done
					&& WritePipe(pipe.get(), event.get(), stop.get(), { buffer.data(), done }, INFINITE))
					;
				ExitProcess(0);
			})
			.detach();
		const Handle event = MakeEvent();
		std::vector<char> buffer(1 << 16);
		DWORD done = 0;

		while (ReadPipe(pipe.get(), event.get(), stop.get(), buffer, done) && WriteAll(out, { buffer.data(), done }))
			;
		ExitProcess(0);
	}
}
