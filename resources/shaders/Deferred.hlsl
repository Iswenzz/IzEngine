// On DX9 lamps follow one by one, each in its own rectangle.
#include "Lighting.hlsli"

TEXTURE2D(ColorTarget, 0);
TEXTURE2D(NormalTarget, 1);
TEXTURE2D(SurfaceTarget, 2);
TEXTURE2D(LightTarget, 3);
TEXTURE2D(DepthTarget, 4);
TEXTURE2D(OcclusionTarget, 5);

struct Stored
{
	Surface Lit;
	float Model;
	float3 Gamma;
	float3 Light;
};

Stored Load(float2 uv, float2 pixel, float depth)
{
	float4 color = SAMPLE_LEVEL(ColorTarget, uv, 0);
	float4 normal = SAMPLE_LEVEL(NormalTarget, uv, 0);
	float4 surface = SAMPLE_LEVEL(SurfaceTarget, uv, 0);
	Stored s;

	float4 light = SAMPLE_LEVEL(LightTarget, uv, 0);

	s.Light = light.rgb;
	s.Lit.Custom = light.a;
	s.Model = round(normal.a * 3.0);
	s.Gamma = color.rgb;

	float3 fromEye = FromEye(uv, depth);
	s.Lit.World = Eye + fromEye;
	s.Lit.Normal = normalize(normal.xyz * 2.0 - 1.0);
	s.Lit.Plane = FlatNormal(fromEye, s.Lit.Normal);
	s.Lit.Foliage = s.Model == MODEL_FOLIAGE ? 1.0 : 0.0;
#ifdef LIGHT_MODELS
	float kind = round(color.a * 255.0);
	s.Lit.Model = floor(kind / 4.0);
	s.Lit.Style = kind - s.Lit.Model * 4.0;
#else
	s.Lit.Style = round(color.a * 3.0);
#endif
	s.Lit.Pixel = pixel;
	s.Lit.Occlusion = OcclusionEnabled > 0.5 ? SAMPLE_LEVEL(OcclusionTarget, uv, 0).r : 1.0;

	float3 base = ToLinear(color.rgb);
	if (s.Lit.Style == STYLE_CLASSIC)
	{
		s.Lit.F0 = s.Lit.Shell = s.Lit.Metal = ToLinear(surface.rgb);
		s.Lit.MetalPart = 0.0;
		s.Lit.Roughness = surface.a;
		s.Lit.Albedo = base;
	}
	else
	{
		s.Lit.Shell = s.Lit.Style == STYLE_TERRAIN ? 0.035 : 0.08 * surface.b;
		s.Lit.Metal = base;
		s.Lit.MetalPart = s.Lit.Style == STYLE_TERRAIN ? 0.0 : surface.r;
		s.Lit.F0 = lerp(s.Lit.Shell, base, s.Lit.MetalPart);
		s.Lit.Roughness = surface.g;
		s.Lit.Albedo = base * (1.0 - surface.r);
		s.Lit.Occlusion *= surface.a;
	}
	s.Lit.Bake = s.Lit.Style == STYLE_TERRAIN ? s.Light : 1.0;
	s.Lit.Emission = s.Lit.Style == STYLE_TERRAIN ? 0.0 : s.Light;
	return s;
}

#ifdef PASS_SCREEN
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float depth = SAMPLE_LEVEL(DepthTarget, input.UV, 0).r;
	if (depth <= 0.0)
		discard;

	Stored s = Load(input.UV, PIXEL, depth);
	float3 color;

	if (s.Model == MODEL_BAKED)
	{
		color = ToLinear(s.Gamma * s.Light);

		// The bake has its own large shadows; only the small dark corners are missing from it.
		if (OcclusionEnabled > 1.5)
			color *= lerp(1.0, SAMPLE_LEVEL(OcclusionTarget, input.UV, 0).r, 0.6);
	}
	else if (s.Model == MODEL_UNLIT)
		color = s.Light;
	else
		color = Shade(s.Lit, LinearDepth(depth));

	color = ApplyFog(color, s.Lit.World, s.Model == MODEL_FOLIAGE ? 0.985 : 0.92);
	return float4(Sane(color), 1.0);
}
#endif

#ifdef PASS_LAMP
#define LampPlace cb3[0]
#define LampColor cb3[1]
#define LampCone cb3[2]
#define LampMore cb3[3]

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float depth = SAMPLE_LEVEL(DepthTarget, input.UV, 0).r;
	if (depth <= 0.0)
		discard;

	Stored s = Load(input.UV, PIXEL, depth);
	if (s.Model == MODEL_BAKED || s.Model == MODEL_UNLIT)
		discard;

	float3 toLight = LampPlace.xyz - s.Lit.World;
	float distance2 = dot(toLight, toLight);
	float3 L = LampMore.z > 0.5 ? -LampCone.xyz : toLight * rsqrt(max(distance2, 1e-8));
	float strength = LampMore.z > 0.5 ? 1.0
									  : Falloff(distance2, LampPlace.w, LampMore.y) * Cone(L, LampCone.xyz, LampMore.x, LampCone.w);
	Light light;
	light.Direction = L;
	light.Color = LampColor.rgb;
	light.Power = strength;
	light.Shadow = 1.0;
	light.Sun = 0.0;

	float3 color = LIGHT_DIRECT(s.Lit, normalize(Eye - s.Lit.World), light) * s.Lit.Bake;
	color *= 1.0 - FogAt(s.Lit.World, 0.92).a;
	return float4(Sane(color), 0.0);
}
#endif

#ifdef PASS_VIEW
#define ViewKind cb1[0].x

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float depth = SAMPLE_LEVEL(DepthTarget, input.UV, 0).r;
	if (depth <= 0.0)
		return float4(0.0, 0.0, 0.0, 1.0);

	Stored s = Load(input.UV, PIXEL, depth);
	float3 color = s.Gamma;

	if (ViewKind == 1.0)
		color = s.Lit.Normal * 0.5 + 0.5;
	else if (ViewKind == 2.0)
		color = s.Lit.Roughness;
	else if (ViewKind == 3.0)
		color = s.Lit.Style == STYLE_PHYSICAL ? SAMPLE_LEVEL(SurfaceTarget, input.UV, 0).r : 0.0;
	else if (ViewKind == 4.0)
		color = s.Lit.Occlusion;
	else if (ViewKind == 5.0)
		color = s.Model == MODEL_BAKED || s.Lit.Style == STYLE_TERRAIN ? s.Light : 0.0;
	else if (ViewKind == 6.0)
		color = frac(LinearDepth(depth) / 10.0) * 0.25 + 0.75 * saturate(1.0 - log2(1.0 + LinearDepth(depth)) / 12.0);
	else if (ViewKind == 7.0)
		color = ToGamma(s.Lit.F0);
	return float4(saturate(color), 1.0);
}
#endif
