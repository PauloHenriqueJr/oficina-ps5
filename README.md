<div align="center">

# Oficina

Central tudo-em-um para PlayStation 5 desbloqueado: downloads rápidos, instalador de FPKG, backup e restauração de saves PS4/PS5 e gerenciador de arquivos em um único painel nativo.

</div>

## Recursos da v1.0.0

- **Atalho nativo na aba Mídia (`OFIC00001`):** ícone próprio 256×256 RGBA abrindo direto em `http://127.0.0.1:8136/`.
- **QR Code offline para celular:** escaneie e controle downloads, instalações, arquivos e saves pela rede local.
- **Downloads (até 64 conexões keep-alive):** `libSceHttp` (HTTP/1.1) com 121 certificados raiz Mozilla embutidos e janela deslizante sequencial de `2 MB` — seguro e veloz em SSD interno (`/data`) e externo USB/exFAT (`/mnt/usb*`).
- **Captura automática no navegador:** detecta páginas HTML de hoster, abre a página na TV, captura o link direto após clicar em *Download* e volta ao painel.
- **Debrid opcional (opt-in):** Real-Debrid, TorBox, AllDebrid e Premiumize com mensagens claras em português e fallback **Baixar sem Debrid**.
- **Instalador de FPKG integrado:** botão **Instalar PKG** em downloads concluídos e na aba **Arquivos**, opção *Instalar ao concluir* e manutenção padrão do arquivo `.pkg` (com opção de apagar após instalar).
- **Backup e restauração de saves PS4/PS5:** backup incremental, proteção contra jogos abertos/suspensos, snapshots diários (0–10), histórico de versões, restauração com cópia *undo*, nomes reais (`param.json` / `param.sfo`) e download direto em **`.zip`**.
- **Marcadores de disco inteligentes:** compatível com `PS5SavesBackup.id` (saves) e `OficinaDownloads.id` (downloads) — nunca troca o disco ao reiniciar mesmo se `/mnt/usb0` e `/mnt/usb1` inverterem.
- **Modo discreto e convivência ao jogar:** oculta notificações de progresso/jogo aberto durante a jogatina e permite priorizar o backup de saves quando ambos usam o mesmo USB.
- **8 idiomas + logs filtráveis:** `pt-BR`, `en`, `es`, `fr`, `de`, `it`, `ja`, `zh-CN`; filtros `Todos`, `Erros`, `Downloads`, `Saves`, `PKG`.

## Compilação

```bash
export PS5_PAYLOAD_SDK=/caminho/para/ps5-payload-sdk
export LLVM_CONFIG=/opt/homebrew/opt/llvm@18/bin/llvm-config
make clean all
```

## Licença

GPL-3.0.
