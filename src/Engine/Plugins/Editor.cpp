#include "Editor.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine
{
	Panel::Panel()
	{
		Icon = "square";
		Side = DockSide::Right;
		Open = true;
	}

	void Panel::OnRender()
	{
		if (Begin() && Host)
		{
			ImGuiErrorRecoveryState state;
			ImGui::ErrorRecoveryStoreState(&state);
			try
			{
				Draw(*Host);
			}
			catch (const std::exception& e)
			{
				ImGui::ErrorRecoveryTryToRecoverState(&state);
				Open = false;
				Host->Notify(std::format("{} was closed: {}", Name, e.what()), true);
			}
		}
		End();
	}
}
