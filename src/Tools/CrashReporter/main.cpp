#include "Report.hpp"
#include "Reporter.hpp"

#include "Engine/Core/Network/HTTP.hpp"

// Launched by crashpad with the envelope, or by the game's sweep for one a previous run left behind.
// One without a dump is the header sentry pre-writes for every run; loading it deletes it.
static int Run(const std::filesystem::path& envelope)
{
	// The reporter lives in <root>/<app>/Bin and the engine's fonts in <root>/<app>/Resources.
	Environment::Root(Environment::Executable().parent_path().parent_path().parent_path());

	IzEngine::CrashReport report;
	if (!IzEngine::Report::Load(envelope, report))
		return 0;

	ThreadPool::Initialize(1);
	HTTP::Initialize();
	Application::Listen(UI::Dispatch);

	const int code = IzEngine::Reporter::Run(report);
	HTTP::Shutdown();
	ThreadPool::Shutdown();
	return code;
}

#ifdef PLATFORM_WINDOWS
int wmain(int argc, wchar_t* argv[])
{
	return argc < 2 ? 1 : Run(argv[1]);
}
#else
int main(int argc, char* argv[])
{
	return argc < 2 ? 1 : Run(argv[1]);
}
#endif
