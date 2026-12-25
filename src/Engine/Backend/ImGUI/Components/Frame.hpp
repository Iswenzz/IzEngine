#pragma once
#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine
{
	class API Frame : public IObject, public Placement
	{
	public:
		std::string Name = UUID();
		vec2 RenderPosition;
		vec2 RenderSize;
		bool Open = false;
		bool Bounded = true;
		bool Designer = false;

		ImGuiWindowFlags Flags = ImGuiWindowFlags_NoCollapse;

		Frame();
		Frame(const std::string& name);
		virtual ~Frame();

		virtual void Initialize();
		virtual void Release();

		virtual void SetDesigner(bool state);
		virtual void SetFlags(ImGuiWindowFlags flags);

		virtual bool Bound(vec2& position, vec2& size) const;
		virtual void Store(const vec2& position, const vec2& size);
		virtual void Menu(const std::string& label, bool open = false);
		virtual void Begin();
		virtual void End();

		virtual void OnRender();
		virtual void OnEvent(Event& event);

		virtual void Serialize(nlohmann::json& json) const;
		void Deserialize(const nlohmann::json& json) override;
	};
}
