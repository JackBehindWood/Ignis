import shutil
import subprocess
from pathlib import Path

import typer
from pyforge.api import RunContext, hookimpl

from tools import iht
from tools.iht import cli as iht_cli

from . import dxc, toolchain
from .boundaries import ignis_boundaries

HOOKS_PATH = ".githooks"


def generated_dir(root: Path) -> Path:
    return root / "engine" / "generated"


def iht_modules(root: Path) -> list[iht.Module]:
    engine_src = root / "engine" / "src"
    return [
        iht.Module(
            scan_dirs=[engine_src],
            include_root=engine_src,
            output_dir=generated_dir(root),
            output_stem="Ignis/Reflection/Engine",
            register_fn="register_all_scene_components",
            support_includes=["Ignis/Scene/ReflectedScene.h"],
        )
    ]


def run_header_tool(root: Path, command: iht_cli.Command = iht_cli.Command.GENERATE) -> None:
    if iht_cli.run(command, iht_modules(root)):
        raise typer.Exit(code=1)


def _fail(message: str) -> typer.Exit:
    typer.secho(f"✗ {message}", fg="red", err=True)
    return typer.Exit(code=1)


def _install_dxc(root: Path, update: bool = False) -> None:
    try:
        if dxc.install(root, update):
            typer.echo(f"DXC installed at {dxc.vendor_dir(root)}")
    except dxc.DxcError as error:
        raise _fail(str(error))


def _git(root: Path, *args: str) -> str:
    return subprocess.run(["git", *args], cwd=root, capture_output=True, text=True).stdout


def doctor_checks(root: Path) -> list[tuple[str, bool]]:
    submodules = _git(root, "submodule", "status").splitlines()
    return [
        ("DXC (engine/vendor/dxc/)", dxc.installed(root)),
        ("Metal toolchain", toolchain.metal_ok()),
        ("git submodules", all(not line.startswith("-") for line in submodules)),
        (f"git hooks ({HOOKS_PATH})", _git(root, "config", "core.hooksPath").strip() == HOOKS_PATH),
    ]


@hookimpl
def forge_boundaries(ctx: RunContext):
    return ignis_boundaries(ctx.project.root)


@hookimpl
def forge_pre_configure(ctx: RunContext) -> None:
    _install_dxc(ctx.project.root)
    run_header_tool(ctx.project.root)


@hookimpl
def forge_pre_compile(ctx: RunContext) -> None:
    run_header_tool(ctx.project.root)


@hookimpl
def forge_post_clean(ctx: RunContext) -> None:
    shutil.rmtree(generated_dir(ctx.project.root), ignore_errors=True)


@hookimpl
def forge_commands(app: typer.Typer) -> None:
    @app.command()
    def setup(ctx: typer.Context, update: bool = typer.Option(False, "--update", help="Reinstall DXC from the Vulkan SDK.")):
        """Install DXC and the Metal toolchain."""
        _install_dxc(ctx.obj.project.root, update)
        try:
            typer.echo(toolchain.install())
        except toolchain.ToolchainError as error:
            raise _fail(str(error))

    hooks = typer.Typer(no_args_is_help=True, help="Git hooks")

    @hooks.command()
    def install(ctx: typer.Context):
        """Point git at .githooks (clang-format on commit)."""
        subprocess.run(["git", "config", "core.hooksPath", HOOKS_PATH], cwd=ctx.obj.project.root, check=True)
        typer.echo(f"Git hooks installed at {HOOKS_PATH}/")

    app.add_typer(hooks, name="hooks")

    header_tool = typer.Typer(no_args_is_help=True, help="Ignis Header Tool")

    @header_tool.command()
    def generate(ctx: typer.Context):
        """Write reflection code from annotated headers."""
        run_header_tool(ctx.obj.project.root, iht_cli.Command.GENERATE)

    @header_tool.command()
    def check(ctx: typer.Context):
        """Validate annotations without writing."""
        run_header_tool(ctx.obj.project.root, iht_cli.Command.CHECK)

    @header_tool.command()
    def dump(ctx: typer.Context):
        """Print the reflected types as JSON."""
        run_header_tool(ctx.obj.project.root, iht_cli.Command.DUMP)

    app.add_typer(header_tool, name="iht")

    @app.command()
    def doctor(ctx: typer.Context):
        """Check DXC, the Metal toolchain, submodules and git hooks."""
        checks = doctor_checks(ctx.obj.project.root)
        for label, ok in checks:
            typer.echo(f"  {'✓' if ok else '✗'}  {label}")
        if not all(ok for _, ok in checks):
            raise typer.Exit(code=1)
