#include "Common.hlsli"

TEXTURE2D(SceneColor, 0);
TEXTURE2D(SceneDepth, 1);
TEXTURE2D(Ripples, 2);

#define Center cb1[0].xy
#define HalfSize cb1[0].z

struct Varyings
{
	float4 Position : SV_Position;
	float3 World : TEXCOORD0;
	float4 Clip : TEXCOORD1;
};

#ifdef VERTEX
Varyings VS(ScreenVertex input)
{
	Varyings output;
	output.World = float3(Center.x + input.Position.x * HalfSize, WaterLevel, Center.y + input.Position.y * HalfSize);
	output.Position = mul(ViewProjection, float4(output.World, 1.0));
	output.Clip = output.Position;
	FINISH(output.Position);
	return output;
}
#endif

float Hash(float2 p)
{
	float3 p3 = frac(p.xyx * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return frac((p3.x + p3.y) * p3.z);
}

float Value(float2 p)
{
	float2 i = floor(p), f = frac(p);
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

float Wave(float2 p)
{
	float h = Value(p * 0.020 + Time * float2(0.020, 0.014));
	h += Value(p * 0.061 - Time * float2(0.030, -0.024)) * 0.45;
	return h + Value(p * 0.160 + Time * float2(0.055, -0.042)) * 0.18;
}

float Ripple(float2 a, float2 b)
{
	return SAMPLE(Ripples, a).r + SAMPLE(Ripples, b).r * 0.6;
}

float3 Reflected(float3 d)
{
	d.y = max(d.y, 0.02);
	d = normalize(d);

	float sun = max(dot(d, SunDirection), 0.0);
	return lerp(Zenith, Horizon, pow(1.0 - d.y, 3.0)) + SunColor * (pow(sun, 400.0) * 3.0 + pow(sun, 16.0) * 0.12);
}

float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	float3 toEye = Eye - input.World;
	float distance = length(toEye);
	float3 V = toEye / max(distance, 1e-4);
	float2 p = input.World.xz;

	float calm = 1.0 / (1.0 + distance * 0.004);
	float h = Wave(p);
	float3 N = normalize(float3((h - Wave(p + float2(0.6, 0.0))) * 1.1 * calm, 1.0, (h - Wave(p + float2(0.0, 0.6))) * 1.1 * calm));
	float2 r1 = p * 0.140 + Time * float2(0.0110, 0.0080);
	float2 r2 = p * 0.055 - Time * float2(0.0070, 0.0120);
	float r = Ripple(r1, r2);
	float2 slope = float2(r - Ripple(r1 + float2(0.010, 0.0), r2 + float2(0.010, 0.0)), r - Ripple(r1 + float2(0.0, 0.010), r2 + float2(0.0, 0.010)));

	N.xz += slope * 2.2 * calm * calm;
	N = normalize(N);

	float2 uv = ClipToUV(input.Clip.xy / input.Clip.w);
	float surface = LinearDepth(input.Clip.z / input.Clip.w);
	float depth = LinearDepth(SAMPLE_LEVEL(SceneDepth, uv, 0).r) - surface;

	// Something stands in front: this pass reads the depth and so cannot have it tested.
	clip(depth);

	float2 bent = uv + N.xz * 0.022 * saturate(depth * 0.5) / (1.0 + distance * 0.01);
	if (LinearDepth(SAMPLE_LEVEL(SceneDepth, bent, 0).r) < surface)
		bent = uv;

	float3 behind = SAMPLE_LEVEL(SceneColor, bent, 0).rgb;
	float through = max(LinearDepth(SAMPLE_LEVEL(SceneDepth, bent, 0).r) - surface, 0.0);
	float3 under = lerp(WaterColor * 0.55, behind, exp(-through * float3(0.42, 0.19, 0.14)));

	float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
	float3 R = reflect(-V, N);
	float3 color = lerp(under, Reflected(R), fresnel);
	float sun = max(dot(R, SunDirection), 0.0);

	color += SunColor * (pow(sun, 700.0) * 2.5 + pow(sun, 80.0) * 0.20);

	float shore = 1.0 - smoothstep(0.0, 1.4, depth);
	float foam = Value(p * 0.9 + Time * float2(0.10, -0.07)) + Value(p * 2.3 - Time * float2(0.14, 0.05)) * 0.5;

	color = lerp(color, float3(0.90, 0.94, 0.96), smoothstep(1.05, 1.45, foam + shore * 0.9) * shore * 0.75);
	color = lerp(SAMPLE_LEVEL(SceneColor, uv, 0).rgb, color, smoothstep(0.0, 0.12, depth));

	if (FogEnabled > 0.5)
	{
		float fog = min(1.0 - exp(-max(distance - FogStart, 0.0) * FogDensity), 0.92);
		color = lerp(color, Horizon + SunColor * (pow(max(dot(-V, SunDirection), 0.0), 8.0) * 0.5), fog);
	}
	return float4(Sane(color), 1.0);
}
