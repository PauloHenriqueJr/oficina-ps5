Atualização **Oficina v1.0.2** com seleção de destino de downloads em todos os armazenamentos (interno e externo) e tela de **Ajustes** redesenhada no padrão visual nativo do PS5.

## Como atualizar

1. Atualize diretamente pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.2.elf` manualmente.
2. Abra o painel pela aba **Mídia** (`Oficina`, `OFIC00001`) ou pelo QR Code em `http://<IP-do-PS5>:8136/`.

## Novidades da v1.0.2

### Armazenamentos na aba Início
- **Botão `Usar p/ Downloads` em todos os armazenamentos (> 1 GB):** agora aparece tanto no **SSD interno (`/data`)** quanto nos **SSDs/USBs externos (`/mnt/usb*`)**.
- **Indicação visual de destino ativo:** o disco selecionado para Downloads exibe o botão destacado `Ativo p/ Downloads` (azul) e badge `DL`; o disco de Saves exibe `Ativo p/ Saves` (verde) e badge `SAVES`.
- **Troca limpa no backend (`/api/settings`):** ao escolher `/data/downloads` pelo card interno, o vínculo de USB anterior (`dl_usb_id`) é limpo automaticamente (`clear_dl_usb`).
- **Clareza para discos pequenos/interno:** no SSD interno aparece `Saves: somente USB` e em pendrives menores de 1 GB aparece `Espaço pequeno (< 1 GB)`.

### Tela de Ajustes estilo nativo do PS5
- **Removido o seletor duplicado de idioma de Ajustes:** o idioma fica concentrado no ícone moderno de **globo** no cabeçalho da tela principal (valendo para painel web, aba Mídia e notificações do PS5).
- **Switches/toggles deslizantes nativos:** todos os checkboxes de Ajustes agora são interruptores arredondados estilo PS5, organizados em listas limpas com título e descrição curta de cada opção.
- **Selects e campos numéricos polidos:** removidas as setinhas cinzas nativas do navegador (substituídas por chevron SVG minimalista azul-gelo) e os botões giratórios cinzas dos campos numéricos.
- **Layout organizado em 3 blocos:** `Downloads & Sistema`, `Backup de Saves` e `Chaves Debrid (opcionais)`, com divisores sutis e botões de ação alinhados.

### Navegação com DualSense (100% no navegador, sem interceptar o controle do sistema)
- **Abas com `L1` / `R1`** (e `PageUp` / `PageDown` ou `[` / `]` no teclado): alterna entre Início, Downloads, Saves, Arquivos, Logs e Ajustes com foco automático no botão da aba.
- **Rolagem rápida com `L2` / `R2`:** sobe ou desce listas longas (Saves, Arquivos, Logs e Ajustes) sem esforço.
- **Segurança:** usa exclusivamente a API padrão do navegador (`Gamepad API` + `keydown`) — não usa `libScePad` e não interfere no controle do PS5 fora do painel.

## Observações

- Mantém todas as melhorias da `v1.0.1` (8 idiomas completos, breadcrumbs e filtro `Só .pkg` na aba Arquivos, diagnóstico detalhado/botão Cancelar no FPKG e logo compacta `< 10 KB` no catálogo).
- O suporte opcional ao Google Drive permanece planejado para a `v1.1.0`.
- Use o painel apenas em rede local confiável (não exige senha).
