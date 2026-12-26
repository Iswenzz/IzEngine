#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine
{
	// Where a window goes in a program whose windows dock.
	enum class DockSide : int
	{
		None, // Where its Placement puts it, as over a game.
		Center,
		Left,
		Right,
		RightTop,
		Bottom,
		Floating,
	};

	// A window of the interface, whether over a game or in an editor.
	class API Frame : public IObject, public Placement
	{
	public:
		using Kind = Frame;

		std::string Name = UUID();
		// The name where it is empty.
		std::string Title;
		std::string Icon;
		vec2 RenderPosition;
		vec2 RenderSize;
		DockSide Side = DockSide::None;
		bool Open = false;
		bool Bounded = true;
		bool Designer = false;
		bool Closable = true;
		// Over the whole of the program's window, with nothing around it.
		bool Fullscreen = false;

		ImGuiWindowFlags Flags = ImGuiWindowFlags_NoCollapse;

		Frame();
		Frame(const std::string& name);
		virtual ~Frame();

		virtual void Initialize();
		virtual void Release();

		virtual void SetDesigner(bool state);
		virtual void SetFlags(ImGuiWindowFlags flags);

		std::string Caption() const;
		std::string Label() const;

		virtual bool Bound(vec2& position, vec2& size) const;
		virtual void Store(const vec2& position, const vec2& size);
		virtual void Menu(const std::string& label, bool open = false);
		virtual bool Begin();
		virtual void End();

		virtual void OnRender();
		virtual void OnEvent(Event& event);

		virtual void Serialize(nlohmann::json& json) const;
		void Deserialize(const nlohmann::json& json) override;

	private:
		bool BeginFullscreen();
		bool BeginDocked();
		bool BeginPeeked();
		bool BeginPlaced();
	};
}
