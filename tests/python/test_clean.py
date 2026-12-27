from types import SimpleNamespace

from tools.forge_plugin import forge_post_clean, generated_dir


def test_clean_removes_generated_headers(tmp_path):
    generated_dir(tmp_path).mkdir(parents=True)

    forge_post_clean(SimpleNamespace(project=SimpleNamespace(root=tmp_path)))

    assert not generated_dir(tmp_path).exists()
