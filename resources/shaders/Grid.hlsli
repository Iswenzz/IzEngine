// Squares and lines by the place in the world, the same size however a thing is scaled or turned.
uniform float Size = 1.0; // 0.01..100 Metres from line to line
uniform float Every = 10.0; // 1..100 One line in so many is a strong one
uniform float Lines = 0.3; // 0..1 How much the lines stand out
uniform float Squares = 0.12; // 0..1 How much every other square is darker

// Quilez, "Filterable procedurals": what a pixel sees of the lines is worked out, so that they do not flicker far off.
float Ruled(float2 at, float2 seen, float part)
{
	float2 a = at + seen * 0.5 + part * 0.5;
	float2 b = at - seen * 0.5 + part * 0.5;
	float2 drawn = (floor(a) + min(frac(a) / part, 1.0) - floor(b) - min(frac(b) / part, 1.0)) * part / seen;
	return 1.0 - (1.0 - saturate(drawn.x)) * (1.0 - saturate(drawn.y));
}

float Checked(float2 at, float2 seen)
{
	float2 turned = 2.0 * (abs(frac((at - seen * 0.5) * 0.5) - 0.5) - abs(frac((at + seen * 0.5) * 0.5) - 0.5)) / seen;
	return 0.5 - 0.5 * turned.x * turned.y;
}

Material Read(Varyings input)
{
	Material material = Standard(input);
#ifdef PIXEL_STAGE
	float3 side = abs(input.Normal);
	float3 place = input.World / Size;
	float3 wide = max(fwidth(place), 1e-4);
	bool up = side.y >= max(side.x, side.z);
	float2 at = up ? place.xz : side.x > side.z ? place.zy : place.xy;
	float2 seen = up ? wide.xz : side.x > side.z ? wide.zy : wide.xy;

	material.Color *= 1.0 - Squares * Checked(at, seen);
	float lines = max(Ruled(at, seen, 0.02) * 0.5, Ruled(at / Every, seen / Every, 0.04 / Every));
	material.Color = lerp(material.Color, 1.0, lines * Lines);
#endif
	return material;
}
