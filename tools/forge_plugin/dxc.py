import os
import shutil
from pathlib import Path

DYLIB = "libdxcompiler.dylib"


class DxcError(RuntimeError):
    pass


def vendor_dir(root: Path) -> Path:
    return root / "engine" / "vendor" / "dxc"


def installed(root: Path) -> bool:
    return (vendor_dir(root) / "lib" / DYLIB).is_file()


def _version_key(path: Path) -> list[int]:
    return [int(part) for part in path.name.split(".") if part.isdigit()]


def find_vulkan_sdk() -> Path | None:
    candidates = []
    if env := os.environ.get("VULKAN_SDK"):
        candidates.append(Path(env))

    sdk_root = Path.home() / "VulkanSDK"
    if sdk_root.is_dir():
        candidates += [version / "macOS" for version in sorted(sdk_root.iterdir(), key=_version_key, reverse=True)]

    return next((sdk for sdk in candidates if (sdk / "lib" / DYLIB).is_file() and (sdk / "include" / "dxc").is_dir()), None)


def install(root: Path, update: bool = False) -> bool:
    """Returns False when DXC is already installed and `update` is off."""
    if installed(root) and not update:
        return False

    sdk = find_vulkan_sdk()
    if sdk is None:
        raise DxcError(
            "LunarG Vulkan SDK not found; it supplies libdxcompiler.dylib and WinAdapter.h. "
            "Install it from https://vulkan.lunarg.com/sdk/home#mac, then run `forge setup`."
        )

    dest = vendor_dir(root)
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(sdk / "include" / "dxc", dest / "include" / "dxc")
    (dest / "lib").mkdir(parents=True)
    shutil.copy2(sdk / "lib" / DYLIB, dest / "lib" / DYLIB)
    return True
