from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/story"))
import modern_inventory


class SourceChanges(unittest.TestCase):
    def test_overloads_and_deleted_files(self):
        first = dict(name="draw", line=10, digest="first")
        second = dict(name="draw", line=12, digest="second")
        old = dict(blob="base", functions=[first, second])
        new = dict(blob="next", functions=[second, dict(first, digest="edited")])
        changes = modern_inventory.changed({"a": new, "c": old}, {"a": old, "b": old, "c": old})
        self.assertEqual(changes["a"], dict(current=[["draw", 10]], previous=[["draw", 10]]))
        self.assertEqual(changes["b"]["previous"], [["draw", 10], ["draw", 12]])
        self.assertNotIn("c", changes)

    def parser(self):
        try:
            from tree_sitter import Language, Parser
            import tree_sitter_cpp
        except ImportError:
            self.skipTest("Install the optional source inventory parsers")
        return Parser(Language(tree_sitter_cpp.language()))

    def test_opaque_assembly_preserves_lines_and_hash(self):
        parser = self.parser()
        code = (b"namespace Demo { struct Box {\r\n"
                b"void apply() {\r\n __asm {\r\n mov eax, 1\r\n }\r\n}\r\n"
                b"void next() {}\r\n}; }")
        result = modern_inventory.definitions(parser, code)
        self.assertEqual(result["opaque"], [dict(kind="inline assembly", first=3, last=5)])
        self.assertEqual(result["parser_issues"], [])
        first, second = result["functions"]
        self.assertEqual((first["scope"], first["line"], first["end"], second["line"]),
                         ("Demo::Box", 2, 6, 7))
        changed = modern_inventory.definitions(parser, code.replace(b"eax, 1", b"eax, 2"))
        self.assertNotEqual(first["digest"], changed["functions"][0]["digest"])
        self.assertEqual(second, changed["functions"][1])

    def test_changed_enclosing_class_and_multiline_version(self):
        parser = self.parser()
        def variant(label):
            code = (b'const char* title = "intro"\r\n MC_VERSION_TITLE "end";\r\n'
                    b'struct ' + label + b' { void draw() {} };')
            info = modern_inventory.definitions(parser, code)
            self.assertEqual(info["parser_issues"], [])
            return {"a": dict(blob=label, **info)}
        changes = modern_inventory.changed(variant(b"Box"), variant(b"Circle"))
        self.assertEqual(changes["a"]["previous"], [["Circle::draw", 3]])
        self.assertEqual(changes["a"]["current"], [["Box::draw", 3]])

    def test_missing_punctuation_has_location(self):
        result = modern_inventory.definitions(self.parser(), b"void step(){\n int x = 1\n}")
        self.assertTrue(result["functions"][0]["parse_warning"])
        self.assertEqual(result["parser_issues"][0]["line"], 2)
        self.assertTrue(result["parser_issues"][0]["missing"])

    def test_reference_return_names(self):
        code = (b"Value & /* note */ Demo::get() noexcept { return value; }\n"
                b"Value &&take(int i) { return values[i]; }")
        info = modern_inventory.definitions(self.parser(), code)
        self.assertEqual([x["name"] for x in info["functions"]], ["Demo::get", "take"])

    def test_hash_original_code(self):
        parser = self.parser()
        def parse(tag):
            code = b"__forceinline void " + tag + b" Demo::draw(int x) { submit(x); }"
            return modern_inventory.definitions(parser, code)["functions"][0]
        self.assertEqual(parse(b"WINAPI")["name"], "Demo::draw")
        self.assertNotEqual(parse(b"WINAPI")["digest"], parse(b"CALLBACK")["digest"])


if __name__ == "__main__":
    unittest.main()
