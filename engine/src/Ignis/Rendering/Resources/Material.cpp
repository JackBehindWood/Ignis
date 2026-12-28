#include "igpch.h"
#include "Material.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

void Material::update_pbr_params(const PBRMaterialParams& p)
{
    m_pbr_params = p;
    if (m_params_buffer)
    {
        GRIBufferDesc desc;
        desc.size  = sizeof(PBRMaterialParams);
        desc.usage = GRIBufferUsage::UniformBuffer | GRIBufferUsage::Dynamic;
        Renderer::retire(std::move(m_params_buffer));
        m_params_buffer = RenderSystem::get_gri()->create_buffer(desc, &m_pbr_params);
    }
}

} // namespace Ignis
