#include "AssetPicker.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"

namespace IzEngine::Editor
{
	bool AssetPicker::Draw(const char* id, const std::string& kind, std::string& value, Session& session,
		bool readOnly)
	{
		bool changed = false;
		ImGui::PushID(id);
		const Ref<Assets::Asset> asset = session.Scene().Library.FindAny(value);
		const std::string shown = value.empty() ? "None"
			: asset								? (asset->Name.empty() ? value : asset->Name)
												: std::format("{} (missing)", value);
		const float side = ImGui::GetFrameHeight();

		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemInnerSpacing.x);
		if (!value.empty() && !asset)
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);

		const bool missing = !value.empty() && !asset;
		ImGui::BeginDisabled(readOnly);
		const bool open = ImGui::BeginCombo("##asset", shown.c_str(), ImGuiComboFlags_HeightLarge);
		if (missing)
			ImGui::PopStyleColor();
		if (open)
		{
			static std::string search;
			if (ImGui::IsWindowAppearing())
			{
				search.clear();
				ImGui::SetKeyboardFocusHere();
			}
			Controls::Search("##find", search, "Search");
			if (ImGui::Selectable("None", value.empty()))
			{
				value.clear();
				changed = true;
			}
			static std::vector<std::pair<std::string, std::string>> names;
			static uint32_t version = 0;
			static std::string listed;

			if (version != session.Scene().Library.Version() || listed != kind || ImGui::IsWindowAppearing())
			{
				names.clear();
				for (const std::string& other : session.Scene().Library.Ids(kind))
				{
					const Ref<Assets::Asset> found = session.Scene().Library.FindAny(other);
					names.emplace_back(found && !found->Name.empty() ? found->Name : other, other);
				}
				std::ranges::sort(names);
				version = session.Scene().Library.Version();
				listed = kind;
			}
			std::vector<size_t> rows;
			for (size_t i = 0; i < names.size(); i++)
			{
				if (search.empty() || Controls::Matches(names[i].first, search) || Controls::Matches(names[i].second, search))
					rows.push_back(i);
			}
			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(rows.size()));
			while (clipper.Step())
			{
				for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
				{
					const auto& [name, other] = names[rows[static_cast<size_t>(i)]];
					if (ImGui::Selectable(std::format("{}##{}", name, other).c_str(), other == value))
					{
						value = other;
						changed = true;
					}
					Controls::Tip(other);
				}
			}
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();
		Controls::Tip(value);

		if (!readOnly && ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(Payload))
			{
				const std::string dropped(static_cast<const char*>(payload->Data),
					static_cast<size_t>(payload->DataSize));
				const Ref<Assets::Asset> other = session.Scene().Library.FindAny(dropped);

				if (other && other->Kind() == kind)
				{
					value = dropped;
					changed = true;
				}
			}
			ImGui::EndDragDropTarget();
		}
		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		ImGui::BeginDisabled(value.empty());

		if (Controls::IconButton(Theme::Icon("magnifying-glass"), "Show in the Content Browser"))
			session.RunCommand("Editor.ShowAsset", { value });

		ImGui::EndDisabled();
		ImGui::PopID();
		return changed;
	}
}
