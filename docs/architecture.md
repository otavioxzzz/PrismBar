# Arquitetura do PrismBar

## 1. Objetivos e não-objetivos

**Objetivos**

- Um único aplicativo de UI (WinUI 3 / .NET 8) residente na bandeja, sem Launcher separado.
- Motor nativo C++20 carregado no processo do App, com estratégias de modo plugáveis (`ITaskbarMode`).
- Configuração tipada em `settings.json`, com contrato JSON compartilhado e validação dos dois lados.
- Comunicação App ↔ Core por IPC em memória, orientada a comandos e eventos, sem polling e sem `.ini`.
- Restauração da taskbar garantida em troca de modo, falha, saída normal, exceção não tratada e destruição do objeto nativo.
- Fronteira explícita e fail-closed para qualquer chamada WinRT/XAML destinada ao Explorer.

**Não-objetivos deste bootstrap**

- Injetar o helper TAP no Explorer (marco M2; ver seção 9).
- Empacotamento MSIX/WiX assinado (o script atual gera um ZIP portátil).
- Suporte a arquiteturas diferentes de x64 no CI (o projeto declara `x64` e `ARM64`, mas os presets e scripts focam x64).

## 2. Modelo de processo

```text
PrismBar.App.exe (único processo de UI, WinUI 3 / .NET 8)
 ├─ Program.Main            mutex de instância única + Application.Start
 ├─ App.OnLaunched          cria AppHost
 ├─ AppHost                 composição, ciclo de vida, shutdown seguro
 ├─ TrayIcon                janela Win32 oculta + Shell_NotifyIconW
 ├─ MainWindow              UI de configurações; fechar apenas esconde
 ├─ MainViewModel           estado da tela + comandos Apply/Restore
 ├─ SettingsService        bootstrap/recuperação do settings.json
 └─ CoreClient              P/Invoke para PrismBar.Core.dll
       │
       ▼
PrismBar.Core.dll (C++20, mesmo processo)
 ├─ prism_core_api.h        C ABI: create/destroy/ipc_send/restore_and_shutdown
 ├─ CoreRuntime             dono do grafo, comandos IPC, persistência, eventos
 ├─ InMemoryIpcBus          envelopes prismbar.ipc/1, handlers, event sink
 ├─ Engine                  orquestração transacional e rollback
 ├─ TaskbarModeRegistry     estratégias ITaskbarMode registradas
 ├─ DwmTaskbarSurface       DWM/User32 + snapshots por janela
 └─ XamlDiagnosticsBridge   fronteira guardada para XAML Diagnostics
```

O App e o Core compartilham o processo, mas não compartilham estado global: o Core é uma DLL com C ABI estreita e o App só o acessa por `CoreClient`. Isso mantém o modelo de "aplicativo único" e, ao mesmo tempo, cria uma fronteira que pode ser movida para um processo separado no futuro sem alterar os contratos IPC.

## 3. Contratos (`PrismBar.Contracts`)

| Arquivo | Conteúdo |
| --- | --- |
| `Schemas/settings.schema.json` | Contrato Draft 2020-12 de `settings.json`; `additionalProperties: false`; `schemaVersion` constante `1`; `restoreOnExit` constante `true`. |
| `Schemas/modes.json` | Catálogo de modos e capacidades (`usesXamlDiagnostics`, `supportsTint`). |
| `Schemas/ipc.schema.json` | Envelopes `command`, `response` e `event` do protocolo `prismbar.ipc/1`. |
| `defaults/settings.default.json` | Configuração padrão usada pelos testes de contrato. |
| `PrismSettings.cs`, `IpcContracts.cs`, `PrismModes.cs`, `PrismJson.cs` | Modelos tipados C# usados pelo App e pelos testes. |
| `PrismSettingsValidator.cs` | Espelho gerenciado das regras do schema para feedback rápido na UI. |

O C++ valida o mesmo contrato em `settings.cpp` (`validate_settings`, `parse_settings_json`). O `TaskbarModeRegistry` é a autoridade final sobre quais IDs de modo existem em runtime; o catálogo JSON e `PrismModeIds` mantêm UI, testes e modos nativos alinhados.

### Regras de compatibilidade

- Adicionar campo opcional com default seguro: pode manter `schemaVersion` se ambos os lados souberem ler o formato antigo; ainda assim, atualize schema, parsers e testes.
- Remover/renomear campo, mudar tipo ou significado: incrementar `schemaVersion` e fornecer migração explícita.
- Alterar envelope IPC: incrementar `prismbar.ipc/N` e a ABI (`PRISM_CORE_ABI_VERSION` / `kAbiVersion`).

## 4. Motor nativo

### 4.1 `ITaskbarMode` e registro

`include/prism/core/taskbar_mode.h` define:

- `ModeContext`: `settings`, `ITaskbarSurface&`, `IXamlDiagnosticsBridge&` e um sink de log opcional.
- `ITaskbarMode`: `Id()`, `DisplayName()`, `UsesXamlDiagnostics()`, `Validate(settings)`, `Apply(context)` e `Restore(context) noexcept`.
- `TaskbarModeRegistry`: registro explícito, consulta por ID e lista de IDs. Rejeita nulo, ID vazio e duplicado.

Modos embutidos (`builtin_modes.cpp`):

| ID | Estratégia | Caminho DWM/User32 | XAML (quando disponível) |
| --- | --- | --- | --- |
| `default` | `DefaultMode` | Nada a aplicar; o Engine já restaurou o estado anterior | Nenhum |
| `transparent` | `TransparentMode` | `ACCENT_ENABLE_TRANSPARENTGRADIENT` com tinta RGB/opacidade | `XamlBackdrop::Clear` |
| `acrylic` | `AcrylicMode` | `ACCENT_ENABLE_ACRYLICBLURBEHIND` com tinta RGB/opacidade | `XamlBackdrop::Acrylic` + blur |
| `mica` | `MicaMode` | `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE, DWMSBT_MAINWINDOW)` | `XamlBackdrop::Mica` |

O Engine nunca faz `switch` por ID de modo. Adicionar um modo significa criar uma classe `ITaskbarMode`, registrá-la e adicionar testes; a UI pode descobrir o catálogo via `modes.json`/`PrismModeIds`.

### 4.2 `Engine` transacional

Arquivo: `src/PrismBar.Core/src/engine.cpp`.

Fluxo de `Engine::Apply(settings)` (sob `mutex_`):

1. Rejeita se `shuttingDown_`.
2. Valida o contrato (`validate_settings`) e localiza o modo no registro; executa `mode->Validate`.
3. Guarda `hadApplied`, `previousMode`, `previousSettings`.
4. `DeactivateLocked()`: chama `Restore()` do modo ativo, `xaml_.Restore()`, `surface_.RestoreAll()`, limpa modo e snapshots.
5. Executa `mode->Apply(context)` dentro de `try/catch` (modos não devem lançar, mas o Engine se protege).
6. Em falha: chama `Restore()` do modo falho, `xaml_.Restore()`, `surface_.RestoreAll()`; se havia modo ativo, tenta reaplicar o modo anterior. Se a reaplicação também falhar, garante novamente o restore total. Notifica `OnError` e `OnStateChanged` e retorna o erro original.
7. Em sucesso: atualiza modo/configuração ativos, notifica `OnStateChanged` e retorna `Ok`.

`Engine::Restore()` restaura e volta ao estado inativo/default, permanecendo utilizável. `Engine::Shutdown()` restaura, marca `shuttingDown_` e rejeita `Apply()` futuros; é idempotente e chamado pelo destruidor.

### 4.3 `DwmTaskbarSurface`

Arquivo: `src/PrismBar.Core/src/dwm_taskbar_surface.cpp`.

- Enumera janelas `Shell_TrayWnd` e `Shell_SecondaryTrayWnd` com `EnumWindows`.
- Resolve `SetWindowCompositionAttribute` / `GetWindowCompositionAttribute` dinamicamente em `user32.dll` via `wil::unique_hmodule` + `GetProcAddress`.
- Antes da primeira alteração de cada HWND, captura um `WindowSnapshot`:
  - accent policy atual via `GetWindowCompositionAttribute(WCA_ACCENT_POLICY)`, se disponível;
  - system backdrop atual via `DwmGetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)`, se disponível.
- `ApplyAccent` envia `ACCENT_POLICY` com cor `0xAABBGGRR` (alpha derivado de `tintOpacity`).
- `ApplySystemBackdrop` envia `DWMWA_SYSTEMBACKDROP_TYPE`; `E_INVALIDARG`/`E_NOTIMPL` viram `NotSupported` (builds sem suporte a Mica/backdrop).
- `RestoreAll()` itera snapshots em ordem reversa, ignora HWNDs destruídos (Explorer reiniciado) e restaura accent/backdrop originais. É `noexcept` e limpa a lista de snapshots.
- Se nenhuma janela de taskbar existir, retorna `ExplorerUnavailable`; o Engine faz rollback e o App mostra erro, sem travar.

Limitação conhecida: em Windows 11 com taskbar XAML (22H2+), o caminho DWM pode ser ignorado pelo Explorer. É exatamente aí que entra o bridge de XAML Diagnostics.

### 4.4 Fronteira XAML Diagnostics

Arquivos: `xaml_diagnostics.h`, `xaml_guard.h`, `xaml_diagnostics.cpp`.

- `IXamlDiagnosticsBridge` expõe `IsAvailable()`, `Apply(style)` e `Restore() noexcept`.
- `guard_xaml_call(callable)` é o único ponto permitido para chamadas WinRT/XAML: captura `winrt::hresult_error` (converte para `Status` com HRESULT) e qualquer `std::exception`/`...`, sem deixar exceção escapar.
- No bootstrap, `XamlDiagnosticsBridge::IsAvailable()` retorna `false` e `Apply` falha fechado com `XamlDiagnosticsUnavailable`; nenhuma injeção ou chamada XAML é feita no Explorer.
- Modos tratam XAML como caminho adicional: se indisponível, registram diagnóstico e mantêm o caminho DWM. Se disponível e `Apply` falhar, o erro é logado e o caminho DWM permanece; isso evita rollback de um fallback funcional em taskbars clássicas.

### 4.5 `CoreRuntime`, persistência e C ABI

Arquivos: `core_runtime.h/.cpp`, `ipc.h/.cpp`, `c_api.cpp`, `prism_core_api.h`.

- `CoreRuntime` constrói `TaskbarModeRegistry` + builtins, `DwmTaskbarSurface`, `XamlDiagnosticsBridge`, `Engine` e `InMemoryIpcBus`.
- `LoadInitialSettings()`:
  - sem arquivo: usa defaults; aplica se `applyOnStartup`.
  - arquivo válido: carrega, aplica se `applyOnStartup`; guarda `persistedSettings_`.
  - arquivo inválido/erro: mantém defaults, registra `lastError_`, não sobrescreve o arquivo.
- `HandleApplySettings(payload)`:
  1. rejeita se `shutdown_`;
  2. limpa `lastError_` e faz parse/validação do payload;
  3. chama `engine_->Apply(settings)`;
  4. em sucesso, persiste com `save_settings_file_atomic`;
  5. se a persistência falhar, reaplica `persistedSettings_` (ou restaura) e retorna `IoError`;
  6. atualiza `persistedSettings_` e retorna o estado.
- Persistência atômica: `CreateFileW` em `settings.json.tmp` com `wil::unique_hfile` + `wil::scope_exit` para limpeza, `WriteFile`, `FlushFileBuffers`, `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`.
- `HandleRestore` chama `engine_->Restore()` e retorna o estado; o Engine continua reutilizável.
- `RestoreAndShutdown()` marca `shutdown_`, chama `engine_->Shutdown()` e é idempotente.
- A C ABI exporta apenas: `prism_core_abi_version`, `prism_core_create`, `prism_core_destroy`, `prism_core_set_event_callback`, `prism_core_ipc_send`, `prism_core_free_string`, `prism_core_restore_and_shutdown`. Toda função captura exceções.

### 4.6 Threading e eventos

- `Engine` serializa `Apply`, `Restore`, `Shutdown` e `State` com `std::mutex`.
- O observer (`CoreRuntime`) é chamado com o mutex do Engine adquirido; `CoreRuntime::OnStateChanged` não chama de volta `engine_->State()` (evita deadlock); usa o `EngineState` recebido e lê `lastError_` sob `stateMutex_`.
- `InMemoryIpcBus::Dispatch` é síncrono: o handler roda na thread chamadora. Eventos são publicados sincronamente no mesmo caminho e entregues ao callback nativo.
- O callback nativo não deve reentrar em `prism_core_ipc_send` de forma síncrona; o `CoreClient` apenas desserializa o evento e enfileira a atualização na UI (`DispatcherQueue.TryEnqueue`).

## 5. Aplicativo WinUI 3

### 5.1 Inicialização

`Program.Main` (com `DISABLE_XAML_GENERATED_MAIN`):

- adquire `Mutex` nomeado `Local\PrismBar.App.SingleInstance`; segunda instância encerra silenciosamente;
- inicializa COM wrappers (`WinRT.ComWrappersSupport.InitializeComWrappers`);
- chama `Application.Start`, configura `DispatcherQueueSynchronizationContext` e cria `App`.

`App.OnLaunched` cria `AppHost` e chama `Start()`. `UnhandledException` chama `AppHost.Shutdown()` antes de deixar o processo terminar.

### 5.2 `AppHost`

1. Assina `AppDomain.CurrentDomain.ProcessExit`.
2. `SettingsService.LoadOrCreate()`: cria diretório/arquivo padrão ou carrega e valida; arquivo inválido é movido para `settings.invalid-<timestamp>.json` e os padrões são recriados.
3. `CoreClient.Initialize(SettingsPath)` e `GetState()`; erros viram aviso na UI.
4. Cria `MainViewModel`, `MainWindow` (oculta) e `TrayIcon`.
5. Se houve aviso/erro de inicialização, mostra a janela com `InfoBar`; caso contrário, permanece apenas na bandeja.
6. `Shutdown()` (idempotente): força fechamento da janela, descarta o ícone, chama `CoreClient.Dispose()` (que executa `prism_core_restore_and_shutdown` + destroy), e é chamado por **Sair**, `ProcessExit` e `UnhandledException`.

### 5.3 Bandeja (`TrayIcon`)

- Janela Win32 oculta de nível superior (para receber o broadcast `TaskbarCreated` após reinício do Explorer).
- `Shell_NotifyIconW(NIM_ADD/NIM_DELETE)` com ícone multi-resolução `Assets/PrismBar.ico`.
- Duplo clique esquerdo: `OpenRequested`; botão direito: menu com **Abrir configurações**, **Restaurar taskbar**, **Sair** via `TrackPopupMenuEx(TPM_RETURNCMD)`.
- WndProc captura qualquer exceção; `TaskbarCreated` readiciona o ícone.
- Sem dependência de Windows Forms.

### 5.4 UI e ViewModel

- `MainWindow.xaml`: layout WinUI 3 com `InfoBar`, seleção de modo, cor `#RRGGBB`, opacidade (0–1), raio de desfoque (0–64), botões **Aplicar** e **Restaurar taskbar**.
- Fechar a janela cancela o fechamento e chama `Hide()`; o app continua na bandeja. `ForceClose()` permite o fechamento no shutdown.
- `MainViewModel` usa CommunityToolkit.Mvvm (`[ObservableProperty]`, `[RelayCommand]`), valida com `PrismSettingsValidator` antes de enviar, executa chamadas nativas em `Task.Run` e trata exceções na fronteira da UI.
- Eventos do Core (`stateChanged`, `error`) são recebidos no thread nativo, desserializados e enfileirados no `DispatcherQueue` da UI.

## 6. Garantias de restauração

| Momento | Mecanismo |
| --- | --- |
| Troca de modo | `Engine::ApplyLocked` → `DeactivateLocked` → `Restore` do modo + `xaml.Restore()` + `surface.RestoreAll()` antes de aplicar. |
| Falha no modo | Rollback total + tentativa de reaplicar o modo anterior; se falhar, restore total novamente. |
| Falha ao persistir | Core reaplica `persistedSettings_` (ou `Restore()` se nunca houve persistência). |
| Comando `restore` | `Engine::Restore()` restaura e volta a `default`/inativo. |
| Saída normal / **Sair** | `AppHost.Shutdown` → `CoreClient.Dispose` → `prism_core_restore_and_shutdown` → `Engine::Shutdown`. |
| `ProcessExit` | Mesmo caminho de `Shutdown`, como rede de segurança. |
| Exceção não tratada | `App.OnUnhandledException` → `AppHost.Shutdown` antes de o processo terminar. |
| Destruição do Core | `CoreRuntime::~CoreRuntime` → `RestoreAndShutdown`; `Engine::~Engine` → `Shutdown`; `DwmTaskbarSurface::~DwmTaskbarSurface` → `RestoreAll`. |
| Explorer reiniciado | HWNDs inválidos são ignorados no restore; o estado visual original pertence ao novo Explorer. Reaplicação automática é o próximo passo (ver `followExplorerRestarts`). |

**Limite honesto:** nenhum software em espaço de usuário consegue garantir restauração se o processo for encerrado à força (`TerminateProcess`/kill) ou se a máquina perder energia. Por isso as alterações são apenas de sessão e não modificam arquivos do sistema; o Explorer volta ao estado original ao reiniciar ou ao ser reiniciado.

## 7. Segurança e proteção do Explorer

- Nenhum código é injetado no Explorer neste bootstrap.
- Quando o helper TAP for adicionado:
  - deve ficar isolado em um módulo próprio e falhar fechado se a versão do Explorer não for reconhecida;
  - todas as chamadas WinRT/XAML devem usar `guard_xaml_call`/try-catch;
  - a descoberta de elementos deve ser resiliente (sem offsets fixos) e o restore deve ocorrer ao desconectar;
  - timeouts obrigatórios; proibido bloquear a thread de UI do Explorer;
  - o canal de controle deve usar os mesmos envelopes tipados e validação de entrada.
- O Core nunca confia em payload IPC sem validação (`parse_settings_json` rejeita campos desconhecidos, tipos errados e limites fora do contrato).

## 8. Testes

- **Nativos (Catch2)**: `settings_tests.cpp` (parse/validação/round-trip atômico), `registry_tests.cpp` (builtins, plugin, duplicatas), `engine_tests.cpp` (aplicação, troca, rollback, falha inicial, XAML opcional, restore, shutdown, destruidor), `ipc_tests.cpp` (bus, envelopes, erros, CoreRuntime com persistência e shutdown).
- **Contratos (.NET xUnit + JsonSchema.Net)**: schema de settings, catálogo de modos, schema IPC, serialização/desserialização tipada e validador C#.
- **Fakes**: `FakeTaskbarSurface`, `FakeXamlBridge`, `FakeObserver` permitem testar o Engine sem Explorer, rede ou relógio.
- **CI**: `.github/workflows/ci.yml` roda três jobs no Windows: nativo (vcpkg + CMake + CTest), contratos (`dotnet test`) e build do App (`dotnet build`).

## 9. Próximo marco: helper TAP de XAML Diagnostics (M2)

A taskbar XAML do Windows 11 não é controlável de forma suportada por APIs públicas. O caminho planejado, alinhado ao que projetos como TranslucentTB fazem:

1. **Helper TAP** (`PrismBar.XamlTap.dll`): componente COM (`IObjectWithSite`/`IXamlDiagnostics`/`IVisualTreeServiceCallback2`) carregado no Explorer via XAML Diagnostics.
2. **Bootstrap de injeção**: a partir do Core, inicializar XAML Diagnostics no processo do Explorer (`InitializeXamlDiagnosticsEx` em `Windows.UI.Xaml.dll`), com timeout e detecção de versão.
3. **Watcher da árvore visual**: localizar o `TaskbarFrame`/elementos de fundo de forma resiliente, aplicar brushes (solid/acrylic/mica) e registrar o estado original.
4. **Canal de controle**: comandos tipados do Core para o TAP (aplicar estilo, restaurar, ping) com confirmação e timeout.
5. **Restauração**: ao receber restore, ao detectar desconexão do App ou antes de o TAP ser descarregado, restaurar os brushes originais.
6. **Degradação**: qualquer falha mantém o caminho DWM e nunca derruba o Explorer.

Detalhes de implementação e critérios de aceite serão registrados em um ADR próprio quando o marco começar.

## 10. Decisões e alternativas

- **Aplicativo único + Core em processo** em vez de serviço separado: menos superfície de ataque, sem broker residente, sem elevação; o IPC em memória mantém a fronteira testável. Ver `docs/adr/0001-single-app-in-memory-ipc.md`.
- **JSON Schema + validação duplicada** em vez de gerar código C++ a partir de C#: simples de auditar e testar; o risco de divergência é mitigado por testes de schema e pelos mesmos fixtures.
- **C ABI mínima** em vez de C++/WinRT no App: P/Invoke direto, ABI estável, sem necessidade de compilar C++/WinRT no App; toda a complexidade WinRT fica isolada no Core.
- **DWM/User32 como fallback** em vez de depender só de XAML: mantém utilidade em taskbars clássicas e permite degradação segura enquanto o TAP não existe.
