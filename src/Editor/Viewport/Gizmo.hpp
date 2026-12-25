#pragma once
#include "Editor/Core/Session.hpp"

#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine::Editor
{
	struct ViewFrame
	{
		ImVec2 Min;
		ImVec2 Size;
		mat4 ViewProjection = mat4(1.0f);
		mat4 Inverse = mat4(1.0f);
		vec3 Eye = vec3(0.0f);
		float FieldOfView = 60.0f;

		bool Project(const vec3& point, ImVec2& screen) const;
		vec3 Ray(const ImVec2& screen) const;
	};

	enum class GizmoPart : int
	{
		None = -1,
		X,
		Y,
		Z,
		YZ,
		ZX,
		XY,
		All,
	};

	struct GizmoItem
	{
		World::EntityId Id = 0;
		mat4 World = mat4(1.0f);
		// Its place as it was written, which a matrix only gives back nearly.
		World::Transform Before;
		// Its rotation as a matrix gives it back, which for something mirrored is another one.
		glm::quat Turn = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	};

	class Gizmo
	{
	public:
		bool Update(Session& session, const ViewFrame& view, const GizmoOptions& options, bool hovered);
		bool IsDragging() const;
		void Cancel(Session& session);
		void Forget();
		const std::string& Status() const;
		ImVec2 Grip(const ViewFrame& view, const GizmoOptions& options, int axis) const;

	private:
		GizmoPart Hot = GizmoPart::None;
		GizmoPart Held = GizmoPart::None;
		GizmoTool Using = GizmoTool::Move;
		bool Loose = false;
		mat3 Axes = mat3(1.0f);
		vec3 Pivot = vec3(0.0f);
		vec3 Center = vec3(0.0f);
		float Size = 1.0f;
		vec3 StartPoint = vec3(0.0f);
		ImVec2 StartMouse;
		float LastAngle = 0.0f;
		float Turned = 0.0f;
		std::vector<GizmoItem> Items;
		std::string Text;

		GizmoPart Find(const ViewFrame& view, const GizmoOptions& options, const ImVec2& mouse) const;
		void Draw(const ViewFrame& view, const GizmoOptions& options) const;
		void Begin(Session& session, const ViewFrame& view, const GizmoOptions& options);
		void Drag(Session& session, const ViewFrame& view, const GizmoOptions& options);
		bool PointOn(const ViewFrame& view, GizmoPart part, vec3& point) const;
		vec3 Around(const ViewFrame& view, GizmoPart part) const;
		void Finish(Session& session);
	};
}
