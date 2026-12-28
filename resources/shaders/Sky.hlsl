#include "Common.hlsli"

TEXTURECUBE(SkyMap, 0);
TEXTURE2D(CloudMap, 1);

#define SkyIsLinear cb1[0].x
#define SkyMip cb1[0].y

float3 Gradient(float3 d)
{
	float zenith = saturate(d.y);
	float sun = clamp(dot(d, SunDirection), -1.0, 1.0);
	float3 sky = lerp(Zenith, Horizon, pow(1.0 - zenith, 3.0));

	sky = lerp(sky, Horizon * 1.08 + 0.04, pow(1.0 - zenith, 10.0) * 0.5);
	sky = lerp(sky, Horizon * 0.9, saturate(-d.y * 4.0));

	float warm = max(sun, 0.0);
	float disc = smoothstep(0.99960, 0.99993, sun) * (1.0 - Capturing);

	sky += SunColor * (disc * 1.6 + pow(warm, 250.0) * 0.9 + pow(warm, 12.0) * 0.18);
	sky += SunColor * (pow(warm, 5.0) * pow(1.0 - zenith, 4.0) * 0.25);

	float fade = smoothstep(0.12, 0.32, d.y) * Clouds;
	if (fade > 0.001)
	{
		float2 uv = d.xz / (d.y + 0.25);
		float n0 = SAMPLE_LEVEL(CloudMap, uv * 0.30 + Time * float2(0.0016, 0.0009), 0).r;
		float n1 = SAMPLE_LEVEL(CloudMap, uv * 0.55 - Time * float2(0.0011, 0.0018), 0).r;
		float n = n0 * 0.72 + n1 * 0.38;
		float thick = smoothstep(0.58, 1.05, n);
		float3 cloud = lerp(0.98, float3(0.74, 0.78, 0.86), thick);

		cloud += SunColor * (pow(warm, 4.0) * (1.0 - thick) * 0.25);
		sky = lerp(sky, cloud, smoothstep(0.58, 0.92, n) * fade * 0.9);
	}
	return sky;
}

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float3 d = normalize(WorldFromDepth(input.UV, 0.5) - Eye);
	float3 color = Horizon;

	if (SkyKind == 1.0)
	{
		color = SAMPLE_CUBE(SkyMap, SkyDirection(d), SkyMip).rgb;
		color = (SkyIsLinear > 0.5 ? color : ToLinear(color)) * SkyTint * SkyIntensity;
	}
	else if (SkyKind == 0.0)
		color = Gradient(d);
	return float4(Sane(color), 1.0);
}
