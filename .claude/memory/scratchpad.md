## Rules
- Ask before any scripted GUI input; editor-window screenshots only; don't commit or push; leave `.claude/settings.json` alone.
- Don't kill an editor you didn't start; back up `imgui.ini` and TestProject before editor runs.
- Verify with `forge boundaries check`, `forge compile`, `forge test`; `MTL_DEBUG_LAYER=1` stays free of assertions.

## Session 2026-12-27 (PBR bugs, shader cache roots; plan approved)
- [x] Archive and trim design.md and scratchpad.md; design entries
- [x] Baseline: boundaries, compile, test
- [x] A1 tangent frame (test first)
- [x] A2 OBJ v flip
- [x] A3 OBJ normals
- [x] A4 back-face normals
- [x] A5 non-uniform scale normals
- [x] B shader cache roots, delete stale caches
- [x] Verify, editor run, docs, project_state
- [x] Write the handoff prompt for the next PBR session

## Open
See design.md "Open features" and "Known limits".
