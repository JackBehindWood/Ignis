from types import SimpleNamespace

from tools.forge_plugin import forge_post_clean, generated_dir, iht


def test_clean_removes_generated_headers(tmp_path):
    generated_dir(tmp_path).mkdir(parents=True)

    forge_post_clean(SimpleNamespace(project=SimpleNamespace(root=tmp_path)))

    assert not generated_dir(tmp_path).exists()


def _project(root, name, script=None):
    project = root / "editor" / "projects" / name
    (project / "build" / "bin").mkdir(parents=True)
    (project / "build" / "keep").mkdir()
    if script:
        (project / "assets").mkdir()
        (project / "assets" / script).write_text("")
    return project


def test_clean_removes_script_build_output_only(tmp_path):
    project = _project(tmp_path, "Game", "Mover.h")

    forge_post_clean(SimpleNamespace(project=SimpleNamespace(root=tmp_path)))

    assert not (project / "build" / "bin").exists()
    assert (project / "build" / "keep").exists()
    assert (project / "assets" / "Mover.h").exists()


def test_prune_only_touches_projects_without_scripts(tmp_path):
    scripted = _project(tmp_path, "Scripted", "Mover.h")
    emptied = _project(tmp_path, "Emptied")

    iht.prune(tmp_path)

    assert (scripted / "build" / "bin").exists()
    assert not (emptied / "build" / "bin").exists()


def test_trashed_scripts_are_not_sources(tmp_path):
    project = _project(tmp_path, "Game")
    (project / ".ignis_trash").mkdir()
    (project / ".ignis_trash" / "Mover_1.h").write_text("")

    assert iht.script_projects(tmp_path) == []
