#include "PackagePanel.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"

namespace IzEngine::Editor
{
	PackagePanel::PackagePanel(Session& session) : Work(session)
	{
		Name = "Packaging Settings";
		Title = "Packaging Settings";
		Icon = "box";
		Side = DockSide::Floating;
		Open = false;
	}

	void PackagePanel::Draw(IEditor&)
	{
		std::vector<Parameter> options = GamePackage::Options();
		if (!Work.Code.Exists()) // Nothing would ever go to another scene.
			std::erase_if(options, [](const Parameter& option) { return option.About.Name == "Start"; });

		if (Controls::BeginProperties("##package"))
		{
			if (Controls::Values(options, Work.Package.Settings()).Finished)
				Work.Package.KeepSettings();
			Controls::EndProperties();
		}
		const std::filesystem::path file = Work.Package.SettingsFile();
		Controls::Quiet(file.empty() ? "The Editor keeps these for this scene."
									 : std::format("Kept in {}, for every scene of this game.", file.string()));
		ImGui::Spacing();

		const Command* make = Registry::Find<Command>("Package.Make");
		ImGui::BeginDisabled(!make || (make->IsEnabled && !make->IsEnabled()));
		ImGui::PushStyleColor(ImGuiCol_Button, Theme::Accent());
		if (ImGui::Button("Package Project..."))
			Work.RunCommand("Package.Make");
		ImGui::PopStyleColor();
		ImGui::EndDisabled();
	}
}
