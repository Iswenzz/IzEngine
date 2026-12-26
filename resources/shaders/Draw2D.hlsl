// cb0 starts with the view.
#include "Device.hlsli"

struct Input
{
	float3 Position : POSITION;
	float2 UV : TEXCOORD0;
	float4 Color : COLOR0;
};

struct Varyings
{
	float4 Position : SV_Position;
	float2 UV : TEXCOORD0;
	float4 Color : TEXCOORD1;
};

TEXTURE2D(Picture, 0);

#ifdef VERTEX
Varyings VS(Input input)
{
	Varyings output;
	output.Position = mul(float4x4(cb0[0], cb0[1], cb0[2], cb0[3]), float4(input.Position, 1.0));
	output.UV = input.UV;
	output.Color = input.Color;
	FINISH(output.Position);
	return output;
}
#endif

float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	return SAMPLE(Picture, input.UV) * input.Color;
}
