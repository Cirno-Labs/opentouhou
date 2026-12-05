"""Tests of tools/api_shape on small fixture headers."""

import importlib.machinery
import importlib.util
import json
import shutil
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "tools" / "api_shape"

LOADER = importlib.machinery.SourceFileLoader("api_shape", str(TOOL))
MODULE = importlib.util.module_from_spec(
    importlib.util.spec_from_loader(LOADER.name, LOADER)
)
LOADER.exec_module(MODULE)


def parse(text: str) -> dict:
    """Return the symbols of one header by name."""
    decls, defines = MODULE.declarations(text)
    found = [MODULE.parse_declaration(d, "th02", "x.h") for d in decls]
    found += [MODULE.parse_define(line, "th02", "x.h") for line in defines]
    return {s.name: s for s in found if s is not None}


class ParseTest(unittest.TestCase):
    def test_multi_line_prototype(self) -> None:
        symbols = parse(
            "// Begins.\n"
            "RESULT Session_Begin(\n"
            "    SESSION *session, // the run\n"
            "    const SETTINGS *settings);\n"
        )
        self.assertEqual(
            symbols["Session_Begin"].text,
            "RESULT Session_Begin(SESSION *session, const SETTINGS *settings)",
        )

    def test_function_pointer_parameter_is_not_the_name(self) -> None:
        symbols = parse(
            "void Chain_InitElem(\n"
            "    CHAIN_ELEM *elem, CHAIN_STATUS (*callback)(void *), void *arg);\n"
        )
        self.assertEqual(list(symbols), ["Chain_InitElem"])
        self.assertEqual(symbols["Chain_InitElem"].kind, "function")
        self.assertEqual(len(symbols["Chain_InitElem"].shape[1]), 3)

    def test_void_parameters_are_none(self) -> None:
        self.assertEqual(parse("void Wait_Init(void);")["Wait_Init"].shape[1], ())

    def test_extern_const_pointer_to_const(self) -> None:
        symbol = parse("extern const PLAYER *const g_Player;")["g_Player"]
        self.assertEqual(symbol.kind, "object")
        self.assertEqual(symbol.text, "extern const PLAYER *const g_Player")

    def test_extern_function_pointer_object(self) -> None:
        symbol = parse("extern void (*g_Hook)(int x);")["g_Hook"]
        self.assertEqual(symbol.kind, "object")

    def test_struct_with_function_pointer_fields(self) -> None:
        symbol = parse(
            "typedef struct SCENE_STRATEGY {\n"
            "    RESULT (*init)(void);\n"
            "    void (*end)(SCENE next); // next\n"
            "    int16_t priority : 4;\n"
            "    uint8_t names[2][8];\n"
            "    union {\n"
            "        int a;\n"
            "        float b;\n"
            "    };\n"
            "} SCENE_STRATEGY;\n"
        )["SCENE_STRATEGY"]
        self.assertEqual(symbol.kind, "struct")
        self.assertEqual(
            [name for name, _ in symbol.members],
            ["init", "end", "priority", "names", "a", "b"],
        )

    def test_enum_values_and_macros(self) -> None:
        symbols = parse(
            "#define SESSION_EXTRA_RANK 4\n"
            "#define MAX(a, b) \\\n"
            "    ((a) > (b) ? (a) : (b))\n"
            "typedef enum { STAGE_1 = 0, STAGE_2 = 1, } STAGE;\n"
        )
        self.assertEqual(symbols["SESSION_EXTRA_RANK"].kind, "macro")
        self.assertEqual(
            symbols["MAX"].text, "#define MAX(a, b) ((a) > (b) ? (a) : (b))"
        )
        self.assertEqual(
            [name for name, _ in symbols["STAGE"].members], ["STAGE_1", "STAGE_2"]
        )

    def test_typedefs(self) -> None:
        symbols = parse(
            "typedef uint8_t SCENE;\n"
            "typedef void (*HANDLER)(int);\n"
            "typedef struct ELEM ELEM;\n"
            "struct OPAQUE;\n"
        )
        self.assertEqual(sorted(symbols), ["ELEM", "HANDLER", "SCENE"])


class CompareTest(unittest.TestCase):
    def setUp(self) -> None:
        self.root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root)
        self.write(
            "th02/session.h",
            "typedef struct { int8_t lives; int32_t score; } SESSION;\n"
            "void Session_Init(SESSION *session);\n"
            "void Session_Lose(SESSION *s);\n"
            "extern const SCENE_STRATEGY g_SceneScores;\n",
        )
        self.write(
            "th03/session.h",
            "typedef struct { int8_t lives; uint32_t score; bool cpu; } SESSION;\n"
            "void Session_Init(SESSION *session, const SETTINGS *settings);\n"
            "void Session_Lose(SESSION *session);\n"
            "RESULT Scores_Init(void);\n",
        )
        self.write(
            "stg/scene.h",
            "typedef struct SCENE_STRATEGY { RESULT (*init)(void); } SCENE_STRATEGY;\n",
        )
        self.write("pc98/opna/vendor/x.h", "void Vendor_Call(void);\n")

    def write(self, name: str, text: str) -> None:
        path = self.root / "src" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_tool(self, *args: str) -> str:
        out = StringIO()
        with redirect_stdout(out):
            MODULE.main(["--root", str(self.root), *args])
        return out.getvalue()

    def rows(self, *args: str) -> dict:
        data = json.loads(self.run_tool("--json", *args))
        return {row["name"]: row for row in data["rows"]}, data

    def test_rows_and_differences(self) -> None:
        rows, data = self.rows()
        self.assertEqual(data["columns"], ["th02", "th03", "stg"])
        self.assertNotIn("Vendor_Call", rows)
        self.assertEqual(rows["Session_Init"]["present"], ["th02", "th03"])
        self.assertEqual(rows["Session_Init"]["differences"], ["parameter count"])
        self.assertEqual(rows["Session_Lose"]["differences"], ["parameter names only"])
        self.assertEqual(
            rows["SESSION"]["differences"], ["fields present", "fields changed"]
        )
        self.assertTrue(rows["SCENE_STRATEGY"]["same"])

    def test_strategy_field_is_a_near_miss(self) -> None:
        _, data = self.rows()
        pairs = {(m["a"], m["b"]) for m in data["near_misses"]}
        self.assertIn(("g_SceneScores.init", "Scores_Init"), pairs)

    def test_filters(self) -> None:
        rows, _ = self.rows("--prefix", "g_Session", "--diff")
        self.assertEqual(sorted(rows), ["SESSION", "Session_Init", "Session_Lose"])
        text = self.run_tool("--diff", "--no-near")
        self.assertNotIn("Near-misses", text)
        self.assertNotIn("SCENE_STRATEGY", text)

    def line(self, text: str, start: str) -> list[str]:
        return next(
            line.split() for line in text.split("\n") if line.strip().startswith(start)
        )

    def test_letter_columns(self) -> None:
        text = self.run_tool("--color=never")
        self.assertEqual(
            self.line(text, "Session")[:4], ["Session", "th02", "th03", "stg"]
        )
        self.assertEqual(
            self.line(text, "Session_Init "),
            [
                "Session_Init",
                "A",
                "B",
                "·",
                "function",
                "differs:",
                "parameter",
                "count",
            ],
        )
        self.assertEqual(
            self.line(text, "SCENE_STRATEGY"),
            ["SCENE_STRATEGY", "·", "·", "A", "struct"],
        )
        self.assertEqual(
            self.line(text, "B  th03   void"),
            ["B", "th03", "void", "Session_Init(SESSION", "*session,", "const"]
            + ["SETTINGS", "*settings)"],
        )
        self.assertEqual(
            self.line(text, "A  th02   int32_t"), ["A", "th02", "int32_t", "score;"]
        )

    def test_color(self) -> None:
        self.assertNotIn("\033[", self.run_tool("--color=never"))
        text = self.run_tool("--color=always")
        self.assertIn("\033[31mSETTINGS\033[0m", text)
        self.assertIn("\033[32mA", text)

    def test_summary_only(self) -> None:
        text = self.run_tool("--summary")
        self.assertTrue(
            text.startswith("Summary: 6 symbols, 3 in more than one place: 0 identical")
        )
        self.assertIn("th02-th03 3/0", text)
        self.assertNotIn("Session_Init", text)


if __name__ == "__main__":
    unittest.main()
