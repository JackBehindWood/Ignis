// Takes the exposure from the histogram's middle and moves the view's towards it, then clears the histogram.
struct AdaptParams
{
    float snap;
    float delta_time;
    float speed_up;   // towards a brighter scene, per second
    float speed_down; // towards a darker one
    float min_ev;
    float max_ev;
    float compensation;
    float low; // the share of the weight left out below
    float high; // and the share below which the rest counts
    float3 _pad;
};
ConstantBuffer<AdaptParams> g_adapt     : register(b0, space4);
RWStructuredBuffer<uint>    g_histogram : register(u0, space10);
RWStructuredBuffer<float4>  g_exposure  : register(u0, space11); // ev100, log2 multiplier, valid, metered ev100
RWStructuredBuffer<float4>  g_readback  : register(u0, space12);

#include "Exposure.hlsl"

[numthreads(1, 1, 1)]
void CSMain()
{
    float total = 0.0;
    for (uint i = 0; i < k_bins; ++i)
    {
        total += float(g_histogram[i]);
    }

    // The mean of what lies between the two percentiles.
    float from  = g_adapt.low * total;
    float to    = max(g_adapt.high * total, from + 1.0);
    float below = 0.0;
    float sum   = 0.0;
    float taken = 0.0;
    for (uint i = 0; i < k_bins; ++i)
    {
        float count  = float(g_histogram[i]);
        float inside = max(min(below + count, to) - max(below, from), 0.0);
        sum += inside * bin_ev100(i);
        taken += inside;
        below += count;
        g_readback[1 + i / 4][i % 4] = count;
        g_histogram[i] = 0;
    }

    float4 previous = g_exposure[0];
    bool   snap     = g_adapt.snap != 0.0 || previous.z == 0.0;
    float  metered  = taken > 0.0 ? sum / taken : previous.w;
    float  target   = clamp(metered, g_adapt.min_ev, max(g_adapt.min_ev, g_adapt.max_ev));
    float  ev       = target;
    if (!snap)
    {
        float speed = target > previous.x ? g_adapt.speed_up : g_adapt.speed_down;
        ev          = previous.x + (target - previous.x) * (1.0 - exp(-g_adapt.delta_time * speed));
    }
    float4 result = float4(ev, g_adapt.compensation - ev - 0.2630344, 1.0, metered);
    g_exposure[0] = result;
    g_readback[0] = result;
}
