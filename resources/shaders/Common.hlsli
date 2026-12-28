#include "Device.hlsli"

#define ViewProjection float4x4(cb0[0], cb0[1], cb0[2], cb0[3])
#define InverseViewProjection float4x4(cb0[4], cb0[5], cb0[6], cb0[7])
#define PreviousViewProjection float4x4(cb0[8], cb0[9], cb0[10], cb0[11])
#define View float4x4(cb0[12], cb0[13], cb0[14], cb0[15])
#define Projection float4x4(cb0[16], cb0[17], cb0[18], cb0[19])
#define Eye cb0[20].xyz
#define Time cb0[20].w
#define Resolution cb0[21].xy
#define Texel cb0[21].zw
#define Near cb0[22].x
#define Far cb0[22].y
#define IgnoreBake cb0[22].z
#define Capturing cb0[22].w
#define SunDirection cb0[23].xyz
#define SunIntensity cb0[23].w
#define SunColor cb0[24].xyz
#define SunShadows cb0[24].w
#define AmbientSky cb0[25].xyz
#define SkyLight cb0[25].w
#define AmbientGround cb0[26].xyz
#define ProbeCount cb0[26].w
#define FogColor cb0[27].xyz
#define FogDensity cb0[27].w
#define FogTop cb0[28].xyz
#define FogStart cb0[28].w
#define FogHeight cb0[29].x
#define FogFalloff cb0[29].y
#define FogEnabled cb0[29].z
#define OcclusionEnabled cb0[29].w
#define Horizon cb0[30].xyz
#define SkyKind cb0[30].w
#define Zenith cb0[31].xyz
#define SkyIntensity cb0[31].w
#define SkyTint cb0[32].xyz
#define SkyRotation cb0[32].w
#define WaterColor cb0[33].xyz
#define WaterLevel cb0[33].w
#define Jitter cb0[34].xy
#define NoiseShift cb0[34].z
#define TimeBefore cb0[34].w
#define ShadowTexel cb0[35].x
#define CascadeCount cb0[35].y
#define Clouds cb0[35].z
#define SkyMips cb0[35].w
#define ClusterCount cb0[36].xyz
#define LightCount cb0[36].w
#define ClusterScale cb0[37].x
#define ClusterBias cb0[37].y
#define PlainAmbient cb0[37].zw
#define CascadeMatrix(i) float4x4(cb0[38 + (i) * 4], cb0[39 + (i) * 4], cb0[40 + (i) * 4], cb0[41 + (i) * 4])
#define CascadeSize(i) cb0[54 + (i)]

static const float PI = 3.14159265359;

// How a surface answers light, as kept in the normal target's two spare bits.
static const float MODEL_STANDARD = 0.0;
static const float MODEL_BAKED = 1.0;
static const float MODEL_FOLIAGE = 2.0;
static const float MODEL_UNLIT = 3.0;

// Which set of constants the older games' surfaces use, as kept in the colour target's alpha.
static const float STYLE_PHYSICAL = 0.0;
static const float STYLE_CLASSIC = 1.0;
static const float STYLE_TERRAIN = 2.0;

float3 ToLinear(float3 color) { return pow(max(color, 0.0), 2.2); }
float3 ToGamma(float3 color) { return pow(max(color, 0.0), 1.0 / 2.2); }
float Luminance(float3 color) { return dot(color, float3(0.2126, 0.7152, 0.0722)); }
// Black for NaN, which glow and earlier frames would spread. isnan may be optimised away.
float3 Sane(float3 color) { return dot(abs(color), 1.0) < 1e30 ? clamp(color, 0.0, 60000.0) : 0.0; }
float2 ClipToUV(float2 clip) { return clip * float2(0.5, -0.5) + 0.5; }
float2 UVToClip(float2 uv) { return uv * float2(2.0, -2.0) + float2(-1.0, 1.0); }

// Interleaved gradient noise.
float Noise(float2 pixel)
{
	pixel += NoiseShift * 5.588238;
	return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

float3 WorldFromDepth(float2 uv, float depth)
{
	float4 world = mul(InverseViewProjection, float4(UVToClip(uv), depth, 1.0));
	return world.xyz / world.w;
}

// Metres in front of the camera, from the reversed depth.
float LinearDepth(float depth)
{
	return Near * Far / max(Near + depth * (Far - Near), 1e-6);
}

// Relative to the eye, which stays precise however far from the origin the camera is.
float3 FromEye(float2 uv, float depth)
{
	float ahead = LinearDepth(depth);
	float2 clip = UVToClip(uv) + float2(Projection[0][2], Projection[1][2]);
	return mul(float3(clip * ahead / float2(Projection[0][0], Projection[1][1]), -ahead), (float3x3)View);
}

float3 FlatNormal(float3 fromEye, float3 normal)
{
	float3 plane = cross(ddy(fromEye), ddx(fromEye));
	float size = dot(plane, plane);

	plane *= (dot(plane, normal) < 0.0 ? -1.0 : 1.0) * rsqrt(max(size, 1e-30));
	return dot(plane, normal) > 0.7 ? plane : normal;
}

// Rotated about its own up axis and mirrored: cube space is left handed and the world is not.
float3 SkyDirection(float3 direction)
{
	float s, c;
	sincos(SkyRotation, s, c);
	return float3(-(c * direction.x + s * direction.z), direction.y, c * direction.z - s * direction.x);
}

// Amount in alpha.
float4 FogAt(float3 world, float cap)
{
	if (FogEnabled < 0.5)
		return 0.0;

	float3 toPoint = world - Eye;
	float distance = length(toPoint);
	float3 direction = toPoint / max(distance, 1e-6);
	float amount = 1.0 - exp(-max(distance - FogStart, 0.0) * FogDensity);
	float height = exp(-max(world.y - FogHeight, 0.0) * FogFalloff);

	amount = min(saturate(amount * lerp(0.55, 1.0, height)), cap);
	float up = pow(saturate(direction.y * 0.5 + 0.5), 0.7);
	float sun = pow(max(dot(direction, SunDirection), 0.0), 8.0);
	return float4(lerp(FogColor, FogTop, up) + SunColor * (sun * 0.5), amount);
}

float3 ApplyFog(float3 color, float3 world, float cap)
{
	float4 fog = FogAt(world, cap);
	return lerp(color, fog.rgb, fog.a);
}

struct ScreenVertex
{
	float2 Position : POSITION;
};

struct ScreenVaryings
{
	float4 Position : SV_Position;
	float2 UV : TEXCOORD0;
};

#ifdef VERTEX
// Depth 0 is the far end, so a full-screen pass can keep to what nothing was drawn on.
ScreenVaryings ScreenVS(ScreenVertex input)
{
	ScreenVaryings output;
	output.Position = float4(input.Position, 0.0, 1.0);
	output.UV = ClipToUV(input.Position);
	FINISH(output.Position);
	return output;
}
#endif
