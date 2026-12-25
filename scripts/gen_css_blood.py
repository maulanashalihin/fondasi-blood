#!/usr/bin/env python3
"""Embed compiled Tailwind CSS as a Blood const.

Usage: gen_css_blood.py <compiled.css> <output.blood>

The generated file (src/generated_css.blood) is committed: building
the app needs no Bun/Node toolchain, and `./scripts/dev.sh css`
regenerates it (CI drift-checks it). The CSS is emitted as a Blood
raw string (r#"..."#); the generator refuses to embed output that
contains the terminator sequence.
"""

import pathlib
import sys


def main() -> None:
    if len(sys.argv) != 3:
        print("usage: gen_css_blood.py <compiled.css> <output.blood>", file=sys.stderr)
        sys.exit(2)
    css = pathlib.Path(sys.argv[1]).read_text()
    if '"#' in css:
        print("error: compiled CSS contains the raw-string terminator `\"#`", file=sys.stderr)
        sys.exit(1)
    out = (
        "/// GENERATED from web/assets/input.css by ./scripts/dev.sh css — do not\n"
        "/// edit by hand. Tailwind v4 output (minified), served content-\n"
        "/// fingerprinted via asset_path (see src/assets.blood).\n"
        "namespace fondasi_blood\n\n"
        f'pub const APP_CSS: str = r#"{css}"#;\n'
    )
    pathlib.Path(sys.argv[2]).write_text(out)
    print(f"wrote {sys.argv[2]} ({len(css)} bytes of CSS)")


if __name__ == "__main__":
    main()
