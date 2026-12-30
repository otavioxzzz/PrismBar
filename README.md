# PrismBar

Aplicativo moderno para personalizar a barra de tarefas do Windows com um único aplicativo WinUI 3 (.NET 8) residente na bandeja do sistema e um motor nativo em C++20. A configuração é tipada em `settings.json`, a comunicação App ↔ Core acontece por IPC em memória e **não existe estrutura legada de Launcher nem arquivos `.ini`**.

> **Status deste bootstrap:** a fundação de produção está montada (contratos, motor transacional, IPC tipado, caminho DWM/User32, shell WinUI 3 com bandeja, testes, CI e scripts). A ponte de XAML Diagnostics para estilizar a taskbar XAML do Windows 11 está definida e protegida por contrato, mas ainda **fail-closed** (sem helper TAP injetado no Explorer). Veja [Estado atual e próximos marcos](#estado-atual-e-próximos-marcos).

## Visão geral da arquitetura

```text
┌──────────────────────────────────────────────────────────────────────┐
│ PrismBar.App (.NET 8 / WinUI 3, processo único)                     │
│  Program → AppHost → TrayIcon (Win32) + MainWindow (configurações)   │
│                         │                                            │
│                 CoreClient (P/Invoke C ABI)                          │
└─────────────────────────┼────────────────────────────────────────────┘
                          │ prism_core_ipc_send (envelope JSON tipado)
                          ▼
┌──────────────────────────────────────────────────────────────────────┐
│ PrismBar.Core.dll (C++20, em processo)                              │
│  CoreRuntime ── InMemoryIpcBus ── comandos: ping/getState/          │
│       │                           applySettings/restore              │
│       │                                                              │
│       ├── Engine (transacional: restore antes de aplicar, rollback)  │
│       │      └── TaskbarModeRegistry                                 │
│       │             ├── default / transparent / acrylic / mica       │
│       │             └── ITaskbarMode (plugins/estratégias)           │
│       ├── DwmTaskbarSurface (snapshot + restore de accent/backdrop)  │
│       └── IXamlDiagnosticsBridge (guarda obrigatória WinRT/XAML)     │
└──────────────────────────────────────────────────────────────────────┘
                          │
                          ▼
        explorer.exe (janelas Shell_TrayWnd / XAML taskbar)
```

### Componentes

| Componente | Papel |
| --- | --- |
| `src/PrismBar.App` | Aplicativo único WinUI 3 / .NET 8. Vive na bandeja, exibe a janela de configurações e delega alterações ao motor nativo. |
| `src/PrismBar.Core` | Motor nativo C++20 (`PrismBar.Core.dll`). Implementa `ITaskbarMode`, registro de estratégias, snapshot/restauração via DWM/User32, validação/persistência de `settings.json`, IPC em memória e fronteira protegida de XAML Diagnostics. |
| `src/PrismBar.Contracts` | Fonte da verdade dos contratos: JSON Schemas (`settings`, `modes`, `ipc`), `settings.default.json` e modelos C# tipados. |
| `tests/` | Testes nativos (Catch2) para settings, registry, engine/rollback e IPC; testes .NET (xUnit + JsonSchema.Net) para contratos e schemas. |
| `installer/` | `build.ps1` (build nativo + testes + publish do App + cópia do Core) e `package.ps1` (ZIP portátil + SHA-256). |
| `docs/` | Arquitetura, protocolo IPC e ADR sobre o modelo de aplicativo único com IPC em memória. |
| `.github/workflows/` | CI no Windows: build/testes nativos, testes de contratos e build do App. |

### Fluxo de dados

1. No início, o App carrega/cria `%LOCALAPPDATA%\PrismBar\settings.json` e inicializa o Core via C ABI.
2. O Core carrega o arquivo, valida contra o contrato e aplica o modo inicial (quando `behavior.applyOnStartup` é `true`).
3. O usuário altera o modo, a tinta ou o desfoque na janela de configurações e clica em **Aplicar**.
4. O App envia o comando `applySettings` pelo `CoreClient`; o Core valida, restaura o modo anterior, aplica o novo modo de forma transacional, persiste o arquivo atomicamente e emite eventos `stateChanged`/`error`.
5. Ao sair pela bandeja, pelo fechamento do processo ou por exceção não tratada, o App chama `prism_core_restore_and_shutdown`; o destruidor do Core também restaura a taskbar como segunda camada de garantia.

## Estrutura do projeto

```text
.
├── .editorconfig
├── .gitattributes
├── .gitignore
├── AGENTS.md
├── CMakeLists.txt
├── CMakePresets.json
├── Directory.Build.props
├── Directory.Packages.props
├── README.md
├── global.json
├── vcpkg.json
├── .github/
│   └── workflows/
│       └── ci.yml
├── docs/
│   ├── architecture.md
│   ├── ipc-protocol.md
│   └── adr/
│       └── 0001-single-app-in-memory-ipc.md
├── installer/
│   ├── README.md
│   ├── build.ps1
│   └── package.ps1
├── src/
│   ├── PrismBar.App/
│   │   ├── Assets/PrismBar.ico
│   │   ├── Services/{CoreClient,SettingsService}.cs
│   │   ├── Tray/TrayIcon.cs
│   │   ├── ViewModels/MainViewModel.cs
│   │   ├── App.xaml(.cs), AppHost.cs, MainWindow.xaml(.cs), Program.cs
│   │   ├── app.manifest
│   │   └── PrismBar.App.csproj
│   ├── PrismBar.Contracts/
│   │   ├── Schemas/{settings.schema.json,modes.json,ipc.schema.json}
│   │   ├── defaults/settings.default.json
│   │   ├── PrismSettings.cs, PrismModes.cs, PrismSettingsValidator.cs
│   │   ├── IpcContracts.cs, PrismJson.cs
│   │   └── PrismBar.Contracts.csproj
│   └── PrismBar.Core/
│       ├── include/prism/core/*.h
│       ├── src/*.cpp
│       └── CMakeLists.txt
└── tests/
    ├── PrismBar.Core.Tests/
    │   ├── settings_tests.cpp, registry_tests.cpp
    │   ├── engine_tests.cpp, ipc_tests.cpp
    │   ├── test_support.h
    │   └── CMakeLists.txt
    └── PrismBar.Contracts.Tests/
        ├── SettingsContractTests.cs
        ├── JsonSchemaTests.cs
        ├── IpcContractTests.cs
        └── PrismBar.Contracts.Tests.csproj
```

## Requisitos de build

- **Windows 11 x64** para desenvolvimento (o App declara suporte mínimo a Windows 10 19041; recursos de backdrop do Windows 11 exigem 22H2+).
- **Visual Studio 2022** 17.10 ou superior com a workload **Desenvolvimento para Desktop com C++**, MSVC v143 e **Windows 11 SDK 10.0.26100**.
- **CMake 3.29+**.
- **vcpkg** com `VCPKG_ROOT` definido (modo manifesto; dependências: `wil`, `nlohmann-json`, `cppwinrt`, `catch2`).
- **.NET 8 SDK** (`global.json` fixa a linha 8.0.x).
- **PowerShell 7+** recomendado para os scripts de `installer/` (compatíveis com PowerShell 5.1 quando os comandos externos estão no `PATH`).

## Como compilar e testar

### 1. Preparar o vcpkg

```powershell
git clone https://github.com/microsoft/vcpkg "$env:USERPROFILE\vcpkg"
& "$env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat"
$env:VCPKG_ROOT = "$env:USERPROFILE\vcpkg"
```

### 2. Motor nativo (C++20)

```powershell
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release
ctest --preset windows-x64-release
```

O preset usa o gerador Visual Studio 17 2022 (x64) e instala as dependências do `vcpkg.json` em modo manifesto. Saída principal: `build/windows-x64-release/src/PrismBar.Core/Release/PrismBar.Core.dll`.

### 3. Contratos e testes .NET

```powershell
dotnet test tests/PrismBar.Contracts.Tests/PrismBar.Contracts.Tests.csproj -c Release
```

### 4. Aplicativo WinUI 3

```powershell
dotnet build src/PrismBar.App/PrismBar.App.csproj -c Release -p:Platform=x64
```

Para executar, `PrismBar.Core.dll` precisa estar ao lado de `PrismBar.App.exe` (ou apontada por `PRISMBAR_CORE_PATH`). O script de build faz o publish e a cópia automaticamente:

```powershell
pwsh installer/build.ps1 -Configuration Release
pwsh installer/package.ps1
```

O pacote portátil é gerado em `artifacts/PrismBar-0.1.0-win-x64.zip`, com `.sha256` ao lado.

## Execução e configuração

- O app inicia na bandeja do sistema; duplo clique abre as configurações, o botão direito oferece **Abrir configurações**, **Restaurar taskbar** e **Sair**.
- Fechar a janela apenas a esconde; o app continua na bandeja.
- Configuração persistida: `%LOCALAPPDATA%\PrismBar\settings.json`.
- O Core é o único escritor do `settings.json` em tempo de execução; a escrita é atômica (`settings.json.tmp` → `FlushFileBuffers` → `MoveFileExW`).
- Se o arquivo estiver corrompido, o App preserva o original como `settings.invalid-<timestamp>.json` e recria os padrões.

Exemplo de `settings.json`:

```json
{
  "schemaVersion": 1,
  "activeMode": "default",
  "taskbar": {
    "monitorScope": "all",
    "tintColor": "#202020",
    "tintOpacity": 0.65,
    "blurRadius": 24
  },
  "behavior": {
    "applyOnStartup": true,
    "restoreOnExit": true,
    "followExplorerRestarts": true
  }
}
```

`behavior.restoreOnExit` é uma invariante de segurança e só aceita `true` (rejeitado pelo schema, pelo validador C# e pelo validador C++).

## Segurança e restauração

- **Transacional:** antes de aplicar um modo, o Engine restaura o modo anterior e limpa os snapshots. Se o novo modo falhar, faz rollback e tenta reaplicar o modo anterior.
- **Snapshots:** o `DwmTaskbarSurface` captura accent policy e system backdrop originais antes da primeira alteração e os restaura em `RestoreAll()`.
- **Restauração garantida no encerramento:** `Engine::~Engine()` → `Shutdown()` → `RestoreAll()`; `CoreClient.Dispose()` chama `prism_core_restore_and_shutdown`; `AppHost.Shutdown()` é acionado por **Sair**, `ProcessExit` e `UnhandledException`.
- **Fronteira WinRT/XAML:** toda chamada WinRT/XAML deve passar por `guard_xaml_call()` (try/catch que converte `winrt::hresult_error` em `Status`). O C ABI nunca deixa exceções cruzarem a fronteira.
- **Regras obrigatórias para contribuidores:** veja [`AGENTS.md`](AGENTS.md).

## Estado atual e próximos marcos

Já funcional neste bootstrap:

- Contratos JSON + modelos C# + validação C++ equivalentes, com testes de schema.
- `ITaskbarMode` / `TaskbarModeRegistry` com estratégias `default`, `transparent`, `acrylic`, `mica`.
- Caminho de compatibilidade DWM/User32 com snapshot, rollback e restauração garantida.
- IPC em memória tipado (`prismbar.ipc/1`), C ABI estável (`PrismBar.Core.dll`) e eventos `stateChanged`/`error`.
- Shell WinUI 3 com ícone de bandeja Win32 nativo, janela de configurações e recuperação de `settings.json` inválido.
- Testes nativos e .NET, scripts de build/empacotamento e CI.

Próximo marco (M2 — XAML Diagnostics no Explorer):

- Implementar o helper TAP (`PrismBar.XamlTap.dll`) e o consumidor de XAML Diagnostics atrás de `IXamlDiagnosticsBridge`.
- Manter a injeção isolada, com timeout, detecção de versão do Explorer e restauração de brushes ao desconectar.
- Enquanto o helper não existir, `XamlDiagnosticsBridge::IsAvailable()` retorna `false` e nenhuma chamada XAML é feita; em taskbars XAML do Windows 11, o caminho DWM pode não produzir efeito visual, e o modo `default` continua sendo a restauração segura.

Marcos seguintes: assinatura/MSIX ou instalador WiX, aplicação em monitores secundários com estratégia dedicada, testes de integração com Explorer real em VM.

## Documentação

- [`docs/architecture.md`](docs/architecture.md) — decisões de arquitetura, ciclo de vida, ameaças e extensibilidade.
- [`docs/ipc-protocol.md`](docs/ipc-protocol.md) — envelopes, comandos, eventos, erros e exemplos.
- [`docs/adr/0001-single-app-in-memory-ipc.md`](docs/adr/0001-single-app-in-memory-ipc.md) — por que aplicativo único + IPC em memória.
- [`AGENTS.md`](AGENTS.md) — regras rígidas de arquitetura e contribuição.
