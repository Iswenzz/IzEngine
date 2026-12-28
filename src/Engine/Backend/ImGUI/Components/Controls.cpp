#include "Controls.hpp"

namespace IzEngine
{
	bool Controls::IconButton(const char* icon, const char* tip, bool lit, float size)
	{
		const float side = size > 0.0f ? size : ImGui::GetFrameHeight();
		ImGui::PushID(tip);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, lit ? Theme::Accent() : IM_COL32(0, 0, 0, 0));

		if (lit)
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);

		const bool pressed = ImGui::Button(std::format("{}###button", icon).c_str(), ImVec2(side, side));
		if (lit)
			ImGui::PopStyleColor();

		ImGui::PopStyleColor();
		ImGui::PopStyleVar(2);
		ImGui::PopID();
		Tip(tip);
		return pressed;
	}

	bool Controls::TextButton(const char* icon, const char* label, const char* tip, bool lit)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, lit ? Theme::Accent() : IM_COL32(0, 0, 0, 0));

		const bool pressed = ImGui::Button(std::format("{}  {}##{}", icon, label, tip).c_str());
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();
		Tip(tip);
		return pressed;
	}

	// The name of something put away at an edge of the screen. Along the sides it reads downwards.
	bool Controls::EdgeTab(const char* icon, const std::string& title, ImGuiDir edge, bool lit)
	{
		const bool upright = edge == ImGuiDir_Left || edge == ImGuiDir_Right;
		const std::string text = std::format("{}  {}", icon, title);
		const ImVec2 words = ImGui::CalcTextSize(text.c_str());
		const float thick = ImGui::GetFrameHeight();
		const float length = words.x + Theme::Px(16.0f);

		const ImVec2 at = ImGui::GetCursorScreenPos();
		const ImVec2 size = upright ? ImVec2(thick, length) : ImVec2(length, thick);
		const ImVec2 end(at.x + size.x, at.y + size.y);

		// On the press: the click also takes the focus from what this tab opened.
		const bool pressed = ImGui::InvisibleButton(title.c_str(), size, ImGuiButtonFlags_PressedOnClick);
		const bool marked = lit || ImGui::IsItemHovered();
		const ImU32 color = marked ? ImGui::GetColorU32(ImGuiCol_Text) : Theme::Quiet;
		const ImU32 line = marked ? Theme::Accent() : ImGui::GetColorU32(ImGuiCol_Border);
		const float width = Theme::Px(3.0f);
		ImDrawList& draw = *ImGui::GetWindowDrawList();

		if (!upright)
		{
			draw.AddRectFilled(ImVec2(at.x, end.y - width), end, line);
			draw.AddText(ImVec2(at.x + Theme::Px(8.0f), std::round(at.y + (thick - words.y) * 0.5f)), color,
				text.c_str());
			return pressed;
		}
		const float outer = edge == ImGuiDir_Left ? at.x : end.x - width;
		draw.AddRectFilled(ImVec2(outer, at.y), ImVec2(outer + width, end.y), line);

		// Written across the screen, where none of it is cut off, then turned into its place.
		const ImVec2 written = ImGui::GetMainViewport()->Pos;
		const ImVec2 corner(std::round(at.x + (thick + words.y) * 0.5f), at.y + Theme::Px(8.0f));
		draw.PushClipRectFullScreen();
		const int first = draw.VtxBuffer.Size;
		draw.AddText(written, color, text.c_str());

		for (int i = first; i < draw.VtxBuffer.Size; i++)
		{
			ImVec2& point = draw.VtxBuffer[i].pos;
			point = ImVec2(corner.x - (point.y - written.y), corner.y + (point.x - written.x));
		}
		draw.PopClipRect();
		return pressed;
	}

	void Controls::Tip(const std::string& text)
	{
		if (!text.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", text.c_str());
	}

	void Controls::Quiet(const std::string& text)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, Theme::Quiet);
		ImGui::TextUnformatted(text.c_str());
		ImGui::PopStyleColor();
	}

	bool Controls::Search(const char* id, std::string& text, const char* hint, float width)
	{
		ImGui::PushID(id);
		const float side = ImGui::GetFrameHeight();
		const float full = width > 0.0f ? width : ImGui::GetContentRegionAvail().x + width + 1.0f;
		const ImVec2 at = ImGui::GetCursorScreenPos();

		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(side, ImGui::GetStyle().FramePadding.y));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, side * 0.5f);
		ImGui::SetNextItemWidth(full);
		ImGui::SetNextItemAllowOverlap();

		bool changed = ImGui::InputTextWithHint("##search", hint, &text);
		ImGui::PopStyleVar(2);
		ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + side * 0.28f, at.y + ImGui::GetStyle().FramePadding.y),
			Theme::Quiet, Theme::Icon("magnifying-glass"));

		if (!text.empty())
		{
			ImGui::SetCursorScreenPos(ImVec2(at.x + full - side, at.y));
			if (IconButton(Theme::Icon("xmark"), "Clear"))
			{
				text.clear();
				changed = true;
			}
			ImGui::SetCursorScreenPos(at);
			ImGui::Dummy(ImVec2(full, side));
		}
		ImGui::PopID();
		return changed;
	}

	bool Controls::Matches(const std::string& text, const std::string& search)
	{
		for (const auto word : std::views::split(search, ' '))
		{
			if (word.empty())
				continue;

			const auto same = [](char a, char b)
			{ return std::tolower(static_cast<uint8_t>(a)) == std::tolower(static_cast<uint8_t>(b)); };
			if (std::ranges::search(text, word, same).empty())
				return false;
		}
		return true;
	}

	bool Controls::Section(const char* id, const std::string& label, const char* icon, bool* removed)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		ImGui::PushFont(Theme::Bold);

		const std::string text = icon ? std::format("{}  {}###{}", icon, label, id) : std::format("{}###{}", label, id);
		const bool open = removed ? ImGui::CollapsingHeader(text.c_str(), removed, ImGuiTreeNodeFlags_DefaultOpen)
								  : ImGui::CollapsingHeader(text.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

		ImGui::PopFont();
		ImGui::PopStyleVar(2);
		return open;
	}

	bool Controls::BeginProperties(const char* id)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(Theme::Px(8.0f), Theme::Px(2.0f)));
		if (!ImGui::BeginTable(id, 3,
				ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInner | ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::PopStyleVar();
			return false;
		}
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.40f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.60f);
		ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize,
			ImGui::GetFrameHeight());
		return true;
	}

	void Controls::EndProperties()
	{
		ImGui::EndTable();
		ImGui::PopStyleVar();
	}

	// "FieldOfView" as "Field of view".
	std::string Controls::Spaced(const std::string& name)
	{
		std::string out;
		for (size_t i = 0; i < name.size(); i++)
		{
			const bool upper = std::isupper(static_cast<uint8_t>(name[i]));
			const bool word = i && upper && !std::isupper(static_cast<uint8_t>(name[i - 1]));
			const bool last = i && upper && i + 1 < name.size() && std::islower(static_cast<uint8_t>(name[i + 1]));

			if (word || last)
				out.push_back(' ');

			const bool acronym = upper && i + 1 < name.size() && std::isupper(static_cast<uint8_t>(name[i + 1]));
			out.push_back(
				i && word && !acronym ? static_cast<char>(std::tolower(static_cast<uint8_t>(name[i]))) : name[i]);
		}
		return out;
	}

	std::string Controls::Bytes(uint64_t bytes)
	{
		if (bytes < 1024)
			return std::format("{} B", bytes);

		double size = static_cast<double>(bytes) / 1024.0;
		const char* unit = "KB";

		for (const char* next : { "MB", "GB" })
		{
			if (size < 1024.0)
				break;

			size /= 1024.0;
			unit = next;
		}
		return std::format("{:.1f} {}", size, unit);
	}

	static void Note(PropertyEdit& edit, bool changed)
	{
		edit.Started |= ImGui::IsItemActivated();
		edit.Changed |= changed;
		edit.Finished |= ImGui::IsItemDeactivated();
	}

	PropertyEdit Controls::Vector(const char* id, float* values, float step, const char* format, float unset)
	{
		PropertyEdit edit;
		ImGui::PushID(id);
		static constexpr ImU32 colors[] = { Theme::AxisX, Theme::AxisY, Theme::AxisZ };
		const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
		const float width = std::max((ImGui::GetContentRegionAvail().x - gap * 2.0f) / 3.0f, Theme::Px(30.0f));

		for (int i = 0; i < 3; i++)
		{
			ImGui::PushID(i);
			if (i)
				ImGui::SameLine(0.0f, gap);

			ImGui::SetNextItemWidth(width);
			Note(edit,
				ImGui::DragFloat("##value", &values[i], step, 0.0f, 0.0f, format, ImGuiSliderFlags_NoRoundToFormat));

			const ImVec2 min = ImGui::GetItemRectMin();
			const ImVec2 max = ImGui::GetItemRectMax();

			ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2(min.x + Theme::Px(3.0f), max.y), colors[i],
				Theme::Px(3.0f), ImDrawFlags_RoundCornersLeft);
			if (ImGui::IsItemClicked(ImGuiMouseButton_Middle))
			{
				values[i] = unset;
				edit.Started = edit.Changed = edit.Finished = true;
			}
			ImGui::PopID();
		}
		ImGui::PopID();
		return edit;
	}

	static void EditPairs(Pairs& pairs, PropertyEdit& edit)
	{
		bool changed = false;
		std::string removed;
		std::pair<std::string, std::string> renamed;

		// A new name is a new row, so whoever went on to its value is taken along.
		static std::string next;
		std::string held;
		const float side = ImGui::GetFrameHeight();

		for (auto& [key, value] : pairs)
		{
			ImGui::PushID(key.c_str());
			const float half = (ImGui::GetContentRegionAvail().x - side) * 0.5f - ImGui::GetStyle().ItemInnerSpacing.x;
			std::string name = key;

			ImGui::SetNextItemWidth(half);
			const bool entered = ImGui::InputText("##key", &name, ImGuiInputTextFlags_EnterReturnsTrue);
			if ((entered || ImGui::IsItemDeactivatedAfterEdit()) && !name.empty() && !pairs.contains(name))
				renamed = { key, name };

			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::SetNextItemWidth(half);

			if (next == key)
			{
				ImGui::SetKeyboardFocusHere();
				next.clear();
			}
			Note(edit, ImGui::InputText("##value", &value));
			if (ImGui::IsItemActive())
				held = key;

			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			if (Controls::IconButton(Theme::Icon("trash"), "Remove"))
				removed = key;

			// The new name would take the row from under the button that is being pressed.
			if (ImGui::IsItemActive() && renamed.first == key)
				renamed = {};
			ImGui::PopID();
		}
		const bool onward = !held.empty() && held == renamed.first;
		if (!renamed.first.empty())
		{
			auto node = pairs.extract(renamed.first);
			node.key() = renamed.second;
			if (onward)
				next = renamed.second;

			pairs.insert(std::move(node));
			changed = true;
		}
		if (!removed.empty())
			changed |= pairs.erase(removed) > 0;
		if (ImGui::SmallButton("Add a key"))
		{
			std::string name = "key";
			for (int i = 2; pairs.contains(name); i++)
				name = std::format("key{}", i);

			pairs[name];
			changed = true;
		}
		if (!changed)
			return;

		edit.Changed = true;
		edit.Started |= held.empty();
		edit.Finished |= held.empty() || onward;
	}

	// One of the names a property may have; none is what the engine does by itself.
	static bool EditName(const Property& property, std::string& name, bool mixed, const char* none)
	{
		const std::string before = name;
		const std::vector<std::string> names = property.Names();
		const bool known = name.empty() || std::ranges::contains(names, name);

		if (!known)
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::Bad);
		const bool open = ImGui::BeginCombo("##value", mixed ? "Different values" : name.empty() ? none : name.c_str());
		if (!known)
			ImGui::PopStyleColor();
		if (!open)
			return false;

		bool picked = ImGui::Selectable(none, name.empty() && !mixed);
		if (picked)
			name.clear();
		for (const std::string& other : names)
		{
			if (ImGui::Selectable(other.c_str(), other == name && !mixed))
			{
				name = other;
				picked = true;
			}
		}
		ImGui::EndCombo();
		return picked && (mixed || name != before);
	}

	// A row for each. Only values that are not as they come are kept.
	PropertyEdit Controls::Values(std::span<const Parameter> parameters, nlohmann::json& values)
	{
		PropertyEdit edit;
		for (const Parameter& parameter : parameters)
		{
			Loose loose = Properties::Take(parameter, values);
			const Loose usual = Properties::Take(parameter, nullptr);
			const PropertyEdit now = Row(parameter.About, &loose, &usual);

			edit.Started |= now.Started;
			edit.Changed |= now.Changed;
			edit.Finished |= now.Finished;
			if (!now.Changed)
				continue;

			if (!Properties::Equal(parameter.About, &loose, &usual))
				values[parameter.About.Name] = Properties::Read(parameter.About, &loose);
			else if (values.is_object())
				values.erase(parameter.About.Name);
			if (values.empty())
				values = nullptr;
		}
		return edit;
	}

	static void EditValues(const Property& property, Pick& pick, PropertyEdit& edit)
	{
		if (pick.Name.empty() || !property.Parameters)
			return;

		ImGui::Indent();
		const PropertyEdit now = Controls::Values(property.Parameters(pick.Name), pick.Values);
		ImGui::Unindent();

		edit.Started |= now.Started;
		edit.Changed |= now.Changed;
		edit.Finished |= now.Finished;
	}

	// Each with its values, in the order they come; the last row adds one.
	static void EditPicks(const Property& property, std::vector<Pick>& picks, PropertyEdit& edit)
	{
		std::optional<size_t> removed;
		std::optional<size_t> raised;

		for (size_t i = 0; i < picks.size(); i++)
		{
			ImGui::PushID(static_cast<int>(i));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(picks[i].Name.c_str());
			ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 2.0f);

			ImGui::BeginDisabled(i == 0);
			if (Controls::IconButton(Theme::Icon("arrow-up"), "Earlier"))
				raised = i;
			ImGui::EndDisabled();
			ImGui::SameLine(0.0f, 0.0f);

			if (Controls::IconButton(Theme::Icon("trash"), "Remove"))
				removed = i;
			EditValues(property, picks[i], edit);
			ImGui::PopID();
		}
		if (raised)
			std::swap(picks[*raised], picks[*raised - 1]);
		if (removed)
			picks.erase(picks.begin() + static_cast<ptrdiff_t>(*removed));
		if (raised || removed)
			edit.Started = edit.Changed = edit.Finished = true;
	}

	PropertyEdit Controls::Row(const Property& property, void* object, const void* defaults, bool mixed)
	{
		PropertyEdit edit;
		void* value = property.Access(object);

		ImGui::PushID(property.Name.c_str());
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Spaced(property.Name).c_str());
		Tip(property.Help);
		ImGui::TableNextColumn();
		ImGui::BeginDisabled(property.ReadOnly && property.Type != PropertyType::Asset);
		ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed);
		ImGui::SetNextItemWidth(-FLT_MIN);

		const bool ranged = property.Max > property.Min;
		const float span = ranged ? property.Max - property.Min : 0.0f;
		const float step = property.Step > 0.0f ? property.Step : ranged && span <= 20.0f ? span / 400.0f : 0.1f;
		const float low = ranged ? property.Min : 0.0f;
		const float high = ranged ? property.Max : 0.0f;

		// Without a range this would hold a number at 0.
		const ImGuiSliderFlags kept = ranged ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None;
		const auto once = [&](bool changed)
		{
			if (changed)
				edit.Started = edit.Changed = edit.Finished = true;
		};
		switch (property.Type)
		{
		case PropertyType::Bool:
			once(ImGui::Checkbox("##value", static_cast<bool*>(value)));
			break;
		case PropertyType::Int:
			Note(edit,
				ImGui::DragInt("##value", static_cast<int*>(value), 0.25f, static_cast<int>(low),
					static_cast<int>(high), "%d", kept));
			break;
		case PropertyType::Float:
			if (ranged && span <= 20.0f)
				Note(edit,
					ImGui::SliderFloat("##value", static_cast<float*>(value), low, high, "%.3f",
						ImGuiSliderFlags_AlwaysClamp));
			else
				Note(edit, ImGui::DragFloat("##value", static_cast<float*>(value), step, low, high, "%.3f", kept));
			break;
		case PropertyType::Vec2:
			Note(edit, ImGui::DragFloat2("##value", static_cast<float*>(value), step, low, high, "%.3f", kept));
			break;
		case PropertyType::Vec3:
			edit = Vector("##value", static_cast<float*>(value), step);
			break;
		case PropertyType::Vec4:
			Note(edit, ImGui::DragFloat4("##value", static_cast<float*>(value), step, low, high, "%.3f", kept));
			break;
		case PropertyType::Color:
			Note(edit,
				ImGui::ColorEdit3("##value", static_cast<float*>(value),
					ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR));
			break;
		case PropertyType::Color4:
			Note(edit,
				ImGui::ColorEdit4("##value", static_cast<float*>(value),
					ImGuiColorEditFlags_Float | ImGuiColorEditFlags_AlphaPreviewHalf));
			break;
		case PropertyType::Rotation:
		{
			auto& rotation = *static_cast<glm::quat*>(value);
			vec3 angles = glm::degrees(glm::eulerAngles(rotation));

			edit = Vector("##value", &angles.x, 0.5f, "%.2f");
			if (edit.Changed)
				rotation = glm::quat(glm::radians(angles));
			break;
		}
		case PropertyType::String:
			if (property.Names)
				once(EditName(property, *static_cast<std::string*>(value), mixed, "Usual"));
			else
				Note(edit, ImGui::InputText("##value", static_cast<std::string*>(value)));
			break;
		case PropertyType::Pick:
		{
			auto& pick = *static_cast<Pick*>(value);
			if (EditName(property, pick.Name, mixed, "Usual"))
			{
				pick.Values = nullptr;
				once(true);
			}
			break;
		}
		case PropertyType::Picks:
		{
			std::string added;
			if (EditName(property, added, false, "Add one"))
			{
				static_cast<std::vector<Pick>*>(value)->push_back({ added });
				once(true);
			}
			break;
		}
		case PropertyType::Choice:
		{
			int& at = *static_cast<int*>(value);
			const std::string shown = at >= 0 && at < static_cast<int>(property.Options.size())
				? property.Options[static_cast<size_t>(at)]
				: std::to_string(at);

			if (ImGui::BeginCombo("##value", mixed ? "Different values" : shown.c_str()))
			{
				for (int i = 0; i < static_cast<int>(property.Options.size()); i++)
				{
					if (ImGui::Selectable(property.Options[static_cast<size_t>(i)].c_str(), i == at && !mixed))
					{
						at = i;
						once(true);
					}
				}
				ImGui::EndCombo();
			}
			break;
		}
		case PropertyType::Flags:
		{
			int& bits = *static_cast<int*>(value);
			std::string shown;

			for (size_t i = 0; i < property.Options.size(); i++)
			{
				if (bits & 1 << i)
					shown += (shown.empty() ? "" : ", ") + property.Options[i];
			}
			if (ImGui::BeginCombo("##value", shown.empty() ? "None" : shown.c_str()))
			{
				for (size_t i = 0; i < property.Options.size(); i++)
					once(ImGui::CheckboxFlags(property.Options[i].c_str(), &bits, 1 << i));
				ImGui::EndCombo();
			}
			break;
		}
		case PropertyType::Asset:
			once(PickAsset && PickAsset("##value", property.Asset, *static_cast<std::string*>(value), property.ReadOnly));
			break;
		case PropertyType::Pairs:
			EditPairs(*static_cast<Pairs*>(value), edit);
			break;
		}
		ImGui::PopItemFlag();
		ImGui::EndDisabled();

		ImGui::TableNextColumn();
		if (defaults && !property.ReadOnly && !Properties::Equal(property, object, defaults))
		{
			if (IconButton(Theme::Icon("rotate-left"), "Back to the default"))
			{
				edit.Reset = true;
				Properties::Write(property, object, Properties::Read(property, defaults));
				once(true);
			}
		}
		if (!mixed && property.Type == PropertyType::Pick)
			EditValues(property, *static_cast<Pick*>(value), edit);
		if (!mixed && property.Type == PropertyType::Picks)
			EditPicks(property, *static_cast<std::vector<Pick>*>(value), edit);
		ImGui::PopID();
		return edit;
	}
}
