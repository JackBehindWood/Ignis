// Blue-ish noise for the passes that trace a few rays a pixel.
#ifndef IG_SCREEN_NOISE_HLSL
#define IG_SCREEN_NOISE_HLSL

uint hilbert(uint2 p)
{
    uint index = 0;
    for (uint level = 32; level > 0; level /= 2)
    {
        uint region_x = (p.x & level) > 0 ? 1 : 0;
        uint region_y = (p.y & level) > 0 ? 1 : 0;
        index += level * level * ((3 * region_x) ^ region_y);
        if (region_y == 0)
        {
            if (region_x == 1)
            {
                p = 63 - p;
            }
            p = p.yx;
        }
    }
    return index;
}

// Spread over neighbouring pixels by the Hilbert curve and over frames by the R2 sequence, as XeGTAO.
float2 noise_of(uint2 pixel, uint frame)
{
    uint index = hilbert(pixel % 64) + 288 * (frame % 64);
    return frac(0.5 + float(index) * float2(0.75487766624669276, 0.5698402909980532));
}

#endif
