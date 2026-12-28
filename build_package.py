#!/usr/bin/env python3
"""
xcloudps5 v1.0 — Empacotador PS5
Monta `dist/XCLDP0001/` com `sce_sys/param.json`, `icon0.png` (512x512),
`pic0.png`, `pic1.png` (1920x1080), `homebrew_manifest.json` e assets/fontes.
"""
from __future__ import annotations

import json
import shutil
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DIST = ROOT / "dist"
TITLE_ID = "XCLDP0001"
PKG_ROOT = DIST / TITLE_ID


def build_param_json() -> dict:
    return {
        "applicationCategoryType": 0,
        "applicationDrmType": "free",
        "attribute": 0,
        "attribute2": 0,
        "attribute3": 0,
        "contentBadgeType": 0,
        "contentId": "IV0000-XCLDP0001_00-XCLOUDPS50000003",
        "contentVersion": "03.001.000",
        "localizedParameters": {
            "defaultLanguage": "pt-BR",
            "pt-BR": {"titleName": "xcloudps5 v3.1 — CloudPlay Edition"},
            "en-US": {"titleName": "xcloudps5 v3.1 — CloudPlay Edition"},
        },
        "masterVersion": "03.01",
        "requiredSystemSoftwareVersion": "0x0000000000000000",
        "sdkVersion": "0x0000000000000000",
        "titleId": TITLE_ID,
        "versionFileUri": "",
    }


def build_manifest() -> dict:
    return {
        "name": "xcloudps5",
        "titleId": TITLE_ID,
        "version": "3.1.0",
        "license": "GPL-3.0",
        "singleElf": True,
        "serverBinary": "app/ps5_native/xcloudps5_server.elf",
        "entrypoint": "http://127.0.0.1:8055/",
        "defaultPort": 8055,
        "icon": "sce_sys/icon0.png",
        "background": "sce_sys/pic1.png",
        "description": "CloudPlay Edition (inspirado no GR33N do PS3 + Better xCloud): calibração deadzone DualSense, região/idioma, favoritos, recentes, ping live e single-ELF PS5.",
    }


def main() -> None:
    sce_sys = PKG_ROOT / "sce_sys"
    app_dir = PKG_ROOT / "app"
    sce_sys.mkdir(parents=True, exist_ok=True)
    app_dir.mkdir(parents=True, exist_ok=True)

    (sce_sys / "param.json").write_text(json.dumps(build_param_json(), indent=2, ensure_ascii=False), encoding="utf-8")
    (PKG_ROOT / "homebrew_manifest.json").write_text(json.dumps(build_manifest(), indent=2, ensure_ascii=False), encoding="utf-8")

    shutil.copy2(ROOT / "assets" / "icon0.png", sce_sys / "icon0.png")
    shutil.copy2(ROOT / "assets" / "pic1.png", sce_sys / "pic1.png")
    shutil.copy2(ROOT / "assets" / "pic1.png", sce_sys / "pic0.png")

    shutil.copytree(ROOT / "web", app_dir / "web", dirs_exist_ok=True)
    shutil.copytree(ROOT / "assets", app_dir / "assets", dirs_exist_ok=True)
    shutil.copytree(
        ROOT / "ps5_native",
        app_dir / "ps5_native",
        dirs_exist_ok=True,
        ignore=shutil.ignore_patterns("*.exe"),
    )
    for f in ("cloud_catalog.json", "LICENSE", "README.md"):
        if (ROOT / f).exists():
            shutil.copy2(ROOT / f, app_dir / f)

    zip_path = DIST / f"xcloudps5_{TITLE_ID}.zip"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for p in PKG_ROOT.rglob("*"):
            if p.is_file():
                zf.write(p, p.relative_to(DIST))

    print(f"[OK] Pacote xcloudps5 montado em: {PKG_ROOT}")
    print(f"[OK] Zip: {zip_path}")


if __name__ == "__main__":
    main()
