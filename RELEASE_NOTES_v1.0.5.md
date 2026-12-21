Atualização **Oficina v1.0.5** com login **Debrid via QR Code no celular** — sem precisar digitar chave API no controle do PS5!

## Como atualizar

1. Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.5.elf` manualmente.

## Novidades da v1.0.5

### Conectar Debrid por QR Code (sem digitar no DualSense)
- **Login automático por QR Code para Real-Debrid e AllDebrid:**
  - `QR Real-Debrid` usa o fluxo oficial OAuth2 Device Code (`/oauth/v2/device/code` → `/credentials` → `/token`) e salva o token automaticamente assim que você aprova no celular.
  - `QR AllDebrid` usa o fluxo oficial de PIN (`/v4/pin/get` → `/v4/pin/check`) e salva a chave automaticamente assim que você confirma no celular.
  - Botão **Cancelar** e polling automático com aviso de confirmação em tempo real.
- **QR Code direto para TorBox e Premiumize (`#debrid`):**
  - `QR Celular (TorBox / Premiumize)` gera um QR Code offline apontando para `http://<IP-do-PS5>:8136/#debrid`.
  - No celular, a tela já abre direto na seção **Chaves Debrid**, com links **`Pegar chave ↗`** para TorBox (`torbox.app/settings`) e Premiumize (`premiumize.me/account`) para copiar e colar em segundos.
- **Segurança:** as chaves ficam salvas apenas em `/data/oficina/debrid.json` e nunca são exibidas de volta nem registradas em logs.

## Observações

- Mantém todas as melhorias da `v1.0.4` (saves agrupados por jogo com data/hora e cache `.game_name`, padrões sincronizados em Downloads, aviso de troca/ausência de porta USB, Ajustes estilo nativo PS5, 8 idiomas com botão de globo no topo, aba Arquivos com breadcrumbs e `Só .pkg`, diagnóstico/cancelamento FPKG e logo compacta `< 10 KB`).
