Correção rápida **Oficina v1.0.12**: o botão **`Apagar arquivo`** em downloads concluídos agora realmente remove o arquivo do disco (antes mantinha o arquivo por uma trava interna em `dl_delete`).

## O que foi corrigido

- **`dl_delete(id, true)` ([dl_engine.c](src/dl_engine.c)):** removido `if (it->state != DL_STATE_DONE)` antes do `unlink(path)` — agora clicar em **`Apagar arquivo`** (após confirmar) apaga de fato o arquivo concluído no SSD/USB, enquanto **`Remover`** continua apenas tirando o card da lista (`delete_file=false`).

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.12.elf` manualmente.
