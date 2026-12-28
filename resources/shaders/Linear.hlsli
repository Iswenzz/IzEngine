// No curve at all: what is brighter than the screen is cut off.
float3 Curve(float3 color)
{
	return saturate(color);
}
