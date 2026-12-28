#include "GameCode.hpp"

#include "Session.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/DynamicLibrary.hpp"
#include "Engine/Core/System/Environment.hpp"
#include "Engine/Core/System/Process.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"

#include <regex>

namespace IzEngine::Editor
{
	using nlohmann::json;

	constexpr const char* Name = "Game";

	constexpr const char* Recipe = R"(cmake_minimum_required(VERSION 3.27)
project(Game LANGUAGES CXX)
include(${IzEngine_SDK}/IzEngine.cmake)

# Every file in this folder and below it.
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp)
list(FILTER SOURCES EXCLUDE REGEX "/build/")
iz_game(Game ${SOURCES})
)";

	constexpr const char* Example = R"(#include "Engine/Play/GameCode.hpp"

// Turns its entity around, and throws whoever touches it into the air.
class Spinner : public Play::BehaviourOf<Spinner>
{
public:
	static constexpr const char* TypeName = "Spinner";
	float Speed = 90.0f;
	float Throw = 8.0f;

	static std::vector<Property> Describe()
	{
		return {
			{ .Name = "Speed", .Access = AccessMember<&Spinner::Speed>, .Help = "Degrees in a second" },
			{ .Name = "Throw", .Access = AccessMember<&Spinner::Throw>, .Help = "Metres in a second" },
		};
	}

	void Step(Play::Game&, float delta) override
	{
		World::Transform place = Owner->Local();
		place.Rotation = glm::angleAxis(glm::radians(Speed * delta), vec3(0.0f, 1.0f, 0.0f)) * place.Rotation;
		Owner->SetLocal(place);
	}

	void Touched(Play::Game& game, const Play::Contact& contact) override
	{
		if (contact.Other)
			game.SetVelocity(*contact.Other, game.Velocity(*contact.Other) + vec3(0.0f, Throw, 0.0f));
	}
};

IZ_BEHAVIOUR(Spinner, "rotate", "Turns around, and throws whoever touches it into the air");
)";

	GameCode::GameCode(Session& session) : Work(session) { }

	std::filesystem::path GameCode::Folder() const
	{
		return Work.File.empty() ? std::filesystem::path()
								 : std::filesystem::absolute(Work.File).parent_path() / "Code";
	}

	// The engine as the code sees it: headers, a library and how to build with them.
	std::filesystem::path GameCode::Kit()
	{
		return Environment::Executable().parent_path() / "SDK";
	}

	std::filesystem::path GameCode::Output() const
	{
		return Folder() / "build" / "Plugins";
	}

	bool GameCode::Exists() const
	{
		std::error_code code;
		return !Work.File.empty() && std::filesystem::exists(Folder() / "CMakeLists.txt", code);
	}

	// Older than one of its files, or than the engine it was built for.
	bool GameCode::IsStale() const
	{
		std::error_code code;
		const auto built = std::filesystem::last_write_time(
			Output() / Name / std::format("{}{}", Name, DynamicLibrary::Extension), code);
		if (code)
			return true;
		if (std::filesystem::last_write_time(Kit() / "IzEngine.cmake", code) > built && !code)
			return true;

		for (auto it = std::filesystem::recursive_directory_iterator(Folder(), code);
			 it != std::filesystem::recursive_directory_iterator(); it.increment(code))
		{
			if (it->path() == Folder() / "build")
				it.disable_recursion_pending();
			else if (it->is_regular_file(code) && it->last_write_time(code) > built)
				return true;
		}
		return false;
	}

	bool GameCode::IsTrusted() const
	{
		const json& trusted = Work.Settings("Code")["Trusted"];
		return trusted.is_array() && std::ranges::contains(trusted, json(Folder().generic_string()));
	}

	void GameCode::Trust()
	{
		if (IsTrusted())
			return;

		json& trusted = Work.Settings("Code")["Trusted"];
		if (!trusted.is_array())
			trusted = json::array();
		trusted.push_back(Folder().generic_string());
		Work.SaveConfig();
	}

	bool GameCode::IsBuilding() const
	{
		return Building != nullptr;
	}

	const CodeReport& GameCode::Last() const
	{
		return Report;
	}

	void GameCode::Create()
	{
		if (Work.File.empty())
		{
			Work.Notify("Save the scene first: the code goes into a folder beside it", true);
			return;
		}
		std::error_code code;
		std::filesystem::create_directories(Folder(), code);
		for (const auto& [name, text] : { std::pair("CMakeLists.txt", Recipe), std::pair("Spinner.cpp", Example),
				 std::pair(".gitignore", "build/\n") })
		{
			if (!std::filesystem::exists(Folder() / name, code))
				std::ofstream(Folder() / name, std::ios::binary) << text;
		}
		if (!Exists())
		{
			Work.Notify(std::format("{} could not be written", Folder().string()), true);
			return;
		}
		Trust();
		Work.Notify(std::format("The code is in {}", Folder().string()));
	}

	std::filesystem::path GameCode::FindCMake()
	{
		if (const std::filesystem::path found = Process::Find("cmake"); !found.empty())
			return found;

		std::vector<std::filesystem::path> places = { "C:/Program Files/CMake/bin/cmake.exe" };
		std::error_code code;
		for (const auto& year : std::filesystem::directory_iterator("C:/Program Files/Microsoft Visual Studio", code))
		{
			for (const auto& edition : std::filesystem::directory_iterator(year.path(), code))
				places.push_back(edition.path() / "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe");
		}
		const auto it =
			std::ranges::find_if(places, [&](const std::filesystem::path& place) { return exists(place, code); });
		return it != places.end() ? *it : std::filesystem::path();
	}

	static std::string ReadAll(const std::filesystem::path& path)
	{
		std::ifstream file(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(file), {} };
	}

	static std::string ValueOf(const std::string& text, const std::string& name)
	{
		std::smatch match;
		return std::regex_search(text, match, std::regex("set\\(" + name + " \"?([^\")]*)\"?\\)")) ? match[1].str()
																								   : std::string();
	}

	// What the compiler says of it once, without the project it belongs to.
	static void Sort(const std::string& line, const std::string& folder, CodeReport& report)
	{
		static const std::regex problem(R"((: (fatal )?error |: warning |CMake Error))");
		std::smatch match;
		if (!std::regex_search(line, match, problem))
			return;

		std::string text = line.substr(0, line.rfind(" ["));
		text.erase(0, text.find_first_not_of(' '));
		std::string lower = text;
		std::ranges::replace(lower, '\\', '/');
		const bool own =
			lower.size() > folder.size() && StringUtils::ToLower(lower).starts_with(StringUtils::ToLower(folder));
		if (own)
			text.erase(0, folder.size() + 1);

		const bool warns = match[0].str().contains("warning");
		std::vector<std::string>& list = warns ? report.Warnings : report.Errors;
		if ((own || !warns) && !std::ranges::contains(list, text))
			list.push_back(text);
	}

	void GameCode::Build(std::function<void(bool good)> done, bool asked)
	{
		const std::filesystem::path cmake = FindCMake();
		const std::string kit = ReadAll(Kit() / "IzEngine.cmake");
		if (Building || !Exists() || cmake.empty() || kit.empty())
		{
			Work.Notify(Building  ? "The code is being built already"
					: !Exists()	  ? "This scene has no code yet"
					: kit.empty() ? "This Editor was built without the files that code needs"
								  : "CMake was not found. It comes with Visual Studio's C++ tools",
				true);
			if (done)
				done(false);
			return;
		}
		Trust();
		const std::filesystem::path folder = Folder();
		const std::filesystem::path build = folder / "build";
		const Ref<CodeReport> report = CreateRef<CodeReport>();
		const auto start = std::chrono::steady_clock::now();

		Building = Jobs::Start({
			.Name = "Build Code",
			.Work =
				[=](JobContext& job)
			{
				std::error_code code;
				std::filesystem::create_directories(build, code);
				std::ofstream log(build / "Build.log", std::ios::binary | std::ios::trunc);
				const std::string home = folder.generic_string();

				const auto run = [&](const std::vector<std::string>& arguments)
				{
					std::string error;
					const std::optional<int> result =
						Process::Run({ .Program = cmake,
										 .Arguments = arguments,
										 .Folder = folder,
										 .Line =
											 [&](const std::string& line)
										 {
											 log << line << '\n';
											 Sort(line, home, *report);
										 },
										 .IsCancelled = [&] { return job.IsCancelled(); } },
							error);
					if (job.IsCancelled())
						throw JobCancelled();
					if (!result)
						report->Errors.push_back(error);
					else if (*result && report->Errors.empty())
						report->Errors.push_back(std::format("the build ended with {}; {} says why", *result,
							(build / "Build.log").string()));
					return result == 0;
				};
				const std::string generator = ValueOf(kit, "IzEngine_GENERATOR");
				const std::string platform = ValueOf(kit, "IzEngine_PLATFORM");
				const std::string home2 = Kit().generic_string();
				const std::string cache = ReadAll(build / "CMakeCache.txt");

				if (!cache.contains(std::format("IzEngine_SDK:UNINITIALIZED={}\n", home2)))
				{
					job.Progress(0.05f, "Preparing");
					std::vector<std::string> arguments = { "-S", home, "-B", build.generic_string(), "-G", generator,
						std::format("-DIzEngine_SDK={}", home2) };
					if (!platform.empty())
						arguments.insert(arguments.end(), { "-A", platform });
					if (!run(arguments))
						return;
				}
				job.Progress(0.4f, "Compiling");
				std::vector<std::string> arguments = { "--build", build.generic_string(), "--config",
					ValueOf(kit, "IzEngine_CONFIG"), "--parallel" };
				if (generator.starts_with("Visual Studio"))
					arguments.insert(arguments.end(), { "--", "-nologo", "-v:m", "-nr:false" });
				report->Good = run(arguments);
			},
			.Done =
				[this, folder, report, start, asked, done = std::move(done)](JobState state, const std::string& error)
			{
				Building.reset();
				report->Seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
				if (!error.empty())
					report->Errors.push_back(error);
				Report = *report;

				for (const std::string& warning : Report.Warnings)
					Log::WriteLine(Channel::Warning, "{}", warning);
				for (const std::string& problem : Report.Errors)
					Log::WriteLine(Channel::Error, "{}", problem);

				// Another scene may be open by now.
				Report.Good &= state == JobState::Done && folder == Folder();
				if (Report.Good)
					Load();
				if (Report.Good)
					Work.Notify(std::format("The code was built in {:.1f} s", Report.Seconds));
				else if (state != JobState::Cancelled)
					Work.Notify(std::format("The code could not be built: {}",
									Report.Errors.empty() ? "another scene is open now" : Report.Errors.front()),
						asked);
				if (done)
					done(Report.Good);
			},
		});
	}

	void GameCode::Load()
	{
		if (Loaded == Output())
			PluginManager::Reload(Name);
		else
		{
			if (!Loaded.empty())
				PluginManager::RemoveFolder(Loaded);
			Loaded = Output();
			PluginManager::AddFolder(Loaded);
			PluginManager::Load(Name);
		}
		const PluginRecord* record = PluginManager::Find(Name);
		if (record && record->State == PluginState::Loaded)
			return;

		Report.Good = false;
		Report.Errors.push_back(record && !record->Error.empty() ? record->Error : "it could not be loaded");
	}

	// The code of the scene that is open now, in place of the last one's.
	void GameCode::Follow()
	{
		if (!Loaded.empty() && Loaded != Output())
		{
			PluginManager::RemoveFolder(Loaded);
			Loaded.clear();
		}
		if (!Exists() || !Loaded.empty())
			return;

		if (!IsTrusted())
			Work.Notify("This scene brings code of its own. It runs once you have built it, with Play > Build Code");
		else if (IsStale())
			Build({}, false);
		else
			Load();
	}
}
