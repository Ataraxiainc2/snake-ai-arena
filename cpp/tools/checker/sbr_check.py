"""The safe-subset checker for Snake Battle Royale tactics (C++).

check(path) reads one tactic file, rejects anything outside the safe subset (README.md, "The safe subset") and, when
it passes, returns the source rewritten for the engine: a fuel counter in every function and loop, and integer
division, remainder, shifts and float-to-int conversions through sapi::detail helpers with Java's results (no
undefined behaviour, the same on every machine). Two passes: tokens (preprocessor, reserved words) and clang's AST
(-Xclang -ast-dump=json). Results are cached by the sha256 of the file, the checker and snake_api.h.
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

CHECKER_VERSION = "2"
ROOT = Path(__file__).resolve().parents[2]
API_HEADER = ROOT / "include" / "snake_api.h"
MAX_BYTES = 256 * 1024

# Words a tactic may not write (C++ keywords and names that would leave the subset).
FORBIDDEN_WORDS = {
    "asm": "inline assembly",
    "goto": "goto",
    "new": "new (memory comes from sapi::Vec)",
    "delete": "delete",
    "reinterpret_cast": "reinterpret_cast",
    "const_cast": "const_cast",
    "dynamic_cast": "dynamic_cast",
    "typeid": "typeid",
    "thread_local": "thread_local",
    "volatile": "volatile",
    "extern": "extern declarations",
    "union": "unions",
    "register": "register",
    "mutable": "mutable",
    "noexcept": "noexcept",
    "throw": "exceptions",
    "try": "exceptions",
    "catch": "exceptions",
    "co_await": "coroutines",
    "co_yield": "coroutines",
    "co_return": "coroutines",
    "decltype": "decltype",
    "alignas": "alignas",
    "template": "templates",
    "typename": "templates",
    "concept": "concepts",
    "requires": "concepts",
    "consteval": "consteval",
    "constinit": "constinit",
    "nullptr": "pointers",
    "std": "the standard library (only snake_api.h)",
    "detail": "sapi::detail (the engine's)",
    "wchar_t": "wchar_t",
    "char8_t": "char8_t",
    "char16_t": "char16_t",
    "char32_t": "char32_t",
    "export": "modules",
    "import": "modules",
    "module": "modules",
}

# AST node kinds a tactic may not contain.
FORBIDDEN_KINDS = {
    "CXXNewExpr": "new",
    "CXXDeleteExpr": "delete",
    "CXXReinterpretCastExpr": "reinterpret_cast",
    "CXXConstCastExpr": "const_cast",
    "CXXDynamicCastExpr": "dynamic_cast",
    "CXXThrowExpr": "exceptions",
    "CXXTryStmt": "exceptions",
    "CXXCatchStmt": "exceptions",
    "SEHTryStmt": "exceptions",
    "GCCAsmStmt": "inline assembly",
    "MSAsmStmt": "inline assembly",
    "GotoStmt": "goto",
    "IndirectGotoStmt": "goto",
    "LabelStmt": "labels",
    "AddrLabelExpr": "labels",
    "StringLiteral": "string literals",
    "PredefinedExpr": "__func__",
    "StmtExpr": "statement expressions",
    "VAArgExpr": "varargs",
    "CXXTypeidExpr": "typeid",
    "ArraySubscriptExpr": "C arrays or pointers",
    "CXXNullPtrLiteralExpr": "pointers",
    "GNUNullExpr": "pointers",
    "AtomicExpr": "atomics",
    "CoroutineBodyStmt": "coroutines",
    "CoreturnStmt": "coroutines",
    "CoawaitExpr": "coroutines",
    "CoyieldExpr": "coroutines",
    "BuiltinBitCastExpr": "bit casts",
    "CompoundLiteralExpr": "compound literals",
    "UserDefinedLiteral": "user-defined literals",
    "FunctionTemplateDecl": "templates (and auto parameters)",
    "ClassTemplateDecl": "templates",
    "ClassTemplatePartialSpecializationDecl": "templates",
    "VarTemplateDecl": "templates",
    "TypeAliasTemplateDecl": "templates",
    "ConceptDecl": "concepts",
    "LinkageSpecDecl": "extern \"C\"",
    "FileScopeAsmDecl": "inline assembly",
    "CXXDestructorDecl": "destructors (sapi::Vec frees itself)",
}

LOOPS = {"ForStmt", "WhileStmt", "DoStmt", "CXXForRangeStmt"}
FUNCTIONS = {"FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl", "CXXConversionDecl"}
CASTS = {"CStyleCastExpr", "CXXStaticCastExpr", "CXXFunctionalCastExpr"}
DIV_OPS = {"/": "div", "%": "mod", "<<": "shl", ">>": "shr", "/=": "div_eq", "%=": "mod_eq", "<<=": "shl_eq", ">>=": "shr_eq"}

FRAME = " ::sapi::detail::Frame sbr_f_;"
TICK = " sbr_f_.tick();"


@dataclass
class Result:
    ok: bool
    name: str
    sha256: str
    chars: int = 0
    reasons: list = field(default_factory=list)
    cls: str = ""
    instrumented: str = ""

    def to_json(self):
        return {"ok": self.ok, "name": self.name, "sha256": self.sha256, "chars": self.chars,
                "reasons": self.reasons, "class": self.cls, "instrumented": self.instrumented}


# ---- pass 1: tokens --------------------------------------------------------------------------------------------------

def _strip(src: str):
    """The source with comments and character literals blanked (same length), and string literal positions."""
    out = list(src)
    strings = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            for k in range(i, j):
                out[k] = " "
            i = j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if out[k] != "\n":
                    out[k] = " "
            i = j
        elif c == "'":
            j = i + 1
            while j < n and src[j] != "'" and src[j] != "\n":
                j += 2 if src[j] == "\\" else 1
            for k in range(i + 1, min(j, n)):
                out[k] = " "
            i = j + 1
        elif c == '"':
            strings.append(i)
            j = i + 1
            while j < n and src[j] != '"' and src[j] != "\n":
                j += 2 if src[j] == "\\" else 1
            i = j + 1
        else:
            i += 1
    return "".join(out), strings


def _line_of(src: str, offset: int) -> int:
    return src.count("\n", 0, offset) + 1


def token_pass(src: str, reasons: list):
    code, strings = _strip(src)
    lines = src.split("\n")
    for s in strings:
        no = _line_of(src, s)
        if not re.fullmatch(r'#\s*include\s*"snake_api\.h"', lines[no - 1].strip()):
            reasons.append(f"line {no}: string literals are not allowed")
    includes = 0
    for no, line in enumerate(code.split("\n"), 1):
        t = line.strip()
        if t.endswith("\\"):
            reasons.append(f"line {no}: line continuations are not allowed")
        if t.startswith("#") or t.startswith("%:"):
            if re.fullmatch(r'#\s*include\s*"snake_api\.h"', src.split("\n")[no - 1].strip()):
                includes += 1
            else:
                reasons.append(f"line {no}: only #include \"snake_api.h\" (no other preprocessor lines)")
    if includes != 1:
        reasons.append('the file must #include "snake_api.h" exactly once')
    for m in re.finditer(r"\?\?|%:|<%|%>|<:|:>|\[\[|\\", code):
        what = {"[[": "attributes", "\\": "backslashes outside character literals"}.get(m.group(0), "digraphs and trigraphs")
        reasons.append(f"line {_line_of(src, m.start())}: {what} are not allowed")
    seen = set()
    for m in re.finditer(r"[A-Za-z_][A-Za-z_0-9]*", code):
        w = m.group(0)
        bad = None
        if w in FORBIDDEN_WORDS:
            bad = FORBIDDEN_WORDS[w]
        elif w.startswith("_") or "__" in w:
            bad = "reserved names (leading _ or __)"
        elif w.startswith("sbr"):
            bad = "names starting with sbr (the engine's)"
        if bad and (w, bad) not in seen:
            seen.add((w, bad))
            reasons.append(f"line {_line_of(src, m.start())}: '{w}': {bad} not allowed")
    for m in re.finditer(r"[^\x00-\x7f]", code):
        reasons.append(f"line {_line_of(src, m.start())}: non-ASCII characters outside comments are not allowed")
        break


# ---- pass 2: the AST -------------------------------------------------------------------------------------------------

def find_clang() -> str:
    env = os.environ.get("SBR_CLANG")
    if env:
        return env
    sdk = Path(os.environ.get("ANDROID_SDK_ROOT", os.environ.get("ANDROID_HOME", Path.home() / "AppData/Local/Android/Sdk")))
    ndks = sorted((sdk / "ndk").glob("*/toolchains/llvm/prebuilt/*/bin")) if (sdk / "ndk").is_dir() else []
    for b in reversed(ndks):
        for exe in ("clang++.exe", "clang++"):
            if (b / exe).exists():
                return str(b / exe)
    return "clang++"


def parse_ast(path: Path, clang: str):
    cmd = [clang, "--target=x86_64-unknown-linux-gnu", "-std=c++20", "-fsyntax-only", "-nostdinc++", "-nostdlibinc",
           "-fno-ms-extensions", "-Werror=return-type", "-I", str(API_HEADER.parent),
           "-Xclang", "-ast-dump=json", str(path)]
    p = subprocess.run(cmd, capture_output=True)
    if p.returncode != 0:
        err = p.stderr.decode("utf-8", "replace").strip()
        return None, err
    return json.loads(p.stdout), None


def _typ(n) -> str:
    t = n.get("type") or {}
    return (t.get("desugaredQualType") or "") + " " + (t.get("qualType") or "")


def _in_main(n) -> bool:
    loc = n.get("loc") or {}
    rng = (n.get("range") or {}).get("begin") or {}
    if "includedFrom" in loc or "includedFrom" in rng:
        return False
    if "spellingLoc" in loc or "expansionLoc" in loc:
        return False
    return bool(loc) or bool(rng)


def _begin(n):
    b = (n.get("range") or {}).get("begin") or {}
    return b.get("offset")


def _end(n):
    e = (n.get("range") or {}).get("end") or {}
    if "offset" not in e:
        return None
    return e["offset"] + e.get("tokLen", 0)


BAD_TYPE = [
    (re.compile(r"\*"), "pointers"),
    (re.compile(r"\["), "C arrays"),
    (re.compile(r"\blong double\b"), "long double (not the same on every machine)"),
    (re.compile(r"(?<!long )\blong\b(?! long)"), "long (its size differs between machines: use int or long long)"),
    (re.compile(r"(?<!signed )(?<!unsigned )\bchar\b"), "plain char (its sign differs between machines)"),
    (re.compile(r"__"), "compiler types"),
    (re.compile(r"\bvolatile\b|_Atomic|_Complex"), "volatile, atomic and complex types"),
]


def _type_problem(t: str):
    for rx, what in BAD_TYPE:
        if rx.search(t):
            return what
    return None


class Walker:
    def __init__(self, src: bytes):
        self.src = src
        self.reasons = []
        self.edits = []  # (offset, order, text, replace_len)
        self.tactic_classes = []
        self.defined = set()  # ids of function declarations that have a body somewhere
        self.stack = []
        self.quiet = 0  # inside a lambda's class: checks only (its body is edited through the LambdaExpr)

    def line(self, n) -> str:
        off = _begin(n)
        if off is None:
            off = (n.get("loc") or {}).get("offset")
        if off is None:
            return "?"
        return f"line {self.src.count(10, 0, off) + 1}"

    def bad(self, n, msg):
        self.reasons.append(f"{self.line(n)}: {msg}")

    # A token at or after `start` (skipping spaces and comments) equal to op: its offset.
    def find_op(self, start: int, stop: int, op: str):
        s = self.src
        i = start
        while i < stop:
            if s[i:i + 2] == b"//":
                i = s.find(b"\n", i)
                if i < 0:
                    return None
                continue
            if s[i:i + 2] == b"/*":
                i = s.find(b"*/", i) + 2
                continue
            if s[i:i + 1].isspace():
                i += 1
                continue
            return i if s[i:i + len(op)] == op.encode() else None
        return None

    def prefix(self, off, depth, text):
        if not self.quiet:
            self.edits.append((off, 1, depth, text, 0))

    def suffix(self, off, depth, text):
        if not self.quiet:
            self.edits.append((off, 0, -depth, text, 0))

    def replace(self, off, length, text):
        if not self.quiet:
            self.edits.append((off, 2, 0, text, length))

    def collect_definitions(self, n):
        if n.get("kind") in FUNCTIONS and any(c.get("kind") == "CompoundStmt" for c in n.get("inner", [])):
            p = n.get("previousDecl")
            if p:
                self.defined.add(p)
        for c in n.get("inner", []) or []:
            self.collect_definitions(c)

    def walk(self, n, parent=None, depth=0, scope="ns", ns=()):
        kind = n.get("kind", "")
        implicit = n.get("isImplicit", False)
        if kind in FORBIDDEN_KINDS and not (implicit and kind == "CXXDestructorDecl"):
            self.bad(n, f"{FORBIDDEN_KINDS[kind]} not allowed")
        inner = n.get("inner", []) or []

        if kind == "NamespaceDecl":
            if n.get("name") in ("sapi", "std"):
                self.bad(n, f"namespace {n.get('name')} is reserved")
            for c in inner:
                self.walk(c, n, depth + 1, "ns", ns + (n.get("name", ""),))
            return

        if kind in ("CXXRecordDecl", "RecordDecl"):
            if n.get("tagUsed") == "union":
                self.bad(n, "unions not allowed")
            for b in n.get("bases", []) or []:
                bt = (b.get("type") or {}).get("qualType", "")
                if re.search(r"\bSnakeTactic\b", bt):
                    if n.get("name"):
                        self.tactic_classes.append("::".join([x for x in ns if x] + [n["name"]]))
                elif "sapi::" in bt or bt in ("View", "Vec", "Scratch", "Perception", "Enemy", "EnemyList", "Table4", "Iter", "Move"):
                    self.bad(n, f"deriving from {bt} not allowed")
            for c in inner:
                self.walk(c, n, depth + 1, "class", ns + ((n.get("name") or "",)))
            return

        if kind in ("VarDecl", "ParmVarDecl", "FieldDecl") and not implicit:
            t = _typ(n)
            prob = _type_problem(t)
            if prob:
                self.bad(n, f"'{n.get('name', '')}': {prob} not allowed")
            if kind == "FieldDecl":
                if n.get("isBitfield"):
                    self.bad(n, "bit-fields not allowed")
                if "&" in t:
                    self.bad(n, f"'{n.get('name', '')}': reference fields not allowed")
                if re.search(r"\b(View|Scratch|Perception|Enemy|EnemyList|Iter)\b", t):
                    self.bad(n, f"'{n.get('name', '')}': engine views live only during decide(), never in a field")
            if kind == "ParmVarDecl" and re.search(r"\bauto\b|type-parameter", t):
                self.bad(n, "auto parameters (templates) not allowed")
            if kind == "VarDecl":
                static = n.get("storageClass") == "static" or scope in ("ns", "class")
                if n.get("tls"):
                    self.bad(n, "thread_local not allowed")
                if n.get("storageClass") == "extern":
                    self.bad(n, "extern not allowed")
                if static and not n.get("constexpr"):
                    self.bad(n, f"'{n.get('name', '')}': globals and statics must be constexpr (snakes decide in parallel)")

        if kind in FUNCTIONS and not implicit:
            t = (n.get("type") or {}).get("qualType", "")
            ret = t.split("(")[0] if "->" not in t else t.split("->")[-1]
            if "&" in ret or "*" in ret:
                self.bad(n, f"'{n.get('name', '')}': functions may not return pointers or references")
            if n.get("variadic"):
                self.bad(n, "variadic functions not allowed")
            if (n.get("constexpr") and not self.quiet) or n.get("consteval"):
                self.bad(n, f"'{n.get('name', '')}': constexpr functions not allowed (constexpr variables are)")
            body = [c for c in inner if c.get("kind") == "CompoundStmt"]
            if body:
                b = _begin(body[0])
                if b is not None and self.src[b:b + 1] == b"{":
                    self.prefix(b + 1, depth, FRAME)
            elif not (n.get("explicitlyDefaulted") or n.get("explicitlyDeleted") or n.get("pure") or n.get("id") in self.defined):
                self.bad(n, f"'{n.get('name', '')}' is declared but not defined here (no external functions)")
            if n.get("name") == "main" and scope == "ns":
                self.bad(n, "main not allowed")

        if kind == "LambdaExpr":
            body = inner[-1] if inner else None
            if body and body.get("kind") == "CompoundStmt":
                b = _begin(body)
                if b is not None and self.src[b:b + 1] == b"{":
                    self.prefix(b + 1, depth, FRAME)

        if kind in LOOPS:
            body = (inner[0] if kind == "DoStmt" else inner[-1]) if inner else None
            if not body or body.get("kind") != "CompoundStmt" or self.src[_begin(body):_begin(body) + 1] != b"{":
                self.bad(n, "loop bodies must be in braces { }")
            else:
                self.prefix(_begin(body) + 1, depth, TICK)

        if kind == "UnaryOperator" and n.get("opcode") in ("&", "*"):
            self.bad(n, "pointers (unary & and *) not allowed")

        if kind == "CXXThisExpr":
            # this->member, possibly through an implicit const or base-class conversion
            k = len(self.stack) - 1
            while k >= 0 and self.stack[k].get("kind") == "ImplicitCastExpr" and                     self.stack[k].get("castKind") in ("NoOp", "UncheckedDerivedToBase", "DerivedToBase"):
                k -= 1
            if k < 0 or self.stack[k].get("kind") != "MemberExpr":
                self.bad(n, "'this' only to reach members")

        if kind == "ReturnStmt" and inner and re.search(r"lambda at", _typ(inner[0])):
            self.bad(n, "functions may not return lambdas")

        if kind == "ImplicitCastExpr" and n.get("castKind") in ("ArrayToPointerDecay", "NullToPointer"):
            self.bad(n, "pointers not allowed")
        if kind == "ImplicitCastExpr" and n.get("castKind") == "FunctionToPointerDecay":
            if not parent or parent.get("kind") not in ("CallExpr", "CXXOperatorCallExpr", "CXXMemberCallExpr") or (parent.get("inner") or [None])[0] is not n:
                self.bad(n, "function pointers not allowed")

        if kind in CASTS:
            t = _typ(n)
            prob = _type_problem(t)
            if prob or "&" in t:
                self.bad(n, f"casts to {prob or 'references'} not allowed")

        # integer division, remainder and shifts with defined results; the wrappers start with a space so that
        # `c?a:b/2` does not become `:::sapi`
        if kind in ("BinaryOperator", "CompoundAssignOperator") and n.get("opcode") in DIV_OPS and len(inner) == 2:
            lhs, rhs = inner
            l0, l1, r0, r1 = _begin(lhs), _end(lhs), _begin(rhs), _end(rhs)
            if None in (l0, l1, r0, r1):
                self.bad(n, "cannot place an operator (macros?)")
            else:
                op = self.find_op(l1, r0, n["opcode"])
                if op is None:
                    self.bad(n, "cannot place an operator")
                else:
                    self.prefix(l0, depth, f" ::sapi::detail::{DIV_OPS[n['opcode']]}(")
                    self.replace(op, len(n["opcode"]), ",")
                    self.suffix(r1, depth, ")")

        # floating point to integer with Java's results
        if kind in CASTS | {"ImplicitCastExpr"} and n.get("castKind") == "FloatingToIntegral" and inner:
            sub = inner[0]
            s0, s1 = _begin(sub), _end(sub)
            target = (n.get("type") or {}).get("qualType", "int")
            if None in (s0, s1):
                self.bad(n, "cannot place a conversion")
            elif target == "bool":
                pass
            else:
                self.prefix(s0, depth, f" ::sapi::detail::f2i<{target}>(")
                self.suffix(s1, depth, ")")

        if kind in FUNCTIONS and implicit:
            return  # compiler-generated
        self.stack.append(n)
        for c in inner:
            lam = kind == "LambdaExpr" and c.get("kind") == "CXXRecordDecl"
            self.quiet += lam
            self.walk(c, n, depth + 1, "local" if kind in FUNCTIONS or kind in ("LambdaExpr", "CompoundStmt") else scope, ns)
            self.quiet -= lam
        self.stack.pop()

    def apply(self) -> bytes:
        out = bytearray()
        pos = 0
        for off, order, sub, text, length in sorted(self.edits, key=lambda e: (e[0], e[1], e[2])):
            if off < pos:
                continue
            out += self.src[pos:off]
            out += text.encode()
            pos = off + length
        out += self.src[pos:]
        return bytes(out)


def ast_pass(path: Path, src: bytes, clang: str, reasons: list):
    ast, err = parse_ast(path, clang)
    if ast is None:
        reasons.append("does not compile:\n" + err[:4000])
        return None, ""
    w = Walker(src)
    tops = [n for n in ast.get("inner", []) if not n.get("isImplicit") and _in_main(n)]
    for n in tops:
        w.collect_definitions(n)
    for n in tops:
        w.walk(n)
    for r in w.reasons:
        if r not in reasons:
            reasons.append(r)
    if not w.reasons:
        if len(w.tactic_classes) != 1:
            reasons.append(f"exactly one class must derive from sapi::SnakeTactic (found {len(w.tactic_classes)})")
    if reasons:
        return None, ""
    return w.apply(), w.tactic_classes[0]


# ---- entry points ----------------------------------------------------------------------------------------------------

def _self_hash() -> str:
    h = hashlib.sha256()
    h.update(CHECKER_VERSION.encode())
    h.update(Path(__file__).read_bytes())
    h.update(API_HEADER.read_bytes())
    return h.hexdigest()


def check(path: Path, cache_dir: Path | None = None, clang: str | None = None) -> Result:
    path = Path(path)
    data = path.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    name = path.stem
    key = hashlib.sha256((sha + _self_hash()).encode()).hexdigest()
    if cache_dir:
        cached = Path(cache_dir) / f"{key}.json"
        if cached.exists():
            d = json.loads(cached.read_text(encoding="utf-8"))
            return Result(d["ok"], name, sha, d["chars"], d["reasons"], d["class"], d["instrumented"])
    reasons = []
    if len(data) > MAX_BYTES:
        reasons.append(f"larger than {MAX_BYTES // 1024} KB")
    try:
        src = data.decode("utf-8")
    except UnicodeDecodeError:
        src = data.decode("latin-1")
        reasons.append("not UTF-8")
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.\-]*", name):
        reasons.append("file name: letters, digits, _ . - only")
    token_pass(src, reasons)
    instrumented, cls = b"", ""
    if not reasons:
        out, cls = ast_pass(path, data, clang or find_clang(), reasons)
        instrumented = out or b""
    r = Result(not reasons, name, sha, len(src), reasons, cls, instrumented.decode("utf-8") if instrumented else "")
    if cache_dir and not any(x.startswith("does not compile") and "error:" not in x for x in reasons):
        Path(cache_dir).mkdir(parents=True, exist_ok=True)
        (Path(cache_dir) / f"{key}.json").write_text(json.dumps(r.to_json()), encoding="utf-8")
    return r


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description="Check Snake Battle Royale tactic files against the safe subset.")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--cache", default=str(ROOT / "build" / "check_cache"))
    ap.add_argument("--show", action="store_true", help="print the instrumented source of passing files")
    a = ap.parse_args(argv)
    bad = 0
    for f in a.files:
        r = check(Path(f), Path(a.cache) if a.cache else None)
        if r.ok:
            print(f"PASS {f} ({r.chars} chars, class {r.cls})")
            if a.show:
                print(r.instrumented)
        else:
            bad += 1
            print(f"FAIL {f}")
            for x in r.reasons:
                print("   " + x.replace("\n", "\n   "))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
