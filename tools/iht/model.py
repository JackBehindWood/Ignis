from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
from pathlib import Path

from .errors import Location
from .specifiers import Specifier


class TypeKind(Enum):
    COMPONENT = "Component"
    SCRIPT = "Script"
    STRUCT = "Struct"
    ENUM = "Enum"


@dataclass
class Property:
    name: str
    declared_type: str
    specifiers: dict[Specifier, str | None]
    location: Location


@dataclass
class ReflectedType:
    kind: TypeKind
    name: str
    qualified_name: str
    header: Path
    location: Location
    specifiers: dict[Specifier, str | None] = field(default_factory=dict)
    properties: list[Property] = field(default_factory=list)
    values: list[str] = field(default_factory=list)
