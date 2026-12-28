#include "ContentBrowser.hpp"

#include "Details.hpp"
#include "Editor/Core/Commands.hpp"
#include "Editor/Interface/AssetPicker.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"
#include "Engine/Backend/ImGUI/UI/Theme.hpp"

namespace IzEngine::Editor
{
	constexpr size_t MaxThumbnails = 1500;

	Thumbnails::Thumbnails(Session& session) : Work(session) { }

	size_t Thumbnails::Count() const
	{
		return Made.size();
	}

	// The pictures themselves stay until the frame that may show them is over.
	void Thumbnails::Clear()
	{
		Stale = true;
	}

	RHI::Texture* Thumbnails::Find(const Ref<Assets::Asset>& asset)
	{
		if (!asset)
			return nullptr;

		const auto it = Made.find(asset->Id);
		if (it != Made.end())
			it->second.Used = Frame;
		if ((it == Made.end() || it->second.Version != asset->Version) && !std::ranges::contains(Wanted, asset->Id))
			Wanted.push_back(asset->Id);
		return it != Made.end() ? it->second.Picture.get() : nullptr;
	}

	Ref<RHI::Texture> Thumbnails::Upload(const Assets::Texture& texture) const
	{
		std::string error;
		if (texture.Shape == RHI::TextureKind::Volume || !texture.Validate(error))
			return nullptr;

		uint64_t offset = 0;
		uint32_t mip = 0;
		uint32_t width = texture.Width;
		uint32_t height = texture.Height;

		while (mip + 1 < texture.Mips && std::max(width, height) / 2 >= Size
			&& (!RHI::FormatInfo::IsBlock(texture.Format) || (width % 8 == 0 && height % 8 == 0)))
		{
			offset += RHI::FormatInfo::Size(texture.Format, width, height);
			width = std::max(width / 2, 1u);
			height = std::max(height / 2, 1u);
			mip++;
		}
		if (RHI::FormatInfo::IsBlock(texture.Format) && (width % 4 || height % 4))
			return nullptr;

		RHI::TextureDesc desc;
		desc.Name = "Thumbnail";
		desc.Format = texture.Format;
		desc.Width = width;
		desc.Height = height;

		RHI::TextureData data;
		data.Data = texture.Data.data() + offset;
		data.Pitch = RHI::FormatInfo::Pitch(texture.Format, width);
		data.Size = static_cast<uint32_t>(RHI::FormatInfo::Size(texture.Format, width, height));
		return Work.Renderer().Device().CreateTexture(desc, { &data, 1 });
	}

	Ref<RHI::Texture> Thumbnails::Make(const Assets::Asset& asset) const
	{
		std::vector<uint8_t> pixels;
		AssetType* type = Registry::Find<AssetType>(asset.Kind());

		if (!type || !type->Thumbnail(asset, Size, pixels) || pixels.size() != size_t{ Size } * Size * 4)
		{
			if (const auto* texture = dynamic_cast<const Assets::Texture*>(&asset))
				return Upload(*texture);
			if ((!dynamic_cast<const Assets::Mesh*>(&asset) && !dynamic_cast<const Assets::Material*>(&asset))
				|| !Work.Renderer().Thumbnail(Work.Scene().Library, asset, Size, pixels))
				return nullptr;
		}
		RHI::TextureDesc desc;
		desc.Name = "Thumbnail";
		desc.Width = desc.Height = Size;

		const RHI::TextureData data = { pixels.data(), Size * 4, static_cast<uint32_t>(pixels.size()) };
		return Work.Renderer().Device().CreateTexture(desc, { &data, 1 });
	}

	// Outside of ImGui's own drawing.
	void Thumbnails::Pump()
	{
		Frame++;
		if (std::exchange(Stale, false))
		{
			Made.clear();
			Wanted.clear();
		}
		const auto start = std::chrono::steady_clock::now();
		while (!Wanted.empty() && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(4))
		{
			const std::string id = std::move(Wanted.back());
			Wanted.pop_back();
			if (const Ref<Assets::Asset> asset = Work.Scene().Library.FindAny(id))
				Made[id] = { asset->Version, Frame, Make(*asset) };
		}
		if (Wanted.size() > 200)
			Wanted.erase(Wanted.begin(), Wanted.end() - 200);
		if (Made.size() > MaxThumbnails)
			std::erase_if(Made, [this](const auto& entry) { return entry.second.Used + 120 < Frame; });
	}

	void ContentBrowser::RegisterTypes()
	{
		static constexpr std::tuple<const char*, const char*, const char*> kinds[] = { { "Mesh", "Mesh", "cube" },
			{ "Material", "Material", "palette" }, { "Texture", "Texture", "image" },
			{ "Sound", "Sound", "volume-high" }, { "Bake", "Vertex Light", "sun" },
			{ "Attachment", "Game Data", "database" } };
		for (const auto& [kind, label, icon] : kinds)
		{
			Scope<AssetType> type = CreateScope<AssetType>();
			type->Name = kind;
			type->Label = label;
			type->Icon = icon;
			Registry::Add<AssetType>(Commands::Owner, std::move(type));
		}
	}

	static ImU32 KindColor(const std::string& kind)
	{
		static const std::map<std::string, ImU32> colors = { { "Mesh", IM_COL32(72, 190, 210, 255) },
			{ "Material", IM_COL32(100, 190, 90, 255) }, { "Texture", IM_COL32(205, 75, 75, 255) },
			{ "Sound", IM_COL32(120, 130, 240, 255) }, { "Bake", IM_COL32(235, 190, 80, 255) } };
		const auto it = colors.find(kind);
		return it != colors.end() ? it->second : IM_COL32(150, 150, 150, 255);
	}

	static const char* KindIcon(const std::string& kind)
	{
		const AssetType* type = Registry::Find<AssetType>(kind);
		return Theme::Icon(type && !type->Icon.empty() ? type->Icon : "file");
	}

	static std::string FolderOf(const std::string& id)
	{
		const size_t cut = id.find_last_of("/\\");
		return cut == std::string::npos ? "" : id.substr(0, cut);
	}

	ContentBrowser::ContentBrowser(Session& session) : Thumbnails(session), Work(session)
	{
		Name = "Content Browser";
		Title = "Content Browser";
		Icon = "folder-tree";
		Side = DockSide::Bottom;
	}

	const std::string& ContentBrowser::Selected() const
	{
		return Chosen;
	}

	void ContentBrowser::Enter(const std::string& path)
	{
		if (path != Current)
			Trail.push_back(Current);

		Current = path;
		Search.clear();
		Stale = true;
	}

	void ContentBrowser::Show(const std::string& id)
	{
		if (!Work.Scene().Library.Contains(id))
			return;

		Enter(FolderOf(id));
		Kinds.clear();
		Chosen = id;
		Jump = true;
	}

	void ContentBrowser::Forget()
	{
		Thumbnails.Clear();
		Trail.clear();

		if (!Work.Scene().Library.Contains(Chosen))
			Chosen.clear();

		const std::vector<std::string> ids = Work.Scene().Library.Ids();
		if (std::ranges::none_of(ids, [this](const std::string& id) { return id.starts_with(Current + "/"); }))
			Current.clear();
		Stale = true;
	}

	void ContentBrowser::Rebuild()
	{
		Root = {};
		Tiles.clear();

		std::map<std::string, size_t> folders;
		const bool filtered = !Search.empty() || !Kinds.empty();
		const std::string inside = Current.empty() ? "" : Current + "/";

		for (const std::string& id : Work.Scene().Library.Ids())
		{
			const Ref<Assets::Asset> asset = Work.Scene().Library.FindAny(id);
			if (!asset)
				continue;

			const std::string folder = FolderOf(id);
			AssetFolder* at = &Root;

			at->Count++;
			for (const auto part : std::views::split(folder, '/'))
			{
				if (part.empty())
					continue;

				at = &at->Inside[std::string(part.begin(), part.end())];
				at->Count++;
			}
			if (!Current.empty() && folder != Current && !folder.starts_with(inside))
				continue;
			if (!filtered && folder != Current)
			{
				const std::string rest = folder.substr(inside.size());
				folders[rest.substr(0, rest.find('/'))]++;
				continue;
			}
			std::string label = asset->Name.empty() ? id.substr(folder.empty() ? 0 : folder.size() + 1) : asset->Name;
			const std::string kind = asset->Kind();

			if ((!Kinds.empty() && !Kinds.contains(kind))
				|| (!Search.empty() && !Controls::Matches(label, Search) && !Controls::Matches(id, Search)))
				continue;

			Tiles.push_back({ id, std::move(label), kind, asset->Bytes() });
		}
		std::ranges::sort(Tiles, [](const AssetTile& a, const AssetTile& b)
			{ return std::tie(a.Kind, a.Label, a.Id) < std::tie(b.Kind, b.Label, b.Id); });
		std::vector<AssetTile> first;
		for (const auto& [name, count] : folders)
			first.push_back({ inside + name, name, std::format("{} assets", count), 0, true });

		Tiles.insert(Tiles.begin(), std::make_move_iterator(first.begin()), std::make_move_iterator(first.end()));
		Version = Work.Scene().Library.Version();
		Stale = false;
	}

	void ContentBrowser::DrawTree(const AssetFolder& folder, const std::string& path, const std::string& name)
	{
		ImGuiTreeNodeFlags flags =
			ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
		if (folder.Inside.empty())
			flags |= ImGuiTreeNodeFlags_Leaf;
		if (path.empty())
			flags |= ImGuiTreeNodeFlags_DefaultOpen;
		if (path == Current)
			flags |= ImGuiTreeNodeFlags_Selected;
		else if (Current.starts_with(path + "/"))
			ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);

		const bool open = ImGui::TreeNodeEx(path.c_str(), flags, "%s  %s",
			Theme::Icon(path == Current ? "folder-open" : "folder"), name.c_str());
		if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
			Enter(path);

		Controls::Tip(std::format("{} assets", folder.Count));
		if (!open)
			return;

		for (const auto& [child, inside] : folder.Inside)
			DrawTree(inside, path.empty() ? child : path + "/" + child, child);
		ImGui::TreePop();
	}

	void ContentBrowser::DrawBar()
	{
		if (Controls::TextButton(Theme::Icon("file-import"), "Import", "Adds a file's contents to the scene"))
			Work.RunCommand("File.Add");

		ImGui::SameLine();
		ImGui::BeginDisabled(Trail.empty());

		if (Controls::IconButton(Theme::Icon("arrow-left"), "Back"))
		{
			Current = Trail.back();
			Trail.pop_back();
			Stale = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);

		std::string target;
		bool go = ImGui::Button("All");
		std::string path;

		for (const auto part : std::views::split(Current, '/'))
		{
			if (part.empty())
				continue;

			const std::string name(part.begin(), part.end());
			path += (path.empty() ? "" : "/") + name;
			ImGui::SameLine(0.0f, 0.0f);
			Controls::Quiet(">");
			ImGui::SameLine(0.0f, 0.0f);

			if (ImGui::Button(std::format("{}##{}", name, path).c_str()))
			{
				target = path;
				go = true;
			}
		}
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();

		if (go)
			Enter(target);

		const float side = ImGui::GetFrameHeight();
		const float room = Theme::Px(240.0f) + side * 3.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f;

		ImGui::SameLine(
			std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - room - ImGui::GetStyle().WindowPadding.x));
		if (Controls::Search("assets", Search, "Search assets", Theme::Px(240.0f)))
			Stale = true;

		ImGui::SameLine();
		if (Controls::IconButton(Theme::Icon("filter"), "Show only some kinds", !Kinds.empty()))
			ImGui::OpenPopup("##kinds");
		if (ImGui::BeginPopup("##kinds"))
		{
			ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
			for (const Registered<AssetType>& type : Registry::All<AssetType>())
			{
				const bool on = Kinds.contains(type.Item->Name);
				if (ImGui::MenuItem(std::format("{}  {}", Theme::Icon(type.Item->Icon), type.Item->Label).c_str(),
						nullptr, on))
				{
					on ? (void)Kinds.erase(type.Item->Name) : (void)Kinds.insert(type.Item->Name);
					Stale = true;
				}
			}
			ImGui::PopItemFlag();
			ImGui::EndPopup();
		}
		ImGui::SameLine();
		if (Controls::IconButton(Theme::Icon(AsList ? "table-cells" : "list"), "Tiles or a list"))
			AsList = !AsList;

		ImGui::SameLine();
		if (Controls::IconButton(Theme::Icon("sliders"), "Tile size"))
			ImGui::OpenPopup("##size");
		if (ImGui::BeginPopup("##size"))
		{
			ImGui::SetNextItemWidth(Theme::Px(160.0f));
			ImGui::SliderFloat("##tile", &TileSize, 48.0f, 192.0f, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
			ImGui::EndPopup();
		}
	}

	void ContentBrowser::DrawTip(const AssetTile& tile) const
	{
		if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || !ImGui::BeginTooltip())
			return;

		ImGui::PushFont(Theme::Bold);
		ImGui::TextUnformatted(tile.Label.c_str());
		ImGui::PopFont();
		Controls::Quiet(tile.Id);

		if (tile.IsFolder)
			ImGui::TextUnformatted(tile.Kind.c_str());
		else if (const Ref<Assets::Asset> asset = Work.Scene().Library.FindAny(tile.Id))
		{
			const AssetType* type = Registry::Find<AssetType>(tile.Kind);
			ImGui::TextUnformatted(
				std::format("{}, {}", type ? type->Label : tile.Kind, Controls::Bytes(tile.Bytes)).c_str());
			if (const auto* texture = dynamic_cast<const Assets::Texture*>(asset.get()))
				ImGui::Text("%u x %u, %u mips%s", texture->Width, texture->Height, texture->Mips,
					texture->HasAlpha ? ", alpha" : "");
			if (const auto* mesh = dynamic_cast<const Assets::Mesh*>(asset.get()))
				ImGui::Text("%zu vertices, %zu triangles, %zu animations", mesh->Vertices.size(),
					mesh->Indices.size() / 3, mesh->Animations.size());
			if (!asset->Source.empty())
				Controls::Quiet(asset->Source);
		}
		ImGui::EndTooltip();
	}

	void ContentBrowser::DrawTileMenu(const AssetTile& tile)
	{
		if (!ImGui::BeginPopupContextItem("##tile"))
			return;

		Chosen = tile.Id;
		if (tile.IsFolder)
		{
			if (ImGui::MenuItem("Open"))
				Enter(tile.Id);

			ImGui::EndPopup();
			return;
		}
		if (ImGui::MenuItem(std::format("{}  Open", Theme::Icon("pen")).c_str()))
			Work.ShowPanel("Asset");
		if (tile.Kind == "Mesh" && ImGui::MenuItem(std::format("{}  Add to Scene", Theme::Icon("plus")).c_str()))
		{
			Work.BeginEdit(std::format("Add {}", tile.Label), {});
			World::Entity& entity = Work.Create(tile.Label, World::MeshComponent::TypeName);
			entity.Get<World::MeshComponent>()->Mesh = tile.Id;
			Work.Scene().Changed(*entity.Find(World::MeshComponent::TypeName));
			Work.EndEdit();
		}
		if (tile.Kind == "Sound")
		{
			const bool plays = Work.IsListening(tile.Id);
			if (ImGui::MenuItem(
					std::format("{}  {}", Theme::Icon(plays ? "stop" : "play"), plays ? "Stop" : "Listen").c_str()))
				Work.Listen(tile.Id);
			if (ImGui::MenuItem(std::format("{}  Add to Scene", Theme::Icon("plus")).c_str()))
			{
				Work.BeginEdit(std::format("Add {}", tile.Label), {});
				World::Entity& entity = Work.Create(tile.Label, World::SoundComponent::TypeName);
				entity.Get<World::SoundComponent>()->Sound = tile.Id;
				Work.Scene().Changed(*entity.Find(World::SoundComponent::TypeName));
				Work.EndEdit();
			}
		}
		if (const Ref<Assets::Texture> texture = Work.Scene().Library.FindTexture(tile.Id); texture
			&& texture->Shape == RHI::TextureKind::Cube && Work.Scene().Environment()
			&& ImGui::MenuItem(std::format("{}  Use as Sky", Theme::Icon("cloud-sun")).c_str()))
		{
			World::EnvironmentComponent& environment = *Work.Scene().Environment();
			Work.BeginEdit("Sky", { environment.Owner->Id });
			environment.Sky = static_cast<int>(World::SkyKind::Cube);
			environment.SkyMap = tile.Id;
			Work.Scene().Changed(environment);
			Work.EndEdit();
		}
		if (tile.Kind == "Material" && ImGui::MenuItem(std::format("{}  Duplicate", Theme::Icon("copy")).c_str()))
			Show(Work.NewMaterial(tile.Id));
		if (ImGui::MenuItem(std::format("{}  Select What Uses It", Theme::Icon("crosshairs")).c_str()))
		{
			std::vector<World::EntityId> users;
			Work.Scene().Each(
				[&](World::Entity& entity)
				{
					bool uses = false;
					for (const World::ComponentPtr& part : entity.Components())
					{
						const World::ComponentType* type = World::ComponentTypes::Find(part->Type());
						for (const Property& property :
							type ? type->Properties : std::span<const Property>())
							uses |= property.Type == PropertyType::Asset
								&& *static_cast<const std::string*>(property.Access(part->Object())) == tile.Id;
						if (const auto* shown = entity.Get<World::MeshComponent>();
							shown && tile.Kind == "Material" && shown->Material.empty())
						{
							const Ref<Assets::Mesh> mesh = Work.Scene().Library.FindMesh(shown->Mesh);
							uses |= mesh && std::ranges::contains(mesh->Parts, tile.Id, &Assets::SubMesh::Material);
						}
					}
					if (uses)
						users.push_back(entity.Id);
				});
			Work.Select(users);
			Work.Notify(std::format("{} entities use {}", users.size(), tile.Label));
		}
		if (ImGui::MenuItem(std::format("{}  Copy Id", Theme::Icon("copy")).c_str()))
			ImGui::SetClipboardText(tile.Id.c_str());
		ImGui::EndPopup();
	}

	void ContentBrowser::Handle(const AssetTile& tile)
	{
		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			if (tile.IsFolder)
				Enter(tile.Id);
			else if (tile.Kind == "Sound")
				Work.Listen(tile.Id);
			else
				Work.ShowPanel("Asset");
		}
		if (!tile.IsFolder && ImGui::BeginDragDropSource())
		{
			ImGui::SetDragDropPayload(AssetPicker::Payload, tile.Id.data(), tile.Id.size());
			ImGui::Text("%s  %s", KindIcon(tile.Kind), tile.Label.c_str());
			ImGui::EndDragDropSource();
		}
		DrawTip(tile);
		DrawTileMenu(tile);
	}

	void ContentBrowser::DrawTiles()
	{
		const float size = Theme::Px(TileSize);
		const float line = ImGui::GetTextLineHeight();
		const float gap = Theme::Px(8.0f);
		const ImVec2 full(size, size + line * 2.0f + Theme::Px(12.0f));
		const int columns = std::max(static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (full.x + gap)), 1);
		const int rows = (static_cast<int>(Tiles.size()) + columns - 1) / columns;
		const auto chosen = Jump ? std::ranges::find(Tiles, Chosen, &AssetTile::Id) : Tiles.end();

		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
		ImGuiListClipper clipper;
		clipper.Begin(rows, full.y + gap);
		if (chosen != Tiles.end())
			clipper.IncludeItemByIndex(static_cast<int>(chosen - Tiles.begin()) / columns);

		while (clipper.Step())
		{
			for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++)
			{
				for (int column = 0; column < columns; column++)
				{
					const size_t index = static_cast<size_t>(row * columns + column);
					if (index >= Tiles.size())
						break;

					// A copy: opening a folder from here replaces the list.
					const AssetTile tile = Tiles[index];
					if (column)
						ImGui::SameLine();

					ImGui::PushID(tile.Id.c_str());
					const ImVec2 at = ImGui::GetCursorScreenPos();
					if (ImGui::InvisibleButton("##tile", full))
						Chosen = tile.Id;
					if (Jump && tile.Id == Chosen)
						ImGui::SetScrollHereY(0.5f);

					const bool over = ImGui::IsItemHovered();
					ImDrawList* list = ImGui::GetWindowDrawList();
					const ImVec2 end(at.x + full.x, at.y + full.y);
					const bool on = tile.Id == Chosen;

					list->AddRectFilled(at, end,
						on ? Theme::Accent()
							: over ? IM_COL32(66, 66, 66, 255)
								   : IM_COL32(44, 44, 44, 255),
						Theme::Px(4.0f));
					const ImVec2 corner(at.x + size, at.y + size);
					const Ref<Assets::Asset> asset = tile.IsFolder ? nullptr : Work.Scene().Library.FindAny(tile.Id);
					RHI::Texture* picture =
						asset && tile.Kind != "Bake" && tile.Kind != "Attachment" && tile.Kind != "Sound"
						? Thumbnails.Find(asset)
						: nullptr;

					if (!tile.IsFolder)
						list->AddRectFilled(at, corner, IM_COL32(26, 26, 26, 255), Theme::Px(4.0f),
							ImDrawFlags_RoundCornersTop);
					if (picture)
					{
						const float wide = static_cast<float>(picture->Desc.Width);
						const float tall = static_cast<float>(picture->Desc.Height);
						const float scale = size / std::max(wide, tall);
						const ImVec2 half(wide * scale * 0.5f, tall * scale * 0.5f);
						const ImVec2 center(at.x + size * 0.5f, at.y + size * 0.5f);
						list->AddImage(reinterpret_cast<ImTextureID>(picture->Native()),
							ImVec2(center.x - half.x, center.y - half.y), ImVec2(center.x + half.x, center.y + half.y));
					}
					else
					{
						const char* icon = tile.IsFolder ? Theme::Icon("folder") : KindIcon(tile.Kind);
						const float large = size * (tile.IsFolder ? 0.62f : 0.36f);
						const ImVec2 extent = Theme::Regular->CalcTextSizeA(large, FLT_MAX, 0.0f, icon);
						list->AddText(Theme::Regular, large,
							ImVec2(at.x + (size - extent.x) * 0.5f, at.y + (size - extent.y) * 0.5f),
							tile.IsFolder ? IM_COL32(200, 160, 85, 255) : KindColor(tile.Kind), icon);
					}
					if (!tile.IsFolder)
						list->AddRectFilled(ImVec2(at.x, corner.y), ImVec2(corner.x, corner.y + Theme::Px(3.0f)),
							KindColor(tile.Kind));

					const ImVec4 clip(at.x + 4.0f, corner.y, end.x - 4.0f, end.y);
					list->AddText(Theme::Regular, ImGui::GetFontSize() * 0.92f,
						ImVec2(at.x + Theme::Px(5.0f), corner.y + Theme::Px(5.0f)), IM_COL32(225, 225, 225, 255),
						tile.Label.c_str(), nullptr, 0.0f, &clip);
					const AssetType* type = Registry::Find<AssetType>(tile.Kind);
					const std::string under = type ? type->Label : tile.Kind;

					list->AddText(Theme::Regular, ImGui::GetFontSize() * 0.82f,
						ImVec2(at.x + Theme::Px(5.0f), corner.y + line + Theme::Px(6.0f)),
						on ? IM_COL32(220, 230, 245, 255) : Theme::Quiet, under.c_str(), nullptr, 0.0f, &clip);
					Handle(tile);
					ImGui::PopID();
				}
			}
		}
		ImGui::PopStyleVar();
	}

	void ContentBrowser::DrawList()
	{
		if (!ImGui::BeginTable("##list", 4,
				ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable
					| ImGuiTableFlags_BordersInnerV))
			return;

		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.35f);
		ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.12f);
		ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthStretch, 0.1f);
		ImGui::TableSetupColumn("Id", ImGuiTableColumnFlags_WidthStretch, 0.43f);
		ImGui::TableHeadersRow();

		ImGuiListClipper clipper;
		clipper.Begin(static_cast<int>(Tiles.size()));
		while (clipper.Step())
		{
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd && i < static_cast<int>(Tiles.size()); i++)
			{
				const AssetTile tile = Tiles[static_cast<size_t>(i)];
				ImGui::PushID(tile.Id.c_str());
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::PushStyleColor(ImGuiCol_Text,
					tile.IsFolder ? IM_COL32(200, 160, 85, 255) : KindColor(tile.Kind));
				ImGui::TextUnformatted(tile.IsFolder ? Theme::Icon("folder") : KindIcon(tile.Kind));
				ImGui::PopStyleColor();
				ImGui::SameLine();

				if (ImGui::Selectable(tile.Label.c_str(), tile.Id == Chosen,
						ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
					Chosen = tile.Id;

				Handle(tile);
				ImGui::TableNextColumn();
				Controls::Quiet(tile.Kind);
				ImGui::TableNextColumn();
				Controls::Quiet(tile.IsFolder ? "" : Controls::Bytes(tile.Bytes));
				ImGui::TableNextColumn();
				Controls::Quiet(tile.Id);
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}

	void ContentBrowser::Draw(IEditor&)
	{
		if (Stale || Version != Work.Scene().Library.Version())
			Rebuild();

		DrawBar();
		if (ImGui::BeginTable("##split", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
		{
			ImGui::TableSetupColumn("Folders", ImGuiTableColumnFlags_WidthFixed, Theme::Px(200.0f));
			ImGui::TableSetupColumn("Assets", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();

			const float foot = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().CellPadding.y;
			if (ImGui::BeginChild("##folders", ImVec2(0.0f, -foot)))
				DrawTree(Root, "", "Content");

			ImGui::EndChild();
			ImGui::TableNextColumn();

			if (ImGui::BeginChild("##assets", ImVec2(0.0f, -foot)))
			{
				if (Tiles.empty())
					Controls::Quiet(Search.empty() && Kinds.empty()
							? "Nothing here yet. Open a map, or drop a file on the window."
							: "Nothing matches.");
				else if (AsList)
					DrawList();
				else
					DrawTiles();
				if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered()
					&& ImGui::IsMouseReleased(ImGuiMouseButton_Right))
					ImGui::OpenPopup("##new");
				if (ImGui::BeginPopup("##new"))
				{
					if (ImGui::MenuItem(std::format("{}  New Material", Theme::Icon("palette")).c_str()))
						Show(Work.NewMaterial());
					if (ImGui::MenuItem(std::format("{}  Import...", Theme::Icon("file-import")).c_str()))
						Work.RunCommand("File.Add");
					ImGui::EndPopup();
				}
			}
			ImGui::EndChild();
			Jump = false;

			const uint64_t bytes = std::ranges::fold_left(Tiles, uint64_t{ 0 },
				[](uint64_t sum, const AssetTile& tile) { return sum + tile.Bytes; });
			Controls::Quiet(
				std::format("{} {}, {}", Tiles.size(), Tiles.size() == 1 ? "item" : "items", Controls::Bytes(bytes)));
			ImGui::EndTable();
		}
	}

	AssetPanel::AssetPanel(Session& session, ContentBrowser& browser) : Work(session), Browser(browser)
	{
		Name = "Asset";
		Title = "Asset";
		Icon = "palette";
		Side = DockSide::Right;
		Open = false;
	}

	void AssetPanel::Draw(IEditor&)
	{
		const std::string id = Browser.Selected();
		const Ref<Assets::Asset> asset = Work.Scene().Library.FindAny(id);

		if (!asset)
		{
			Controls::Quiet("Choose something in the Content Browser.");
			return;
		}
		ImGui::PushFont(Theme::Bold);
		ImGui::TextUnformatted(asset->Name.empty() ? id.c_str() : asset->Name.c_str());
		ImGui::PopFont();
		Controls::Quiet(id);

		if (!asset->Source.empty())
			Controls::Quiet(asset->Source);
		if (ImGui::BeginChild("##asset"))
		{
			const auto* texture = dynamic_cast<const Assets::Texture*>(asset.get());
			const RHI::Texture* picture = texture && texture->Shape == RHI::TextureKind::Flat
				? Work.Renderer().Resources().Find(std::static_pointer_cast<Assets::Texture>(asset))
				: texture || dynamic_cast<const Assets::Bake*>(asset.get()) ? nullptr
																			: Browser.Thumbnails.Find(asset);

			if (picture)
			{
				const float wide =
					std::min(ImGui::GetContentRegionAvail().x, texture ? Theme::Px(420.0f) : Theme::Px(192.0f));
				ImGui::Image(reinterpret_cast<ImTextureID>(picture->Native()),
					ImVec2(wide,
						wide * static_cast<float>(picture->Desc.Height)
							/ static_cast<float>(std::max(picture->Desc.Width, 1u))));
			}
			const auto fact = [](const char* name, const std::string& value)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(name);
				ImGui::TableNextColumn();
				Controls::Quiet(value);
			};
			if (Controls::BeginProperties("##facts"))
			{
				fact("Kind", asset->Kind());
				fact("Size", Controls::Bytes(asset->Bytes()));

				if (texture)
				{
					fact("Picture", std::format("{} x {}", texture->Width, texture->Height));
					fact("Mips", std::to_string(texture->Mips));
					fact("Alpha", texture->HasAlpha ? "Yes" : "No");
				}
				if (const auto* mesh = dynamic_cast<const Assets::Mesh*>(asset.get()))
				{
					fact("Vertices", std::to_string(mesh->Vertices.size()));
					fact("Triangles", std::to_string(mesh->Indices.size() / 3));
					fact("Parts", std::to_string(mesh->Parts.size()));
					fact("Nodes", std::to_string(mesh->Nodes.size()));

					for (const Assets::Animation& animation : mesh->Animations)
						fact(animation.Name.empty() ? "Animation" : animation.Name.c_str(),
							std::format("{:.2f} s", animation.Duration));
				}
				if (const auto* sound = dynamic_cast<const Assets::Sound*>(asset.get()))
					fact("Format", sound->Format);
				Controls::EndProperties();
			}
			if (dynamic_cast<const Assets::Material*>(asset.get()))
			{
				Controls::Search("material", Search, "Search properties");
				ImGui::Spacing();
				Details::MaterialRows(Work, id, Search);
			}
			if (const auto* mesh = dynamic_cast<const Assets::Mesh*>(asset.get());
				mesh && Controls::Section("parts", "Materials", Theme::Icon("palette")))
			{
				std::set<std::string> seen;
				for (const Assets::SubMesh& part : mesh->Parts)
				{
					if (!part.Material.empty() && seen.insert(part.Material).second
						&& ImGui::Selectable(part.Material.c_str()))
						Browser.Show(part.Material);
				}
			}
			if (const auto* data = dynamic_cast<const Assets::Attachment*>(asset.get()))
				Controls::Quiet(std::format("{}\n{}", data->Type,
					data->Info.dump(2, ' ', false, nlohmann::json::error_handler_t::replace).substr(0, 4000)));
		}
		ImGui::EndChild();
	}
}
