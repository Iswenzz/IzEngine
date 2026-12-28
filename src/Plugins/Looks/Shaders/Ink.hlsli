// A line where one thing ends and another begins, or where a surface folds.
uniform color Line = float3(0.03, 0.025, 0.05); // The colour of the ink
uniform float Width = 1.25; // 0.5..6 In pixels
uniform float Gap = 0.12; // 0.01..2 How far apart two things have to be, as a part of their distance
uniform float Fold = 0.6; // 0..2 How sharp a fold has to be
uniform float Fade = 150.0; // 1..5000 How many metres away the lines are gone

float3 Apply(float3 color, float2 uv)
{
	float2 step = Texel * Width;
	float2 across = float2(step.x, 0.0);
	float2 down = float2(0.0, step.y);

	// One over the distance is straight across a flat surface, however steep it is seen. Only what lies behind takes
	// the ink, or thin things would be nothing but line.
	float here = 1.0 / DepthAt(uv);
	float4 around = 1.0 / float4(DepthAt(uv - across), DepthAt(uv + across), DepthAt(uv - down), DepthAt(uv + down));
	float bend = max(around.x + around.y, around.z + around.w) - 2.0 * here;
	float nearest = max(here, max(max(around.x, around.y), max(around.z, around.w)));

	float3 normal = NormalAt(uv);
	float turned = 1.0 - min(dot(normal, NormalAt(uv + across)), dot(normal, NormalAt(uv + down)));

	float ink = max(smoothstep(Gap, Gap * 2.0, bend / here), smoothstep(Fold, Fold + 0.25, turned));
	return lerp(color, Line, ink * saturate(2.0 - 2.0 / (nearest * Fade)));
}
