Correção urgente **Oficina v1.0.15**: corrige o retângulo/modal vazio que aparecia aberto no meio da tela ao iniciar (bloqueando cliques).

## O que foi corrigido

- **`.hide { display: none !important; }`:** a regra `.modal-bg { display: flex; }` (adicionada na `v1.0.13`) vinha depois de `.hide` no CSS e sobrescrevia `display: none`, deixando o modal vazio visível logo ao abrir. Agora o modal só aparece quando uma confirmação ou caixa de cópia é acionada.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.15.elf` manualmente.
