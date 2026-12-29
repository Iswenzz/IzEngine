#include "Player.hpp"

#include "Engine/Assets/Images.hpp"
#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine
{
	constexpr float FadeTime = 0.35f;
	constexpr float LongestWait = 20.0f; // What is missing by then will not come.

	static vec3 Read(const nlohmann::json& info, const char* name, const vec3& fallback)
	{
		const std::vector<float> numbers = info.value(name, std::vector<float>());
		return numbers.size() == 3 ? vec3(numbers[0], numbers[1], numbers[2]) : fallback;
	}

	Player::Player(const World::Package& package, std::filesystem::path saves, bool heard) : Saves(std::move(saves))
	{
		const nlohmann::json& info = package.Info();
		From.Position = Read(info, "From", vec3(0.0f));
		From.LookAt(From.Position + Read(info, "Facing", vec3(0.0f, 0.0f, -1.0f)));
		if (const Audio::Driver* driver = Audio::Drivers::Find())
			Mixer = driver->Create({ .Silent = !heard }, Wrong);
		if (!std::exchange(Wrong, {}).empty())
			Log::WriteLine(Channel::Warning, "This game is played without sound");

		const auto read = CreateRef<std::map<std::string, Ref<World::Scene>>>();
		Loading = Jobs::Start({
			.Name = "Load",
			.Work =
				[read, package](JobContext& job)
			{
				for (const std::string& name : package.Names())
				{
					const Ref<World::Scene> scene = package.Read(name, job);
					Assets::Shapes::AddTo(scene->Library); // Code may ask for those that no scene uses.
					(*read)[name] = scene;
				}
			},
			.Done =
				[this, read, start = info.value("Start", std::string())](JobState state, const std::string& error)
			{
				Loading.reset();
				Wrong = error;
				if (state != JobState::Done)
					return;

				for (const auto& [name, scene] : *read)
					Prefabs->Give(name, scene);
				if (read->contains(start))
					Begin(start);
				else
					Wrong = "the package does not say where it starts";
			},
		});
	}

	Player::~Player()
	{
		Jobs::StopAll();
		Game.reset();
		Painter.Forget();
	}

	void Player::Begin(const std::string& scene)
	{
		Scene = Prefabs->Open(scene);
		Game = CreateScope<Play::Game>(*Scene,
			Play::GameOptions{ .From = From, .Prefabs = Prefabs, .Mixer = Mixer, .Saves = Saves });
		Mouse::Take(Window::Position + Window::Size * 0.5f);
	}

	bool Player::IsLoaded() const
	{
		return Game && !Waiting && Dark <= 0.0f && Painter.IsReady();
	}

	// After a picture was drawn, which is what asks for shaders and textures. Going to a scene whose things are all
	// here already shows it at once.
	void Player::Uncover(float delta)
	{
		if (Game->Entered() != std::exchange(Seen, Game->Entered()) && !Painter.IsReady())
		{
			Waiting = true;
			Waited = 0.0f;
			Dark = 1.0f;
		}
		if (Waiting)
		{
			Waited += delta;
			Waiting = !Painter.IsReady() && Waited < LongestWait;
		}
		else
			Dark = std::max(Dark - delta / FadeTime, 0.0f);
	}

	const std::string& Player::Fault() const
	{
		return Wrong;
	}

	// Escape gives the mouse back and stops the time, and a second one ends the game. Start does it on a gamepad, and goes
	// on again.
	void Player::Steer()
	{
		const bool escape = Input::IsPressed(Key_Escape);
		const bool start = Input::IsPressed(Key_GamepadStart);
		const bool lost = !Window::IsHidden && !Mouse::IsHeld();
		if (!Paused && (escape || start || lost))
		{
			Paused = true;
			Mouse::Hold(false);
		}
		else if (Paused && escape)
			Window::Close();
		else if (Paused && (start || Input::IsPressed(Button_Left)))
		{
			Paused = false;
			Mouse::Take(Window::Position + Window::Size * 0.5f);
		}
	}

	void Player::DrawText(const std::string& line, const std::string& below)
	{
		Text title(line, FONT_OPENSANS, 0, below.empty() ? 0.0f : -12.0f, 1.6f, vec4(1.0f));
		title.SetAnchor(Anchors::Center);
		title.Render();
		if (below.empty())
			return;

		Text more(below, FONT_OPENSANS, 0, 12.0f, 1.0f, vec4(0.7f, 0.7f, 0.7f, 1.0f));
		more.SetAnchor(Anchors::Center);
		more.Render();
	}

	void Player::Render()
	{
		Jobs::Pump();
		if (!Game)
		{
			if (Input::IsPressed(Key_Escape))
				Window::Close();
			if (!Wrong.empty())
				DrawText(Wrong, "Escape ends the game.");
			return;
		}
		const float delta = std::min(UI::DeltaTime(), 0.1f);
		const Play::Controls wanted = Play::Controls::Read(delta);
		Steer();
		const bool still = Paused || Waiting;
		if (Mixer)
			Mixer->SetPaused(still);
		if (!still)
		{
			Game->Wanted = wanted;
			Game->Update(delta);
		}
		Painter.Render(*Scene, Targets,
			{ .Camera = Game->View,
				.Width = static_cast<uint32_t>(Window::Size.x),
				.Height = static_cast<uint32_t>(Window::Size.y),
				.Time = Game->Time(),
				.Delta = still ? 0.0f : delta,
				.Finish = [this](RHI::Texture& picture) { Game->Draw(picture); } });
		Draw2D::DrawQuad(vec3(0.0f), Window::Size, Targets.Flat[Targets.OutputAt], vec4(1.0f));
		Uncover(delta);
		if (Dark > 0.0f)
			Draw2D::DrawQuad(vec3(0.0f), Window::Size, vec4(0.0f, 0.0f, 0.0f, Dark));

		if (Paused)
		{
			Draw2D::DrawQuad(vec3(0.0f), Window::Size, vec4(0.0f, 0.0f, 0.0f, 0.6f));
			DrawText("Paused", "Click to go on. Escape ends the game.");
		}
	}

	// However the game ends, its window is gone before somebody is told why.
	struct Program
	{
		Scope<Player> Played;

		~Program()
		{
			Played.reset();
			PluginManager::Stop();
			Renderer::Shutdown();
			Window::Shutdown();
		}
	};

	int Player::Run(PlayerOptions options)
	{
		const std::filesystem::path program = Environment::Executable();
		const std::filesystem::path home = program.parent_path();
		if (options.Package.empty())
			options.Package = std::filesystem::path(program).replace_extension(World::Package::Extension);

		const World::Package package(options.Package);
		const nlohmann::json& info = package.Info();
		const std::string title = info.value("Title", "IzEngine");
		const bool tested = !options.Picture.empty();
		if (tested)
			options.Picture = std::filesystem::absolute(options.Picture); // Windows loads no plugin by half a path.
		const std::filesystem::path data =
			tested ? options.Picture.parent_path() / "Data" : Environment::Data() / title;

		VFS::Index({ .Directory = (home / "Resources").string(), .ArchiveExtension = ".zip" });
		RHI::Shaders::SetCache(data / "Shaders");
		Program running;
		if (!Window::Initialize({ .Title = title,
				.Width = info.value("Width", 1280u),
				.Height = info.value("Height", 720u),
				.Hidden = tested,
				.Fullscreen = info.value("Fullscreen", true) })
			|| !Renderer::Initialize({ .Api = info.value("Api", 0) == 1 ? RHI::Api::DX9 : RHI::Api::DX11,
										 .VSync = info.value("VSync", true),
										 .ReadableDepth = true },
				{ .Overlay = false, .Persist = false }))
			throw std::runtime_error("this computer has no graphics card that the game can use");

		PluginManager::Start({ .Folders = { home / "Plugins" }, .Cache = data / "Plugins" });
		for (const PluginRecord* plugin : PluginManager::All())
		{
			// Whatever was packaged is needed. Without the code the game would go on, with nothing happening in it.
			if (plugin->State != PluginState::Loaded && !PluginManager::Load(plugin->Info.Name))
				throw std::runtime_error(std::format("{} could not be loaded: {}", plugin->Info.Name, plugin->Error));
		}
		Assets::ShaderParts::Load("Scene", home / "Shaders");

		running.Played = CreateScope<Player>(package, data / "Saves", !tested);
		const Player& player = *running.Played;
		Application::Listen(
			[&running](Event& event)
			{
				if (running.Played)
					running.Played->Render();
				UI::Dispatch(event);
			});

		std::optional<std::chrono::steady_clock::time_point> loaded;
		int result = 0;
		while (Window::Frame())
		{
			Renderer::Frame();
			Input::Reset();
			if (!tested)
				continue;

			const auto now = std::chrono::steady_clock::now();
			if (!player.Fault().empty())
			{
				std::cerr << player.Fault() << std::endl;
				result = 1;
				break;
			}
			if (player.IsLoaded() && !loaded)
				loaded = now;
			if (!loaded || now - *loaded < std::chrono::duration<float>(options.Seconds))
				continue;

			std::vector<uint8_t> pixels;
			uint32_t width = 0;
			uint32_t height = 0;
			std::string error = "there is no picture";
			if (!Renderer::Picture(pixels, width, height)
				|| !Assets::Images::SavePng(options.Picture, pixels, width, height, error))
			{
				std::cerr << error << std::endl;
				result = 1;
			}
			break;
		}
		return result;
	}
}
