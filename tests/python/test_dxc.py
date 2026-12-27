import pytest

from tools.forge_plugin import dxc


def _fake_install(root):
    dylib = dxc.vendor_dir(root) / "lib" / dxc.DYLIB
    dylib.parent.mkdir(parents=True)
    dylib.write_text("old")
    return dylib


def _fake_sdk(root):
    (root / "lib").mkdir(parents=True)
    (root / "lib" / dxc.DYLIB).write_text("new")
    (root / "include" / "dxc").mkdir(parents=True)
    (root / "include" / "dxc" / "dxcapi.h").write_text("")
    return root


def test_installed_dxc_is_left_alone(tmp_path):
    dylib = _fake_install(tmp_path)

    assert dxc.install(tmp_path) is False
    assert dylib.read_text() == "old"


def test_update_without_sdk_keeps_existing_files(tmp_path, monkeypatch):
    dylib = _fake_install(tmp_path)
    monkeypatch.setattr(dxc, "find_vulkan_sdk", lambda: None)

    with pytest.raises(dxc.DxcError):
        dxc.install(tmp_path, update=True)
    assert dylib.read_text() == "old"


def test_update_copies_from_sdk(tmp_path, monkeypatch):
    dylib = _fake_install(tmp_path)
    sdk = _fake_sdk(tmp_path / "sdk")
    monkeypatch.setattr(dxc, "find_vulkan_sdk", lambda: sdk)

    assert dxc.install(tmp_path, update=True) is True
    assert dylib.read_text() == "new"
    assert (dxc.vendor_dir(tmp_path) / "include" / "dxc" / "dxcapi.h").is_file()


def test_newest_sdk_wins_by_version_number(tmp_path, monkeypatch):
    for version in ("1.4.99.0", "1.4.350.0"):
        _fake_sdk(tmp_path / "VulkanSDK" / version / "macOS")
    monkeypatch.delenv("VULKAN_SDK", raising=False)
    monkeypatch.setattr(dxc.Path, "home", lambda: tmp_path)

    assert dxc.find_vulkan_sdk() == tmp_path / "VulkanSDK" / "1.4.350.0" / "macOS"
