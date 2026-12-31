#pragma once

#include <Ignis/Foundation/Foundation.h>

#include <span>

namespace Ignis
{

class ShaderBinder;
struct ModuleViewState;
struct PipelineContext;
struct ViewRequest;
struct PrepareContext;
struct RecordContext;
struct DevelopContext;
struct SkyDraw;
class GRICommandList;
class RGResources;
class SceneView;

// A view a module offers for debugging, under its SceneView::debug_mode number.
struct DebugView
{
    uint32_t mode          = 0;
    bool     in_scene      = false; // the scene's own passes draw it
    bool     over_resolved = false; // drawn over the resolved image, which must not be jittered
    uint32_t develop_view  = 0;     // what the develop step is to show of the post passes
};

// The moments of the core's own frame at which a module may add passes. The graph still decides when they run.
enum class RecordPoint : uint8_t
{
    BeforeGeometry,
    AfterGeometry,
    Background,
    Image,
    Debug,
};

template <typename... Ts>
struct TypeList
{
};

// What a view has to produce because a module asks for it.
struct ViewNeeds
{
    bool surfaces         = false; // single sampled depth, normals and motion before anything is lit
    bool lit_history      = false; // the last lit frame
    bool flat_depth       = false; // single sampled depth at AfterGeometry
    bool flat_image_depth = false; // single sampled depth at Image
    bool motion           = false; // motion vectors at Image
    // The module makes the shadow maps itself: the core picks lights, faces and indices, but draws none.
    bool external_shadow_maps = false;
};

// What a module keeps for one view between its frames.
struct ModuleViewState
{
    virtual ~ModuleViewState() = default;
};

// A feature of the renderer that the core draws without. What it provides and follows are types, so that a new one
// needs no change to the core: a module hides Provides and After with its own lists and names itself with k_name.
class RenderModule
{
public:
    using Provides = TypeList<>;
    using After    = TypeList<>; // roles whose providers record first

    virtual ~RenderModule() = default;

    // Never reused, unlike the address: views keep their state for a module under it.
    uint32_t instance() const
    {
        return m_instance;
    }

    // Where the slot headers it provides are, when that is not modules/<name> under the engine's shaders.
    virtual Path shader_dir() const
    {
        return {};
    }

    virtual void create_pipelines(PipelineContext&)
    {
    }
    // Asked of the anti-aliasing provider: how many samples the scene draws with, given how many are wanted.
    virtual uint32_t scene_samples(uint32_t wanted) const
    {
        return 1;
    }
    // Before any prepare: what this view has to produce, its exposure and jitter.
    virtual void configure(ViewRequest&)
    {
    }
    virtual void prepare(PrepareContext&)
    {
    }
    virtual void record(RecordPoint, RecordContext&)
    {
    }
    // Inside the pass that draws behind the scene. True when this drew, in place of the scene's photograph.
    virtual bool draw_background(SceneView&, const SkyDraw&, const RGResources&, GRICommandList&) const
    {
        return false;
    }
    virtual void develop(DevelopContext&)
    {
    }
    virtual std::span<const DebugView> debug_views() const
    {
        return {};
    }
    // What it binds where none of its work is published.
    virtual void bind_neutral(ShaderBinder& binder) const
    {
        bind_unseen(binder);
    }
    // Its screen space results for a surface the depth buffer does not hold.
    virtual void bind_unseen(ShaderBinder&) const
    {
    }

private:
    static inline uint32_t s_instances = 0;
    const uint32_t         m_instance  = s_instances++;
};

} // namespace Ignis
