# Arquitetura do PrismBar

## 1. Objetivos e não-objetivos

**Objetivos**

- Um único aplicativo de UI (WinUI 3 / .NET 8) residente na bandeja, sem Launcher separado.
- Motor nativo C++20 carregado no processo do App, com estratégias de modo plugáveis (`ITaskbarMode`).
- Configuração tipada em `settings.json`, com contrato JSON compartilhado e validação dos dois lados.
- Comunicação App ↔ Core por IPC em memória, orientada a comandos e eventos, sem polling e sem `.ini`.
- Restauração da taskbar garantida em troca de modo, falha, saída normal, exceção não tratada e destruição do objeto nativo.
- Fronteira explícita e fail-closed para qualquer chamada WinRT/XAML destinada ao Explorer.

**Não-objetivos deste marco**

- Suporte XAML dedicado a múltiplas threads de taskbar/monitores secundários (o caminho DWM cobre a tinta de todas as janelas; evolução futura).
- Empacotamento MSIX/WiX assinado (o script atual gera um ZIP portátil).
- Suporte a arquiteturas diferentes de x64 no CI (o projeto declara `x64` e `ARM64`, mas os presets e scripts focam x64).

## 2. Modelo de processo

```text
PrismBar.exe (único processo de UI, WinUI 3 / .NET 8)
 ├─ Program.Main            mutex de instância única + Application.Start
 ├─ App.OnLaunched          cria AppHost
 ├─ AppHost                 composição, ciclo de vida, shutdown seguro
 ├─ TrayIcon                janela Win32 oculta + Shell_NotifyIconW
 ├─ MainWindow              UI de configurações; fechar libera memória e recria sob demanda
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
 └─ XamlDiagnosticsBridge   fronteira guardada + injeção do helper TAP

explorer.exe
 └─ PrismBar.XamlTap.dll    helper TAP (injetado por thread da taskbar)
      ├─ TapSite             IObjectWithSite + IVisualTreeServiceCallback2
      ├─ janela de controle top-level oculta + protocolo do host
      ├─ visual tree         BackgroundFill / BackgroundStroke
      ├─ LiquidGlassRenderer cápsula flutuante, óptica (borda orgânica, lente, bisel), reflexo de ponteiro, DropShadow, mola amortecida com estado (~400 ms em ticks de ~16 ms a ~60 FPS com stretch de até 6 px, separação alvo/tick e parada automática), cápsula da bandeja e limpeza de artefatos
      └─ IAT SWCA            bloqueio temporário enquanto o efeito está ativo
```

O App e o Core compartilham o processo, mas não compartilham estado global: o Core é uma DLL com C ABI estreita e o App só o acessa por `CoreClient`. Isso mantém o modelo de "aplicativo único" e, ao mesmo tempo, cria uma fronteira que pode ser movida para um processo separado no futuro sem alterar os contratos IPC.

## 3. Contratos (`PrismBar.Contracts`)

| Arquivo | Conteúdo |
| --- | --- |
| `Schemas/settings.schema.json` | Contrato Draft 2020-12 de `settings.json`; `additionalProperties: false`; `schemaVersion` constante `2`; `restoreOnExit` constante `true`. |
| `Schemas/modes.json` | Catálogo de modos e capacidades (`usesXamlDiagnostics`, `supportsTint`). |
| `Schemas/ipc.schema.json` | Envelopes `command`, `response` e `event` do protocolo `prismbar.ipc/1`. |
| `defaults/settings.default.json` | Configuração padrão usada pelos testes de contrato. |
| `PrismSettings.cs`, `IpcContracts.cs`, `PrismModes.cs`, `PrismJson.cs` | Modelos tipados C# usados pelo App e pelos testes. |
| `PrismSettingsValidator.cs` | Espelho gerenciado das regras do schema para feedback rápido na UI e `PrismSettingsMigrator` para migração explícita. |

O C++ valida o mesmo contrato em `settings.cpp` (`validate_settings`, `parse_settings_json`). O `TaskbarModeRegistry` é a autoridade final sobre quais IDs de modo existem em runtime; o catálogo JSON e `PrismModeIds` mantêm UI, testes e modos nativos alinhados.

### Migração de `schemaVersion` 1 → 2

A versão 1 usava os identificadores `transparent` e `mica`. A leitura de documentos v1 é migrada explicitamente nos dois lados: `PrismSettingsMigrator` em C# (`SettingsService`) e `parse_settings_json` em C++ (`settings.cpp`). O mapeamento é `transparent` → `clear` e `mica` → `blur`; os demais campos são preservados e o arquivo passa a ser persistido com `schemaVersion: 2` na próxima gravação. Identificadores desconhecidos continuam sendo rejeitados.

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
| `clear` | `ClearMode` | `ACCENT_ENABLE_TRANSPARENTGRADIENT` com tinta RGB/opacidade | `XamlBackdrop::Clear`: `SolidColorBrush` transparente em `BackgroundFill`/`BackgroundStroke` |
| `blur` | `BlurMode` | Com XAML: `ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags `19` (`hostBackdrop`) e tinta zero; sem XAML: fallback `ACCENT_ENABLE_BLURBEHIND` com tinta RGB/opacidade | `XamlBackdrop::Blur` (Fosco Colorido Progressivo): `AcrylicBrush` com `BackgroundSource::Backdrop`, escala proporcional a partir de zero, `TintOpacity = opacidade × 0.65` (`0.00` a `0.65`), `TintLuminosityOpacity = opacidade × 0.55` (`0.00` a `0.55`) e `BackgroundStroke` transparente |
| `acrylic` | `AcrylicMode` | Com XAML: `ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags `19` (`hostBackdrop`) e tinta zero; sem XAML: fallback `ACCENT_ENABLE_ACRYLICBLURBEHIND` com tinta RGB/opacidade | `XamlBackdrop::Acrylic` (Vidro Cristalino): `AcrylicBrush` com `BackgroundSource::Backdrop`, escala proporcional a partir de zero, `TintOpacity = opacidade × 0.45` (`0.00` a `0.45`), `TintLuminosityOpacity = opacidade × 0.18` (`0.00` a `0.18`) e `BackgroundStroke` superior iluminado de 1px branco/preto translúcido (`alpha 0x24`) escolhido pela luminância da tinta |
| `liquid-glass-light` | `LiquidGlassMode` | Com XAML: `ApplyFloatingBase()` (`ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags `19`, exige Windows 11 22H2+/build 22621+); sem XAML: fallback `ACCENT_ENABLE_ACRYLICBLURBEHIND` com tinta clara `#FFFFFF` e `TintOpacity = opacidade × 0.06`; se `xaml.Apply` falhar após a base, restaura a base e aplica o mesmo fallback | `XamlBackdrop::LiquidGlassLight`: `AcrylicBrush` com `BackgroundSource::Backdrop`, tinta branca fixa `#FFFFFF`, `TintOpacity = opacidade × 0.06` (`0.00` a `0.06`), `TintLuminosityOpacity = opacidade × 0.15` (`0.00` a `0.15`), cápsula flutuante ultra-transparente com borda externa orgânica vertical de `1.25 px` (`#A8FFFFFF` topo, `#06FFFFFF` laterais, `#65FFFFFF` base, escalados por `liquidGlass.specularIntensity`), lente convexa interna (`#42FFFFFF` → `#00FFFFFF`), bisel interno sutil de `0.6 px` em `BackgroundStroke` (`#38000000` → `#85FFFFFF`, fill `#2AFFFFFF` → `#18000000`), sombra `DropShadow` (fallback `ThemeShadow` + `Translation(0, 0, 16)`), reflexo especular de ponteiro, pílula de cristal interna `#42FFFFFF` com borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px` e brilho superior `#30FFFFFF` (mola amortecida com estado ~400 ms em ticks de ~16 ms a ~60 FPS, medição de alvo separada da aplicação visual no tick, stretch horizontal proporcional à velocidade de até 6 px e parada automática em 0,5 px), neutralização dos fundos quadrados nativos de `TaskListButton`/`ExperienceToggleButton` mantendo ícones e `RunningIndicator` visíveis e cápsula secundária na bandeja/relógio (`liquidGlass.trayCapsule`) |
| `liquid-glass-dark` | `LiquidGlassMode` | Com XAML: `ApplyFloatingBase()` (`ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags `19`, exige Windows 11 22H2+/build 22621+); sem XAML: fallback `ACCENT_ENABLE_ACRYLICBLURBEHIND` com tinta `#0B0E14` e `TintOpacity = opacidade × 0.14`; se `xaml.Apply` falhar após a base, restaura a base e aplica o mesmo fallback | `XamlBackdrop::LiquidGlassDark`: `AcrylicBrush` com `BackgroundSource::Backdrop`, tinta `#0B0E14` fixa, `TintOpacity = opacidade × 0.14` (`0.00` a `0.14`), `TintLuminosityOpacity = opacidade × 0.18` (`0.00` a `0.18`), cápsula flutuante ultra-transparente com borda externa orgânica vertical de `1.25 px` (`#78FFFFFF` topo, `#06FFFFFF` laterais, `#45FFFFFF` base, escalados por `liquidGlass.specularIntensity`), lente convexa interna (`#42FFFFFF` → `#00FFFFFF`), bisel interno sutil de `0.6 px` em `BackgroundStroke` (`#38000000` → `#85FFFFFF`, fill `#2AFFFFFF` → `#18000000`), sombra `DropShadow` (fallback `ThemeShadow` + `Translation(0, 0, 16)`), reflexo especular de ponteiro, pílula de cristal interna `#2EFFFFFF` com borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px` e brilho superior `#30FFFFFF` (mola amortecida com estado ~400 ms em ticks de ~16 ms a ~60 FPS, medição de alvo separada da aplicação visual no tick, stretch horizontal proporcional à velocidade de até 6 px e parada automática em 0,5 px), neutralização dos fundos quadrados nativos de `TaskListButton`/`ExperienceToggleButton` mantendo ícones e `RunningIndicator` visíveis e cápsula secundária na bandeja/relógio (`liquidGlass.trayCapsule`) |

O Engine nunca faz `switch` por ID de modo. Adicionar um modo significa criar uma classe `ITaskbarMode`, registrá-la e adicionar testes; a UI pode descobrir o catálogo via `modes.json`/`PrismModeIds`. `blurRadius` permanece no contrato por compatibilidade, mas não é usado pelos modos atuais.

Nos modos Liquid Glass, `ApplyFloatingBase()` retorna `NotSupported` em builds anteriores ao Windows 11 22H2; o Engine então faz rollback (fail-closed) e reaplica o modo anterior. Quando a ponte XAML está disponível em build suportada, toda a superfície visual (material, borda orgânica, lente convexa, bisel interno, sombra, reflexo de ponteiro, cápsula, pílula do ícone ativo, cápsula da bandeja/relógio e limpeza de artefatos nativos) pertence ao helper TAP; a tinta RGB escolhida pelo usuário não é usada, pois cada variante tem tinta clara/escura fixa. `liquidGlass.specularIntensity` e `liquidGlass.trayCapsule` são encaminhados no estilo do helper. Se a pílula não puder ser criada ou nenhum botão ativo for detectado, o helper falha fechado e mantém a borda/lente/bisel intactos.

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
- `ApplyAccent(style, rgb, opacity, hostBackdrop = false)` envia `ACCENT_POLICY` com cor `0xAABBGGRR` (alpha derivado de `tintOpacity`). Quando `hostBackdrop` é `true`, usa flags `19` (mesmo padrão do backdrop XAML do Explorer) para os modos `blur`/`acrylic` com XAML disponível.
- `ApplyFloatingBase()` verifica a versão do Windows via `RtlGetVersion` (`ntdll.dll`) e, apenas em build ≥ 22621 (Windows 11 22H2+), envia `ACCENT_ENABLE_TRANSPARENTGRADIENT` com flags de host-backdrop (`19`) e cor totalmente transparente para todas as janelas de taskbar. Em builds anteriores retorna `NotSupported` sem alterar nenhuma janela. A mesma regra de snapshot/`RestoreAll()` se aplica.
- `ApplySystemBackdrop` envia `DWMWA_SYSTEMBACKDROP_TYPE`; permanece disponível na interface para plugins, mas os modos embutidos atuais usam `ApplyAccent` + XAML/fallback. `E_INVALIDARG`/`E_NOTIMPL` viram `NotSupported`.
- `RestoreAll()` itera snapshots em ordem reversa, ignora HWNDs destruídos (Explorer reiniciado) e restaura accent/backdrop originais. É `noexcept` e limpa a lista de snapshots.
- Se nenhuma janela de taskbar existir, retorna `ExplorerUnavailable`; o Engine faz rollback e o App mostra erro, sem travar.

Limitação conhecida: em Windows 11 com taskbar XAML (22H2+), o caminho DWM pode ser ignorado pelo Explorer. É exatamente aí que entra o bridge de XAML Diagnostics.

### 4.4 Fronteira XAML Diagnostics

Arquivos: `xaml_diagnostics.h`, `xaml_guard.h`, `xaml_diagnostics.cpp`, `xaml_tap/xaml_tap.cpp`, `xaml_tap/xaml_tap_protocol.h`, `xaml_tap/liquid_glass_layout.h`, `xaml_tap/liquid_glass_renderer.h`, `xaml_tap/liquid_glass_renderer.cpp`, `xaml_tap/xaml_tap.def`.

- `IXamlDiagnosticsBridge` expõe `IsAvailable()`, `Apply(style)` e `Restore() noexcept`.
- `guard_xaml_call(callable)` é o único ponto permitido para chamadas WinRT/XAML no Core: captura `winrt::hresult_error` (converte para `Status` com HRESULT) e qualquer `std::exception`/`...`, sem deixar exceção escapar.
- O bridge resolve `PrismBar.XamlTap.dll` no mesmo diretório de `PrismBar.Core.dll` (`GetModuleHandleExW(FROM_ADDRESS)`), carrega o helper com `LoadLibraryExW(LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)` e guarda o módulo com `wil::unique_hmodule`.
- Conexão: enumera `Shell_TrayWnd`/`Shell_SecondaryTrayWnd` de processos `explorer.exe`, agrupa por processo (priorizando a thread da taskbar primária) e localiza a janela de controle top-level oculta (tool window) da classe versionada `PrismBar.XamlTap.Control.v1`. Se não existir, injeta com `SetWindowsHookExW(WH_CALLWNDPROC, ..., tid)` + `SendMessageTimeoutW` de uma mensagem registrada (`PrismBar.XamlTap.Inject.v1`) e faz `UnhookWindowsHookEx` imediatamente. Timeouts: injeção 5 s, consultas/handshake 1 s, aplicação 1 s, restore 0,5 s, sempre com `SMTO_ABORTIFHUNG`.
- Protocolo: `kProtocolVersion = 3`; `FillMode` cobre `Default`, `Clear`, `Blur`, `Acrylic`, `LiquidGlassLight` e `LiquidGlassDark`. Respostas empacotam versão (bits 0–15), quantidade de alvos rastreados (bits 16–29), `tapStarted` (bit 30) e `unsupported` (bit 31). Estilos empacotam RGB de 24 bits (bits 0–23), opacidade quantizada em 16 bits (bits 24–39), `specularIntensity` quantizada em 8 bits (bits 40–47) e o bit `trayCapsule` (bit 48). `IsAvailable()` só é verdadeiro com versão compatível, `tapStarted` e build suportada; `Apply` tenta reconectar uma vez se o envio falhar e retorna `XamlDiagnosticsUnavailable` em qualquer falha (fail-closed). Um helper antigo (protocolo 1/2) ainda carregado no Explorer é rejeitado por versão até o Explorer reiniciar.
- Helper TAP (`PrismBar.XamlTap.dll`): compilado com CRT estático e apenas dependências de sistema; valida `explorer.exe` e Windows build ≥ 22000 via `RtlGetVersion`; fixa o módulo no processo (`GET_MODULE_HANDLE_EX_FLAG_PIN`); cria a janela de controle na thread da taskbar; carrega `Windows.UI.Xaml.dll` e chama `InitializeXamlDiagnosticsEx` com `VisualDiagConnection1..64` até encontrar o endpoint. O objeto COM TAP implementa `IObjectWithSite` e `IVisualTreeServiceCallback2`, consulta `IXamlDiagnostics`/`IVisualTreeService` no site e chama `AdviseVisualTreeChange` em thread auxiliar; callbacks que cheguem fora da thread de UI são enfileirados e processados na thread da taskbar.
- Descoberta e aplicação: antes de registrar ou estilizar qualquer `BackgroundFill`/`BackgroundStroke`, sobe a árvore visual com `VisualTreeHelper::GetParent` até a raiz e só aceita o elemento quando existe um ancestral cujo nome de classe contém `TaskbarFrame` e não contém `Thumbnail`, `Flyout`, `Popup` ou `Menu`; cópias em miniaturas de janela/flyouts/popups/menus são ignoradas completamente. Mantém `weak_ref` do `Shape`, salva o valor local original de `Fill` e o restaura com `SetValue`/`ClearValue`. `Clear` usa `SolidColorBrush` transparente; `Blur`/`Acrylic` usam `AcrylicBrush` com `BackgroundSource::Backdrop` e receitas ópticas próprias em `xaml_tap_protocol.h` (`ComputeOpticalRecipe`), ambas proporcionais a partir de zero (`0%` = apenas desfoque puro, com `TintOpacity = 0.0` e `TintLuminosityOpacity = 0.0`): `Blur` escala até `TintOpacity 0.65` e `TintLuminosityOpacity 0.55`, sem brilho/borda; `Acrylic` escala até `TintOpacity 0.45` e `TintLuminosityOpacity 0.18`, mantendo `BackgroundStroke` superior iluminado de 1px branco/preto translúcido conforme o brilho da tinta. Se o Explorer alterar `Fill` enquanto o efeito está ativo, o helper atualiza o valor salvo e reaplica.
- Liquid Glass (`LiquidGlassRenderer` + `liquid_glass_layout.h`): usado exclusivamente por `liquid-glass-light`/`liquid-glass-dark`. O material é um `AcrylicBrush` com `BackgroundSource::Backdrop`, tinta fixa da variante (`#FFFFFF` clara ou `#0B0E14` escura), `TintOpacity` e `TintLuminosityOpacity` proporcionais à opacidade (light `0.06`/`0.15`, dark `0.14`/`0.18`, ambos partindo de `0.0`), com `FallbackColor` coerente. A óptica é composta por camadas: `BackgroundFill` (cápsula externa) recebe no `Stroke` um `LinearGradientBrush` vertical (`StartPoint 0,0` → `EndPoint 0,1`) de 3 paradas (`#A8FFFFFF`/`#78FFFFFF` topo, `#06FFFFFF` laterais, `#65FFFFFF`/`#45FFFFFF` base conforme a variante clara/escura) com `StrokeThickness = 1.25`, alphas escalados por `liquidGlass.specularIntensity` (0..1); elevação via `DropShadow` de composição (`BlurRadius 24`, offset Y `4`, opacidade `0.30`) em um `SpriteVisual` irmão inserido atrás da cápsula (`ElementCompositionPreview::GetElementVisual` + `Parent().Children().InsertBelow`), com fallback seguro para `ThemeShadow` + `Translation(0, 0, 16)`; sobre a cápsula é injetada uma `Rectangle` de lente convexa (`#42FFFFFF` em 0.0 até `#00FFFFFF` em 1.0) e outra para o reflexo especular do ponteiro (gradiente horizontal transparente → branco → transparente, foco acompanhando `PointerMoved`/`PointerExited` no `TaskbarFrame` com suavização temporal e handlers RAII `event_revoker`). `BackgroundStroke` é o bisel interno, aninhado com `ComputeInnerBevelLayout()` (`Width`/`Height` − `3.6`, `Margin +1.8`, `RadiusX = RadiusY = (Height - 3.6) / 2`), `IsHitTestVisible = false`, `StrokeThickness = 0.6`, `Stroke` em `LinearGradientBrush` diagonal invertido (`#38000000` no topo-esquerda, transparente no centro, `#85FFFFFF` no canto inferior-direito) e `Fill` em `LinearGradientBrush` vertical (`#2AFFFFFF` no topo, `#00FFFFFF` no centro, `#18000000` na base).
- Cápsula flutuante, pílula ativa, cápsula da bandeja, limpeza de artefatos e animação: `ComputeCapsuleLayout()` calcula a geometria a partir dos filhos visíveis (`Visibility == Visible`, `ActualWidth > 0`) do mesmo `TaskbarFrame` principal do `BackgroundFill`: `TaskListButton` e botões do sistema no grupo central (`ExperienceToggleButton`/Iniciar, `SearchButton`, `TaskViewButton` ou qualquer botão visível à esquerda da área `SystemTrayIcon`/`ClockButton`), medidos com `VisualTreeHelper` + `TransformToVisual(taskbarFrame)` (travessia limitada a 4096 nós e profundidade 64). Calcula `minLeft`/`maxRight` e aplica `HorizontalAlignment = Left`, `Width = (maxRight - minLeft) + 24`, `Margin = { minLeft - 12, 2, 0, 2 }`, `Height = ParentHeight - 4` e `RadiusX = RadiusY = Height / 2`, sempre limitado aos limites do pai. Na mesma travessia, os marcadores de bandeja/relógio (`SystemTray*`/`ClockButton`) produzem `trayLeft`/`trayRight`; com `ComputeTrayCapsuleLayout()` e `liquidGlass.trayCapsule` habilitado, uma cápsula secundária idêntica (mesmo material, borda orgânica, lente, bisel e sombra) envolve a bandeja com `Height = ParentHeight - 4`, `Radius = Height / 2` e padding horizontal de 8 px. O app focado dentro dos `Taskbar.TaskListButton` é identificado pelo estado visual `RunningIndicatorStates` `ActiveRunningIndicator` (prioritário) com fallback para `CommonStates` iniciado em `Active`; com `ComputePillLayout()` cria-se uma `Rectangle` leve no mesmo `Panel`/`Canvas` da cápsula, logo após as shapes de fundo rastreadas (acima de `BackgroundFill`/`BackgroundStroke`; nunca usa `Append`), com `IsHitTestVisible = false`, `RadiusX = RadiusY = Height / 2`, recuo de 3 px dentro da cápsula, borda em gradiente vertical `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px`, preenchimento `#42FFFFFF` (claro) ou `#2EFFFFFF` (escuro) e camada interna de brilho superior `#30FFFFFF` → `#00FFFFFF` recuada em `1.15 px`. A cápsula flutuante e a cápsula da bandeja usam mola subamortecida (`SpringCurve`, ζ = `0.72`, ω = `36`, duração nominal de `220 ms`, overshoot de ~4%), enquanto a pílula do app ativo usa uma mola amortecida com estado (`PillSpringState`: `pillCurrentLeft`/`pillCurrentWidth`/`pillVelocityLeft`/`pillVelocityWidth` separados de `pillTargetLeft`/`pillTargetWidth`, ζ = `1.0`, ω = `23` rad/s, integração fechada a cada tick de ~16 ms com delta limitado a 50 ms, ~400 ms para assentar). Em mudanças de janela ativa, `refresh_layout()` apenas atualiza os alvos e liga o timer de animação (~60 FPS), sem alterar `Margin`/`Width` da pílula fora do tick (exceto primeiro posicionamento e `Restore()`); um terceiro app clicado no meio do deslizamento redireciona a partir da posição/velocidade intermediárias sem reiniciar a mola, e o stretch horizontal (até 6 px por `PillVelocityStretch`/`StretchPillByVelocity`, mais leve expansão vertical) acompanha a velocidade. O timer de animação (`kLiquidGlassAnimationTimerMs = 8` ms no `SetTimer`, que o Windows arredonda para ticks de ~16 ms/~60 FPS no Explorer; a integração usa o delta real medido por QPC; `SetTimer`/`KillTimer` RAII em `AnimationTimer`) roda na janela de controle top-level oculta (não `HWND_MESSAGE`) e para automaticamente quando `|pillTargetLeft − pillCurrentLeft| < 0,5 px` e `|pillTargetWidth − pillCurrentWidth| < 0,5 px`, e o estado/timer/hook são limpos em `Restore()`, `WM_DESTROY` e destruição. Para eliminar artefatos quadrados nativos do Windows 11 (inclusive build 26100, onde o VisualState repinta placas internas ao clicar/passar o mouse), cada `TaskListButton`/`ExperienceToggleButton` é inspecionado recursivamente via `VisualTreeHelper` (limite de profundidade 32 e 512 nós): filhos `Border`/`Rectangle`/`Grid` identificados como placa (`Background`/`Fill`/`Stroke`/`Focus`/`Selection`/`Highlight`/`Hover`/`Plate`, ou qualquer `Border`/`Rectangle` não-conteúdo próximo ao tamanho do botão ~32–52 px, excluindo ícones, imagens, glifos, `IconSourceElement`, `ContentPresenter`, `TextBlock` e `RunningIndicator*`) têm `Opacity` original capturado e zerado (`Opacity = 0.0`), `BorderThickness = 0` quando `Border`, além de pincéis transparentes em `Background`/`BorderBrush`/`Fill`/`Stroke`; contêineres que envolvem conteúdo preservam o conteúdo e só têm pincel/espessura neutralizados. No `FrameworkElement` do botão também são capturados e zerados `FocusVisualPrimaryThickness` e `FocusVisualSecondaryThickness`. Os valores locais originais são reaplicados/restaurados em `restore_all()`/`forget_shape()`; os ticks de `RunningIndicator` permanecem visíveis (`Opacity = 1.0`) e um hover translúcido é injetado em `PointerEntered`/`PointerExited` (com fade) no lugar; handlers (`event_revoker`) e elementos injetados são rastreados e restaurados. Se a pílula não puder ser anexada ou nenhum botão ativo for encontrado, ela é ocultada/removida e a borda/lente/bisel permanecem (fail-closed). Mudanças na árvore visual e mudanças de primeiro plano/minimização (hooks `SetWinEventHook` out-of-context para `EVENT_SYSTEM_FOREGROUND`, `EVENT_SYSTEM_MINIMIZESTART` e `EVENT_SYSTEM_MINIMIZEEND` com dono RAII, instalados apenas com Liquid Glass ativo e removidos no restore/`WM_DESTROY`) ignoram janelas intermediárias do shell (`Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `XamlExplorerHostIslandWindow`) e apenas agendam uma atualização coalescida por mensagem `WM_APP`; os eventos relevantes também agendam rechecagens one-shot em 30 ms, 90 ms e 160 ms na janela de controle para re-medir depois que o Explorer atualiza os estados visuais dos botões. `OnElementStateChanged` do TAP trata apenas estados de erro de diagnóstico e não é usado para o botão ativo. O log de diagnóstico registra a quantidade de botões encontrados, `minLeft`, `maxRight`, a geometria da cápsula e da pílula, e ao fim de cada deslizamento grava `PillAnim start -> end (frames=N)` comprovando os quadros intermediários. Antes da primeira alteração de cada shape, `LiquidGlassRenderer` salva os valores locais de `Fill`, `Stroke`, `StrokeThickness`, `Shadow`, `Translation`, `IsHitTestVisible`, `Width`, `Height`, `Margin`, `HorizontalAlignment`, `VerticalAlignment`, `RadiusX` e `RadiusY`; todas as sobreposições (lente, reflexo, pílula, hover e cápsula da bandeja) são removidas do painel, o `SpriteVisual` de sombra é removido do pai de composição, os overrides de artefatos e handlers são revertidos e todos os valores são restaurados exatamente em `restore_all()`/`forget_shape()`; o timer é encerrado e todo o estado é limpo ao restaurar, remover o elemento ou destruir a janela.
- Bloqueio do Explorer: antes de aplicar, o helper instala hooks de IAT (import e delay-import) em `Taskbar.dll`, `Taskbar.View.dll` e `explorer.exe` para `SetWindowCompositionAttribute`, e só suprime chamadas de accent em janelas `Shell_TrayWnd`/`Shell_SecondaryTrayWnd` enquanto o override está ativo. Ao restaurar, primeiro repõe os brushes originais, depois desliga o override e envia `WM_DWMCOMPOSITIONCHANGED` às taskbars para o Explorer reaplicar o visual nativo.
- Restauração e desconexão: o host envia `kMsgRestore` a todas as janelas de controle ao trocar de modo, em falha/rollback, no `Engine::Shutdown` e na destruição do bridge. O helper também monitora o processo do host (`OpenProcess` + `RegisterWaitForSingleObject`) e restaura brushes, geometria original, artefatos nativos, sobreposições e sombra, revoga handlers e encerra o timer da cápsula se o App terminar sem aviso; novas conexões de outro host invalidam notificações antigas por PID. Diagnósticos do helper vão para `%TEMP%\PrismBar.XamlTap.log`.
- Modos `Clear`/`Blur`/`Acrylic` tratam XAML como caminho adicional: se indisponível, registram diagnóstico e mantêm o caminho DWM. Se disponível e `Apply` falhar, o erro é logado e o caminho DWM permanece; isso evita rollback de um fallback funcional em taskbars clássicas. Já o Liquid Glass usa o XAML como caminho principal da cápsula: se o bridge estiver indisponível, aplica o fallback DWM `ACCENT_ENABLE_ACRYLICBLURBEHIND` com a tinta da variante; se `ApplyFloatingBase()` retornar `NotSupported` (build < 22621), o `Apply` falha e o Engine faz rollback; se `xaml.Apply` falhar após a base transparente, o modo chama `RestoreAll()` e aplica o fallback DWM.

### 4.5 `CoreRuntime`, persistência e C ABI

Arquivos: `core_runtime.h/.cpp`, `ipc.h/.cpp`, `c_api.cpp`, `prism_core_api.h`.

- `CoreRuntime` constrói `TaskbarModeRegistry` + builtins, `DwmTaskbarSurface`, `XamlDiagnosticsBridge`, `Engine` e `InMemoryIpcBus`.
- `LoadInitialSettings()`:
  - sem arquivo: usa defaults; aplica se `applyOnStartup`.
  - arquivo válido: carrega (migrando `schemaVersion` 1 → 2 no parser), aplica se `applyOnStartup`; guarda `persistedSettings_`.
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
4. Cria `MainViewModel`, `MainWindow` e `TrayIcon`. Assina `TrayIcon.TaskbarCreated`: quando o Explorer reinicia, o `MainViewModel` consulta o estado no Core e, se havia um modo aplicado e `behavior.followExplorerRestarts` está ativo, reaplica via `applySettings` normalmente.
5. Exibe a janela principal visível ao iniciar (`ShowAndActivate`), com o `InfoBar` mostrando avisos/erros de inicialização quando existirem. `App` define `DispatcherShutdownMode = OnExplicitShutdown` para que o loop de UI continue na bandeja mesmo sem janelas. Fechar a janela dispara `Closed`: o `AppHost` zera a referência, coleta o GC e chama `SetProcessWorkingSetSize` (trim do working set) para liberar a árvore visual; o próximo `TrayIcon.OpenRequested` recria `MainWindow` sob demanda com o mesmo `MainViewModel`.
6. `Shutdown()` (idempotente): força fechamento da janela, descarta o ícone, chama `CoreClient.Dispose()` (que executa `prism_core_restore_and_shutdown` + destroy), e é chamado por **Sair**, `ProcessExit` e `UnhandledException`.
7. Exceções não tratadas em `Program.Main`, `App` (`InitializeComponent`, `OnLaunched`, `UnhandledException`), `AppDomain.UnhandledException` e `TaskScheduler.UnobservedTaskException` são gravadas em `%LOCALAPPDATA%\PrismBar\startup-crash.log` por `StartupDiagnostics`, sem mascarar a falha original nem impedir a restauração da taskbar.
8. O projeto WinUI 3 usa `EnableMsixTooling=true` com `WindowsPackageType=None` e `WindowsAppSDKSelfContained=true`: o publish gera `PrismBar.pri` com os recursos XAML compilados e `PrismBar.exe` como executável, e inclui o Windows App SDK no pacote, sem exigir runtime instalado separadamente nem MSIX.

### 5.3 Bandeja (`TrayIcon`)

- Janela Win32 oculta de nível superior (para receber o broadcast `TaskbarCreated` após reinício do Explorer).
- `Shell_NotifyIconW(NIM_ADD/NIM_DELETE)` com ícone multi-resolução `Assets/PrismBar.ico`.
- Duplo clique esquerdo: `OpenRequested`; botão direito: menu com **Abrir configurações**, **Restaurar taskbar**, **Sair** via `TrackPopupMenuEx(TPM_RETURNCMD)`.
- WndProc captura qualquer exceção; `TaskbarCreated` readiciona o ícone e dispara o evento `TaskbarCreated` para o `AppHost`.
- Sem dependência de Windows Forms.

### 5.4 UI e ViewModel

- `MainWindow.xaml`: janela WinUI 3 com `MicaBackdrop` (`BaseAlt`), barra de título personalizada (`ExtendsContentIntoTitleBar`, `TitleBarHeightOption.Tall`, botão **Voltar** com histórico próprio e ícone/título do PrismBar) e `NavigationView` à esquerda (`OpenPaneLength=260`, `CompactPaneLength=48`) com as páginas **Início** (padrão ao abrir, ícone `&#xE80F;`), **Aparência**, **Comportamento**, **Guia** (ícone `&#xE82D;`) e **Sobre** em um `Frame` com cache. O histórico do botão **Voltar** cobre todas as páginas e a navegação programática (por exemplo, **Configurar Aparência** na página inicial) passa por `MainViewModel.NavigationRequested`. O `InfoBar` global de status fica acima do `Frame`, visível em todas as páginas. Fechar a janela a fecha de verdade (sem cancelar o fechamento nem chamar `Hide()`); o `AppHost` trata `Closed`, libera a memória e recria a janela no próximo clique da bandeja. `ForceClose()` apenas chama `Close()` no shutdown.
- `Views/HomePage.xaml(.cs)`: banner principal com ícone, modo ativo, status do motor C++ e da ponte XAML Diagnostics e ações **Configurar Aparência** e **Restaurar Barra**; cartão `SettingsCard` com atalhos de um clique para Clear, Blur, Acrylic, Liquid Glass (Claro) e Liquid Glass (Escuro), que selecionam e aplicam o modo imediatamente pelo mesmo caminho transacional de `applySettings`; e cartões compactos de resumo do sistema (bandeja ativa, baixo consumo de RAM ao fechar a janela e acesso rápido pelo ícone do prisma).
- `Views/GuidePage.xaml(.cs)`: guia prático em pt-BR com `SettingsExpander`/`SettingsCard` dividido em **Modos Visuais**, **Bandeja do Sistema e Economia de Memória** e **Segurança e Restauração Automática**, explicando quando usar cada efeito, o fechamento da janela no X com liberação da interface WinUI 3 da RAM e a proteção/restauração automática do Explorer.
- `Views/AppearancePage.xaml(.cs)`: banner de pré-visualização ao vivo (papel de parede simulado + barra de tarefas com efeito aplicado em tempo real via `ViewModel.PropertyChanged`, espelhando as receitas do helper XAML: `SolidColorBrush` no Default, transparente no Clear, `AcrylicBrush` no Blur/Acrylic com escala proporcional a partir de 0% = apenas desfoque puro — Blur com `TintOpacity = opacidade × 0.65`, `TintLuminosityOpacity = opacidade × 0.55` e sem borda; Acrylic com `TintOpacity = opacidade × 0.45`, `TintLuminosityOpacity = opacidade × 0.18` e borda superior iluminada de 1px branca/preta translúcida conforme a luminância da tinta — e, no Liquid Glass (Claro/Escuro), base transparente, cápsula flutuante ao redor dos botões com material `AcrylicBrush` (`TintOpacity` até 0.06/0.14 e `TintLuminosityOpacity` até 0.15/0.18, com tinta `#FFFFFF`/`#0B0E14`), borda externa orgânica vertical de `1.25 px` (`#A8FFFFFF`/`#78FFFFFF` no topo, `#06FFFFFF` nas laterais e `#65FFFFFF`/`#45FFFFFF` na base conforme a variante, escalada pela intensidade especular) em `LinearGradientBrush` no `BorderBrush`, lente convexa `PreviewCapsuleLens` (`#42FFFFFF` → `#00FFFFFF`), reflexo de ponteiro `PreviewCapsulePointer`, bisel interno `PreviewCapsuleBevel` (recuo de 1.8 px, raio reduzido em 1.8 px, borda `0.6 px` com gradiente diagonal invertido `#38000000` → `#85FFFFFF` e fundo vertical `#2AFFFFFF` → `#18000000`), pílula de cristal `PreviewActivePill` no primeiro ícone com fundo `#42FFFFFF`/`#2EFFFFFF`, borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px` e camada de brilho interno `PreviewActivePillGlow` (`#30FFFFFF` → `#00FFFFFF`), elevação `ThemeShadow` + `Translation(0, 0, 16)` e cápsula secundária `PreviewTrayCapsule` na bandeja/relógio (`PreviewTrayOuter`/`PreviewTrayLens`/`PreviewTrayBevel`), gerados por `LiquidGlassPreview`; a página cancela a assinatura de `PropertyChanged` em `OnNavigatedFrom`/`Unloaded` para não reter a janela); `SettingsCard` (CommunityToolkit) com tiles para **Default**, **Clear**, **Blur**, **Acrylic**, **Liquid Glass (Claro)** e **Liquid Glass (Escuro)** (os tiles Liquid Glass exibem a cápsula arredondada com a nova óptica e o destaque interno do ícone ativo); cor da tinta com `ColorPicker` em `Flyout` e paleta rápida (**Vidro Escuro**, **Gelo**, **Prisma Roxo**, **Azul Meia-Noite**) aplicáveis a Clear/Blur/Acrylic; slider de **Opacidade e intensidade** (0–100) com percentual ao lado; card **Acabamento do Liquid Glass**, visível apenas nos modos Liquid Glass (`IsLiquidGlassVisibility`), com slider **Intensidade do Brilho Especular** (0–100) e toggle **Cápsula na Bandeja/Relógio**; botões **Aplicar alterações** e **Restaurar taskbar**.
- `Views/BehaviorPage.xaml(.cs)`: `SettingsCard`s com `ToggleSwitch` para **Aplicar ao iniciar** e **Seguir reinícios do Explorer**, **Restaurar ao sair** fixo em ligado/desabilitado (`restoreOnExit` é invariante) e `ComboBox` de escopo de monitores (`all` = todos, `primary` = somente o principal).
- `Views/AboutPage.xaml(.cs)`: cartão de identidade com versão, status do motor nativo (ABI) e da ponte XAML Diagnostics, modo ativo, link do repositório e caminho do `settings.json` com abertura da pasta no Explorador; o comando **Atualizar** consulta `ping`/`getState` no Core.
- `MainViewModel` usa CommunityToolkit.Mvvm (`[ObservableProperty]`, `[RelayCommand]`), valida com `PrismSettingsValidator` antes de enviar, executa chamadas nativas em `Task.Run` e trata exceções na fronteira da UI. Expõe `NavigateCommand`/`NavigationRequested` para a navegação programática entre as páginas e `QuickModes`/`QuickApplyCommand` para aplicar modos em um clique na página inicial. As opções de modo/paleta (`ModeOption`, `TintPresetOption`) são `ObservableObject` com comandos de seleção e aplicação rápida; `ColorHex` normaliza/valida `#RRGGBB`. `ReapplyAfterExplorerRestartAsync()` reaplica o modo ativo após `TaskbarCreated` quando o estado do Engine está aplicado e `followExplorerRestarts` está habilitado.
- Eventos do Core (`stateChanged`, `error`) são recebidos no thread nativo, desserializados e enfileirados no `DispatcherQueue` da UI; o estado inicial do motor é passado ao `MainViewModel` pelo `AppHost`.

## 6. Garantias de restauração

| Momento | Mecanismo |
| --- | --- |
| Troca de modo | `Engine::ApplyLocked` → `DeactivateLocked` → `Restore` do modo + `xaml.Restore()` (helper remove todas as sobreposições injetadas e a sombra de composição, repõe brushes, dimensões, margens, raios, alinhamentos, `IsHitTestVisible`, `Opacity`/`Fill`/`Background` de artefatos nativos e `Shadow`/`Translation` originais, revoga handlers de ponteiro/hover, encerra o timer da cápsula e remove o hook de primeiro plano) + `surface.RestoreAll()` antes de aplicar. |
| Falha no modo | Rollback total + tentativa de reaplicar o modo anterior; se falhar, restore total novamente. |
| Falha ao persistir | Core reaplica `persistedSettings_` (ou `Restore()` se nunca houve persistência). |
| Comando `restore` | `Engine::Restore()` restaura (incluindo XAML) e volta a `default`/inativo. |
| Saída normal / **Sair** | `AppHost.Shutdown` → `CoreClient.Dispose` → `prism_core_restore_and_shutdown` → `Engine::Shutdown`. |
| `ProcessExit` | Mesmo caminho de `Shutdown`, como rede de segurança. |
| Exceção não tratada | `App.OnUnhandledException` → `AppHost.Shutdown` antes de o processo terminar. |
| Destruição do Core | `CoreRuntime::~CoreRuntime` → `RestoreAndShutdown`; `Engine::~Engine` → `Shutdown`; `XamlDiagnosticsBridge::~XamlDiagnosticsBridge` → `Restore()`; `DwmTaskbarSurface::~DwmTaskbarSurface` → `RestoreAll`. |
| App encerrado abruptamente | O helper monitora o processo do host e remove as sobreposições e a sombra, restaura brushes/geometria/artefatos originais, revoga handlers, encerra o timer e o hook de primeiro plano ao detectar a saída; ao reiniciar o Explorer o estado original pertence ao novo processo. |
| Explorer reiniciado | HWNDs inválidos são ignorados no restore; o bridge descarta conexões antigas e reconecta no próximo `Apply`/`IsAvailable`; o App recebe `TaskbarCreated` e reaplica o modo ativo se `followExplorerRestarts` estiver habilitado. |

**Limite honesto:** nenhum software em espaço de usuário consegue garantir restauração se o processo for encerrado à força (`TerminateProcess`/kill) ou se a máquina perder energia. Por isso as alterações são apenas de sessão e não modificam arquivos do sistema; o Explorer volta ao estado original ao reiniciar ou ao ser reiniciado.

## 7. Segurança e proteção do Explorer

- O único código injetado no Explorer é o helper `PrismBar.XamlTap.dll`, em módulo próprio com CRT estático e apenas dependências de sistema. Ele é carregado por thread da taskbar via `SetWindowsHookExW(WH_CALLWNDPROC)` e mensagem registrada; o host remove o hook imediatamente após `SendMessageTimeoutW`.
- O helper valida que está em `explorer.exe` e que o Windows é build ≥ 22000 (`RtlGetVersion`); caso contrário, apenas responde `unsupported`/não inicializa o TAP. Em builds não suportadas o bridge falha fechado e os modos usam o fallback DWM.
- Toda chamada WinRT/XAML no Core passa por `guard_xaml_call()`; no helper, todas as entradas e callbacks (`DllGetClassObject`, `SetSite`, `OnVisualTreeChange`, `OnElementStateChanged`, `foreground_event_proc`, `handle_message`, `apply_one`, `start_tap`, hook de IAT) capturam `winrt::hresult_error`, `std::exception` e `...`, retornando HRESULT/S_OK ou valor seguro sem deixar exceção atravessar a fronteira do Explorer. Os callbacks `EVENT_SYSTEM_FOREGROUND`, `EVENT_SYSTEM_MINIMIZESTART` e `EVENT_SYSTEM_MINIMIZEEND` ignoram janelas intermediárias do shell (`Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `XamlExplorerHostIslandWindow`), postam uma mensagem coalescida para a thread da taskbar (que atualiza somente os alvos e inicia o timer de animação) e agendam rechecagens em 30 ms, 90 ms e 160 ms na janela de controle, sem tocar em XAML fora da thread da taskbar; `OnElementStateChanged` apenas retorna `S_OK`.
- Nenhum trabalho perigoso roda na thread de UI do Explorer sem limite: mensagens de controle usam `SendMessageTimeoutW` com `SMTO_ABORTIFHUNG` e timeouts explícitos; o `AdviseVisualTreeChange` roda em thread auxiliar; callbacks assíncronos são marshallados para a janela de controle na thread da taskbar; a inicialização do TAP tem timeout de injeção de 5 s. A descoberta de `BackgroundFill`/`BackgroundStroke` e a medição da cápsula Liquid Glass percorrem apenas a árvore visual limitada ao `TaskbarFrame` principal (até 4096 nós visitados e profundidade 64, rejeitando ancestrais com `Thumbnail`/`Flyout`/`Popup`/`Menu`) e a animação usa `SetTimer` de 8 ms na janela de controle (`kLiquidGlassAnimationTimerId`, dono RAII `AnimationTimer`), resultando em ticks efetivos de ~16 ms (~60 FPS), parando automaticamente quando a mola da pílula assenta em 0,5 px e com `KillTimer` garantido na restauração/destruição; o helper não usa `Sleep` em loop nem offsets de memória.
- O helper fixa o módulo no processo (`GET_MODULE_HANDLE_EX_FLAG_PIN`) para que o TAP e a janela de controle sobrevivam ao `UnhookWindowsHookEx`; ele só é descarregado quando o Explorer reinicia. O `DllMain` apenas chama `DisableThreadLibraryCalls`.
- Os hooks de IAT em `SetWindowCompositionAttribute` existem apenas dentro do processo do Explorer e somente suprimem chamadas para janelas de taskbar enquanto um efeito PrismBar está ativo; nenhum arquivo do sistema, binário ou chave de registro é alterado. `Restore` repõe os brushes originais, desliga o override e pede ao Explorer reaplicar o visual nativo.
- O canal Core ↔ helper é local (janela de controle top-level oculta + mensagens `WM_APP`), valida versão de protocolo (v3) e `tapStarted`, usa PID do host no handshake e restaura brushes, sobreposições, sombra e artefatos nativos quando o processo do host termina. O log de diagnóstico é gravado apenas em `%TEMP%\PrismBar.XamlTap.log`.
- Falhas não tratadas do processo do App são gravadas em `%LOCALAPPDATA%\PrismBar\startup-crash.log` por `StartupDiagnostics`; a gravação é best-effort e nunca substitui a restauração da taskbar pelo Core/helper.
- O Core nunca confia em payload IPC sem validação (`parse_settings_json` rejeita campos desconhecidos, tipos errados e limites fora do contrato).

## 8. Testes

- **Nativos (Catch2)**: `settings_tests.cpp` (parse/validação/migração v1→v2/round-trip atômico), `registry_tests.cpp` (builtins, plugin, duplicatas), `engine_tests.cpp` (aplicação, troca, rollback, falha inicial, XAML opcional, fallback DWM, restore, shutdown, destruidor e os seis modos incluindo Liquid Glass com base flutuante/fallback), `ipc_tests.cpp` (bus, envelopes, erros, CoreRuntime com persistência e shutdown), `xaml_tap_tests.cpp` (empacotamento de estilo com opacidade, intensidade especular e toggle da bandeja, bits de resposta do protocolo do helper, receitas ópticas do Liquid Glass, borda externa orgânica vertical de 3 paradas com escala de intensidade, lente convexa, bisel interno com stroke/fill invertidos, pílula ativa com stretch de até 6 px, cápsula da bandeja, regras de estado `RunningIndicatorStates`/`ActiveRunningIndicator` + `CommonStates` `Active*`, regras de nomes de `RunningIndicator`/fundos de hover e constantes de ponteiro/sombra/elevação, geometria da cápsula/bisel/pílula/bandeja, mola subamortecida da cápsula (~220 ms com overshoot), envelopes de movimento e física stateful da pílula (trajetória suave entre botões distantes em ~400 ms, redirecionamento no meio do voo preservando posição/velocidade, stretch de até 6 px proporcional à velocidade, limite de passo de 50 ms contra saltos por tick atrasado, parada em 0,5 px, filtro de janelas intermediárias do shell e tratamento de alvos/valores inválidos)).
- **Contratos (.NET xUnit + JsonSchema.Net)**: schema de settings, catálogo de modos, schema IPC, serialização/desserialização tipada, validador C# e migração v1→v2.
- **Fakes**: `FakeTaskbarSurface`, `FakeXamlBridge`, `FakeObserver` permitem testar o Engine sem Explorer, rede ou relógio. O helper TAP em si depende do Explorer real e não é executado na CI; a validação visual é feita manualmente em VM Windows 11.
- **CI**: `.github/workflows/ci.yml` roda três jobs no Windows: nativo (vcpkg + CMake + CTest, incluindo o helper estático), contratos (`dotnet test`) e build do App (`dotnet build`).

## 9. Helper TAP de XAML Diagnostics (implementado)

A taskbar XAML do Windows 11 não é controlável por APIs públicas; o PrismBar usa o mesmo padrão de projetos como TranslucentTB e ClearBar:

1. **Helper TAP** (`PrismBar.XamlTap.dll`): objeto COM (`IObjectWithSite`/`IVisualTreeServiceCallback2`) carregado no Explorer via XAML Diagnostics; exporta `DllGetClassObject`, `DllCanUnloadNow` e `PrismXamlTapHookProc` (`.def`).
2. **Injeção**: o bridge no Core enumera as janelas de taskbar do Explorer, instala um hook `WH_CALLWNDPROC` específico da thread, envia a mensagem registrada de injeção com timeout e remove o hook; o helper cria sua janela de controle e responde ao handshake.
3. **XAML Diagnostics**: `InitializeXamlDiagnosticsEx` é chamado em `Windows.UI.Xaml.dll` com o caminho do helper e o CLSID do TAP, tentando `VisualDiagConnection1..64`; `SetSite` consulta `IXamlDiagnostics`/`IVisualTreeService` e dispara `AdviseVisualTreeChange` em thread auxiliar.
4. **Watcher da árvore**: callbacks de adição/remoção filtram `BackgroundFill`/`BackgroundStroke` somente quando a árvore visual até a raiz contém um ancestral `TaskbarFrame` principal (classe contendo `TaskbarFrame` e sem `Thumbnail`/`Flyout`/`Popup`/`Menu`), guardam `weak_ref` e o valor local original de `Fill`, e reaplicam quando o Explorer sobrescreve o brush. Com Liquid Glass ativo, qualquer adição/remoção também agenda uma atualização coalescida da cápsula.
5. **Estilo**: `Clear` usa `SolidColorBrush` transparente; `Blur`/`Acrylic` usam `AcrylicBrush` com `BackgroundSource::Backdrop` e receitas ópticas proporcionais a partir de zero (0% = apenas desfoque puro: Blur escala até `TintOpacity 0.65` e `TintLuminosityOpacity 0.55` sem borda; Acrylic escala até `TintOpacity 0.45` e `TintLuminosityOpacity 0.18` com `BackgroundStroke` superior iluminado de 1px conforme o brilho da tinta). Liquid Glass (protocolo 3) usa `LiquidGlassRenderer`: `AcrylicBrush` com tinta `#FFFFFF` (claro) ou `#0B0E14` (escuro), `TintOpacity`/`TintLuminosityOpacity` até 0.06/0.15 (claro) ou 0.14/0.18 (escuro), borda externa orgânica vertical de 3 paradas (`#A8FFFFFF`/`#78FFFFFF`, `#06FFFFFF`, `#65FFFFFF`/`#45FFFFFF` conforme a variante, `StrokeThickness 1.25`, escalada por `specularIntensity`), lente convexa interna (`#42FFFFFF` → `#00FFFFFF`), bisel interno `BackgroundStroke` `0.6 px` (recuo de 1.8 px, stroke invertido `#38000000` → `#85FFFFFF`, fill vertical `#2AFFFFFF` → `#18000000`), sombra `DropShadow` de composição (fallback `ThemeShadow` + `Translation(0, 0, 16)`), reflexo especular de ponteiro suavizado, pílula de cristal no ícone ativo (`TaskListButton` com estado `RunningIndicatorStates` `ActiveRunningIndicator` ou fallback `CommonStates` `Active*`, fundo `#42FFFFFF`/`#2EFFFFFF`, borda em gradiente `#B8FFFFFF`/`#38FFFFFF`/`#75FFFFFF` de `1.15 px` e brilho interno superior `#30FFFFFF`, mola amortecida com estado (~400 ms em ticks de ~16 ms a ~60 FPS na janela de controle top-level oculta, `pillCurrent*`/`pillVelocity*` separados de `pillTarget*`, alvo atualizado sem tocar em `Margin`/`Width` fora do tick exceto no primeiro posicionamento, stretch horizontal de até 6 px proporcional à velocidade, redirecionamento contínuo e log `PillAnim start -> end (frames=N)` ao concluir, removida no restore), cápsula da bandeja/relógio (`Height = ParentHeight - 4`, `Radius = Height / 2`, controlada por `trayCapsule`), neutralização profunda de artefatos nativos em `TaskListButton`/`ExperienceToggleButton` (varredura recursiva de filhos `Border`/`Rectangle`/`Grid` como placas de fundo/seleção, com snapshot e `Opacity = 0`/`BorderThickness = 0`, `FocusVisualPrimaryThickness`/`FocusVisualSecondaryThickness = 0` no botão, pincéis transparentes e restauração garantida, mantendo ícones e `RunningIndicator` visíveis, e hover translúcido injetado), cápsula flutuante com `RadiusX = RadiusY = Height / 2`, largura medida pelos botões visíveis dentro do `TaskbarFrame` principal (padding de 12 px, `minLeft`/`maxRight` via `TransformToVisual(taskbarFrame)`) e refresh coalescido por mudanças de primeiro plano/minimização (hooks `EVENT_SYSTEM_FOREGROUND`/`EVENT_SYSTEM_MINIMIZESTART`/`EVENT_SYSTEM_MINIMIZEEND` out-of-context, ignorando `Shell_TrayWnd`/`XamlExplorerHostIslandWindow`, com rechecagens em 30/90/160 ms) e da árvore visual.
6. **Canal de controle**: mensagens `WM_APP` versionadas (`Hello`, `Query`, `SetStyle`, `Restore`, `HostExited`, `Reapply`) com confirmação e timeout; `tapStarted`/`unsupported` são bits da resposta.
7. **Restauração**: ao receber `Restore`, ao trocar de modo, em rollback, no encerramento do App (watch do PID do host) ou na destruição do bridge, o helper remove todas as sobreposições injetadas (lente, reflexo, pílula, hover e cápsula da bandeja) e o `SpriteVisual` de sombra, repõe brushes, dimensões, margens, raios, alinhamentos, `IsHitTestVisible`, `Stroke`/`StrokeThickness`, `Shadow`/`Translation` e os valores locais de `Background`/`BorderBrush`/`Fill`/`Stroke`, `Opacity`, `BorderThickness`, `FocusVisualPrimaryThickness` e `FocusVisualSecondaryThickness` dos artefatos nativos, revoga handlers de ponteiro/hover, encerra o timer da cápsula (RAII), zera o estado `PillSpringState`, remove os hooks de primeiro plano/minimização, os timers de rechecagem de 30/90/160 ms e libera o bloqueio de `SetWindowCompositionAttribute`, pedindo ao Explorer reaplicar o accent nativo.
8. **Degradação**: qualquer falha de descoberta, versão, injeção ou TAP mantém o caminho DWM (ou o fallback DWM Acrylic no Liquid Glass) e nunca derruba o Explorer.

Limitações atuais: o helper mantém um TAP por processo do Explorer, inicializado na thread da taskbar primária; monitores com threads de taskbar separadas continuam recebendo o accent DWM, mas não a árvore XAML dedicada. Como o módulo fica fixado no Explorer até ele reiniciar, atualizações de `PrismBar.XamlTap.dll` só entram em vigor após reiniciar o Explorer. Testes automatizados cobrem o protocolo e o caminho dos modos com fakes; a validação visual com Explorer real é manual/VM.

## 10. Decisões e alternativas

- **Aplicativo único + Core em processo** em vez de serviço separado: menos superfície de ataque, sem broker residente, sem elevação; o IPC em memória mantém a fronteira testável. Ver `docs/adr/0001-single-app-in-memory-ipc.md`.
- **JSON Schema + validação duplicada** em vez de gerar código C++ a partir de C#: simples de auditar e testar; o risco de divergência é mitigado por testes de schema e pelos mesmos fixtures.
- **C ABI mínima** em vez de C++/WinRT no App: P/Invoke direto, ABI estável, sem necessidade de compilar C++/WinRT no App; toda a complexidade WinRT fica isolada no Core/helper.
- **DWM/User32 como fallback** em vez de depender só de XAML: mantém utilidade em taskbars clássicas e permite degradação segura quando o TAP/helper não está disponível.
- **Helper com CRT estático e dependências só do sistema** em vez de CRT compartilhado: evita carregar o runtime VC++ no processo do Explorer e simplifica o deploy portátil.
- **Um TAP por processo do Explorer** em vez de um TAP por thread de taskbar: reduz superfície e corresponde ao padrão observado em ferramentas semelhantes; múltiplas threads poderão ser suportadas em um marco futuro.
