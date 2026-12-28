// Every mesh in every pass. PASS_GBUFFER, PASS_FORWARD, PASS_DEPTH, PASS_ID, PASS_FLAT; TERRAIN and CUTOUT.
// With PART_SURFACE a shader of the material's own has its say, see SurfacePart.hlsli.
#ifdef PASS_FORWARD
	#include "Lighting.hlsli"
#else
	#include "Common.hlsli"
#endif

#define Tint cb1[0]
#define Emissive cb1[1].xyz
#define Cutoff cb1[1].w
#define Metallic cb1[2].x
#define RoughnessFactor cb1[2].y
#define SpecularFactor cb1[2].z
#define NormalScale cb1[2].w
#define UVScale cb1[3].xy
#define UVOffset cb1[3].zw
#define OcclusionStrength cb1[4].x
#define MaskSoftness cb1[4].y
#define HasMask cb1[4].z
#define Brightness cb1[4].w
#define HasNormal cb1[5].x
#define HasSurface cb1[5].y
#define HasEmissive cb1[5].z
#define HasSecond cb1[5].w
#define HasLightMap cb1[6].x
#define LightMapOnUV2 cb1[6].y
#define ColorIsLight cb1[6].z
#define Shading cb1[6].w
#define LayerScale01 cb1[7]
#define LayerScale23 cb1[8]
#define LightMapScale cb1[9].xy
#define Classic cb1[9].z
#define BlendKind cb1[9].w
#define FlatColor cb1[10]
#define FlatHides cb1[11].x
#define LightModel cb1[11].y

struct VertexInput
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 UV : TEXCOORD0;
	float2 UV2 : TEXCOORD1;
	float4 Color : COLOR0;
#ifdef BAKED_INSTANCE
	float4 Bake : COLOR1;
#endif
	float4 World0 : TEXCOORD2;
	float4 World1 : TEXCOORD3;
	float4 World2 : TEXCOORD4;
	float4 Before0 : TEXCOORD5;
	float4 Before1 : TEXCOORD6;
	float4 Before2 : TEXCOORD7;
	float4 Extra : TEXCOORD8;
};

struct Varyings
{
	float4 Position : SV_Position;
	float4 UV : TEXCOORD0;
	float3 World : TEXCOORD1;
	float3 Normal : TEXCOORD2;
	float4 Color : TEXCOORD3;
#if defined(PASS_GBUFFER) && !defined(SM3)
	float4 Now : TEXCOORD4;
	float4 Before : TEXCOORD5;
#endif
#ifdef PASS_ID
	nointerpolation float4 Id : TEXCOORD6;
#endif
#ifdef PART_SURFACE
	float4 Custom : TEXCOORD7;
#endif
};

// A material's own shader is one text for both stages, so what it may call has to be there in both.
#if defined(PIXEL_STAGE) || defined(PART_SURFACE)

#ifdef TERRAIN
	TEXTURE2D(Layer0, 0);
	TEXTURE2D(Layer1, 1);
	TEXTURE2D(Layer2, 2);
	TEXTURE2D(Layer3, 3);
#else
	TEXTURE2D(ColorMap, 0);
	TEXTURE2D(NormalMap, 1);
	TEXTURE2D(SurfaceMap, 2);
	TEXTURE2D(EmissiveMap, 3);
	TEXTURE2D(SecondMap, 4);
	TEXTURE2D(MaskMap, 5);
#endif
TEXTURE2D(LightMap, 6);

struct Material
{
	float3 Color; // In the space the games drew in; the light multiplies it there.
	float Alpha;
	float3 Bake;
	float3 Normal;
	float3 F0;
	float Metal;
	float Rough;
	float Occlusion;
	float3 Emission;
	float Model;
	float Style;
	float Custom; // For the lighting, which finds it in Surface.Custom.
};

#ifdef TERRAIN
float3 Triplanar(float3 weights, float3 world, float3 x, float3 y, float3 z)
{
	return ToLinear(x) * weights.x + ToLinear(y) * weights.y + ToLinear(z) * weights.z;
}

Material Standard(Varyings input)
{
	Material m;
	float3 normal = normalize(input.Normal);
	float3 sides = max(abs(normal) - 0.2, 0.0);

	sides /= sides.x + sides.y + sides.z + 1e-5;
	float4 layers = input.Color;
	float total = dot(layers, 1.0);

	layers = total > 1e-4 ? layers / total : float4(1.0, 0.0, 0.0, 0.0);
	float3 w = input.World;
	float2 s0 = LayerScale01.xy, s1 = LayerScale01.zw, s2 = LayerScale23.xy, s3 = LayerScale23.zw;
	float3 color = Triplanar(sides, w, SAMPLE(Layer0, w.zy * s0).rgb, SAMPLE(Layer0, w.xz * s0).rgb, SAMPLE(Layer0, w.xy * s0).rgb) * layers.x;

	color += Triplanar(sides, w, SAMPLE(Layer1, w.zy * s1).rgb, SAMPLE(Layer1, w.xz * s1).rgb, SAMPLE(Layer1, w.xy * s1).rgb) * layers.y;
	color += Triplanar(sides, w, SAMPLE(Layer2, w.zy * s2).rgb, SAMPLE(Layer2, w.xz * s2).rgb, SAMPLE(Layer2, w.xy * s2).rgb) * layers.z;
	color += Triplanar(sides, w, SAMPLE(Layer3, w.zy * s3).rgb, SAMPLE(Layer3, w.xz * s3).rgb, SAMPLE(Layer3, w.xy * s3).rgb) * layers.w;
	m.Color = ToGamma(color);
	m.Alpha = 1.0;
	m.Bake = HasLightMap > 0.5 && IgnoreBake < 0.5 ? SAMPLE(LightMap, input.UV.xy * LightMapScale).rgb : 1.0;
	m.Normal = normal;
	m.F0 = 0.035;
	m.Metal = 0.0;
	m.Rough = 0.85;
	m.Occlusion = 1.0;
	m.Emission = 0.0;
	m.Model = MODEL_STANDARD;
	m.Style = STYLE_TERRAIN;
	m.Custom = 1.0;
	return m;
}
#else
// The bumps of a normal map, turned to the surface by the screen's own derivatives: these files have no tangents.
float3 Bumped(float3 normal, float3 world, float2 uv)
{
	float3 dp1 = ddx(world), dp2 = ddy(world);
	float2 duv1 = ddx(uv), duv2 = ddy(uv);
	float3 perp2 = cross(dp2, normal), perp1 = cross(normal, dp1);
	float3 T = perp2 * duv1.x + perp1 * duv2.x;
	float3 B = perp2 * duv1.y + perp1 * duv2.y;
	float frame = max(dot(T, T), dot(B, B));
	float4 texel = SAMPLE(NormalMap, uv);
	float3 bump = texel.xyz * 2.0 - 1.0;

	if (Classic > 0.5)
	{
		float chroma = abs(texel.r - texel.g) + abs(texel.g - texel.b);
		if (frame <= 1e-10 || chroma <= 0.03 || length(bump) <= 0.5)
			return normal;
	}
	else
	{
		bump.xy *= NormalScale;
		bump.z = sqrt(saturate(1.0 - dot(bump.xy, bump.xy)));

		if (frame <= 1e-16)
			return normal;
	}
	bump = normalize(bump);

	// Both axes point the wrong way where the screen's own two are left handed as seen from the surface.
	float scale = rsqrt(frame) * (dot(cross(dp1, dp2), normal) < 0.0 ? -1.0 : 1.0);
	float3 mapped = T * (scale * bump.x) + B * (scale * bump.y);
	return normalize(mapped + normal * bump.z);
}

Material Standard(Varyings input)
{
	Material m;
	float2 uv = input.UV.xy;
	float4 color = SAMPLE(ColorMap, uv);
	float cut = color.a;
	float3 light = 1.0;

	m.Alpha = color.a * input.Color.a;
	if (HasSecond > 0.5)
	{
		// The vertex's alpha says which of two layers shows, not how solid the surface is.
		float weight = input.Color.a;
		if (HasMask > 0.5)
		{
			float2 mask = SAMPLE(MaskMap, uv).gr;
			float band = mask.y * MaskSoftness + 2e-3;
			weight = 1.0 - smoothstep(mask.x - band, mask.x + band, 1.0 - weight);
		}
		color = lerp(SAMPLE(SecondMap, uv), color, weight);
		m.Alpha = color.a;
	}
	m.Alpha *= Tint.a;

#ifdef CUTOUT
	if ((cut * Tint.a - Cutoff) / max(fwidth(cut * Tint.a), 1e-3) + 0.5 < 0.5)
		discard;
#endif

	bool baked = Shading == 1.0 && IgnoreBake < 0.5;
	m.Color = color.rgb * Tint.rgb;
	if (ColorIsLight > 0.5)
		light = input.Color.rgb * Brightness;
	else
		m.Color *= input.Color.rgb;
	if (HasLightMap > 0.5)
		light *= SAMPLE(LightMap, LightMapOnUV2 > 0.5 ? input.UV.zw : uv).rgb;

	m.Bake = baked ? light : 1.0;

	float3 normal = normalize(input.Normal);
	float3 toEye = Eye - input.World;

	normal = dot(normal, toEye) < 0.0 ? -normal : normal;
	if (HasNormal > 0.5)
		normal = Bumped(normal, input.World, uv);

	m.Normal = normal;

	float3 base = ToLinear(m.Color);
	m.Metal = Metallic;
	m.Rough = RoughnessFactor;
	m.Occlusion = 1.0;
	m.Emission = Emissive;

	if (HasEmissive > 0.5)
		m.Emission *= ToLinear(SAMPLE(EmissiveMap, uv).rgb);

	m.Model = Shading == 2.0 ? MODEL_FOLIAGE : MODEL_STANDARD;
	if (Classic > 0.5)
	{
		m.Style = STYLE_CLASSIC;
		m.F0 = 0.04;
		m.Rough = clamp(0.75 - dot(base, float3(0.299, 0.587, 0.114)) * 0.25, 0.35, 0.9);

		if (HasSurface > 0.5)
		{
			float4 gloss = SAMPLE(SurfaceMap, uv);
			m.F0 = clamp(ToLinear(gloss.rgb), 0.02, 0.9);
			m.Rough = clamp(1.0 - gloss.a * 0.85, 0.2, 0.95);
		}
	}
	else
	{
		m.Style = STYLE_PHYSICAL;
		if (HasSurface > 0.5)
		{
			float3 surface = SAMPLE(SurfaceMap, uv).rgb;
			m.Occlusion = lerp(1.0, surface.r, OcclusionStrength);
			m.Rough *= surface.g;
			m.Metal *= surface.b;
		}
		m.Rough = max(m.Rough, 0.045);
		m.F0 = lerp(0.08 * SpecularFactor, base, m.Metal);
	}
	if (baked)
		m.Model = MODEL_BAKED;
	else if (Shading == 3.0)
	{
		m.Model = MODEL_UNLIT;
		m.Emission += base;
	}
	m.Custom = 1.0;
	return m;
}
#endif

#endif

#ifdef PART_SURFACE
	#include "SurfacePart.hlsli"
#endif
#ifndef SURFACE_READ
	#define SURFACE_READ Standard
#endif

#ifdef VERTEX
Varyings VS(VertexInput input)
{
	Varyings output;
	float4 local = float4(input.Position, 1.0);
	float3 world = float3(dot(input.World0, local), dot(input.World1, local), dot(input.World2, local));

	output.Position = mul(ViewProjection, float4(world, 1.0));
#ifdef SKY
	world += Eye;
	output.Position = mul(ViewProjection, float4(world, 1.0));
	output.Position.z = 0.0;
#endif
	output.World = world;

	// The cofactors of the upper 3x3: right for uneven and mirrored scales alike.
	float3 a = input.World0.xyz, b = input.World1.xyz, c = input.World2.xyz;
	float3 normal = float3(dot(cross(b, c), input.Normal), dot(cross(c, a), input.Normal), dot(cross(a, b), input.Normal));

	normal *= dot(a, cross(b, c)) < 0.0 ? -1.0 : 1.0;
	output.Normal = dot(normal, normal) > 1e-24 ? normalize(normal) : float3(0.0, 1.0, 0.0);
#ifdef SURFACE_MOVE
	SURFACE_MOVE(world, output.Normal, input, Time);
	output.World = world;
	output.Position = mul(ViewProjection, float4(world, 1.0));
	#ifdef SKY
		output.Position.z = 0.0;
	#endif
#endif
	output.UV = float4(input.UV * UVScale + UVOffset, input.UV2);
	output.Color = input.Color;
#ifdef BAKED_INSTANCE
	output.Color.rgb = input.Bake.rgb;
#endif
#if defined(PASS_GBUFFER) && !defined(SM3)
	float3 before = float3(dot(input.Before0, local), dot(input.Before1, local), dot(input.Before2, local));
	#ifdef SURFACE_MOVE
		float3 turned = output.Normal;
		SURFACE_MOVE(before, turned, input, TimeBefore);
	#endif
	output.Now = output.Position;
	output.Before = mul(PreviousViewProjection, float4(before, 1.0));
#endif
#ifdef PASS_ID
	output.Id = input.Extra;
#endif
#ifdef PART_SURFACE
	output.Custom = 0.0;
#endif
#ifdef SURFACE_VERTEX
	SURFACE_VERTEX(output, input);
	#if defined(PASS_GBUFFER) && !defined(SM3)
		output.Now = output.Position;
	#endif
#endif
	FINISH(output.Position);
	return output;
}
#endif

#ifdef PIXEL_STAGE
// What a hole is made of is decided before anything else is looked up.
void CutAway(Varyings input)
{
#ifdef SURFACE_CUT
	if (SURFACE_CUT(input))
		discard;
#endif
}

#ifdef PASS_GBUFFER
struct Targets
{
	float4 Color : SV_Target0;
	float4 Normal : SV_Target1;
	float4 Surface : SV_Target2;
	float4 Light : SV_Target3;
#ifndef SM3
	float2 Velocity : SV_Target4;
#endif
};

Targets PS(PS_INPUT(Varyings))
{
	CutAway(input);
	Material m = SURFACE_READ(input);
	Targets output;

#ifdef LIGHT_MODELS
	output.Color = float4(m.Color, (m.Style + LightModel * 4.0) / 255.0);
#else
	output.Color = float4(m.Color, m.Style / 3.0);
#endif
	output.Normal = float4(m.Normal * 0.5 + 0.5, m.Model / 3.0);
	output.Surface = m.Style == STYLE_CLASSIC ? float4(ToGamma(m.F0), m.Rough) : float4(m.Metal, m.Rough, SpecularFactor, m.Occlusion);
	output.Light = float4(m.Model == MODEL_BAKED || m.Style == STYLE_TERRAIN ? m.Bake : m.Emission, m.Custom);
#ifndef SM3
	float2 now = input.Now.xy / input.Now.w - Jitter;
	float2 before = input.Before.xy / max(input.Before.w, 1e-4);

	output.Velocity = (now - before) * float2(0.5, -0.5);
#endif
	return output;
}
#endif

#ifdef PASS_FORWARD
float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	CutAway(input);
	Material m = SURFACE_READ(input);
	float3 toPoint = input.World - Eye;

	if (BlendKind == 3.0)
	{
		float fog = FogEnabled > 0.5 ? 1.0 - exp(-max(length(toPoint) - FogStart, 0.0) * FogDensity) : 0.0;
		return float4(lerp(lerp(1.0, m.Color * m.Bake, m.Alpha), 1.0, saturate(fog)), 1.0);
	}
	float3 color;
	if (m.Model == MODEL_BAKED)
		color = ToLinear(m.Color * m.Bake);
	else if (m.Model == MODEL_UNLIT)
		color = m.Emission;
	else
	{
		Surface surface;
		surface.World = input.World;
		surface.Normal = m.Normal;
		surface.Plane = FlatNormal(toPoint, m.Normal);
		surface.Metal = ToLinear(m.Color);
		surface.MetalPart = m.Style == STYLE_PHYSICAL ? m.Metal : 0.0;
		surface.Albedo = surface.Metal * (1.0 - m.Metal);
		surface.F0 = m.F0;
		surface.Shell = m.Style == STYLE_PHYSICAL ? 0.08 * SpecularFactor : m.F0;
		surface.Roughness = m.Rough;
		surface.Occlusion = m.Occlusion;
		surface.Foliage = m.Model == MODEL_FOLIAGE ? 1.0 : 0.0;
		surface.Style = m.Style;
		surface.Custom = m.Custom;
	#ifdef LIGHT_MODELS
		surface.Model = LightModel;
	#endif
		surface.Bake = m.Style == STYLE_TERRAIN ? m.Bake : 1.0;
		surface.Emission = m.Emission;
		surface.Pixel = PIXEL;
		color = Shade(surface, mul(View, float4(input.World, 1.0)).z * -1.0);
	}
	float4 fog = FogAt(input.World, 0.92);
	color = lerp(color, BlendKind == 2.0 ? 0.0 : fog.rgb, fog.a);
	return float4(Sane(color), m.Alpha);
}
#endif

#ifdef PASS_DEPTH
#ifdef SM3
float4 PS(PS_INPUT(Varyings)) : SV_Target0
#else
void PS(PS_INPUT(Varyings))
#endif
{
	CutAway(input);
#if defined(CUTOUT) && !defined(TERRAIN)
	if (SAMPLE(ColorMap, input.UV.xy).a * Tint.a < Cutoff)
		discard;
#endif
#ifdef SM3
	return 1.0;
#endif
}
#endif

#ifdef PASS_ID
float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	CutAway(input);
#if defined(CUTOUT) && !defined(TERRAIN)
	if (SAMPLE(ColorMap, input.UV.xy).a * Tint.a < Cutoff)
		discard;
#endif
	return input.Id;
}
#endif

#ifdef PASS_FLAT
TEXTURE2D(SceneDepth, 7);

float4 PS(PS_INPUT(Varyings)) : SV_Target0
{
	CutAway(input);
	float4 clip = mul(ViewProjection, float4(input.World, 1.0));
	if (FlatHides > 0.5 && clip.z / clip.w < SAMPLE_LEVEL(SceneDepth, PIXEL * Texel, 0).r * (1.0 - 1e-5))
		discard;
	return FlatColor;
}
#endif

#endif
