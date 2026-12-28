// Light as it falls on real materials, and as the older games had it for theirs.
float3 Reflect(Surface surface, float3 V, float3 L, float wrap)
{
	float3 H = normalize(L + V);
	float NoL = saturate((dot(surface.Normal, L) + wrap) / (1.0 + wrap));
	float NoV = clamp(dot(surface.Normal, V), 1e-4, 1.0);
	float NoH = saturate(dot(surface.Normal, H));
	float HoV = saturate(dot(H, V));
	float3 shell = F_Schlick(HoV, surface.Shell);
	float3 metal = F_Schlick(HoV, surface.Metal);
	float3 kept = 1.0 - shell;

	if (surface.Style == STYLE_PHYSICAL)
	{
		// Diffuse light here leaves out its 1/pi, so the highlight takes it in.
		float2 split = EnvironmentSplit(surface.Roughness, NoV);
		float again = 1.0 / max(split.x + split.y, 0.05) - 1.0;

		shell *= PI * (1.0 + surface.Shell * again);
		metal *= PI * (1.0 + surface.Metal * again);
	}
	else
		shell *= 1.0 - surface.Foliage * 0.7;

	float3 highlight = lerp(shell, metal, surface.MetalPart) * (D_GGX(NoH, surface.Roughness) * V_Smith(NoV, NoL, surface.Roughness));
	return (kept * surface.Albedo + highlight) * NoL;
}

// Nothing of the sun gets to what is turned away from it, so its shadow need not be looked up there.
float Reach(Surface surface, float3 L)
{
	float wrap = surface.Foliage * 0.5;
	return saturate((dot(surface.Normal, L) + wrap) / (1.0 + wrap));
}

float3 Direct(Surface surface, float3 V, Light light)
{
	// The older games' lamps are matt; a highlight would add light they never had.
	if (light.Sun < 0.5 && surface.Style != STYLE_PHYSICAL)
		return surface.Albedo * light.Color * (saturate(dot(surface.Normal, light.Direction)) * (light.Power * light.Shadow));
	return Reflect(surface, V, light.Direction, light.Sun * surface.Foliage * 0.5) * light.Color * (light.Power * light.Shadow);
}

float3 ManyBounces(float3 f0, float2 split)
{
	float missing = 1.0 - (split.x + split.y);
	float3 average = f0 + (1.0 - f0) / 21.0;
	return (f0 * split.x + split.y) * average / (1.0 - missing * average) * missing;
}

float3 Ambient(Surface surface, float3 V)
{
	float3 N = surface.Normal;
	float NoV = clamp(dot(N, V), 1e-4, 1.0);

	if (surface.Style == STYLE_TERRAIN)
		return surface.Albedo * lerp(float3(0.22, 0.24, 0.28), float3(0.34, 0.40, 0.48), N.y * 0.5 + 0.5) * PlainAmbient.x * surface.Occlusion;
	if (surface.Style == STYLE_CLASSIC)
	{
		float up = lerp(smoothstep(-1.0, 1.0, N.y), 0.8, surface.Foliage * 0.7);
		float3 sky = lerp(AmbientGround, AmbientSky, up);
		float3 sum = surface.Albedo * sky * (1.0 + surface.Foliage * 0.35);

		sum += F_Schlick(NoV, surface.F0) * AmbientSky * ((1.0 - surface.Roughness) * 0.6);
		sum += surface.Albedo * sky * (max(dot(N, -SunDirection), 0.0) * 0.15 / max(PlainAmbient.x, 1e-3));
		return sum * surface.Occlusion;
	}
	float3 irradiance;
	float3 radiance;
	float3 reflected = reflect(-V, N);

	AmbientProbes(surface.World, N, reflected, surface.Roughness, irradiance, radiance);
	irradiance += lerp(AmbientGround, AmbientSky, N.y * 0.5 + 0.5);
	radiance += lerp(AmbientGround, AmbientSky, reflected.y * 0.5 + 0.5);

	// Fdez-Aguera 2019: light that bounces between the facets is not lost.
	float2 split = EnvironmentSplit(surface.Roughness, NoV);
	float3 single = surface.F0 * split.x + split.y;
	float3 again = ManyBounces(surface.Shell, split);
	float3 multiple = lerp(again, ManyBounces(surface.Metal, split), surface.MetalPart);
	float3 diffuse = surface.Albedo * (1.0 - surface.Shell * split.x - split.y - again);
	float3 occluded = irradiance * surface.Occlusion;
	float hidden = saturate(pow(NoV + surface.Occlusion, exp2(-16.0 * surface.Roughness - 1.0)) - 1.0 + surface.Occlusion);
	return single * radiance * hidden + (multiple + diffuse) * occluded;
}
