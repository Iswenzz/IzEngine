// The curve of film: rich contrast, and bright light that turns towards white.
float3 Curve(float3 x)
{
	// Stephen Hill's fit of the ACES curve, both turns included.
	x = float3(dot(x, float3(0.59719, 0.35458, 0.04823)), dot(x, float3(0.07600, 0.90834, 0.01566)), dot(x, float3(0.02840, 0.13383, 0.83777)));
	x = (x * (x + 0.0245786) - 0.000090537) / (x * (0.983729 * x + 0.4329510) + 0.238081);
	return saturate(float3(dot(x, float3(1.60475, -0.53108, -0.07367)), dot(x, float3(-0.10208, 1.10813, -0.00605)), dot(x, float3(-0.00327, -0.07276, 1.07602))));
}
