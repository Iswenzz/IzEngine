#include "Batch.hpp"

#include "Commands.hpp"
#include "Engine/Assets/BlockDecoder.hpp"
#include "Engine/Assets/Images.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Play/Characters.hpp"
#include "Engine/Play/Sounds.hpp"
#include "Engine/Renderer/2D/Draw2D.hpp"
#include "Engine/Renderer/Renderer.hpp"

#include <glm/gtc/packing.hpp>

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	using Clock = std::chrono::steady_clock;

	static double Since(Clock::time_point start)
	{
		return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
	}

	vec3 Batch::VectorFrom(const json& value)
	{
		return { value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>() };
	}

	Batch::Batch(Session& session, std::filesystem::path folder, App* app)
		: Work(session), Folder(std::move(folder)), Whole(app)
	{
	}

	std::filesystem::path Batch::Resolve(const std::string& path) const
	{
		const std::filesystem::path given(path);
		return given.is_absolute() ? given : Folder / given;
	}

	Camera Batch::CameraFrom(const json& step) const
	{
		Camera camera = Work.Game() ? Work.Game()->View : Work.View;
		const auto it = step.find("camera");

		if (it == step.end())
			return camera;

		camera.FieldOfView = it->value("fov", camera.FieldOfView);
		camera.Near = it->value("near", camera.Near);
		camera.Far = it->value("far", camera.Far);

		if (it->contains("position"))
			camera.Position = VectorFrom((*it)["position"]);
		if (it->contains("target"))
			camera.LookAt(VectorFrom((*it)["target"]));
		else if (it->contains("forward"))
			camera.LookAt(camera.Position + VectorFrom((*it)["forward"]));
		return camera;
	}

	static Render::RenderSettings SettingsFrom(const json& step, json& result)
	{
		Render::RenderSettings settings;
		if (const auto it = step.find("settings"); it != step.end())
		{
			const std::vector<std::string> refused =
				Properties::WriteAll(Render::RenderSettings::Describe(), &settings, *it);
			if (!refused.empty())
				throw std::runtime_error(std::format("unknown setting {}", refused.front()));

			result["settings"] = Properties::ReadAll(Render::RenderSettings::Describe(), &settings);
		}
		return settings;
	}

	RHI::Format Batch::Draw(const json& step, std::vector<uint8_t>& pixels, json& result)
	{
		Render::ViewSetup setup;
		setup.Settings = SettingsFrom(step, result);
		setup.Camera = CameraFrom(step);
		setup.Width = step.value("width", 1920u);
		setup.Height = step.value("height", 1080u);
		setup.Time = step.value("time", 10.0f);

		if (step.value("selected", false))
			setup.Selected = Work.Selection();
		if (Play::Game* game = Work.Game())
			setup.Finish = [game](RHI::Texture& picture) { game->Draw(picture); };

		RHI::Format format = RHI::Format::Unknown;
		const Clock::time_point start = Clock::now();

		if (!Work.Renderer().Shoot(Work.Shown(), setup, pixels, format))
			throw std::runtime_error("nothing was drawn");

		result["ms"] = Since(start);
		result["drawn"] = Work.Renderer().Stats.Visible;
		result["triangles"] = Work.Renderer().Stats.Triangles;
		result["width"] = setup.Width;
		result["height"] = setup.Height;

		if (format == RHI::Format::RGBA8)
		{
			for (size_t i = 3; i < pixels.size(); i += 4)
				pixels[i] = 255;
		}
		return format;
	}

	json Batch::Shoot(const json& step)
	{
		json result;
		std::vector<uint8_t> pixels;
		const RHI::Format format = Draw(step, pixels, result);
		const uint32_t width = result["width"];
		const uint32_t height = result["height"];
		const std::filesystem::path out = Resolve(step.at("out").get<std::string>());
		std::error_code code;

		std::filesystem::create_directories(out.parent_path(), code);
		if (format == RHI::Format::RGBA8)
		{
			std::string error;
			if (!Assets::Images::SavePng(out, pixels, width, height, error))
				throw std::runtime_error(error);
			return result;
		}
		// Linear light, for comparing with another renderer: a portable float map, bottom row first.
		if (format != RHI::Format::RGBA16F)
			throw std::runtime_error("an unexpected picture format");

		std::ofstream file(out, std::ios::binary | std::ios::trunc);
		file << std::format("PF\n{} {}\n-1.0\n", width, height);
		const auto* halves = reinterpret_cast<const uint16_t*>(pixels.data());
		std::vector<float> row(static_cast<size_t>(width) * 3);

		for (uint32_t y = height; y-- > 0;)
		{
			for (uint32_t x = 0; x < width; x++)
			{
				for (uint32_t c = 0; c < 3; c++)
					row[x * 3 + c] = glm::unpackHalf1x16(halves[(static_cast<size_t>(y) * width + x) * 4 + c]);
			}
			file.write(reinterpret_cast<const char*>(row.data()),
				static_cast<std::streamsize>(row.size() * sizeof(float)));
		}
		if (!file.flush())
			throw std::runtime_error("could not write the picture");
		return result;
	}

	json Batch::Picture(const json& step)
	{
		if (!Whole)
			throw std::runtime_error("this script has no window");

		const int count = step.value("frames", 30);
		for (int i = 0; i < count; i++)
			Whole->Frame();

		std::vector<uint8_t> pixels;
		uint32_t width = 0;
		uint32_t height = 0;
		std::string error;

		if (!IzEngine::Renderer::Picture(pixels, width, height))
			throw std::runtime_error("the window has no picture");

		for (size_t i = 3; i < pixels.size(); i += 4)
			pixels[i] = 255;

		const std::filesystem::path out = Resolve(step.at("out").get<std::string>());
		std::error_code code;

		std::filesystem::create_directories(out.parent_path(), code);
		if (!Assets::Images::SavePng(out, pixels, width, height, error))
			throw std::runtime_error(error);
		return {};
	}

	// With "to", a second camera, it flies there and back.
	json Batch::Measure(const json& step)
	{
		json result;
		Render::ViewSetup setup;

		setup.Settings = SettingsFrom(step, result);
		setup.Camera = CameraFrom(step);
		setup.Width = step.value("width", 1920u);
		setup.Height = step.value("height", 1080u);

		RHI::Device& device = Work.Renderer().Device();
		Render::ViewTargets view;
		const auto frame = [&](float time)
		{
			setup.Time = time;
			setup.Delta = 1.0f / 60.0f;
			device.BeginFrame();
			Work.Renderer().Render(Work.Shown(), view, setup);
			device.EndFrame();
		};
		for (int i = 0; i < 60 || !Work.Renderer().IsReady(); i++)
		{
			frame(0.0f);
			Work.Renderer().Finish();

			if (i > 600)
				throw std::runtime_error("the scene never became ready");
		}
		const int count = std::max(step.value("frames", 300), 1);
		std::vector<double> times;
		std::vector<uint8_t> last;

		// The card works in order: once this one pixel can be read, the whole frame is through.
		const Ref<RHI::Texture> mark =
			device.CreateTexture({ .Use = RHI::TextureUse_Sampled | RHI::TextureUse_Target });
		std::map<std::string, double> passes;
		const Camera from = setup.Camera;
		const Camera to = step.contains("to") ? CameraFrom({ { "camera", step["to"] } }) : from;

		for (int i = 0; i < count; i++)
		{
			const float way = 1.0f - std::abs(1.0f - 2.0f * static_cast<float>(i) / static_cast<float>(count));
			setup.Camera.Position = glm::mix(from.Position, to.Position, way);
			setup.Camera.Rotation = glm::slerp(from.Rotation, to.Rotation, way);

			const Clock::time_point start = Clock::now();
			frame(static_cast<float>(i) / 60.0f);
			if (const Ref<RHI::Readback> back = device.Read(*mark))
				back->Read(last, true);

			times.push_back(Since(start));
			for (const RHI::TimerResult& timer : device.Timers())
				passes[timer.Name] += timer.Milliseconds / count;
		}
		std::ranges::sort(times);
		result["median"] = times[times.size() / 2];
		result["p99"] = times[std::min(times.size() - 1, times.size() * 99 / 100)];
		result["longest"] = times.back();
		result["passes"] = passes;
		result["visible"] = Work.Renderer().Stats.Visible;
		result["calls"] = Work.Renderer().Stats.DrawCalls;
		result["triangles"] = Work.Renderer().Stats.Triangles;
		return result;
	}

	json Batch::Standing() const
	{
		const Play::Game& game = *Work.Game();
		const auto numbers = [](const vec3& value) { return json{ value.x, value.y, value.z }; };
		json out = { { "time", game.Time() }, { "eyes", numbers(game.View.Position) },
			{ "forward", numbers(game.View.Forward()) } };

		Play::Characters* characters = game.Find<Play::Characters>();
		if (const Play::Character* player = characters ? characters->Player(game) : nullptr)
		{
			out["player"] = player->Entity;
			out["position"] = numbers(player->Position);
			out["velocity"] = numbers(player->Velocity);
			out["onGround"] = player->OnGround;
			out["crouched"] = player->IsCrouched;
		}
		if (const Play::Sounds* sounds = game.Find<Play::Sounds>())
			out["hears"] = sounds->Heard();
		if (const std::optional<Physics::RayHit> hit = game.Space
				? game.Space->Trace(game.View.Position, game.View.Position + game.View.Forward() * game.View.Far,
					  game.Player() ? game.Player()->Id : 0)
				: std::nullopt)
		{
			const Entity* seen = game.Scene().Find(hit->Owner);
			out["looksAt"] = { { "entity", hit->Owner }, { "name", seen ? seen->Name : "" },
				{ "distance", hit->Distance } };
		}
		return out;
	}

	// Time goes on only with Act, always as fast as it can.
	json Batch::Play(const json& step)
	{
		if (const std::string refusal = Work.Code.Refusal(); !refusal.empty())
			throw std::runtime_error(refusal);

		Work.StartGame(step.contains("camera") ? std::optional(CameraFrom(step)) : std::nullopt);
		Work.Paused = true;
		return Standing();
	}

	json Batch::Act(const json& step)
	{
		Play::Game* game = Work.Game();
		if (!game)
			throw std::runtime_error("nothing is played");

		const auto pair = [&](const char* name)
		{
			const auto it = step.find(name);
			return it != step.end() ? vec2(it->at(0).get<float>(), it->at(1).get<float>()) : vec2(0.0f);
		};
		Play::Controls wanted;
		wanted.Move = pair("move");
		wanted.Look = pair("look");
		wanted.Jump = step.value("jump", false);
		wanted.Crouch = step.value("crouch", false);
		wanted.Sprint = step.value("sprint", false);
		for (const std::string& action : step.value("actions", std::vector<std::string>()))
		{
			if (!Play::Actions::Find(action))
				throw std::runtime_error(std::format("there is no action {}", action));
			wanted.Actions.insert(action);
		}
		if (const float length = glm::length(wanted.Move); length > 1.0f)
			wanted.Move /= length;

		constexpr float frame = 1.0f / 60.0f;
		const float seconds = std::clamp(step.value("seconds", 0.5f), 0.0f, 60.0f);
		game->Wanted = wanted;
		for (int i = 0; i < std::max(static_cast<int>(std::lround(seconds / frame)), 1); i++)
			game->Update(frame);

		game->Wanted = {};
		return Standing();
	}

	void Batch::BuildCode()
	{
		const size_t noticed = Work.Noticed;
		if (!Work.Code.Exists())
			Work.Code.Create();
		Work.Code.Build();
		if (!Work.Code.IsBuilding())
			throw std::runtime_error(Work.ErrorSince(noticed));
	}

	// How the last build of the game's code went, and what it added.
	json Batch::Coded() const
	{
		const CodeReport& report = Work.Code.Last();
		json types = json::array();
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (type->Plugin == "Game")
				types.push_back(type->Name);
		}
		return { { "folder", Work.Code.Folder().string() }, { "good", report.Good }, { "errors", report.Errors },
			{ "warnings", report.Warnings }, { "seconds", report.Seconds }, { "components", types } };
	}

	json Batch::Describe() const
	{
		World::Scene& scene = Work.Scene();
		json types = json::object();

		scene.Each(
			[&](Entity& entity)
			{
				for (const World::ComponentPtr& component : entity.Components())
					types[component->Type()] = types.value(component->Type(), 0) + 1;
			});
		json assets = json::object();
		for (const char* kind : { "Texture", "Material", "Mesh", "Sound", "Bake", "Attachment" })
			assets[kind] = scene.Library.Ids(kind).size();

		const Assets::Bounds box = scene.Bounds();
		json out = { { "name", scene.Name }, { "entities", scene.Count() }, { "components", types },
			{ "assets", assets }, { "bytes", scene.Library.Bytes() }, { "changed", Work.IsChanged() },
			{ "selected", Work.Selection() } };

		if (Assets::BoundsMath::Valid(box))
			out["bounds"] = { { box.Min.x, box.Min.y, box.Min.z }, { box.Max.x, box.Max.y, box.Max.z } };

		const vec3 at = Work.View.Position;
		const vec3 to = Work.View.Forward();

		out["camera"] = { { "position", { at.x, at.y, at.z } }, { "forward", { to.x, to.y, to.z } } };
		return out;
	}

	void Batch::Settle(size_t noticed)
	{
		while (Jobs::IsBusy())
		{
			if (Whole)
				Whole->Frame();
			else
				Work.Update();
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		Work.Update();
		if (const std::string error = Work.ErrorSince(noticed); !error.empty())
			throw std::runtime_error(error);
	}

	// Enabled is no property of its own: every component can be switched off.
	static bool SetField(World::Component& component, const std::string& name, const json& value)
	{
		if (name == "Enabled" && value.is_boolean())
		{
			component.Enabled = value.get<bool>();
			return true;
		}
		const World::ComponentType* type = World::ComponentTypes::Find(component.Type());
		const Property* property = type ? Properties::Find(type->Properties, name) : nullptr;
		return property && Properties::Write(*property, component.Object(), value);
	}

	json Batch::Step(const json& step)
	{
		const std::string what = step.at("do").get<std::string>();
		const auto settle = [this, noticed = Work.Noticed] { Settle(noticed); };
		const auto find = [&](const char* key) -> Entity&
		{
			const json& value = step.at(key);
			Entity* entity = value.is_string() ? Work.Scene().FindByName(value.get<std::string>())
											   : Work.Scene().Find(value.get<EntityId>());

			if (!entity)
				throw std::runtime_error(std::format("there is no entity {}", value.dump()));
			return *entity;
		};

		if (what == "new")
		{
			step.value("level", false) ? Work.NewScene() : Work.NewEmptyScene();
			return Describe();
		}
		if (what == "open")
		{
			Work.Open(Resolve(step.at("path").get<std::string>()), step.value("add", false));
			settle();
			return Describe();
		}
		if (what == "import")
		{
			ImportRequest request;
			request.Path = step.value("path", "");
			request.Options = step.value("options", json::object());
			Work.Import(step.at("importer").get<std::string>(), request, step.value("add", false));
			settle();
			return Describe();
		}
		if (what == "save")
		{
			if (!Work.Save(Resolve(step.at("path").get<std::string>())))
				throw std::runtime_error("not saved");
			return {};
		}
		if (what == "export")
		{
			ExportRequest request;
			request.Path = Resolve(step.at("path").get<std::string>());
			request.Options = step.value("options", json::object());
			Work.Export(step.at("exporter").get<std::string>(), request);
			settle();
			return {};
		}
		if (what == "package")
		{
			Work.Package.Make(Resolve(step.at("path").get<std::string>()), step.value("options", json::object()));
			settle();
			return { { "program", Work.Package.Last().generic_string() } };
		}
		if (what == "command")
		{
			Work.RunCommand(step.at("name").get<std::string>(), step.value("arguments", std::vector<std::string>()));
			settle();
			return Describe();
		}
		if (what == "code")
		{
			BuildCode();
			while (Work.Code.IsBuilding())
			{
				Work.Update();
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
			return Coded();
		}
		if (what == "play")
			return Play(step);
		if (what == "act")
			return Act(step);
		if (what == "stop")
		{
			Work.StopGame();
			return Describe();
		}
		if (what == "describe")
			return Describe();
		if (what == "shot")
			return Shoot(step);
		if (what == "picture")
			return Picture(step);
		if (what == "frames")
		{
			if (!Whole)
				throw std::runtime_error("this script has no window");

			Whole->Look().View().TakeLongest();
			for (int i = 0; i < step.value("count", 1); i++)
				Whole->Frame();
			return { { "longest", Whole->Look().View().TakeLongest() } };
		}
		if (what == "measure")
			return Measure(step);
		if (what == "camera")
		{
			Work.View = CameraFrom(step);
			return Describe();
		}
		if (what == "select")
		{
			std::vector<EntityId> ids;
			for (const json& item : step.at("entities"))
			{
				const Entity* entity = item.is_string() ? Work.Scene().FindByName(item.get<std::string>())
														: Work.Scene().Find(item.get<EntityId>());
				if (entity)
					ids.push_back(entity->Id);
			}
			Work.Select(ids);
			return { { "selected", Work.Selection() } };
		}
		if (what == "pick")
		{
			Render::ViewSetup setup;
			setup.Camera = CameraFrom(step);
			setup.Width = step.value("width", 1920u);
			setup.Height = step.value("height", 1080u);

			const json& area = step.at("area");
			const std::vector<EntityId> found = Work.Renderer().Pick(Work.Scene(), setup,
				{ area.at(0).get<int>(), area.at(1).get<int>(), area.at(2).get<int>(), area.at(3).get<int>() }, true);
			json names = json::array();

			for (const EntityId id : found)
				names.push_back(Work.Scene().Find(id)->Name);

			Work.Select(found);
			return { { "ids", found }, { "names", names } };
		}
		if (what == "set")
		{
			Entity& entity = find("entity");
			World::Component* component = entity.Find(step.at("component").get<std::string>());
			const std::string name = step.at("property").get<std::string>();
			if (!component)
				throw std::runtime_error("there is no such component");

			Work.BeginEdit(std::format("Edit {}", name), { entity.Id });
			const bool good = SetField(*component, name, step.at("value"));
			Work.Scene().Changed(*component);
			Work.EndEdit();

			if (!good)
				throw std::runtime_error(std::format("{} was refused", name));
			return {};
		}
		if (what == "create")
		{
			const std::string shape = step.value("shape", "");
			Work.BeginEdit("Create", {});
			Entity& entity = shape.empty() ? Work.Create(step.value("name", "Entity"), step.value("component", ""))
										   : Work.CreateShape(shape);
			entity.Name = step.value("name", entity.Name);
			World::Transform place;
			place.Position = VectorFrom(step.value("position", json{ 0, 0, 0 }));
			place.Rotation = glm::quat(glm::radians(VectorFrom(step.value("angles", json{ 0, 0, 0 }))));
			place.Scale = VectorFrom(step.value("scale", json{ 1, 1, 1 }));
			entity.SetLocal(place);

			const std::string wanted = step.value("component", World::MeshComponent::TypeName);
			World::Component* component = entity.Find(wanted);
			if (!component && step.contains("component"))
				component = entity.Add(World::ComponentTypes::Create(wanted));
			for (const auto& [name, value] : step.value("set", json::object()).items())
			{
				if (!component || !SetField(*component, name, value))
					throw std::runtime_error(std::format("{} was refused", name));

				Work.Scene().Changed(*component);
			}
			const EntityId id = entity.Id;
			Work.EndEdit();
			return { { "id", id } };
		}
		if (what == "place")
		{
			Entity& entity = find("entity");
			World::Transform place = entity.Local();

			if (step.contains("position"))
				place.Position = VectorFrom(step["position"]);
			if (step.contains("angles"))
				place.Rotation = glm::quat(glm::radians(VectorFrom(step["angles"])));
			if (step.contains("scale"))
				place.Scale = VectorFrom(step["scale"]);

			Work.BeginEdit("Move", { entity.Id });
			entity.SetLocal(place);
			Work.EndEdit();
			return {};
		}
		if (what == "material")
		{
			Work.EditMaterial(step.at("id").get<std::string>(), step.at("property").get<std::string>(),
				step.at("value"));
			return {};
		}
		if (what == "undo" || what == "redo")
		{
			for (int i = 0; i < step.value("times", 1); i++)
				what == "undo" ? Work.Undo() : Work.Redo();
			return Describe();
		}
		if (what == "plugin")
		{
			const std::string name = step.at("name").get<std::string>();
			const std::string action = step.at("action").get<std::string>();
			const int times = step.value("times", 1);

			for (int i = 0; i < times; i++)
			{
				const bool good = action == "load" ? PluginManager::Load(name)
					: action == "unload"		   ? PluginManager::Unload(name)
												   : PluginManager::Reload(name);
				const PluginRecord* record = PluginManager::Find(name);

				if (!good)
					throw std::runtime_error(
						std::format("{} {}: {}", action, name, record ? record->Error : "not found"));
			}
			return {};
		}
		if (what == "plugins")
		{
			json out = json::array();
			for (const PluginRecord* record : PluginManager::All())
				out.push_back({ { "name", record->Info.Name }, { "version", record->Info.Version },
					{ "state",
						record->State == PluginState::Loaded	   ? "loaded"
							: record->State == PluginState::Failed ? "failed"
																   : "off" },
					{ "error", record->Error }, { "loads", record->Loads } });
			return { { "plugins", out } };
		}
		if (what == "unpack")
		{
			const Assets::Library& library = Work.Scene().Library;
			int count = 0;

			for (const std::string& id : library.Ids())
			{
				const Ref<Assets::Texture> texture = library.FindTexture(id);
				count += texture && Assets::BlockDecoder::Unpack(*texture);
			}
			return { { "unpacked", count } };
		}
		if (what == "restore")
		{
			if (!Work.Renderer().Device().Restore(true))
				throw std::runtime_error("the device did not come back");
			return { { "generation", Work.Renderer().Device().Generation } };
		}
		if (what == "left")
		{
			const std::vector<LeftWork> left = Work.FindLeftWork();
			json copies = json::array();

			for (const LeftWork& item : left)
				copies.push_back({ { "file", item.File.string() }, { "when", item.When } });
			if (step.value("offer", false) && Whole)
				Whole->Begin();
			if (step.value("recover", false) && !left.empty())
			{
				Work.Recover(left.front());
				settle();
			}
			json result = Describe();
			result["left"] = copies;
			result["asking"] = Work.IsAsking && Work.IsAsking();
			return result;
		}
		if (what == "ids")
			return { { "ids", Work.Scene().Library.Ids(step.value("kind", "")) } };
		throw std::runtime_error(std::format("there is no step {}", what));
	}

	int Batch::Run(const std::filesystem::path& script, const std::filesystem::path& report)
	{
		std::ifstream file(script, std::ios::binary);
		const json text = json::parse(file, nullptr, false, true);

		if (!text.is_object() || !text.contains("steps"))
		{
			std::cerr << std::format("{} is not a script\n", script.string());
			return 1;
		}
		const std::filesystem::path project =
			std::filesystem::absolute(text.value("project", std::filesystem::absolute(script).parent_path().string()));
		std::vector<std::filesystem::path> folders;

		for (const json& folder : text.value("plugins", json::array()))
			folders.emplace_back(folder.get<std::string>());

		RHI::DeviceDesc desc;
		desc.Api = text.value("api", "dx11") == "dx9" ? RHI::Api::DX9 : RHI::Api::DX11;
		desc.Software = text.value("software", false);
		desc.Debug = text.value("debug", false);
		desc.ReadableDepth = true;

		Scope<App> app;
		Scope<RHI::Device> own;
		Scope<Session> bare;

		if (text.contains("window"))
		{
			AppOptions options;
			options.Project = project;
			options.Plugins = folders;
			options.Safe = !text.value("load", true);
			options.Window.Hidden = true;
			options.Window.Width = text["window"].at(0).get<uint32_t>();
			options.Window.Height = text["window"].at(1).get<uint32_t>();
			options.Device = desc;
			app = CreateScope<App>(options);
		}
		else
		{
			own = RHI::Device::Create(desc);
			if (!own)
			{
				std::cerr << "no graphics device\n";
				return 1;
			}
			App::FindResources();
			Draw2D::Initialize(*own);
			bare = CreateScope<Session>(CreateScope<Render::SceneRenderer>(*own));
			bare->Project = project;
			bare->Config = text.value("config", json::object());
			bare->KeepsConfig = false;
			Commands::Register(*bare);

			PluginOptions options;
			options.Folders = folders;
			options.Cache = project / "PluginCache";
			options.Editor = bare.get();
			options.Leaving = [&](const std::string& plugin)
			{
				bare->Shelve(plugin);
				bare->Renderer().Forget();
			};
			options.Arrived = [&](const std::string&) { bare->Unshelve(); };
			PluginManager::Start(std::move(options));

			if (text.value("load", true))
				PluginManager::LoadAll();
		}
		Session& session = app ? app->Work() : *bare;
		for (const Notice& notice : session.Notices)
			std::cerr << notice.Text << '\n';

		RHI::Device& device = session.Renderer().Device();
		json out = { { "device", device.Caps.Adapter }, { "validated", device.Caps.Validated },
			{ "steps", json::array() } };
		int failed = 0;
		std::mutex guard;
		std::vector<std::string> errors;

		Log::Listen(
			[&](const std::string& line)
			{
				OutputLog::Hear(line);
				const std::scoped_lock lock(guard);
				if (line.starts_with("[Error]"))
					errors.push_back(line.substr(8, line.find_last_not_of('\n') - 7));
			});
		{
			Batch batch(session, project, app.get());
			for (const json& step : text["steps"])
			{
				json result;
				const Clock::time_point start = Clock::now();

				try
				{
					result = batch.Step(step);
					if (!result.is_object())
						result = json::object();
					result["ok"] = true;
				}
				catch (const std::exception& e)
				{
					result = { { "ok", false }, { "error", e.what() } };
				}
				std::vector<std::string> messages = device.Messages();
				{
					const std::scoped_lock lock(guard);
					messages.insert(messages.end(), errors.begin(), errors.end());
					errors.clear();
				}
				if (!messages.empty())
				{
					result["messages"] = messages;
					result["ok"] = false;
				}
				if (step.value("fails", false))
					result["ok"] = !result["ok"].get<bool>();

				result["do"] = step.value("do", "");
				result["total"] = Since(start);
				failed += result["ok"].get<bool>() ? 0 : 1;
				std::cout << result.dump() << std::endl;
				out["steps"].push_back(std::move(result));
			}
			Log::Listen({});
			if (bare)
			{
				PluginManager::Stop();
				Commands::Remove();
				Draw2D::Shutdown();
			}
			bare.reset();
			app.reset();
		}
		out["failed"] = failed;
		if (!report.empty())
			std::ofstream(report, std::ios::binary | std::ios::trunc) << out.dump(1, '\t') << '\n';
		return failed;
	}
}
