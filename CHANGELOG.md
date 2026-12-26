# Changelog — Oficina

Todas as alterações notáveis do **Oficina** serão documentadas neste arquivo.

Política de versões:
- Releases **estáveis** usam tags `vX.Y.Z` (com a tag `stable` apontando sempre para a versão estável mais recente).
- Versões de teste futuras usarão branch/tags `beta` (`vX.Y.Z-beta.N`) para manter o histórico de releases limpo.

---

## [1.0.2] — Stable (2026-12-26)

### Suporte a firmwares PS5 14.x.x (até 14.42)
- Recompilado com o **`ps5-payload-dev/sdk`** atualizado (`dfcd88c`, acima da `v0.50`), adicionando offsets de kernel para **`14.23`**, **`14.40`** e **`14.42`** (mantendo suporte completo a **`14.00 / 14.10 / 14.20 / 14.22`**, **`13.60`** e versões anteriores).
- Inclui correções de segurança e estabilidade do runtime (`crt/kernel_procio.c` — proteção contra overflow em `kernel_proc_copyin/out` — e `crt/rtld.c` — limpeza correta ao descarregar bibliotecas).

---

## [1.0.1] — Stable (2026-12-21)

### Notificações de saves mais claras (nos 8 idiomas)
- **Ao abrir um jogo:** `Oficina • Save protegido` → `<Nome do jogo> (salva ao fechar)` (continua respeitando o *Modo discreto* em *Ajustes*).
- **Ao concluir o backup:** exibe o **nome real do jogo** atualizado em vez de apenas o contador genérico:
  - 1 jogo alterado: `Oficina • Save atualizado` → `ASTRO BOT`
  - Vários jogos alterados: `Oficina • Saves atualizados` → `ASTRO BOT +2 jogos`
- O resumo detalhado (`Salvos / Iguais / Falhas`) continua visível na aba **Saves** do painel.

---

## [1.0.0] — Stable (2026-12-21)

Primeira versão estável consolidada do **Oficina** — central tudo-em-um para PlayStation 5 desbloqueado (porta `8136`, atalho nativo `OFIC00001`).

### Downloads rápidos e seguros
- Motor de downloads em `libSceHttp` (HTTP/1.1 keep-alive) com **até 64 conexões** e **121 certificados raiz Mozilla** embutidos.
- Escrita sequencial em janela deslizante de **2 MB**, segura para **SSD interno (`/data`)** e **SSD/HD externo USB/exFAT (`/mnt/usb*`)**.
- Limite automático de estabilidade para CDN do **TorBox** (16 conexões) e recuperação automática quando uma única conexão cai (sem abortar o download inteiro).
- Captura automática de links diretos em páginas HTML de hoster: abre a página na TV, captura ao clicar em *Download* e retorna ao painel.
- Pausa/retomada (`OFICWIN1`), fila com ações em lote (**Pausar todos**, **Retomar pausados**, **Limpar concluídos**), opção **Apagar arquivo** (que remove o arquivo físico do disco mesmo após concluído) e **Histórico recente** com botão para limpar.
- Downloads concluídos cujo arquivo já foi apagado saem automaticamente da fila ativa (permanecem no histórico).
- Preservação correta de caracteres especiais (ex.: `+`) no nome dos arquivos.

### Debrid opcional (opt-in)
- Suporte opcional a **Real-Debrid**, **TorBox**, **AllDebrid** e **Premiumize** — só é usado quando configurado e marcado na hora do download.
- **Login oficial via QR Code** no celular para **TorBox** (Device Code), **Real-Debrid** e **AllDebrid** (PIN).
- Modo **TorBox**: opção *Só se estiver em cache*, acompanhamento em nuvem em segundo plano (*TorBox watch*), e fallback rápido **Baixar sem Debrid**.
- Exibição clara do status (**Conectado / Reconectar / Desconectar**) em *Ajustes* e indicação do provedor ativo na aba *Downloads*.
- Chaves armazenadas apenas localmente em `/data/oficina/debrid.json` (nunca exibidas de volta nem gravadas nos logs).

### Instalador de FPKG
- Instalação integrada via `libSceAppInstUtil` a partir da aba **Downloads** ou **Arquivos** (fila sequencial, 1 por vez).
- Opção **Instalar PKG ao concluir** e opção **Apagar `.pkg` após instalar** (por padrão mantém o arquivo).
- Acompanhamento real de status do sistema (`preparing`, `copying`, `installing`, `playable`, `completed`), progresso por bytes/porcentagem local, detecção de aplicativo já instalado e botão **Cancelar**.

### Backup e restauração de saves (PS4 & PS5)
- Backup incremental com marcador **`OficinaSaves.id`** em novos discos, mantendo reconhecimento automático do marcador legado **`PS5SavesBackup.id`** e assinatura de imagem **`PS5IMG2`**.
- **Agrupamento por jogo** com cards expansíveis, ordenados do mais recente ao mais antigo, exibindo **data e hora reais** e **cache de nomes de jogos** (`.game_name`).
- Proteção contra corrupção quando um jogo está aberto ou suspenso (adiamento automático), snapshots diários (0–10), histórico de versões, restauração com cópia *undo* e exportação direta em **`.zip`**.
- Opção para priorizar o backup de saves quando Downloads e Saves compartilham o mesmo USB.

### Discos inteligentes & Gerenciador de Arquivos
- Marcadores persistentes **`OficinaDownloads.id`** e **`OficinaSaves.id`** (com reconhecimento automático de `PS5SavesBackup.id`) — evitam troca de disco ao reiniciar mesmo se `/mnt/usb0` e `/mnt/usb1` inverterem, com avisos claros em caso de desconexão ou troca de porta.
- Atalho **Usar p/ Downloads** disponível em todos os discos > 1 GB (incluindo SSD interno `/data`).
- Aba **Arquivos** com breadcrumbs clicáveis, filtro instantâneo, chip **Só `.pkg`**, badges (`DIR`/`PKG`/`TMP`/`ARQ`) e instalação/exclusão segura mesmo com aspas ou caracteres especiais no nome.

### Interface, Idiomas e Notificações
- Visual moderno estilo aplicação nativa de PS5 (100% ES5, leve e offline), responsivo para **TV e celular**.
- Atalho nativo na aba **Mídia (`OFIC00001`)** com logo próprio da **caixa de ferramentas** (`256×256` RGBA + ícone compacto `80×80` para catálogo).
- **Modais estilo PS5** em toda a aplicação (zero `alert`/`confirm`/`prompt` nativos do navegador), incluindo correção do `.hide { display: none !important; }` para garantir que o modal só abra quando acionado.
- **QR Code SVG offline** para abrir o painel no celular.
- **8 idiomas completos** (`pt-BR`, `en`, `es`, `fr`, `de`, `it`, `ja`, `zh-CN`) com seletor de globo no topo da tela, aplicados no painel web, atalho em Mídia e notificações do PS5.
- **Ajustes sincronizados** automaticamente com a aba *Downloads* (pasta padrão, conexões interno/USB, TLS), além de botões `‹` / `›` clicáveis para alternar abas.
- **Permanência na aba atual** ao recarregar (`△`).
- **Logs filtráveis** (`Todos`, `Erros`, `Downloads`, `Saves`, `PKG`) com cópia e download em `.txt`.
- **Notificações sem duplicidade:** quando um `.pkg` é baixado com *Instalar ao concluir*, evita o par redundante *Download concluído* + *PKG instalado!*, além de deduplicação interna de 6 segundos para notificações idênticas.
