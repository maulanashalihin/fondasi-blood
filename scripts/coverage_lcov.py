#!/usr/bin/env python3
"""Reachability coverage report for fondasi-blood -> lcov.info for Codecov.

Why not instrumented coverage: the Blood toolchain (0.0.23) has no
coverage mode -- `blood test --help` offers no coverage flag or env var
(verified). fondasi-rust gets a true number from cargo-llvm-cov; Blood
cannot. This script therefore reports the honest proxy that *can* be
computed:

METRIC (function reachability, not execution counts)
  Universe : every non-empty line inside a top-level `fn` body in
             src/**/*.blood, excluding
               *_tests.blood           (the tests themselves),
               src/test_support.blood  (shared test helpers),
               src/generated_*.blood   (embedded data, not code),
               src/main.blood          (boot entrypoint -- mirror of
                                        fondasi-rust's codecov.yml, which
                                        ignores src/main.rs).
             Layer methods (indented `fn` inside `layer` blocks, i.e.
             the production Exchange/Ticker lane) are outside the
             universe for the same reason Rust's boot code is.
  Covered  : a function is covered when reachable from a test root.
             Roots are (a) every defined function name referenced
             in test code -- whole *_tests.blood suite files and the
             shared test_support helpers, plus only the test-block
             spans of files where tests colocate with production
             code (so production code never roots itself) -- and
             (b) every defined function name referenced in the
             *test-lane wiring* of
             src/handler/router.blood: dispatch_worker + finish_response
             and the FondasiAppTest handle (the production-only
             FondasiTicker/FondasiRoutes span is excluded, so functions
             only the SSE ticker calls stay honestly uncovered).
             Reachability then follows `name(` call sites through
             covered bodies.
  Lines    : all lines of a covered function count 1 hit, others 0.

Limits: a name mentioned in a comment or string counts as referenced
(slight over-approximation); branch-level execution is not measured.
The value is regression signal: when a test stops exercising a
function, coverage drops in CI and Codecov's trend shows it.

Gate: the script FAILS (exit 1) when a function outside the allowlist
has no test reachability, so a new feature whose functions no test
touches turns CI red. The one current exception is health_payload,
whose only caller is the production SSE ticker (outside the test
lane). Deliberate exceptions go through --allow-uncovered=a,b
(an empty value means no exceptions) and deserve a review note.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
_args = sys.argv[1:]
OUT = next((a for a in _args if not a.startswith("--")), "coverage-reachability.info")
_allow_arg = next((a.split("=", 1)[1] for a in _args if a.startswith("--allow-uncovered")), None)
ALLOW_UNCOVERED = {"health_payload"} if _allow_arg is None else {x for x in _allow_arg.split(",") if x}
EXCLUDE = {"src/generated_css.blood", "src/generated_favicon.blood", "src/main.blood", "src/test_support.blood"}

FN_RE = re.compile(r"^(?:pub\s+)?fn\s+([A-Za-z_][A-Za-z0-9_.]*)\s*\(")


def scan_lines(path):
    """Yield (lineno, text, in_raw_string_at_start) tracking r#\"...\"# spans."""
    in_raw = False
    for i, line in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(), 1):
        was_in_raw = in_raw
        # Toggle raw-string state on each r#" opener / "# closer on the line.
        j = 0
        while j < len(line):
            if in_raw:
                k = line.find('"#', j)
                if k < 0:
                    j = len(line)
                else:
                    in_raw = False
                    j = k + 2
            else:
                k = line.find('r#"', j)
                if k < 0:
                    j = len(line)
                else:
                    in_raw = True
                    j = k + 3
        yield i, line, was_in_raw


def parse_functions(rel, path):
    """Top-level fn definitions: name -> (rel, start_line, [body line numbers])."""
    lines = list(scan_lines(path))
    fns = {}
    i = 0
    while i < len(lines):
        lineno, text, in_raw = lines[i]
        m = None if in_raw else FN_RE.match(text)
        if not m:
            i += 1
            continue
        name = m.group(1)
        key = name.split(".")[-1]
        body = [lineno]
        j = i + 1
        while j < len(lines):
            ln2, tx2, raw2 = lines[j]
            if raw2:
                if tx2.strip():
                    body.append(ln2)
                j += 1
                continue
            if tx2.strip() == "":
                j += 1
                continue
            if tx2[0] in " \t":
                body.append(ln2)
                j += 1
                continue
            break
        # Rewind over trailing blank lines (not part of the body count anyway).
        fns[key] = (rel, lineno, body)
        i = j
    return fns


def main():
    src_files = sorted(
        p for p in Path(ROOT, "src").rglob("*.blood")
        if p.relative_to(ROOT).as_posix() not in EXCLUDE
        and not p.name.endswith("_tests.blood")
    )
    functions = {}
    for p in src_files:
        functions.update(parse_functions(p.relative_to(ROOT).as_posix(), p))

    names = set(functions)
    pat = {n: re.compile(r"\b" + re.escape(n) + r"\b") for n in names}
    call_pat_src = r"\b(%s)\s*\("

    def referenced(text):
        return {n for n in names if pat[n].search(text)}

    # Call edges per function, from its body lines only.
    edges = {}
    file_text = {}
    for p in src_files:
        file_text[p.relative_to(ROOT).as_posix()] = p.read_text(encoding="utf-8", errors="ignore")
    for name, (rel, _start, body) in functions.items():
        rlines = file_text[rel].splitlines()
        body_text = "\n".join(rlines[ln - 1] for ln in body)
        edges[name] = referenced(body_text)

    # Roots: anything the tests mention, plus the test-lane wiring in
    # router.blood (dispatch/finish + FondasiAppTest handle), excluding
    # fn definition lines (a definition is not a call) and excluding the
    # production-only Ticker/Exchange span. Test mentions come from the
    # whole *_tests.blood suites and test_support helpers, plus only the
    # test-block spans of colocated files (production code sharing a file
    # with its tests must not root itself).
    def test_block_spans(text):
        out = []
        ls = text.splitlines()
        i = 0
        while i < len(ls):
            if ls[i].startswith("test "):
                j = i + 1
                while j < len(ls) and ls[j] != "}":
                    j += 1
                out.extend(ls[i:j + 1])
                i = j + 1
            else:
                i += 1
        return "\n".join(out)

    roots_parts = []
    for p in sorted(Path(ROOT, "src").rglob("*.blood")):
        rel = p.relative_to(ROOT).as_posix()
        if rel.endswith("_tests.blood") or rel == "src/test_support.blood":
            roots_parts.append(p.read_text(encoding="utf-8", errors="ignore"))
        elif rel not in EXCLUDE:
            roots_parts.append(test_block_spans(p.read_text(encoding="utf-8", errors="ignore")))
    router_lines = file_text.get("src/handler/router.blood", "").splitlines()
    lane_start = next((i for i, l in enumerate(router_lines) if "layer FondasiTicker" in l), len(router_lines))
    lane_end = next((i for i, l in enumerate(router_lines) if "layer FondasiWorker" in l), len(router_lines))
    wiring = [l for i, l in enumerate(router_lines)
              if not (lane_start <= i < lane_end) and not FN_RE.match(l)]
    covered = referenced("\n".join(roots_parts)) | referenced("\n".join(wiring))
    stack = list(covered)
    while stack:
        cur = stack.pop()
        for nxt in edges.get(cur, set()):
            if nxt not in covered:
                covered.add(nxt)
                stack.append(nxt)

    # Emit lcov.
    out_lines = ["TN:"]
    total_lf = total_lh = total_fnf = total_fnh = 0
    uncovered = []
    by_file = {}
    for name, (rel, start, body) in sorted(functions.items(), key=lambda kv: (kv[1][0], kv[1][1])):
        by_file.setdefault(rel, []).append((name, start, body))
    for rel in sorted(by_file):
        fns = sorted(by_file[rel], key=lambda t: t[1])
        out_lines.append(f"SF:{rel}")
        lf = lh = 0
        for name, start, body in fns:
            hit = 1 if name in covered else 0
            out_lines.append(f"FN:{start},{name}")
            out_lines.append(f"FNDA:{hit},{name}")
            if not hit:
                uncovered.append(f"{rel}:{start} {name}")
            for ln in sorted(set(body)):
                out_lines.append(f"DA:{ln},{hit}")
                lf += 1
                lh += hit
        out_lines.append(f"FNF:{len(fns)}")
        out_lines.append(f"FNH:{sum(1 for n, _, _ in fns if n in covered)}")
        out_lines.append(f"LF:{lf}")
        out_lines.append(f"LH:{lh}")
        out_lines.append("end_of_record")
        total_lf += lf
        total_lh += lh
        total_fnf += len(fns)
        total_fnh += sum(1 for n, _, _ in fns if n in covered)

    out_path = Path(OUT)
    if not out_path.is_absolute():
        out_path = ROOT / out_path
    out_path.write_text("\n".join(out_lines) + "\n", encoding="utf-8")

    line_pct = (100.0 * total_lh / total_lf) if total_lf else 100.0
    fn_pct = (100.0 * total_fnh / total_fnf) if total_fnf else 100.0
    print(f"reachability coverage: lines {total_lh}/{total_lf} ({line_pct:.1f}%), "
          f"functions {total_fnh}/{total_fnf} ({fn_pct:.1f}%)")
    print(f"wrote {out_path.relative_to(ROOT)}")
    if uncovered:
        print("uncovered functions:")
        for u in uncovered:
            print(f"  {u}")
    new_uncovered = [u for u in uncovered if u.rsplit(" ", 1)[-1] not in ALLOW_UNCOVERED]
    if new_uncovered:
        print("coverage gate FAILED: functions with no test reachability "
              "(add tests, or allowlist deliberately via --allow-uncovered):", file=sys.stderr)
        for u in new_uncovered:
            print(f"  {u}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
