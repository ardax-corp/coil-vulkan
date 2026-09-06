#!/usr/bin/env python3
"""Pack compiled SPIR-V into shaders.inc (uint32 words)."""

from __future__ import annotations

import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parent
OUT = ROOT / "shaders.inc"
SHADERS = (
    ("tri_vert", "shaders/tri.vert.spv"),
    ("quad_vert", "shaders/quad.vert.spv"),
    ("color_frag", "shaders/color.frag.spv"),
)


def main() -> None:
    lines = [
        "/* Generated SPIR-V. Rebuild: make -C native shaders */",
        "#pragma once",
        "#include <stdint.h>",
        "",
    ]
    for name, rel in SHADERS:
        data = (ROOT / rel).read_bytes()
        if len(data) % 4:
            raise SystemExit(f"{rel} is not 4-byte aligned")
        words = struct.unpack("<%dI" % (len(data) // 4), data)
        lines.append(f"static const uint32_t {name}_spv[] = {{")
        row: list[str] = []
        for w in words:
            row.append("0x%08x" % w)
            if len(row) == 6:
                lines.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            lines.append("    " + ", ".join(row) + ",")
        lines.append("};")
        lines.append(f"static const uint32_t {name}_spv_words = {len(words)};")
        lines.append("")
    OUT.write_text("\n".join(lines) + "\n")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
