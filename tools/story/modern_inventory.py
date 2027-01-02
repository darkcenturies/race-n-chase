"""Index C++ function definitions in a ModernCore checkout and flag code changes.

Optional development dependencies: tree-sitter and tree-sitter-cpp.
Only hashes, symbol names and locations are emitted. This does not measure port
coverage. Embedded shaders, macros and files with parser recovery require review.
"""
from argparse import ArgumentParser
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import subprocess


def nodes(root):
    stack = [root]
    while stack:
        node = stack.pop()
        yield node
        stack.extend(child for child in reversed(node.children) if child.is_named or child.is_missing)


def definitions(parser, source):
    # Preserve byte offsets and hash original bodies. Unexpanded MSVC
    # calling conventions can be misidentified as the function name.
    tokens = rb"\b(?:WINAPI|STDMETHODCALLTYPE|CALLBACK|APIENTRY|__thiscall|__fastcall|__stdcall|__cdecl|__vectorcall)\b"
    cleaned = re.sub(tokens, lambda m: b" " * len(m[0]), source)
    cleaned = re.sub(rb"\bCONST\b", b"const", cleaned)
    cleaned = re.sub(rb"\b__forceinline\b", b"inline       ", cleaned)
    # Parse the enclosing C++ even for MSVC inline assembly. Preserve the
    # exact original block in the enclosing function's digest. Report every
    # masked range explicitly so the inventory never implies ASM coverage.
    opaque = []
    def mask_asm(match):
        first = source.count(b"\n", 0, match.start()) + 1
        opaque.append(dict(kind="inline assembly", first=first, last=first+match[0].count(b"\n")))
        return re.sub(rb"[^\r\n]", b" ", match[0])
    cleaned = re.sub(rb"(?m)^[ \t]*__asm\s*\{[^{}]*\}", mask_asm, cleaned)
    # Adjacent wide and narrow literals use build-generated version strings.
    cleaned = re.sub(rb'(?<=")(\s+)(MC_VERSION_(?:SLUG_W|TITLE))\b',
                     lambda m: m[1] + b'""'.ljust(len(m[2])), cleaned)
    assert len(source) == len(cleaned)
    tree = parser.parse(cleaned)
    result = []
    issues = []
    shaders = []
    for node in nodes(tree.root_node):
        if node.is_error or node.is_missing:
            issues.append(dict(line=node.start_point.row+1, column=node.start_point.column+1,
                               context=node.parent.type if node.parent else None, missing=node.is_missing))
        if node.type == "raw_string_literal" and re.search(
                rb'SV_|Texture2D|sampler2D|cbuffer|numthreads|R"HLSL', node.text):
            shaders.append(node.start_point.row+1)
        if node.type != "function_definition":
            continue
        decl = node.child_by_field_name("declarator")
        if not decl:
            issues.append(dict(line=node.start_point.row+1, context="missing declarator"))
            continue
        while decl.type not in ("qualified_identifier", "operator_name", "destructor_name"):
            inner = decl.child_by_field_name("declarator")
            # tree-sitter-cpp leaves the child of an & or && unlabelled.
            if inner is None and decl.type in ("reference_declarator", "parenthesized_declarator"):
                inner = next((child for child in decl.named_children if child.type != "comment"), None)
            if not inner:
                break
            decl = inner
        name = decl.text.decode("utf8", "replace")
        scope = []
        parent = node.parent
        while parent:
            if parent.type in ("namespace_definition", "class_specifier", "struct_specifier"):
                label = parent.child_by_field_name("name")
                if label:
                    scope.append(label.text.decode("utf8", "replace"))
            parent = parent.parent
        result.append(dict(name=name, scope="::".join(reversed(scope)),
                           line=node.start_point.row+1, end=node.end_point.row+1,
                           digest=hashlib.sha256(source[node.start_byte:node.end_byte]).hexdigest(),
                           parse_warning=node.has_error))
    return dict(functions=result, parser_errors=len(issues), parser_issues=issues,
                shader_blocks=shaders, opaque=opaque)


def git(repo, *args):
    return subprocess.check_output(["git", "-C", repo, *args])


def collect(repo, ref, parser):
    revision = git(repo, "rev-parse", "--verify", "--end-of-options", ref+"^{commit}").decode().strip()
    if not re.fullmatch("[0-9a-f]{40,64}", revision):
        raise ValueError("Unexpected revision")
    files = {}
    paths = git(repo, "ls-tree", "-r", "--name-only", "-z", revision, "src").decode().split("\0")
    paths = [p for p in paths if p.endswith((".h", ".hpp", ".cpp", ".inl", ".c"))]
    if "src/main.cpp" not in paths or "src/sim/decoupled_loop.cpp" not in paths:
        raise ValueError("Expected a ModernCore source tree")
    # Read committed blobs, even when the working tree has local changes.
    request = "".join(revision+":"+p+"\n" for p in paths)
    data = subprocess.run(["git", "-C", repo, "cat-file", "--batch"], check=True,
                          input=request.encode(), stdout=subprocess.PIPE).stdout
    pos = 0
    for path in paths:
        end = data.index(b"\n", pos)
        oid, kind, size = data[pos:end].split()
        if kind != b"blob":
            raise ValueError(path)
        pos = end+1+int(size)
        files[path] = dict(blob=oid.decode(), **definitions(parser, data[end+1:pos]))
        pos += 1
    return dict(revision=revision, files=files)


def changed(current, baseline):
    result = {}
    for path in sorted(set(current) | set(baseline)):
        new, old = current.get(path, {}), baseline.get(path, {})
        if new.get("blob") == old.get("blob"):
            continue
        def unmatched(a,b):
            def key(fn):
                return fn.get("scope", ""), fn["digest"]
            seen = Counter(key(f) for f in b.get("functions", []))
            for fn in a.get("functions", []):
                if not seen[key(fn)]:
                    name = "::".join(filter(None, (fn.get("scope"), fn["name"])))
                    yield [name, fn["line"]]
                else:
                    seen[key(fn)] -= 1
        result[path] = dict(current=list(unmatched(new,old)), previous=list(unmatched(old,new)))
    return result


def main():
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("checkout", type=Path)
    cli.add_argument("--ref", default="HEAD")
    cli.add_argument("--since")
    cli.add_argument("--output", type=Path, required=True)
    args = cli.parse_args()
    from tree_sitter import Language, Parser
    import tree_sitter_cpp
    parser = Parser(Language(tree_sitter_cpp.language()))
    result = collect(args.checkout, args.ref, parser)
    files = result["files"]
    if args.since:
        previous = collect(args.checkout, args.since, parser)
        result["since"] = previous["revision"]
        result["changes"] = changed(files, previous["files"])
        print(len(result["changes"]), "source files changed")
    print(len(files), "files,", sum(len(f["functions"]) for f in files.values()),
          "definitions,", sum(bool(f["parser_errors"]) for f in files.values()),
          "files with parse warnings,", sum(len(f["shader_blocks"]) for f in files.values()),
          "possible embedded shader blocks,", sum(len(f["opaque"]) for f in files.values()),
          "opaque assembly blocks")
    args.output.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")


if __name__ == "__main__":
    main()
