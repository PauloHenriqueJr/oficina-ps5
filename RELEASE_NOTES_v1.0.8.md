Atualização **Oficina v1.0.8** deixando o estado de **Debrid conectado** muito mais claro e mantendo a aba aberta ao recarregar a página (`△` no navegador do PS5).

## Novidades da v1.0.8

- **Estado Debrid conectado cristalino (`Ajustes → Chaves Debrid`):**
  - Exibe **`✓ Conectado`** em verde, altera o placeholder para **`Conectado! Não precisa preencher`**, destaca o botão como **`Reconectar TorBox` / `Reconectar Real-Debrid` / `Reconectar AllDebrid`** e adiciona o link **`Desconectar`** caso queira remover a chave.
- **Indicação do provedor ativo na aba Downloads:**
  - O checkbox agora mostra **`Usar Debrid (TorBox conectado)`** (ou informa quando nenhum provedor está conectado), evitando dúvida antes de iniciar o download.
- **Manter a mesma aba ao recarregar (`△` no PS5):**
  - A aba aberta é salva em `hash` e `sessionStorage` — apertar Triângulo para atualizar mantém você exatamente em **Downloads**, **Saves**, **Arquivos**, **Logs** ou **Ajustes** sem voltar para **Início**.

## Como atualizar

Atualize pelo **Payload Manager NG** na fonte **Oficina Official** (`https://raw.githubusercontent.com/PauloHenriqueJr/oficina-ps5/main/payloads.json`), ou execute `Oficina_v1.0.8.elf` manualmente.
