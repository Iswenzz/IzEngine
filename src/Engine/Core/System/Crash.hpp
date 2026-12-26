#pragma once

union sentry_value_u;

namespace IzEngine
{
	class Crash
	{
	public:
		using Enricher = void (*)(sentry_value_u* event); // Fills in the event on the crashing thread, in the handler.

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
