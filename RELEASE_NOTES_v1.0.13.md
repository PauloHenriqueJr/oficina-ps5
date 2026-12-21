Atualização **Oficina v1.0.13** substituindo **todos** os popups nativos do navegador (`confirm` / `prompt`) por **modais modernos estilo PS5** em toda a aplicação!

## O que foi melhorado

- **Zero popups nativos feios (`confirm` / `prompt` / `alert`):**
  - Novo **modal de confirmação (`uiConfirm`)** em vidro escuro com borda colorida por gravidade (`danger` vermelho para apagar/desconectar/encerrar, `warn` âmbar para restaurar save/limpar histórico), foco inicial no botão seguro **`Cancelar`** e suporte à tecla **`Esc`** ou clique fora.
  - Novo **modal de cópia (`uiCopyDialog`)** com botão **`Copiar`** para **Link do Oficina** e **Logs**.
  - Aplicado em todas as ações: **Apagar arquivo**, **Limpar histórico**, **Restaurar save**, **Apagar arquivo em Arquivos**, **Desconectar Debrid**, **Encerrar Oficina**, **Copiar link** e **Copiar logs**.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.13.elf` manualmente.
