"""How Ignis uses its header tool: which modules it scans and the `forge iht` commands."""

from pathlib import Path

import typer

from tools import iht
from tools.iht import cli


def generated_dir(root: Path) -> Path:
    return root / "engine" / "generated"


def modules(root: Path) -> list[iht.Module]:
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


def run(root: Path, command: cli.Command = cli.Command.GENERATE) -> None:
    if cli.run(command, modules(root)):
        raise typer.Exit(code=1)


def add_commands(app: typer.Typer) -> None:
    header_tool = typer.Typer(no_args_is_help=True, help="Ignis Header Tool")

    @header_tool.command()
    def generate(ctx: typer.Context):
        """Write reflection code from annotated headers."""
        run(ctx.obj.project.root, cli.Command.GENERATE)

    @header_tool.command()
    def check(ctx: typer.Context):
        """Validate annotations without writing."""
        run(ctx.obj.project.root, cli.Command.CHECK)

    @header_tool.command()
    def dump(ctx: typer.Context):
        """Print the reflected types as JSON."""
        run(ctx.obj.project.root, cli.Command.DUMP)

    app.add_typer(header_tool, name="iht")
