from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path

from .errors import Diagnostic, IhtError
from .languages import Language, driver_for
from .model import ReflectedType, TypeKind
from .validate import validate


@dataclass
class Module:
    scan_dirs: list[Path]
    include_root: Path
    output_dir: Path
    output_stem: str
    register_fn: str
    support_includes: list[str] = field(default_factory=list)
    language: Language = Language.CPP
    # Folders directly under a scan dir that hold no sources.
    excluded_dirs: tuple[str, ...] = ()
    allowed_kinds: tuple[TypeKind, ...] = tuple(TypeKind)
    # Macro that exports the registration function when the module is loaded at run time.
    entry_macro: str = ""
    # Macro naming a digest of this module's headers, for modules built against them.
    abi_macro: str = ""


def _sources(module: Module) -> list[Path]:
    patterns = driver_for(module.language).source_patterns
    found = {
        path
        for root in module.scan_dirs
        for pattern in patterns
        for path in root.rglob(pattern)
        if path.relative_to(root).parts[0] not in module.excluded_dirs
    }
    # Registration order is save order, so it follows the file name and not the walk.
    return sorted(found, key=lambda path: (path.stem, path.as_posix()))


def parse_module(module: Module) -> list[ReflectedType]:
    driver = driver_for(module.language)
    types: list[ReflectedType] = []
    diagnostics: list[Diagnostic] = []
    for path in _sources(module):
        try:
            types.extend(driver.parse(path))
        except IhtError as failure:
            diagnostics.extend(failure.diagnostics)
    if diagnostics:
        raise IhtError(diagnostics)
    validate(types)
    refused = [t for t in types if t.kind not in module.allowed_kinds]
    if refused:
        raise IhtError(
            [Diagnostic(t.location, f"{t.kind.value.lower()} '{t.name}' is not allowed here") for t in refused]
        )
    return types


def check(module: Module) -> list[ReflectedType]:
    return parse_module(module)


def generate(modules: list[Module]) -> list[Path]:
    """Write every module's outputs and delete stale ones; returns the files that changed."""
    outputs: dict[Path, str] = {}
    owned: set[tuple[Path, str]] = set()
    for module in modules:
        driver = driver_for(module.language)
        outputs.update(driver.outputs(module, parse_module(module)))
        owned.update((module.output_dir, suffix) for suffix in driver.generated_suffixes)

    changed: list[Path] = []
    for output_dir, suffix in sorted(owned):
        for path in sorted(output_dir.rglob(f"*{suffix}")):
            if path not in outputs:
                path.unlink()
                changed.append(path)

    for path, content in outputs.items():
        if path.is_file() and path.read_text(encoding="utf-8") == content:
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        # In place: a rename would touch the directory, which forge watches to decide on reconfiguring.
        path.write_text(content, encoding="utf-8")
        changed.append(path)
    return changed
