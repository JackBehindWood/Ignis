## IHT 2.0, session C (branch IHT-2.0; sessions A and B done)
- [ ] Jack checks sessions B and C in the editor (inspector, undo, play/stop, class picker, New Script, Build Scripts, reload)
- [x] Platform module loader interface + macOS implementation; `IG_MODULE_EXPORT`
- [x] Premake: one script library per `editor/projects/<name>/scripts/`, per-system link flags; editor exports symbols
- [x] IHT module for project scripts (engine headers as reference types); generated registration takes a `ModuleId`
- [x] ABI and build configuration check on load
- [x] Hot reload while stopped: unique copy, hidden visibility, failed build keeps the old module
- [x] Script UI: class picker, property fields from `saved_properties`, new script template, build errors, reload status
- [ ] `forge compile <target>` in pyforge (ask Jack first), docs

## Renderer V2, step 1: GPU foundations (branch renderer-v2)
- [x] Failing test: frames in flight are bounded, allocator regions rotate
- [x] `wait_for_frames`, per-frame allocator regions
- [x] Single command buffer for compute and graphics
- [x] Per-frame buffers in `SceneRenderer` and `EditorSceneOverlay`
- [x] Debug groups
- [ ] GPU pass timings
- [ ] Reversed-Z
