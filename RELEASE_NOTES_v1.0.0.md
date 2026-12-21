Versão estável consolidada **Oficina v1.0.0** (`stable`) — central tudo-em-um para PlayStation 5 desbloqueado (porta `8136`, atalho nativo `OFIC00001`).

> Esta release consolida todas as melhorias e correções validadas durante os testes iniciais em uma única versão estável limpa.

## Como instalar / atualizar

1. Baixe `Oficina_v1.0.0.elf` abaixo (ou atualize pelo **Payload Manager NG** usando a fonte **Oficina Official**).
2. Abra o painel pela aba **Mídia** (`Oficina`, `OFIC00001`) ou escaneie o QR Code para acessar `http://<IP-do-PS5>:8136/` no celular.
3. Na aba **Início**, vincule seu disco de **Downloads** (`OficinaDownloads.id`) e/ou **Saves** (`OficinaSaves.id`; também reconhece `PS5SavesBackup.id` existente).

## O que vem na v1.0.0 (Stable)

### Downloads rápidos e estáveis
- Até **64 conexões keep-alive** (`libSceHttp` + 121 certificados raiz Mozilla) com escrita sequencial em janela deslizante de **2 MB**, segura para SSD interno (`/data`) e externo USB/exFAT (`/mnt/usb*`).
- Estabilidade dedicada para CDN do **TorBox** (limite automático de 16 conexões + tolerância a falha individual de conexão).
- Captura automática de links diretos a partir de páginas HTML de hoster (abre na TV, captura ao clicar em *Download* e retorna ao painel).
- Pausa/retomada (`OFICWIN1`), fila com ações em lote (**Pausar todos**, **Retomar pausados**, **Limpar concluídos**), exclusão real do arquivo em disco (**Apagar arquivo**) e histórico recente limpável.
- Downloads concluídos cujo arquivo já foi apagado saem automaticamente da fila ativa.

### Debrid opcional (opt-in)
- Suporte opcional a **Real-Debrid**, **TorBox**, **AllDebrid** e **Premiumize** — nunca interfere se não estiver configurado ou marcado.
- **Login oficial via QR Code** no celular para **TorBox**, **Real-Debrid** e **AllDebrid**.
- **TorBox**: opção *Só se estiver em cache*, acompanhamento em nuvem em segundo plano e fallback **Baixar sem Debrid**.
- Status claro (**Conectado / Reconectar / Desconectar**) em *Ajustes* e indicação do provedor ativo em *Downloads*.

### Instalador de FPKG
- Instalação integrada via `libSceAppInstUtil` direto de **Downloads** ou **Arquivos**, com **Instalar ao concluir** e opção **Apagar `.pkg` após instalar**.
- Status real do PS5 (`preparing`, `copying`, `installing`, `playable`, `completed`), progresso por bytes/porcentagem local, detecção de app já instalado e botão **Cancelar**.

### Backup e restauração de saves (PS4 & PS5)
- Backup incremental usando `OficinaSaves.id` em novos discos, com reconhecimento automático de `PS5SavesBackup.id` existente e assinatura `PS5IMG2`.
- **Agrupado por jogo**, ordenado do mais recente ao mais antigo, com **data/hora reais** e cache de nomes (`.game_name`).
- Proteção contra jogo aberto/suspenso, snapshots diários (0–10), histórico, restauração com *undo* e exportação em **`.zip`**.

### Gerenciador de Arquivos & Discos
- Marcadores persistentes para nunca trocar SSD externo ao reiniciar, com avisos de troca/ausência de disco.
- Aba **Arquivos** com breadcrumbs clicáveis, filtro instantâneo, chip **Só `.pkg`**, badges (`DIR`/`PKG`/`TMP`/`ARQ`) e suporte seguro a nomes com caracteres especiais.

### Interface, 8 Idiomas e Notificações
- Visual moderno estilo PS5 (100% ES5, offline), logo própria da caixa de ferramentas (`OFIC00001`), QR Code SVG offline e **modais estilo PS5** (sem `alert`/`confirm`/`prompt` nativos).
- **Correções incluídas nesta build:** modal vazio oculto corretamente na abertura (`.hide !important`) e fim das **notificações duplicadas ao concluir** (deduplicação de 6 s em `ps5_notify` + quando *Instalar ao concluir* está ativo, evita emitir *Download concluído* junto de *PKG instalado!*).
- **8 idiomas completos** (`pt-BR`, `en`, `es`, `fr`, `de`, `it`, `ja`, `zh-CN`) com seletor de globo no topo da tela.
- Ajustes sincronizados automaticamente com a aba *Downloads*, permanência na aba ao recarregar (`△`), modo discreto e logs filtráveis.

Veja todos os detalhes técnicos em [CHANGELOG.md](CHANGELOG.md).

## Observações
- Use apenas em rede local confiável (o painel não exige senha).
- Chaves de Debrid ficam em `/data/oficina/debrid.json` e nunca são expostas na interface ou logs.
