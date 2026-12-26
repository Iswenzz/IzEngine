#include "Frame.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	Frame::Frame()
	{
		SetRect(20, 20, 250, 140);
	}

	Frame::Frame(const std::string& name) : Frame()
	{
		Name = name;
	}

	Frame::~Frame()
	{
		Release();
	}

	void Frame::Initialize() { }
	void Frame::Release() { }

	void Frame::SetDesigner(bool state)
	{
		Designer = state;
	}

	void Frame::SetFlags(ImGuiWindowFlags flags)
	{
		Flags = flags;
	}

	std::string Frame::Caption() const
	{
		const std::string& text = Title.empty() ? Name : Title;
		return Icon.empty() ? text : std::format("{}  {}", Theme::Icon(Icon), text);
	}

	// ImGui knows it by its name, so that its title may change.
	std::string Frame::Label() const
	{
		return Caption() + "###" + Name;
	}

	// A window dragged past an edge is unreachable, and a saved layout outlives its resolution.
	bool Frame::Bound(vec2& position, vec2& size) const
	{
		const vec2 screen = UI::Screen.Size;
		if (!Bounded || screen.x <= 0.0f || screen.y <= 0.0f)
			return false;

		const vec2 bounded = glm::min(size, screen);
		const vec2 anchor = glm::clamp(position, vec2(0.0f), screen - bounded);

		const bool changed = anchor != position || bounded != size;
		position = anchor;
		size = bounded;

		return changed;
	}

	void Frame::Store(const vec2& position, const vec2& size)
	{
		Put(UI::Screen.Full(), UI::Screen.ToUnits({ position, size }));
	}

	void Frame::Menu(const std::string& label, bool open)
	{
		if (!ImGui::BeginSection(label, open))
			return;

		ImGui::PlacementEditor(*this);
		ImGui::EndSection();
	}

	// Whether anything of it can be seen. End is called either way.
	bool Frame::Begin()
	{
		if (Fullscreen)
			return BeginFullscreen();
		if (Side != DockSide::None && Docking::IsOn())
			return Docking::IsPeeked(Name) ? BeginPeeked() : BeginDocked();
		return BeginPlaced();
	}

	// Under another name, or it would lose its place among the others.
	bool Frame::BeginFullscreen()
	{
		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(main->Pos);
		ImGui::SetNextWindowSize(main->Size);

		RenderPosition = main->Pos;
		RenderSize = main->Size;

		ImGuiWindowFlags flags = Flags | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings;
#ifdef IMGUI_HAS_DOCK
		flags |= ImGuiWindowFlags_NoDocking;
#endif
		return ImGui::Begin(("##fullscreen" + Name).c_str(), nullptr, flags);
	}

	bool Frame::BeginDocked()
	{
		Docking::Place(*this);
		const bool shown = ImGui::Begin(Label().c_str(), Closable ? &Open : nullptr, Flags);

		RenderPosition = ImGui::GetWindowPos();
		RenderSize = ImGui::GetWindowSize();
		return shown;
	}

	// Slid out of its strip.
	bool Frame::BeginPeeked()
	{
		const bool shown = Docking::BeginPeek(*this);
		RenderPosition = ImGui::GetWindowPos();
		RenderSize = ImGui::GetWindowSize();
		return shown;
	}

	bool Frame::BeginPlaced()
	{
		const std::string label = Label();
		const Rect2D area = UI::Screen.Full();
		const vec2 extent = { Length(0, area.Size.x, area.Size.x, Size.x),
			Length(1, area.Size.y, area.Size.y, Size.y) };
		auto [position, size] = UI::Screen.ToPixels(Place(area, extent));

		// Placed before Begin: by the time it returns, the title bar and the background are in the draw list.
		ImGuiWindow* window = ImGui::FindWindowByName(label.c_str());
		const bool interacting = ImGui::IsInteracting(window);

		// ImGui applies a drag before Begin, so the rect is read from the window rather than the stored layout.
		if (interacting)
		{
			position = window->Pos;
			size = window->SizeFull;
		}
		if (Bound(position, size) || interacting)
			Store(position, size);

		ImGui::SetNextWindowPos(position);
		if (!interacting)
			ImGui::SetNextWindowSize(size);

		// A resize grip is only handled inside Begin, past any size set here, so its reach is capped instead.
		if (Bounded && UI::Screen.Size.x > 0.0f && UI::Screen.Size.y > 0.0f)
			ImGui::SetNextWindowSizeConstraints(vec2(0.0f), UI::Screen.Size);

		RenderPosition = position;
		RenderSize = size;

		const bool shown = ImGui::Begin(label.c_str(), Closable ? &Open : nullptr, Flags);
		if (Designer && ImGui::Movable(ID, RenderPosition, RenderSize))
			Store(RenderPosition, RenderSize);
		return shown;
	}

	void Frame::End()
	{
		ImGui::End();
	}

	void Frame::OnRender() { }

	void Frame::Serialize(nlohmann::json& json) const
	{
		ISerializable::To(json["Layout"], static_cast<const Placement&>(*this));
		ISerializable::To(json["Open"], Open);
	}

	void Frame::Deserialize(const nlohmann::json& json)
	{
		if (json.contains("Layout"))
			ISerializable::From(json["Layout"], static_cast<Placement&>(*this));
		if (json.contains("Open"))
			ISerializable::From(json["Open"], Open);
	}

	void Frame::OnEvent(Event& event)
	{
		if (!UI::Open || !Open || (Docking::IsCollapsed(Name) && !Docking::IsPeeked(Name)))
			return;

		EventDispatcher dispatcher(event);

		dispatcher.Dispatch<EventRendererRender>(EVENT_BIND_VOID(OnRender));
	}
}
