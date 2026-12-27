// The one opacity test, so every pass cuts the same holes.
void clip_material_alpha(float texture_alpha)
{
    clip(texture_alpha * g_material.albedo_colour.a - g_material.alpha_cutoff);
}
