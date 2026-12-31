# PrismBar

Aplicativo moderno para personalizar a barra de tarefas do Windows com um único aplicativo WinUI 3 (.NET 8) residente na bandeja do sistema e um motor nativo em C++20. A configuração é tipada em `settings.json`, a comunicação App ↔ Core acontece por IPC em memória e **não existe estrutura legada de Launcher nem arquivos `.ini`**.

> **Status atual:** a fundação de produção está montada (contratos, motor transacional, IPC tipado, caminho DWM/User32, shell WinUI 3 com bandeja, testes, CI e scripts) e a ponte de XAML Diagnostics para a taskbar XAML do Windows 11 está implementada. O helper `PrismBar.XamlTap.dll` é injetado no processo do Explorer para estilizar `BackgroundFill`/`BackgroundStroke` nos modos **Clear**, **Blur**, **Acrylic** e **Liquid Glass (Claro/Escuro)** — os modos Liquid Glass renderizam uma cápsula flutuante ultra-transparente com borda externa orgânica vertical de `1.25 px` (`#A8FFFFFF`/`#78FFFFFF` no topo, `#06FFFFFF` nas laterais e `#65FFFFFF`/`#45FFFFFF` na base conforme a variante clara/escura, escalada pela Intensidade do Brilho Especular), lente convexa interna (`#42FFFFFF` → `#00FFFFFF`), bisel interno sutil de `0.6 px`, reflexo especular que acompanha o ponteiro, sombra suave em `DropShadow`, pílula de cristal interna com fundo `#42FFFFFF`/`#2EFFFFFF`, borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px`, brilho interno superior `#30FFFFFF`, mola amortecida com estado (~400 ms em ticks de ~16 ms a ~60 FPS, stretch elástico de até 6 px proporcional à velocidade, medição de alvo separada do tick e redirecionamento contínuo no meio do movimento, parando em 0,5 px), cápsula secundária na bandeja/relógio e neutralização profunda dos fundos quadrados nativos de `TaskListButton`/`ExperienceToggleButton` (placas `Border`/`Rectangle`/`Grid` com `Opacity = 0`, `BorderThickness = 0` e `FocusVisual*Thickness = 0`, todas restauradas) mantendo ícones e `RunningIndicator` visíveis, animadas sobre uma base DWM transparente. Veja [Estado atual e próximos marcos](#estado-atual-e-próximos-marcos).

## Instalação (GitHub Releases)

As versões públicas gratuitas são publicadas na aba [**Releases**](https://github.com/otavioxzzz/PrismBar/releases) do GitHub para **Windows 11 x64**:

1. Abra a aba **Releases** e baixe o instalador recomendado `PrismBar-0.1.0-win-x64-Setup.exe`.
2. Execute o instalador: a interface está em português (pt-BR), usa o tema escuro moderno do Windows 11, exibe a licença GPL-3.0, encerra instâncias abertas do `PrismBar.exe` com segurança antes de instalar ou atualizar, instala o aplicativo, cria o atalho no Menu Iniciar e oferece a opção de iniciar o PrismBar ao concluir.
3. Alternativamente, baixe o pacote portátil `PrismBar-0.1.0-win-x64.zip`, descompacte em qualquer pasta e execute `PrismBar.exe`.
4. Cada arquivo de download possui um `.sha256` correspondente. Para verificar a integridade no PowerShell:

```powershell
Get-FileHash .\PrismBar-0.1.0-win-x64-Setup.exe -Algorithm SHA256
Get-Content .\PrismBar-0.1.0-win-x64-Setup.exe.sha256
```

Os valores de hash devem ser idênticos. O PrismBar é um aplicativo gratuito e de código aberto, distribuído sob a [GNU General Public License v3.0 (GPL-3.0)](#licença).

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
│       │             ├── default / clear / blur / acrylic             │
│       │             ├── liquid-glass-light / liquid-glass-dark       │
│       │             └── ITaskbarMode (plugins/estratégias)           │
│       ├── DwmTaskbarSurface (snapshot + restore de accent/backdrop)  │
│       └── XamlDiagnosticsBridge (guarda obrigatória WinRT/XAML)      │
└──────────────────────────────────────────────────────────────────────┘
                          │ controle por FindWindowExW/SendMessageTimeout
                          ▼
        explorer.exe (Shell_TrayWnd / Shell_SecondaryTrayWnd)
          └── PrismBar.XamlTap.dll (TAP XAML Diagnostics + IAT SWCA)
```

### Componentes

| Componente | Papel |
| --- | --- |
| `src/PrismBar.App` | Aplicativo único WinUI 3 / .NET 8. Vive na bandeja, exibe a janela de configurações e delega alterações ao motor nativo. |
| `src/PrismBar.Core` | Motor nativo C++20 (`PrismBar.Core.dll`). Implementa `ITaskbarMode`, registro de estratégias, snapshot/restauração via DWM/User32, validação/persistência de `settings.json`, IPC em memória e a ponte protegida de XAML Diagnostics. |
| `src/PrismBar.Core/xaml_tap` | Helper TAP (`PrismBar.XamlTap.dll`) carregado no Explorer: inicializa XAML Diagnostics, acompanha `BackgroundFill`/`BackgroundStroke` somente no `TaskbarFrame` principal (ignorando miniaturas/flyouts/popups/menus), aplica brushes, renderiza a cápsula flutuante do Liquid Glass com óptica avançada, sombra de composição, reflexo de ponteiro, pílula do ícone ativo com mola amortecida com estado (~400 ms em ticks de ~16 ms a ~60 FPS, stretch elástico de até 6 px por velocidade, alvo separado do tick e redirecionamento contínuo), cápsula da bandeja/relógio e limpeza de artefatos nativos (`LiquidGlassRenderer`/`CapsuleLayout`/`PillLayout`/`SpringCurve`), e intercepta temporariamente `SetWindowCompositionAttribute`. |
| `src/PrismBar.Contracts` | Fonte da verdade dos contratos: JSON Schemas (`settings`, `modes`, `ipc`), `settings.default.json` e modelos C# tipados. |
| `tests/` | Testes nativos (Catch2) para settings/migração, registry, engine/rollback, IPC e protocolo do helper TAP; testes .NET (xUnit + JsonSchema.Net) para contratos, schemas e validação. |
| `installer/` | `build.ps1` (build nativo + testes + publish do App + cópia do Core e do helper TAP), `package.ps1` (ZIP portátil + SHA-256), `PrismBar.iss` (instalador Inno Setup em pt-BR com tema escuro nativo do Windows 11) e `package-setup.ps1` (gera o Setup.exe + SHA-256 e instala o Inno Setup via winget quando necessário). |
| `docs/` | Arquitetura, protocolo IPC e ADR sobre o modelo de aplicativo único com IPC em memória. |
| `.github/workflows/` | CI no Windows (build/testes nativos, testes de contratos e build do App) e `release.yml` (build e publicação automática da GitHub Release ao receber tags `v*`). |

### Fluxo de dados

1. No início, o App carrega/cria `%LOCALAPPDATA%\PrismBar\settings.json` e inicializa o Core via C ABI.
2. O Core carrega o arquivo, valida contra o contrato e aplica o modo inicial (quando `behavior.applyOnStartup` é `true`).
3. O usuário acompanha o status do motor e da ponte XAML e aplica modos com um clique na página **Início**, altera o modo, a cor da tinta e a opacidade na página **Aparência** (com pré-visualização ao vivo) e clica em **Aplicar alterações**, ajusta o comportamento na página **Comportamento** (aplicado e salvo automaticamente a cada alteração) e consulta orientações práticas na página **Guia**.
4. O App envia o comando `applySettings` pelo `CoreClient`; o Core valida, restaura o modo anterior, aplica o novo modo de forma transacional, persiste o arquivo atomicamente e emite eventos `stateChanged`/`error`.
5. Ao sair pela bandeja, pelo fechamento do processo ou por exceção não tratada, o App chama `prism_core_restore_and_shutdown`; o destruidor do Core também restaura a taskbar como segunda camada de garantia. Se o Explorer reiniciar, o App recebe `TaskbarCreated` e reaplica o modo ativo quando `followExplorerRestarts` está habilitado.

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
├── LICENSE
├── README.md
├── global.json
├── vcpkg.json
├── .github/
│   └── workflows/
│       ├── ci.yml
│       └── release.yml
├── docs/
│   ├── architecture.md
│   ├── ipc-protocol.md
│   └── adr/
│       └── 0001-single-app-in-memory-ipc.md
├── installer/
│   ├── README.md
│   ├── PrismBar.iss
│   ├── build.ps1
│   ├── package-setup.ps1
│   └── package.ps1
├── src/
│   ├── PrismBar.App/
│   │   ├── Assets/{PrismBar.ico,PrismBar.png}
│   │   ├── Services/{CoreClient,SettingsService,StartupDiagnostics,StartupRegistrationService}.cs
│   │   ├── Tray/TrayIcon.cs
│   │   ├── ViewModels/{MainViewModel,ModeOption,TintPresetOption,MonitorScopeOption,ColorHex,LiquidGlassPreview}.cs
│   │   ├── Views/{HomePage,AppearancePage,BehaviorPage,GuidePage,AboutPage}.xaml(.cs)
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
│       ├── xaml_tap/{xaml_tap.cpp,xaml_tap_protocol.h,liquid_glass_layout.h,liquid_glass_renderer.h/.cpp,xaml_tap.def}
│       └── CMakeLists.txt
└── tests/
    ├── PrismBar.Core.Tests/
    │   ├── settings_tests.cpp, registry_tests.cpp
    │   ├── engine_tests.cpp, ipc_tests.cpp, xaml_tap_tests.cpp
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
- **Inno Setup 6.6+** (tema escuro nativo do Windows 11; o `package-setup.ps1` instala a versão atual via `winget install JRSoftware.InnoSetup` se não encontrar o `ISCC.exe`).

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

O preset usa o gerador Visual Studio 17 2022 (x64) e instala as dependências do `vcpkg.json` em modo manifesto. Saída principal: `build/windows-x64-release/src/PrismBar.Core/Release/PrismBar.Core.dll` e `PrismBar.XamlTap.dll` (helper TAP com CRT estático, sem dependências além de DLLs do sistema).

### 3. Contratos e testes .NET

```powershell
dotnet test tests/PrismBar.Contracts.Tests/PrismBar.Contracts.Tests.csproj -c Release
```

### 4. Aplicativo WinUI 3

```powershell
dotnet build src/PrismBar.App/PrismBar.App.csproj -c Release -p:Platform=x64
```

Para executar, `PrismBar.Core.dll` (ou `PRISMBAR_CORE_PATH`) e `PrismBar.XamlTap.dll`, no mesmo diretório do Core, precisam estar disponíveis para `PrismBar.exe`. O script de build faz o publish e a cópia dos dois automaticamente:

```powershell
pwsh installer/build.ps1 -Configuration Release
pwsh installer/package.ps1 -Version 0.1.0
pwsh installer/package-setup.ps1 -Version 0.1.0
```

O pacote portátil (com o arquivo `LICENSE` incluído) é gerado em `artifacts/PrismBar-0.1.0-win-x64.zip` e o instalador em `artifacts/PrismBar-0.1.0-win-x64-Setup.exe`, cada um com seu arquivo `.sha256` ao lado. O instalador usa Inno Setup em pt-BR com tema escuro nativo do Windows 11, exibe a licença GPL-3.0 e fecha instâncias abertas do PrismBar com segurança antes de instalar ou atualizar. O workflow `.github/workflows/release.yml` executa todo o pipeline automaticamente ao receber uma tag `v*` (por exemplo, `v0.1.0`) e publica a GitHub Release com o instalador, o ZIP portátil e os checksums.

## Execução e configuração

- O app abre a janela de configurações ao iniciar e permanece na bandeja do sistema; duplo clique no ícone abre as configurações (recriando a janela sob demanda se ela tiver sido fechada), e o botão direito oferece **Abrir configurações**, **Restaurar taskbar** e **Sair**.
- A janela segue o visual do Windows 11: backdrop Mica, barra de título personalizada com botão **Voltar** e ícone/título do PrismBar, e `NavigationView` à esquerda com as páginas **Início**, **Aparência**, **Comportamento**, **Guia** e **Sobre** (a página **Início** é a padrão ao abrir e o botão **Voltar** percorre o histórico de navegação).
- **Início:** banner principal com o ícone do PrismBar, modo ativo, status do motor C++ e da ponte XAML Diagnostics e botões **Configurar Aparência** (navega para a aba Aparência) e **Restaurar Barra**; cartão de atalhos rápidos com aplicação em um clique dos modos **Clear**, **Blur**, **Acrylic**, **Liquid Glass (Claro)** e **Liquid Glass (Escuro)**; e cartões compactos de resumo do sistema (aplicativo residente na bandeja, baixo consumo de RAM ao fechar a janela e acesso rápido pelo ícone do prisma).
- **Aparência:** pré-visualização ao vivo da barra de tarefas sobre um papel de parede simulado (atualizada em tempo real conforme modo, cor e opacidade e espelhando as receitas ópticas do helper, todas com escala proporcional a partir de 0% = apenas desfoque puro: **Blur** (Fosco Colorido Progressivo) com `TintOpacity = opacidade × 0.65` (0.00–0.65), `TintLuminosityOpacity = opacidade × 0.55` (0.00–0.55) e sem borda; **Acrylic** (Vidro Cristalino) com `TintOpacity = opacidade × 0.45` (0.00–0.45), `TintLuminosityOpacity = opacidade × 0.18` (0.00–0.18) e brilho superior de 1px branco/preto translúcido; **Liquid Glass (Claro)** com tinta branca fixa `#FFFFFF`, `TintOpacity = opacidade × 0.06`, `TintLuminosityOpacity = opacidade × 0.15`; **Liquid Glass (Escuro)** com tinta fixa `#0B0E14`, `TintOpacity = opacidade × 0.14`, `TintLuminosityOpacity = opacidade × 0.18`; ambos com cápsula flutuante ao redor dos botões, borda externa orgânica vertical de `1.25 px` (`#A8FFFFFF`/`#78FFFFFF` no topo, `#06FFFFFF` nas laterais, `#65FFFFFF`/`#45FFFFFF` na base conforme a variante, escalada pela Intensidade do Brilho Especular) em `LinearGradientBrush` no `BorderBrush`, lente convexa interna (`#42FFFFFF` → `#00FFFFFF`), reflexo especular de ponteiro, bisel interno sutil de `0.6 px` (recuo de `1.8 px`, stroke diagonal invertido `#38000000` → `#85FFFFFF` e fundo vertical `#2AFFFFFF` → `#18000000`), pílula de cristal interna no primeiro ícone (`#42FFFFFF`/`#2EFFFFFF`, borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px` e brilho interno superior `#30FFFFFF`), elevação com `DropShadow`/`ThemeShadow` e cápsula secundária na bandeja/relógio), seleção visual dos modos **Default**, **Clear**, **Blur**, **Acrylic**, **Liquid Glass (Claro)** e **Liquid Glass (Escuro)**, cor da tinta com `ColorPicker` em flyout e paleta rápida (**Vidro Escuro**, **Gelo**, **Prisma Roxo**, **Azul Meia-Noite**, aplicáveis aos modos Clear/Blur/Acrylic), slider de **Opacidade e intensidade** com percentual exato e card **Acabamento do Liquid Glass** exibido apenas nos modos Liquid Glass com slider **Intensidade do Brilho Especular** (`0–100%`) e toggle **Cápsula na Bandeja/Relógio**.
- **Comportamento:** toggles para **Iniciar com o Windows** (aplicado imediatamente em `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` apontando para o `PrismBar.exe` atual, com reversão segura do toggle e aviso no `InfoBar` em caso de falha), **Aplicar ao iniciar** e **Seguir reinícios do Explorer**, indicação somente leitura de **Restaurar ao sair** (sempre ativo) e escopo de monitores (**Todos os monitores** ou **Somente o monitor principal**); as alterações de comportamento são aplicadas e persistidas automaticamente em `settings.json` assim que o controle muda, sem botão de aplicar.
- **Guia:** guia prático com `SettingsExpander`/`SettingsCard` explicando os modos visuais (Clear, Blur, Acrylic e Liquid Glass), a bandeja do sistema com economia de memória ao fechar a janela no X e a segurança/restauração automática do Explorer.
- **Sobre:** versão, status do motor nativo (`PrismBar.Core.dll`/ABI) e da ponte XAML Diagnostics, modo ativo, link do repositório e caminho do `settings.json` com atalho para abrir a pasta.
- As alterações de aparência são aplicadas explicitamente em **Aplicar alterações** na página **Aparência** (ou restauradas com **Restaurar taskbar**); as alterações de comportamento são aplicadas e salvas automaticamente assim que o controle muda, e **Iniciar com o Windows** vale imediatamente no registro; mensagens de status aparecem em um `InfoBar` global. Fechar a janela a fecha de fato e libera sua árvore visual e memória (`Close()`, coleta do GC e trim do working set); o app continua na bandeja e o próximo clique no ícone recria a janela sob demanda.
- Configuração persistida: `%LOCALAPPDATA%\PrismBar\settings.json`.
- Exceções não tratadas na inicialização ou em callbacks do app são registradas em `%LOCALAPPDATA%\PrismBar\startup-crash.log` para diagnóstico.
- O Core é o único escritor do `settings.json` em tempo de execução; a escrita é atômica (`settings.json.tmp` → `FlushFileBuffers` → `MoveFileExW`).
- Se o arquivo estiver corrompido, o App preserva o original como `settings.invalid-<timestamp>.json` e recria os padrões.

Exemplo de `settings.json`:

```json
{
  "schemaVersion": 2,
  "activeMode": "default",
  "taskbar": {
    "monitorScope": "all",
    "tintColor": "#202020",
    "tintOpacity": 0.65,
    "blurRadius": 24
  },
  "liquidGlass": {
    "specularIntensity": 1.0,
    "trayCapsule": true
  },
  "behavior": {
    "applyOnStartup": true,
    "restoreOnExit": true,
    "followExplorerRestarts": true
  }
}
```

`behavior.restoreOnExit` é uma invariante de segurança e só aceita `true` (rejeitado pelo schema, pelo validador C# e pelo validador C++). O bloco `liquidGlass` é opcional em documentos `schemaVersion: 2` (arquivos antigos sem o bloco usam os padrões `specularIntensity = 1.0` e `trayCapsule = true`): `specularIntensity` aceita `0.0` a `1.0` e controla a borda orgânica, a lente convexa e o reflexo do ponteiro; `trayCapsule` ativa a cápsula flutuante secundária ao redor da bandeja/relógio. Arquivos `schemaVersion: 1` são migrados explicitamente na leitura (`transparent` → `clear`, `mica` → `blur`) em C# e C++; `blurRadius` permanece no contrato por compatibilidade, mas não é mais exposto na UI.

## Segurança e restauração

- **Transacional:** antes de aplicar um modo, o Engine restaura o modo anterior e limpa os snapshots. Se o novo modo falhar, faz rollback e tenta reaplicar o modo anterior.
- **Snapshots:** o `DwmTaskbarSurface` captura accent policy e system backdrop originais antes da primeira alteração e os restaura em `RestoreAll()`; para o Liquid Glass em Windows 11 22H2+ aplica `ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags de host-backdrop (`19`) para deixar a base da taskbar transparente sob a cápsula XAML.
- **Restauração garantida no encerramento:** `Engine::~Engine()` → `Shutdown()` → `RestoreAll()`; `CoreClient.Dispose()` chama `prism_core_restore_and_shutdown`; `AppHost.Shutdown()` é acionado por **Sair**, `ProcessExit` e `UnhandledException`.
- **Helper TAP isolado:** `PrismBar.XamlTap.dll` é compilado com CRT estático, só é injetado em builds Windows 11 (build ≥ 22000) via hook `WH_CALLWNDPROC` por thread da taskbar e mensagem registrada, e usa timeouts em todas as chamadas `SendMessageTimeoutW`. O helper fixa o módulo no Explorer e restaura integralmente o estado original — brushes, dimensões, margens, raios, alinhamentos, `IsHitTestVisible`, sombra de composição/`ThemeShadow`, `Opacity` e `Fill`/`Background` de indicadores e fundos nativos, remove todas as sobreposições injetadas (lente, reflexo, pílula, hover, cápsula da bandeja), revoga os handlers de ponteiro e hover, encerra o timer da animação (RAII) e remove os hooks de primeiro plano/minimização (`UnhookWinEvent`) — quando o modo muda, a taskbar é destruída ou o processo do App desaparece (`OpenProcess` + `RegisterWaitForSingleObject`), e registra diagnósticos em `%TEMP%\PrismBar.XamlTap.log`.
- **Sem alterações permanentes:** o IAT de `SetWindowCompositionAttribute` em `Taskbar.dll`, `Taskbar.View.dll` e `explorer.exe` só suprime chamadas para janelas de taskbar enquanto um efeito está ativo; ao restaurar, o helper pede ao Explorer que reaplique o visual original com `WM_DWMCOMPOSITIONCHANGED`.
- **Fronteira WinRT/XAML:** toda chamada WinRT/XAML deve passar por `guard_xaml_call()` (try/catch que converte `winrt::hresult_error` em `Status`); o helper TAP captura todas as exceções antes de retornar ao Explorer. O C ABI nunca deixa exceções cruzarem a fronteira.
- **Regras obrigatórias para contribuidores:** veja [`AGENTS.md`](AGENTS.md).

## Estado atual e próximos marcos

Já funcional:

- Contratos JSON + modelos C# + validação C++ equivalentes, com testes de schema e migração explícita de `schemaVersion` 1 → 2.
- `ITaskbarMode` / `TaskbarModeRegistry` com estratégias `default`, `clear`, `blur`, `acrylic`, `liquid-glass-light` e `liquid-glass-dark`.
- Caminho de compatibilidade DWM/User32 com snapshot, rollback e restauração garantida; fallback automático quando XAML Diagnostics não está disponível. O `ApplyFloatingBase` do `DwmTaskbarSurface` exige Windows 11 22H2+ (build 22621) para a base transparente do Liquid Glass e retorna `NotSupported` em builds anteriores.
- Helper TAP real com XAML Diagnostics, descoberta resiliente de `BackgroundFill`/`BackgroundStroke` restrita ao `TaskbarFrame` principal (ancestral com `TaskbarFrame` no nome de classe e sem `Thumbnail`/`Flyout`/`Popup`/`Menu`), `SolidColorBrush` transparente e receitas proporcionais de `AcrylicBrush` (`BackgroundSource::Backdrop`) que partem de zero (0% = apenas desfoque puro): **Blur** (Fosco Colorido Progressivo, `TintOpacity = opacidade × 0.65`, `TintLuminosityOpacity = opacidade × 0.55`, `BackgroundStroke` transparente), **Acrylic** (Vidro Cristalino, `TintOpacity = opacidade × 0.45`, `TintLuminosityOpacity = opacidade × 0.18`, `BackgroundStroke` superior iluminado de 1px branco/preto conforme o brilho da tinta) e **Liquid Glass (Claro/Escuro)** (tinta branca `#FFFFFF` ou `#0B0E14`, `TintOpacity` até 0.06/0.14 e `TintLuminosityOpacity` até 0.15/0.18, cápsula flutuante ultra-transparente com `RadiusX = RadiusY = Height / 2`, borda externa orgânica vertical de `1.25 px` em `LinearGradientBrush` no `Stroke` com 3 paradas (`#A8FFFFFF`/`#78FFFFFF` no topo, `#06FFFFFF` nas laterais e `#65FFFFFF`/`#45FFFFFF` na base conforme a variante clara/escura, escaladas pela Intensidade do Brilho Especular), lente convexa interna `#42FFFFFF` → `#00FFFFFF`, bisel interno sutil de `0.6 px` em `BackgroundStroke` com recuo de `1.8 px`, stroke diagonal invertido `#38000000` → `#85FFFFFF` e fill vertical `#2AFFFFFF` → `#18000000`, sombra suave via `DropShadow` de composição em `SpriteVisual` irmão atrás da cápsula com fallback `ThemeShadow` + `Translation(0, 0, 16)`, reflexo especular horizontal que acompanha o ponteiro suavizado, pílula de cristal interna no ícone ativo do `TaskListButton` identificado pelo estado visual `RunningIndicatorStates` `ActiveRunningIndicator` (com fallback para `CommonStates` `Active*`) — fundo `#42FFFFFF`/`#2EFFFFFF`, borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px`, brilho interno superior `#30FFFFFF`, raio `Height / 2`, deslizando com mola amortecida com estado (`PillSpringState`: `pillCurrentLeft`/`pillCurrentWidth`/`pillVelocityLeft`/`pillVelocityWidth` separados de `pillTargetLeft`/`pillTargetWidth`; ζ = `1.0`, ω = `23` rad/s, ~400 ms em ticks de ~16 ms a ~60 FPS na janela de controle top-level oculta com `SetTimer`/`KillTimer` RAII — `SetTimer` pedido a 8 ms porque o Windows arredonda `WM_TIMER` para ~15,6 ms no Explorer, com integração pelo delta real medido por QPC —, medição de alvo separada da aplicação visual no tick, exceto primeiro posicionamento e `Restore()`), stretch horizontal elástico proporcional à velocidade (até 6 px) durante o deslocamento, redirecionamento suave a partir da posição/velocidade intermediárias ao clicar em um terceiro app, limite de passo de 50 ms contra saltos por tick atrasado e parada automática do timer quando `|target − current| < 0,5 px` nos dois eixos —, neutralização profunda dos artefatos quadrados nativos do Windows 11 em `TaskListButton` e `ExperienceToggleButton` (varredura recursiva dos filhos visuais `Border`/`Rectangle`/`Grid` identificados como placa por nome `Background`/`Fill`/`Stroke`/`Focus`/`Selection`/`Highlight`/`Hover`/`Plate` ou por tamanho próximo ao botão, com snapshot de `Opacity`/`BorderThickness` e aplicação de `Opacity = 0`/`BorderThickness = 0`, `FocusVisualPrimaryThickness`/`FocusVisualSecondaryThickness = 0` no botão, pincéis transparentes e restauração dos valores locais originais, mantendo ícones, `IconSourceElement`, `ContentPresenter`, `TextBlock` e `RunningIndicator` visíveis com `Opacity = 1.0`, e hover translúcido injetado em `PointerEntered`/`PointerExited`), cápsula secundária flutuante na bandeja/relógio (`Height = ParentHeight - 4`, `Radius = Height / 2`, mesmo material/borda/lente, controlada por `liquidGlass.trayCapsule`), largura da cápsula principal medida pelos botões visíveis dentro do `TaskbarFrame` com padding de 12 px, refresh coalescido por mudanças na árvore visual e de primeiro plano/minimização via hooks `SetWinEventHook(EVENT_SYSTEM_FOREGROUND/EVENT_SYSTEM_MINIMIZESTART/EVENT_SYSTEM_MINIMIZEEND, ..., WINEVENT_OUTOFCONTEXT)` — que ignoram `Shell_TrayWnd`/`Shell_SecondaryTrayWnd`/`XamlExplorerHostIslandWindow`, apenas postam `WM_APP` para a thread da taskbar e agendam rechecagens one-shot em 30/90/160 ms, sendo removidos com `UnhookWinEvent` em `Restore()`/`WM_DESTROY`) e bloqueio temporário de `SetWindowCompositionAttribute`. Todas as sobreposições, handlers e propriedades alteradas são restaurados em `Restore()`. O log `%TEMP%\PrismBar.XamlTap.log` registra a quantidade de botões encontrados, `minLeft`/`maxRight`, a geometria da cápsula/pílula e, ao concluir cada deslizamento da pílula ativa, a linha `PillAnim start -> end (frames=N)`.
- Reaplicação automática após reinício do Explorer via `TaskbarCreated` quando `behavior.followExplorerRestarts` está ativo.
- Inicialização com o Windows pela opção **Iniciar com o Windows** em **Comportamento**, registrando/removendo o `PrismBar.exe` atual em `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` sem alterar o `settings.json`.
- IPC em memória tipado (`prismbar.ipc/1`), C ABI estável (`PrismBar.Core.dll`) e eventos `stateChanged`/`error`.
- Shell WinUI 3 com ícone de bandeja Win32 nativo e janela de configurações no estilo do Windows 11 (Mica, `NavigationView` com páginas **Início**, **Aparência**, **Comportamento**, **Guia** e **Sobre** e histórico do botão **Voltar**, cards `SettingsCard`/`SettingsExpander` do CommunityToolkit, atalhos de modo em um clique na página inicial, pré-visualização ao vivo com cápsula/óptica do Liquid Glass, `ColorPicker`, paleta rápida, opacidade com percentual, controles Liquid-Glass-only de Intensidade do Brilho Especular e Cápsula na Bandeja/Relógio, comportamento/escopo de monitores, guia de uso e diagnóstico do motor), além da recuperação de `settings.json` inválido.
- Testes nativos e .NET, scripts de build/empacotamento e CI.

Limitações conhecidas:

- O helper mantém um TAP por processo do Explorer, associado à thread da taskbar onde foi inicializado; monitores com threads de taskbar separadas usam o caminho DWM para a tinta enquanto o XAML cobre a árvore acompanhada.
- Testes de integração com o Explorer real não rodam na CI; o protocolo, os modos e o engine são cobertos por testes unitários com fakes. A validação visual deve ser feita em VM Windows 11.
- `blurRadius` continua no schema por compatibilidade, mas não é usado pelos modos atuais.
- O Liquid Glass depende do protocolo XAML TAP versão 3 e do caminho DWM transparente do Windows 11 22H2+ (build 22621+); sem a ponte XAML ele usa o fallback DWM `ACCENT_ENABLE_ACRYLICBLURBEHIND` com a tinta da variante, e em builds anteriores a 22H2 o modo retorna `NotSupported` e faz rollback.
- Como o helper fica fixado no Explorer até ele reiniciar, uma atualização de `PrismBar.XamlTap.dll` (incluindo a mudança para o protocolo 3) só é carregada depois de reiniciar o `explorer.exe`.

Próximos marcos: assinatura Authenticode do executável e do instalador, MSIX, suporte XAML dedicado a múltiplas threads de taskbar/monitores secundários e testes de integração com Explorer real em VM.

## Licença

O PrismBar é software livre e gratuito, distribuído sob a **GNU General Public License v3.0 (GPL-3.0)**. Copyright (C) 2026 otavioxzzz. O texto completo da licença está em [`LICENSE`](LICENSE).

## Documentação

- [`docs/architecture.md`](docs/architecture.md) — decisões de arquitetura, ciclo de vida, ameaças e extensibilidade.
- [`docs/ipc-protocol.md`](docs/ipc-protocol.md) — envelopes, comandos, eventos, erros e exemplos.
- [`docs/adr/0001-single-app-in-memory-ipc.md`](docs/adr/0001-single-app-in-memory-ipc.md) — por que aplicativo único + IPC em memória.
- [`AGENTS.md`](AGENTS.md) — regras rígidas de arquitetura e contribuição.
