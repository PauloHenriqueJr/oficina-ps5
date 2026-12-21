Correção rápida **Oficina v1.0.6** para abrir imediatamente todos os **QR Codes de Debrid** (`QR Real-Debrid`, `QR AllDebrid` e `QR Celular TorBox / Premiumize`).

## O que foi corrigido

- **Renderização do QR Code Debrid (`QREnc.encode`):** corrigida chamada que impedia a abertura dos QR Codes de Real-Debrid, AllDebrid e TorBox/Premiumize.
- **URL compatível para Real-Debrid:** como `direct_verification_url` do Real-Debrid ultrapassa 78 caracteres (limite do QR compacto v4), agora usa `https://real-debrid.com/device` no QR Code e exibe o código de 8 letras em destaque para confirmar em segundos no celular.
- **AllDebrid (`https://alldebrid.com/pin/?pin=...`) e TorBox/Premiumize (`http://<IP>:8136/#debrid`):** ambos cabem com folga no QR offline e abrem instantaneamente.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.6.elf` manualmente.
