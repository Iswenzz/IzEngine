// A material's or a scene's own shader stands here, in a namespace of its own, see Look.cpp. It may have:
// void Move(inout float3 world, inout float3 normal, VertexInput input, float time)
// void Vertex(inout Varyings output, VertexInput input)
// Material Read(Varyings input), which may begin with Standard(input), what the engine would have made of it
// bool Cut(Varyings input), true for a hole
