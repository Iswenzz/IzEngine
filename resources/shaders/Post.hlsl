#include "Common.hlsli"

TEXTURE2D(Source, 0);
TEXTURE2D(Second, 1);
TEXTURE2D(Third, 2);
TEXTURE2D(Fourth, 3);

#define Option0 cb1[0]
#define Option1 cb1[1]
#define Option2 cb1[2]
#define Option3 cb1[3]

#ifdef PART_EFFECT
TEXTURE2D(SceneDepth, 4);
TEXTURE2D(SceneNormal, 5);

// For effects: the picture as it is so far, how many metres away things are, and which way they face.
float3 PictureAt(float2 uv) { return SAMPLE_LEVEL(Source, uv, 0).rgb; }
float DepthAt(float2 uv) { return LinearDepth(SAMPLE_LEVEL(SceneDepth, uv, 0).r); }
float3 NormalAt(float2 uv) { return SAMPLE_LEVEL(SceneNormal, uv, 0).xyz * 2.0 - 1.0; }
#endif
#if defined(PASS_COMPOSITE) || defined(PASS_EFFECT)
	#include "TonePart.hlsli"
#endif

#ifdef PASS_COPY
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	return SAMPLE_LEVEL(Source, input.UV, 0);
}
#endif

#ifdef PASS_BRIGHT
// Option0: threshold, source texel.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 t = Option0.yz;
	float3 c = SAMPLE_LEVEL(Source, input.UV + t * float2(-1, -1), 0).rgb + SAMPLE_LEVEL(Source, input.UV + t * float2(1, -1), 0).rgb
		+ SAMPLE_LEVEL(Source, input.UV + t * float2(-1, 1), 0).rgb + SAMPLE_LEVEL(Source, input.UV + t * float2(1, 1), 0).rgb;

	c = min(c * 0.25, 1000.0);
	float l = Luminance(c);
	float knee = Option0.x * 0.2 + 1e-4;
	float soft = clamp(l - Option0.x + knee, 0.0, 2.0 * knee);

	soft = soft * soft / (4.0 * knee);
	return float4(c * (max(soft, l - Option0.x) / max(l, 1e-4)), 1.0);
}
#endif

#ifdef PASS_DOWN
// Option0: source texel. Thirteen taps, which keeps small bright things from flickering.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 t = Option0.xy;
	float2 uv = input.UV;
	float3 sum = SAMPLE_LEVEL(Source, uv, 0).rgb * 0.125;

	sum += (SAMPLE_LEVEL(Source, uv + t * float2(-1, -1), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(1, -1), 0).rgb
			   + SAMPLE_LEVEL(Source, uv + t * float2(-1, 1), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(1, 1), 0).rgb) * 0.125;
	sum += (SAMPLE_LEVEL(Source, uv + t * float2(-2, 0), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(2, 0), 0).rgb
			   + SAMPLE_LEVEL(Source, uv + t * float2(0, -2), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(0, 2), 0).rgb) * 0.0625;
	sum += (SAMPLE_LEVEL(Source, uv + t * float2(-2, -2), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(2, -2), 0).rgb
			   + SAMPLE_LEVEL(Source, uv + t * float2(-2, 2), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(2, 2), 0).rgb) * 0.03125;
	return float4(sum, 1.0);
}
#endif

#ifdef PASS_UP
// Option0: source texel.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 t = Option0.xy;
	float2 uv = input.UV;
	float3 sum = SAMPLE_LEVEL(Source, uv, 0).rgb * 4.0;

	sum += (SAMPLE_LEVEL(Source, uv + t * float2(-1, 0), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(1, 0), 0).rgb
			   + SAMPLE_LEVEL(Source, uv + t * float2(0, -1), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(0, 1), 0).rgb) * 2.0;
	sum += SAMPLE_LEVEL(Source, uv + t * float2(-1, -1), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(1, -1), 0).rgb
		+ SAMPLE_LEVEL(Source, uv + t * float2(-1, 1), 0).rgb + SAMPLE_LEVEL(Source, uv + t * float2(1, 1), 0).rgb;
	return float4(sum / 16.0, 0.0);
}
#endif

#ifdef PASS_LOGLUM
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float3 c = SAMPLE_LEVEL(Source, input.UV, 0).rgb;
	return log2(clamp(Luminance(c), 1e-4, 1e4));
}
#endif

#ifdef PASS_ADAPT
// Option0: seconds since the last frame, highest mip of the source, whether there is an earlier value.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float wanted = exp2(SAMPLE_LEVEL(Source, float2(0.5, 0.5), Option0.y).r);
	float before = SAMPLE_LEVEL(Second, float2(0.5, 0.5), 0).r;
	float speed = wanted > before ? 3.0 : 1.2;
	return Option0.z > 0.5 ? lerp(before, wanted, 1.0 - exp(-Option0.x * speed)) : wanted;
}
#endif

#ifdef PASS_TAA
// Source is this frame, Second the last result, Third how far each pixel moved, Fourth the depth.
float3 ToYCoCg(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 FromYCoCg(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
float3 Tame(float3 c) { return c / (1.0 + Luminance(c)); }
float3 Untame(float3 c) { return c / max(1.0 - Luminance(c), 1e-3); }

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 uv = input.UV;
	float3 center = ToYCoCg(Tame(SAMPLE_LEVEL(Source, uv, 0).rgb));
	float3 mean = center, square = center * center;
	float nearest = SAMPLE_LEVEL(Fourth, uv, 0).r;
	float2 from = 0.0;

	UNROLL for (int i = 0; i < 9; i++)
	{
		if (i == 4)
			continue;

		float2 offset = float2(i % 3 - 1, i / 3 - 1);
		float3 c = ToYCoCg(Tame(SAMPLE_LEVEL(Source, uv + offset * Texel, 0).rgb));

		mean += c;
		square += c * c;

		float depth = SAMPLE_LEVEL(Fourth, uv + offset * Texel, 0).r;
		if (depth > nearest)
		{
			nearest = depth;
			from = offset;
		}
	}
	mean /= 9.0;

	float3 spread = sqrt(max(square / 9.0 - mean * mean, 0.0)) * 1.25;

	float2 moved;
	if (nearest <= 0.0)
	{
		// The sky writes no motion of its own: turn it with the camera.
		float4 before = mul(PreviousViewProjection, float4(WorldFromDepth(uv, 1e-6), 1.0));
		moved = uv - ClipToUV(before.xy / before.w) - Jitter * float2(0.5, -0.5);
	}
	else
		moved = SAMPLE_LEVEL(Third, uv + from * Texel, 0).rg;

	float2 last = uv - moved;
	if (Option0.x < 0.5 || any(last != saturate(last)))
		return float4(SAMPLE_LEVEL(Source, uv, 0).rgb, 1.0);

	float2 at = last * Resolution;
	float2 middle = floor(at - 0.5) + 0.5;
	float2 f = at - middle;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
	float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
	float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
	float2 w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2;
	float2 t0 = (middle - 1.0) * Texel, t3 = (middle + 2.0) * Texel, t12 = (middle + w2 / w12) * Texel;
	float4 history = float4(SAMPLE_LEVEL(Second, float2(t12.x, t0.y), 0).rgb, 1.0) * (w12.x * w0.y);

	history += float4(SAMPLE_LEVEL(Second, float2(t0.x, t12.y), 0).rgb, 1.0) * (w0.x * w12.y);
	history += float4(SAMPLE_LEVEL(Second, t12, 0).rgb, 1.0) * (w12.x * w12.y);
	history += float4(SAMPLE_LEVEL(Second, float2(t3.x, t12.y), 0).rgb, 1.0) * (w3.x * w12.y);
	history += float4(SAMPLE_LEVEL(Second, float2(t12.x, t3.y), 0).rgb, 1.0) * (w12.x * w3.y);

	float3 old = ToYCoCg(Tame(max(history.rgb / history.a, 0.0)));
	old = clamp(old, mean - spread, mean + spread);
	float weight = lerp(0.06, 0.25, saturate(length(moved * Resolution) / 24.0));
	return float4(max(Untame(FromYCoCg(lerp(old, center, max(weight, Option0.y)))), 0.0), 1.0);
}
#endif

#ifdef PASS_COMPOSITE
// Source the scene, Second bloom, Third the measured brightness.
// Option0: bloom, exposure, vignette, tone curve. Option1: tint and whether to adapt.
// Option2: brightness, contrast, saturation, hue. Option3: occlusion over everything, as the older look had it.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float3 c = SAMPLE_LEVEL(Source, input.UV, 0).rgb;
	c += SAMPLE_LEVEL(Second, input.UV, 0).rgb * Option0.x;
	c *= Option0.y;

	if (Option1.w > 0.5)
		c *= clamp(0.18 / max(SAMPLE_LEVEL(Third, float2(0.5, 0.5), 0).r, 1e-3), 0.05, 16.0);
	if (Option0.w > 0.5)
		c = TONE_CURVE(c);

	c *= lerp(1.0, Option1.rgb, 0.35);
	if (abs(Option2.w) > 1e-4)
	{
		float s, n;
		sincos(Option2.w, s, n);
		float3 k = 0.57735;
		c = c * n + cross(k, c) * s + k * (dot(k, c) * (1.0 - n));
	}
	c = lerp(Luminance(c), c, 1.0 + Option2.z);
	c = (c - 0.5) * (1.0 + Option2.y) + 0.5 + Option2.x;

	float2 q = input.UV - 0.5;
	c *= pow(saturate(1.0 - dot(q, q) * 0.35 * Option0.z), 0.9);
	c = ToGamma(c);
#ifdef EFFECTS_APPLIED
	c = EFFECTS_APPLIED(c, input.UV);
#endif

	if (Option3.x > 0.5)
		c += (Noise(PIXEL) - 0.5) / 255.0;
	return float4(saturate(c), 1.0);
}
#endif

#ifdef PASS_EFFECT
#ifndef EFFECT_DRAW
	#define EFFECT_DRAW(uv) SAMPLE_LEVEL(Source, uv, 0).rgb
#endif

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float3 c = EFFECT_DRAW(input.UV);
#ifdef EFFECTS_APPLIED
	c = EFFECTS_APPLIED(c, input.UV);
#endif
	return float4(saturate(c), 1.0);
}
#endif

#ifdef PASS_FXAA
float Luma(float2 uv) { return dot(SAMPLE_LEVEL(Source, uv, 0).rgb, float3(0.299, 0.587, 0.114)); }

float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 uv = input.UV;
	float3 middle = SAMPLE_LEVEL(Source, uv, 0).rgb;
	float M = dot(middle, float3(0.299, 0.587, 0.114));
	float N = Luma(uv - float2(0, Texel.y)), S = Luma(uv + float2(0, Texel.y));
	float E = Luma(uv + float2(Texel.x, 0)), W = Luma(uv - float2(Texel.x, 0));
	float low = min(M, min(min(N, S), min(E, W))), high = max(M, max(max(N, S), max(E, W)));
	float range = high - low;

	if (range < max(0.0312, high * 0.125))
		return float4(middle, 1.0);

	float NW = Luma(uv - Texel), SE = Luma(uv + Texel);
	float NE = Luma(uv + float2(Texel.x, -Texel.y)), SW = Luma(uv + float2(-Texel.x, Texel.y));
	float horizontal = abs(NW + SW - 2.0 * W) + abs(N + S - 2.0 * M) * 2.0 + abs(NE + SE - 2.0 * E);
	float vertical = abs(NW + NE - 2.0 * N) + abs(W + E - 2.0 * M) * 2.0 + abs(SW + SE - 2.0 * S);
	bool across = horizontal >= vertical;

	float before = across ? N : W, after = across ? S : E;
	float gradientBefore = before - M, gradientAfter = after - M;
	bool first = abs(gradientBefore) >= abs(gradientAfter);
	float scaled = 0.25 * max(abs(gradientBefore), abs(gradientAfter));
	float stride = (across ? Texel.y : Texel.x) * (first ? -1.0 : 1.0);
	float average = 0.5 * ((first ? before : after) + M);

	float2 at = uv + (across ? float2(0.0, stride * 0.5) : float2(stride * 0.5, 0.0));
	float2 along = across ? float2(Texel.x, 0.0) : float2(0.0, Texel.y);
	float2 a = at - along, b = at + along;
	float endA = Luma(a) - average, endB = Luma(b) - average;
	bool doneA = abs(endA) >= scaled, doneB = abs(endB) >= scaled;
	static const float strides[10] = { 1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 4.0 };

	UNROLL for (int i = 0; i < 10; i++)
	{
		if (!doneA)
		{
			a -= along * strides[i];
			endA = Luma(a) - average;
			doneA = abs(endA) >= scaled;
		}
		if (!doneB)
		{
			b += along * strides[i];
			endB = Luma(b) - average;
			doneB = abs(endB) >= scaled;
		}
	}
	float toA = across ? uv.x - a.x : uv.y - a.y, toB = across ? b.x - uv.x : b.y - uv.y;
	bool nearA = toA < toB;
	bool right = ((nearA ? endA : endB) < 0.0) != (M < average);
	float shift = right ? 0.5 - min(toA, toB) / (toA + toB) : 0.0;
	float mean = (2.0 * (N + S + E + W) + NW + NE + SW + SE) / 12.0;
	float lone = saturate(abs(mean - M) / range);

	lone = (3.0 - 2.0 * lone) * lone * lone;
	shift = max(shift, lone * lone * 0.75);
	uv += across ? float2(0.0, shift * stride) : float2(shift * stride, 0.0);
	return float4(SAMPLE_LEVEL(Source, uv, 0).rgb, 1.0);
}
#endif

#ifdef PASS_FARTHEST
// The farthest of four, so a box behind it is behind all of them. Option0: source texel.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float2 t = Option0.xy;
	float a = min(SAMPLE_LEVEL(Source, input.UV + t * float2(-0.5, -0.5), 0).r, SAMPLE_LEVEL(Source, input.UV + t * float2(0.5, -0.5), 0).r);
	float b = min(SAMPLE_LEVEL(Source, input.UV + t * float2(-0.5, 0.5), 0).r, SAMPLE_LEVEL(Source, input.UV + t * float2(0.5, 0.5), 0).r);
	return min(a, b);
}
#endif

#ifdef PASS_OUTLINE
// Source is white where something chosen stands. Option0: colour. Option1: width in pixels.
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	float here = SAMPLE_LEVEL(Source, input.UV, 0).r;
	float around = 0.0;

	UNROLL for (int i = 0; i < 12; i++)
	{
		float s, c;
		sincos(i * 0.5235988, s, c);
		around = max(around, SAMPLE_LEVEL(Source, input.UV + float2(c, s) * Texel * Option1.x, 0).r);
	}
	return float4(Option0.rgb, Option0.a * saturate(around - here) + here * Option1.y);
}
#endif

#ifdef PASS_MIRROR
float4 PS(PS_INPUT(ScreenVaryings)) : SV_Target0
{
	return SAMPLE_LEVEL(Source, float2(1.0 - input.UV.x, input.UV.y), 0);
}
#endif
