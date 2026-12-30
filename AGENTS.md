# AGENTS.md — Regras obrigatórias do PrismBar

Este arquivo vale para qualquer agente, humano ou IA, que altere este repositório. As regras abaixo são **invariantes de arquitetura e segurança**. Não as contorne com exceções locais; se algo parecer impossível de cumprir, pare e proponha uma mudança de arquitetura em `docs/adr/` antes de implementar.

## 1. Arquitetura obrigatória

1. **Aplicativo único, sem Launcher.** `src/PrismBar.App` é o único executável de UI: WinUI 3 em .NET 8, residente na bandeja do sistema, que também hospeda a janela de configurações. É proibido criar um segundo executável de UI, um "Launcher", um "Configurator" separado ou um broker residente.
2. **Core nativo em C++20.** `src/PrismBar.Core` é uma DLL nativa carregada no processo do App, exposta apenas pela C ABI de `include/prism/core/prism_core_api.h`. A C ABI é a única superfície pública da DLL; classes internas ficam em `PrismBar.Core.Impl`.
3. **Estratégias/plugins obrigatórios.** Todo modo da taskbar implementa `prism::core::ITaskbarMode` e é registrado em `TaskbarModeRegistry`. O `Engine` não pode ter `if`/`switch` sobre identificadores de modo (`"transparent"`, `"acrylic"`, etc.). Novos modos entram como novas classes `ITaskbarMode` registradas em `register_builtin_modes()` ou por um ponto de registro de plugins.
4. **Contratos compartilhados em JSON.** `src/PrismBar.Contracts/Schemas/` é a fonte da verdade de `settings.schema.json`, `modes.json` e `ipc.schema.json`. O C# (`PrismBar.Contracts`) e o C++ (`settings.h/.cpp`, `ipc.cpp`, `builtin_modes.cpp`) devem refletir exatamente esses contratos. Mudança incompatível exige:
   - incremento de `schemaVersion` e do protocolo IPC quando aplicável;
   - migração explícita (não apagar dados do usuário silenciosamente);
   - atualização dos testes de schema dos dois lados;
   - atualização de `README.md` e `docs/`.
5. **Proibido legado.** Não criar, ler nem gravar arquivos `.ini`, chaves de registro legadas, `launcher.exe` ou configurações não tipadas. Toda configuração persistida vive em `%LOCALAPPDATA%\PrismBar\settings.json`.
6. **Comunicação tipada em memória.** App ↔ Core usa exclusivamente envelopes `prismbar.ipc/1` (`kind`, `name`, `requestId`, `payload`, `ok`, `error`) pelo `InMemoryIpcBus` / `prism_core_ipc_send`. Não usar `Sleep`, timers, `FileSystemWatcher`, polling de arquivo ou loops de leitura para detectar mudanças. Eventos são empurrados (`stateChanged`, `error`) de forma síncrona pelo barramento.
7. **Sem estado global mutável.** Não usar singletons globais ou variáveis estáticas mutáveis para configuração/estado do motor. O grafo é possuído por `CoreRuntime`; o estado do Engine é protegido por mutex e exposto por `Engine::State()`.
8. **Um único escritor do `settings.json` em runtime.** O Core persiste o arquivo após aplicar com sucesso (`save_settings_file_atomic`). O App só cria os padrões na inicialização e recupera arquivos inválidos; não grave o arquivo em paralelo ao Core.

## 2. Proteção do explorer.exe e chamadas WinRT/XAML

1. **Toda chamada WinRT/XAML deve estar dentro de `guard_xaml_call()` ou de um `try/catch` equivalente que converta `winrt::hresult_error` e `std::exception` em `Status`.** É proibido deixar qualquer exceção atravessar a fronteira do processo do Explorer ou a C ABI.
2. **Fail-closed.** Se a ponte de XAML Diagnostics não estiver disponível, não estiver verificada ou falhar, o modo deve continuar seguro: registrar diagnóstico e não prosseguir com a manipulação XAML. Nunca "tentar mesmo assim" sem guarda.
3. **Nada de trabalho perigoso na thread de UI do Explorer.** O helper TAP, quando existir, deve ser isolado, com timeout, detecção de versão do Explorer, tratamento de `explorer.exe` reiniciado e restauração de brushes ao desconectar. Não usar esperas infinitas, `Sleep` em loop ou bloqueios na thread de UI do Explorer.
4. **Sem suposições frágeis sobre a árvore visual.** Não hardcodar offsets de memória, endereços ou nomes de elementos sem descoberta resiliente e fallback seguro. Mudanças de versão do Windows devem degradar para o caminho DWM ou para o modo `default`, nunca derrubar o Explorer.
5. **RAII/WIL obrigatório.** Todo recurso Win32/COM/WinRT (handles, `HMODULE`, `HKEY`, arquivos, ícones, menus, eventos) deve ter dono RAII. Preferir `wil::unique_*`, `wil::scope_exit`, `wil::com_ptr`, `winrt::com_ptr`; não usar `new`/`delete` manuais, handles soltos ou `CloseHandle` em caminhos normais. Exceções só são aceitáveis na C ABI para converter falhas em código de retorno, nunca para vazar recursos.
6. **C ABI é `noexcept` na prática.** Toda função `prism_core_*` captura todas as exceções e retorna código de erro/`nullptr`; strings alocadas pelo Core são liberadas por `prism_core_free_string`.
7. **Callbacks nativos não podem lançar.** O callback de eventos no App captura qualquer exceção antes de retornar ao código nativo; o WndProc da bandeja também nunca deixa exceções escaparem.

## 3. Restauração garantida da taskbar

1. **Restaurar antes de aplicar.** `Engine::Apply()` sempre desativa o modo atual (`ITaskbarMode::Restore`, `IXamlDiagnosticsBridge::Restore`, `ITaskbarSurface::RestoreAll`) antes de aplicar o novo modo.
2. **Snapshot antes de modificar.** `ITaskbarSurface` deve capturar o estado original (accent policy, system backdrop) antes da primeira alteração de cada janela e restaurá-lo em `RestoreAll()`. `RestoreAll()` é `noexcept` e idempotente.
3. **Rollback em falha.** Se `Apply()` falhar, o Engine faz rollback de tudo que o modo falho possa ter alterado e tenta reaplicar o modo anterior. Se a persistência falhar depois de aplicar, o Core reaplica as configurações persistidas anteriormente (ou restaura o padrão) e retorna erro.
4. **Restauração no encerramento.** É obrigatório manter todas estas camadas funcionando:
   - `Engine::~Engine()` chama `Shutdown()` → `DeactivateLocked()` → `RestoreAll()`;
   - `prism_core_restore_and_shutdown` e `prism_core_destroy` restauram e liberam;
   - `CoreClient.Dispose()` no App chama `prism_core_restore_and_shutdown`;
   - `AppHost.Shutdown()` é chamado em **Sair**, `ProcessExit`, `UnhandledException` e fechamento forçado da janela.
5. **Modos são `noexcept` no restore.** `ITaskbarMode::Restore()` é `noexcept`; qualquer limpeza específica do modo deve ser feita nele. O Engine sempre chama também `IXamlDiagnosticsBridge::Restore()` e `ITaskbarSurface::RestoreAll()`.
6. **Sem alterações permanentes.** O PrismBar não pode modificar arquivos do sistema, binários do Explorer ou chaves de registro de forma persistente. Alterações visuais são de sessão e devem desaparecer ao encerrar ou reiniciar o Explorer.
7. **`restoreOnExit` é imutável na prática.** `behavior.restoreOnExit` só aceita `true`; não adicionar opção de UI, comando IPC ou caminho de código que permita `false`.
8. **Mudanças de estado devem ser testadas.** Todo novo modo ou alteração no Engine precisa de teste com `FakeTaskbarSurface`/`FakeXamlBridge` cobrindo: aplicar, trocar de modo, falha com rollback, `Restore()` explícito, `Shutdown()` e destruição.

## 4. Testes e qualidade

1. **Testes são obrigatórios.** Mudou contrato? Atualize `tests/PrismBar.Contracts.Tests` (xUnit + JsonSchema.Net). Mudou Core? Atualize `tests/PrismBar.Core.Tests` (Catch2). Não remova nem desabilite testes para "fazer passar".
2. **Build limpo.** O código C++ compila com `/W4 /permissive- /WX` (o CI trata avisos como erros); o código .NET compila com `TreatWarningsAsErrors` e nullable habilitado. Não adicione `#pragma warning(disable)` ou `NoWarn` sem justificativa técnica no PR.
3. **Sem rede em testes unitários.** Testes do Core não podem depender de `explorer.exe` real, de rede ou de relógio; use os fakes de `test_support.h` e diretórios temporários.
4. **Idioma e estilo.** Identificadores e comentários de código em inglês; textos de UI e documentação em pt-BR. Siga `.editorconfig` (4 espaços em C++/C#, 2 em JSON/XML/YAML, LF).
5. **C# moderno.** `nullable` habilitado, `async`/`await` sem `.Result`/`.Wait()`, exceções tratadas nas fronteiras de UI e de callback. Eventos nativos devem ser marshallados para a UI thread via `DispatcherQueue`.
6. **C++ moderno.** C++20, sem macros de `min`/`max` (`NOMINMAX`), sem headers `<Windows.h>` em headers públicos do Core, sem `using namespace` em headers.

## 5. Git, revisão e entrega

1. **Nunca commitar artefatos.** `build/`, `artifacts/`, `bin/`, `obj/`, DLLs, EXEs, `.pfx`, `.cer` e logs estão no `.gitignore`; não force o commit desses arquivos.
2. **Sem segredos.** Tokens, senhas, certificados de assinatura e caminhos pessoais não entram no repositório.
3. **Commits convencionais.** Use `feat:`, `fix:`, `chore:`, `docs:`, `test:`, `refactor:`, `ci:` (ex.: `chore: bootstrap PrismBar professional architecture`).
4. **PR/entrega deve conter:** descrição do comportamento alterado, riscos para o Explorer, estratégia de restauração, testes executados e documentação atualizada.
5. **Definição de pronto:**
   - [ ] `cmake --preset windows-x64-release && cmake --build --preset windows-x64-release && ctest --preset windows-x64-release`
   - [ ] `dotnet test tests/PrismBar.Contracts.Tests/PrismBar.Contracts.Tests.csproj -c Release`
   - [ ] `dotnet build src/PrismBar.App/PrismBar.App.csproj -c Release -p:Platform=x64`
   - [ ] restauração verificada em todos os caminhos de saída;
   - [ ] nenhuma chamada WinRT/XAML fora de `guard_xaml_call()`/try-catch;
   - [ ] `README.md`, `docs/` e contratos atualizados quando necessário.

## 6. Mapa rápido de arquivos

| Assunto | Arquivo(s) |
| --- | --- |
| Contrato de configuração | `src/PrismBar.Contracts/Schemas/settings.schema.json`, `PrismSettings.cs`, `PrismSettingsValidator.cs`, `settings.h/.cpp` |
| Catálogo de modos | `src/PrismBar.Contracts/Schemas/modes.json`, `PrismModes.cs`, `builtin_modes.cpp` |
| Protocolo IPC | `src/PrismBar.Contracts/Schemas/ipc.schema.json`, `IpcContracts.cs`, `ipc.h/.cpp` |
| Estratégias | `include/prism/core/taskbar_mode.h`, `builtin_modes.cpp`, `taskbar_mode.cpp` |
| Orquestração transacional | `include/prism/core/engine.h`, `engine.cpp` |
| Superfície DWM/User32 | `include/prism/core/taskbar_surface.h`, `dwm_taskbar_surface.cpp` |
| Fronteira XAML | `include/prism/core/xaml_diagnostics.h`, `xaml_guard.h`, `xaml_diagnostics.cpp` |
| C ABI / runtime | `include/prism/core/prism_core_api.h`, `c_api.cpp`, `core_runtime.cpp` |
| App / bandeja / UI | `src/PrismBar.App/Program.cs`, `AppHost.cs`, `Tray/TrayIcon.cs`, `MainWindow.xaml(.cs)`, `ViewModels/MainViewModel.cs` |
| Testes | `tests/PrismBar.Core.Tests/`, `tests/PrismBar.Contracts.Tests/` |
