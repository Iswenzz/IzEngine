#include "Common.hlsli"

TEXTURE2D(ShadowMap, 8);
#ifndef SM3
	SamplerComparisonState ShadowCompare : register(s9);
	Texture2D LocalShadowMap : register(t9);
	TextureCubeArray Radiance : register(t10);
	SamplerState RadianceSampler : register(s10);
	TextureCubeArray Irradiance : register(t11);
	StructuredBuffer<float4> Lights : register(t16);
	StructuredBuffer<uint> ClusterLights : register(t17);
	StructuredBuffer<float4> LocalShadows : register(t18);
	StructuredBuffer<float4> ProbeBoxes : register(t19);
	static const uint LIGHTS_PER_CLUSTER = 64;
#else
	TEXTURECUBE(Radiance, 10);
	TEXTURECUBE(Irradiance, 11);
#endif

static const float2 Poisson[16] = {
	float2(-0.9420162, -0.3990621), float2(0.9455860, -0.7689072), float2(-0.0941841, -0.9293887),
	float2(0.3449593, 0.2938776), float2(-0.9158858, 0.4577143), float2(-0.8154423, -0.8791246),
	float2(-0.3827754, 0.2767684), float2(0.9748439, 0.7564837), float2(0.4432332, -0.9751155),
	float2(0.5374298, -0.4737342), float2(-0.2649691, -0.4189302), float2(0.7919751, 0.1909018),
	float2(-0.2418884, 0.9970650), float2(-0.8140995, 0.9143759), float2(0.1998412, 0.7864136),
	float2(0.1438316, -0.1410079)
};

struct Surface
{
	float3 World;
	float3 Albedo;
	float3 Normal;
	float3 Plane;
	float3 F0;
	// A surface partly of metal is two mixed: one reflects Shell over its colour, the other Metal and nothing else.
	float3 Shell;
	float3 Metal;
	float MetalPart;
	float Roughness;
	float Occlusion;
	float Foliage;
	float Style;
	float3 Bake;
	float3 Emission;
	float2 Pixel;
};

float D_GGX(float NoH, float roughness)
{
	float a = roughness * roughness;
	float a2 = a * a;
	float d = (NoH * a2 - NoH) * NoH + 1.0;
	return a2 / (PI * d * d + 1e-6);
}

float V_Smith(float NoV, float NoL, float roughness)
{
	float a = roughness * roughness;
	float v = NoL * (NoV * (1.0 - a) + a);
	float l = NoV * (NoL * (1.0 - a) + a);
	return 0.5 / max(v + l, 1e-4);
}

float3 F_Schlick(float cosine, float3 f0)
{
	return f0 + (1.0 - f0) * pow(saturate(1.0 - cosine), 5.0);
}

// Karis' fit, split into a part that scales with F0 and one that does not.
float2 EnvironmentSplit(float roughness, float NoV)
{
	float4 r = roughness * float4(-1.0, -0.0275, -0.572, 0.022) + float4(1.0, 0.0425, 1.04, -0.04);
	float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
	return saturate(float2(-1.04, 1.04) * a004 + r.zw);
}

float SampleCascade(int index, float3 world, float3 normal, float3 plane, float2 pixel, float spread, out float inside)
{
	float4 size = CascadeSize(index);

	// Half a texel along the normal, for what bends between the texels; the slope below does the rest.
	float3 at = world + normal * (size.x * 0.5 + spread * size.x * 7.0) + SunDirection * (size.x * (0.25 + spread * 10.75));
	float3 place = mul(CascadeMatrix(index), float4(at, 1.0)).xyz;
	float2 edge = min(place.xy, 1.0 - place.xy);

	inside = place.z > 0.0 && place.z < 1.0 ? smoothstep(0.0, 0.05, min(edge.x, edge.y)) : 0.0;
	if (inside <= 0.0)
		return 1.0;

	float s, c;
	sincos(Noise(pixel) * 6.2831853, s, c);
	float2x2 turn = float2x2(c, -s, s, c);
	float2 radius = size.y;
	float2 corner = float2(index % 2, index / 2) * 0.5;
	float2 low = corner + ShadowTexel;
	float2 high = corner + 0.5 - ShadowTexel;

	// How the surface's own depth changes across the blur; without it a wide one finds the surface in its own way.
	float3x3 axes = (float3x3)CascadeMatrix(index);
	float3 scales = float3(dot(axes[0], axes[0]), dot(axes[1], axes[1]), dot(axes[2], axes[2]));
	float3 lean = mul(axes, plane) / scales;
	float2 slope = lean.xy * ((spread - 1.0) / max(lean.z, 0.1 * rsqrt(scales.z)));
	float sum = 0.0;

	UNROLL for (int i = 0; i < 16; i++)
	{
		float2 aside = mul(turn, Poisson[i]) * radius;
		float2 uv = clamp(corner + (place.xy + aside) * 0.5, low, high);
		float depth = place.z + dot(aside, slope);
#ifdef SM3
		sum += step(SAMPLE_LEVEL(ShadowMap, uv, 0).r, depth);
#else
		sum += ShadowMap.SampleCmpLevelZero(ShadowCompare, uv, depth);
#endif
	}
	return sum / 16.0;
}

float SunShadow(float3 world, float3 normal, float3 plane, float2 pixel, float spread)
{
	if (SunShadows < 0.5)
		return 1.0;

	float result = 0.0;
	float left = 1.0;
	int count = (int)CascadeCount;
#ifdef SM3
	UNROLL
#else
	[loop]
#endif
	for (int i = 0; i < 4; i++)
	{
		if (i < count && left > 0.001)
		{
			float inside;
			float shadow = SampleCascade(i, world, normal, plane, pixel, spread, inside);

			result += shadow * inside * left;
			left *= 1.0 - inside;
		}
	}
	return result + left;
}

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

float Falloff(float distance2, float range, float windowed)
{
	float r2 = max(range * range, 1e-6);
	float window = saturate(1.0 - (distance2 * distance2) / (r2 * r2));
	return (windowed > 0.5 ? window * window : step(distance2, r2)) / max(distance2, windowed > 0.5 ? 0.04 : 1e-4);
}

float Cone(float3 L, float3 direction, float inner, float outer)
{
	return inner > outer ? smoothstep(outer, inner, dot(-L, direction)) : 1.0;
}

#ifndef SM3
float LocalShadow(uint first, float3 world, float3 normal, float3 toLight, float2 pixel)
{
	uint face = 0;
	float4 info = LocalShadows[first * 6 + 4];

	if (info.w > 0.5)
	{
		float3 d = -toLight;
		float3 a = abs(d);
		face = a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0 : 1) : a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5);
	}
	uint at = (first + face) * 6;
	info = LocalShadows[at + 4];
	float4 rect = LocalShadows[at + 5];
	float distance = length(toLight);
	float3 moved = world + normal * (info.x * distance * 2.0);
	float4 clip = mul(float4x4(LocalShadows[at], LocalShadows[at + 1], LocalShadows[at + 2], LocalShadows[at + 3]),
		float4(moved, 1.0));

	if (clip.w <= 0.0)
		return 1.0;

	float3 place = clip.xyz / clip.w;
	place.xy = ClipToUV(place.xy);
	if (any(place.xy < 0.0) || any(place.xy > 1.0))
		return 1.0;

	float s, c;
	sincos(Noise(pixel) * 6.2831853, s, c);
	float2x2 turn = float2x2(c, -s, s, c);
	float sum = 0.0;

	[unroll] for (int i = 0; i < 16; i += 2)
	{
		float2 uv = clamp(place.xy + mul(turn, Poisson[i]) * info.y, info.y, 1.0 - info.y);
		sum += LocalShadowMap.SampleCmpLevelZero(ShadowCompare, rect.xy + uv * rect.zw, place.z + info.z);
	}
	return sum / 8.0;
}

float3 LocalLight(Surface surface, float3 V, uint index)
{
	float4 place = Lights[index * 4];
	float4 color = Lights[index * 4 + 1];
	float4 cone = Lights[index * 4 + 2];
	float4 more = Lights[index * 4 + 3];
	float3 toLight = place.xyz - surface.World;
	float distance2 = dot(toLight, toLight);
	float strength;
	float3 L;

	if (more.z > 0.5)
	{
		L = -cone.xyz;
		strength = 1.0;
	}
	else
	{
		L = toLight * rsqrt(max(distance2, 1e-8));
		strength = Falloff(distance2, place.w, more.y) * Cone(L, cone.xyz, more.x, cone.w);
	}
	if (strength <= 0.0)
		return 0.0;
	if (more.w >= 0.0)
		strength *= LocalShadow((uint)more.w, surface.World, surface.Normal, toLight, surface.Pixel);

	// The older games' lamps are matt; a highlight would add light they never had.
	if (surface.Style != STYLE_PHYSICAL)
		return surface.Albedo * color.rgb * (saturate(dot(surface.Normal, L)) * strength);
	return Reflect(surface, V, L, 0.0) * color.rgb * strength;
}

uint ClusterOf(float2 pixel, float viewDepth)
{
	uint3 count = (uint3)ClusterCount;
	uint3 cell;

	cell.xy = min((uint2)(pixel * Texel * ClusterCount.xy), count.xy - 1);
	cell.z = (uint)clamp(log(max(viewDepth, 1e-3)) * ClusterScale + ClusterBias, 0.0, ClusterCount.z - 1.0);
	return cell.x + cell.y * count.x + cell.z * count.x * count.y;
}

float3 LocalLights(Surface surface, float3 V, float viewDepth)
{
	float3 sum = 0.0;
	if (LightCount < 0.5)
		return sum;

	uint cluster = ClusterOf(surface.Pixel, viewDepth) * (LIGHTS_PER_CLUSTER + 1);
	uint count = min(ClusterLights[cluster], LIGHTS_PER_CLUSTER);

	[loop] for (uint i = 0; i < count; i++)
		sum += LocalLight(surface, V, ClusterLights[cluster + 1 + i]);
	return sum;
}

void AmbientProbes(float3 world, float3 normal, float3 reflected, float roughness, out float3 irradiance, out float3 radiance)
{
	float mip = roughness * (SkyMips - 1.0);
	irradiance = Irradiance.SampleLevel(RadianceSampler, float4(normal, 0.0), 0.0).rgb * SkyLight;
	radiance = Radiance.SampleLevel(RadianceSampler, float4(reflected, 0.0), mip).rgb * SkyLight;

	uint count = (uint)ProbeCount;
	[loop] for (uint i = 0; i < count; i++)
	{
		float4 place = ProbeBoxes[i * 3];
		float3 extent = ProbeBoxes[i * 3 + 1].xyz;
		float4 options = ProbeBoxes[i * 3 + 2];
		float3 local = world - place.xyz;
		float3 inside = 1.0 - abs(local) / extent;
		float weight = saturate(min(min(inside.x, inside.y), inside.z) / place.w);

		if (weight <= 0.0)
			continue;

		// Aimed at where the ray leaves the box, so near walls line up with their reflection.
		float3 leave = (sign(reflected) * extent - local) / (abs(reflected) > 1e-4 ? reflected : 1e-4);
		float3 hit = local + reflected * max(min(min(leave.x, leave.y), leave.z), 0.0);
		float index = options.y;

		irradiance = lerp(irradiance, Irradiance.SampleLevel(RadianceSampler, float4(normal, index), 0.0).rgb * options.x, weight);
		radiance = lerp(radiance, Radiance.SampleLevel(RadianceSampler, float4(hit, index), mip).rgb * options.x, weight);
	}
}
#else
void AmbientProbes(float3 world, float3 normal, float3 reflected, float roughness, out float3 irradiance, out float3 radiance)
{
	irradiance = SAMPLE_CUBE(Irradiance, normal, 0.0).rgb * SkyLight;
	radiance = SAMPLE_CUBE(Radiance, reflected, roughness * (SkyMips - 1.0)).rgb * SkyLight;
}
#endif

float3 ManyBounces(float3 f0, float2 split)
{
	float missing = 1.0 - (split.x + split.y);
	float3 average = f0 + (1.0 - f0) / 21.0;
	return (f0 * split.x + split.y) * average / (1.0 - missing * average) * missing;
}

float3 AmbientLight(Surface surface, float3 V, float NoL)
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

float3 Shade(Surface surface, float viewDepth)
{
	float3 V = normalize(Eye - surface.World);
	float wrap = surface.Foliage * 0.5;
	float NoL = saturate((dot(surface.Normal, SunDirection) + wrap) / (1.0 + wrap));
	float3 color = AmbientLight(surface, V, NoL);

	if (SunIntensity > 0.0 && NoL > 0.0)
	{
		float shadow = SunShadow(surface.World, surface.Normal, surface.Plane, surface.Pixel, surface.Foliage);
		color += Reflect(surface, V, SunDirection, wrap) * SunColor * (SunIntensity * shadow);
	}
#ifndef SM3
	color += LocalLights(surface, V, viewDepth);
#endif
	return color * surface.Bake + surface.Emission;
}
