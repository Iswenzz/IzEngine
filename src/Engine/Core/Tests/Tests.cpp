#include "Base.hpp"

#include "Engine/Core/Application/Application.hpp"
#include "Engine/Core/IO/VFS.hpp"

int main(int argc, char** argv)
{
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
