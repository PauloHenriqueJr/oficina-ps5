<div align="center">

# Oficina

Central tudo-em-um para PlayStation 5 desbloqueado: downloads rápidos, instalador de FPKG, backup e restauração de saves PS4/PS5 e gerenciador de arquivos em um único painel nativo.

**Versão estável atual:** `v1.0.0` (`stable`) • Veja o [CHANGELOG.md](CHANGELOG.md) para detalhes completos.

</div>

## Recursos principais

- **Atalho nativo na aba Mídia (`OFIC00001`):** logo própria da caixa de ferramentas (`256×256` RGBA + ícone compacto `80×80` para catálogo) abrindo direto em `http://127.0.0.1:8136/`.
- **QR Code offline para celular:** escaneie e controle downloads, instalações, arquivos e saves pela rede local.
- **Downloads (até 64 conexões keep-alive):** `libSceHttp` (HTTP/1.1) com 121 certificados raiz Mozilla embutidos e janela deslizante sequencial de `2 MB` — seguro em SSD interno (`/data`) e externo USB/exFAT (`/mnt/usb*`), com limite automático de 16 conexões para CDN do TorBox e tolerância a falha individual de conexão.
- **Captura automática no navegador:** detecta páginas HTML de hoster, abre a página na TV, captura o link direto após clicar em *Download* e volta ao painel.
- **Debrid opcional (opt-in):** Real-Debrid, TorBox, AllDebrid e Premiumize com **login oficial via QR Code** no celular (TorBox, Real-Debrid e AllDebrid), opção *Só se estiver em cache* (TorBox), acompanhamento em nuvem e fallback **Baixar sem Debrid**.
- **Instalador de FPKG integrado:** botão **Instalar PKG** em **Downloads** e **Arquivos**, opção *Instalar ao concluir*, opção *Apagar `.pkg` após instalar*, status real (`preparing`/`copying`/`playable`/`completed`), detecção de app já instalado e botão **Cancelar**.
- **Backup e restauração de saves PS4/PS5:** incremental (`OficinaSaves.id` em novos discos, compatível com `PS5SavesBackup.id` / `PS5IMG2`), **agrupado por jogo** com data/hora reais e cache de nomes (`.game_name`), proteção contra jogo aberto/suspenso, snapshots diários (0–10), histórico, restauração com *undo* e exportação em **`.zip`**.
- **Arquivos & Discos inteligentes:** marcadores persistentes (`OficinaDownloads.id`, `OficinaSaves.id` e compatibilidade com `PS5SavesBackup.id`), avisos de troca/ausência de USB, breadcrumbs clicáveis, filtro instantâneo e chip **Só `.pkg`**.
- **8 idiomas + Modais estilo PS5:** `pt-BR`, `en`, `es`, `fr`, `de`, `it`, `ja`, `zh-CN` com seletor de globo no topo da tela, modais nativos (zero `alert`/`confirm`/`prompt`), notificações sem duplicidade, modo discreto e logs filtráveis.

## Instalação via Payload Manager

Adicione a fonte **Oficina Official**:

```text
https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json
```

## Compilação

```bash
export PS5_PAYLOAD_SDK=/caminho/para/ps5-payload-sdk
export LLVM_CONFIG=/opt/homebrew/opt/llvm@18/bin/llvm-config
make clean all
```

## Licença

GPL-3.0.
