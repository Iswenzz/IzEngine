// Sorts the lamps into boxes of the view. DX11 only.
#include "Common.hlsli"

StructuredBuffer<float4> Lights : register(t0);
RWStructuredBuffer<uint> ClusterLights : register(u0);

static const uint LIGHTS_PER_CLUSTER = 64;

[numthreads(8, 8, 4)] void CS(uint3 id : SV_DispatchThreadID)
{
	uint3 count = (uint3)ClusterCount;
	if (any(id >= count))
		return;

	float nearSlice = id.z == 0 ? Near : exp((id.z - ClusterBias) / ClusterScale);
	float farSlice = exp((id.z + 1 - ClusterBias) / ClusterScale);
	float2 a = UVToClip(float2(id.xy) / ClusterCount.xy) - Jitter;
	float2 b = UVToClip(float2(id.xy + 1) / ClusterCount.xy) - Jitter;
	float2 scale = 1.0 / float2(Projection[0][0], Projection[1][1]);
	float2 a0 = a * scale * nearSlice, a1 = a * scale * farSlice, b0 = b * scale * nearSlice, b1 = b * scale * farSlice;
	float3 low = float3(min(min(a0, a1), min(b0, b1)), -farSlice);
	float3 high = float3(max(max(a0, a1), max(b0, b1)), -nearSlice);
	float3 center = (low + high) * 0.5;
	float radius = length(high - low) * 0.5;

	uint at = (id.x + id.y * count.x + id.z * count.x * count.y) * (LIGHTS_PER_CLUSTER + 1);
	uint found = 0;
	uint total = (uint)LightCount;

	[loop] for (uint i = 0; i < total && found < LIGHTS_PER_CLUSTER; i++)
	{
		float4 place = Lights[i * 4];
		float4 cone = Lights[i * 4 + 2];
		float4 more = Lights[i * 4 + 3];
		bool reaches = more.z > 0.5;

		if (!reaches)
		{
			float3 position = mul(View, float4(place.xyz, 1.0)).xyz;
			float3 nearest = clamp(position, low, high) - position;

			reaches = dot(nearest, nearest) <= place.w * place.w;
			if (reaches && more.x > cone.w && cone.w > 0.0)
			{
				float3 direction = mul((float3x3)View, cone.xyz);
				float3 toBox = center - position;
				float along = dot(toBox, direction);
				float side = sqrt(max(dot(toBox, toBox) - along * along, 0.0));
				reaches = cone.w * side - along * sqrt(1.0 - cone.w * cone.w) <= radius && along >= -radius;
			}
		}
		if (reaches)
			ClusterLights[at + 1 + found++] = i;
	}
	ClusterLights[at] = found;
}
