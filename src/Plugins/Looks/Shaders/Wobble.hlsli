// Corners that jump from pixel to pixel and textures that swim, for want of finer numbers.
uniform float Lines = 240.0; // 64..1080 How many pixels high the picture is for the corners
uniform float Warp = 0.05; // 0..1 How far a texture may slide, as a part of it

void Vertex(inout Varyings output, VertexInput input)
{
#ifndef PASS_DEPTH
	float w = output.Position.w;
	if (w > 0.0)
	{
		float2 size = float2(Lines * Resolution.x / Resolution.y, Lines) * 0.5;
		output.Position.xy = round(output.Position.xy / w * size) / size * w;
	}
	output.Custom = float4(output.UV.xy * w, w, 0.0);
#endif
}

Material Read(Varyings input)
{
#ifndef PASS_DEPTH
	// Divided again, this is the place on the texture without regard to the distance.
	float2 swum = input.Custom.xy / max(input.Custom.z, 1e-4);
	input.UV.xy += clamp(swum - input.UV.xy, -Warp, Warp);
#endif
	return Standard(input);
}
