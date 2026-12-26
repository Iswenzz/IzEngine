#include "Common.hlsli"

TEXTURECUBE(Captured, 0);

#define Face cb1[0].x
#define Roughness cb1[0].y
#define CapturedSize cb1[0].z
#define CapturedMips cb1[0].w

float3 FaceDirection(float2 uv)
{
	float2 p = uv * 2.0 - 1.0;
	float3 d;

	if (Face < 0.5)
		d = float3(1.0, -p.y, -p.x);
	else if (Face < 1.5)
		d = float3(-1.0, -p.y, p.x);
	else if (Face < 2.5)
		d = float3(p.x, 1.0, p.y);
	else if (Face < 3.5)
		d = float3(p.x, -1.0, -p.y);
	else if (Face < 4.5)
		d = float3(p.x, -p.y, 1.0);
	else
		d = float3(-p.x, -p.y, -1.0);
	return normalize(d);
}

// Spread evenly over the square without bit tricks, which shader model 3 does not have.
float2 Sequence(float i, float count)
{
	return float2((i + 0.5) / count, frac((i + 0.5) * 0.61803398875));
}

float3x3 Frame(float3 n)
{
	float3 up = abs(n.y) < 0.99 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
	float3 t = normalize(cross(up, n));
	return float3x3(t, cross(n, t), n);
}

#define SAMPLES 64

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float3 n = FaceDirection(input.UV);
	float3x3 frame = Frame(n);
	float3 sum = 0.0;
	float total = 0.0;
	float texelAngle = 4.0 * PI / (6.0 * CapturedSize * CapturedSize);
#ifdef SM3
	UNROLL
#else
	[loop]
#endif
	for (int i = 0; i < SAMPLES; i++)
	{
		float2 u = Sequence(i, SAMPLES);
		float s, c;

		sincos(u.y * 2.0 * PI, s, c);
#ifdef PASS_IRRADIANCE
		float high = sqrt(1.0 - u.x);
		float flat = sqrt(u.x);
		float3 l = mul(float3(c * flat, s * flat, high), frame);
		float pdf = high / PI;
		float weight = 1.0;
#else
		float a = Roughness * Roughness;
		float a2 = a * a;
		float high = sqrt((1.0 - u.x) / (1.0 + (a2 - 1.0) * u.x));
		float flat = sqrt(saturate(1.0 - high * high));
		float3 h = mul(float3(c * flat, s * flat, high), frame);
		float3 l = 2.0 * dot(n, h) * h - n;
		float weight = saturate(dot(n, l));
		float d = (high * a2 - high) * high + 1.0;
		float pdf = a2 / (PI * d * d) * 0.25;
#endif
		float mip = 0.5 * log2(1.0 / (SAMPLES * pdf + 1e-6) / texelAngle) + 1.0;
		sum += SAMPLE_CUBE(Captured, l, clamp(mip, 0.0, CapturedMips - 1.0)).rgb * weight;
		total += weight;
	}
	return float4(sum / max(total, 1e-4), 1.0);
}
