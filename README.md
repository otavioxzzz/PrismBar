<div align="center">

<img src="src/PrismBar.App/Assets/PrismBar.png" width="96" alt="PrismBar" />

# PrismBar

**Personalize a barra de tarefas do Windows 11 com Liquid Glass (estilo iOS), Acrylic, Blur e transparência nativa em C++20 e WinUI 3.**

[![Release](https://img.shields.io/github/v/release/otavioxzzz/PrismBar?style=flat-square&label=Release&color=7C5CFF)](https://github.com/otavioxzzz/PrismBar/releases/latest)
[![CI Build](https://img.shields.io/github/actions/workflow/status/otavioxzzz/PrismBar/ci.yml?branch=main&style=flat-square&label=CI%20Build)](https://github.com/otavioxzzz/PrismBar/actions/workflows/ci.yml)
[![License](https://img.shields.io/github/license/otavioxzzz/PrismBar?style=flat-square&label=License&color=3B82F6)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows%2011%20x64-0078D4?style=flat-square&logo=windows11&logoColor=white)](#instalação-rápida)
[![.NET 8](https://img.shields.io/badge/.NET-8.0-512BD4?style=flat-square&logo=dotnet&logoColor=white)](https://dotnet.microsoft.com/)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)](https://isocpp.org/)

[Baixar v0.1.1](https://github.com/otavioxzzz/PrismBar/releases/tag/v0.1.1) · [Recursos](#destaques-e-modos-visuais) · [Instalação](#instalação-rápida) · [Arquitetura](docs/architecture.md) · [Reportar Bug](https://github.com/otavioxzzz/PrismBar/issues/new)

</div>

<p align="center">
  <img src="docs/images/ui-appearance.png" alt="Janela de configurações do PrismBar em WinUI 3 na página Aparência" width="760" />
  <br />
  <sub><b>Interface Windows 11 Settings</b> — página Aparência com pré-visualização ao vivo do Liquid Glass.</sub>
</p>

<p align="center">
  <img src="docs/images/taskbar-liquid-glass.png" alt="Barra de tarefas do Windows 11 com Liquid Glass, cápsula flutuante, pílula ativa e cápsula na bandeja" width="100%" />
  <br />
  <sub><b>Liquid Glass (Escuro) em execução</b> — cápsula flutuante dinâmica, pílula ativa com física de mola e cápsula na bandeja/relógio.</sub>
</p>

## Destaques e Modos Visuais

- **Liquid Glass 2.0 (Claro e Escuro):** cápsula flutuante dinâmica ao redor dos ícones com `RadiusX = RadiusY = Height / 2`, borda externa orgânica vertical de `1.25 px`, lente convexa interna, reflexo especular que acompanha o ponteiro e **bisel duplo 3D** (borda externa + bisel interno sutil de `0.6 px` com stroke diagonal invertido e fundo vertical). A camada **vibrance** adiciona um `SpriteVisual` irmão atrás da cápsula com gradiente diagonal magenta/ciano/violeta (fallback seguro para o `AcrylicBrush` se a composição for restrita), a **refração lateral** aplica faixas de `8 px` nas bordas curvas da cápsula e da bandeja/relógio, os **micro brilhos especulares** iluminam os arcos superior-esquerdo e inferior-direito da cápsula, da pílula ativa e da bandeja, e o **brilho de profundidade** acompanha o ponteiro com atenuação vertical suave.
- **Pílula ativa com física de mola:** o destaque do aplicativo ativo é uma pílula de cristal interna que desliza entre os ícones com mola amortecida com estado (`ζ = 1.0`, `ω = 23 rad/s`, ~400 ms em ticks de ~16 ms a ~60 FPS), stretch elástico de até `6 px` proporcional à velocidade, medição de alvo separada do tick, redirecionamento contínuo e parada em `0,5 px`.
- **Acabamento do Liquid Glass:** cápsula secundária na bandeja/relógio (`Height = ParentHeight - 4`), detectada também no ramo paralelo `SystemTrayFrame` do Windows 11 24H2 (ícones, chevron e relógio), sombra suave via `DropShadow` (fallback `ThemeShadow`), integração dos ícones com elevação de contato `Translation(0, 0, 8)` e `ThemeShadow` isolado nos `TaskListButton`/`ExperienceToggleButton`, neutralização profunda dos fundos quadrados nativos mantendo ícones e `RunningIndicator` visíveis (agora suavizados com opacidade `0,82`), e slider de **Intensidade do Brilho Especular** (`0–100%`).
- **Modos clássicos:** `Clear`, `Blur` (Fosco Colorido Progressivo), `Acrylic` (Vidro Cristalino) e `Default`, com cor da tinta, paleta rápida e opacidade ajustáveis na interface.
- **Aplicativo único e seguro:** um só `PrismBar.exe` WinUI 3 residente na bandeja, motor nativo C++20 em processo via C ABI, IPC tipado em memória e restauração garantida da taskbar.

| Modo | Visual | Cápsula flutuante | Bisel duplo 3D | Pílula ativa + mola | Tinta / escala por opacidade |
| --- | --- | --- | --- | --- | --- |
| **Default** | Aparência original do Windows 11 | — | — | — | — |
| **Clear** | Fundo totalmente transparente | — | — | — | Suporta cor da tinta |
| **Blur** | Fosco colorido progressivo | — | — | — | `TintOpacity = opacidade × 0.65` · `TintLuminosityOpacity = opacidade × 0.55` · sem borda |
| **Acrylic** | Vidro cristalino translúcido | — | — | — | `TintOpacity = opacidade × 0.45` · `TintLuminosityOpacity = opacidade × 0.18` · brilho superior de `1 px` |
| **Liquid Glass (Claro)** | Vidro óptico ultra-transparente inspirado no iOS | **Sim** — dinâmica, `DropShadow`/`ThemeShadow` | **Sim** — externo `1.25 px` + interno `0.6 px` | **Sim** — pílula `#42FFFFFF`, borda `1.15 px`, brilho superior `#30FFFFFF`, mola amortecida | `#FFFFFF` · `TintOpacity = opacidade × 0.06` · `TintLuminosityOpacity = opacidade × 0.15` |
| **Liquid Glass (Escuro)** | Vidro óptico ultra-transparente (variante escura) | **Sim** — dinâmica, `DropShadow`/`ThemeShadow` | **Sim** — externo `1.25 px` + interno `0.6 px` | **Sim** — pílula `#2EFFFFFF`, borda `1.15 px`, brilho superior `#30FFFFFF`, mola amortecida | `#0B0E14` · `TintOpacity = opacidade × 0.14` · `TintLuminosityOpacity = opacidade × 0.18` |

<details>
<summary><b>Receita óptica do Liquid Glass (protocolo XAML TAP v3)</b></summary>

- **Cápsula principal:** largura medida pelos botões visíveis dentro do `TaskbarFrame` com padding de `12 px`, `RadiusX = RadiusY = Height / 2` e sombra suave via `DropShadow` de composição em `SpriteVisual` irmão atrás da cápsula (fallback `ThemeShadow` + `Translation(0, 0, 16)`).
- **Borda externa orgânica:** `1.25 px` em `LinearGradientBrush` no `Stroke` com 3 paradas — topo `#A8FFFFFF` (claro) / `#78FFFFFF` (escuro), laterais `#06FFFFFF`, base `#65FFFFFF` (claro) / `#45FFFFFF` (escuro) — escalada pela **Intensidade do Brilho Especular** (`liquidGlass.specularIntensity`).
- **Lente convexa e reflexo:** lente interna `#42FFFFFF → #00FFFFFF` e reflexo especular horizontal que acompanha o ponteiro suavizado sobre o vidro.
- **Vibrance (2.0):** `SpriteVisual` irmão atrás da cápsula, recortado pela geometria arredondada, com `CompositionLinearGradientBrush` diagonal (`#24FF8AD8 → #145FC8FF → #1C7C6CFF` no claro; `#2CFF6BCB → #1C50C8FF → #247C5CFF` no escuro); qualquer falha remove a camada e mantém o `AcrylicBrush` puro.
- **Refração lateral (2.0):** faixas de `8 px` em gradientes horizontais nas bordas esquerda/direita da cápsula e da bandeja/relógio (`#3AFFFFFF`/`#30FFFFFF` à esquerda e `#2AFFFFFF`/`#24FFFFFF` à direita, com pico no aro e decaimento até transparente), escaladas pela intensidade especular.
- **Micro brilhos e profundidade (2.0):** glints finos rotacionados `-45°` nos arcos superior-esquerdo (`#E6FFFFFF`) e inferior-direito (`#A8FFFFFF`) da cápsula, da pílula ativa e da bandeja/relógio; brilho de profundidade central com pico `#28FFFFFF` que segue o ponteiro horizontalmente e é atenuado verticalmente (`1 - 0.45 × |2y - 1|`).
- **Integração dos ícones (2.0):** `TaskListButton`/`ExperienceToggleButton` recebem `Translation(0, 0, 8)` e `ThemeShadow` isolado (com snapshot e restauração), e os `RunningIndicator` são suavizados com opacidade `0,82`.
- **Bisel interno:** `0.6 px` em `BackgroundStroke` com recuo de `1.8 px` (`Width/Height - 3.6`), stroke diagonal invertido `#38000000 → #85FFFFFF` e fill vertical `#2AFFFFFF → #18000000`.
- **Pílula ativa:** fundo `#42FFFFFF` (claro) / `#2EFFFFFF` (escuro), borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px`, brilho interno superior `#30FFFFFF` e raio `Height / 2`; identificada pelo estado visual `RunningIndicatorStates` `ActiveRunningIndicator` (fallback `CommonStates` `Active*`).
- **Mola da pílula:** `PillSpringState` (`pillCurrentLeft`/`pillCurrentWidth`/`pillVelocityLeft`/`pillVelocityWidth` separados de `pillTargetLeft`/`pillTargetWidth`), `ζ = 1.0`, `ω = 23 rad/s`, ~400 ms em ticks de ~16 ms (~60 FPS) na janela de controle top-level oculta com `SetTimer`/`KillTimer` RAII (`SetTimer` pedido a 8 ms; o Windows arredonda `WM_TIMER` para ~15,6 ms no Explorer; integração pelo delta real medido por QPC), stretch horizontal elástico de até `6 px` proporcional à velocidade, redirecionamento suave a partir de posição/velocidade intermediárias, limite de passo de `50 ms` e parada automática quando `|target − current| < 0,5 px` nos dois eixos.
- **Cápsula da bandeja/relógio:** `Height = ParentHeight - 4`, `Radius = Height / 2`, mesmo material/borda/lente, controlada por `liquidGlass.trayCapsule`. A descoberta parte da raiz visual da taskbar (`FindMainTaskbarRoot`) para alcançar o ramo paralelo `SystemTrayFrame` do Windows 11 24H2, mede `ChevronIconView`, `OmniButton` (rede/som/vídeo) e relógio com `TransformToVisual`, ignora `ShowDesktop` e aplica padding horizontal de `10 px` por lado.
- **Neutralização dos fundos nativos:** placas `Border`/`Rectangle`/`Grid` de `TaskListButton` e `ExperienceToggleButton` recebem `Opacity = 0`, `BorderThickness = 0` e `FocusVisualPrimaryThickness`/`FocusVisualSecondaryThickness = 0` (com snapshot e restauração dos valores locais), mantendo ícones/`IconSourceElement`/`ContentPresenter`/`TextBlock`/`RunningIndicator` visíveis (`Opacity = 1.0`) e hover translúcido injetado em `PointerEntered`/`PointerExited`.
- **Base DWM:** `ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags de host-backdrop (`19`) em Windows 11 22H2+ (build 22621+) para deixar a base transparente sob a cápsula; sem a ponte XAML, o modo usa o fallback DWM `ACCENT_ENABLE_ACRYLICBLURBEHIND`.

</details>

## Instalação Rápida

> **Requisitos:** Windows 11 x64. O modo Liquid Glass depende do Windows 11 22H2+ (build 22621+) para a base DWM transparente; em builds anteriores o modo faz rollback seguro. O aplicativo é autossuficiente (runtime .NET 8 / WinUI 3 incluído no pacote).

<p align="center">
  <a href="https://github.com/otavioxzzz/PrismBar/releases/download/v0.1.1/PrismBar-0.1.1-win-x64-Setup.exe">
    <img src="https://img.shields.io/badge/Instalador%20recomendado-Baixar%20Setup.exe-7C5CFF?style=for-the-badge&logo=windows11&logoColor=white" alt="Baixar PrismBar-0.1.1-win-x64-Setup.exe" />
  </a>
  <a href="https://github.com/otavioxzzz/PrismBar/releases/download/v0.1.1/PrismBar-0.1.1-win-x64.zip">
    <img src="https://img.shields.io/badge/Vers%C3%A3o%20port%C3%A1til-Baixar%20.zip-2EA043?style=for-the-badge&logo=windows11&logoColor=white" alt="Baixar PrismBar-0.1.1-win-x64.zip" />
  </a>
</p>

1. Baixe o instalador recomendado **[`PrismBar-0.1.1-win-x64-Setup.exe`](https://github.com/otavioxzzz/PrismBar/releases/download/v0.1.1/PrismBar-0.1.1-win-x64-Setup.exe)** (ou acesse a página de [**Releases**](https://github.com/otavioxzzz/PrismBar/releases)).
2. Execute o instalador: interface em português (pt-BR), **tema escuro moderno do Windows 11**, licença GPL-3.0 exibida na instalação, encerramento seguro de instâncias abertas do `PrismBar.exe` antes de instalar ou atualizar, atalho no Menu Iniciar e opção de iniciar o PrismBar ao concluir.
3. Alternativamente, baixe a versão portátil **[`PrismBar-0.1.1-win-x64.zip`](https://github.com/otavioxzzz/PrismBar/releases/download/v0.1.1/PrismBar-0.1.1-win-x64.zip)**, descompacte em qualquer pasta e execute `PrismBar.exe` (o `LICENSE` acompanha o pacote).
4. Verifique a integridade do download: cada arquivo possui um `.sha256` correspondente na release.

**Hashes SHA-256 da v0.1.1:**

| Arquivo | SHA-256 |
| --- | --- |
| `PrismBar-0.1.1-win-x64-Setup.exe` | `8a95f30ddfe67179f11f80f71f4a853502f7941bc7108a20247e417436753262` |
| `PrismBar-0.1.1-win-x64.zip` | `0eaef42504435375561c67d6ae08e59a3159724e99134bdc60ac5e7311bae155` |

```powershell
Get-FileHash .\PrismBar-0.1.1-win-x64-Setup.exe -Algorithm SHA256
Get-Content .\PrismBar-0.1.1-win-x64-Setup.exe.sha256
```

Os dois hashes devem ser idênticos. Para o ZIP portátil, substitua o nome do arquivo por `PrismBar-0.1.1-win-x64.zip`. O PrismBar é gratuito e de código aberto, distribuído sob a [GNU GPL-3.0](#licença).

## Segurança e Proteção do Explorer

- **Processo único, sem Launcher:** `src/PrismBar.App` é o único executável de UI (WinUI 3 / .NET 8) e hospeda a janela de configurações; o motor C++20 (`PrismBar.Core.dll`) roda em processo via C ABI estreita (`prism_core_api.h`), sem broker residente, `.ini` ou chaves de registro legadas.
- **Fronteira WinRT/XAML guardada:** toda chamada WinRT/XAML passa por `guard_xaml_call()` (try/catch que converte `winrt::hresult_error` e `std::exception` em `Status`); o C ABI e os callbacks nativos nunca deixam exceções cruzar a fronteira do Explorer.
- **Fail-closed:** se a ponte XAML Diagnostics não estiver disponível, verificada ou falhar, o modo não tenta manipular XAML: registra diagnóstico e degrada com segurança para o caminho DWM ou para o modo `default`.
- **Helper TAP isolado e com RAII:** `PrismBar.XamlTap.dll` tem CRT estático, é injetado apenas em Windows 11 (build ≥ 22000) via hook `WH_CALLWNDPROC` por thread da taskbar e usa `SendMessageTimeoutW` com timeout em todas as chamadas; a descoberta de `BackgroundFill`/`BackgroundStroke` é resiliente e restrita ao `TaskbarFrame` principal (ignora miniaturas, flyouts, popups e menus), sem offsets fixos de memória.
- **Snapshots e idempotência:** `DwmTaskbarSurface` captura accent policy e system backdrop originais antes da primeira alteração de cada janela e os restaura em `RestoreAll()` (`noexcept` e idempotente). `Engine::Apply()` restaura o modo anterior antes de aplicar o novo e faz rollback em caso de falha; se a persistência falhar, o Core reaplica as configurações anteriores.
- **`restoreOnExit` sempre `true`:** invariante de segurança imposta pelo schema, pelo validador C# e pelo validador C++; não há opção de UI, comando IPC ou caminho de código que permita desativar a restauração.
- **Sem alterações permanentes:** o IAT de `SetWindowCompositionAttribute` em `Taskbar.dll`, `Taskbar.View.dll` e `explorer.exe` só suprime chamadas para janelas de taskbar enquanto um efeito está ativo; ao restaurar, o helper pede ao Explorer que reaplique o visual original com `WM_DWMCOMPOSITIONCHANGED`. Nada é gravado em arquivos do sistema, binários do Explorer ou registro além das configurações do próprio usuário.

**Restauração automática em 4 camadas:**

1. **`AppHost.Shutdown()`** — acionado em **Sair**, `ProcessExit`, `UnhandledException` e fechamento forçado da janela.
2. **`CoreClient.Dispose()`** — chama `prism_core_restore_and_shutdown`.
3. **C ABI** — `prism_core_restore_and_shutdown` e `prism_core_destroy` restauram e liberam o runtime.
4. **`Engine` + superfícies** — `Engine::~Engine()` → `Shutdown()` → `DeactivateLocked()` → `RestoreAll()`; o helper TAP também executa `Restore()` e `DwmTaskbarSurface::RestoreAll()` é sempre chamado.

Ao reiniciar o `explorer.exe`, o App recebe `TaskbarCreated` e reaplica o modo ativo quando `followExplorerRestarts` está habilitado. O helper TAP ainda acompanha o processo do App (`OpenProcess` + `RegisterWaitForSingleObject`), restaura brushes, dimensões, sombras, `Opacity`, `Fill`/`Background`, remove sobreposições e handlers de ponteiro/hover, encerra o timer de animação (RAII) e remove os hooks `SetWinEventHook` (`UnhookWinEvent`) quando o modo muda, a taskbar é destruída ou o App termina. Regras obrigatórias para contribuidores: [`AGENTS.md`](AGENTS.md).

## Arquitetura

```text
┌──────────────────────────────────────────────────────────────────────┐
│ PrismBar.App (.NET 8 / WinUI 3, processo único)                      │
│  Program → AppHost → TrayIcon (Win32) + MainWindow (configurações)   │
│                         │                                            │
│                 CoreClient (P/Invoke C ABI)                          │
└─────────────────────────┼────────────────────────────────────────────┘
                          │ prism_core_ipc_send (envelope JSON tipado)
                          ▼
┌──────────────────────────────────────────────────────────────────────┐
│ PrismBar.Core.dll (C++20, em processo)                               │
│  CoreRuntime ── InMemoryIpcBus ── comandos: ping/getState/           │
│       │                           applySettings/restore              │
│       ├── Engine (transacional: restore antes de aplicar, rollback)  │
│       │      └── TaskbarModeRegistry                                 │
│       │             ├── default / clear / blur / acrylic             │
│       │             ├── liquid-glass-light / liquid-glass-dark       │
│       │             └── ITaskbarMode (plugins/estratégias)           │
│       ├── DwmTaskbarSurface (snapshot + restore de accent/backdrop)  │
│       └── XamlDiagnosticsBridge (guarda obrigatória WinRT/XAML)      │
└─────────────────────────┴────────────────────────────────────────────┘
                          │ controle por FindWindowExW/SendMessageTimeout
                          ▼
        explorer.exe (Shell_TrayWnd / Shell_SecondaryTrayWnd)
          └── PrismBar.XamlTap.dll (TAP XAML Diagnostics + IAT SWCA)
```

| Componente | Papel |
| --- | --- |
| `src/PrismBar.App` | Aplicativo único WinUI 3 / .NET 8 residente na bandeja, com janela de configurações, bandeja Win32 nativa e `CoreClient` (P/Invoke C ABI). |
| `src/PrismBar.Core` | Motor nativo C++20 (`PrismBar.Core.dll`): estratégias `ITaskbarMode`/`TaskbarModeRegistry`, `Engine` transacional, `DwmTaskbarSurface`, validação/persistência atômica de `settings.json`, IPC em memória (`prismbar.ipc/1`) e `XamlDiagnosticsBridge`. |
| `src/PrismBar.Core/xaml_tap` | Helper TAP (`PrismBar.XamlTap.dll`) carregado no Explorer: XAML Diagnostics, `LiquidGlassRenderer`/`CapsuleLayout`/`PillLayout`/`SpringCurve`, bloqueio temporário de `SetWindowCompositionAttribute` e restauração completa em `Restore()`. |
| `src/PrismBar.Contracts` | Fonte da verdade dos contratos: JSON Schemas (`settings`, `modes`, `ipc`), `settings.default.json` e modelos C# tipados. |
| `tests/` | 61 testes nativos (Catch2) para settings/migração, registry, engine/rollback, IPC e protocolo do helper TAP; 34 testes .NET (xUnit + JsonSchema.Net) para contratos, schemas e validação. |
| `installer/` | `build.ps1` (build nativo + testes + publish do App + cópia do Core e helper TAP), `package.ps1` (ZIP portátil + SHA-256), `PrismBar.iss` (instalador Inno Setup pt-BR com tema escuro nativo do Windows 11) e `package-setup.ps1` (Setup.exe + SHA-256). |
| `docs/` | Arquitetura, protocolo IPC e ADR sobre o modelo de aplicativo único com IPC em memória. |
| `.github/workflows/` | CI no Windows (build/testes nativos, testes de contratos e build do App) e `release.yml` (build e publicação automática da GitHub Release ao receber tags `v*`). |

<details>
<summary><b>Estrutura do projeto</b></summary>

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
│   ├── images/
│   │   ├── taskbar-liquid-glass.png
│   │   └── ui-appearance.png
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

</details>

### Fluxo de dados

1. O App carrega/cria `%LOCALAPPDATA%\PrismBar\settings.json` e inicializa o Core via C ABI.
2. O Core valida o arquivo contra o contrato e aplica o modo inicial quando `behavior.applyOnStartup` é `true`.
3. O usuário escolhe modos e ajustes na janela de configurações; o App envia `applySettings` pelo `CoreClient`.
4. O Core valida, restaura o modo anterior, aplica o novo modo de forma transacional, persiste o arquivo atomicamente e emite eventos `stateChanged`/`error`.
5. Ao sair ou em falha, o App chama `prism_core_restore_and_shutdown` e o destruidor do Core restaura a taskbar como camada extra de garantia.

## Como Compilar e Testar (Para Desenvolvedores)

**Requisitos:** Windows 11 x64 · Visual Studio 2022 17.10+ com workload **Desenvolvimento para Desktop com C++**, MSVC v143 e **Windows 11 SDK 10.0.26100** · CMake 3.29+ · vcpkg com `VCPKG_ROOT` definido (modo manifesto: `wil`, `nlohmann-json`, `cppwinrt`, `catch2`) · .NET 8 SDK (`global.json` fixa 8.0.x) · PowerShell 7+ · Inno Setup 6.6+ (o `package-setup.ps1` instala via `winget` se necessário).

```powershell
# Build completo: Core nativo + testes + publish do App + empacotamento
pwsh installer/build.ps1 -Configuration Release
pwsh installer/package.ps1 -Version 0.1.1
pwsh installer/package-setup.ps1 -Version 0.1.1

# Testes individuais
ctest --preset windows-x64-release                 # 61 testes Catch2
dotnet test tests/PrismBar.Contracts.Tests/PrismBar.Contracts.Tests.csproj -c Release   # 34 testes xUnit
dotnet build src/PrismBar.App/PrismBar.App.csproj -c Release -p:Platform=x64
```

Saídas em `artifacts/`: `PrismBar-0.1.1-win-x64.zip` e `PrismBar-0.1.1-win-x64-Setup.exe`, cada um com seu arquivo `.sha256` ao lado. O workflow [`release.yml`](.github/workflows/release.yml) executa o pipeline inteiro ao receber uma tag `v*` e publica a GitHub Release. Para o build nativo isolado:

```powershell
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release
ctest --preset windows-x64-release
```

<details>
<summary><b>Preparar o vcpkg na primeira vez</b></summary>

```powershell
git clone https://github.com/microsoft/vcpkg "$env:USERPROFILE\vcpkg"
& "$env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat"
$env:VCPKG_ROOT = "$env:USERPROFILE\vcpkg"
```

</details>

Opções úteis do `installer/build.ps1`: `-Configuration Debug`, `-SkipNative`, `-SkipManaged` e `-SkipTests`. Detalhes de build, empacotamento e instalador em [`installer/README.md`](installer/README.md); decisões de arquitetura em [`docs/architecture.md`](docs/architecture.md).

## Execução e Configuração

- **Interface (WinUI 3, visual Windows 11):** backdrop Mica, barra de título personalizada com botão **Voltar** e `NavigationView` com as páginas **Início**, **Aparência**, **Comportamento**, **Guia** e **Sobre**.
  - **Início:** status do motor C++ e da ponte XAML Diagnostics, atalhos em um clique para **Clear**, **Blur**, **Acrylic**, **Liquid Glass (Claro)** e **Liquid Glass (Escuro)** e botões **Configurar Aparência** / **Restaurar Barra**.
  - **Aparência:** pré-visualização ao vivo, seleção dos 6 modos, cor da tinta (`ColorPicker` + paleta rápida **Vidro Escuro**, **Gelo**, **Prisma Roxo**, **Azul Meia-Noite**), slider de **Opacidade e intensidade** e card **Acabamento do Liquid Glass** (Intensidade do Brilho Especular `0–100%` e toggle **Cápsula na Bandeja/Relógio**), com **Aplicar alterações** e **Restaurar taskbar**.
  - **Comportamento:** **Iniciar com o Windows** (aplicado imediatamente em `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` apontando para o `PrismBar.exe` atual, com reversão segura do toggle em falha), **Aplicar ao iniciar**, **Seguir reinícios do Explorer**, **Restaurar ao sair** (somente leitura, sempre ativo) e escopo de monitores (**Todos os monitores** ou **Somente o monitor principal**); alterações aplicadas e salvas automaticamente.
  - **Guia** e **Sobre:** orientações de uso, versão, status do motor nativo (`PrismBar.Core.dll`/ABI) e da ponte XAML, modo ativo, link do repositório e caminho do `settings.json`.
- **Bandeja do sistema:** o app abre a janela de configurações ao iniciar e permanece na bandeja; duplo clique no ícone abre/recria as configurações e o botão direito oferece **Abrir configurações**, **Restaurar taskbar** e **Sair**. Fechar a janela (X) libera árvore visual e memória (`Close()`, coleta do GC e trim do working set) e o próximo clique recria a janela sob demanda.
- **Persistência:** `%LOCALAPPDATA%\PrismBar\settings.json`; o Core é o único escritor em runtime e grava atomicamente (`settings.json.tmp` → `FlushFileBuffers` → `MoveFileExW`). Arquivo corrompido é preservado como `settings.invalid-<timestamp>.json` e os padrões são recriados. Exceções não tratadas são registradas em `%LOCALAPPDATA%\PrismBar\startup-crash.log`.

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

`behavior.restoreOnExit` é uma invariante de segurança e só aceita `true`. O bloco `liquidGlass` é opcional em documentos `schemaVersion: 2` (padrões `specularIntensity = 1.0`, `trayCapsule = true`); `specularIntensity` aceita `0.0` a `1.0` e controla a borda orgânica, a lente convexa e o reflexo do ponteiro; `trayCapsule` ativa a cápsula flutuante secundária na bandeja/relógio. Arquivos `schemaVersion: 1` são migrados explicitamente na leitura (`transparent` → `clear`, `mica` → `blur`) em C# e C++; `blurRadius` permanece no contrato por compatibilidade, mas não é exposto na UI nem usado pelos modos atuais.

## Estado Atual e Limitações

**Implementado:**

- Contratos JSON + modelos C# + validação C++ equivalentes, com testes de schema e migração explícita de `schemaVersion` 1 → 2.
- `ITaskbarMode` / `TaskbarModeRegistry` com estratégias `default`, `clear`, `blur`, `acrylic`, `liquid-glass-light` e `liquid-glass-dark`; `Engine` transacional com restore-before-apply e rollback.
- Caminho DWM/User32 com snapshot, rollback e restauração garantida; fallback automático quando XAML Diagnostics não está disponível. `ApplyFloatingBase` exige Windows 11 22H2+ (build 22621) e retorna `NotSupported` em builds anteriores.
- Helper TAP real (protocolo XAML TAP v3) com XAML Diagnostics, descoberta resiliente restrita ao `TaskbarFrame` principal, receitas proporcionais de `AcrylicBrush` a partir de 0% (apenas desfoque puro), `LiquidGlassRenderer`/`CapsuleLayout`/`PillLayout`/`SpringCurve`, animação da pílula em janela de controle top-level oculta, refresh coalescido e hooks `SetWinEventHook` (`EVENT_SYSTEM_FOREGROUND`/`MINIMIZESTART`/`MINIMIZEEND`, one-shot em 30/90/160 ms, removidos em `Restore()`/`WM_DESTROY`), bloqueio temporário de `SetWindowCompositionAttribute` e restauração integral das propriedades/sobreposições/handlers. Diagnósticos em `%TEMP%\PrismBar.XamlTap.log` (botões, `minLeft`/`maxRight`, geometria da cápsula/pílula e `PillAnim start -> end (frames=N)`).
- Reaplicação automática após reinício do Explorer via `TaskbarCreated` (`behavior.followExplorerRestarts`).
- Inicialização com o Windows via `HKCU\...\Run` sem alterar o `settings.json`.
- IPC em memória tipado (`prismbar.ipc/1`), C ABI estável (`PrismBar.Core.dll`) e eventos `stateChanged`/`error`.
- Shell WinUI 3 com bandeja, recuperação de `settings.json` inválido, testes nativos e .NET, scripts de build/empacotamento e CI/release.

**Limitações conhecidas:**

- O helper mantém um TAP por processo do Explorer, associado à thread da taskbar onde foi inicializado; monitores com threads de taskbar separadas usam o caminho DWM para a tinta enquanto o XAML cobre a árvore acompanhada.
- Testes de integração com o `explorer.exe` real não rodam na CI; o protocolo, os modos e o engine são cobertos por testes unitários com fakes. A validação visual deve ser feita em VM Windows 11.
- O Liquid Glass depende do protocolo XAML TAP v3 e do caminho DWM transparente do Windows 11 22H2+ (build 22621+); sem a ponte XAML usa o fallback DWM `ACCENT_ENABLE_ACRYLICBLURBEHIND` com a tinta da variante, e em builds anteriores a 22H2 retorna `NotSupported` e faz rollback.
- Como o helper fica fixado no Explorer até ele reiniciar, uma atualização de `PrismBar.XamlTap.dll` só é carregada depois de reiniciar o `explorer.exe`.
- `blurRadius` continua no schema por compatibilidade, mas não é usado pelos modos atuais.

**Próximos marcos:** assinatura Authenticode do executável e do instalador, MSIX, suporte XAML dedicado a múltiplas threads de taskbar/monitores secundários e testes de integração com o Explorer real em VM.

## Documentação

- [`docs/architecture.md`](docs/architecture.md) — decisões de arquitetura, ciclo de vida, ameaças e extensibilidade.
- [`docs/ipc-protocol.md`](docs/ipc-protocol.md) — envelopes, comandos, eventos, erros e exemplos.
- [`docs/adr/0001-single-app-in-memory-ipc.md`](docs/adr/0001-single-app-in-memory-ipc.md) — por que aplicativo único + IPC em memória.
- [`installer/README.md`](installer/README.md) — build, empacotamento e instalador.
- [`AGENTS.md`](AGENTS.md) — regras obrigatórias de arquitetura e contribuição.

## Licença

O PrismBar é software livre e gratuito, distribuído sob a **GNU General Public License v3.0 (GPL-3.0)**. Copyright (C) 2026 otavioxzzz. O texto completo da licença está em [`LICENSE`](LICENSE).
