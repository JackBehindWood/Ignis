// The luminance histogram's bins: even steps of log2 nits.
#pragma once

static const uint  k_bins      = 256;
static const float k_low_log2  = -10.0;
static const float k_high_log2 = 22.0;

uint luminance_bin(float luminance)
{
    float t = (log2(max(luminance, 1e-6)) - k_low_log2) / (k_high_log2 - k_low_log2);
    return uint(saturate(t) * float(k_bins - 1) + 0.5);
}

// The EV100 that puts a bin's luminance at middle grey: log2(L * 100 / 12.5).
float bin_ev100(uint bin)
{
    return k_low_log2 + float(bin) / float(k_bins - 1) * (k_high_log2 - k_low_log2) + 3.0;
}
