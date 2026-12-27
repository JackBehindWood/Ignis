import os
import subprocess

_XCODE_DEV = "/Applications/Xcode.app/Contents/Developer"


class ToolchainError(RuntimeError):
    pass


def _run(*command: str) -> subprocess.CompletedProcess:
    return subprocess.run(command, capture_output=True, text=True)


def metal_path() -> str | None:
    result = _run("xcrun", "-find", "metal")
    return result.stdout.strip() if result.returncode == 0 else None


def metal_ok() -> bool:
    result = _run("xcrun", "metal", "--version")
    return result.returncode == 0 and "missing Metal Toolchain" not in result.stdout + result.stderr


def _interactive(*command: str) -> None:
    if subprocess.run(command).returncode != 0:
        raise ToolchainError(f"`{' '.join(command)}` failed")


def install() -> str:
    if path := metal_path():
        if metal_ok():
            return f"xcrun metal: ok ({path})"
        _interactive("xcodebuild", "-downloadComponent", "MetalToolchain")
        return "Metal Toolchain downloaded"

    if _run("xcode-select", "-p").returncode != 0:
        _interactive("xcode-select", "--install")
        return "Xcode Command Line Tools install started; run `forge setup` again when it finishes"

    if not os.path.isdir(_XCODE_DEV):
        raise ToolchainError("The metal compiler was not found; install Xcode, then run `forge setup`.")

    _interactive("sudo", "xcode-select", "-s", _XCODE_DEV)
    _interactive("sudo", "xcodebuild", "-license", "accept")
    return "Switched xcode-select to Xcode.app"
