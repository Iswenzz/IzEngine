#include "Base.hpp"

#include "Engine/Core/Application/Application.hpp"
#include "Engine/Core/IO/VFS.hpp"
#include "Engine/Core/System/System.hpp"

#ifdef BUILD_SCENE
	#include "Engine/Renderer/__test__/Flip/Flip.hpp"
#endif

// Several of these can run at once, so each keeps its temporary files in a folder of its own.
static std::filesystem::path OwnTemp()
{
	const std::string name = std::format("IzEngine.Tests.{}", IzEngine::System::ProcessId());
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / name;
	std::filesystem::create_directories(folder);

#ifdef PLATFORM_WINDOWS
	_wputenv_s(L"TMP", folder.c_str());
#else
	setenv("TMPDIR", folder.c_str(), 1);
#endif
	return folder;
}

int main(int argc, char** argv)
{
#ifdef BUILD_SCENE
	// For the scripts in tests/, which compare pictures the Editor drew.
	if (argc > 1 && std::string_view(argv[1]) == "--flip")
		return IzEngine::Flip::Run({ argv + 2, argv + argc });
#endif
	testing::InitGoogleTest(&argc, argv);
	IzEngine::VFS::Index({ .Directory = TEST_RESOURCES });
	IzEngine::Application::Listen(
		[](IzEngine::Event& event)
		{
			if (OnEvent)
				OnEvent(event);
		});

	const std::filesystem::path temp = OwnTemp();
	const int result = RUN_ALL_TESTS();

	std::error_code ec;
	std::filesystem::remove_all(temp, ec);
	return result;
}
