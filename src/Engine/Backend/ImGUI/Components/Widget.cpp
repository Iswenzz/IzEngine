#include "Widget.hpp"

namespace IzEngine
{
	Widget::Widget()
	{
		SetRect(20, 100, 200, 100);
		Bounded = false;
		SetDesigner(true);
		SetFlags(ImGuiWindowFlags_Widget);
	}

	bool Widget::Begin()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0, 0 });
		const bool shown = Frame::Begin();
		ImGui::PopStyleVar();
		return shown;
	}
}
