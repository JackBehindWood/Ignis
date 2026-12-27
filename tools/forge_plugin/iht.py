"""How Ignis uses its header tool: which modules it scans and the `forge iht` commands."""

import shutil
from pathlib import Path

import typer

from tools import iht
from tools.iht import cli


def generated_dir(root: Path) -> Path:
    return root / "engine" / "generated"


# Project folders the editor writes itself, its trash among them; tools/premake/scripts.lua skips the same ones.
GENERATED_PROJECT_DIRS = ("build", "cache", ".ignis_trash")
# What building a project's scripts leaves under its build folder.
SCRIPT_BUILD_DIRS = ("bin", "obj", "generated")


def game_projects(root: Path) -> list[Path]:
    return sorted(path for path in (root / "editor" / "projects").glob("*") if path.is_dir())


def remove_script_build(project: Path) -> None:
    for name in SCRIPT_BUILD_DIRS:
        shutil.rmtree(project / "build" / name, ignore_errors=True)


def clean(root: Path) -> None:
    shutil.rmtree(generated_dir(root), ignore_errors=True)
    for project in game_projects(root):
        remove_script_build(project)


def prune(root: Path) -> None:
    """Drop the build output of projects whose last script is gone, so no old library gets loaded."""
    with_scripts = set(script_projects(root))
    for project in game_projects(root):
        if project not in with_scripts:
            remove_script_build(project)


def script_projects(root: Path) -> list[Path]:
    """Projects holding any C++ file; where in the project is the user's choice."""
    return [
        project
        for project in game_projects(root)
        if any(
            path.relative_to(project).parts[0] not in GENERATED_PROJECT_DIRS
            for pattern in ("*.h", "*.cpp")
            for path in project.rglob(pattern)
        )
    ]


def modules(root: Path) -> list[iht.Module]:
    engine_src = root / "engine" / "src"
    engine = iht.Module(
        scan_dirs=[engine_src],
        include_root=engine_src,
        output_dir=generated_dir(root),
        output_stem="Ignis/Reflection/Engine",
        register_fn="register_all_scene_components",
        support_includes=["Ignis/Scene/ReflectedScene.h"],
        abi_macro="IG_ENGINE_ABI",
    )
    scripts = [
        iht.Module(
            scan_dirs=[project],
            include_root=project,
            excluded_dirs=GENERATED_PROJECT_DIRS,
            output_dir=project / "build" / "generated",
            output_stem="Scripts",
            register_fn="register_project_scripts",
            support_includes=["Ignis/Scene/ReflectedScene.h", "Ignis/Reflection/Engine.gen.h", "Ignis/Scripting/ModuleAbi.h"],
            # EnTT storage for a type from a module would outlive it.
            allowed_kinds=(iht.TypeKind.SCRIPT, iht.TypeKind.STRUCT, iht.TypeKind.ENUM),
            entry_macro="IG_SCRIPT_MODULE",
        )
        for project in script_projects(root)
    ]
    return [engine, *scripts]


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
