"""What a source language provides: which files hold annotations, how to read them and what to write."""

from __future__ import annotations

from pathlib import Path
from typing import TYPE_CHECKING, Protocol

from ..model import ReflectedType

if TYPE_CHECKING:
    from ..driver import Module


class LanguageDriver(Protocol):
    source_patterns: tuple[str, ...]
    # Files with these endings under an output folder belong to IHT and are deleted when stale.
    generated_suffixes: tuple[str, ...]

    def parse(self, path: Path) -> list[ReflectedType]: ...

    def outputs(self, module: Module, types: list[ReflectedType]) -> dict[Path, str]: ...
