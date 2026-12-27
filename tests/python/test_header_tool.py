from tools.forge_plugin import generated_dir, run_header_tool
from tools.forge_plugin.iht import manifest

HEADER = """#pragma once

IG_CLASS(Component)
struct HealthComponent
{
    IG_PROPERTY(SaveGame)
    float health = 100.0f;
};
"""


def _write_component(root, text=HEADER):
    header = root / "engine" / "src" / "Ignis" / "Scene" / "HealthComponent.h"
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text(text)
    return header


def _generated(root, name):
    return generated_dir(root) / "Ignis" / "Scene" / name


def test_generates_header_and_registry(tmp_path):
    _write_component(tmp_path)
    run_header_tool(tmp_path, tmp_path / "manifest")

    assert "health" in _generated(tmp_path, "HealthComponent.gen.h").read_text()
    assert "HealthComponent" in _generated(tmp_path, "SceneRegistry.gen.cpp").read_text()
    assert (tmp_path / "manifest" / "iht_manifest.json").is_file()


def test_picks_up_added_property(tmp_path):
    _write_component(tmp_path)
    run_header_tool(tmp_path, tmp_path / "manifest")

    _write_component(tmp_path, HEADER.replace("};", "    IG_PROPERTY(SaveGame)\n    float armor = 0.0f;\n};"))
    run_header_tool(tmp_path, tmp_path / "manifest")

    assert "armor" in _generated(tmp_path, "HealthComponent.gen.h").read_text()


def test_removes_output_of_deleted_header(tmp_path):
    header = _write_component(tmp_path)
    run_header_tool(tmp_path, tmp_path / "manifest")

    header.unlink()
    run_header_tool(tmp_path, tmp_path / "manifest")

    assert not _generated(tmp_path, "HealthComponent.gen.h").exists()


def test_restores_deleted_output(tmp_path):
    _write_component(tmp_path)
    run_header_tool(tmp_path, tmp_path / "manifest")

    _generated(tmp_path, "HealthComponent.gen.h").unlink()
    run_header_tool(tmp_path, tmp_path / "manifest")

    assert _generated(tmp_path, "HealthComponent.gen.h").is_file()


def test_generator_change_regenerates_output(tmp_path, monkeypatch):
    _write_component(tmp_path)
    run_header_tool(tmp_path, tmp_path / "manifest")
    _generated(tmp_path, "HealthComponent.gen.h").write_text("stale")

    monkeypatch.setattr(manifest, "generator_hash", lambda: "changed")
    run_header_tool(tmp_path, tmp_path / "manifest")

    assert "health" in _generated(tmp_path, "HealthComponent.gen.h").read_text()
