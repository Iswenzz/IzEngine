#include "Session.hpp"

#include "Engine/Core/Base/Log.hpp"

namespace IzEngine::Editor
{
	// It runs on a copy: whatever happens there, the scene that is edited stays as it is.
	void Session::StartGame(const std::optional<Camera>& from)
	{
		StopGame();
		EndEdits();

		Preview.reset();
		OpenMixer();
		Copied = Current.Copy();
		Prefabs->Folder = File.empty() ? Project : File.parent_path();
		if (Code.Exists() && !File.empty())
			Prefabs->Give(SceneName(), Current.Copy()); // It may go back to this one, saved or not.
		Running = CreateScope<Play::Game>(*Copied,
			Play::GameOptions{ .From = from.value_or(View),
				.Here = from.has_value(),
				.Shapes = Shapes,
				.Prefabs = Prefabs,
				.Mixer = Mixer,
				.Saves = Code.Exists() ? Code.Folder() / "build" / "Saves" : std::filesystem::path() });
		Shapes->Trim();
	}

	// By which the code of a game knows the open one.
	std::string Session::SceneName() const
	{
		return File.stem().string();
	}

	void Session::BuildAndStart(const std::optional<Camera>& from)
	{
		WithCode("play", [this, from] { StartGame(from); }, false);
	}

	// Goes on with the code as it is now, and not at all with what does not compile. Whoever opened somebody else's
	// game is asked first, instead of being shown one in which nothing happens.
	void Session::WithCode(const std::string& then, std::function<void()> action, bool needed)
	{
		if (Code.Refusal().empty())
		{
			action();
			return;
		}
		const auto build = [this, action]
		{
			Code.Build(
				[action](bool good)
				{
					if (good)
						action();
				});
		};
		if (Code.IsTrusted())
			build();
		else if (AskCode)
			AskCode(then, build, needed ? std::function<void()>() : action);
		else
			Notify(std::format("This game cannot go on: {}", Code.Refusal()), true);
	}

	void Session::StopGame()
	{
		Running.reset();
		Copied.reset();
		Prefabs->TakeBack();
		Paused = false;
	}

	Play::Game* Session::Game() const
	{
		return Running.get();
	}

	// Not before something is to be heard: it takes the sound card.
	void Session::OpenMixer()
	{
		const Audio::Driver* driver = Mixer ? nullptr : Audio::Drivers::Find();
		if (!driver)
			return;

		std::string error;
		Mixer = driver->Create({ .Silent = !IsHeard }, error);
		if (!Mixer)
			Log::WriteLine(Channel::Warning, "{}", error);
	}

	// Plays a sound of the scene, or ends it if that is the one.
	void Session::Listen(const std::string& sound)
	{
		const bool ends = IsListening(sound);
		Preview.reset();
		OpenMixer();
		if (ends || !Mixer)
			return;

		std::string error;
		Previewed = sound;
		Preview = Mixer->Play({ .Sound = Current.Library.FindSound(sound) }, error);
		if (!Preview)
			Notify(error, true);
	}

	bool Session::IsListening(const std::string& sound) const
	{
		return Preview && Previewed == sound && !Preview->IsOver();
	}

	// The game's scene for as long as one runs.
	World::Scene& Session::Shown()
	{
		return Copied ? *Copied : Current;
	}
}
