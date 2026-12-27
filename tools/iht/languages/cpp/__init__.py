from __future__ import annotations

import hashlib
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
        outputs = {
            module.output_dir / header_name: emitter.header(types, includes, module.register_fn),
            module.output_dir / f"{module.output_stem}.gen.cpp": emitter.source(
                types, header_name, module.support_includes, module.register_fn, module.entry_macro
            ),
        }
        if module.abi_macro:
            outputs[module.output_dir / f"{module.output_stem}Abi.gen.h"] = emitter.abi(
                module.abi_macro, self._digest(module.include_root)
            )
        return outputs

    def _digest(self, root: Path) -> str:
        digest = hashlib.sha256()
        for path in sorted(root.rglob("*.h"), key=lambda p: p.relative_to(root).as_posix()):
            digest.update(path.relative_to(root).as_posix().encode())
            digest.update(path.read_bytes().replace(b"\r\n", b"\n"))
        return digest.hexdigest()[:16]
