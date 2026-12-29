// A unit vector in the two 10 bit channels of GB1.
#ifndef IG_OCTAHEDRAL_HLSL
#define IG_OCTAHEDRAL_HLSL

// Octahedral. Zero sits on a code value of a 10 bit channel, so axis aligned surfaces are exact.
float2 oct_encode(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 p = n.xy;
    if (n.z < 0.0)
    {
        p = (1.0 - abs(n.yx)) * select(n.xy >= 0.0, 1.0, -1.0);
    }
    return (p * 511.0 + 512.0) / 1023.0;
}

float3 oct_decode(float2 encoded)
{
    float2 p = (encoded * 1023.0 - 512.0) / 511.0;
    float3 n = float3(p, 1.0 - abs(p.x) - abs(p.y));
    float  t = saturate(-n.z);
    n.xy += select(n.xy >= 0.0, -t, t);
    return normalize(n);
}

#endif
