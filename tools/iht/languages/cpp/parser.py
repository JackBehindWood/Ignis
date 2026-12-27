from __future__ import annotations

from pathlib import Path

from ...errors import Location, error
from .lexer import Token, TokenKind, tokenize
from ...model import Property, ReflectedType, TypeKind
from ...specifiers import BY_KEYWORD, Specifier, Target, ValueKind

_CLASS, _STRUCT, _ENUM, _PROPERTY = "IG_CLASS", "IG_STRUCT", "IG_ENUM", "IG_PROPERTY"
_MACROS = {_CLASS, _STRUCT, _ENUM, _PROPERTY}
_CONDITIONALS = ("if", "ifdef", "ifndef", "elif", "else", "endif")
_OPEN = {"(": ")", "[": "]", "{": "}"}


class _Parser:
    def __init__(self, path: Path, tokens: list[Token]) -> None:
        self.path = path
        self.tokens = tokens
        self.index = 0
        self.types: list[ReflectedType] = []
        self.scopes: list[str] = []

    def at(self, token: Token) -> Location:
        return Location(self.path, token.line, token.column)

    def fail(self, token: Token, message: str):
        raise error(self.at(token), message)

    def peek(self) -> Token | None:
        return self.tokens[self.index] if self.index < len(self.tokens) else None

    def next(self) -> Token:
        token = self.peek()
        if token is None:
            self.fail(self.tokens[-1], "unexpected end of file")
        self.index += 1
        return token

    def expect(self, text: str) -> Token:
        token = self.next()
        if token.text != text:
            self.fail(token, f"expected '{text}', found '{token.text}'")
        return token

    def identifier(self, what: str) -> Token:
        token = self.next()
        if token.kind is not TokenKind.IDENTIFIER:
            self.fail(token, f"expected {what}, found '{token.text}'")
        return token

    def parse(self) -> list[ReflectedType]:
        pending_namespace: list[str] = []
        while (token := self.peek()) is not None:
            self.index += 1
            if token.text == "namespace":
                pending_namespace = self.namespace_name()
            elif token.text == "{":
                self.scopes.append("::".join(pending_namespace))
                pending_namespace = []
            elif token.text == "}":
                if self.scopes:
                    self.scopes.pop()
            elif token.text == ";":
                pending_namespace = []
            elif token.text in (_CLASS, _STRUCT):
                self.record(token)
            elif token.text == _ENUM:
                self.enum(token, self.namespaces())
            elif token.text == _PROPERTY:
                self.fail(token, "IG_PROPERTY outside an IG_CLASS or IG_STRUCT type")
        return self.types

    def namespace_name(self) -> list[str]:
        parts: list[str] = []
        while (token := self.peek()) is not None and (token.kind is TokenKind.IDENTIFIER or token.text == "::"):
            if token.kind is TokenKind.IDENTIFIER and token.text != "inline":
                parts.append(token.text)
            self.index += 1
        return parts

    def namespaces(self) -> list[str]:
        return [scope for scope in self.scopes if scope]

    def arguments(self) -> list[list[Token]]:
        self.expect("(")
        groups: list[list[Token]] = [[]]
        depth = 0
        while True:
            token = self.next()
            if token.text in _OPEN:
                depth += 1
            elif token.text in _OPEN.values():
                if depth == 0:
                    break
                depth -= 1
            if token.text == "," and depth == 0:
                groups.append([])
            else:
                groups[-1].append(token)
        if groups == [[]]:
            return []
        return groups

    def specifiers(self, macro: Token, groups: list[list[Token]], target: Target) -> dict[Specifier, str | None]:
        result: dict[Specifier, str | None] = {}
        for group in groups:
            if not group:
                self.fail(macro, "empty specifier")
            key, rest = group[0], group[1:]
            specifier = BY_KEYWORD.get(key.text)
            if specifier is None:
                self.fail(key, f"unknown specifier '{key.text}'")
            if target not in specifier.info.targets:
                self.fail(key, f"'{key.text}' cannot be used on a {target.name.lower()}")
            if specifier in result:
                self.fail(key, f"'{key.text}' is given twice")
            result[specifier] = self.value(key, specifier, rest)
        return result

    def value(self, key: Token, specifier: Specifier, rest: list[Token]) -> str | None:
        kind = specifier.info.value
        if kind is ValueKind.NONE:
            if rest:
                self.fail(key, f"'{key.text}' takes no value")
            return None
        if len(rest) < 2 or rest[0].text != "=":
            self.fail(key, f"'{key.text}' needs a value: {key.text}=...")
        value = rest[1:]
        sign = ""
        if kind is ValueKind.NUMBER and value[0].text == "-":
            sign, value = "-", value[1:]
        expected = {
            ValueKind.NUMBER: TokenKind.NUMBER,
            ValueKind.STRING: TokenKind.STRING,
            ValueKind.IDENTIFIER: TokenKind.IDENTIFIER,
        }[kind]
        if len(value) != 1 or value[0].kind is not expected:
            self.fail(key, f"'{key.text}' expects a {kind.name.lower()}")
        return sign + value[0].text

    def record(self, macro: Token) -> None:
        groups = self.arguments()
        kind = TypeKind.STRUCT
        if macro.text == _CLASS:
            kinds = {TypeKind.COMPONENT.value: TypeKind.COMPONENT, TypeKind.SCRIPT.value: TypeKind.SCRIPT}
            first = groups[0] if groups else []
            if len(first) != 1 or first[0].text not in kinds:
                self.fail(macro, "IG_CLASS needs Component or Script as its first argument")
            kind, groups = kinds[first[0].text], groups[1:]
        specifiers = self.specifiers(macro, groups, Target.TYPE)

        keyword = self.next()
        if keyword.text not in ("struct", "class"):
            self.fail(keyword, f"{macro.text} must be followed by a struct or class")
        name = self.identifier("a type name")
        while (token := self.next()).text != "{":
            if token.text == ";" or (token.text == "<" and self.tokens[self.index - 2] is name):
                self.fail(token, f"'{name.text}' must be a non-template type definition")

        reflected = ReflectedType(
            kind=kind,
            name=name.text,
            qualified_name="::".join([*self.namespaces(), name.text]),
            header=self.path,
            location=self.at(name),
            specifiers=specifiers,
        )
        self.types.append(reflected)
        self.body(reflected, public=keyword.text == "struct")

    def body(self, owner: ReflectedType, public: bool) -> None:
        depth = 0
        while True:
            token = self.next()
            if token.kind is TokenKind.DIRECTIVE:
                if token.text[1:].lstrip().startswith(_CONDITIONALS):
                    self.fail(token, f"preprocessor conditionals are not allowed inside '{owner.name}'")
            elif token.text == "{":
                depth += 1
            elif token.text == "}":
                if depth == 0:
                    return
                depth -= 1
            elif depth == 0 and token.text in ("public", "private", "protected") and self.peek().text == ":":
                public = token.text == "public"
            elif token.text == _PROPERTY:
                if depth:
                    self.fail(token, "IG_PROPERTY inside a nested scope")
                if not public:
                    self.fail(token, "IG_PROPERTY fields must be public")
                owner.properties.append(self.property(token))
            elif token.text == _ENUM:
                self.enum(token, [*self.namespaces(), owner.name])
            elif token.text in (_CLASS, _STRUCT):
                self.fail(token, "nested IG_CLASS and IG_STRUCT are not supported")

    def property(self, macro: Token) -> Property:
        specifiers = self.specifiers(macro, self.arguments(), Target.PROPERTY)
        declaration: list[Token] = []
        angle = 0
        while True:
            token = self.next()
            if angle == 0 and token.text in (";", "=", "{"):
                break
            if token.text == "<":
                angle += 1
            elif token.text == ">":
                angle -= 1
            elif angle == 0 and token.text in ("(", ")", "[", ",", ":", "}"):
                self.fail(token, "unsupported declaration after IG_PROPERTY: expected 'Type name = value;'")
            if token.kind is TokenKind.DIRECTIVE or token.text in _MACROS or token.text == "static":
                self.fail(token, f"'{token.text.split()[0]}' is not allowed in a property declaration")
            declaration.append(token)

        if len(declaration) < 2 or declaration[-1].kind is not TokenKind.IDENTIFIER:
            self.fail(macro, "IG_PROPERTY is not followed by a field declaration")
        self.skip_initializer(token)
        name = declaration[-1]
        return Property(name.text, _join(declaration[:-1]), specifiers, self.at(name))

    def skip_initializer(self, stop: Token) -> None:
        depth = 1 if stop.text == "{" else 0
        if stop.text == ";":
            return
        while True:
            token = self.next()
            if token.text in _OPEN:
                depth += 1
            elif token.text in _OPEN.values():
                if depth == 0:
                    self.fail(token, "unterminated property initializer")
                depth -= 1
            elif token.text == ";" and depth == 0:
                return
            elif token.text in _MACROS:
                self.fail(token, "missing ';' before this annotation")

    def enum(self, macro: Token, outer: list[str]) -> None:
        specifiers = self.specifiers(macro, self.arguments(), Target.TYPE)
        self.expect("enum")
        token = self.next()
        if token.text in ("class", "struct"):
            token = self.next()
        if token.kind is not TokenKind.IDENTIFIER:
            self.fail(token, "IG_ENUM needs a named enum")
        name = token
        while (token := self.next()).text != "{":
            if token.text == ";":
                self.fail(token, f"IG_ENUM '{name.text}' must be a definition")

        values: list[str] = []
        while (token := self.next()).text != "}":
            if token.kind is not TokenKind.IDENTIFIER:
                self.fail(token, f"unsupported syntax in enum '{name.text}'")
            values.append(token.text)
            depth = 0
            while (token := self.peek()) is not None:
                if token.text == "}" and depth == 0:
                    break
                self.index += 1
                if token.text in _OPEN:
                    depth += 1
                elif token.text in _OPEN.values():
                    depth -= 1
                elif token.text == "," and depth == 0:
                    break

        self.types.append(
            ReflectedType(
                kind=TypeKind.ENUM,
                name=name.text,
                qualified_name="::".join([*outer, name.text]),
                header=self.path,
                location=self.at(name),
                specifiers=specifiers,
                values=values,
            )
        )


def _join(tokens: list[Token]) -> str:
    text = ""
    previous: Token | None = None
    words = (TokenKind.IDENTIFIER, TokenKind.NUMBER)
    for token in tokens:
        if previous and (previous.text == "," or (previous.kind in words and token.kind in words)):
            text += " "
        text += token.text
        previous = token
    return text


def parse(path: Path, text: str | None = None) -> list[ReflectedType]:
    if text is None:
        text = path.read_text(encoding="utf-8")
    if not any(macro in text for macro in _MACROS):
        return []
    return _Parser(path, tokenize(text, path)).parse()
