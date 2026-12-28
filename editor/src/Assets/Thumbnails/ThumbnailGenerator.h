#pragma once

#include <Ignis/Asset/Asset.h>
#include <Ignis/Foundation/Foundation.h>
#include <Ignis/Rendering/GRI/GRIResource.h>
#include <Ignis/Rendering/Resources/RenderMesh.h>
#include <Ignis/Rendering/Resources/RenderTexture2D.h>

namespace Ignis
{

class ThumbnailRenderer;

enum class ThumbnailStatus : uint8_t
{
    Waiting, // for a load; asked again next tick
    Queued,  // ready after the renderer's flush
    Ready,
    Failed
};

struct Thumbnail
{
    AssetID       asset; // reloading it redraws the thumbnail
    GRITexture2D* texture = nullptr;
    float         uv0[2]  = {0.0f, 0.0f};
    float         uv1[2]  = {1.0f, 1.0f};
    // What keeps `texture` and a queued draw alive.
    GRITexture2DPtr            target;
    SharedPtr<RenderTexture2D> source;
    SharedPtr<RenderMesh>      mesh;
};

class IThumbnailGenerator
{
public:
    virtual ~IThumbnailGenerator() = default;

    virtual ThumbnailStatus generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer) = 0;
};

} // namespace Ignis
