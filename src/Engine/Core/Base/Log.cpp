#include "Log.hpp"

#include "Engine/Core/Console/Console.hpp"
#include "Engine/Core/System/System.hpp"

namespace IzEngine
{
	static std::mutex Guard;
	static Log::Listener Heard;
	static std::filesystem::path Chosen = APPLICATION_ID ".log";

	static std::ofstream& File()
	{
		static std::ofstream file;
		static std::filesystem::path open;

		if (open != Chosen)
		{
			open = Chosen;
			file = std::ofstream(open, std::ios::app);
			file << "\nIzEngine started\n" << std::flush;
		}
		return file;
	}

	// Called on whichever thread wrote the line; an empty listener stops it.
	void Log::Listen(Listener listener)
	{
		const std::scoped_lock lock(Guard);
		Heard = std::move(listener);
	}

	void Log::SetFile(const std::filesystem::path& path)
	{
		const std::scoped_lock lock(Guard);
		Chosen = path;
	}

	static std::string Plain(const std::string& msg)
	{
		std::string out;
		out.reserve(msg.size());

		for (size_t i = 0; i < msg.size(); i++)
		{
			if (msg[i] != '\x1b')
			{
				out.push_back(msg[i]);
				continue;
			}
			while (i < msg.size() && msg[i] != 'm')
				i++;
		}
		return out;
	}

	// One lock over the console too, or threads would interleave the Hide and Show around each message.
	void Log::Write(const std::string& msg)
	{
		const std::scoped_lock lock(Guard);

		// A release build keeps only errors and warnings, so a player's log still shows a failed hook
		const std::string plain = Plain(msg);
		if (File().is_open() && (System::IsDebug() || plain.starts_with("[Error]") || plain.starts_with("[Warning]")))
			File() << plain << std::flush;
		if (Heard)
			Heard(plain);

		if (!Console::Handle)
			return;

		Console::Hide();
		const bool eol = msg.find('\n') != std::string::npos;
		const auto endl = eol ? FormatColor(LogColor::Default) : "";

		std::cout << msg << endl;
		Console::Show();
	}
}
