#pragma once

union sentry_value_u;

namespace IzEngine
{
	class Crash
	{
	public:
		// Fills in a crash event before it is written: runs on the crashing thread, inside the handler.
		using Enricher = void (*)(sentry_value_u* event);

		static void Initialize();
		static void Shutdown();

		static void Sweep();

		static bool Include(const void* address, size_t size);
		static void IncludeData(const void* image);
		static void OnCrash(Enricher enricher);

	private:
		static inline bool Active = false;

		static void Lock();
		static void Report(const std::filesystem::path& reporter, const std::filesystem::path& envelope);
	};
}
