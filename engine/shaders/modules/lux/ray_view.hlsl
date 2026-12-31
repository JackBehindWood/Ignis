// What rays see, to hold against the rasterised picture.
struct Params
{
    float4x4 inverse_view_projection; // with the camera at the origin
    float3   camera;
    uint     width;
    uint     height;
    uint3    pad;
};

struct Ray
{
    float3 origin;
    float  t_min;
    float3 direction;
    float  t_max;
};

struct Hit
{
    float  t;
    uint   instance;
    uint   primitive;
    uint   front_face;
    float2 barycentric;
    float2 pad;
};

ConstantBuffer<Params>    g_params : register(b0, space8);
RWStructuredBuffer<Ray>   g_rays : register(u1, space9);
StructuredBuffer<Hit>     g_hits : register(t0, space10);
RWTexture2D<float4>       g_out : register(u0, space11);

float3 unproject(float2 ndc, float depth)
{
    float4 p = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    return p.xyz / p.w;
}

[numthreads(8, 8, 1)]
void CSRays(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.width || id.y >= g_params.height)
    {
        return;
    }
    float2 ndc   = (float2(id.xy) + 0.5) / float2(g_params.width, g_params.height) * float2(2.0, -2.0) +
                   float2(-1.0, 1.0);
    float3 from  = unproject(ndc, 1.0); // the near plane: depth is reversed
    Ray    ray;
    ray.origin    = g_params.camera + from;
    ray.t_min     = 0.0;
    ray.direction = normalize(unproject(ndc, 0.5) - from);
    ray.t_max     = 10000.0;
    g_rays[id.y * g_params.width + id.x] = ray;
}

[numthreads(8, 8, 1)]
void CSShow(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.width || id.y >= g_params.height)
    {
        return;
    }
    Hit    hit    = g_hits[id.y * g_params.width + id.x];
    float3 colour = float3(0.0, 0.0, 0.0);
    if (hit.t >= 0.0)
    {
        // A colour an instance, darker with each triangle step and with distance; red is a back face.
        colour = frac(float3(0.11, 0.37, 0.71) * float(hit.instance + 1)) * 0.7 + 0.3;
        colour *= (0.85 + 0.15 * float(hit.primitive & 1)) / (1.0 + hit.t * 0.03);
        if (hit.front_face == 0)
        {
            colour = float3(1.0, 0.0, 0.0);
        }
    }
    g_out[id.xy] = float4(colour, 1.0);
}
