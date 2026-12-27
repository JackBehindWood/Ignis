from pathlib import Path

import pytest

from tools.iht import IhtError, Module, generate
from tools.iht.cli import main
from tools.iht.model import TypeKind
from tools.iht.languages.cpp.parser import parse
from tools.iht.specifiers import Specifier

HEADER = """#pragma once
namespace Game
{
IG_CLASS(Component)
struct Health
{
    IG_PROPERTY(Save)
    float health = 100.0f;
};
} // namespace Game
"""


def _module(root: Path) -> Module:
    return Module([root / "src"], root / "src", root / "out", "Game", "register_game")


def _write(root: Path, name: str = "Health.h", text: str = HEADER) -> Path:
    path = root / "src" / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    return path


def _types(text: str):
    return parse(Path("T.h"), text)


def _source(root: Path) -> str:
    return (root / "out" / "Game.gen.cpp").read_text()


def test_parses_kinds_names_and_specifiers():
    types = _types("""
    namespace A::B {
    IG_ENUM()
    enum class Mode : uint8_t { Off, On = 4, Auto = (1 << 3), };
    IG_STRUCT()
    struct Pair { IG_PROPERTY(Edit, Min=-1.5f, Tooltip="a, (b)") float value{0}; int ignored; };
    IG_CLASS(Script, RenamedFrom=Old)
    class Mover : public ScriptableEntity
    {
    public:
        IG_PROPERTY(Edit, Save)
        UnorderedMap<String, Vector<int>> table = { {"{", {1}} };
        void update(float ts) override { if (ts > 0) { } }
    };
    }
    """)
    assert [(t.kind, t.qualified_name) for t in types] == [
        (TypeKind.ENUM, "A::B::Mode"),
        (TypeKind.STRUCT, "A::B::Pair"),
        (TypeKind.SCRIPT, "A::B::Mover"),
    ]
    assert types[0].values == ["Off", "On", "Auto"]
    assert types[1].properties[0].specifiers[Specifier.MIN] == "-1.5f"
    assert types[1].properties[0].specifiers[Specifier.TOOLTIP] == '"a, (b)"'
    assert types[2].specifiers[Specifier.RENAMED_FROM] == "Old"
    assert types[2].properties[0].declared_type == "UnorderedMap<String, Vector<int>>"


def test_ignores_annotations_in_comments_strings_and_macro_definitions():
    assert _types('#define IG_CLASS(...)\n// IG_CLASS(Component)\n/* IG_PROPERTY() */\nauto s = "IG_ENUM()";') == []


def test_braces_in_comments_do_not_move_scopes():
    types = _types("namespace N {\n// }\nIG_STRUCT()\nstruct S { /* } */ IG_PROPERTY() int a; };\n}")
    assert types[0].qualified_name == "N::S"
    assert len(types[0].properties) == 1


def test_nested_enum_is_qualified_by_its_owner():
    types = _types("IG_STRUCT()\nstruct S { IG_ENUM() enum class E { A }; IG_PROPERTY(Edit) E e; };")
    assert [t.qualified_name for t in types] == ["S", "S::E"]


@pytest.mark.parametrize(
    ("body", "message"),
    [
        ("IG_PROPERTY(Wobble) int a;", "unknown specifier"),
        ("IG_PROPERTY(Min) int a;", "needs a value"),
        ("IG_PROPERTY(Save=1) int a;", "takes no value"),
        ("IG_PROPERTY(Edit, Edit) int a;", "given twice"),
        ("IG_PROPERTY() int a, b;", "unsupported declaration"),
        ("IG_PROPERTY() int a[4];", "unsupported declaration"),
        ("IG_PROPERTY() int a(3);", "unsupported declaration"),
        ("IG_PROPERTY() static int a;", "not allowed"),
        ("private: IG_PROPERTY() int a;", "must be public"),
        ("#ifdef X\nIG_PROPERTY() int a;\n#endif", "conditionals"),
    ],
)
def test_rejects_unsupported_property_syntax(body, message):
    with pytest.raises(IhtError, match=message):
        _types(f"IG_STRUCT()\nstruct S {{\n{body}\n}};")


def test_errors_carry_file_line_and_column():
    with pytest.raises(IhtError, match=r"T\.h:3:17: error: unknown specifier"):
        _types("IG_STRUCT()\nstruct S {\n    IG_PROPERTY(Nope) int a;\n};")


@pytest.mark.parametrize(
    ("body", "message"),
    [
        ("IG_PROPERTY(EditIf=missing) int a;", "EditIf"),
        ("IG_PROPERTY(Min=2, Max=1) int a;", "Min is greater"),
        ("IG_PROPERTY() int a; IG_PROPERTY(RenamedFrom=a) int b;", "two properties"),
    ],
)
def test_validation(tmp_path, body, message):
    _write(tmp_path, text=f"IG_STRUCT()\nstruct S {{ {body} }};")
    with pytest.raises(IhtError, match=message):
        generate([_module(tmp_path)])


def test_duplicate_type_names_are_rejected(tmp_path):
    _write(tmp_path)
    _write(tmp_path, "Other.h")
    with pytest.raises(IhtError, match="already used"):
        generate([_module(tmp_path)])


def test_generates_tables_and_registration(tmp_path):
    _write(tmp_path)
    generate([_module(tmp_path)])

    assert 'make_property<&Game::Health::health>("health", PropertyFlags::Save, {})' in _source(tmp_path)
    assert "TypeRegistry::add(TypeOf<Game::Health>::get(), module);" in _source(tmp_path)
    assert '#include "Health.h"' in (tmp_path / "out" / "Game.gen.h").read_text()


def test_unchanged_input_writes_nothing(tmp_path):
    _write(tmp_path)
    assert len(generate([_module(tmp_path)])) == 2
    assert generate([_module(tmp_path)]) == []


def test_follows_edits_and_restores_deleted_output(tmp_path):
    _write(tmp_path)
    generate([_module(tmp_path)])
    _write(tmp_path, text=HEADER.replace("};", "    IG_PROPERTY(Save)\n    float armor = 0.0f;\n};"))
    generate([_module(tmp_path)])
    assert "armor" in _source(tmp_path)

    (tmp_path / "out" / "Game.gen.cpp").unlink()
    generate([_module(tmp_path)])
    assert "armor" in _source(tmp_path)


def test_removes_stale_generated_files(tmp_path):
    _write(tmp_path)
    stale = tmp_path / "out" / "Ignis" / "Old.gen.h"
    stale.parent.mkdir(parents=True)
    stale.write_text("old")
    generate([_module(tmp_path)])
    assert not stale.exists()


def test_check_writes_nothing(tmp_path, capsys):
    _write(tmp_path)
    src = str(tmp_path / "src")
    args = ["check", "--scan", src, "--include-root", src, "--out", str(tmp_path / "out")]
    assert main([*args, "--stem", "Game", "--register", "register_game"]) == 0
    assert not (tmp_path / "out").exists()


def test_module_entry_and_refused_kinds(tmp_path):
    _write(tmp_path, text="IG_CLASS(Component)\nstruct C { IG_PROPERTY(Save) int a; };")
    module = _module(tmp_path)
    module.entry_macro = "IG_SCRIPT_MODULE"
    module.allowed_kinds = (TypeKind.SCRIPT,)
    with pytest.raises(IhtError, match="not allowed here"):
        generate([module])

    module.allowed_kinds = (TypeKind.COMPONENT,)
    generate([module])
    assert "IG_SCRIPT_MODULE(Ignis::Reflect::register_game)" in _source(tmp_path)


def test_abi_digest_follows_headers(tmp_path):
    header = _write(tmp_path)
    module = _module(tmp_path)
    module.abi_macro = "GAME_ABI"
    generate([module])
    digest = tmp_path / "out" / "GameAbi.gen.h"
    before = digest.read_text()
    assert "#define GAME_ABI" in before

    header.write_text(header.read_text() + "\n// layout may have changed\n")
    generate([module])
    assert digest.read_text() != before
