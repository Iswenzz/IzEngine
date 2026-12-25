#include "Details.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"
#include "Engine/Backend/ImGUI/UI/Theme.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	Details::Details(Session& session) : Work(session)
	{
		Name = "Details";
		Title = "Details";
		Icon = "sliders";
		Side = DockSide::Right;
	}

	void Details::DrawIdentity(Entity& active)
	{
		const std::vector<EntityId>& chosen = Work.Selection();
		const float side = ImGui::GetFrameHeight();
		const float gap = ImGui::GetStyle().ItemSpacing.x;
		std::string name = chosen.size() > 1 ? std::format("{} entities", chosen.size()) : active.Name;

		ImGui::BeginDisabled(chosen.size() > 1);
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (side + gap) * 2.0f - Theme::Px(80.0f) - gap);
		ImGui::PushFont(Theme::Bold);

		if (ImGui::InputText("##name", &name, ImGuiInputTextFlags_EnterReturnsTrue)
			|| ImGui::IsItemDeactivatedAfterEdit())
			Work.Rename(Naming, name);
		if (ImGui::IsItemActivated())
			Naming = active.Id;

		ImGui::PopFont();
		ImGui::EndDisabled();
		ImGui::SameLine();

		if (Controls::IconButton(Theme::Icon(active.Visible ? "eye" : "eye-slash"), "Shown or hidden"))
			Work.SetVisible(chosen, !active.Visible);

		ImGui::SameLine();
		if (Controls::IconButton(Theme::Icon(active.Locked ? "lock" : "lock-open"),
				"Locked entities cannot be picked or moved", active.Locked))
			Work.SetLocked(chosen, !active.Locked);

		ImGui::SameLine();
		if (ImGui::Button(std::format("{} Add", Theme::Icon("plus")).c_str(), ImVec2(-FLT_MIN, 0.0f)))
			ImGui::OpenPopup("##add");

		Controls::Tip("Adds a component");
		DrawAdd();
	}

	void Details::DrawAdd()
	{
		if (!ImGui::BeginPopup("##add"))
			return;

		static std::string search;
		if (ImGui::IsWindowAppearing())
		{
			search.clear();
			ImGui::SetKeyboardFocusHere();
		}
		Controls::Search("add", search, "Search components", Theme::Px(220.0f));
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (!Controls::Matches(type->Label, search))
				continue;

			bool all = type->Single;
			for (const EntityId id : Work.Selection())
				all &= Work.Scene().Find(id)->Find(type->Name) != nullptr;
			if (ImGui::MenuItem(std::format("{}  {}", Theme::Icon(type->Icon), type->Label).c_str(), nullptr, false,
					!all))
			{
				Work.BeginEdit(std::format("Add {}", type->Label), Work.Selection());
				for (const EntityId id : Work.Selection())
				{
					Entity* entity = Work.Scene().Find(id);
					if (!type->Single || !entity->Find(type->Name))
						entity->Add(type->Name);
				}
				Work.EndEdit();
			}
			Controls::Tip(type->Help);
		}
		ImGui::EndPopup();
	}

	void Details::DrawTransform(Entity& active)
	{
		if (!Controls::Section("transform", "Transform", Theme::Icon("up-down-left-right"))
			|| !Controls::BeginProperties("##transform"))
			return;

		static constexpr const char* names[] = { "Location", "Rotation", "Scale" };
		const std::vector<EntityId>& chosen = Work.Selection();
		std::vector<EntityId> moving = chosen;

		std::erase_if(moving, [&](EntityId id) { return Work.Scene().Find(id)->Locked; });
		for (const Entity* above = active.Parent(); above; above = above->Parent())
			std::erase(moving, above->Id);

		moving = Work.Topmost(moving);
		for (int row = 0; row < 3; row++)
		{
			const World::Transform before = active.Local();
			World::Transform after = before;

			ImGui::PushID(row);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(names[row]);

			if (row == 2)
			{
				ImGui::SameLine();
				if (Controls::IconButton(Theme::Icon(UniformScale ? "lock" : "lock-open"), "Scales all three together",
						UniformScale))
					UniformScale = !UniformScale;
			}
			ImGui::TableNextColumn();
			vec3 value = row == 0 ? before.Position : row == 2 ? before.Scale : vec3(0.0f);

			// Angles are kept while they are being dragged; read back each frame they would jump at the poles.
			static vec3 angles;
			static EntityId turning = 0;

			if (row == 1)
			{
				value = turning == active.Id ? angles : glm::degrees(glm::eulerAngles(before.Rotation));
				for (int i = 0; i < 3; i++)
					value[i] = std::abs(value[i]) < 5e-4f ? 0.0f : value[i];
			}
			const vec3 old = value;
			ImGui::BeginDisabled(active.Locked);
			PropertyEdit edit = Controls::Vector("##value", &value.x,
				row == 1	   ? 0.5f
					: row == 2 ? 0.01f
							   : 0.05f,
				row == 1 ? "%.2f" : "%.3f", row == 2 ? 1.0f : 0.0f);
			ImGui::EndDisabled();
			ImGui::TableNextColumn();

			const bool moved = row == 0 ? before.Position != vec3(0.0f)
				: row == 1				? before.Rotation != glm::quat(1, 0, 0, 0)
										: before.Scale != vec3(1.0f);
			if (moved && !active.Locked && Controls::IconButton(Theme::Icon("rotate-left"), "Back to the default"))
			{
				value = row == 2 ? vec3(1.0f) : vec3(0.0f);
				edit.Reset = edit.Started = edit.Changed = edit.Finished = true;
			}
			if (edit.Started)
				Work.BeginEdit(row == 0 ? "Move" : row == 1 ? "Rotate" : "Scale", chosen);
			if (edit.Changed)
			{
				if (row == 0)
					after.Position = value;
				else if (row == 1)
				{
					turning = active.Id;
					angles = value;
					after.Rotation = glm::quat(glm::radians(value));
				}
				else
				{
					if (UniformScale && !edit.Reset)
					{
						for (int i = 0; i < 3; i++)
						{
							if (value[i] != old[i])
								value = vec3(old * (std::abs(old[i]) > 1e-6f ? value[i] / old[i] : 1.0f));
						}
					}
					for (int i = 0; i < 3; i++)
						value[i] = std::abs(value[i]) < 1e-4f ? 1e-4f : value[i];
					after.Scale = value;
				}
				for (const EntityId id : moving)
				{
					Entity& entity = *Work.Scene().Find(id);
					World::Transform place = entity.Local();

					if (row == 0)
						place.Position += after.Position - before.Position;
					else if (row == 1)
						place.Rotation = after.Rotation;
					else
						place.Scale = after.Scale;
					entity.SetLocal(place);
				}
			}
			if (edit.Finished)
			{
				turning = 0;
				Work.EndEdit();
			}
			ImGui::PopID();
		}
		Controls::EndProperties();
	}

	static json WithSameChange(json keys, const json& before, const json& after)
	{
		std::string gone;
		std::string fresh;

		for (const auto& [key, value] : before.items())
			gone = after.contains(key) ? gone : key;

		for (const auto& [key, value] : after.items())
			fresh = before.contains(key) ? fresh : key;
		if (!gone.empty() && !fresh.empty())
		{
			if (keys.contains(gone) && !keys.contains(fresh))
				keys[fresh] = keys[gone];

			keys.erase(gone);
			return keys;
		}
		keys.erase(gone);
		for (const auto& [key, value] : after.items())
		{
			if (!before.contains(key) || before[key] != value)
				keys[key] = value;
		}
		return keys;
	}

	std::vector<World::Component*> Details::Alike(const World::Component& component) const
	{
		std::vector<World::Component*> found = { const_cast<World::Component*>(&component) };
		for (const EntityId id : Work.Selection())
		{
			World::Component* other = Work.Scene().Find(id)->Find(component.Type());
			if (other && other != &component && id != component.Owner->Id)
				found.push_back(other);
		}
		return found;
	}

	void Details::DrawComponent(Entity& active, World::Component& component)
	{
		const std::string name = component.Type();
		const World::ComponentType* type = World::ComponentTypes::Find(name);
		const std::vector<World::Component*> all = Alike(component);

		if (all.size() < Work.Selection().size())
			return;

		const auto rowed = [this](const Property& property)
		{
			return Search.empty() || Controls::Matches(Controls::Spaced(property.Name), Search)
				|| Controls::Matches(property.Name, Search);
		};
		if (type && !Search.empty() && std::ranges::none_of(type->Properties, rowed))
			return;

		ImGui::PushID(&component);
		bool kept = true;
		const bool open =
			Controls::Section(name.c_str(), type ? type->Label : std::format("{} (its plugin is not loaded)", name),
				Theme::Icon(type ? type->Icon : "puzzle-piece"), &kept);

		if (ImGui::BeginPopupContextItem("##component"))
		{
			if (ImGui::MenuItem(component.Enabled ? "Turn off" : "Turn on"))
			{
				Work.BeginEdit(component.Enabled ? "Turn off" : "Turn on", Work.Selection());
				const bool on = !component.Enabled;
				for (World::Component* other : all)
				{
					other->Enabled = on;
					Work.Scene().Changed(*other);
				}
				Work.Scene().Moved();
				Work.EndEdit();
			}
			if (ImGui::MenuItem("Back to defaults", nullptr, false, type != nullptr && type->Defaults != nullptr))
			{
				Work.BeginEdit("Reset component", Work.Selection());
				const json values = Properties::ReadAll(type->Properties, type->Defaults->Object());
				for (World::Component* other : all)
				{
					Properties::WriteAll(type->Properties, other->Object(), values);
					Work.Scene().Changed(*other);
				}
				Work.EndEdit();
			}
			if (ImGui::MenuItem("Remove"))
				kept = false;
			ImGui::EndPopup();
		}
		if (!kept)
		{
			Work.BeginEdit(std::format("Remove {}", type ? type->Label : name), Work.Selection());
			for (World::Component* other : all)
				other->Owner->Remove(other);

			Work.EndEdit();
			ImGui::PopID();
			return;
		}
		if (open && type)
		{
			std::vector<std::string> groups;
			for (const Property& property : type->Properties)
			{
				if (rowed(property) && !std::ranges::contains(groups, property.Group))
					groups.push_back(property.Group);
			}
			ImGui::BeginDisabled(!component.Enabled);
			for (const std::string& group : groups)
			{
				ImGui::PushID(group.c_str());
				if (groups.size() > 1 && !group.empty())
				{
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(40, 40, 40, 255));
					const bool shown = ImGui::TreeNodeEx("##group",
						ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_Framed
							| ImGuiTreeNodeFlags_NoTreePushOnOpen,
						"%s", group.c_str());
					ImGui::PopStyleColor();
					if (!shown)
					{
						ImGui::PopID();
						continue;
					}
				}
				if (Controls::BeginProperties("##rows"))
				{
					for (const Property& property : type->Properties)
					{
						if (property.Group != group || !rowed(property))
							continue;

						const json before = Properties::Read(property, component.Object());
						const bool mixed = std::ranges::any_of(all,
							[&](const World::Component* other)
							{
								return !Properties::Equal(property, component.Object(),
									const_cast<World::Component*>(other)->Object());
							});
						const PropertyEdit edit = Controls::Row(property, component.Object(),
							type->Defaults ? type->Defaults->Object() : nullptr, mixed);

						if (edit.Started)
						{
							// The widget has already changed the value; what was there before belongs to the step.
							const json after = Properties::Read(property, component.Object());
							Properties::Write(property, component.Object(), before);
							Work.BeginEdit(std::format("Edit {}", Controls::Spaced(property.Name)), Work.Selection());
							Properties::Write(property, component.Object(), after);
						}
						if (edit.Changed)
						{
							const json after = Properties::Read(property, component.Object());
							const bool keyed = property.Type == PropertyType::Pairs && !edit.Reset;

							for (World::Component* other : all)
							{
								Properties::Write(property, other->Object(),
									keyed && other != &component
										? WithSameChange(Properties::Read(property, other->Object()), before,
											  after)
										: after);
								Work.Scene().Changed(*other);
							}
						}
						if (edit.Finished)
							Work.EndEdit();
					}
					Controls::EndProperties();
				}
				ImGui::PopID();
			}
			ImGui::EndDisabled();
		}
		else if (open)
		{
			const auto* unknown = dynamic_cast<const World::UnknownComponent*>(&component);
			Controls::Quiet(unknown ? unknown->Values.dump(2) : "");
		}
		ImGui::PopID();
	}

	void Details::MaterialRows(Session& session, const std::string& id, const std::string& search)
	{
		const Ref<Assets::Material> material = session.Scene().Library.FindMaterial(id);
		if (!material)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);
			ImGui::TextUnformatted(std::format("{} is missing", id.empty() ? "The material" : id).c_str());
			ImGui::PopStyleColor();
			return;
		}
		static const Ref<Assets::Material> plain = Assets::Material::Create();
		const auto edits = session.Scene().MaterialEdits.find(id);

		if (edits != session.Scene().MaterialEdits.end() && !id.starts_with(World::Scene::OwnPrefix))
		{
			Controls::Quiet(std::format("{} changes over the import", edits->second.size()));
			ImGui::SameLine();

			if (ImGui::SmallButton("Take all back"))
			{
				session.BeginMaterialEdit("Reset material", id);
				session.Scene().EditMaterial(id, json());
				session.EndEdit();
			}
		}
		if (!Controls::BeginProperties("##material"))
			return;

		std::string group;
		for (const Property& property : Assets::Material::Describe())
		{
			if (!search.empty() && !Controls::Matches(Controls::Spaced(property.Name), search))
				continue;
			if (property.Group != group && search.empty())
			{
				group = property.Group;
				ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(group.c_str());
			}
			const json before = Properties::Read(property, material.get());
			const PropertyEdit edit = Controls::Row(property, material.get(), plain.get());

			if (edit.Started)
			{
				const json now = Properties::Read(property, material.get());
				Properties::Write(property, material.get(), before);
				session.BeginMaterialEdit(std::format("Edit {}", Controls::Spaced(property.Name)), id);
				Properties::Write(property, material.get(), now);
			}
			if (edit.Changed)
				session.EditMaterial(id, property.Name, Properties::Read(property, material.get()));
			if (edit.Finished)
				session.EndEdit();
		}
		Controls::EndProperties();
	}

	void Details::DrawMaterials(Entity& active)
	{
		const auto* shown = active.Get<World::MeshComponent>();
		const auto* ground = active.Get<World::TerrainComponent>();

		if ((!shown && !ground) || Work.Selection().size() > 1)
			return;

		const Ref<Assets::Mesh> mesh = Work.Scene().Library.FindMesh(shown ? shown->Mesh : ground->Mesh);
		const std::string own = shown ? shown->Material : "";

		if (!mesh || !Controls::Section("materials", "Materials", Theme::Icon("palette")))
			return;

		std::vector<std::string> ids;
		if (!own.empty())
			ids.push_back(own);

		for (const Assets::SubMesh& part : mesh->Parts)
		{
			if (own.empty() && !std::ranges::contains(ids, part.Material))
				ids.push_back(part.Material);
		}
		Controls::Quiet(std::format("{} vertices, {} triangles, {} parts, {} animations", mesh->Vertices.size(),
			mesh->Indices.size() / 3, mesh->Parts.size(), mesh->Animations.size()));
		const vec3 size = mesh->Box.Max - mesh->Box.Min;
		Controls::Quiet(std::format("{:.2f} x {:.2f} x {:.2f} in size", size.x, size.y, size.z));
		constexpr size_t most = 24;
		for (size_t i = 0; i < std::min(ids.size(), most); i++)
		{
			ImGui::PushID(static_cast<int>(i));
			const Ref<Assets::Material> material = Work.Scene().Library.FindMaterial(ids[i]);
			const bool open =
				ImGui::TreeNodeEx("##material", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen,
					"%s", material && !material->Name.empty() ? material->Name.c_str() : ids[i].c_str());

			Controls::Tip(ids[i]);
			if (open)
				MaterialRows(Work, ids[i], Search);
			ImGui::PopID();
		}
		if (ids.size() > most)
			Controls::Quiet(std::format("and {} more, in the Content Browser", ids.size() - most));
	}

	void Details::Draw(IEditor&)
	{
		Entity* active = Work.Active();
		if (!active)
		{
			const std::string text = "Select something to see its details";
			const ImVec2 room = ImGui::GetContentRegionAvail();

			ImGui::SetCursorPos(
				ImVec2(ImGui::GetCursorPosX() + std::max((room.x - ImGui::CalcTextSize(text.c_str()).x) * 0.5f, 0.0f),
					ImGui::GetCursorPosY() + room.y * 0.3f));
			Controls::Quiet(text);
			return;
		}
		DrawIdentity(*active);
		Controls::Search("details", Search, "Search properties");
		ImGui::Spacing();

		if (ImGui::BeginChild("##details", ImVec2(0.0f, 0.0f)))
		{
			if (Search.empty())
				DrawTransform(*active);

			// Named first: drawing one may remove it.
			std::vector<World::Component*> parts;
			for (const World::ComponentPtr& part : active->Components())
				parts.push_back(part.get());

			for (World::Component* part : parts)
				DrawComponent(*active, *part);
			if (Work.Active() == active)
				DrawMaterials(*active);
		}
		ImGui::EndChild();
	}

	WorldSettings::WorldSettings(Session& session) : Work(session)
	{
		Name = "World Settings";
		Title = "World Settings";
		Icon = "globe";
		Side = DockSide::Right;
	}

	void WorldSettings::Draw(IEditor&)
	{
		Controls::Search("world", Search, "Search settings");
		ImGui::Spacing();

		if (!ImGui::BeginChild("##world"))
		{
			ImGui::EndChild();
			return;
		}
		const std::vector<World::Component*>& found = Work.Scene().Of(World::EnvironmentComponent::TypeName);
		if (found.empty())
		{
			Controls::Quiet("This scene has no environment.");
			if (ImGui::Button("Add one"))
				Work.RunCommand("Create.Environment");
		}
		else
		{
			World::Component& component = *found.front();
			const World::ComponentType* type = World::ComponentTypes::Find(component.Type());
			std::vector<std::string> groups;

			for (const Property& property : type->Properties)
			{
				if (!std::ranges::contains(groups, property.Group)
					&& (Search.empty() || Controls::Matches(Controls::Spaced(property.Name), Search)))
					groups.push_back(property.Group);
			}
			for (const std::string& group : groups)
			{
				ImGui::PushID(group.c_str());
				if (Controls::Section("group", group.empty() ? "Environment" : group)
					&& Controls::BeginProperties("##rows"))
				{
					for (const Property& property : type->Properties)
					{
						if (property.Group != group
							|| (!Search.empty() && !Controls::Matches(Controls::Spaced(property.Name), Search)))
							continue;

						const json before = Properties::Read(property, component.Object());
						const PropertyEdit edit = Controls::Row(property, component.Object(),
							type->Defaults ? type->Defaults->Object() : nullptr);

						if (edit.Started)
						{
							const json after = Properties::Read(property, component.Object());
							Properties::Write(property, component.Object(), before);
							Work.BeginEdit(std::format("Edit {}", Controls::Spaced(property.Name)),
								{ component.Owner->Id });
							Properties::Write(property, component.Object(), after);
						}
						if (edit.Changed)
							Work.Scene().Changed(component);
						if (edit.Finished)
							Work.EndEdit();
					}
					Controls::EndProperties();
				}
				ImGui::PopID();
			}
		}
		const std::vector<World::SceneSource>& sources = Work.Scene().Sources;
		if (!sources.empty() && Search.empty() && Controls::Section("sources", "Sources", Theme::Icon("file-import")))
		{
			for (const World::SceneSource& source : sources)
			{
				ImGui::TextWrapped("%s", source.Path.c_str());
				std::string how = source.Importer;
				for (const auto& [name, value] : source.Options.items())
					how += std::format(", {} {}", name, value.is_string() ? value.get<std::string>() : value.dump());

				ImGui::PushTextWrapPos();
				Controls::Quiet(how);
				ImGui::PopTextWrapPos();
			}
			ImGui::BeginDisabled(!Work.CanReload());
			if (ImGui::Button("Reload", ImVec2(-FLT_MIN, 0.0f)))
				Work.RunCommand("File.Reload");
			ImGui::EndDisabled();
		}
		if (Controls::Section("quality", "Picture", Theme::Icon("image")) && Controls::BeginProperties("##quality"))
		{
			static const Render::RenderSettings plain;
			for (const Property& property : Render::RenderSettings::Describe())
			{
				if (property.Name != "Raw"
					&& (Search.empty() || Controls::Matches(Controls::Spaced(property.Name), Search)))
					Controls::Row(property, &Work.Look, &plain);
			}
			Controls::EndProperties();
		}
		ImGui::EndChild();
	}
}
