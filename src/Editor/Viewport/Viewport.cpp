#include "Viewport.hpp"

#include "Editor/Interface/AssetPicker.hpp"

#include "Engine/Backend/ImGUI/Components/Controls.hpp"
#include "Engine/Backend/ImGUI/UI/Theme.hpp"
#include "Engine/Backend/ImGUI/UI/UI.hpp"
#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Engine/Renderer/3D/Pass.hpp"

#include <glm/gtc/constants.hpp>

namespace IzEngine::Editor
{
	using World::Entity;
	using World::EntityId;

	constexpr float ClickPixels = 3.0f;
	constexpr size_t MaxMarkers = 1500;
	constexpr float AxesRadius = 34.0f;

	Viewport::Viewport(Session& session) : Work(session)
	{
		Name = "Viewport";
		Title = "Viewport";
		Icon = "video";
		Side = DockSide::Center;
		Closable = false;
		Flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	}

	bool Viewport::IsFlying() const
	{
		return Dragging == ViewportDrag::Look;
	}

	bool Viewport::IsPlaying() const
	{
		return Dragging == ViewportDrag::Play;
	}

	void Viewport::Forget()
	{
		Handles.Forget();
		Dragging = ViewportDrag::None;
	}

	bool Viewport::IsBusy() const
	{
		return Began || Dragging != ViewportDrag::None || Handles.IsDragging();
	}

	bool Viewport::IsHovered() const
	{
		return Hovered;
	}

	const ViewFrame& Viewport::Frame() const
	{
		return Shown;
	}

	ImVec2 Viewport::Grip(int axis) const
	{
		return Handles.Grip(Shown, Work.Handles, axis);
	}

	float Viewport::TakeLongest()
	{
		return std::exchange(Longest, 0.0f);
	}

	float Viewport::Reach() const
	{
		const Assets::Bounds box = Work.Renderer().Layout().Box;
		return std::clamp(Assets::BoundsMath::Valid(box) ? Assets::BoundsMath::Radius(box) : 10.0f, 5.0f, 5000.0f);
	}

	void Viewport::Run(Play::Game& game, float delta) const
	{
		if (Work.Paused)
			return;

		game.Wanted = IsPlaying() ? Play::Controls::Read(delta) : Play::Controls();
		game.Update(delta);
	}

	// Has to run before ImGui's frame is drawn.
	void Viewport::Render(float delta)
	{
		Time += Work.Paused ? 0.0f : delta;

		// By the clock: delta is cut short so that nothing leaps after a stall.
		const auto now = std::chrono::steady_clock::now();
		if (Drawn != std::chrono::steady_clock::time_point())
			Longest = std::max(Longest, std::chrono::duration<float, std::milli>(now - Drawn).count());

		Drawn = now;
		Frames.push_back(delta * 1000.0f);

		if (Frames.size() > 120)
			Frames.erase(Frames.begin());
		if (!Width || !Height)
			return;

		Play::Game* game = Work.Game();
		if (game)
			Run(*game, delta);

		AddShapeLines();
		Render::ViewSetup setup;
		setup.Camera = game ? game->View : Work.View;
		setup.Settings = Work.Look;

		// Raw leaves out the step that makes the picture shown here.
		setup.Settings.Raw = false;
		setup.Width = Width;
		setup.Height = Height;
		setup.Time = Time;
		setup.Delta = delta;
		setup.Lines = Lines;

		if (Work.GameView || game)
		{
			setup.Settings.Grid = setup.Settings.Effects = false;
			setup.Lines = {};
		}
		if (game)
			setup.Finish = [game](RHI::Texture& picture) { game->Draw(picture); };
		else
			setup.Selected = Work.Selection();
		Work.Renderer().Render(Work.Shown(), Targets, setup);
	}

	bool Viewport::IsBehind(const vec3& point) const
	{
		if (Targets.Behind.empty())
			return false;

		const vec4 clip = Targets.BehindViewProjection * vec4(point, 1.0f);
		if (clip.w <= 0.0f)
			return true;

		const float x = clip.x / clip.w * 0.5f + 0.5f;
		const float y = 0.5f - clip.y / clip.w * 0.5f;

		if (x < 0.0f || y < 0.0f || x >= 1.0f || y >= 1.0f)
			return false;

		const auto column = static_cast<size_t>(x * static_cast<float>(Targets.BehindWidth));
		const auto row = static_cast<size_t>(y * static_cast<float>(Targets.BehindHeight));
		return Targets.Behind[row * Targets.BehindWidth + column] > clip.z / clip.w * 1.02f;
	}

	void Viewport::FindMarkers()
	{
		Markers.clear();
		if (Work.GameView)
			return;

		static constexpr struct
		{
			const char* Type;
			ImU32 Color;
		} kinds[] = { { World::LightComponent::TypeName, IM_COL32(255, 214, 120, 255) },
			{ World::CameraComponent::TypeName, IM_COL32(150, 200, 255, 255) },
			{ World::EffectComponent::TypeName, IM_COL32(120, 235, 140, 255) },
			{ World::SoundComponent::TypeName, IM_COL32(120, 180, 255, 255) },
			{ World::ProbeComponent::TypeName, IM_COL32(190, 170, 255, 255) },
			{ World::DecalComponent::TypeName, IM_COL32(255, 170, 200, 255) } };
		for (const auto& [name, color] : kinds)
		{
			const World::ComponentType* type = World::ComponentTypes::Find(name);
			for (const World::Component* component : Work.Scene().Of(name))
			{
				const Entity& entity = *component->Owner;
				ViewportMarker marker;
				const vec3 at = vec3(entity.World()[3]);

				if (!component->Enabled || !entity.IsShown() || !Shown.Project(at, marker.At))
					continue;
				if (marker.At.x < Shown.Min.x || marker.At.y < Shown.Min.y || marker.At.x > Shown.Min.x + Shown.Size.x
					|| marker.At.y > Shown.Min.y + Shown.Size.y)
					continue;

				marker.Id = entity.Id;
				marker.Distance = glm::distance(at, Shown.Eye);

				if (marker.Distance > Reach() * 2.0f && !Work.IsSelected(entity.Id))
					continue;

				marker.Icon = Theme::Icon(type ? type->Icon : "circle");
				marker.Color = color;
				Markers.push_back(marker);
			}
		}
		std::ranges::sort(Markers, std::less(), &ViewportMarker::Distance);
		if (Markers.size() > MaxMarkers)
			Markers.resize(MaxMarkers);
		std::erase_if(Markers, [this](const ViewportMarker& marker)
			{ return !Work.IsSelected(marker.Id) && IsBehind(vec3(Work.Scene().Find(marker.Id)->World()[3])); });
	}

	void Viewport::DrawMarkers() const
	{
		ImDrawList* list = ImGui::GetWindowDrawList();
		for (const ViewportMarker& marker : std::views::reverse(Markers))
		{
			const float size = Theme::Px(std::clamp(18.0f * 12.0f / std::max(marker.Distance, 1.0f), 9.0f, 18.0f));
			const ImVec2 extent = Theme::Regular->CalcTextSizeA(size, FLT_MAX, 0.0f, marker.Icon);
			const ImVec2 at(marker.At.x - extent.x * 0.5f, marker.At.y - extent.y * 0.5f);

			if (Work.IsSelected(marker.Id))
				list->AddCircle(marker.At, size * 0.85f, IM_COL32(255, 150, 20, 255), 0, Theme::Px(2.0f));

			list->AddText(Theme::Regular, size, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 160), marker.Icon);
			list->AddText(Theme::Regular, size, at, marker.Color, marker.Icon);
		}
	}

	static void Circle(std::vector<Render::DebugLine>& lines, const vec3& center, const vec3& u, const vec3& v,
		const vec4& color)
	{
		constexpr int steps = 48;
		for (int i = 0; i < steps; i++)
		{
			const float a = glm::two_pi<float>() * static_cast<float>(i) / steps;
			const float b = glm::two_pi<float>() * static_cast<float>(i + 1) / steps;
			lines.push_back(
				{ center + u * std::cos(a) + v * std::sin(a), center + u * std::cos(b) + v * std::sin(b), color });
		}
	}

	static void Box(std::vector<Render::DebugLine>& lines, const mat4& world, const vec3& half, const vec4& color)
	{
		vec3 corners[8];
		for (int i = 0; i < 8; i++)
			corners[i] =
				world * vec4(vec3(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z), 1.0f);

		for (int i = 0; i < 8; i++)
		{
			for (const int bit : { 1, 2, 4 })
			{
				if (!(i & bit))
					lines.push_back({ corners[i], corners[i | bit], color });
			}
		}
	}

	void Viewport::AddShapeLines()
	{
		Lines.clear();
		if (Work.Selection().size() > 64)
			return;

		constexpr vec4 color(1.0f, 0.75f, 0.25f, 1.0f);
		for (const EntityId id : Work.Selection())
		{
			const Entity* entity = Work.Scene().Find(id);
			if (!entity)
				continue;

			const mat4& world = entity->World();
			const vec3 at = world[3];
			const World::Transform place = World::Transform::FromMatrix(world);
			const vec3 forward = place.Rotation * vec3(0.0f, 0.0f, -1.0f);
			const vec3 up = place.Rotation * vec3(0.0f, 1.0f, 0.0f);
			const vec3 right = place.Rotation * vec3(1.0f, 0.0f, 0.0f);

			if (const auto* light = entity->Get<World::LightComponent>())
			{
				if (light->Kind == static_cast<int>(World::LightKind::Point))
				{
					Circle(Lines, at, vec3(light->Range, 0, 0), vec3(0, light->Range, 0), color);
					Circle(Lines, at, vec3(light->Range, 0, 0), vec3(0, 0, light->Range), color);
					Circle(Lines, at, vec3(0, light->Range, 0), vec3(0, 0, light->Range), color);
				}
				else if (light->Kind == static_cast<int>(World::LightKind::Spot))
				{
					for (const float angle : { light->InnerAngle, light->OuterAngle })
					{
						const float half = glm::radians(std::min(angle, 89.0f));
						const float wide = std::sin(half) * light->Range;
						const vec3 center = at + forward * (std::cos(half) * light->Range);

						Circle(Lines, center, right * wide, up * wide, color);
						for (const vec3& side : { right, -right, up, -up })
							Lines.push_back({ at, center + side * wide, color });
					}
				}
				else
					Lines.push_back({ at, at + forward * 3.0f, color });
			}
			if (const auto* camera = entity->Get<World::CameraComponent>())
			{
				const float tall = std::tan(glm::radians(camera->FieldOfView) * 0.5f);
				const float wide = tall * 16.0f / 9.0f;
				vec3 corners[4];

				for (int i = 0; i < 4; i++)
					corners[i] =
						at + (forward + right * (i == 0 || i == 3 ? -wide : wide) + up * (i < 2 ? -tall : tall)) * 1.5f;

				for (int i = 0; i < 4; i++)
				{
					Lines.push_back({ at, corners[i], color });
					Lines.push_back({ corners[i], corners[(i + 1) % 4], color });
				}
			}
			if (const auto* who = entity->Get<World::CharacterComponent>())
			{
				const float wide = who->Radius;
				const vec3 low = at + up * wide;
				const vec3 high = at + up * std::max(who->Height - wide, wide);
				for (const vec3& center : { low, high })
				{
					Circle(Lines, center, right * wide, forward * wide, color);
					Circle(Lines, center, right * wide, up * wide, color);
					Circle(Lines, center, forward * wide, up * wide, color);
				}
				for (const vec3& side : { right, -right, forward, -forward })
					Lines.push_back({ low + side * wide, high + side * wide, color });
			}
			if (const auto* probe = entity->Get<World::ProbeComponent>())
				Box(Lines, glm::translate(mat4(1.0f), at), probe->Extent, color);
			if (entity->Get<World::DecalComponent>())
			{
				Box(Lines, world, vec3(0.5f), color);
				Lines.push_back({ at, at - up * 0.5f, color });
			}
			if (const auto* sound = entity->Get<World::SoundComponent>(); sound && sound->Radius > 0.0f)
				Circle(Lines, at, vec3(sound->Radius, 0, 0), vec3(0, 0, sound->Radius), color);
			if (const auto* effect = entity->Get<World::EffectComponent>())
				Lines.push_back({ at, at + place.Rotation * effect->Direction, color });
		}
	}

	void Viewport::Pick(const RHI::Rect& area, bool add, bool remove)
	{
		std::vector<EntityId> found;
		const bool single = area.Width <= 1 && area.Height <= 1;
		const auto x = static_cast<float>(area.X) + Shown.Min.x;
		const auto y = static_cast<float>(area.Y) + Shown.Min.y;

		for (const ViewportMarker& marker : Markers)
		{
			const bool hit = single
				? std::hypot(marker.At.x - x, marker.At.y - y) < Theme::Px(11.0f)
				: marker.At.x >= x && marker.At.y >= y && marker.At.x <= x + static_cast<float>(area.Width)
					&& marker.At.y <= y + static_cast<float>(area.Height);
			if (hit && !Work.Scene().Find(marker.Id)->Locked)
			{
				found.push_back(marker.Id);
				if (single)
					break;
			}
		}
		if (!single || found.empty())
		{
			Render::ViewSetup setup;
			setup.Camera = Work.View;
			setup.Settings = Work.Look;
			setup.Width = Width;
			setup.Height = Height;
			setup.Time = Time;

			for (const EntityId id : Work.Renderer().Pick(Work.Scene(), setup, area))
			{
				const Entity* entity = Work.Scene().Find(id);
				if (entity && !entity->Locked && !std::ranges::contains(found, id))
					found.push_back(id);
			}
		}
		if (!add && !remove)
		{
			Work.Select(found);
			return;
		}
		if (single && remove && !found.empty())
		{
			Work.ToggleSelected(found.front());
			return;
		}
		std::vector<EntityId> kept = Work.Selection();
		if (remove)
			std::erase_if(kept, [&found](EntityId id) { return std::ranges::contains(found, id); });
		else
			kept.insert(kept.end(), found.begin(), found.end());
		Work.Select(kept);
	}

	// The game has the mouse as soon as it runs, until it is asked to give it back.
	void Viewport::SteerGame()
	{
		const bool runs = Work.Game() && !Work.Paused;
		const bool begins = runs && !std::exchange(Ran, runs);
		const bool lost = !Window::IsHidden && !begins && !Mouse::IsHeld();
		Ran = runs;

		if (begins || (runs && !IsPlaying() && Hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))
		{
			Dragging = ViewportDrag::Play;
			ImGui::SetWindowFocus();
			Mouse::Take((vec2(ImGui::GetItemRectMin()) + vec2(ImGui::GetItemRectMax())) * 0.5f);
			return;
		}
		const bool heard = IsPlaying() || ImGui::IsWindowFocused();
		const bool leaves = ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_F1);
		if (IsPlaying() && (!runs || leaves || lost))
		{
			Dragging = ViewportDrag::None;
			Mouse::Hold(false);
		}
		if (Work.Game() && heard && ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			Dragging = ViewportDrag::None;
			Mouse::Hold(false);
			Work.StopGame();
			Ran = false;
		}
	}

	void Viewport::Steer(bool overlay)
	{
		ImGuiIO& io = ImGui::GetIO();
		Camera& camera = Work.View;
		const vec2 motion = Window::IsHidden ? vec2(io.MouseDelta) : Mouse::HeldDelta;
		const float reach = Reach();
		const bool orbiting = io.KeyAlt;

		if (Hovered && !overlay && Dragging == ViewportDrag::None)
		{
			const auto start = [&](ViewportDrag drag, bool hold)
			{
				Dragging = drag;
				Pressed = ImGui::GetMousePos();
				ImGui::SetWindowFocus();
				Mouse::Hold(hold);
			};
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
				start(ViewportDrag::Look, true);
			else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
				start(io.KeyAlt ? ViewportDrag::Orbit : ViewportDrag::Slide, true);
			else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				start(orbiting ? ViewportDrag::Orbit : ViewportDrag::Press, orbiting);
			if (Dragging == ViewportDrag::Orbit || Dragging == ViewportDrag::Slide)
			{
				Controller.Velocity = vec3(0.0f);
				const Entity* active = Work.Active();
				const std::optional<Hit> hit = active ? std::nullopt : Work.Trace(camera.Position, camera.Forward());
				const float distance = active ? glm::distance(vec3(active->World()[3]), camera.Position)
					: hit					  ? hit->Distance
											  : reach * 0.25f;
				Controller.Pivot =
					active ? vec3(active->World()[3]) : camera.Position + camera.Forward() * std::max(distance, 0.5f);
			}
		}
		// Seldom moved without the mouse held: only then are these letters not the keys of tools.
		vec3 wanted(0.0f);
		if (Dragging == ViewportDrag::Look)
		{
			Controller.Look(camera, motion);
			const auto key = [](ImGuiKey k) { return ImGui::IsKeyDown(k) ? 1.0f : 0.0f; };
			const auto at = [&](InputEnum place) { return key(UI::KeyAt(place)); };
			wanted = camera.Forward() * (at(Key_W) + key(ImGuiKey_UpArrow) - at(Key_S) - key(ImGuiKey_DownArrow))
				+ camera.Right() * (at(Key_D) + key(ImGuiKey_RightArrow) - at(Key_A) - key(ImGuiKey_LeftArrow))
				+ vec3(0, 1, 0) * (at(Key_E) - at(Key_Q));
			wanted *= reach * 0.35f * Work.Speed * (io.KeyShift ? 4.0f : 1.0f);

			if (io.MouseWheel != 0.0f)
				Work.Speed = std::clamp(Work.Speed * std::pow(1.2f, io.MouseWheel), 0.01f, 32.0f);
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
				Dragging = ViewportDrag::None;
		}
		else if (Dragging == ViewportDrag::Orbit)
		{
			Controller.Orbit(camera, motion);
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle))
				Dragging = ViewportDrag::None;
		}
		else if (Dragging == ViewportDrag::Slide)
		{
			Controller.Slide(camera, motion, Shown.Size.y);
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle))
				Dragging = ViewportDrag::None;
		}
		else if (Dragging == ViewportDrag::Press || Dragging == ViewportDrag::Marquee)
		{
			const ImVec2 at = ImGui::GetMousePos();
			if (std::hypot(at.x - Pressed.x, at.y - Pressed.y) > ClickPixels)
				Dragging = ViewportDrag::Marquee;

			const ImVec2 low(std::max(std::min(at.x, Pressed.x), Shown.Min.x),
				std::max(std::min(at.y, Pressed.y), Shown.Min.y));
			const ImVec2 high(std::min(std::max(at.x, Pressed.x), Shown.Min.x + Shown.Size.x),
				std::min(std::max(at.y, Pressed.y), Shown.Min.y + Shown.Size.y));

			if (Dragging == ViewportDrag::Marquee)
			{
				ImGui::GetWindowDrawList()->AddRectFilled(low, high, IM_COL32(0, 112, 224, 40));
				ImGui::GetWindowDrawList()->AddRect(low, high, IM_COL32(90, 170, 255, 255));
			}
			if (ImGui::IsKeyPressed(ImGuiKey_Escape))
				Dragging = ViewportDrag::None;
			else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				const bool click = Dragging == ViewportDrag::Press;
				Dragging = ViewportDrag::None;
				Pick({ static_cast<int>(low.x - Shown.Min.x), static_cast<int>(low.y - Shown.Min.y),
						 click ? 1 : std::max(static_cast<int>(high.x - low.x), 1),
						 click ? 1 : std::max(static_cast<int>(high.y - low.y), 1) },
					io.KeyShift, io.KeyCtrl);
			}
		}
		if (Dragging == ViewportDrag::None)
		{
			Mouse::Hold(false);
			if (Hovered && !overlay && io.MouseWheel != 0.0f)
				camera.Position +=
					camera.Forward() * (io.MouseWheel * reach * 0.05f * Work.Speed * (io.KeyShift ? 4.0f : 1.0f));
		}
		Controller.Fly(camera, wanted, io.DeltaTime, reach * 1e-5f);
	}

	ImVec2 Viewport::AxesCenter() const
	{
		return ImVec2(Shown.Min.x + Shown.Size.x - Theme::Px(AxesRadius + 16.0f),
			Shown.Min.y + Theme::Px(AxesRadius + 44.0f));
	}

	// Sides are X, -X, Y, -Y, Z and -Z. The third number is how far the end comes forward.
	vec3 Viewport::Knob(int side) const
	{
		vec3 axis(0.0f);
		axis[side / 2] = side % 2 ? -1.0f : 1.0f;
		const vec3 seen = glm::conjugate(Work.View.Rotation) * axis;
		const float radius = Theme::Px(AxesRadius);
		const ImVec2 center = AxesCenter();
		return { center.x + seen.x * radius, center.y - seen.y * radius, seen.z };
	}

	void Viewport::DrawAxes()
	{
		const float radius = Theme::Px(AxesRadius);
		const ImVec2 center = AxesCenter();
		ImDrawList* list = ImGui::GetWindowDrawList();
		std::array<int, 6> sides = { 0, 1, 2, 3, 4, 5 };

		std::ranges::sort(sides, std::less(), [&](int side) { return Knob(side).z; });
		static constexpr ImU32 colors[] = { Theme::AxisX, Theme::AxisY, Theme::AxisZ };
		static constexpr const char* names[] = { "X", "Y", "Z" };
		static constexpr const char* views[] = { "View.Right", "View.Left", "View.Top", "View.Bottom", "View.Front",
			"View.Back" };
		const ImVec2 mouse = ImGui::GetMousePos();

		ImGui::SetCursorScreenPos(ImVec2(center.x - radius - Theme::Px(8.0f), center.y - radius - Theme::Px(8.0f)));
		ImGui::SetNextItemAllowOverlap();

		const bool pressed = ImGui::InvisibleButton("##axes",
			ImVec2((radius + Theme::Px(8.0f)) * 2.0f, (radius + Theme::Px(8.0f)) * 2.0f));
		const bool over = ImGui::IsItemHovered();

		if (over)
			list->AddCircleFilled(center, radius + Theme::Px(8.0f), IM_COL32(255, 255, 255, 18));

		for (const int side : sides)
		{
			const vec3 knob = Knob(side);
			const ImVec2 at(knob.x, knob.y);
			const bool positive = side % 2 == 0;
			const ImU32 color = colors[side / 2];
			const float size = Theme::Px(positive ? 8.0f : 5.5f);
			const bool pointed = over && std::hypot(mouse.x - at.x, mouse.y - at.y) < Theme::Px(10.0f);

			if (positive)
				list->AddLine(center, at, color, Theme::Px(2.0f));

			list->AddCircleFilled(at, size,
				pointed		   ? IM_COL32_WHITE
					: positive ? color
							   : (color & 0x00FFFFFF) | 0x80000000);
			if (positive)
			{
				const char* name = names[side / 2];
				const ImVec2 text = ImGui::CalcTextSize(name);
				list->AddText(ImVec2(at.x - text.x * 0.5f, at.y - text.y * 0.5f), IM_COL32(20, 20, 20, 255), name);
			}
			if (pointed && pressed)
				Work.RunCommand(views[side]);
		}
	}

	static void MenuCommand(Session& session, const char* name)
	{
		const Command* command = Registry::Find<Command>(name);
		if (command
			&& ImGui::MenuItem(command->Label.c_str(), command->Shortcut.c_str(),
				command->IsChecked && command->IsChecked(), !command->IsEnabled || command->IsEnabled()))
			session.RunCommand(name);
	}

	void Viewport::DrawShowMenu()
	{
		ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
		ImGui::SeparatorText("Scene");

		for (const char* name : { "View.Fog", "View.Shadows", "View.Water", "View.SkyMap", "View.Decals",
				 "View.Occlusion", "View.Bloom", "View.ToneMap", "View.IgnoreBake" })
			MenuCommand(Work, name);

		ImGui::SeparatorText("Helpers");
		for (const char* name :
			{ "View.Grid", "View.Collision", "View.Effects", "View.Gizmo", "View.Statistics", "View.GameView" })
			MenuCommand(Work, name);

		ImGui::SeparatorText("Edges");
		for (const char* name : { "View.Smooth.Off", "View.Smooth.FXAA", "View.Smooth.TAA" })
			MenuCommand(Work, name);
		if (!Registry::All<Render::PassAddition>().empty() || !Registry::All<Overlay>().empty())
			ImGui::SeparatorText("Plugins");

		for (const Registered<Render::PassAddition>& pass : Registry::All<Render::PassAddition>())
			ImGui::MenuItem(pass.Item->Name.c_str(), nullptr, &pass.Item->Enabled);

		for (const Registered<Overlay>& overlay : Registry::All<Overlay>())
			ImGui::MenuItem(overlay.Item->Name.c_str(), nullptr, &overlay.Item->Enabled);
		ImGui::PopItemFlag();
	}

	void Viewport::DrawTopBar()
	{
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(20, 20, 20, 205));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(20, 20, 20, 205));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, Theme::Px(5.0f));
		ImGui::SetCursorScreenPos(ImVec2(Shown.Min.x + Theme::Px(8.0f), Shown.Min.y + Theme::Px(8.0f)));

		if (ImGui::Button(std::format("{}  Perspective", Theme::Icon("video")).c_str()))
			ImGui::OpenPopup("##camera");
		if (ImGui::BeginPopup("##camera"))
		{
			ImGui::SeparatorText("Look from");
			for (const char* name : { "View.Top", "View.Bottom", "View.Left", "View.Right", "View.Front", "View.Back" })
				MenuCommand(Work, name);

			ImGui::SeparatorText("Go to");
			for (const char* name : { "View.Start", "View.Frame", "View.FrameAll" })
				MenuCommand(Work, name);

			ImGui::SeparatorText("Lens");
			ImGui::SetNextItemWidth(Theme::Px(150.0f));
			ImGui::SliderFloat("Field of view", &Work.View.FieldOfView, 10.0f, 150.0f, "%.0f deg",
				ImGuiSliderFlags_AlwaysClamp);
			ImGui::SetNextItemWidth(Theme::Px(150.0f));
			ImGui::DragFloat("Near", &Work.View.Near, 0.01f, 0.001f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::EndPopup();
		}
		ImGui::SameLine();
		const Command* mode = nullptr;
		for (const Registered<Command>& command : Registry::All<Command>())
		{
			if (command.Item->Name.starts_with("View.Mode.") && command.Item->IsChecked())
				mode = command.Item;
		}
		if (ImGui::Button(std::format("{}  {}###mode", Theme::Icon("lightbulb"), mode ? mode->Label : "Lit").c_str()))
			ImGui::OpenPopup("##mode");
		if (ImGui::BeginPopup("##mode"))
		{
			for (const char* name : { "View.Mode.Lit", "View.Mode.Unlit", "View.Mode.Wireframe", "View.Mode.BakedLight",
					 "View.Mode.CollisionOnly" })
				MenuCommand(Work, name);

			ImGui::SeparatorText("Buffers");
			for (const char* name : { "View.Mode.Color", "View.Mode.Normal", "View.Mode.Roughness",
					 "View.Mode.Metallic", "View.Mode.Reflectance", "View.Mode.OcclusionOnly", "View.Mode.Depth" })
				MenuCommand(Work, name);
			ImGui::EndPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button(std::format("{}  Show", Theme::Icon("eye")).c_str()))
			ImGui::OpenPopup("##show");
		if (ImGui::BeginPopup("##show"))
		{
			DrawShowMenu();
			ImGui::EndPopup();
		}
		const float side = ImGui::GetFrameHeight();
		const float number = Theme::Px(44.0f);
		const float gap = Theme::Px(2.0f);
		const float space = Theme::Px(8.0f);
		const float width = side * 4.0f + gap * 3.0f + space + side + space + (side + gap + number) * 3.0f + gap * 2.0f
			+ space + Theme::Px(84.0f);
		const float left = Shown.Min.x + Shown.Size.x - width - Theme::Px(8.0f);

		if (left > ImGui::GetItemRectMax().x + space)
		{
			ImGui::SameLine();
			ImGui::SetCursorScreenPos(ImVec2(left, Shown.Min.y + Theme::Px(8.0f)));

			const auto button = [&](const char* name, const char* icon, float after)
			{
				const Command* command = Registry::Find<Command>(name);
				const bool lit = command && command->IsChecked && command->IsChecked();

				ImGui::PushStyleColor(ImGuiCol_Button, lit ? Theme::Accent() : IM_COL32(20, 20, 20, 205));
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

				if (ImGui::Button(std::format("{}##{}", Theme::Icon(icon), name).c_str(), ImVec2(side, side)))
					Work.RunCommand(name);

				ImGui::PopStyleVar();
				ImGui::PopStyleColor();

				if (command)
					Controls::Tip(command->Shortcut.empty() ? command->Label
														   : std::format("{} ({})", command->Label, command->Shortcut));
				ImGui::SameLine(0.0f, after);
			};
			button("Tool.Select", "crosshairs", gap);
			button("Tool.Move", "up-down-left-right", gap);
			button("Tool.Rotate", "rotate", gap);
			button("Tool.Scale", "up-right-and-down-left-from-center", space);
			button("Tool.Local", Work.Handles.Local ? "cube" : "globe", space);

			const auto snap = [&](const char* name, const char* icon, float& step, std::initializer_list<float> steps,
								  float least, float most, const char* format, float after)
			{
				button(name, icon, gap);
				ImGui::PushID(name);
				ImGui::SetNextItemWidth(number);

				char text[32];
				std::snprintf(text, sizeof(text), format, step);
				if (ImGui::BeginCombo("##step", text, ImGuiComboFlags_NoArrowButton))
				{
					for (const float option : steps)
					{
						std::snprintf(text, sizeof(text), format, option);
						if (ImGui::Selectable(text, option == step))
							step = option;
					}
					ImGui::Separator();
					ImGui::SetNextItemWidth(Theme::Px(90.0f));

					if (ImGui::InputFloat("##own", &step, 0.0f, 0.0f, "%.4g"))
						step = std::clamp(step, least, most);
					ImGui::EndCombo();
				}
				ImGui::PopID();
				ImGui::SameLine(0.0f, after);
			};
			snap("Tool.SnapMove", "table-cells", Work.Handles.MoveStep,
				{ 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 50.0f }, 0.001f, 1000.0f, "%g", gap);
			snap("Tool.SnapRotate", "rotate-right", Work.Handles.RotateStep,
				{ 1.0f, 5.0f, 10.0f, 15.0f, 22.5f, 30.0f, 45.0f, 90.0f }, 0.1f, 180.0f, "%g\xC2\xB0", gap);
			snap("Tool.SnapScale", "vector-square", Work.Handles.ScaleStep, { 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.0f },
				0.001f, 10.0f, "%g", space);
			ImGui::SetNextItemWidth(Theme::Px(84.0f));
			ImGui::DragFloat("##speed", &Work.Speed, 0.02f, 0.01f, 32.0f,
				std::format("{} %.2fx", Theme::Icon("video")).c_str(),
				ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
			Controls::Tip("Camera speed; the wheel changes it while the right button is held");
		}
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(2);
	}

	void Viewport::DrawStatistics() const
	{
		const Render::RenderStats& stats = Work.Renderer().Stats;
		float sum = 0.0f;

		for (const float time : Frames)
			sum += time;

		const float mean = Frames.empty() ? 0.0f : sum / static_cast<float>(Frames.size());
		std::string text = std::format(
			"{:.0f} fps   {:.2f} ms\n{} x {}\n{} of {} objects, {} hidden\n{} lights\n{} calls, {} triangles\n",
			mean > 0.0f ? 1000.0f / mean : 0.0f, mean, Width, Height, stats.Visible, stats.Drawables, stats.Hidden,
			stats.Lights, stats.DrawCalls, stats.Triangles);

		for (const RHI::TimerResult& timer : Work.Renderer().Device().Timers())
			text += std::format("{:<16}{:6.2f}\n", timer.Name, timer.Milliseconds);

		ImDrawList* list = ImGui::GetWindowDrawList();
		const ImVec2 size = Theme::Mono->CalcTextSizeA(Theme::Px(13.0f), FLT_MAX, 0.0f, text.c_str());
		const ImVec2 at(Shown.Min.x + Theme::Px(12.0f), Shown.Min.y + Theme::Px(48.0f));

		list->AddRectFilled(ImVec2(at.x - 6.0f, at.y - 4.0f), ImVec2(at.x + size.x + 6.0f, at.y + size.y + 4.0f),
			IM_COL32(0, 0, 0, 130), 4.0f);
		list->AddText(Theme::Mono, Theme::Px(13.0f), at, IM_COL32(120, 240, 130, 255), text.c_str());
	}

	void Viewport::AcceptDrop()
	{
		if (!ImGui::BeginDragDropTarget())
			return;
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPicker::Payload))
		{
			const std::string id(static_cast<const char*>(payload->Data), static_cast<size_t>(payload->DataSize));
			const Ref<Assets::Asset> asset = Work.Scene().Library.FindAny(id);
			const vec3 ray = Shown.Ray(ImGui::GetMousePos());
			const std::optional<Hit> hit = Work.Trace(Shown.Eye, ray);

			if (const auto mesh = std::dynamic_pointer_cast<Assets::Mesh>(asset))
			{
				const std::string name = std::filesystem::path(mesh->Name.empty() ? id : mesh->Name).stem().string();
				Work.BeginEdit(std::format("Add {}", name), {});
				Entity& entity = Work.Create(name, World::MeshComponent::TypeName);
				entity.Get<World::MeshComponent>()->Mesh = id;
				Work.Scene().Changed(*entity.Find(World::MeshComponent::TypeName));

				World::Transform place;
				const float away = hit ? hit->Distance : std::max(Assets::BoundsMath::Radius(mesh->Box) * 3.0f, 2.0f);

				place.Position = Shown.Eye + ray * away;
				if (hit)
					place.Position.y -= mesh->Box.Min.y;

				entity.SetLocal(place);
				Work.EndEdit();
			}
			else if (std::dynamic_pointer_cast<Assets::Material>(asset) && hit)
			{
				Entity* entity = Work.Scene().Find(hit->Id);
				if (auto* shown = entity ? entity->Get<World::MeshComponent>() : nullptr)
				{
					Work.BeginEdit("Set Material", { hit->Id });
					shown->Material = id;
					Work.Scene().Changed(*entity->Find(World::MeshComponent::TypeName));
					Work.EndEdit();
					Work.Select({ hit->Id });
				}
			}
			else if (std::dynamic_pointer_cast<Assets::Sound>(asset))
			{
				Work.BeginEdit("Add Sound", {});
				Entity& entity = Work.Create(asset->Name.empty() ? id : asset->Name, World::SoundComponent::TypeName);
				entity.Get<World::SoundComponent>()->Sound = id;
				World::Transform place;
				place.Position = Shown.Eye + ray * (hit ? hit->Distance : 5.0f);
				entity.SetLocal(place);
				Work.EndEdit();
			}
		}
		ImGui::EndDragDropTarget();
	}

	// The picture reaches the edges of its window.
	bool Viewport::Begin()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		const bool shown = Panel::Begin();
		ImGui::PopStyleVar();
		return shown;
	}

	void Viewport::Draw(IEditor& editor)
	{
		Began = Dragging != ViewportDrag::None || Handles.IsDragging();
		const ImVec2 size = ImGui::GetContentRegionAvail();
		Shown.Min = ImGui::GetCursorScreenPos();
		Shown.Size = size;
		Width = size.x >= 8.0f ? static_cast<uint32_t>(size.x) : 0;
		Height = size.y >= 8.0f ? static_cast<uint32_t>(size.y) : 0;

		if (!Width || !Height)
			return;
		if (const RHI::Texture* picture = Targets.Output())
			ImGui::Image(reinterpret_cast<ImTextureID>(picture->Native()), size);
		else
			ImGui::Dummy(size);

		Hovered = ImGui::IsItemHovered();
		SteerGame();
		if (Work.Game())
		{
			if (Work.ShowStatistics)
				DrawStatistics();
			return;
		}
		AcceptDrop();

		Shown.Eye = Work.View.Position;
		Shown.FieldOfView = Work.View.FieldOfView;
		Shown.ViewProjection = Work.View.ViewProjection(size.x / size.y);
		Shown.Inverse = glm::inverse(Shown.ViewProjection);

		ImGui::PushClipRect(Shown.Min, ImVec2(Shown.Min.x + size.x, Shown.Min.y + size.y), true);
		FindMarkers();
		DrawMarkers();

		bool busy = false;
		if ((Work.ShowHandles || Work.Handles.Carry != GizmoTool::Select || Handles.IsDragging()) && !Work.GameView
			&& Dragging == ViewportDrag::None)
			busy = Handles.Update(Work, Shown, Work.Handles, Hovered && !ImGui::IsAnyItemHovered());
		if (Handles.IsDragging())
		{
			const ImVec2 mouse = ImGui::GetMousePos();
			const ImVec2 at(mouse.x + Theme::Px(18.0f), mouse.y + Theme::Px(14.0f));
			const ImVec2 extent = ImGui::CalcTextSize(Handles.Status().c_str());

			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x - 5.0f, at.y - 3.0f),
				ImVec2(at.x + extent.x + 5.0f, at.y + extent.y + 3.0f), IM_COL32(0, 0, 0, 170), 4.0f);
			ImGui::GetWindowDrawList()->AddText(at, IM_COL32(255, 212, 0, 255), Handles.Status().c_str());
		}
		const OverlayContext context = { vec2(Shown.Min.x, Shown.Min.y), vec2(size.x, size.y), Shown.ViewProjection,
			Shown.Eye };
		for (const Registered<Overlay>& overlay : Registry::All<Overlay>())
		{
			if (overlay.Item->Enabled && !Work.GameView)
				overlay.Item->Draw(editor, context);
		}
		if (!Work.GameView)
			DrawAxes();
		DrawTopBar();
		if (Work.ShowStatistics)
			DrawStatistics();

		// The picture is no item to imgui, so any that is under the mouse lies over it.
		Steer(busy || ImGui::IsAnyItemHovered() || !Hovered || (Began && Dragging == ViewportDrag::None));
		ImGui::PopClipRect();
	}
}
