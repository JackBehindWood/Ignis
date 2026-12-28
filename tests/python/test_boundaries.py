from pathlib import Path

import pytest
from pyforge.boundaries import Boundaries

from tools.forge_plugin.boundaries import ignis_boundaries

REPO = Path(__file__).resolve().parents[2]
SUITE = ignis_boundaries(REPO)
ENGINE = Boundaries(SUITE.specs["engine"])
EDITOR = Boundaries(SUITE.specs["editor"])


def _violations(boundaries, tmp_path, file, include):
    path = tmp_path / boundaries.spec.root / file
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"#include {include}\n")
    return boundaries.check(tmp_path)


@pytest.mark.parametrize("boundaries", [ENGINE, EDITOR], ids=["engine", "editor"])
def test_real_tree_is_clean(boundaries):
    assert boundaries.dead_parts(REPO) + boundaries.check(REPO) + boundaries.stale_waivers(REPO) == []


@pytest.mark.parametrize("file, include", [
    ("Ignis/Math/A.h", '"Ignis/Core/Log.h"'),
    ("Ignis/Events/A.h", "<Ignis/Scene/Scene.h>"),
    ("Ignis/Asset/A.h", "<Ignis/Rendering/Renderer.h>"),
    ("Ignis/Rendering/A.h", '"Ignis/Asset/Asset.h"'),
    ("Ignis/Core/A.h", '"Ignis/Scene/Scene.h"'),
    ("Ignis/Rendering/Core/A.h", '"Ignis/Rendering/Passes/ShadowPass.h"'),
    ("Ignis/Rendering/Passes/A.h", '"Ignis/Rendering/Pipeline/SceneRenderer.h"'),
    ("Ignis/Rendering/Passes/A.cpp", '"Ignis/Rendering/Pipeline/ForwardPipeline.h"'),
    ("Ignis/Rendering/A.cpp", '"IgnisBackend/Metal/MetalGRI.h"'),
    ("Ignis/Rendering/GRI/GRI.cpp", '"IgnisBackend/spirv/SpirvCompiler.h"'),
    ("Ignis/Core/A.cpp", '"IgnisBackend/macOS/Shell.h"'),
    ("Ignis/Core/A.cpp", "<Metal/Metal.hpp>"),
    ("Ignis/Scene/A.cpp", "<imgui/imgui.h>"),
    ("IgnisBackend/Metal/A.cpp", "<Ignis.h>"),
    ("IgnisBackend/Metal/A.cpp", '"Ignis/Scene/Scene.h"'),
])
def test_engine_rule_fires(tmp_path, file, include):
    assert len(_violations(ENGINE, tmp_path, file, include)) == 1


@pytest.mark.parametrize("file, include", [
    ("Ignis/Rendering/GRI/GRI.cpp", '"IgnisBackend/Metal/MetalGRI.h"'),
    ("Ignis/Rendering/Shaders/ShaderCompiler.cpp", '"IgnisBackend/spirv/SpirvCompiler.h"'),
    ("Ignis/UI/A.cpp", "<imgui/imgui.h>"),
    ("IgnisBackend/Metal/A.cpp", "<Metal/Metal.hpp>"),
])
def test_engine_exception_is_allowed(tmp_path, file, include):
    assert _violations(ENGINE, tmp_path, file, include) == []


@pytest.mark.parametrize("include", ['"IgnisBackend/Metal/MetalGRI.h"', "<Metal/Metal.hpp>", "<Ignis/Asset/AssetManager.h>"])
def test_editor_rule_fires(tmp_path, include):
    assert len(_violations(EDITOR, tmp_path, "UI/A.cpp", include)) == 1


def test_only_editor_asset_manager_includes_asset_manager(tmp_path):
    assert _violations(EDITOR, tmp_path, "Assets/EditorAssetManager.cpp", '"Ignis/Asset/AssetManager.h"') == []


@pytest.mark.parametrize("file, include", [
    ("Commands/CommandDispatcher.cpp", '"Project/ProjectManager.h"'),
    ("Commands/CommandDispatcher.h", '"Assets/EditorAssetManager.h"'),
    ("Assets/A.cpp", "<imgui.h>"),
    ("Assets/Browser/A.cpp", "<imgui.h>"),
    ("Commands/A.cpp", "<imgui.h>"),
    ("Core/A.cpp", "<imgui.h>"),
    ("Editing/A.cpp", "<imgui.h>"),
    ("Project/A.cpp", "<imgui.h>"),
    ("Utils/A.cpp", "<imgui.h>"),
])
def test_editor_logic_rule_fires(tmp_path, file, include):
    assert len(_violations(EDITOR, tmp_path, file, include)) == 1
