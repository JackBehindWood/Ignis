// Where a surface was last frame, shared by every pass that reads a history.
#ifndef IG_REPROJECTION_HLSL
#define IG_REPROJECTION_HLSL

struct Reprojected
{
    float2 motion;   // in uv: now minus then
    float  expected; // its view depth then
};

// `relative` is the position from the camera, `ndc` the pixel it was built from, `moved` the velocity texel there.
Reprojected reproject(float4x4 reprojection, float4 previous_depth_plane, float3 relative, float2 ndc,
                      float2 jitter_ndc, float4 moved)
{
    float4      previous = mul(reprojection, float4(relative, 1.0));
    Reprojected result;
    result.motion   = (ndc - jitter_ndc - previous.xy / previous.w) * float2(0.5, -0.5);
    result.expected = dot(previous_depth_plane, float4(relative, 1.0));
    if (moved.a > 0.5)
    {
        result.motion   = moved.xy;
        result.expected = moved.z;
    }
    return result;
}

#endif
