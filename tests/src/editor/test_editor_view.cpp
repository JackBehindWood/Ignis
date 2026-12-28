#include <doctest/doctest.h>

#include <Ignis.h>
#include "../support/scene.h"
#include "Editing/EditorView.h"

using namespace Ignis;

namespace
{

SharedPtr<Material> make_outline_material()
{
    const Path source = Path(IG_EDITOR_SHADERS_DIR) / "outline_composite.hlsl";
    auto       vs     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex);
    auto       ps     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel);
    REQUIRE(vs);
    REQUIRE(ps);

    GRIDepthStencilDesc ds;
    ds.depth_test  = false;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode = GRICullMode::None;
    return Renderer::get_material_factory().get_or_create(
        vs, ps, "", RenderTargetLayout::single(Renderer::get_config().render_target_format, GRIPixelFormat::Unknown),
        ds, raster, {});
}

struct Frame
{
    Scene               scene;
    SceneRenderer       renderer;
    EditorSceneOverlay  overlay;
    SharedPtr<Material> outline = make_outline_material();

    void draw(EditorView& view, Entity selected, RGBuilder& builder)
    {
        render_editor_view(renderer, overlay, view, scene, selected, {nullptr, outline.get()}, builder);
    }
};

Vector<uint8_t> read(const EditorView& view)
{
    Vector<uint8_t> pixels;
    RenderSystem::get_gri()->read_texture_sync(view.view.get_output(), 0, 0, pixels);
    return pixels;
}

void setup(EditorView& view, uint32_t size, const Scene& scene)
{
    view.view.resize(size, size);
    view.camera = IgnisTests::look_from({0.0f, 0.0f, 6.0f});
    view.extractor.prepare(const_cast<Scene&>(scene));
}

template <typename Fn>
void submit(Fn&& record)
{
    Renderer::begin_frame(nullptr);
    RGBuilder builder;
    record(builder);
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();
}

} // namespace

TEST_CASE("two editor views in one graph each draw their own selection outline")
{
    IgnisTests::init_renderer();
    Frame  frame;
    Entity left  = IgnisTests::add_shape(frame.scene, PrimitiveShape::Cube, {-1.2f, 0.0f, 0.0f});
    Entity right = IgnisTests::add_shape(frame.scene, PrimitiveShape::Cube, {1.2f, 0.0f, 0.0f});

    EditorView a, b;
    setup(a, 64, frame.scene);
    setup(b, 96, frame.scene);

    submit(
        [&](RGBuilder& builder)
        {
            frame.draw(a, left, builder);
            frame.draw(b, right, builder);
        });
    const Vector<uint8_t> together_a = read(a);
    const Vector<uint8_t> together_b = read(b);

    submit([&](RGBuilder& builder) { frame.draw(a, left, builder); });
    CHECK(read(a) == together_a);
    submit([&](RGBuilder& builder) { frame.draw(b, right, builder); });
    CHECK(read(b) == together_b);

    submit([&](RGBuilder& builder) { frame.draw(a, {}, builder); });
    CHECK(read(a) != together_a);
    const Vector<uint8_t> unselected = read(a);

    a.game_view = true;
    submit([&](RGBuilder& builder) { frame.draw(a, left, builder); });
    CHECK(read(a) == unselected);

    a.game_view = false;
    a.clean     = true;
    submit([&](RGBuilder& builder) { frame.draw(a, left, builder); });
    CHECK(read(a) == unselected);
}
