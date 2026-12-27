from __future__ import annotations

from .errors import Diagnostic, IhtError
from .model import ReflectedType, TypeKind
from .specifiers import Specifier


def validate(types: list[ReflectedType]) -> None:
    diagnostics: list[Diagnostic] = []
    names: dict[str, ReflectedType] = {}

    for reflected in types:
        for name in filter(None, (reflected.name, reflected.specifiers.get(Specifier.RENAMED_FROM))):
            if name in names:
                diagnostics.append(
                    Diagnostic(reflected.location, f"type name '{name}' is already used at {names[name].location}")
                )
            names[name] = reflected
        if reflected.kind is TypeKind.ENUM and not reflected.values:
            diagnostics.append(Diagnostic(reflected.location, f"enum '{reflected.name}' has no values"))
        _validate_properties(reflected, diagnostics)

    if diagnostics:
        raise IhtError(diagnostics)


def _validate_properties(reflected: ReflectedType, diagnostics: list[Diagnostic]) -> None:
    fields = {prop.name for prop in reflected.properties}
    keys: set[str] = set()
    for prop in reflected.properties:
        for key in filter(None, (prop.name, prop.specifiers.get(Specifier.RENAMED_FROM))):
            if key in keys:
                diagnostics.append(Diagnostic(prop.location, f"'{key}' is used by two properties"))
            keys.add(key)

        condition = prop.specifiers.get(Specifier.EDIT_IF)
        if condition and (condition == prop.name or condition not in fields):
            diagnostics.append(Diagnostic(prop.location, f"EditIf names no other property: '{condition}'"))

        if Specifier.COLOUR in prop.specifiers and Specifier.ANGLE in prop.specifiers:
            diagnostics.append(Diagnostic(prop.location, "Colour and Angle exclude each other"))

        low, high = prop.specifiers.get(Specifier.MIN), prop.specifiers.get(Specifier.MAX)
        if low and high and _number(low) > _number(high):
            diagnostics.append(Diagnostic(prop.location, "Min is greater than Max"))


def _number(text: str) -> float:
    return float(text.replace("'", "").rstrip("fFlLuU"))
