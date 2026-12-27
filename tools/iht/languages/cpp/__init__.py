from __future__ import annotations

from pathlib import Path

from ...model import ReflectedType
from . import emitter
from .parser import parse


class CppDriver:
    source_patterns = ("*.h",)
    generated_suffixes = (".gen.h", ".gen.cpp")

    def parse(self, path: Path) -> list[ReflectedType]:
        return parse(path)

    def outputs(self, module, types: list[ReflectedType]) -> dict[Path, str]:
        header_name = f"{module.output_stem}.gen.h"
        includes = list(dict.fromkeys(t.header.relative_to(module.include_root).as_posix() for t in types))
        return {
            module.output_dir / header_name: emitter.header(types, includes, module.register_fn),
            module.output_dir / f"{module.output_stem}.gen.cpp": emitter.source(
                types, header_name, module.support_includes, module.register_fn
            ),
        }
