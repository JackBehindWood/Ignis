#include "igpch.h"
#include "VertexDeclarationRegistry.h"
#include "Ignis/Math/MeshVertex.h"

namespace Ignis
{

VertexDeclarationRegistry& VertexDeclarationRegistry::get()
{
    static VertexDeclarationRegistry s_instance;
    return s_instance;
}

VertexDeclarationRegistry::VertexDeclarationRegistry()
{
    // MeshVertex: the layout the mesh cook writes.
    auto vd                    = create_shared<GRIVertexDeclaration>();
    vd->elements[0]            = {GRIVertexElementSemantic::Position, GRIVertexElementFormat::Float3, 0, 29};
    vd->elements[1]            = {GRIVertexElementSemantic::Normal, GRIVertexElementFormat::Float3, 12, 29};
    vd->elements[2]            = {GRIVertexElementSemantic::TexCoord, GRIVertexElementFormat::Float2, 24, 29};
    vd->elements[3]            = {GRIVertexElementSemantic::Tangent, GRIVertexElementFormat::Float4, 32, 29};
    vd->num_elements           = 4;
    vd->bindings[0]            = {29, sizeof(MeshVertex)};
    vd->num_bindings           = 1;
    m_layouts["standard_mesh"] = std::move(vd);
}

void VertexDeclarationRegistry::register_layout(const String& name, SharedPtr<GRIVertexDeclaration> vd)
{
    m_layouts[name] = std::move(vd);
}

const GRIVertexDeclaration* VertexDeclarationRegistry::find(const String& name) const
{
    auto it = m_layouts.find(name);
    return it != m_layouts.end() ? it->second.get() : nullptr;
}

} // namespace Ignis
