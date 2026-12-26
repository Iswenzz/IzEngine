#include "Outliner.hpp"

#include "Editor/Core/Commands.hpp"
#include "Engine/Backend/ImGUI/UI/Shortcuts.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"
#include "Engine/Backend/ImGUI/UI/Theme.hpp"

namespace IzEngine::Editor
{
	using World::Entity;
	using World::EntityId;

	constexpr const char* EntityPayload = "IzEntities";

	Outliner::Outliner(Session& session) : Work(session)
	{
		Name = "Outliner";
		Title = "Outliner";
		Icon = "list";
		Side = DockSide::RightTop;
	}

	void Outliner::BeginRename()
	{
		if (const Entity* active = Work.Active())
		{
			Renaming = active->Id;
			NewName = active->Name;
			FocusRename = true;
			Reveal(active->Id);
		}
	}

	bool Outliner::Matches(const Entity& entity) const
	{
		if (!Kinds.empty()
			&& std::ranges::none_of(entity.Components(),
				[this](const World::ComponentPtr& part) { return Kinds.contains(part->Type()); }))
			return false;
		if (Search.empty() || Controls::Matches(entity.Name, Search))
			return true;
		if (const auto* mesh = entity.Get<World::MeshComponent>(); mesh && Controls::Matches(mesh->Mesh, Search))
			return true;

		const auto* data = entity.Get<World::DataComponent>();
		return data && Controls::Matches(data->Class, Search);
	}

	void Outliner::Rebuild()
	{
		Rows.clear();
		const bool filtered = !Search.empty() || !Kinds.empty();
		std::unordered_set<const Entity*> wanted;

		if (filtered)
		{
			Work.Scene().Each(
				[&](Entity& entity)
				{
					if (!Matches(entity))
						return;

					const Entity* at = &entity;
					while (at && wanted.insert(at).second)
						at = at->Parent();
				});
		}
		struct Pending
		{
			const Entity* Item;
			int Depth;
		};
		std::vector<Pending> pending;
		const auto push = [&](const std::vector<Entity*>& siblings, int depth)
		{
			std::vector<Entity*> order = siblings;
			if (ByName)
				std::ranges::stable_sort(order, [](const Entity* a, const Entity* b) { return a->Name < b->Name; });

			for (const Entity* entity : std::views::reverse(order))
			{
				if (!filtered || wanted.contains(entity))
					pending.push_back({ entity, depth });
			}
		};
		push(Work.Scene().Roots(), 0);
		while (!pending.empty())
		{
			const Pending next = pending.back();
			pending.pop_back();
			Rows.push_back({ next.Item->Id, next.Depth, !next.Item->Children().empty() });

			if (filtered || !Folded.contains(next.Item->Id))
				push(next.Item->Children(), next.Depth + 1);
		}
		Structure = Work.Scene().Structure();
		Mark = Work.Past().Mark();
		Listed = &Work.Scene();
		Stale = false;
	}

	void Outliner::Reveal(EntityId id)
	{
		const Entity* entity = Work.Scene().Find(id);
		for (const Entity* at = entity ? entity->Parent() : nullptr; at; at = at->Parent())
			Stale |= Folded.erase(at->Id) > 0;
	}

	const char* Outliner::IconOf(const Entity& entity, ImU32& color)
	{
		color = IM_COL32(170, 170, 170, 255);
		static const std::map<std::string, ImU32> colors = { { World::MeshComponent::TypeName,
																 IM_COL32(110, 190, 235, 255) },
			{ World::TerrainComponent::TypeName, IM_COL32(120, 200, 110, 255) },
			{ World::LightComponent::TypeName, IM_COL32(245, 205, 95, 255) },
			{ World::EnvironmentComponent::TypeName, IM_COL32(245, 205, 95, 255) },
			{ World::EffectComponent::TypeName, IM_COL32(110, 220, 130, 255) },
			{ World::SoundComponent::TypeName, IM_COL32(120, 170, 250, 255) },
			{ World::DataComponent::TypeName, IM_COL32(225, 120, 110, 255) },
			{ World::CollisionComponent::TypeName, IM_COL32(90, 170, 200, 255) } };
		if (entity.Components().empty())
			return Theme::Icon(entity.Children().empty() ? "location-dot" : "folder");

		const World::Component& first = *entity.Components().front();
		if (const auto it = colors.find(first.Type()); it != colors.end())
			color = it->second;

		const World::ComponentType* type = World::ComponentTypes::Find(first.Type());
		return Theme::Icon(type ? type->Icon : "question");
	}

	void Outliner::Click(EntityId id)
	{
		const ImGuiIO& io = ImGui::GetIO();
		if (io.KeyCtrl)
			Work.ToggleSelected(id);
		else if (io.KeyShift && Anchor)
		{
			const auto from = std::ranges::find(Rows, Anchor, &OutlinerRow::Id);
			const auto to = std::ranges::find(Rows, id, &OutlinerRow::Id);

			if (from == Rows.end() || to == Rows.end())
				return;

			std::vector<EntityId> range;
			for (auto it = std::min(from, to); it <= std::max(from, to); ++it)
				range.push_back(it->Id);
			if (from > to)
				std::ranges::reverse(range);

			Work.Select(range);
			LastActive = id;
			return;
		}
		else
			Work.Select({ id });

		Anchor = id;
		LastActive = id;
	}

	void Outliner::DrawMenu()
	{
		const auto item = [this](const char* name)
		{
			const Command* command = Registry::Find<Command>(name);
			if (command
				&& ImGui::MenuItem(command->Label.c_str(), command->Shortcut.c_str(), false,
					!command->IsEnabled || command->IsEnabled()))
				Work.RunCommand(name);
		};
		if (ImGui::MenuItem("Rename", "F2", false, Work.Active() != nullptr))
			BeginRename();

		for (const char* name : { "View.Frame", "Edit.Duplicate", "Edit.Delete" })
			item(name);

		ImGui::Separator();
		for (const char* name : { "Edit.Cut", "Edit.Copy", "Edit.Paste" })
			item(name);

		ImGui::Separator();
		for (const char* name : { "Edit.Group", "Edit.SelectSame", "Edit.Hide", "Edit.Isolate", "Edit.ShowAll",
				 "Edit.Lock", "Edit.Unlock", "Edit.DropToFloor" })
			item(name);
		if (const Entity* active = Work.Active(); active && active->Parent() && ImGui::MenuItem("Detach from Parent"))
			Work.Move(Work.TopSelected(), 0, 0);
	}

	void Outliner::DrawRow(const OutlinerRow& row)
	{
		Entity* entity = Work.Scene().Find(row.Id);
		if (!entity)
			return;

		ImGui::PushID(static_cast<int>(row.Id ^ row.Id >> 32));
		ImGui::TableNextRow();

		const bool selected = Work.IsSelected(row.Id);
		const bool shown = entity->IsShown();
		const float side = ImGui::GetTextLineHeight();

		ImGui::TableSetColumnIndex(1);
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + static_cast<float>(row.Depth) * Theme::Px(14.0f));

		const ImVec2 at = ImGui::GetCursorScreenPos();
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + side);

		if (Renaming == row.Id)
		{
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (FocusRename)
				ImGui::SetKeyboardFocusHere();

			const bool entered = ImGui::InputText("##name", &NewName,
				ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
			if (entered || (!FocusRename && ImGui::IsItemDeactivated()))
			{
				if (!ImGui::IsKeyPressed(ImGuiKey_Escape) && !NewName.empty())
					Work.Rename(row.Id, NewName);
				Renaming = 0;
			}
			FocusRename = false;
		}
		else
		{
			ImU32 color = 0;
			const char* icon = IconOf(*entity, color);

			if (!shown)
			{
				color = (color & 0x00FFFFFF) | 0x60000000;
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			}
			ImGui::PushStyleColor(ImGuiCol_Header, Theme::Accent());
			const ImVec2 start = ImGui::GetCursorScreenPos();
			if (ImGui::Selectable("##row", selected,
					ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap
						| ImGuiSelectableFlags_AllowDoubleClick))
			{
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
					Work.FrameSelection();
				else
					Click(row.Id);
			}
			ImGui::PopStyleColor();
			if (ImGui::BeginPopupContextItem("##menu"))
			{
				// In the next frame: what was being typed for the one before is taken in this one.
				if (ImGui::IsWindowAppearing() && !selected)
					Wanted = row.Id;

				DrawMenu();
				ImGui::EndPopup();
			}
			// The menu may have deleted it.
			if (!Work.Scene().Find(row.Id))
			{
				if (!shown)
					ImGui::PopStyleColor();

				ImGui::PopID();
				return;
			}
			if (ImGui::BeginDragDropSource())
			{
				if (!selected)
					Work.Select({ row.Id });

				ImGui::SetDragDropPayload(EntityPayload, &row.Id, sizeof(row.Id));
				ImGui::TextUnformatted(Work.Selection().size() > 1
						? std::format("{} entities", Work.Selection().size()).c_str()
						: entity->Name.c_str());
				ImGui::EndDragDropSource();
			}
			if (ImGui::BeginDragDropTarget())
			{
				if (ImGui::AcceptDragDropPayload(EntityPayload) && !Work.Move(Work.TopSelected(), row.Id, 0))
					Work.Notify("An entity cannot go below itself", true);
				ImGui::EndDragDropTarget();
			}
			ImDrawList* list = ImGui::GetWindowDrawList();
			list->AddText(start, selected ? IM_COL32_WHITE : color, icon);
			list->AddText(ImVec2(start.x + side * 1.35f, start.y),
				selected ? IM_COL32_WHITE : ImGui::GetColorU32(ImGuiCol_Text),
				entity->Name.empty() ? "(no name)" : entity->Name.c_str());

			if (!shown)
				ImGui::PopStyleColor();
		}
		// After the row, which would take the click otherwise.
		if (row.HasChildren)
		{
			const bool open = !Folded.contains(row.Id);
			ImGui::SetCursorScreenPos(at);
			if (ImGui::InvisibleButton("##fold", ImVec2(side, side)))
			{
				open ? (void)Folded.insert(row.Id) : (void)Folded.erase(row.Id);
				Stale = true;
			}
			const ImVec2 c(at.x + side * 0.5f, at.y + side * 0.5f);
			const float r = side * 0.24f;

			if (open)
				ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(c.x - r, c.y - r * 0.6f),
					ImVec2(c.x + r, c.y - r * 0.6f), ImVec2(c.x, c.y + r * 0.8f), Theme::Quiet);
			else
				ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(c.x - r * 0.6f, c.y - r),
					ImVec2(c.x + r * 0.8f, c.y), ImVec2(c.x - r * 0.6f, c.y + r), Theme::Quiet);
		}
		ImGui::TableSetColumnIndex(0);
		if (Controls::IconButton(Theme::Icon(entity->Visible ? "eye" : "eye-slash"), "Shown or hidden", false, side))
			Work.SetVisible(selected ? Work.Selection() : std::vector<EntityId>{ row.Id }, !entity->Visible);

		ImGui::TableSetColumnIndex(2);
		std::string kind;
		if (const auto* data = entity->Get<World::DataComponent>(); data && !data->Class.empty())
			kind = data->Class;
		else if (!entity->Components().empty())
		{
			const World::ComponentType* type = World::ComponentTypes::Find(entity->Components().front()->Type());
			kind = type ? type->Label : entity->Components().front()->Type();
		}
		else
			kind = entity->Children().empty() ? "Entity" : "Group";
		if (selected)
			ImGui::TextUnformatted(kind.c_str());
		else
			Controls::Quiet(kind);
		if (entity->Locked)
		{
			ImGui::SameLine();
			if (Controls::IconButton(Theme::Icon("lock"), "Locked; click to unlock", false, side))
				Work.SetLocked({ row.Id }, false);
		}
		ImGui::PopID();
	}

	void Outliner::Draw(IEditor&)
	{
		if (const EntityId wanted = std::exchange(Wanted, 0); wanted && Work.Scene().Find(wanted))
			Work.Select({ wanted });

		const float side = ImGui::GetFrameHeight();
		if (Controls::Search("outliner", Search, "Search...",
				ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemSpacing.x))
			Stale = true;

		ImGui::SameLine();
		if (Controls::IconButton(Theme::Icon("filter"), "Show only some kinds", !Kinds.empty()))
			ImGui::OpenPopup("##kinds");
		if (ImGui::BeginPopup("##kinds"))
		{
			ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
			for (const World::ComponentType* type : World::ComponentTypes::All())
			{
				const bool on = Kinds.contains(type->Name);
				if (ImGui::MenuItem(std::format("{}  {}", Theme::Icon(type->Icon), type->Label).c_str(),
						std::to_string(Work.Scene().Of(type->Name).size()).c_str(), on))
				{
					on ? (void)Kinds.erase(type->Name) : (void)Kinds.insert(type->Name);
					Stale = true;
				}
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Show everything", nullptr, false, !Kinds.empty()))
			{
				Kinds.clear();
				Stale = true;
			}
			if (ImGui::MenuItem("Sort by name", nullptr, ByName))
			{
				ByName = !ByName;
				Stale = true;
			}
			if (ImGui::MenuItem("Fold all"))
			{
				Work.Scene().Each(
					[this](Entity& entity)
					{
						if (!entity.Children().empty())
							Folded.insert(entity.Id);
					});
				Stale = true;
			}
			if (ImGui::MenuItem("Unfold all"))
			{
				Folded.clear();
				Stale = true;
			}
			ImGui::PopItemFlag();
			ImGui::EndPopup();
		}
		const EntityId active = Work.Selection().empty() ? 0 : Work.Selection().back();
		const bool jump = active && active != LastActive;

		if (jump)
			Reveal(active);

		LastActive = active;
		const bool named = (!Search.empty() || ByName) && Mark != Work.Past().Mark();
		if (Stale || named || Listed != &Work.Scene() || Structure != Work.Scene().Structure())
			Rebuild();

		const float foot = ImGui::GetTextLineHeightWithSpacing();
		ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(Theme::Px(4.0f), Theme::Px(1.5f)));
		if (ImGui::BeginTable("##rows", 3,
				ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable
					| ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV,
				ImVec2(0.0f, ImGui::GetContentRegionAvail().y - foot)))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("##eye", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize,
				ImGui::GetTextLineHeight());
			ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.68f);
			ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.32f);
			ImGui::TableHeadersRow();

			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(Rows.size()));
			const auto found = jump ? std::ranges::find(Rows, active, &OutlinerRow::Id) : Rows.end();
			if (found != Rows.end())
				clipper.IncludeItemByIndex(static_cast<int>(found - Rows.begin()));

			while (clipper.Step())
			{
				for (int i = clipper.DisplayStart; i < clipper.DisplayEnd && i < static_cast<int>(Rows.size()); i++)
				{
					DrawRow(Rows[static_cast<size_t>(i)]);
					if (jump && Rows[static_cast<size_t>(i)].Id == active && !ImGui::IsItemVisible())
						ImGui::SetScrollHereY(0.5f);
				}
			}
			const bool below = ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered();
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				Beside = below;
			if (below && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
				ImGui::OpenPopup("##background");

			// Not at the press: a name typed in another panel still belongs to what is selected.
			if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && std::exchange(Beside, false))
				Work.Select({});
			if (ImGui::BeginPopup("##background"))
			{
				DrawMenu();
				ImGui::EndPopup();
			}
			if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput)
			{
				// F2 is also the key for shadows in the viewport.
				Shortcuts::Claim(ImGuiKey_F2);
				if (ImGui::IsKeyPressed(ImGuiKey_F2))
					BeginRename();

				const auto at = std::ranges::find(Rows, active, &OutlinerRow::Id);
				const int step = ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1
					: ImGui::IsKeyPressed(ImGuiKey_UpArrow)				 ? -1
																		 : 0;
				const auto next = at == Rows.end() ? -1 : static_cast<int>(at - Rows.begin()) + step;

				if (step && next >= 0 && next < static_cast<int>(Rows.size()))
				{
					Anchor = Rows[static_cast<size_t>(next)].Id;
					Work.Select({ Anchor });
				}
			}
			ImGui::EndTable();
		}
		ImGui::PopStyleVar();
		if (ImGui::BeginDragDropTarget())
		{
			if (ImGui::AcceptDragDropPayload(EntityPayload))
				Work.Move(Work.TopSelected(), 0, 0);
			ImGui::EndDragDropTarget();
		}
		const size_t count = Work.Scene().Count();
		Controls::Quiet(Search.empty() && Kinds.empty() ? std::format("{} {}", count, count == 1 ? "entity" : "entities")
					+ (Work.Selection().empty() ? "" : std::format(" ({} selected)", Work.Selection().size()))
													   : std::format("Showing {} of {} entities", Rows.size(), count));
	}
}
