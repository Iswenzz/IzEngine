#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Plugins/Common.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

#ifdef PLATFORM_WINDOWS
	#include "Engine/Platform/Windows/Base.hpp"

	#include <psapi.h>
#endif

using namespace IzEngine;

#ifdef TEST_PLUGINS

// The environment may name another plugin to test:
// IZ_TEST_PLUGIN=<folder>  IZ_TEST_IMPORTER=<name>  IZ_TEST_PATH=<path>  IZ_TEST_OPTIONS=<json>
struct ReloadCase
{
	std::filesystem::path Folder;
	std::string Importer;
	ImportRequest Request;
};

static std::string Environment(const char* name, const std::string& fallback)
{
	const char* text = std::getenv(name);
	return text && *text ? text : fallback;
}

static ReloadCase WhatToReload()
{
	ReloadCase made;
	made.Folder = Environment("IZ_TEST_PLUGIN", REAL_PLUGINS "/GLTF");
	made.Importer = Environment("IZ_TEST_IMPORTER", "gltf");
	made.Request.Path = Environment("IZ_TEST_PATH", TEST_SCENES "/glass.glb");
	made.Request.Options = nlohmann::json::parse(Environment("IZ_TEST_OPTIONS", "{}"));
	made.Request.Prefix = "s1";
	return made;
}

static uint64_t PrivateBytes()
{
	#ifdef PLATFORM_WINDOWS
	PROCESS_MEMORY_COUNTERS_EX counters = {};
	GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
	return counters.PrivateUsage;
	#else
	return 0;
	#endif
}

// Private bytes also count what a heap keeps for later, which moves by more than a leak would.
static uint64_t LiveBytes()
{
	uint64_t bytes = 0;
	#ifdef PLATFORM_WINDOWS
	HANDLE heaps[256];
	const DWORD count = std::min<DWORD>(GetProcessHeaps(256, heaps), 256);

	for (DWORD i = 0; i < count; i++)
	{
		HeapLock(heaps[i]);
		PROCESS_HEAP_ENTRY entry = {};
		while (HeapWalk(heaps[i], &entry))
		{
			if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY)
				bytes += entry.cbData;
		}
		HeapUnlock(heaps[i]);
	}
	#endif
	return bytes;
}

static size_t LoadedModules()
{
	#ifdef PLATFORM_WINDOWS
	HMODULE modules[1024];
	DWORD bytes = 0;

	EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes);
	return bytes / sizeof(HMODULE);
	#else
	return 0;
	#endif
}

struct ReloadState
{
	RegistryCounts Registered;
	uint32_t Textures = 0;
	uint32_t Buffers = 0;
	uint32_t Programs = 0;
	uint64_t TextureBytes = 0;
	uint64_t BufferBytes = 0;
	size_t Modules = 0;

	bool operator==(const ReloadState&) const = default;
};

static std::ostream& operator<<(std::ostream& out, const ReloadState& state)
{
	return out << state.Textures << " textures of " << state.TextureBytes << " bytes, " << state.Buffers
			   << " buffers of " << state.BufferBytes << " bytes, " << state.Programs << " programs, " << state.Modules
			   << " modules, " << state.Registered.size() << " kinds";
}

	#ifdef PLATFORM_WINDOWS
TEST(PluginReload, WhatIsLeftOnTheHeapIsSeen)
{
	const uint64_t before = LiveBytes();
	const Scope<std::vector<uint8_t>> left = CreateScope<std::vector<uint8_t>>(1 << 20);
	EXPECT_GE(LiveBytes(), before + left->size());
}
	#endif

TEST(PluginReload, TwentyTimesWithASceneOpenLeavesNothingBehind)
{
	const ReloadCase test = WhatToReload();
	const Scope<RHI::Device> device = RHI::Device::Create({ .Software = true });

	ASSERT_TRUE(device);
	Render::SceneRenderer renderer(*device);
	World::Scene scene;

	PluginOptions options;
	options.Folders = { test.Folder };
	options.Cache = std::filesystem::temp_directory_path() / "IzEngine.Tests.Reload";
	options.Leaving = [&](const std::string& plugin)
	{
		renderer.Forget();
		scene.Shelve(plugin);
	};
	options.Arrived = [&](const std::string&) { scene.Unshelve(); };
	PluginManager::Start(std::move(options));

	const std::vector<const PluginRecord*> found = PluginManager::All();
	ASSERT_EQ(found.size(), 1u) << test.Folder;
	const std::string plugin = found.front()->Info.Name;
	const RegistryCounts none = Registry::Count(plugin);

	ASSERT_TRUE(PluginManager::Load(plugin)) << found.front()->Error;

	const auto import = [&]
	{
		Importer* importer = Registry::Find<Importer>(test.Importer);
		ASSERT_TRUE(importer) << test.Importer;
		World::Scene made;
		const Ref<Job> job = Jobs::Start({ .Name = "Import",
			.Plugins = { plugin },
			.Work = [&](JobContext& context) { importer->Import(test.Request, made, context); } });

		Jobs::Wait(job);
		ASSERT_EQ(job->State(), JobState::Done) << job->Error();
		ASSERT_GT(made.Count(), 0u);
		renderer.Forget();
		scene.Clear();
		scene.Absorb(made);
	};
	const auto draw = [&]
	{
		Render::ViewSetup setup;
		setup.Width = 160;
		setup.Height = 90;

		const Assets::Bounds box = scene.Bounds();
		setup.Camera.Position = box.Max + vec3(1.0f);
		setup.Camera.LookAt(Assets::BoundsMath::Center(box));

		std::vector<uint8_t> pixels;
		RHI::Format format;

		ASSERT_TRUE(renderer.Shoot(scene, setup, pixels, format));
		ASSERT_EQ(pixels.size(), 160u * 90 * 4);
	};
	const auto rest = [&]
	{
		renderer.Forget();
		scene.Clear();

		for (int i = 0; i < 4; i++)
		{
			std::vector<uint8_t> pixels;
			RHI::Format format;

			renderer.Shoot(scene, { .Width = 160, .Height = 90 }, pixels, format);
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		return LiveBytes();
	};
	const auto look = [&]
	{
		return ReloadState{ Registry::Count(plugin), device->Stats.Textures, device->Stats.Buffers,
			device->Stats.Programs, device->Stats.TextureBytes, device->Stats.BufferBytes, LoadedModules() };
	};

	constexpr int Rounds = 20;
	constexpr int Warm = 3;
	ReloadState steady;
	uint64_t memory = 0;
	std::vector<uint64_t> live;

	for (int round = 0; round < Rounds; round++)
	{
		ASSERT_NO_FATAL_FAILURE(import()) << "round " << round;
		ASSERT_NO_FATAL_FAILURE(draw()) << "round " << round;
		ASSERT_TRUE(PluginManager::Unload(plugin));
		EXPECT_EQ(Registry::Count(plugin), none) << "round " << round;
		ASSERT_NO_FATAL_FAILURE(draw()) << "round " << round;
		ASSERT_TRUE(PluginManager::Load(plugin)) << PluginManager::Find(plugin)->Error;
		ASSERT_TRUE(PluginManager::Reload(plugin)) << PluginManager::Find(plugin)->Error;
		ASSERT_NO_FATAL_FAILURE(draw()) << "round " << round;

		if (round < Warm)
		{
			steady = look();
			memory = PrivateBytes();
		}
		EXPECT_EQ(look(), steady) << "round " << round;
		ASSERT_TRUE(PluginManager::Unload(plugin));
		live.push_back(rest());
		ASSERT_TRUE(PluginManager::Load(plugin)) << PluginManager::Find(plugin)->Error;
	}
	const auto lowest = [&](int first) { return *std::min_element(live.begin() + first, live.begin() + first + 5); };
	const auto grown = static_cast<int64_t>(lowest(Rounds - 5)) - static_cast<int64_t>(lowest(Warm));
	const auto kept = static_cast<int64_t>(PrivateBytes()) - static_cast<int64_t>(memory);

	std::cout << plugin << ": " << steady << "; memory in use changed by " << grown / 1024 << " KB in " << Rounds - Warm
			  << " rounds, private memory by " << kept / 1024 << " KB\n";
	EXPECT_LT(grown, 8 << 20);

	renderer.Forget();
	scene.Clear();
	PluginManager::Stop();
	EXPECT_EQ(Registry::Count(plugin), RegistryCounts());
}

#endif
