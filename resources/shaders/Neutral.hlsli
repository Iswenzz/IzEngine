// Keeps every colour as it was made and only bends what is too bright.
uniform float Start = 0.8; // 0..1 How bright a colour has to be to be bent
uniform float Fade = 0.15; // 0..1 How soon the brightest turn to white

float3 Curve(float3 color)
{
	float low = min(color.r, min(color.g, color.b));
	float lift = low < 0.08 ? low - 6.25 * low * low : 0.04;
	color -= lift;

	float high = max(color.r, max(color.g, color.b));
	float start = min(Start, 0.99) - 0.04;
	if (high < start)
		return color;

	float room = 1.0 - start;
	float bent = 1.0 - room * room / (high + room - start);
	color *= bent / high;
	return lerp(color, bent, 1.0 - 1.0 / (Fade * (high - bent) + 1.0));
}
