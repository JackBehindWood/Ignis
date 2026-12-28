# Renderer research

How other renderers solve view state, pass resources, history and binding, and what Ignis takes from them. Looked up 2026-12-28; check a source again before building on an API detail.

## Comparison

| System | Verified | Take | Skip, and why |
|---|---|---|---|
| Unreal RDG | parameter structs declare a pass's resources; resolved only inside the pass lambda; `QueueTextureExtraction`/`RegisterExternalTexture` carry textures across graphs | resolve-inside-pass, asserted | parameter structs: need macros or IHT work; revisit when the binder hurts. Manual extraction: a history object is simpler |
| Unreal `FSceneView` | per-view matrices and uniform buffer; persistent state is a separate `State`, may be null (thumbnails) | view object; thumbnails need none | the view/state split: one object is enough at our size |
| Unity SRP | graph keeps nothing between executions; persistent textures are imported; URP history may be null on frame 1; binds by name | imported history with a validity flag; names | string-to-ID registry and global bindings: hidden state |
| Filament | execute gets `FrameGraphResources const&`, `get(handle)`; `FrameHistory` ring with `commit()`; capped lambda size | `RGResources`, history commit | handle versioning (`write` invalidates the old handle): passes here are already declared in execution order |
| Frostbite FrameGraph | **not verified** (EA page 404, GDC vault is login-gated) | from the earlier audit only: setup/execute split, imported persistent resources | nothing decided on it |
| Granite | `add_history_input`, physical history view may be null; binds by (set, binding), no names | (set, binding) as the GRI slot; history declared in the graph | history derived automatically from pass inputs: explicit import is clearer |
| The Forge | current headers bind by index; FSL Shader Resource Table removes runtime reflection; sets by update frequency | rebinding by frequency is the later upgrade path | SRT: needs its own shader language |

Sources: dev.epicgames.com (render-dependency-graph, FSceneView), docs.unity3d.com (render-graph-fundamentals, get-previous-frames), github.com/google/filament (`fg/FrameGraph.h`, `fg/FrameGraphResources.h`, `FrameHistory.h`), themaister.net (render graphs deep dive) and Granite `render_graph.hpp`, `command_buffer.hpp`, The-Forge `IGraphics.h` and FSL guide. Also unverified: `FSceneViewState` contents, Filament's behaviour on undeclared access.

## Revisit when
- The binder hurts (typos, string lookups, missed bindings): parameter structs, or rebinding by update frequency.
- A second backend arrives: `GRIBinding` is (set, binding); buffer index = set is Metal mapping only.
- Steps 8 to 11 need Frostbite-style aliasing or async compute: read the talk first, it is unverified here.
