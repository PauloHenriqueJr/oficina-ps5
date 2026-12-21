Atualização **Oficina v1.0.1** com tradução completa em 8 idiomas, seletor moderno de idioma na tela principal, navegação aprimorada na aba Arquivos, diagnóstico detalhado do instalador de FPKG e logo compacta para o catálogo do Payload Manager NG.

## Como atualizar

1. Atualize diretamente pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.1.elf` manualmente.
2. Caso tenha algum gerenciador antigo de saves ou downloads ativo, mantenha-o parado para não disputar o mesmo SSD externo.
3. Abra o painel pela aba **Mídia** (`Oficina`, `OFIC00001`) ou pelo QR Code em `http://<IP-do-PS5>:8136/`.

## Novidades da v1.0.1

### Idiomas (Web, aba Mídia e notificações do PS5)
- **Seletor moderno com ícone de globo na tela principal:** botão no cabeçalho com código do idioma (`PT-BR`, `EN`, `ES`, `FR`, `DE`, `IT`, `JA`, `ZH`) e menu suspenso em vidro escuro com os 8 idiomas por nome nativo, sem precisar abrir **Ajustes**.
- **Sincronização automática em tempo real:** ao trocar o idioma no celular, no PC ou na TV, o ajuste é salvo no console e aplicado imediatamente ao painel web, ao painel na aba **Mídia** e a todas as notificações nativas do PS5 (`sceNotificationSend`).
- **Tradução ampliada nos 8 idiomas (`pt-BR`, `en`, `es`, `fr`, `de`, `it`, `ja`, `zh-CN`):** abas, subtítulo, KPIs, ações rápidas, botões, filtros, placeholders e notificações (`Oficina ativo`, `Baixando`, `Download concluído`, `Erro no download`, `Clique em Download`, `Link capturado!`, `Instalando PKG`, `PKG instalado!`, `Erro ao instalar PKG`, `Backup adiado`, `Backup de saves concluído`, `Save restaurado!`).
- **Atalho em Mídia (`OFIC00001`):** `param.json` atualizado com `localizedParameters` para todos os 8 locales.

### Navegação de arquivos e instalação de FPKG
- **Breadcrumbs clicáveis na aba Arquivos:** navegue entre níveis de pasta (`/` › `mnt` › `usb1` › `homebrew`) com 1 clique, sem precisar digitar o caminho no DualSense.
- **Filtro rápido + chip `Só .pkg`:** filtra itens na hora, ordena pastas e `.pkg` no topo, exibe contagem (`pastas • PKGs • outros`) e adiciona cards com badges visuais (`DIR`, `PKG`, `TMP`, `ARQ`).
- **Checkbox `Apagar .pkg após instalar`** (desmarcado por padrão) e correção de cliques para nomes de arquivos com aspas ou caracteres especiais.
- **Diagnóstico e controle do instalador de FPKG:**
  - Registro detalhado do retorno real do `libSceAppInstUtil` na aba **Logs → PKG** (`st`, `src`, `got/total`, `local_percent`, `promote`, `copy_only`, `err=0x...`).
  - Reconhecimento dos status `"playable"` e `"completed"` e uso de `local_percent` durante cópias locais.
  - Detecção de app já instalado (`/user/app/<TITLE_ID>` + `sceAppInstUtilAppExists`) com aviso claro na interface.
  - Botão **Cancelar** (`POST /api/pkg/cancel`) para interromper o monitoramento caso algum `.pkg` trave em `0%`.

### Visual, catálogo e compatibilidade
- **Logo oficial da caixa de ferramentas:** ícone nativo `256×256` RGBA preservado para a aba **Mídia** (`OFIC00001`) e notificações do PS5, além de versão compacta `80×80` RGBA (`< 10 KB`) em `payload_icons.json` para carregamento confiável no Payload Manager NG.
- **Compatibilidade total do selo de backup (`PS5IMG2\n`):** corrigido layout de `.image_stamp` para 56 bytes (7 campos: `size`, `mtime`, `mtime_ns`, `ctime`, `ctime_ns`, `inode`, `device`), reconhecendo backups existentes no SSD externo sem recopiar arquivos nem gerar loop.
- **Padronização interna:** removidos rótulos antigos residuais (`OFICWIN1` e `.oficpart`) — zero referências a ferramentas anteriores no código, interface ou binário.

## Observações

- O suporte opcional ao Google Drive permanece planejado para a `v1.1.0`.
- Use o painel apenas em rede local confiável (não exige senha).
- As chaves de Debrid permanecem em `/data/oficina/debrid.json` e nunca são exibidas de volta nem gravadas nos logs.
