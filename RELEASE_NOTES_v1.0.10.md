Atualização **Oficina v1.0.10** com **TorBox `Só em cache` + acompanhamento automático na nuvem**, **barra de ações rápidas na aba Downloads** e correção do log de auto-instalação de FPKG.

## Novidades da v1.0.10

### TorBox mais inteligente (sem desperdiçar slots!)
- **Checkbox `Só se estiver em cache (TorBox)`:** envia `add_only_if_cached=true` — se o arquivo não estiver em cache na nuvem do TorBox, nenhum slot ativo é ocupado e o Oficina avisa na hora com o botão **`Baixar sem Debrid`**.
- **Acompanhamento automático na fila (`torbox_watch_thread`):** quando o TorBox precisa baixar o arquivo na nuvem dele primeiro, o Oficina exibe o card **`Preparando na nuvem do TorBox`** com progresso/estado e botão **Cancelar**, e **inicia o download no PS5 sozinho** assim que terminar (mesmo se você fechar o celular ou estiver jogando!).

### Aba Downloads mais prática e intuitiva
- **Ações em lote acima da fila:** resumo (`ativos • pausados • concluídos • erros`) + botões **`Pausar todos`**, **`Retomar pausados`** e **`Limpar concluídos (N)`**.
- **Botões claros nos concluídos:** **`Instalar PKG`** aparece somente enquanto o arquivo `.pkg` existe no disco; quando já foi apagado automaticamente após instalar, exibe o badge **`Instalado e apagado`** (além de botões separados **`Remover`** e **`Apagar arquivo`**).
- **Botão `Limpar`** no campo de URL e tecla **Enter** para adicionar direto à fila.
- **Histórico recente:** agora exibe data/hora e botão **`Limpar histórico`** (`POST /api/history/clear`).
- **Correção de log:** corrigido falso aviso `auto-enqueue failed` após enfileirar FPKG com sucesso (`pkg_enqueue() >= 0`).

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.10.elf` manualmente.
