#include "Gizmo.hpp"

#include "Engine/Backend/ImGUI/UI/Theme.hpp"

#include <glm/gtc/constants.hpp>
#include <utility>

namespace IzEngine::Editor
{
	constexpr float HandlePixels = 95.0f;
	constexpr float GrabPixels = 9.0f;
	constexpr int RingSteps = 64;

	bool ViewFrame::Project(const vec3& point, ImVec2& screen) const
	{
		const vec4 clip = ViewProjection * vec4(point, 1.0f);
		if (clip.w <= 1e-4f)
			return false;

		screen =
			ImVec2(Min.x + (clip.x / clip.w * 0.5f + 0.5f) * Size.x, Min.y + (0.5f - clip.y / clip.w * 0.5f) * Size.y);
		return true;
	}

	vec3 ViewFrame::Ray(const ImVec2& screen) const
	{
		const float x = (screen.x - Min.x) / Size.x * 2.0f - 1.0f;
		const float y = 1.0f - (screen.y - Min.y) / Size.y * 2.0f;

		// Halfway into the depth range: its far end is infinitely far from exact.
		const vec4 point = Inverse * vec4(x, y, 0.5f, 1.0f);
		return glm::normalize(vec3(point) / point.w - Eye);
	}

	static float ToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b)
	{
		const vec2 ab(b.x - a.x, b.y - a.y);
		const vec2 ap(p.x - a.x, p.y - a.y);
		const float t = std::clamp(glm::dot(ap, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
		return glm::length(ap - ab * t);
	}

	static bool Inside(const ImVec2& p, const ImVec2* corners, int count)
	{
		bool in = false;
		for (int i = 0, j = count - 1; i < count; j = i++)
		{
			if ((corners[i].y > p.y) != (corners[j].y > p.y)
				&& p.x < (corners[j].x - corners[i].x) * (p.y - corners[i].y) / (corners[j].y - corners[i].y)
						+ corners[i].x)
				in = !in;
		}
		return in;
	}

	bool Gizmo::IsDragging() const
	{
		return Held != GizmoPart::None;
	}

	const std::string& Gizmo::Status() const
	{
		return Text;
	}

	// 0 to 2 for X, Y and Z.
	ImVec2 Gizmo::Grip(const ViewFrame& view, const GizmoOptions& options, int axis) const
	{
		const GizmoPart wanted = static_cast<GizmoPart>(axis);
		const vec3 u = Axes[(axis + 1) % 3];
		const vec3 v = Axes[(axis + 2) % 3];
		ImVec2 at(-1.0f, -1.0f);

		for (int i = 0; i < RingSteps; i++)
		{
			const float along = static_cast<float>(i) / RingSteps;
			const float angle = glm::two_pi<float>() * along;
			const vec3 point = options.Tool == GizmoTool::Rotate ? u * std::cos(angle) + v * std::sin(angle)
																 : Axes[axis] * (1.05f - along * 0.8f);

			if (view.Project(Pivot + point * Size, at) && Find(view, options, at) == wanted)
				return at;
		}
		return ImVec2(-1.0f, -1.0f);
	}

	GizmoPart Gizmo::Find(const ViewFrame& view, const GizmoOptions& options, const ImVec2& mouse) const
	{
		ImVec2 center;
		if (!view.Project(Pivot, center))
			return GizmoPart::None;

		const vec3 toEye = glm::normalize(view.Eye - Pivot);
		if (options.Tool == GizmoTool::Rotate)
		{
			GizmoPart best = GizmoPart::None;
			float nearest = GrabPixels * Theme::Scale;

			for (int axis = 0; axis < 3; axis++)
			{
				const vec3 u = Axes[(axis + 1) % 3];
				const vec3 v = Axes[(axis + 2) % 3];

				for (int i = 0; i < RingSteps; i++)
				{
					const float a = glm::two_pi<float>() * static_cast<float>(i) / RingSteps;
					const float b = glm::two_pi<float>() * static_cast<float>(i + 1) / RingSteps;
					const vec3 from = u * std::cos(a) + v * std::sin(a);

					if (glm::dot(from, toEye) < -0.05f)
						continue;

					ImVec2 p;
					ImVec2 q;

					if (!view.Project(Pivot + from * Size, p)
						|| !view.Project(Pivot + (u * std::cos(b) + v * std::sin(b)) * Size, q))
						continue;

					const float distance = ToSegment(mouse, p, q);
					if (distance < nearest)
					{
						nearest = distance;
						best = static_cast<GizmoPart>(axis);
					}
				}
			}
			return best;
		}
		if (std::hypot(mouse.x - center.x, mouse.y - center.y) < GrabPixels * Theme::Scale)
			return GizmoPart::All;

		for (int axis = 0; axis < 3; axis++)
		{
			const vec3 u = Axes[(axis + 1) % 3] * Size;
			const vec3 v = Axes[(axis + 2) % 3] * Size;

			if (std::abs(glm::dot(Axes[axis], toEye)) < 0.12f)
				continue;

			ImVec2 corners[4];
			if (view.Project(Pivot + u * 0.22f + v * 0.22f, corners[0])
				&& view.Project(Pivot + u * 0.42f + v * 0.22f, corners[1])
				&& view.Project(Pivot + u * 0.42f + v * 0.42f, corners[2])
				&& view.Project(Pivot + u * 0.22f + v * 0.42f, corners[3]) && Inside(mouse, corners, 4))
				return static_cast<GizmoPart>(static_cast<int>(GizmoPart::YZ) + axis);
		}
		GizmoPart best = GizmoPart::None;
		float nearest = GrabPixels * Theme::Scale;

		for (int axis = 0; axis < 3; axis++)
		{
			ImVec2 from;
			ImVec2 to;

			if (!view.Project(Pivot + Axes[axis] * Size * 0.15f, from)
				|| !view.Project(Pivot + Axes[axis] * Size * 1.1f, to))
				continue;

			const float distance = ToSegment(mouse, from, to);
			if (distance < nearest)
			{
				nearest = distance;
				best = static_cast<GizmoPart>(axis);
			}
		}
		return best;
	}

	void Gizmo::Draw(const ViewFrame& view, const GizmoOptions& options) const
	{
		ImDrawList* list = ImGui::GetWindowDrawList();
		ImVec2 center;

		if (!view.Project(Pivot, center))
			return;

		static constexpr ImU32 colors[] = { Theme::AxisX, Theme::AxisY, Theme::AxisZ };
		constexpr ImU32 lit = IM_COL32(255, 212, 0, 255);
		const GizmoPart active = Held != GizmoPart::None ? Held : Hot;
		const float thick = Theme::Px(3.0f);
		const vec3 toEye = glm::normalize(view.Eye - Pivot);

		if (options.Tool == GizmoTool::Rotate)
		{
			for (int axis = 0; axis < 3; axis++)
			{
				if (Held != GizmoPart::None && static_cast<int>(Held) != axis)
					continue;

				const vec3 u = Axes[(axis + 1) % 3];
				const vec3 v = Axes[(axis + 2) % 3];
				const ImU32 color = static_cast<int>(active) == axis ? lit : colors[axis];

				for (int i = 0; i < RingSteps; i++)
				{
					const float a = glm::two_pi<float>() * static_cast<float>(i) / RingSteps;
					const float b = glm::two_pi<float>() * static_cast<float>(i + 1) / RingSteps;
					const vec3 from = u * std::cos(a) + v * std::sin(a);
					const bool behind = glm::dot(from, toEye) < -0.05f;

					if (behind && Held == GizmoPart::None)
						continue;

					ImVec2 p;
					ImVec2 q;

					if (view.Project(Pivot + from * Size, p)
						&& view.Project(Pivot + (u * std::cos(b) + v * std::sin(b)) * Size, q))
						list->AddLine(p, q, behind ? (color & 0x00FFFFFF) | 0x50000000 : color, thick);
				}
			}
			return;
		}
		for (int axis = 0; axis < 3; axis++)
		{
			const vec3 u = Axes[(axis + 1) % 3] * Size;
			const vec3 v = Axes[(axis + 2) % 3] * Size;

			if (std::abs(glm::dot(Axes[axis], toEye)) < 0.12f)
				continue;

			ImVec2 corners[4];
			const bool on = static_cast<int>(active) == static_cast<int>(GizmoPart::YZ) + axis;

			if (view.Project(Pivot + u * 0.22f + v * 0.22f, corners[0])
				&& view.Project(Pivot + u * 0.42f + v * 0.22f, corners[1])
				&& view.Project(Pivot + u * 0.42f + v * 0.42f, corners[2])
				&& view.Project(Pivot + u * 0.22f + v * 0.42f, corners[3]))
			{
				list->AddConvexPolyFilled(corners, 4,
					((on ? lit : colors[axis]) & 0x00FFFFFF) | (on ? 0xA0000000 : 0x60000000));
				list->AddPolyline(corners, 4, on ? lit : colors[axis], ImDrawFlags_Closed, Theme::Px(1.0f));
			}
		}
		for (int axis = 0; axis < 3; axis++)
		{
			ImVec2 from;
			ImVec2 to;

			if (!view.Project(Pivot + Axes[axis] * Size * 0.12f, from) || !view.Project(Pivot + Axes[axis] * Size, to))
				continue;

			const ImU32 color = static_cast<int>(active) == axis ? lit : colors[axis];
			list->AddLine(from, to, color, thick);
			const vec2 along(to.x - from.x, to.y - from.y);
			const float length = glm::length(along);

			if (length < 2.0f)
				continue;

			const vec2 d = along / length;
			const float tip = Theme::Px(12.0f);
			const float half = Theme::Px(5.5f);

			if (options.Tool == GizmoTool::Scale)
				list->AddRectFilled(ImVec2(to.x - half, to.y - half), ImVec2(to.x + half, to.y + half), color);
			else
				list->AddTriangleFilled(ImVec2(to.x + d.x * tip, to.y + d.y * tip),
					ImVec2(to.x - d.y * half, to.y + d.x * half), ImVec2(to.x + d.y * half, to.y - d.x * half), color);
		}
		list->AddCircleFilled(center, Theme::Px(5.0f), active == GizmoPart::All ? lit : IM_COL32(230, 230, 230, 255));

		if (Held >= GizmoPart::X && Held <= GizmoPart::Z)
		{
			const vec3 axis = Axes[static_cast<int>(Held)];
			ImVec2 a;
			ImVec2 b;

			if (view.Project(Pivot - axis * Size * 8.0f, a) && view.Project(Pivot + axis * Size * 8.0f, b))
				list->AddLine(a, b, (colors[static_cast<int>(Held)] & 0x00FFFFFF) | 0x70000000, Theme::Px(1.0f));
		}
	}

	bool Gizmo::PointOn(const ViewFrame& view, GizmoPart part, vec3& point) const
	{
		const vec3 ray = view.Ray(ImGui::GetMousePos());
		const int index = static_cast<int>(part);

		if (part >= GizmoPart::X && part <= GizmoPart::Z && Using != GizmoTool::Rotate)
		{
			const vec3 axis = Axes[index];
			const vec3 w = Pivot - view.Eye;
			const float b = glm::dot(axis, ray);
			const float bottom = 1.0f - b * b;

			if (bottom < 1e-4f)
				return false;

			const float t = (b * glm::dot(ray, w) - glm::dot(axis, w)) / bottom;
			point = Pivot + axis * t;
			return std::isfinite(t);
		}
		vec3 normal = glm::normalize(view.Eye - Pivot);
		if (part >= GizmoPart::YZ && part <= GizmoPart::XY)
			normal = Axes[index - static_cast<int>(GizmoPart::YZ)];
		else if (Using == GizmoTool::Rotate)
			normal = Around(view, part);

		const float down = glm::dot(normal, ray);
		if (std::abs(down) < 1e-4f)
			return false;

		const float t = glm::dot(normal, Pivot - view.Eye) / down;
		point = view.Eye + ray * t;
		return t > 0.0f && std::isfinite(t);
	}

	vec3 Gizmo::Around(const ViewFrame& view, GizmoPart part) const
	{
		return part >= GizmoPart::X && part <= GizmoPart::Z ? Axes[static_cast<int>(part)]
															: glm::normalize(view.Eye - Pivot);
	}

	void Gizmo::Finish(Session& session)
	{
		session.EndEdit();
		Forget();
	}

	void Gizmo::Forget()
	{
		Held = GizmoPart::None;
		Loose = false;
		Items.clear();
		Text.clear();
	}

	void Gizmo::Begin(Session& session, const ViewFrame& view, const GizmoOptions& options)
	{
		Using = options.Tool;
		if (!PointOn(view, Hot, StartPoint))
		{
			if (Using != GizmoTool::Rotate)
				return;

			StartPoint = Pivot;
		}
		if (ImGui::GetIO().KeyAlt && !Loose)
			session.DuplicateSelected();

		Held = Hot;
		Center = Pivot;
		StartMouse = ImGui::GetMousePos();
		Turned = 0.0f;
		Items.clear();

		std::vector<World::EntityId> loose = session.Selection();
		std::erase_if(loose, [&](World::EntityId id) { return session.Scene().Find(id)->Locked; });
		const std::vector<World::EntityId> top = session.Topmost(loose);
		static constexpr const char* labels[] = { "Select", "Move", "Rotate", "Scale" };

		session.BeginEdit(labels[static_cast<int>(Using)], top);
		for (const World::EntityId id : top)
		{
			const World::Entity& entity = *session.Scene().Find(id);
			Items.push_back(
				{ id, entity.World(), entity.Local(), World::Transform::FromMatrix(entity.Local().Matrix()).Rotation });
		}
		if (Using == GizmoTool::Rotate)
		{
			ImVec2 center;
			view.Project(Pivot, center);
			LastAngle = std::atan2(StartMouse.y - center.y, StartMouse.x - center.x);
		}
	}

	static float Snapped(float value, bool snap, float step)
	{
		const bool on = snap != ImGui::GetIO().KeyCtrl;
		return on && step > 0.0f ? std::round(value / step) * step : value;
	}

	void Gizmo::Drag(Session& session, const ViewFrame& view, const GizmoOptions& options)
	{
		static constexpr const char* names[] = { "X", "Y", "Z", "YZ", "ZX", "XY", "" };
		const int index = static_cast<int>(Held);
		mat4 change(1.0f);
		vec3 scale(1.0f);

		if (Using == GizmoTool::Rotate)
		{
			ImVec2 center;
			if (!view.Project(Pivot, center))
				return;

			const ImVec2 mouse = ImGui::GetMousePos();
			const float angle = std::atan2(mouse.y - center.y, mouse.x - center.x);
			float step = angle - LastAngle;

			step -= glm::two_pi<float>() * std::round(step / glm::two_pi<float>());
			LastAngle = angle;
			Turned += step;

			// Screen angles run clockwise; what faces away turns the other way still.
			const vec3 axis = Around(view, Held);
			const float turn = Snapped(glm::degrees(glm::dot(axis, view.Eye - Pivot) > 0.0f ? -Turned : Turned),
				options.SnapRotate, options.RotateStep);

			change = glm::rotate(mat4(1.0f), glm::radians(turn), axis);
			Text = std::format("{} {:.1f} deg", names[index], turn);
		}
		else if (Using == GizmoTool::Move)
		{
			vec3 point;
			if (!PointOn(view, Held, point))
				return;

			vec3 moved = glm::transpose(Axes) * (point - StartPoint);
			for (int i = 0; i < 3; i++)
				moved[i] = Held == GizmoPart::All && options.SnapMove && !ImGui::GetIO().KeyCtrl
					? Snapped(moved[i], true, options.MoveStep)
					: Snapped(moved[i], options.SnapMove, options.MoveStep);

			change = glm::translate(mat4(1.0f), Axes * moved);
			Text = std::format("{} {:.3f}  {:.3f}  {:.3f}", names[index], moved.x, moved.y, moved.z);
		}
		else
		{
			float factor = 1.0f;
			vec3 point;

			if (Loose)
			{
				ImVec2 center;
				if (!view.Project(Pivot, center))
					return;

				const ImVec2 mouse = ImGui::GetMousePos();
				factor = std::hypot(mouse.x - center.x, mouse.y - center.y)
					/ std::max(std::hypot(StartMouse.x - center.x, StartMouse.y - center.y), Theme::Px(8.0f));
			}
			else if (Held == GizmoPart::All)
				factor = 1.0f
					+ (ImGui::GetMousePos().x - StartMouse.x - (ImGui::GetMousePos().y - StartMouse.y))
						/ Theme::Px(150.0f);
			else if (PointOn(view, Held, point))
			{
				const vec3 from = StartPoint - Pivot;
				factor = glm::dot(point - Pivot, from) / std::max(glm::dot(from, from), 1e-8f);
			}
			factor = std::max(Snapped(factor, options.SnapScale, options.ScaleStep), 0.001f);
			for (int i = 0; i < 3; i++)
			{
				const bool on = Held == GizmoPart::All || index == i
					|| (Held >= GizmoPart::YZ && index - static_cast<int>(GizmoPart::YZ) != i);
				scale[i] = on ? factor : 1.0f;
			}
			Text = std::format("{} {:.3f}", names[index], factor);
		}
		const mat4 to = glm::translate(mat4(1.0f), Pivot);
		const mat4 from = glm::translate(mat4(1.0f), -Pivot);

		for (const GizmoItem& item : Items)
		{
			World::Entity* entity = session.Scene().Find(item.Id);
			if (!entity)
				continue;

			// Along its own axes, so nothing is ever skewed.
			mat4 world = Using == GizmoTool::Move ? change * item.World
				: Using == GizmoTool::Rotate	  ? to * change * from * item.World
												  : item.World * glm::scale(mat4(1.0f), scale);
			if (Using == GizmoTool::Scale)
				world[3] = vec4(Pivot + Axes * (scale * (glm::transpose(Axes) * (vec3(item.World[3]) - Pivot))), 1.0f);

			entity->SetWorld(world);

			// What the tool does not change stays as it was written, not as the matrix gives it back.
			World::Transform place = entity->Local();
			place.Rotation = Using == GizmoTool::Rotate
				? glm::normalize(place.Rotation * glm::inverse(item.Turn) * item.Before.Rotation)
				: item.Before.Rotation;
			place.Scale = Using == GizmoTool::Scale ? item.Before.Scale * scale : item.Before.Scale;
			entity->SetLocal(place);
		}
	}

	void Gizmo::Cancel(Session& session)
	{
		if (Held == GizmoPart::None)
			return;

		for (const GizmoItem& item : Items)
		{
			if (World::Entity* entity = session.Scene().Find(item.Id))
				entity->SetLocal(item.Before);
		}
		Finish(session);
	}

	bool Gizmo::Update(Session& session, const ViewFrame& view, const GizmoOptions& options, bool hovered)
	{
		const World::Entity* active = session.Active();
		if (!active || (options.Tool == GizmoTool::Select && Held == GizmoPart::None))
		{
			Cancel(session);
			Hot = GizmoPart::None;
			return false;
		}
		if (Held == GizmoPart::None)
		{
			Pivot = vec3(active->World()[3]);
			Axes = mat3(1.0f);

			if (options.Local || options.Tool == GizmoTool::Scale)
				Axes = glm::mat3_cast(World::Transform::FromMatrix(active->World()).Rotation);
		}
		else if (Using == GizmoTool::Move)
			Pivot = vec3(active->World()[3]);

		const float distance = std::max(glm::distance(view.Eye, Pivot), 1e-3f);
		Size = distance * std::tan(glm::radians(view.FieldOfView) * 0.5f) * 2.0f * Theme::Px(HandlePixels)
			/ std::max(view.Size.y, 1.0f);

		if (Held == GizmoPart::None)
		{
			Loose = std::exchange(session.Handles.Carry, GizmoTool::Select) != GizmoTool::Select && !active->Locked;
			Hot = Loose						 ? GizmoPart::All
				: hovered && !active->Locked ? Find(view, options, ImGui::GetMousePos())
											 : GizmoPart::None;

			if (Loose || (Hot != GizmoPart::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))
			{
				const vec3 pivot = Pivot;
				Begin(session, view, options);
				Pivot = pivot;
			}
		}
		else if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))
			Cancel(session);
		else
		{
			for (int axis = 0; axis < 3 && (Loose || Using != GizmoTool::Rotate); axis++)
			{
				if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_X + axis), false))
					continue;

				Held = Held == static_cast<GizmoPart>(axis) ? GizmoPart::All : static_cast<GizmoPart>(axis);
				Pivot = Center;
				PointOn(view, Held, StartPoint);
			}
			const vec3 shown = std::exchange(Pivot, Center);
			Drag(session, view, options);
			Pivot = shown;

			if (Loose ? ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter)
						|| ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)
					  : !ImGui::IsMouseDown(ImGuiMouseButton_Left))
				Finish(session);
		}
		Draw(view, options);
		return Held != GizmoPart::None || Hot != GizmoPart::None;
	}
}
