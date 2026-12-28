#include "Base.hpp"

#include "Engine/Core/System/Process.hpp"
#include "Unicode.hpp"

namespace IzEngine
{
	struct HandleCloser
	{
		void operator()(HANDLE handle) const
		{
			if (handle && handle != INVALID_HANDLE_VALUE)
				CloseHandle(handle);
		}
	};

	using OwnedHandle = std::unique_ptr<void, HandleCloser>;

	// The way a program's own main takes its arguments apart again.
	static std::wstring Quoted(const std::wstring& argument)
	{
		if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos)
			return argument;

		std::wstring out = L"\"";
		size_t slashes = 0;
		for (const wchar_t c : argument)
		{
			if (c == L'"')
				out.append(slashes + 1, L'\\');
			slashes = c == L'\\' ? slashes + 1 : 0;
			out += c;
		}
		return out.append(slashes, L'\\') + L"\"";
	}

	std::filesystem::path Process::Find(const std::string& program)
	{
		std::wstring found(32768, L'\0');
		const DWORD length = SearchPathW(nullptr, Unicode::Widen(program).c_str(), L".exe",
			static_cast<DWORD>(found.size()), found.data(), nullptr);
		return length && length < found.size() ? std::filesystem::path(found.substr(0, length))
											   : std::filesystem::path();
	}

	std::optional<int> Process::Run(const ProcessDesc& desc, std::string& error)
	{
		SECURITY_ATTRIBUTES shared = { sizeof(shared), nullptr, TRUE };
		HANDLE ends[2] = {};
		if (!CreatePipe(&ends[0], &ends[1], &shared, 0))
		{
			error = "no pipe could be made";
			return {};
		}
		const OwnedHandle read(ends[0]);
		OwnedHandle write(ends[1]);
		SetHandleInformation(read.get(), HANDLE_FLAG_INHERIT, 0);

		// Nothing else that this program has open goes along.
		SIZE_T size = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
		std::vector<uint8_t> memory(size);
		STARTUPINFOEXW start = {};
		start.StartupInfo.cb = sizeof(start);
		start.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		start.StartupInfo.hStdOutput = start.StartupInfo.hStdError = write.get();
		start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
		HANDLE passed = write.get();
		InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &size);
		UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &passed, sizeof(passed),
			nullptr, nullptr);

		const std::filesystem::path program =
			desc.Program.has_parent_path() ? desc.Program : Find(desc.Program.string());
		std::wstring command = Quoted(program.wstring());
		for (const std::string& argument : desc.Arguments)
			command += L" " + Quoted(Unicode::Widen(argument));

		// Whatever it starts ends with it.
		const OwnedHandle job(CreateJobObjectW(nullptr, nullptr));
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits));

		PROCESS_INFORMATION made = {};
		const BOOL good = !program.empty()
			&& CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE,
				CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
				desc.Folder.empty() ? nullptr : desc.Folder.c_str(), &start.StartupInfo, &made);
		DeleteProcThreadAttributeList(start.lpAttributeList);
		if (!good)
		{
			error = std::format("{} could not be started", desc.Program.string());
			return {};
		}
		const OwnedHandle process(made.hProcess);
		const OwnedHandle thread(made.hThread);
		AssignProcessToJobObject(job.get(), process.get());
		ResumeThread(thread.get());
		write.reset();

		std::string text;
		const auto tell = [&](bool all)
		{
			for (size_t end = text.find('\n'); end != std::string::npos; end = text.find('\n'))
			{
				std::string line = text.substr(0, end);
				text.erase(0, end + 1);
				if (line.ends_with('\r'))
					line.pop_back();
				if (desc.Line)
					desc.Line(line);
			}
			if (all && !text.empty() && desc.Line)
				desc.Line(std::exchange(text, {}));
		};
		const auto take = [&]
		{
			DWORD waiting = 0;
			while (PeekNamedPipe(read.get(), nullptr, 0, nullptr, &waiting, nullptr) && waiting)
			{
				char part[4096];
				DWORD length = 0;
				if (!ReadFile(read.get(), part, sizeof(part), &length, nullptr))
					break;
				text.append(part, length);
			}
			tell(false);
		};
		while (WaitForSingleObject(process.get(), 20) == WAIT_TIMEOUT)
		{
			take();
			if (desc.IsCancelled && desc.IsCancelled())
			{
				error = "cancelled";
				return {};
			}
		}
		take();
		tell(true);
		DWORD code = 0;
		GetExitCodeProcess(process.get(), &code);
		return static_cast<int>(code);
	}
}
