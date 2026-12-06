"""Normalize SexyOS source documentation.

Policy (driven by ``scripts/docstyle.json``):
  * C / headers / assembly: strip comments, then prepend a Doxygen file block.
  * Python: strip ``#`` comments and ensure a module docstring.
  * Include/exclude directories, suffixes and per-file purposes live in JSON.

Usage:
    python scripts/docstyle.py --check
    python scripts/docstyle.py --fix
"""

from __future__ import annotations

import ast
import io
import json
import re
import sys
import tokenize
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG_PATH = Path(__file__).with_name("docstyle.json")

if not CONFIG_PATH.is_file():
    print(f"docstyle: missing config {CONFIG_PATH}", file=sys.stderr)
    sys.exit(1)

CONFIG = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
INCLUDE_DIRS = CONFIG.get("include", [])
EXCLUDE_DIRS = set(CONFIG.get("exclude", []))
SUFFIXES = set(CONFIG.get("suffixes", []))
PURPOSE = CONFIG.get("purpose", {})

def purpose_for(path: Path) -> str:
    """purpose_for."""
    rel = path.relative_to(ROOT).as_posix()
    return PURPOSE.get(rel, f"{path.stem} module for SexyOS.")

def strip_c_comments(text: str) -> str:
    """Remove C/asm comments while preserving strings and newlines."""
    out: list[str] = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in ('"', "'"):
            quote = c
            out.append(c)
            i += 1
            while i < n:
                out.append(text[i])
                if text[i] == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
                if text[i] == quote:
                    i += 1
                    break
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                if text[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
            continue
        out.append(c)
        i += 1
    return "".join(out)

def c_header(path: Path) -> str:
    """c_header."""
    rel = path.relative_to(ROOT).as_posix()
    return f"/**\n * @file {rel}\n * @brief {purpose_for(path)}\n */\n"

def strip_py_comments(text: str) -> str:
    """Remove ``#`` comments using token positions (keeps strings/docstrings)."""
    lines = text.splitlines(keepends=True)
    removals: list[tuple[int, int, int, int]] = []
    try:
        for tok in tokenize.generate_tokens(io.StringIO(text).readline):
            if tok.type == tokenize.COMMENT:
                removals.append((tok.start[0], tok.start[1], tok.end[0], tok.end[1]))
    except tokenize.TokenError:
        return text
    for (srow, scol, erow, ecol) in reversed(removals):
        if srow != erow:
            continue
        line = lines[srow - 1]
        lines[srow - 1] = line[:scol].rstrip() + "\n" if line[:scol].strip() else line[ecol:]
    return "".join(lines)

def ensure_py_docstring(text: str, path: Path) -> str:
    """ensure_py_docstring."""
    stripped = text.lstrip()
    if stripped.startswith('"""') or stripped.startswith("'''"):
        return text
    doc = f'"""{purpose_for(path)}"""\n\n'
    return doc + text

def ensure_py_function_docstrings(text: str) -> str:
    """Insert a minimal docstring into functions/classes that lack one."""
    try:
        tree = ast.parse(text)
    except SyntaxError:
        return text
    lines = text.splitlines(keepends=True)
    inserts: list[tuple[int, str, str]] = []
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            if ast.get_docstring(node) is not None or not node.body:
                continue
            first = node.body[0]
            if first.lineno == node.lineno:
                continue
            indent = " " * (node.col_offset + 4)
            inserts.append((first.lineno, indent, node.name))
    for lineno, indent, name in sorted(inserts, reverse=True):
        lines.insert(lineno - 1, f'{indent}"""{name}."""\n')
    return "".join(lines)

def collapse_blank_lines(text: str) -> str:
    """Remove trailing whitespace and runs of blank lines left by stripping."""
    text = re.sub(r"[ \t]+\n", "\n", text)
    text = re.sub(r"\n{3,}", "\n\n", text)
    return text.lstrip("\n")

def normalize(path: Path) -> bool:
    """normalize."""
    original = path.read_text(encoding="utf-8")
    if path.suffix == ".py":
        updated = strip_py_comments(original)
        updated = ensure_py_docstring(updated, path)
        updated = ensure_py_function_docstrings(updated)
        updated = collapse_blank_lines(updated)
    else:
        updated = c_header(path) + strip_c_comments(original).lstrip("\n")
        updated = collapse_blank_lines(updated)
    if updated != original:
        path.write_text(updated, encoding="utf-8")
        return True
    return False

def iter_sources():
    """iter_sources."""
    for name in INCLUDE_DIRS:
        base = ROOT / name
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if not path.is_file():
                continue
            if any(part in EXCLUDE_DIRS for part in path.parts):
                continue
            if path.suffix in SUFFIXES:
                yield path

def main(argv: list[str]) -> int:
    """main."""
    fix = "--fix" in argv
    changed = 0
    for path in iter_sources():
        if fix and normalize(path):
            changed += 1
            print(f"updated {path.relative_to(ROOT)}")
    if not fix:
        for path in iter_sources():
            text = path.read_text(encoding="utf-8")
            if path.suffix == ".py":
                ok = text.lstrip().startswith(('"""', "'''"))
            else:
                ok = text.lstrip().startswith("/**")
            if not ok:
                print(f"missing doc header: {path.relative_to(ROOT)}")
    elif changed == 0:
        print("nothing to update")
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
