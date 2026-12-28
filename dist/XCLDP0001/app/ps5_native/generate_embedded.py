#!/usr/bin/env python3
"""
xcloudps5 — Embedded Asset Generator
Packs UI, cloud_catalog.json, photorealistic icon0.png, bg_hero.jpg,
and all 5 key-art JPEGs into embedded_assets.h / embedded_assets.c
for a single self-contained PS5 ELF binary.
"""
from __future__ import annotations

import hashlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
HEADER = HERE / "embedded_assets.h"
SOURCE = HERE / "embedded_assets.c"

ENTRIES = [
    ("/index.html", "text/html; charset=utf-8", ROOT / "web" / "index.html", False),
    ("/styles.css", "text/css; charset=utf-8", ROOT / "web" / "styles.css", False),
    ("/app.js", "application/javascript; charset=utf-8", ROOT / "web" / "app.js", False),
    ("/cloud_catalog.json", "application/json; charset=utf-8", ROOT / "cloud_catalog.json", False),
    ("/assets/icon0.png", "image/png", ROOT / "assets" / "icon0.png", True),
    ("/assets/bg_hero.jpg", "image/jpeg", ROOT / "assets" / "bg_hero.jpg", True),
    ("/assets/art_ctrl.jpg", "image/jpeg", ROOT / "assets" / "art_ctrl.jpg", True),
    ("/assets/art_scifi.jpg", "image/jpeg", ROOT / "assets" / "art_scifi.jpg", True),
    ("/assets/art_fantasy.jpg", "image/jpeg", ROOT / "assets" / "art_fantasy.jpg", True),
    ("/assets/art_chip.jpg", "image/jpeg", ROOT / "assets" / "art_chip.jpg", True),
    ("/assets/art_hw.jpg", "image/jpeg", ROOT / "assets" / "art_hw.jpg", True),
]


def hex_block(data: bytes) -> str:
    return ",\n".join(
        "  " + ",".join(f"0x{b:02x}" for b in data[i : i + 20])
        for i in range(0, len(data), 20)
    )


def main() -> None:
    HEADER.write_text(
        """#ifndef XCLOUDPS5_EMBEDDED_ASSETS_H
#define XCLOUDPS5_EMBEDDED_ASSETS_H

#include <stddef.h>

typedef struct {
    const char *path;
    const char *mime;
    const char *etag;
    const unsigned char *data;
    size_t len;
    int cacheable;
} EmbeddedAsset;

extern const EmbeddedAsset g_embedded_assets[];
extern const size_t g_embedded_asset_count;

const EmbeddedAsset *find_embedded_asset(const char *path);

#endif
""",
        encoding="utf-8",
    )

    chunks = ['#include "embedded_assets.h"\n#include <string.h>\n\n']
    rows = []
    total = 0
    for idx, (url, mime, path, cacheable) in enumerate(ENTRIES):
        if not path.is_file():
            raise SystemExit(f"Asset obrigatório ausente: {path}")
        raw = path.read_bytes()
        total += len(raw)
        etag = hashlib.sha256(raw).hexdigest()[:12]
        sym = f"g_xc_asset_{idx}"
        chunks.append(f"/* {url} ({len(raw)} bytes) */\nstatic const unsigned char {sym}[] = {{\n")
        chunks.append(hex_block(raw))
        chunks.append("\n};\n\n")
        rows.append(f'  {{ "{url}", "{mime}", "\\"{etag}\\"", {sym}, sizeof({sym}), {1 if cacheable else 0} }}')

    chunks.append("const EmbeddedAsset g_embedded_assets[] = {\n" + ",\n".join(rows) + "\n};\n\n")
    chunks.append(
        "const size_t g_embedded_asset_count = sizeof(g_embedded_assets) / sizeof(g_embedded_assets[0]);\n\n"
    )
    chunks.append(
        """const EmbeddedAsset *find_embedded_asset(const char *path) {
    if (!path) return NULL;
    for (size_t i = 0; i < g_embedded_asset_count; i++) {
        if (strcmp(g_embedded_assets[i].path, path) == 0) {
            return &g_embedded_assets[i];
        }
    }
    return NULL;
}
"""
    )
    SOURCE.write_text("".join(chunks), encoding="utf-8")
    print(f"[OK] embedded_assets.c gerado: {len(ENTRIES)} arquivos, {total / (1024 * 1024):.2f} MB.")


if __name__ == "__main__":
    main()
