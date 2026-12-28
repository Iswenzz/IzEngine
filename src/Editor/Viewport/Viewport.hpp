#pragma once
#include "Engine/Renderer/Camera/CameraController.hpp"
#include "Gizmo.hpp"

namespace IzEngine::Editor
{
	enum class ViewportDrag : int
	{
		None,
		Look,
		Orbit,
		Slide,
		Marquee,
		Press,
		Play, // The mouse belongs to the game.
	};

	struct ViewportMarker
	{
		World::EntityId Id = 0;
		ImVec2 At;
		float Distance = 0.0f;
		const char* Icon = nullptr;
		ImU32 Color = 0;
	};

	class Viewport : public Panel
	{
	public:
		explicit Viewport(Session& session);

		void Render(float delta);
		bool Begin() override;
		void Draw(IEditor& editor) override;
		void Forget();
		bool IsFlying() const;
		bool IsPlaying() const;
		bool IsBusy() const;
		bool IsHovered() const;
		const ViewFrame& Frame() const;
		ImVec2 Grip(int axis) const;
		vec3 Knob(int side) const;
		float TakeLongest();

	private:
		Session& Work;
		Gizmo Handles;
		Render::ViewTargets Targets;
		ViewFrame Shown;
		ViewportDrag Dragging = ViewportDrag::None;
		ImVec2 Pressed;
		CameraController Controller;
		float Time = 0.0f;
		bool Hovered = false;
		bool Began = false;
		bool Ran = false;
		uint32_t Width = 0;
		uint32_t Height = 0;
		std::vector<ViewportMarker> Markers;
		std::vector<Render::DebugLine> Lines;
		std::vector<float> Frames;
		float Longest = 0.0f;
		std::chrono::steady_clock::time_point Drawn;
		std::string Dropping;

		float Reach() const;
		void Steer(bool overlay);
		void Run(Play::Game& game, float delta) const;
		void SteerGame();
		void Pick(const RHI::Rect& area, bool add, bool remove);
		void FindMarkers();
		void DrawMarkers() const;
		void AddShapeLines();
		ImVec2 AxesCenter() const;
		void DrawAxes();
		void DrawTopBar();
		void DrawShowMenu();
		void DrawStatistics() const;
		void AcceptDrop();
		bool IsBehind(const vec3& point) const;
	};
}
