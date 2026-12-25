#pragma once
#include "Command.hpp"
#include "Scene.hpp"

namespace IzEngine
{
	enum class DockSide : int
	{
		Center,
		Left,
		Right,
		Bottom,
		Floating,
	};

	class IEditor;

	class Panel
	{
	public:
		using Kind = Panel;

		std::string Name;
		std::string Title;
		std::string Icon;
		DockSide Side = DockSide::Right;
		bool Open = true;

		virtual ~Panel() = default;
		virtual void Draw(IEditor& editor) = 0;
	};

	class SettingsPage
	{
	public:
		using Kind = SettingsPage;

		std::string Name;

		virtual ~SettingsPage() = default;
		virtual void Draw(IEditor& editor) = 0;
	};

	struct OverlayContext
	{
		vec2 Min = vec2(0.0f);
		vec2 Size = vec2(0.0f);
		mat4 ViewProjection = mat4(1.0f);
		vec3 Eye = vec3(0.0f);
	};

	class Overlay
	{
	public:
		using Kind = Overlay;

		std::string Name;
		bool Enabled = true;

		virtual ~Overlay() = default;
		virtual void Draw(IEditor& editor, const OverlayContext& context) = 0;
	};

	// The parts of the Editor a plugin may use, all on the main thread. What changes between BeginEdit and EndEdit is one
	// step of undo.
	class IEditor
	{
	public:
		virtual ~IEditor() = default;

		virtual World::Scene& Scene() = 0;
		virtual const std::vector<World::EntityId>& Selection() const = 0;
		virtual void Select(const std::vector<World::EntityId>& entities) = 0;
		virtual void FrameSelection() = 0;
		virtual void BeginEdit(const std::string& label, const std::vector<World::EntityId>& entities) = 0;
		virtual void EndEdit() = 0;
		// In place of the open scene, asking about unsaved work first, or added to it.
		virtual void OpenImport(const std::string& importer, const ImportRequest& request, bool add = false) = 0;
		virtual bool IsChanged() const = 0;
		virtual void Export(const std::string& exporter, const ExportRequest& request) = 0;
		virtual void Notify(const std::string& text, bool error = false) = 0;
		virtual void ShowPanel(const std::string& name) = 0;
		virtual void RunCommand(const std::string& name, const std::vector<std::string>& arguments = {}) = 0;
		virtual std::filesystem::path ProjectFolder() const = 0;
		virtual nlohmann::json& Settings(const std::string& section) = 0;
	};
}
