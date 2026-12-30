from pathlib import Path

from pyforge.api import BoundarySpec, BoundarySuite

APPLE = r"^(Metal|MetalKit|Foundation|QuartzCore|AppKit|Cocoa|CoreGraphics|CoreServices|objc)/"
WINDOWING = r"^(imgui|GLFW)/|^imgui\w*\.h$"


def ignis_boundaries(project_root: Path) -> BoundarySuite:
    return BoundarySuite(engine_boundaries(project_root), editor_boundaries(project_root))


def engine_boundaries(project_root: Path) -> BoundarySpec:
    spec = BoundarySpec(name="engine", root="engine/src")
    t = spec.discover(project_root)

    engine, backends = t.Ignis, t.IgnisBackend
    math, foundation, core = engine.Math, engine.Foundation, engine.Core
    events, inputs, ui = engine.Events, engine.Input, engine.UI
    asset, rendering, scene = engine.Asset, engine.Rendering, engine.Scene
    reflection = engine.Reflection
    metal, spirv = backends.Metal, backends.spirv

    apple = spec.pattern("apple", APPLE)
    windowing = spec.pattern("imgui-glfw", WINDOWING)
    umbrella = spec.files("umbrella", "Ignis.h")
    gri_factory = spec.files("gri-factory", "Ignis/Rendering/GRI/GRI.cpp")
    shader_factory = spec.files("shader-factory", "Ignis/Rendering/Shaders/ShaderCompiler.cpp")
    other_backends = spec.files("other-backends", "IgnisBackend/{macOS,Windows,imgui}/**")

    spec.forbid([math, foundation], [core, events, inputs, asset, rendering, scene, ui], because="the base layer")
    spec.forbid([events, inputs], [asset, rendering, scene, ui], because="input and events stay below the engine systems")
    reflection.must_not_include(rendering, events, inputs, ui, because="reflection describes data and owns none of it")
    asset.must_not_include(rendering, scene, events, inputs, ui, because="assets hold CPU data only")
    rendering.must_not_include(asset, scene, inputs, ui, because="the renderer knows no game data")
    spec.forbid([core, asset, rendering, backends], scene, because="the scene sits on top")
    lower = [spec.module(f"Ignis/Rendering/{name}") for name in ("Core", "Resources", "Sky", "GRI", "RenderGraph", "Shaders", "Lighting")]
    interface = spec.files("module-interface", "Ignis/Rendering/Modules/{RenderModule,Roles,Contexts,ModuleRegistry}.{h,cpp}")
    modules = [spec.module(f"Ignis/Rendering/Modules/{name}") for name in ("Shadow", "Sky", "Bounce", "Resolve", "Post")]
    upper = [spec.module(f"Ignis/Rendering/{name}") for name in ("Pipeline", "ShadowMaps", "Passes")]
    spec.forbid(lower, upper, because="pipelines are built on these, not the other way round")
    spec.forbid([interface, *lower, *upper], modules, because="the core draws without any module")
    spec.forbid(interface, upper, because="modules are built on the interface, not the other way round")
    for module in modules:
        spec.forbid(module, [other for other in modules if other is not module], because="modules stand alone")
    post = spec.module("Ignis/Rendering/PostProcess")
    spec.forbid(lower, post, because="post passes are built on these, not the other way round")
    screen = spec.module("Ignis/Rendering/ScreenSpace")
    spec.forbid(lower, screen, because="screen space passes are built on these, not the other way round")
    passes = upper[2]
    orchestrators = spec.files("orchestrators", "Ignis/Rendering/Pipeline/{SceneRenderer,ForwardPipeline,DeferredPipeline}.h")
    spec.forbid([passes, post, screen], orchestrators, because="passes are shared by the pipelines that order them")

    spec.forbid(engine, metal, unless=gri_factory, because="only the GRI factory picks Metal")
    spec.forbid(engine, spirv, unless=shader_factory, because="only the shader compiler front end reaches SPIR-V")
    spec.forbid(engine, other_backends, because="the engine reaches platforms through its own interfaces")
    spec.forbid(engine, apple, because="Apple headers stay in IgnisBackend")
    spec.forbid(engine, windowing, unless=ui, because="only Ignis/UI and the backends see ImGui and GLFW")
    spec.forbid([engine, backends], umbrella, because="Ignis.h is for applications")
    return spec


def editor_boundaries(project_root: Path) -> BoundarySpec:
    spec = BoundarySpec(name="editor", root="editor/src")

    backends = spec.pattern("backends", r"^IgnisBackend/", allow_empty=True)
    apple = spec.pattern("apple", APPLE, allow_empty=True)
    asset_manager = spec.pattern("asset-manager", r"(^|/)AssetManager\.h$")
    owner = spec.files("editor-asset-manager", "Assets/EditorAssetManager.cpp")

    windowing = spec.pattern("imgui-glfw", WINDOWING)
    logic = spec.files("logic", "{Assets,Commands,Core,Editing,Project,Utils}/**")
    spec.forbid(logic, windowing, because="only UI/ draws")

    listed = (project_root / "tests/editor_sources.txt").read_text().split()
    tested = spec.files("tested", "{" + ",".join(listed) + "}")
    project = spec.pattern("project", r"(^|/)Project/")
    editor_assets = spec.pattern("editor-assets", r"(^|/)EditorAssetManager\.h$")
    spec.forbid(tested, [project, editor_assets], because="the tests link this file without the editor")

    backends.must_not_be_included(because="the editor uses the engine's interfaces")
    apple.must_not_be_included(because="Apple headers stay in IgnisBackend")
    asset_manager.only_included_by(owner, message="{file}: use Assets/EditorAssetManager.h, not {path}")
    return spec
