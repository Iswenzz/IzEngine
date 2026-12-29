#pragma once
#include "GameCode.hpp"
#include "GamePackage.hpp"

#include "Engine/Play/Game.hpp"
#include "Engine/Plugins/Editor.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"
#include "Engine/Scene/History.hpp"

namespace IzEngine::Editor
{
	struct Notice
	{
		std::string Text;
		bool Error = false;
		std::vector<std::pair<std::string, std::function<void()>>>
			Actions;				 // What the user may do about it, as buttons.
		std::function<bool()> Holds; // There is no need to tell it any longer once this is no longer so.
	};

	enum class GizmoTool : int
	{
		Select,
		Move,
		Rotate,
		Scale,
	};

	struct GizmoOptions
	{
		GizmoTool Tool = GizmoTool::Move;
		bool Local = false;
		bool SnapMove = true;
		bool SnapRotate = true;
		bool SnapScale = true;
		float MoveStep = 0.25f;
		float RotateStep = 10.0f;
		float ScaleStep = 0.25f;
		GizmoTool Carry = GizmoTool::Select; // From a command: the selection follows the mouse until a click or Enter.
	};

	struct Hit
	{
		World::EntityId Id = 0;
		float Distance = 0.0f;
	};

	struct LeftWork
	{
		std::filesystem::path Copy;
		std::filesystem::path File;
		std::string When;
		std::chrono::system_clock::time_point Written;
	};

	// AskUnsaved runs the action when the answer allows it. The question goes away unanswered once it no longer holds.
	// AskCode is for code that came with somebody else's scene: whether to build it, or to go on without it if that is
	// possible.
	class Session : public IEditor
	{
	public:
		static constexpr Render::RenderSettings PlainLook = { .Grid = true };

		Camera View;
		Render::RenderSettings Look = PlainLook;
		GizmoOptions Handles;
		float Speed = 1.0f;
		bool GameView = false;
		bool ShowStatistics = false;
		bool ShowHandles = true;
		bool Paused = false; // The game that runs, if one does.
		std::filesystem::path File;
		std::vector<Notice> Notices;
		size_t Noticed = 0;
		size_t Cancelled = 0;
		nlohmann::json Config = nlohmann::json::object();
		std::filesystem::path Project;
		std::function<void(std::function<void()> action, std::function<bool()> holds)> AskUnsaved;
		std::function<bool()> IsAsking;
		std::function<void(const Notice& notice)> OnNotify;
		std::function<void(const std::string& question, std::function<void(const std::filesystem::path&)> action)>
			AskFile; // The question is "Open", "Add", "Save" or "Package".
		std::function<void(const std::string& then, std::function<void()> build, std::function<void()> without)>
			AskCode;
		std::function<void()> SceneReplaced;
		GameCode Code;
		GamePackage Package;
		bool IsHeard = false;	 // Whether sounds come out of the speakers.
		bool KeepsConfig = true; // Not for a script, which brings settings of its own.

		explicit Session(Scope<Render::SceneRenderer> renderer);
		~Session() override;

		Render::SceneRenderer& Renderer();
		void Update();

		World::Scene& Scene() override;
		const std::vector<World::EntityId>& Selection() const override;
		void Select(const std::vector<World::EntityId>& entities) override;
		void FrameSelection() override;
		void BeginEdit(const std::string& label, const std::vector<World::EntityId>& entities) override;
		void EndEdit() override;
		void EndEdits();
		void CancelEdit();
		void OpenImport(const std::string& importer, const ImportRequest& request, bool add = false) override;
		bool IsChanged() const override;
		void Export(const std::string& exporter, const ExportRequest& request) override;
		void Notify(const std::string& text, bool error = false) override;
		void Notify(Notice notice);
		std::string ErrorSince(size_t noticed) const;
		void ShowPanel(const std::string& name) override;
		void RunCommand(const std::string& name, const std::vector<std::string>& arguments = {}) override;
		std::filesystem::path ProjectFolder() const override;
		nlohmann::json& Settings(const std::string& section) override;

		bool IsSelected(World::EntityId id) const;
		World::Entity* Active() const;
		void ToggleSelected(World::EntityId id);
		void Frame(const Assets::Bounds& bounds);
		void FrameStart();
		static Camera StartOf(const World::Scene& scene, Camera view = {});

		void LookFrom(const vec3& side);

		void NewScene();
		void NewEmptyScene();
		void Open(const std::filesystem::path& path, bool add = false);
		void Import(const std::string& importer, ImportRequest request, bool add);
		void Reload();
		bool CanReload() const;
		bool Save(const std::filesystem::path& path);
		bool SavePrefab(const std::filesystem::path& path, const std::vector<World::EntityId>& entities);
		bool IsBusy() const;
		void Shelve(const std::string& plugin);
		void Unshelve();

		void Undo();
		void Redo();
		const World::History& Past() const;
		void ClearPast();

		World::Entity& Create(const std::string& name, const std::string& component = {});
		World::Entity& CreateShape(const std::string& shape);
		void DeleteSelected();
		void DuplicateSelected();
		void CopySelected();
		void Paste();
		bool CanPaste() const;
		void GroupSelected();
		bool Move(const std::vector<World::EntityId>& entities, World::EntityId parent, World::EntityId before);
		void SetVisible(const std::vector<World::EntityId>& entities, bool visible);
		void SetLocked(const std::vector<World::EntityId>& entities, bool locked);
		void Rename(World::EntityId id, const std::string& name);
		std::optional<Hit> Trace(const vec3& from, const vec3& direction,
			const std::unordered_set<World::EntityId>& ignored = {}) const;
		void DropToFloor();
		void EditMaterial(const std::string& id, const std::string& property, const nlohmann::json& value);
		std::string NewMaterial(const std::string& base = {});
		void BeginMaterialEdit(const std::string& label, const std::string& id);

		std::vector<World::EntityId> TopSelected() const;
		std::vector<World::EntityId> Topmost(const std::vector<World::EntityId>& entities) const;
		std::vector<World::EntityId> WithChildren(const std::vector<World::EntityId>& entities) const;
		Assets::Bounds Extent(World::EntityId id) const;

		std::string SceneName() const;
		void StartGame(const std::optional<Camera>& from = {});
		void BuildAndStart(const std::optional<Camera>& from = {});
		void WithCode(const std::string& then, std::function<void()> action, bool needed);
		void StopGame();
		void Listen(const std::string& sound);
		bool IsListening(const std::string& sound) const;
		Play::Game* Game() const;
		World::Scene& Shown();

		std::filesystem::path AutosaveFile() const;
		void Autosave();
		void Leave();
		std::vector<LeftWork> FindLeftWork() const;
		void Recover(const LeftWork& left);
		static void Discard(const LeftWork& left);
		void LoadConfig();
		void SaveConfig();
		template <typename T>
		static T Setting(const nlohmann::json& section, const char* name, T fallback)
		{
			const auto it = section.find(name);
			if (it == section.end())
				return fallback;

			try
			{
				return it->template get<T>();
			}
			catch (const nlohmann::json::exception&)
			{
				return fallback;
			}
		}
		static std::filesystem::path HomeFolder();
		void WatchShaders(bool now = false);
		std::filesystem::path ShaderFolder() const;

	private:
		void OpenMixer();

		Scope<Render::SceneRenderer> Painter;
		World::Scene Current;
		Ref<Play::ShapeStore> Shapes = CreateRef<Play::ShapeStore>();
		Ref<Play::PrefabStore> Prefabs = CreateRef<Play::PrefabStore>();
		Ref<Audio::Mixer> Mixer;
		Scope<Audio::Voice> Preview;
		std::string Previewed;
		Scope<World::Scene> Copied;
		Scope<Play::Game> Running;
		World::History Steps;
		std::vector<World::EntityId> Chosen;
		std::string Clipboard;
		uint64_t SavedMark = 0;
		std::optional<LeftWork> Recovered;
		uint64_t AutosavedMark = 0;
		bool Leaving = false;
		std::chrono::steady_clock::time_point LastAutosave = std::chrono::steady_clock::now();
		double AutosaveCost = 0.0;
		Ref<Job> Reading;
		std::deque<std::function<void()>> Waiting;
		uint64_t Wanted = 0; // Counts the scenes asked for in place of the open one: only the last is wanted.
		std::vector<std::weak_ptr<World::Scene>> Coming;
		std::filesystem::path ShadersFrom;
		std::chrono::steady_clock::time_point LastShaders;
		std::vector<World::SceneSource> Brought; // Every source whose assets are here, an undone import's too.

		std::string SourceName(std::string wish, bool add) const;
		void Replace(World::Scene& fresh);
		void StartFrom(World::Scene& fresh);
		void Join(World::Scene& scene, const std::string& label);
		void CallOff();
		void Expect(const Ref<World::Scene>& scene);
		void TakeTurn(bool add, const std::function<void(uint64_t since)>& start);
		void NextTurn();
		void TakePlace(const Ref<World::Scene>& scene, const std::filesystem::path& file, uint64_t since,
			const std::optional<LeftWork>& left = {});
		void StartImport(const std::string& importer, ImportRequest request, bool add, uint64_t since);
		void StartOpen(const Ref<World::Scene>& scene, const std::filesystem::path& path, bool add,
			const std::optional<LeftWork>& left, uint64_t since);
		void Tell(const std::filesystem::path& path, const std::vector<std::string>& problems);
		void MakeRoom(World::Scene& scene) const;
		void KeepSources();
		void DropAutosave() const;
	};
}
