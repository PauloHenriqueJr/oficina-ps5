Atualização **Oficina v1.0.4** com a aba **Saves** agrupada por jogo, data e hora reais de cada backup e cache automático do nome dos jogos.

## Como atualizar

1. Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.4.elf` manualmente.

## Novidades da v1.0.4

### Aba Saves mais limpa, organizada e com data/hora
- **Agrupamento por jogo:** em vez de repetir dezenas de cards soltos para cada slot do mesmo jogo (`AUTOSAVE0`, `AUTOSAVE1`, `QUICKSAVE0`...), agora cada jogo aparece em **1 card único expansível** (`Ver saves (N)`), ordenado do backup mais recente para o mais antigo.
- **Data e hora reais (`dd/mm/aaaa hh:mm`):** exibidas tanto no resumo de cada jogo (**Último backup**) quanto dentro de cada slot de save (lidas de `.image_stamp` e arquivos do backup).
- **Resolução ampliada + cache de nome dos jogos (`.game_name`):** busca metadados em `/user/appmeta/`, `/system_data/priv/appmeta/` e `/user/app/<ID>/sce_sys/` (`param.json` e `param.sfo`) e salva o nome no próprio backup — mantendo o título real mesmo se o jogo for desinstalado depois. Jogos sem metadado no console aparecem com a tag discreta `Não instalado / sem nome`.
- **Busca instantânea inteligente:** digitar o nome do jogo, código (`PPSA...` / `CUSA...`) ou nome do slot expande automaticamente os resultados correspondentes.

## Observações

- Mantém todas as melhorias da `v1.0.3` (padrões de Ajustes sincronizados automaticamente em Downloads, aviso de troca/ausência de porta USB, Ajustes estilo nativo PS5 com toggles deslizantes e selects limpos, 8 idiomas com botão de globo no topo, aba Arquivos com breadcrumbs e `Só .pkg`, diagnóstico/cancelamento FPKG e logo compacta `< 10 KB`).
