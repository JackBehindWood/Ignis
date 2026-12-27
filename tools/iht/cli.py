from __future__ import annotations

import argparse
import json
import sys
from dataclasses import asdict
from enum import Enum
from pathlib import Path

from .driver import Module, check, generate
from .errors import IhtError
from .languages import Language


class Command(Enum):
    GENERATE = "generate"
    CHECK = "check"
    DUMP = "dump"


def to_json(types) -> str:
    def plain(value):
        if isinstance(value, dict):
            return {plain(k): plain(v) for k, v in value.items()}
        if isinstance(value, list):
            return [plain(v) for v in value]
        if isinstance(value, Enum):
            return value.name
        if isinstance(value, Path):
            return value.as_posix()
        return value

    return json.dumps([plain(asdict(t)) for t in types], indent=2)


def run(command: Command, modules: list[Module]) -> int:
    try:
        if command is Command.GENERATE:
            changed = generate(modules)
            print(f"IHT: {len(changed)} file(s) updated" if changed else "IHT: no changes")
        elif command is Command.CHECK:
            count = sum(len(check(module)) for module in modules)
            print(f"IHT: {count} type(s) OK")
        else:
            print(to_json([t for module in modules for t in check(module)]))
    except IhtError as failure:
        print(failure, file=sys.stderr)
        return 1
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="iht", description="Ignis Header Tool")
    parser.add_argument("command", type=Command, choices=list(Command), metavar="generate|check|dump")
    parser.add_argument("--scan", type=Path, action="append", required=True)
    parser.add_argument("--include-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--stem", required=True, help="output path under --out, without .gen.h")
    parser.add_argument("--register", required=True, help="name of the registration function")
    parser.add_argument("--include", action="append", default=[], help="extra include for the generated source")
    parser.add_argument("--language", type=Language, choices=list(Language), default=Language.CPP, metavar="cpp")
    args = parser.parse_args(argv)
    module = Module(args.scan, args.include_root, args.out, args.stem, args.register, args.include, args.language)
    return run(args.command, [module])
