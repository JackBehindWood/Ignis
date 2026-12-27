from __future__ import annotations

import re
from dataclasses import dataclass
from enum import Enum, auto
from pathlib import Path

from ...errors import Location, error


class TokenKind(Enum):
    IDENTIFIER = auto()
    NUMBER = auto()
    STRING = auto()
    CHAR = auto()
    PUNCTUATION = auto()
    DIRECTIVE = auto()


@dataclass(frozen=True)
class Token:
    kind: TokenKind
    text: str
    line: int
    column: int


_PATTERN = re.compile(
    r"""
    (?P<space>\s+)
  | (?P<comment>//(?:\\\n|[^\n])*|/\*.*?\*/)
  | (?P<raw>(?:u8|u|U|L)?R"(?P<delim>[^()\\\s]{0,16})\(.*?\)(?P=delim)")
  | (?P<string>(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*")
  | (?P<number>\.?\d(?:[eEpP][+-]|'?[\w.])*)
  | (?P<char>(?:u8|u|U|L)?'(?:\\.|[^'\\\n])+')
  | (?P<identifier>[A-Za-z_]\w*)
  | (?P<punctuation>::|->|\.\.\.|[^\s])
    """,
    re.VERBOSE | re.DOTALL,
)
_DIRECTIVE = re.compile(r"#(?:/\*.*?\*/|\\\r?\n|//[^\n]*|[^\n])*", re.DOTALL)

_KINDS = {
    "raw": TokenKind.STRING,
    "string": TokenKind.STRING,
    "number": TokenKind.NUMBER,
    "char": TokenKind.CHAR,
    "identifier": TokenKind.IDENTIFIER,
    "punctuation": TokenKind.PUNCTUATION,
}


def tokenize(text: str, path: Path) -> list[Token]:
    tokens: list[Token] = []
    position, line, line_start = 0, 1, 0
    at_line_start = True

    while position < len(text):
        if at_line_start and text[position] == "#":
            match = _DIRECTIVE.match(text, position)
            tokens.append(Token(TokenKind.DIRECTIVE, match.group(), line, position - line_start + 1))
        else:
            match = _PATTERN.match(text, position)
            group = match.lastgroup
            value = match.group()
            if value == "/" and text.startswith("/*", position):
                raise error(Location(path, line, position - line_start + 1), "unterminated comment")
            if group in _KINDS:
                if value in ('"', "'"):
                    raise error(Location(path, line, position - line_start + 1), "unterminated literal")
                tokens.append(Token(_KINDS[group], value, line, position - line_start + 1))
                at_line_start = False

        consumed = match.group()
        newlines = consumed.count("\n")
        if newlines:
            line += newlines
            line_start = position + consumed.rindex("\n") + 1
            if match.re is _PATTERN and match.lastgroup == "space":
                at_line_start = True
        position = match.end()

    return tokens
