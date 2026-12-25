// One source for shader model 5 and 3. Constants are plain float4 arrays with the same numbering in both.
#ifdef SM3
	float4 cb0[80] : register(c0);
	float4 cb1[48] : register(c80);
	float4 cb2[32] : register(c128);
	float4 cb3[60] : register(c160);
	#ifdef VERTEX
		float4 HalfPixel : register(c255);
		#define FINISH(position) position.xy += HalfPixel.xy * position.w
	#endif
	#define TEXTURE2D(name, slot) sampler2D name : register(s##slot)
	#define TEXTURECUBE(name, slot) samplerCUBE name : register(s##slot)
	#define SAMPLE(name, uv) tex2D(name, uv)
	#define SAMPLE_LEVEL(name, uv, mip) tex2Dlod(name, float4(uv, 0.0, mip))
	#define SAMPLE_CUBE(name, direction, mip) texCUBElod(name, float4(direction, mip))
	#define PS_INPUT(T) T input, float2 screenPixel : VPOS
	#define PIXEL (screenPixel + 0.5)
	#define UNROLL [unroll]
#else
	cbuffer Slot0 : register(b0) { float4 cb0[80]; };
	cbuffer Slot1 : register(b1) { float4 cb1[48]; };
	cbuffer Slot2 : register(b2) { float4 cb2[32]; };
	cbuffer Slot3 : register(b3) { float4 cb3[60]; };
	#define FINISH(position)
	#define TEXTURE2D(name, slot) Texture2D name : register(t##slot); SamplerState name##Sampler : register(s##slot)
	#define TEXTURECUBE(name, slot) TextureCube name : register(t##slot); SamplerState name##Sampler : register(s##slot)
	#define SAMPLE(name, uv) name.Sample(name##Sampler, uv)
	#define SAMPLE_LEVEL(name, uv, mip) name.SampleLevel(name##Sampler, uv, mip)
	#define SAMPLE_CUBE(name, direction, mip) name.SampleLevel(name##Sampler, direction, mip)
	#define PS_INPUT(T) T input
	#define PIXEL input.Position.xy
	#define UNROLL [unroll]
#endif
