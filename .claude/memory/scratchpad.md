## IHT 2.0, session C (branch IHT-2.0; sessions A and B done)
- [ ] Jack checks session B in the editor (inspector, undo, delete undo, play/stop)
- [ ] Platform module loader interface + macOS implementation; `IG_MODULE_EXPORT`
- [ ] Premake: one script library per `editor/projects/<name>/scripts/`, per-system link flags; editor exports symbols
- [ ] IHT module for project scripts (engine headers as reference types); generated registration takes a `ModuleId`
- [ ] ABI and build configuration check on load
- [ ] Hot reload while stopped: unique copy, hidden visibility, failed build keeps the old module
- [ ] Script UI: class picker, property fields from `saved_properties`, new script template, build errors, reload status
- [ ] `forge compile <target>` in pyforge (ask Jack first), docs
