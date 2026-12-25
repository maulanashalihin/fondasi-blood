#!/usr/bin/env python3
"""Embed the favicon SVG as a Blood const.

Usage: gen_favicon_blood.py <favicon.svg> <output.blood>

The generated file (src/generated_favicon.blood) is committed:
building the app needs no codegen step, and
`./scripts/dev.sh favicon` regenerates it (CI drift-checks it).
The SVG is emitted as a JSON-escaped string — a raw string
(r#"..."#) cannot be used because SVG attributes such as
fill="#171717" contain the terminator sequence.
"""

import json
import pathlib
import sys


def main() -> None:
    if len(sys.argv) != 3:
        print("usage: gen_favicon_blood.py <favicon.svg> <output.blood>", file=sys.stderr)
        sys.exit(2)
    svg = pathlib.Path(sys.argv[1]).read_text()
    out = (
        "/// GENERATED from web/static/favicon.svg by ./scripts/dev.sh favicon — do not\n"
        "/// edit by hand. Served at /favicon.svg (and fingerprinted) via\n"
        "/// asset_path (see src/assets.blood).\n"
        "namespace fondasi_blood\n\n"
        f'pub const FAVICON_SVG: str = {json.dumps(svg, ensure_ascii=False)};\n'
    )
    pathlib.Path(sys.argv[2]).write_text(out)
    print(f"wrote {sys.argv[2]} ({len(svg)} bytes of SVG)")


if __name__ == "__main__":
    main()
