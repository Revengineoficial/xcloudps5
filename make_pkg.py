#!/usr/bin/env python3
"""
make_pkg.py — Monta o .pkg instalável do xcloudps5 para PS5 desbloqueado.

Pipeline:
  1. Stage da pasta de título PPSA99998/ (eboot.bin + sce_sys/param.json +
     icon0.png + pic1.png) a partir do ELF single-ELF compilado.
  2. Chama o ps5-pkgkit (GPL-3.0, https://github.com/BlackBearRevived/ps5-pkgkit)
     para fake-assinar o ELF e montar o contêiner .pkg (formato verificado em
     hardware PS5 FW 3.00–6.02 com kstuff/etaHEN).
  3. Verifica o .pkg gerado.

Requisitos:
  - ps5-pkgkit v0.3.0+:  pip install ps5_pkgkit-0.3.0-py3-none-any.whl
    (wheel oficial: https://github.com/BlackBearRevived/ps5-pkgkit/releases)
  - ELF PS5 compilado:  ps5_native/xcloudps5_server.elf
    (build via GitHub Actions ou `make ps5` com PS5_PAYLOAD_SDK)

Uso:
  python make_pkg.py [--elf CAMINHO_DO_ELF] [--out dist/xcloudps5.pkg]

O .pkg resultante instala via etaHEN DPI (porta 9090) ou qualquer
instalador compatível com kstuff-ng. Requer kstuff ativo no console.
"""

from __future__ import annotations

import argparse
import json
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
TITLE_ID = "PPSA99998"
CONTENT_ID = "UP9000-PPSA99998_00-XCLOUDPS50000003"
STAGE_DIR = ROOT / "dist" / "pkgstage" / TITLE_ID

# e_types que o ps5-pkgkit fake-assina (ET_SCE_EXEC_ASLR / ET_SCE_DYNAMIC)
SCE_E_TYPES = (0xFE10, 0xFE18)
ET_EXEC = 2
ET_DYN = 3  # prospero-clang gera PIE por padrão


def check_elf(elf: Path) -> int:
    """Valida o cabeçalho ELF; retorna o e_type (patcheável no stage)."""
    head = elf.read_bytes()[:0x40]
    if len(head) < 0x40 or head[:4] != b"\x7fELF":
        sys.exit(f"[ERRO] {elf} não é um ELF válido.")
    if head[4] != 2 or head[5] != 1:
        sys.exit("[ERRO] ELF precisa ser 64-bit little-endian (ELF64LE).")
    e_machine = struct.unpack_from("<H", head, 0x12)[0]
    if e_machine != 0x3E:
        sys.exit(f"[ERRO] e_machine=0x{e_machine:04x}; PS5 exige x86-64 (0x3E).")
    return struct.unpack_from("<H", head, 0x10)[0]


def stage(elf: Path, e_type: int) -> None:
    """Monta a pasta de título PPSA99998/ com a estrutura exigida."""
    if STAGE_DIR.exists():
        for attempt in range(5):  # OneDrive/AV pode travar o rmdir por instantes
            try:
                shutil.rmtree(STAGE_DIR)
                break
            except (PermissionError, OSError):
                if attempt == 4:
                    raise
                import time
                time.sleep(0.5)
    sce_sys = STAGE_DIR / "sce_sys"
    sce_sys.mkdir(parents=True, exist_ok=True)

    data = bytearray(elf.read_bytes())
    if e_type not in SCE_E_TYPES:
        # O ps5-pkgkit só fake-assina e_type 0xFE10/0xFE18 (apps nativos PS5).
        # ELFs de payload (ET_EXEC=2 / ET_DYN=3, PIE do prospero-clang) são
        # patcheados na CÓPIA staged — o ELF original permanece intacto.
        if e_type not in (ET_EXEC, ET_DYN):
            sys.exit(f"[ERRO] e_type=0x{e_type:04x} inesperado; apenas ET_EXEC "
                     "(2), ET_DYN (3), 0xFE10 e 0xFE18 são suportados.")
        struct.pack_into("<H", data, 0x10, 0xFE18)
        print(f"[INFO] e_type patcheado 0x{e_type:04x} -> 0xFE18 na cópia staged "
              "(necessário para fake-sign do ps5-pkgkit).")
    (STAGE_DIR / "eboot.bin").write_bytes(bytes(data))
    shutil.copy2(ROOT / "assets" / "icon0.png", sce_sys / "icon0.png")
    shutil.copy2(ROOT / "assets" / "bg_hero.jpg", sce_sys / "pic1.png")

    param = {
        "id": "UP9000-PPSA99998_00-XCLOUDPS50000003",
        "titleId": TITLE_ID,
        "contentId": CONTENT_ID,
        "usurpParentalLevel": 0,
        "usurpVersion": "03.01",
        "appType": "p",
        "packageName": "xcloudps5",
        "shortcutPackagePath": None,
        "savedataDataClass": "UserSaveData",
        "savedataBlockAllocUnitCount": 3,
        "savedataDiscardDataOnTitleDestruction": True,
        "hintImages": [{"type": "small", "path": "sce_sys/pic1.png"}],
        "params": [{"key": "targetStartDuration", "value": 0}],
        "screenSize": "1920x1080",
        "titleType": "app",
        "applicationCategoryType": 0,
        "applicationDrmType": "free",
        "attribute": 0,
        "attribute2": 0,
        "localizedParameters": {
            "defaultLanguage": "pt-BR",
            "pt-BR": {"titleName": "xcloudps5 v3.1 — CloudPlay Edition"},
            "en-US": {"titleName": "xcloudps5 v3.1 — CloudPlay Edition"},
        },
        "contentVersion": "03.001.000",
        "requiredSystemSoftwareVersion": "0x0000000000000000",
        "sdkVersion": "0x0000000000000000",
        "versionFileUri": "",
    }
    (sce_sys / "param.json").write_text(
        json.dumps(param, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"[OK] Pasta de título staged em {STAGE_DIR}")


def pkgkit_cmd() -> list[str]:
    """Encontra o executável do ps5-pkgkit (CLI instalado ou módulo)."""
    if shutil.which("ps5-pkgkit"):
        return ["ps5-pkgkit"]
    try:
        import ps5_pkgkit  # noqa: F401
        return [sys.executable, "-m", "ps5_pkgkit"]
    except ImportError:
        pass
    sys.exit(
        "[ERRO] ps5-pkgkit não encontrado. Instale com:\n"
        "  pip install ps5_pkgkit-0.3.0-py3-none-any.whl\n"
        "  (wheel: https://github.com/BlackBearRevived/ps5-pkgkit/releases)")


def build(out: Path) -> None:
    """Executa ps5-pkgkit build + verify."""
    cmd = pkgkit_cmd()
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.exists():
        out.unlink()

    r = subprocess.run([*cmd, "build", str(STAGE_DIR), "-o", str(out),
                        "--content-id", CONTENT_ID, "--firmware", "3.00"],
                       capture_output=True, text=True)
    print(r.stdout)
    if r.returncode != 0:
        print(r.stderr, file=sys.stderr)
        sys.exit("[ERRO] ps5-pkgkit build falhou.")

    r = subprocess.run([*cmd, "verify", str(out)],
                       capture_output=True, text=True)
    print(r.stdout)
    if r.returncode != 0:
        print(r.stderr, file=sys.stderr)
        sys.exit("[ERRO] ps5-pkgkit verify falhou — pkg corrompido.")

    size_mb = out.stat().st_size / (1024 * 1024)
    print(f"[OK] {out} ({size_mb:.1f} MB) pronto para instalar "
          "(etaHEN DPI / instalador kstuff-ng, requer kstuff ativo).")


def main() -> None:
    ap = argparse.ArgumentParser(description="Gera o .pkg do xcloudps5 para PS5 desbloqueado.")
    ap.add_argument("--elf", default=str(ROOT / "ps5_native" / "xcloudps5_server.elf"),
                    help="caminho do ELF single-ELF compilado")
    ap.add_argument("--out", default=str(ROOT / "dist" / "xcloudps5.pkg"),
                    help="arquivo .pkg de saída")
    args = ap.parse_args()

    elf = Path(args.elf)
    if not elf.is_file():
        sys.exit(f"[ERRO] ELF não encontrado: {elf}\n"
                 "Compile primeiro (make ps5 no GitHub Actions ou localmente "
                 "com PS5_PAYLOAD_SDK).")
    e_type = check_elf(elf)
    stage(elf, e_type)
    build(Path(args.out))


if __name__ == "__main__":
    main()