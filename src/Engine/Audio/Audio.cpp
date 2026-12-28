#include "Audio.hpp"

#include "Engine/Plugins/Registry.hpp"

#ifdef BUILD_MINIAUDIO
	#include "Engine/Backend/MiniAudio/Mixer.hpp"
#endif

namespace IzEngine::Audio
{
	static bool AddOwn()
	{
#ifdef BUILD_MINIAUDIO
		Registry::Add(std::string(),
			Driver{ .Name = "MiniAudio", .Help = "Plays WAV, MP3, FLAC and OGG", .Create = MiniMixer::Create });
#endif
		return true;
	}

	static auto All()
	{
		[[maybe_unused]] static const bool ready = AddOwn();
		return Registry::All<Driver>();
	}

	const Driver* Drivers::Find(const std::string& name)
	{
		const Driver* found = nullptr;
		for (const Registered<Driver>& driver : All())
		{
			if (name.empty() || driver.Item->Name == name)
				found = driver.Item;
		}
		return found;
	}

	std::vector<std::string> Drivers::Names()
	{
		std::vector<std::string> names;
		for (const Registered<Driver>& driver : All())
		{
			if (!std::ranges::contains(names, driver.Item->Name))
				names.push_back(driver.Item->Name);
		}
		return names;
	}
}
