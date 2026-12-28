<<<<<<< HEAD
# xcloudps5
=======
# xcloudps5 v2.0 — CloudPlay Edition para PS5 (Single-ELF)

Launcher fotorrealista inspirado no **GR33N (cliente xCloud do PS3)** e nos recursos de UX do **Better xCloud**, compilado em **um único `.elf` nativo em C11** para PlayStation 5 (`ProsperoWeb` / WebKit).

## Recursos v2.0

- **Calibração DualSense estilo GR33N (PS3):** anéis visuais ao vivo para `L3`/`R3`, ajuste de **deadzone (0%–35%)**, barras analógicas **L2/R2**, mapeamento DualSense → Xbox e opção de inverter `○ / ×`.
- **Região & Idioma (estilo Better xCloud):** seleção de região alvo (`Auto`, `Brasil Sul`, `EUA Leste`, `EUA Oeste`, `Europa Oeste`), idioma do portal Xbox (`pt-BR`, `en-US`, `es-ES`) e perfil de vídeo (`Auto`, `1080p`, `720p`).
- **Multi-Cloud & Busca Instantânea:** abas `Grátis` (Xbox F2P + GeForce NOW Free oficial), `Game Pass` (assinantes oficiais), `Remote Play` (seu próprio Xbox sem filas/assinatura) + **Favoritos (`★`)**, **Recentemente Acessados** e busca em tempo real.
- **Monitor de Latência ao Vivo:** gráfico canvas contínuo em `/api/ping`.
- **Persistência nativa no PS5:** salva preferências em `/data/xcloudps5/settings.json` via `POST /api/settings`.
- **Login oficial Microsoft (Device Link):** link direto para `microsoft.com/link` (nunca solicita ou armazena senhas).
- **Single-ELF + Release automático:** `.github/workflows/build-ps5.yml` compila com `ps5-payload-sdk` e publica `xcloudps5_server.elf` + `xcloudps5_XCLDP0001_PS5_READY.zip` (com `eboot.elf`) na aba **Releases** (`v2.0.0`).

## Transparência & Política Oficial

- **Jogos gratuitos na nuvem:** redireciona para o portal oficial **Free-to-Play** do Xbox Cloud Gaming (ex.: Fortnite), acessível com uma conta Microsoft gratuita — sujeito às regras e filas oficiais da Microsoft.
- **Xbox Game Pass:** exige uma **assinatura Xbox Game Pass Ultimate oficial ativa** na sua conta Microsoft. Este projeto **não** burla pagamento, DRM ou limites de tempo dos servidores da Microsoft.
- **Xbox Remote Play:** permite transmitir os jogos do **seu próprio console Xbox** em casa direto para o PS5, sem assinatura paga e sem filas públicas.

---

## Recursos

- **Single-ELF nativo (`xcloudps5_server.elf`):** toda a UI, `cloud_catalog.json`, `icon0.png`, fundo e artes fotorrealistas embutidos em memória (`embedded_assets.c`) com `ETag` / `304 Not Modified`.
- **Design fotorrealista em tema esmeralda/obsidiana** com modo tela cheia (`F` ou botão no topo).
- **Diagnóstico ao vivo do DualSense** (`Gamepad API`) e navegação completa por controle (`L1`/`R1` abas, `D-Pad` navegar, `×` abrir, `○` fechar).
- **Build e publicação automáticos no GitHub Releases** via `.github/workflows/build-ps5.yml`.

---

## Como Baixar e Usar no PS5

1. Baixe `xcloudps5_server.elf` (ou `xcloudps5_XCLDP0001_PS5_READY.zip`) na aba **Releases** deste repositório.
2. Envie `xcloudps5_server.elf` ao `elfldr` do PS5 (porta `9021`):
   ```bash
   ./ps5_native/deploy_elf.sh <IP_DO_PS5>
   ```
3. Abra `http://127.0.0.1:8055` no navegador do PS5 (recomendado: **ProsperoWeb**).

### Sobre `eboot.elf` vs `eboot.bin` / `.pkg`
- O GitHub Actions gera o **`xcloudps5_server.elf`** e o **`eboot.elf`** reais (formato `websrv`/`elfldr`) com o `ps5-payload-sdk`.
- **`.pkg` instalável (PS5 desbloqueado FW 3.00–6.02):** o workflow também publica **`xcloudps5.pkg`** (fake pkg `PPSA99998`, fake-assinado via [ps5-pkgkit](https://github.com/BlackBearRevived/ps5-pkgkit)). Para gerar localmente:
  ```bash
  pip install ps5_pkgkit-0.3.0-py3-none-any.whl   # wheel oficial do ps5-pkgkit
  python make_pkg.py --elf ps5_native/xcloudps5_server.elf --out dist/xcloudps5.pkg
  ```
  Instalação: envie o `.pkg` ao console e instale via **etaHEN DPI** (porta 9090) ou qualquer instalador compatível com kstuff-ng — requer **kstuff ativo** (menu Kstuff do etaHEN). O app aparece na tela inicial como "xcloudps5 v3.1" e sobe o servidor web na porta 8055 (`http://<IP_DO_PS5>:8055`).
- Para um tile `.pkg` nativo alternativo com `eboot.bin`, importe `dist/XCLDP0001/` no **Packwright** ou **PS5PKGTool** junto ao seu `eboot.bin` forwarder.

### Renomear o repositório no GitHub para `xcloudps5`
Em **GitHub → Settings → General → Repository name**, altere de `revstore` para `xcloudps5` (o GitHub redireciona o endereço antigo automaticamente) e atualize localmente:
```bash
git remote set-url origin https://github.com/Revengineoficial/xcloudps5.git
```

## Licença

MIT.
>>>>>>> 2ce5f1d (xcloudps5 v3.1: stability hardening + real .pkg pipeline (ps5-pkgkit))
