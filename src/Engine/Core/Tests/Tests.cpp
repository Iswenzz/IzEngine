#include "Base.hpp"

#include "Engine/Core/Application/Application.hpp"
#include "Engine/Core/IO/VFS.hpp"

#ifdef BUILD_SCENE
	#include "Engine/Renderer/__test__/Flip/Flip.hpp"
#endif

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
	return RUN_ALL_TESTS();
}
