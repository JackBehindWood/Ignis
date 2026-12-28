#pragma once

#include "Assets/Thumbnails/ThumbnailGenerator.h"
#include <Ignis/Rendering/Resources/Material.h>

namespace Ignis
{

class EditorShaderCache;

class TextureThumbnail : public IThumbnailGenerator
{
public:
    ThumbnailStatus generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer) override;
};

class MeshThumbnail : public IThumbnailGenerator
{
public:
    // Asked for on every draw, because a reload of the editor's materials replaces it.
    explicit MeshThumbnail(Function<SharedPtr<Material>()> material)
        : m_material(std::move(material))
    {
    }

    ThumbnailStatus generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer) override;

private:
    Function<SharedPtr<Material>()> m_material;
};

class MaterialThumbnail : public IThumbnailGenerator
{
public:
    explicit MaterialThumbnail(EditorShaderCache& shaders)
        : m_shaders(shaders)
    {
    }

    ThumbnailStatus generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer) override;

private:
    EditorShaderCache& m_shaders;
};

} // namespace Ignis
