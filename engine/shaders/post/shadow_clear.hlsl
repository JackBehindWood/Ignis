// Sets one shadow atlas tile, which the viewport marks out, to the far plane.
float4 VSMain(uint vertex : SV_VertexID) : SV_POSITION
{
    // Two triangles covering clip space exactly, so nothing is rasterised past the viewport.
    static const float2 k_corners[6] = {float2(-1, -1), float2(1, -1), float2(-1, 1),
                                        float2(-1, 1),  float2(1, -1), float2(1, 1)};
    return float4(k_corners[vertex], 1.0, 1.0);
}

// Unused by the pipeline, but the shader cache builds a file's stages together.
void PSMain()
{
}
