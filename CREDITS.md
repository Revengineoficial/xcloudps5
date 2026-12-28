# Credits and Licenses

**xcloudps5 (GR33N-PS5)** is distributed under the **GNU General Public License v3.0 (GPL-3.0)**.
The full license text is in [LICENSE](LICENSE).

This project is a PlayStation 5 port / adaptation inspired by and derived from **GR33N**:

## GR33N — GPL-3.0
- Repository: <https://github.com/actuallyniaxx/GR33N>
- Author: **actuallyniaxx**
- What was reused/adapted:
  - Full `GPL-3.0` license and `CREDITS.md` attribution chain
  - Exact palette (`#0a0c0b`, `#060807`, `#121614`, `#1e2622`, `#28322d`, `#00ff40`, `#006e28`, `#e8f0eb`, `#809188`, `#ffb400`), `7×3` cover grid layout, `64px` top bar, `48px` bottom bar, Settings list + fixed 5-line description box + live 4-axis deadzone readout, and Debug HUD design
  - 5-language i18n architecture (`Español`, `English`, `Français`, `Italiano`, `Português`) and all 4 exit shortcuts (`SELECT+Back`, `SELECT+START`, `L1+R1+START`, `L3+R3`)
  - Official Microsoft OAuth Device-Code & Xbox Live / XSTS / Profile / GSSV auth chain design
  - Bundled `deps/cjson/` (`cJSON.c`, `cJSON.h`, MIT license)

## Upstream projects credited by GR33N
- **green-nx** (GPL-3.0) by **rmrf404** — <https://github.com/rmrf404/green-nx>
- **green-vita** by **Day-OS** — <https://github.com/Day-OS/green-vita>
- **cJSON** (MIT) by **DaveGamble** — <https://github.com/DaveGamble/cJSON>
- **ps5-payload-sdk** (GPL-3.0) by **John Törnblom / ps5-payload-dev** — <https://github.com/ps5-payload-dev/sdk>
- **ps5-pkgkit** (GPL-3.0) by **BlackBearRevived** — fake-signing + PS5 `.pkg` builder used by `make_pkg.py` — <https://github.com/BlackBearRevived/ps5-pkgkit>

> Independent open-source homebrew project. Not affiliated with or endorsed by Microsoft, Xbox, Sony, or PlayStation.
