Atualização estável **Oficina v1.0.2** (`stable`) — suporte atualizado aos firmwares **PS5 14.x.x (até 14.42)**, mantendo compatibilidade total com **13.60** e anteriores.

## Novidades da v1.0.2

- **SDK atualizado (`ps5-payload-dev/sdk` @ `dfcd88c`):** adiciona offsets de kernel para **`14.23`**, **`14.40`** e **`14.42`** (além de `14.00`, `14.10`, `14.20`, `14.22`, `13.60` e anteriores).
- **Correções de estabilidade no runtime:**
  - Proteção contra buffer overflow em `kernel_proc_copyin` / `kernel_proc_copyout` (usado na captura de links).
  - Correção em `rtld.c` ao fechar/descarregar bibliotecas dinâmicas.
- **Compatibilidade mantida:** o mesmo binário funciona tanto na `13.60` quanto nas versões `14.x.x` suportadas pelo SDK.

> **Observação:** para instalação de FPKG em consoles `14.x.x`, o jailbreak/`kstuff` daquela versão de firmware também precisa ser compatível.

Veja o histórico completo em [CHANGELOG.md](CHANGELOG.md).
