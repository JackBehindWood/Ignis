// A material texture, a little sharper than its footprint asks while frames accumulate.
float4 material_sample(uint index, float2 uv)
{
    return g_material_textures[NonUniformResourceIndex(index)].SampleBias(g_material_sampler, uv, g_frame.mip_bias);
}

// Averaging alpha down the mip chain loses coverage, so cutouts would thin with distance.
float mip_alpha(float texture_alpha, float2 uv)
{
    float width, height;
    g_material_textures[NonUniformResourceIndex(g_material.albedo_tex)].GetDimensions(width, height);
    float2 dx  = ddx(uv * float2(width, height));
    float2 dy  = ddy(uv * float2(width, height));
    float  lod = max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy))) + g_frame.mip_bias);
    return texture_alpha * (1.0 + lod * 0.25);
}

// The one opacity test, so every pass cuts the same holes.
void clip_material_alpha(float texture_alpha, float2 uv)
{
    clip(mip_alpha(texture_alpha, uv) * g_material.albedo_colour.a - g_material.alpha_cutoff);
}

// With multisampling the cut becomes a sample mask, sharpened to one pixel (alpha to coverage).
uint material_coverage(float texture_alpha, float2 uv)
{
    uint samples = g_frame.sample_count;
    if (samples <= 1)
    {
        clip_material_alpha(texture_alpha, uv);
        return 0xFFFFFFFF;
    }
    float alpha   = mip_alpha(texture_alpha, uv) * g_material.albedo_colour.a;
    float covered = saturate((alpha - g_material.alpha_cutoff) / max(fwidth(alpha), 1e-4) + 0.5);
    uint  count   = uint(round(covered * samples));
    clip(float(count) - 0.5);
    return (1u << count) - 1u;
}
