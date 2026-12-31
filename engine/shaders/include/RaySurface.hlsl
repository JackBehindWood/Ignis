// The surface at a hit. The includer declares, before this, the scene tables:
//   g_vertices (float4, three a vertex, its position first), g_indices, g_instances and g_materials.
struct RaySurface
{
    float3      position;
    float3      normal; // towards the ray
    RayMaterial material;
};

RaySurface ray_surface(Ray ray, Hit hit)
{
    RayInstance instance = g_instances[hit.instance];
    float3      corner[3];
    for (uint k = 0; k < 3; ++k)
    {
        uint index = g_indices[instance.first_index + hit.primitive * 3 + k] + instance.base_vertex;
        corner[k]  = mul(instance.world, float4(g_vertices[index * 3].xyz, 1.0)).xyz;
    }
    RaySurface s;
    s.position = ray.origin + ray.direction * hit.t;
    s.normal   = normalize(cross(corner[1] - corner[0], corner[2] - corner[0]));
    s.normal   = dot(s.normal, ray.direction) > 0.0 ? -s.normal : s.normal;
    s.material = g_materials[instance.material];
    return s;
}
