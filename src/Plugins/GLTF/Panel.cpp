#include "Panel.hpp"

#include "Importer.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::GLTF
{
	GLTFPanel::GLTFPanel()
	{
		Name = "gltf";
		Title = "glTF";
		Side = DockSide::Right;
		Open = false;
	}

	static void DrawReport(IEditor& editor, const Assets::Attachment& report)
	{
		const nlohmann::json& info = report.Info;
		ImGui::TextDisabled("%s", report.Source.c_str());
		ImGui::Text("glTF %s, %s", info.value("Version", "").c_str(), info.value("Generator", "").c_str());

		if (const std::string copyright = info.value("Copyright", ""); !copyright.empty())
			ImGui::TextWrapped("%s", copyright.c_str());
		if (ImGui::BeginTable("counts", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
		{
			const auto row = [](const std::string& label, uint64_t value)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(label.c_str());
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(std::to_string(value).c_str());
			};
			for (const auto& [label, value] : info["Counts"].items())
				row(label, value.get<uint64_t>());

			row("Vertices", info.value("Vertices", 0ull));
			row("Triangles", info.value("Triangles", 0ull));
			ImGui::EndTable();
		}
		for (const nlohmann::json& extension : info["Extensions"])
			ImGui::BulletText("%s", extension.is_string() ? extension.get_ref<const std::string&>().c_str() : "");
		if (!info["Warnings"].empty())
			ImGui::SeparatorText("Left out or changed");

		for (const nlohmann::json& warning : info["Warnings"])
			ImGui::TextWrapped("%s", warning.get_ref<const std::string&>().c_str());

		const Command* reload = Registry::Find<Command>("File.Reload");
		const bool ready = reload && (!reload->IsEnabled || reload->IsEnabled());

		ImGui::BeginDisabled(!ready);
		if (ImGui::Button("Import again"))
			editor.RunCommand("File.Reload");

		ImGui::EndDisabled();
		if (!ready && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("Save the scene first: only its file knows how its parts belong together");
	}

	void GLTFPanel::Draw(IEditor& editor)
	{
		bool any = false;
		for (const std::string& id : editor.Scene().Library.Ids("Attachment"))
		{
			const Ref<Assets::Attachment> report = editor.Scene().Library.FindAttachment(id);
			if (!report || report->Type != GLTFImporter::ReportType)
				continue;

			// The report of an import that was undone stays among the assets.
			if (!std::ranges::contains(editor.Scene().Sources, id.substr(0, id.find('/')), &World::SceneSource::Id))
				continue;

			any = true;
			ImGui::PushID(id.c_str());

			if (ImGui::CollapsingHeader(report->Name.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
				DrawReport(editor, *report);
			ImGui::PopID();
		}
		if (!any)
			ImGui::TextWrapped("Nothing in this scene came from a glTF file.");
	}
}
