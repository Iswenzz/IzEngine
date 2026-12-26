#include "Common.hlsli"

TEXTURE2D(DepthTarget, 0);

#define Radius cb1[0].x
#define Bias cb1[0].y
#define Power cb1[0].z
#define Strength cb1[0].w
#define Step cb1[1].xy
#define Full cb1[1].zw
#define Kernel(i) cb1[2 + (i)].xyz

// Half size pixels lie on the corner of four full ones, where each card rounds its own way: the first is meant.
float2 Whole(float2 uv, float2 texel)
{
	return (floor(uv / texel - 0.25) + 0.5) * texel;
}

float3 ViewAt(float2 uv)
{
	float depth = LinearDepth(SAMPLE_LEVEL(DepthTarget, uv, 0).r);
	float2 clip = UVToClip(uv) - Jitter;
	return float3(clip.x * depth / Projection[0][0], clip.y * depth / Projection[1][1], -depth);
}

#ifdef PASS_GATHER
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 here = Whole(input.UV, Step);
	if (SAMPLE_LEVEL(DepthTarget, here, 0).r <= 0.0)
		return 1.0;

	float3 P = ViewAt(here);
	float3 right = ViewAt(here + float2(Step.x, 0.0)) - P, left = P - ViewAt(here - float2(Step.x, 0.0));
	float3 down = ViewAt(here + float2(0.0, Step.y)) - P, up = P - ViewAt(here - float2(0.0, Step.y));
	float3 dx = abs(right.z) < abs(left.z) ? right : left;
	float3 dy = abs(down.z) < abs(up.z) ? down : up;
	float3 N = normalize(cross(dy, dx));

	float s, c;
	sincos(Noise(PIXEL) * 6.2831853, s, c);
	float3 random = float3(c, s, 0.0);
	float3 T = normalize(random - N * dot(random, N) + 1e-5);
	float3 B = cross(N, T);
	float hidden = 0.0;

	UNROLL for (int i = 0; i < 16; i++)
	{
		float3 kernel = Kernel(i);
		float3 at = P + (T * kernel.x + B * kernel.y + N * kernel.z) * Radius;
		float2 uv = ClipToUV(float2(at.x * Projection[0][0], at.y * Projection[1][1]) / max(-at.z, 1e-3) + Jitter);
		float seen = ViewAt(uv).z;
		float near = smoothstep(0.0, 1.0, Radius / max(abs(P.z - seen), 1e-4));
		hidden += (seen >= at.z + Bias ? 1.0 : 0.0) * near * (all(uv == saturate(uv)) ? 1.0 : 0.0);
	}
	return pow(saturate(1.0 - hidden / 16.0 * Strength), Power);
}
#endif

#ifdef PASS_BLUR
TEXTURE2D(Source, 1);

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float center = LinearDepth(SAMPLE_LEVEL(DepthTarget, Whole(input.UV, Full), 0).r);
	float sum = 0.0, total = 0.0;

	UNROLL for (int x = -2; x <= 2; x++)
	{
		UNROLL for (int y = -2; y <= 2; y++)
		{
			float2 uv = input.UV + float2(x, y) * Step;
			float depth = LinearDepth(SAMPLE_LEVEL(DepthTarget, Whole(uv, Full), 0).r);
			float weight = 1.0 / (1e-3 + abs(depth - center) / max(center * 0.02, 1e-3));

			weight = min(weight, 4.0) * (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
			sum += SAMPLE_LEVEL(Source, uv, 0).r * weight;
			total += weight;
		}
	}
	return sum / total;
}
#endif
