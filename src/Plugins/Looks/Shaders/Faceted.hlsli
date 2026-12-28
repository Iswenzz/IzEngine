// Matt light, the same all over each triangle.
uniform float Sky = 1.0; // 0..4 The light that comes from everywhere

// Metal has no colour of its own but what it reflects.
float3 Paint(Surface surface)
{
	return surface.Albedo + surface.Metal * surface.MetalPart;
}

float Reach(Surface surface, float3 L)
{
	return saturate(dot(surface.Plane, L));
}

float3 Direct(Surface surface, float3 V, Light light)
{
	return Paint(surface) * light.Color * (Reach(surface, light.Direction) * light.Power * light.Shadow);
}

float3 Ambient(Surface surface, float3 V)
{
	float3 irradiance;
	float3 radiance;

	AmbientProbes(surface.World, surface.Plane, surface.Plane, 1.0, irradiance, radiance);
	irradiance += lerp(AmbientGround, AmbientSky, surface.Plane.y * 0.5 + 0.5);
	return Paint(surface) * irradiance * Sky;
}
