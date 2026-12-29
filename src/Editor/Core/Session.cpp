#include "Session.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/Jobs.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	Session::Session(Scope<Render::SceneRenderer> renderer) : Code(*this), Package(*this), Painter(std::move(renderer))
	{
		Assets::Shapes::AddTo(Current.Library);
		Steps.Clear();
		SavedMark = Steps.Mark();
	}

	Session::~Session()
	{
		if (Painter)
			Painter->Forget();
		if (!Leaving)
			DropAutosave();
	}

	Render::SceneRenderer& Session::Renderer()
	{
		return *Painter;
	}

	// Where shaders of the scene's own are read from: a folder beside its file, or in the project until it has one.
	std::filesystem::path Session::ShaderFolder() const
	{
		return (File.empty() ? Project : File.parent_path()) / "Shaders";
	}

	// Takes up what was changed there, so a shader can be written while its scene is shown.
	void Session::WatchShaders(bool now)
	{
		const auto time = std::chrono::steady_clock::now();
		if (!now && time - LastShaders < std::chrono::seconds(1))
			return;

		LastShaders = time;
		if (const std::filesystem::path wanted = ShaderFolder(); wanted != ShadersFrom)
		{
			if (!ShadersFrom.empty())
				Assets::ShaderParts::Unload("Scene", ShadersFrom);

			ShadersFrom = wanted;
			Assets::ShaderParts::Load("Scene", wanted);
		}
		else
			Assets::ShaderParts::Refresh();
	}

	void Session::Update()
	{
		Jobs::Pump();
		WatchShaders();
		if (Mixer)
		{
			Mixer->SetVolume(Setting(Settings("Sound"), "Volume", 1.0f));
			Mixer->SetPaused(Running && Paused);
		}
		const double minutes = Setting(Settings("Saving"), "AutosaveMinutes", 5.0);
		const double wait = AutosaveCost < 0.03 ? std::min(minutes * 60.0, 10.0) : minutes * 60.0;
		const auto now = std::chrono::steady_clock::now();

		if (minutes > 0.0 && now - LastAutosave > std::chrono::duration<double>(wait) && !Steps.IsOpen() && !IsBusy())
			Autosave();
	}

	World::Scene& Session::Scene()
	{
		return Current;
	}

	const std::vector<EntityId>& Session::Selection() const
	{
		return Chosen;
	}

	void Session::Select(const std::vector<EntityId>& entities)
	{
		Chosen.clear();
		for (const EntityId id : entities)
		{
			if (Current.Find(id) && !IsSelected(id))
				Chosen.push_back(id);
		}
	}

	bool Session::IsSelected(EntityId id) const
	{
		return std::ranges::contains(Chosen, id);
	}

	Entity* Session::Active() const
	{
		return Chosen.empty() ? nullptr : Current.Find(Chosen.back());
	}

	void Session::ToggleSelected(EntityId id)
	{
		if (!std::erase(Chosen, id) && Current.Find(id))
			Chosen.push_back(id);
	}

	Assets::Bounds Session::Extent(EntityId id) const
	{
		Assets::Bounds whole;
		for (const EntityId below : WithChildren({ id }))
		{
			if (const Assets::Bounds part = Current.BoundsOf(*Current.Find(below)); Assets::BoundsMath::Valid(part))
				Assets::BoundsMath::Add(whole, part);
		}
		return whole;
	}

	void Session::FrameSelection()
	{
		Assets::Bounds box;
		for (const EntityId id : Chosen)
		{
			const Assets::Bounds whole = Extent(id);
			const Entity* entity = Current.Find(id);

			if (Assets::BoundsMath::Valid(whole))
				Assets::BoundsMath::Add(box, whole);
			else if (entity)
			{
				Assets::BoundsMath::Add(box, vec3(entity->World()[3]) - 1.0f);
				Assets::BoundsMath::Add(box, vec3(entity->World()[3]) + 1.0f);
			}
		}
		Frame(Assets::BoundsMath::Valid(box) ? box : Current.Bounds());
	}

	void Session::Frame(const Assets::Bounds& bounds)
	{
		if (!Assets::BoundsMath::Valid(bounds))
			return;

		const float radius = std::max(Assets::BoundsMath::Radius(bounds), 0.1f);
		View.Position = Assets::BoundsMath::Center(bounds)
			- View.Forward() * (radius / std::sin(glm::radians(View.FieldOfView) * 0.5f) * 1.1f);
	}

	void Session::FrameStart()
	{
		View = StartOf(Current, View);
	}

	// That camera, put where the scene begins.
	Camera Session::StartOf(const World::Scene& scene, Camera view)
	{
		for (const World::Component* component : scene.Of(World::CameraComponent::TypeName))
		{
			const auto& camera = *static_cast<const World::CameraComponent*>(component->Object());
			if (!camera.Start)
				continue;

			const World::Transform place = World::Transform::FromMatrix(component->Owner->World());
			view.Position = place.Position;
			view.Rotation = place.Rotation;
			return view;
		}
		const Assets::Bounds bounds = scene.Bounds();
		if (!Assets::BoundsMath::Valid(bounds))
		{
			view.Position = vec3(4.0f, 3.0f, 5.0f);
			view.LookAt(vec3(0.0f));
			return view;
		}
		const vec3 center = Assets::BoundsMath::Center(bounds);
		const float radius = Assets::BoundsMath::Radius(bounds);

		view.Position = center + vec3(0.35f, 0.30f, 0.35f) * radius;
		view.LookAt(center);
		return view;
	}

	void Session::LookFrom(const vec3& side)
	{
		const Assets::Bounds all = Current.Bounds();
		const float reach = Assets::BoundsMath::Valid(all) ? glm::length(all.Max - all.Min) * 0.5f : 10.0f;
		vec3 target = View.Position + View.Forward() * std::max(reach, 1.0f);

		if (const Entity* active = Active())
			target = vec3(active->World()[3]);

		const float distance = std::max(glm::distance(View.Position, target), 0.1f);
		View.Position = target + side * distance;
		View.LookAt(target, std::abs(side.y) > 0.5f ? vec3(0.0f, 0.0f, -side.y) : vec3(0.0f, 1.0f, 0.0f));
	}

	void Session::BeginEdit(const std::string& label, const std::vector<EntityId>& entities)
	{
		Steps.Begin(Current, label, entities, {}, Chosen);
	}

	void Session::BeginMaterialEdit(const std::string& label, const std::string& id)
	{
		Steps.Begin(Current, label, {}, { &id, 1 }, Chosen);
	}

	void Session::EndEdit()
	{
		std::erase_if(Chosen, [&](EntityId id) { return !Current.Find(id); });
		KeepSources();
		Steps.End(Current, Chosen);
	}

	// What was dragged may have gone before it could say that it is over.
	void Session::EndEdits()
	{
		while (Steps.IsOpen())
			EndEdit();
	}

	void Session::CancelEdit()
	{
		Steps.Cancel(Current);
		std::erase_if(Chosen, [&](EntityId id) { return !Current.Find(id); });
	}

	void Session::Undo()
	{
		if (Steps.CanUndo())
			Select(Steps.Undo(Current));
	}

	void Session::Redo()
	{
		if (Steps.CanRedo())
			Select(Steps.Redo(Current));
	}

	const World::History& Session::Past() const
	{
		return Steps;
	}

	void Session::ClearPast()
	{
		Steps.Clear();
		SavedMark = AutosavedMark = Steps.Mark();
	}

	bool Session::IsChanged() const
	{
		return Steps.Mark() != SavedMark;
	}

	bool Session::IsBusy() const
	{
		return Reading != nullptr;
	}

	void Session::Notify(const std::string& text, bool error)
	{
		Notify(Notice{ .Text = text, .Error = error });
	}

	void Session::Notify(Notice notice)
	{
		Log::WriteLine(notice.Error ? Channel::Error : Channel::Info, "{}", notice.Text);
		Notices.push_back(std::move(notice));
		Noticed++;

		if (Notices.size() > 200)
			Notices.erase(Notices.begin());
		if (OnNotify)
			OnNotify(Notices.back());
	}

	std::string Session::ErrorSince(size_t noticed) const
	{
		const size_t fresh = std::min(Noticed - noticed, Notices.size());
		for (size_t i = Notices.size() - fresh; i < Notices.size(); i++)
		{
			if (Notices[i].Error)
				return Notices[i].Text;
		}
		return {};
	}

	void Session::ShowPanel(const std::string& name)
	{
		UI::OpenWindow(name);
	}

	void Session::RunCommand(const std::string& name, const std::vector<std::string>& arguments)
	{
		const Command* command = Registry::Find<Command>(name);
		if (!command || !command->Run)
		{
			Notify(std::format("There is no command {}", name), true);
			return;
		}
		if (command->IsEnabled && !command->IsEnabled())
			return;

		// A copy, since a command may unload the plugin it belongs to.
		const std::function<void(const std::vector<std::string>&)> run = command->Run;
		run(arguments);
	}

	std::filesystem::path Session::ProjectFolder() const
	{
		return Project;
	}

	json& Session::Settings(const std::string& section)
	{
		json& found = Config[section];
		if (!found.is_object())
			found = json::object();
		return found;
	}
}
