Atualização **Oficina v1.0.7** com **login oficial por QR Code para o TorBox** (além de Real-Debrid e AllDebrid) — direto na página oficial do provedor, sem abrir o painel de Ajustes no celular nem copiar/colar chave!

## Novidades da v1.0.7

- **QR Code oficial do TorBox (Device Code Flow):**
  - Usa `GET https://api.torbox.app/v1/api/user/auth/device/start?app=Oficina` e `POST /v1/api/user/auth/device/token`.
  - O QR Code leva direto para `https://torbox.app/oauth/device?app=Oficina&code=<PIN>` (57 caracteres, código já preenchido!).
  - Você só escaneia, aprova no celular e o **Oficina** salva a chave automaticamente no PS5 (polling a cada 5s).
- **Três logins diretos por QR Code lado a lado:** **`QR TorBox`**, **`QR Real-Debrid`** e **`QR AllDebrid`** — removido o botão intermediário que apenas abria a tela `#debrid` no celular.
- **Premiumize:** permanece disponível no campo de chave manual com link direto (`Pegar chave ↗`) para `premiumize.me/account`.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.7.elf` manualmente.
