Correção **Oficina v1.0.11** eliminando o travamento e timeout (`0x8041013d`) em downloads acelerados pelo **TorBox CDN**!

## O que foi corrigido

- **Auto-ajuste inteligente para CDN do TorBox (`tb-cdn.cx`):**
  - O TorBox acelerou o download para **~40 MB/s (633 MB em 16 s)**, mas derrubou parte das conexões quando havia **64 streams simultâneos**.
  - Agora, ao detectar `tb-cdn.cx` / `torbox.app`, o Oficina ajusta automaticamente para **16 conexões keep-alive** — mantendo velocidade máxima sem desconexões nem congelamento.
- **Tolerância a falha de conexão individual na janela deslizante:**
  - Antes, se 1 única conexão atingisse o limite de falhas (`MAX_CHUNK_FAILS`), o download inteiro era cancelado.
  - Agora, enquanto houver outras conexões saudáveis ativas, apenas a conexão problemática é encerrada e o bloco é retomado por outra conexão viva.
- **Preservação de `+` no nome do arquivo:** corrigido `url_decode` para não trocar `+` literal por espaço (`4.xx+.pkg` permanece `4.xx+.pkg`).

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.11.elf` manualmente.
