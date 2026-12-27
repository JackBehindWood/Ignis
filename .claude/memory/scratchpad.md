## Forge migration (plan: design.md "Session 4: Premake cleanup")

Sessions 1–3 done. pyforge 0.3.0 is pushed (ea89de1).

### Session 4: Premake cleanup
- [x] Audit the whole migration and pyforge gaps; report findings
- [x] `forge.project_defaults()` + workspace-level configuration filters
- [x] yaml-cpp and SPIRV-Cross as `kind = "static"` in `forge.toml`
- [x] Debug/release/dist compile, `forge test`, editor renders
- [x] Update `build.md`
- [x] Include-order bug: component header sorting before CameraComponent.h
- [x] pyforge 0.3.1: `<...>` + relative includes, launch.json merge, stale VS Code excludes
- [x] Plugin: `boundaries.py`, `tests/python/test_boundaries.py`, IHT invalidation, DXC version sort
- [x] Repo fixes: docs-build glob, `.vscode` stale entries, `*.igproject.lock` ignore
