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

    def test_hash_original_code(self):
        try:
            from tree_sitter import Language, Parser
            import tree_sitter_cpp
        except ImportError:
            self.skipTest("Install the optional source inventory parsers")
        parser = Parser(Language(tree_sitter_cpp.language()))
        def parse(tag):
            code = b"__forceinline void " + tag + b" Demo::draw(int x) { submit(x); }"
            return modern_inventory.definitions(parser, code)["functions"][0]
        self.assertEqual(parse(b"WINAPI")["name"], "Demo::draw")
        self.assertNotEqual(parse(b"WINAPI")["digest"], parse(b"CALLBACK")["digest"])


if __name__ == "__main__":
    unittest.main()
