// The picture as it is: what there is without a module.
float3 post_spread(float3 hdr, float2 uv)
{
    return hdr;
}

float3 post_grade(float3 exposed, float2 uv)
{
    return exposed;
}

float3 post_encoded(float3 colour, float2 pixel)
{
    return colour;
}
