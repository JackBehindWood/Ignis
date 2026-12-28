# Step 9: Forward+ and Deferred (design.md "Renderer V2 step 9")

No git checkout/switch/push/stash/worktree. Leave AssetRegistry.yaml, TestProject.igproject, imgui.ini, TestProject/.ignis/ and lighting_lab.igscene uncommitted. Tests only at checkpoints.

- [x] 1. Render graph: reader depends on the latest earlier writer; test. Checkpoint 0 + commit
- [ ] 2. Formats RGB10A2Unorm, R8Unorm
- [ ] 3. GBuffer.hlsl, IG_GBUFFER, material pipelines, shading path switch
- [ ] 4. GBufferPass, DeferredLightingPass, DeferredPipeline
- [ ] 5. Checkpoint A: test_deferred.cpp, precision gate, commit
- [ ] 6. View > Shading, engine.cfg setting
- [ ] 7. Docs, roadmap reorder (10 TAA, 11 post stack), project_state. Checkpoint B, validation, cost numbers, commit
