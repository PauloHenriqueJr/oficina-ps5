Primeira versão do **Oficina** — central unificada para PlayStation 5 desbloqueado!

## Como usar

1. Execute `Oficina_v1.0.0.elf` pelo Payload Manager NG ou seu loader preferido.
2. Abra o painel pela aba **Mídia** (`Oficina`, `OFIC00001`) ou pelo QR Code em `http://<IP-do-PS5>:8136/`.
3. Na aba **Início**, vincule seu SSD externo para **Downloads** (`OficinaDownloads.id`) e/ou **Saves** (`PS5SavesBackup.id`).

## Novidades da v1.0.0

- **Downloads em até 64 conexões keep-alive (`libSceHttp`):** janela deslizante sequencial de 2 MB (segura para SSD interno e USB/exFAT), 121 certificados raiz Mozilla embutidos, progresso ao vivo desde o 1º byte, pausa/retomada (`OFICWIN1`) e histórico.
- **Captura automática no navegador + Debrid opcional:** captura links diretos de páginas HTML e oferece suporte opt-in a Real-Debrid, TorBox, AllDebrid e Premiumize (com fallback **Baixar sem Debrid**).
- **Instalador de FPKG:** botão **Instalar PKG** em downloads concluídos e na aba **Arquivos**, fila 1 por vez, status real do PS5 (`copying`, `preparing`, `playable`, etc.), progresso por bytes/porcentagem local, detecção de app já instalado, botão **Cancelar** e opção de manter ou apagar o `.pkg` após instalar (mantém por padrão).
- **Backup e restauração de saves PS4/PS5:** backup incremental compatível com `PS5SavesBackup.id` e `backup_daily/`, proteção de jogo aberto/suspenso, nomes reais (`param.json` / `param.sfo`), download em **`.zip`** e restauração com cópia *undo*.
- **Interface nativa responsiva (100% ES5, offline):** foco nítido para DualSense, layout adaptado para celular, QR Code SVG offline, 8 idiomas, modo discreto e logs filtráveis.

## Observações

- O suporte opcional ao Google Drive está planejado para a `v1.1.0`.
- Use o painel apenas em rede local confiável (não exige senha).
- As chaves de Debrid ficam em `/data/oficina/debrid.json` e nunca são exibidas de volta nem registradas nos logs.
