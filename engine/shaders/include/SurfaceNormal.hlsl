// Cofactor matrix: keeps normals perpendicular under non-uniform and mirrored scale.
float3 transform_normal(float3x3 world, float3 normal)
{
    float3x3 cofactor = float3x3(cross(world[1], world[2]), cross(world[2], world[0]), cross(world[0], world[1]));
    float    side     = dot(world[0], cofactor[0]) < 0.0 ? -1.0 : 1.0;
    return normalize(mul(cofactor, normal) * side);
}

// Tangent frame from screen derivatives. Normal maps are glTF/OpenGL (green up) on top-left UVs.
float3 surface_normal(float3 world_pos, float3 vertex_normal, float2 uv, float3 normal_ts, float3 camera_pos)
{
    float3 dp1  = ddx(world_pos);
    float3 dp2  = ddy(world_pos);
    float2 duv1 = ddx(uv);
    float2 duv2 = ddy(uv);

    // Back faces are found geometrically, so mirrored winding does not matter.
    float3 face = cross(dp1, dp2);
    face *= dot(face, camera_pos - world_pos) < 0.0 ? -1.0 : 1.0;
    float3 N = normalize(vertex_normal);
    N        = dot(N, face) < 0.0 ? -N : N;

    float3 dp2p = cross(dp2, N);
    float3 dp1p = cross(N, dp1);
    float3 T    = dp2p * duv1.x + dp1p * duv2.x;
    float3 B    = dp2p * duv1.y + dp1p * duv2.y;
    float  side = dot(dp1, dp2p) < 0.0 ? -1.0 : 1.0;
    float  inv  = side * rsqrt(max(max(dot(T, T), dot(B, B)), 1e-30));
    return normalize(mul(normal_ts, float3x3(T * inv, -B * inv, N)));
}

// The mesh's own tangents where it has them, as a baker expects; screen derivatives otherwise.
float3 mapped_normal(float3 world_pos, float3 vertex_normal, float4 tangent, float2 uv, float3 normal_ts,
                     float3 camera_pos)
{
    float3 N = normalize(vertex_normal);
    float3 T = tangent.xyz - N * dot(N, tangent.xyz);
    float3 screen = surface_normal(world_pos, vertex_normal, uv, normal_ts, camera_pos);
    if (dot(T, T) < 1e-8)
    {
        return screen;
    }
    T        = normalize(T);
    float3 B = cross(N, T) * (tangent.w < 0.0 ? -1.0 : 1.0);

    float3 face = cross(ddx(world_pos), ddy(world_pos));
    face *= dot(face, camera_pos - world_pos) < 0.0 ? -1.0 : 1.0;
    N = dot(N, face) < 0.0 ? -N : N;
    return normalize(normal_ts.x * T + normal_ts.y * B + normal_ts.z * N);
}
