#pragma once
#include "Engine/Common.hpp"
#include "Engine/Renderer/Scene/Renderer.hpp"

// A small scene to fly through, a HUD over it, and the interface on F10.
class Example
{
public:
	explicit Example(const RHI::DeviceDesc& device);

	int Run(const std::string& picture);

private:
	RHI::DeviceDesc Device;
	World::Scene Scene;
	Render::ViewTargets Targets;
	Scope<Render::Renderer> Painter;
	Camera View;
	CameraController Controls;

	void Build();
	void Frame();
	void DrawScene();
	void DrawHUD();
	int Save(const std::string& picture);
};
