#include "Common.hlsli"

TEXTURE2D(ColorMap, 0);
TEXTURE2D(DepthTarget, 1);
TEXTURE2D(NormalTarget, 2);

#define BoxToWorld float4x4(cb1[0], cb1[1], cb1[2], cb1[3])
#define WorldToBox float4x4(cb1[4], cb1[5], cb1[6], cb1[7])
#define Tint cb1[8]
#define UVScale cb1[9].xy
#define UVOffset cb1[9].zw

struct BoxVertex
{
	float3 Position : POSITION;
};

struct Varyings
{
	float4 Position : SV_Position;
	float4 Clip : TEXCOORD0;
};

#ifdef VERTEX
Varyings VS(BoxVertex input)
{
	Varyings output;
	output.Position = mul(ViewProjection, mul(BoxToWorld, float4(input.Position, 1.0)));
	output.Clip = output.Position;
	FINISH(output.Position);
	return output;
}
#endif

float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	float2 uv = ClipToUV(input.Clip.xy / input.Clip.w);
	float depth = SAMPLE_LEVEL(DepthTarget, uv, 0).r;
	float3 world = WorldFromDepth(uv, depth);
	float3 local = mul(WorldToBox, float4(world, 1.0)).xyz;

	if (depth <= 0.0 || any(abs(local) > 0.5))
		discard;

	float3 up = normalize(float3(BoxToWorld[0].y, BoxToWorld[1].y, BoxToWorld[2].y));
	float3 normal = SAMPLE_LEVEL(NormalTarget, uv, 0).xyz * 2.0 - 1.0;
	float facing = smoothstep(0.1, 0.4, dot(normal, up));
	float2 at = (local.xz + 0.5) * UVScale + UVOffset;
	float4 color = SAMPLE_LEVEL(ColorMap, at, 0) * Tint;
	return float4(color.rgb, color.a * facing);
}
