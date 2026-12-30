#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

class ShaderBinder;
struct ModuleViewState;
struct PipelineContext;
struct ViewRequest;
struct PrepareContext;
struct RecordContext;
struct DevelopContext;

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

// A feature of the renderer that the core draws without. What it provides and follows are types, so that a new one
// needs no change to the core: a module hides Provides and After with its own lists and names itself with k_name.
class RenderModule
{
public:
    using Provides = TypeList<>;
    using After    = TypeList<>; // roles whose providers record first

    virtual ~RenderModule() = default;

    virtual void create_pipelines(PipelineContext&)
    {
    }
    virtual UniquePtr<ModuleViewState> create_view_state() const;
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
    virtual void develop(DevelopContext&)
    {
    }
    virtual void bind_neutral(ShaderBinder&) const
    {
    }
};

struct ModuleViewState
{
    virtual ~ModuleViewState() = default;
};

inline UniquePtr<ModuleViewState> RenderModule::create_view_state() const
{
    return nullptr;
}

} // namespace Ignis
