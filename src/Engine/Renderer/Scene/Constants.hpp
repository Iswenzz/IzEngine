#pragma once
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine::Render
{
	// Mirrors the numbering in Common.hlsli. Matrices are stored as rows.
	struct FrameConstants
	{
		mat4 ViewProjection = mat4(1.0f);
		mat4 InverseViewProjection = mat4(1.0f);
		mat4 PreviousViewProjection = mat4(1.0f);
		mat4 View = mat4(1.0f);
		mat4 Projection = mat4(1.0f);
		vec4 Eye = vec4(0.0f);
		vec4 Resolution = vec4(1.0f);
		vec4 Options = vec4(0.0f);
		vec4 Sun = vec4(0.0f);
		vec4 SunColor = vec4(0.0f);
		vec4 AmbientSky = vec4(0.0f);
		vec4 AmbientGround = vec4(0.0f);
		vec4 FogColor = vec4(0.0f);
		vec4 FogTop = vec4(0.0f);
		vec4 FogShape = vec4(0.0f);
		vec4 Horizon = vec4(0.0f);
		vec4 Zenith = vec4(0.0f);
		vec4 SkyTint = vec4(0.0f);
		vec4 Water = vec4(0.0f);
		vec4 Jitter = vec4(0.0f);
		vec4 Shadow = vec4(0.0f);
		vec4 Clusters = vec4(0.0f);
		vec4 ClusterShape = vec4(0.0f);
		mat4 Cascades[4] = {};
		vec4 CascadeSizes[4] = {};
	};

	static_assert(sizeof(FrameConstants) <= RHI::ConstantRegisters[0] * 16);
	static_assert(offsetof(FrameConstants, Eye) == 20 * 16);
	static_assert(offsetof(FrameConstants, Cascades) == 38 * 16);
	static_assert(offsetof(FrameConstants, CascadeSizes) == 54 * 16);

	// Mirrors Surface.hlsl.
	struct MaterialConstants
	{
		vec4 Tint = vec4(1.0f);
		vec4 Emissive = vec4(0.0f);
		vec4 Surface = vec4(0.0f);
		vec4 UV = vec4(1.0f, 1.0f, 0.0f, 0.0f);
		vec4 Shape = vec4(0.0f);
		vec4 Has = vec4(0.0f);
		vec4 LightMap = vec4(0.0f);
		vec4 Layers01 = vec4(1.0f);
		vec4 Layers23 = vec4(1.0f);
		vec4 More = vec4(0.0f);
		vec4 Flat = vec4(1.0f);
		vec4 FlatOptions = vec4(0.0f);
	};

	struct PassConstants
	{
		vec4 Option[20] = {};
	};

	struct Instance
	{
		vec4 World[3];
		vec4 Before[3];
		vec4 Extra;
	};
}
