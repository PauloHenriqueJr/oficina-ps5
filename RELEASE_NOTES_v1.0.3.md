Atualização **Oficina v1.0.3** com sincronização automática dos padrões de Ajustes na aba Downloads, alertas inteligentes caso a porta USB mude ao reiniciar e ajustes na navegação por abas.

## Como atualizar

1. Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.3.elf` manualmente.
2. Caso o Payload Manager ainda exiba a versão anterior, aguarde ~5 minutos (cache do GitHub) ou limpe o cache/recarregue a fonte.

## Novidades da v1.0.3

### Padrões de Ajustes sincronizados automaticamente em Downloads
- **Conexões, pasta e SSL sempre refletem os Ajustes:** ao abrir o painel, salvar **Ajustes**, clicar em **`Usar p/ Downloads`** ou trocar o destino pelos chips, a aba **Downloads** já preenche automaticamente o número real de conexões (`default_conns_internal` / `default_conns_usb`), a pasta padrão e a opção SSL.
- **Indicação clara do padrão ativo:** o campo **Conexões** agora exibe `(padrão: N)` conforme o disco selecionado (interno ou USB/SSD externo).

### Alerta de troca de porta USB / SSD ausente ao reiniciar
- **Aviso visual nas abas Início e Downloads (`dl_disk_warning`):**
  - Se o SSD vinculado (`OficinaDownloads.id`) **mudar de porta USB** (ex.: `/mnt/usb1` → `/mnt/usb0`), o Oficina corrige automaticamente e mostra um aviso azul informando o novo caminho.
  - Se o SSD vinculado **não estiver conectado** ou se uma pasta USB configurada sem marcador **não existir / tiver menos de 1 GB livre**, exibe um banner âmbar com atalho rápido **`Escolher armazenamento`** para evitar baixar no disco errado em silêncio.

### Navegação nas abas
- **Setas clicáveis `‹` / `›` na barra de abas:** substituem os selos `L1` / `R1` (pois o navegador WebKit interno do PS5 bloqueia `L1`/`R1` no shell e não encaminha para a página).
- Mantém atalhos de teclado (`PageUp` / `PageDown` ou `[` / `]`) e `Gamepad API` para quem abre o painel em PC/celular com controle conectado.

## Observações

- Mantém todas as melhorias da `v1.0.2` (botão `Usar p/ Downloads` em todos os armazenamentos > 1 GB, Ajustes estilo nativo PS5 com toggles deslizantes e selects limpos, 8 idiomas com botão de globo no topo, breadcrumbs e `Só .pkg` na aba Arquivos, diagnóstico/cancelamento FPKG e logo compacta `< 10 KB`).
