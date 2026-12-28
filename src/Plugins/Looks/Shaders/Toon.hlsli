// Light in a few flat steps, with a hard highlight and a bright rim.
uniform float Steps = 3.0; // 1..8 How many steps from dark to lit
uniform float Softness = 0.04; // 0..0.5 How far a step fades into the next
uniform color Dark = float3(0.62, 0.6, 0.85); // What the light of the sky is tinted with
uniform float Shine = 0.5; // 0..2 The highlight on what is smooth
uniform float Rim = 0.4; // 0..2 The light around the edges

float Stepped(float amount)
{
	float at = amount * Steps;
	float low = floor(at);
	return (low + smoothstep(0.5 - Softness, 0.5 + Softness, at - low)) / Steps;
}

// Metal has no colour of its own but what it reflects.
float3 Paint(Surface surface)
{
	return surface.Albedo + surface.Metal * surface.MetalPart;
}

float Reach(Surface surface, float3 L)
{
	return saturate(dot(surface.Normal, L));
}

float3 Direct(Surface surface, float3 V, Light light)
{
	// The shadow goes through the steps too, so its edge is as hard as the others.
	float lit = Stepped(Reach(surface, light.Direction) * light.Shadow);
	float3 H = normalize(light.Direction + V);
	float smooth = 1.0 - surface.Roughness;
	float bright = pow(saturate(dot(surface.Normal, H)), exp2(3.0 + smooth * 7.0));
	float spot = smoothstep(0.5 - Softness, 0.5 + Softness, bright) * smooth * Shine;

	return (Paint(surface) + spot) * light.Color * (lit * light.Power);
}

float3 Ambient(Surface surface, float3 V)
{
	float3 irradiance;
	float3 radiance;
	float3 up = float3(0.0, 1.0, 0.0);

	// The same from every side, or round things would look round.
	AmbientProbes(surface.World, up, up, 1.0, irradiance, radiance);
	irradiance += lerp(AmbientGround, AmbientSky, 0.7);

	float edge = 1.0 - saturate(dot(surface.Normal, V));
	float rim = smoothstep(0.7 - Softness, 0.7 + Softness, edge) * saturate(surface.Normal.y + 0.3) * Rim;
	return Paint(surface) * (Dark + rim) * irradiance * surface.Occlusion;
}
