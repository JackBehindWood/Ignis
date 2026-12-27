from __future__ import annotations

from dataclasses import dataclass
from enum import Enum, Flag, auto


class Target(Flag):
    TYPE = auto()
    PROPERTY = auto()


class ValueKind(Enum):
    NONE = auto()
    NUMBER = auto()
    STRING = auto()
    IDENTIFIER = auto()


@dataclass(frozen=True)
class SpecifierInfo:
    keyword: str
    value: ValueKind
    targets: Target


class Specifier(Enum):
    """Declaration order is the field order of `PropertyMeta`, which designated initializers require."""

    EDIT = SpecifierInfo("Edit", ValueKind.NONE, Target.PROPERTY)
    SAVE = SpecifierInfo("Save", ValueKind.NONE, Target.PROPERTY)
    READ_ONLY = SpecifierInfo("ReadOnly", ValueKind.NONE, Target.PROPERTY)
    DISPLAY_NAME = SpecifierInfo("DisplayName", ValueKind.STRING, Target.TYPE | Target.PROPERTY)
    CATEGORY = SpecifierInfo("Category", ValueKind.STRING, Target.TYPE | Target.PROPERTY)
    TOOLTIP = SpecifierInfo("Tooltip", ValueKind.STRING, Target.PROPERTY)
    MIN = SpecifierInfo("Min", ValueKind.NUMBER, Target.PROPERTY)
    MAX = SpecifierInfo("Max", ValueKind.NUMBER, Target.PROPERTY)
    STEP = SpecifierInfo("Step", ValueKind.NUMBER, Target.PROPERTY)
    COLOUR = SpecifierInfo("Colour", ValueKind.NONE, Target.PROPERTY)
    ANGLE = SpecifierInfo("Angle", ValueKind.NONE, Target.PROPERTY)
    ASSET_TYPE = SpecifierInfo("AssetType", ValueKind.IDENTIFIER, Target.PROPERTY)
    EDIT_IF = SpecifierInfo("EditIf", ValueKind.IDENTIFIER, Target.PROPERTY)
    RENAMED_FROM = SpecifierInfo("RenamedFrom", ValueKind.IDENTIFIER, Target.TYPE | Target.PROPERTY)

    @property
    def info(self) -> SpecifierInfo:
        return self.value


BY_KEYWORD = {specifier.info.keyword: specifier for specifier in Specifier}
