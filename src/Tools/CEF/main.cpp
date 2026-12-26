#ifdef _WIN32
	#define WIN32_LEAN_AND_MEAN
	#define UUID_DEFINED

	#include <Windows.h>

	#undef min
	#undef max
#endif

#include <cef_app.h>

int main(int argc, char* argv[])
{
#ifdef _WIN32
	CefMainArgs args(GetModuleHandle(nullptr));
#else
	CefMainArgs args(argc, argv);
#endif
	return CefExecuteProcess(args, nullptr, nullptr);
}
