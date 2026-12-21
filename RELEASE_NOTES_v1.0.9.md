Correção **Oficina v1.0.9** no fluxo de **download via TorBox Debrid** (eliminando o erro `HTTP 500` imediato em `requestdl`).

## O que foi corrigido

- **TorBox `webdl` com polling e `requestdl` opcional de `file_id`:**
  - Antes, o Oficina chamava `requestdl?web_id=...&file_id=0` no mesmo milissegundo após `createwebdownload`, o que fazia o TorBox devolver **`HTTP 500`** enquanto preparava o link na nuvem.
  - Agora tenta primeiro `requestdl` sem `file_id` (para links já em cache) e, se ainda não estiver pronto, consulta `/v1/api/webdl/mylist?id=<wid>` por até ~15s aguardando `download_finished` / `cached` antes de pedir o link final (com fallback `file_id=0`).
- **Mensagens claras + log detalhado (sem expor API key):**
  - Se o TorBox ainda estiver baixando o arquivo na nuvem deles, exibe mensagem clara avisando o estado (`downloading`, `preparando`, etc.).
  - Registra nos Logs (`debrid`) cada etapa (`create`, `mylist`, `requestdl`), o status HTTP e o `detail` retornado pelo provedor.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.9.elf` manualmente.
