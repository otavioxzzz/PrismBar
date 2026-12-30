# ADR 0001 — Aplicativo único com Core em processo e IPC em memória

- **Status:** aceito
- **Data:** 2026-12-30
- **Contexto do projeto:** bootstrap do PrismBar

## Contexto

O PrismBar precisa personalizar a barra de tarefas do Windows com um motor nativo em C++20 capaz de lidar com DWM/User32 e, no futuro, com XAML Diagnostics no Explorer. Ao mesmo tempo, a experiência do usuário deve ser a de um único aplicativo moderno WinUI 3 / .NET 8 residente na bandeja, com janela de configurações integrada.

A estrutura legada baseada em um `Launcher` separado e configuração em `.ini` cria problemas:

- dois executáveis e dois ciclos de vida para coordenar;
- estado não tipado e sujeito a divergência entre UI e motor;
- polling de arquivo ou sincronização frágil;
- dificuldade de garantir restauração da taskbar em todos os caminhos de saída;
- superfície de ataque maior (mais processos, IPC genérico, elevação desnecessária).

## Decisão

1. **Um único executável de UI:** `PrismBar.exe` (projeto `PrismBar.App`, WinUI 3 / .NET 8) hospeda bandeja e configurações.
2. **Core nativo em processo:** `PrismBar.Core.dll` (C++20) é carregado pelo App e exposto por uma C ABI mínima.
3. **IPC em memória:** a comunicação usa envelopes JSON tipados (`prismbar.ipc/1`) despachados sincronamente por um `InMemoryIpcBus`; não há arquivos de troca, sockets, pipes ou polling.
4. **Configuração tipada:** `settings.json` é o único estado persistido, validado contra JSON Schema dos dois lados e gravado atomicamente apenas pelo Core após aplicação bem-sucedida.
5. **Estratégias:** modos são implementados como `ITaskbarMode` e registrados em `TaskbarModeRegistry`; o Engine não conhece IDs concretos.
6. **Restauração transacional:** o Engine restaura antes de aplicar, faz rollback em falha e restaura no shutdown/destruição; o App reforça o restore em `ProcessExit` e `UnhandledException`.

## Consequências

**Positivas**

- Um único processo para instalar, iniciar e encerrar; sem broker residente.
- Sem elevação e sem polling; menor superfície de ataque.
- Contratos tipados e testáveis de forma isolada com fakes.
- A C ABI estreita permite evoluir o Core ou movê-lo para outro processo no futuro sem reescrever a UI.
- O ciclo de vida do Core está atrelado ao do App, simplificando a garantia de restauração.

**Negativas / riscos**

- Uma falha nativa não tratada no Core pode derrubar o App; mitigado por C ABI com try/catch, RAII/WIL, testes e separação de responsabilidades.
- O IPC é síncrono na thread chamadora; operações potencialmente demoradas (ex.: injeção TAP no futuro) deverão ter timeout e não podem bloquear a UI thread. O `MainViewModel` já executa chamadas nativas em `Task.Run`.
- O Core não pode usar a UI thread do App para trabalho de Explorer; toda interação com XAML Diagnostics deve ser isolada e guardada.
- Em caso de `TerminateProcess`, nenhum restore em espaço de usuário é garantido; por isso as alterações são somente de sessão e não modificam arquivos do sistema.

## Alternativas consideradas

1. **Serviço Windows + UI separada:** mais isolamento, porém exige instalação/elevação, IPC entre processos e mais complexidade operacional; rejeitado para o bootstrap.
2. **Launcher + Configurator (legado):** rejeitado explicitamente pelos requisitos; duplica ciclos de vida e incentiva configuração não tipada.
3. **Somente C# com P/Invoke para DWM e UI Automation:** não atende ao requisito de motor C++20 com `ITaskbarMode` e dificulta a futura integração de XAML Diagnostics/TAP.
4. **Core em processo com shared memory + eventos:** IPC em memória mais rápido, porém com sincronização e cópia manual propensas a erro; o bus síncrono tipado é mais simples e seguro para o volume de mensagens atual.

## Revisão

Reavaliar esta decisão se:

- o helper TAP exigir isolamento de processo por segurança ou estabilidade;
- o volume/latência de IPC se tornar relevante;
- for necessário suportar múltiplas instâncias ou controle remoto.
