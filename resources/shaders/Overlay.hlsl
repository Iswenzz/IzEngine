#include "Common.hlsli"

struct Input
{
	float3 Position : POSITION;
	float2 Corner : TEXCOORD0;
	float4 Color : COLOR0;
};

struct Varyings
{
	float4 Position : SV_Position;
	float2 Corner : TEXCOORD0;
	float4 Color : TEXCOORD1;
	float3 World : TEXCOORD2;
};

TEXTURE2D(DepthTarget, 0);

#ifdef VERTEX
Varyings VS(Input input)
{
	Varyings output;
	output.Position = mul(ViewProjection, float4(input.Position, 1.0));
	output.World = input.Position;
	output.Corner = input.Corner;
#ifdef PASS_POINT
	float size = clamp(600.0 / max(length(Eye - input.Position), 1.0), 4.0, 28.0);
	output.Position.xy += input.Corner * size * Texel * output.Position.w;
#endif
	output.Color = input.Color;
	FINISH(output.Position);
	return output;
}
#endif

float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	float4 color = input.Color;

	// cb1[0].x is how much of the hidden parts stays visible.
	float scene = SAMPLE_LEVEL(DepthTarget, PIXEL * Texel, 0).r;
	float own = dot(ViewProjection[2], float4(input.World, 1.0)) / dot(ViewProjection[3], float4(input.World, 1.0));

	// The scene was drawn with a shake of up to half a pixel, so a floor right at the grid is not quite where it seems.
#ifdef PASS_GRID
	float shake = fwidth(own);
#else
	float shake = 0.0;
#endif
	color.a *= own + shake + 1e-7 < scene * (1.0 - 1e-4) ? cb1[0].x : 1.0;
#ifdef PASS_POINT
	float r = dot(input.Corner, input.Corner);
	if (r > 1.0)
		discard;

	color.a *= smoothstep(1.0, 0.6, r) * 0.9;
#endif
#ifdef PASS_GRID
	float2 p = input.World.xz;
	float2 width = max(fwidth(p), 1e-5);
	float2 fine = abs(frac(p - 0.5) - 0.5) / width;
	float2 coarse = abs(frac(p / 10.0 - 0.5) - 0.5) / (width / 10.0);
	float2 wide = abs(frac(p / 100.0 - 0.5) - 0.5) / (width / 100.0);
	float strength = max(width.x, width.y);
	float lines = saturate(1.0 - min(fine.x, fine.y)) * saturate(1.0 - strength * 6.0) * 0.35;

	lines = max(lines, saturate(1.0 - min(coarse.x, coarse.y)) * saturate(1.0 - strength * 0.6) * 0.6);
	lines = max(lines, saturate(1.0 - min(wide.x, wide.y)) * saturate(1.0 - strength * 0.06));

	float2 axis = abs(p) / width;
	if (axis.x < 1.5)
		color.rgb = float3(0.25, 0.45, 0.95);
	else if (axis.y < 1.5)
		color.rgb = float3(0.95, 0.3, 0.3);

	lines = max(lines, saturate(1.5 - min(axis.x, axis.y)) * saturate(1.0 - strength * 0.02));
	color.a *= lines * saturate(1.0 - length(p - Eye.xz) / 2000.0);
#endif
	return color;
}
