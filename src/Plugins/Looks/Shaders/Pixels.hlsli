// The picture in few and big pixels, with few colours that are mixed in a pattern.
uniform float Lines = 240.0; // 64..1080 How many pixels high
uniform float Colors = 32.0; // 2..256 How many steps red, green and blue have each
uniform float Pattern = 1.0; // 0..1 How much the colours are mixed

float Checked(float2 at)
{
	at = floor(at);
	return frac(at.x * 0.5 + at.y * at.y * 0.75);
}

float3 Draw(float2 uv)
{
	float2 size = floor(float2(Lines * Resolution.x / Resolution.y, Lines));
	float2 cell = floor(uv * size);
	float3 color = PictureAt((cell + 0.5) / size);

	float order = Checked(cell * 0.5) * 0.25 + Checked(cell);
	return floor(color * (Colors - 1.0) + lerp(0.5, order, Pattern)) / (Colors - 1.0);
}
