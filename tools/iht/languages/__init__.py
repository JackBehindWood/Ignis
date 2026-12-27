from __future__ import annotations

from enum import Enum

from .base import LanguageDriver
from .cpp import CppDriver


class Language(Enum):
    CPP = "cpp"


_DRIVERS: dict[Language, LanguageDriver] = {Language.CPP: CppDriver()}


def driver_for(language: Language) -> LanguageDriver:
    return _DRIVERS[language]


__all__ = ["Language", "LanguageDriver", "driver_for"]
