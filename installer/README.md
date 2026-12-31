# Installer e empacotamento

Scripts de build e empacotamento. As saídas são um **ZIP portátil** (`package.ps1`) e um **instalador Windows 11 em pt-BR com tema escuro nativo** (`PrismBar.iss` + `package-setup.ps1`). Assinatura Authenticode do executável e do instalador é um marco posterior.

## Pré-requisitos

- Ferramentas da seção [Requisitos de build](../README.md#requisitos-de-build) no `PATH`.
- `VCPKG_ROOT` definido para o build nativo.
- PowerShell 7+ recomendado (`pwsh`).
- Inno Setup 6.6+ para o instalador (tema escuro nativo do Windows 11); o `package-setup.ps1` localiza o `ISCC.exe` em `PATH`, nos caminhos padrão de instalação e no registro, e instala via `winget install JRSoftware.InnoSetup` quando não encontrado.

## Build completo

```powershell
pwsh installer/build.ps1 -Configuration Release
```

O script executa, nesta ordem:

1. `cmake --preset windows-x64-release`
2. `cmake --build --preset windows-x64-release`
3. `ctest --preset windows-x64-release`
4. `dotnet test tests\PrismBar.Contracts.Tests\PrismBar.Contracts.Tests.csproj -c Release`
5. `dotnet publish src\PrismBar.App\PrismBar.App.csproj -c Release -r win-x64 --self-contained true -p:Platform=x64 -o artifacts\publish\win-x64`
6. Cópia de `PrismBar.Core.dll` e `PrismBar.XamlTap.dll` (e `.pdb`, se existirem) para `artifacts\publish\win-x64`.
7. Validação de que o publish contém `PrismBar.exe`, `PrismBar.pri`, `PrismBar.Core.dll`, `PrismBar.XamlTap.dll` e `Assets\PrismBar.ico`; o `PrismBar.pri` é gerado pelo tooling WinUI (`EnableMsixTooling`) e é obrigatório para carregar o XAML do app.

Se uma versão anterior do helper já estiver carregada no `explorer.exe` (por exemplo, após executar o app a partir de `artifacts\publish\win-x64`), o Windows bloqueia a substituição de `PrismBar.XamlTap.dll` até o Explorer ser reiniciado. Nesse caso, reinicie o `explorer.exe` e rode o build novamente.

Opções úteis:

```powershell
pwsh installer/build.ps1 -Configuration Debug
pwsh installer/build.ps1 -SkipNative      # só contratos + App (Core precisa já existir no publish)
pwsh installer/build.ps1 -SkipManaged     # só Core + testes nativos
pwsh installer/build.ps1 -SkipTests       # build sem testes
```

## Empacotar

```powershell
pwsh installer/package.ps1 -Version 0.1.0
```

Saídas em `artifacts/`:

- `PrismBar-0.1.0-win-x64.zip`
- `PrismBar-0.1.0-win-x64.zip.sha256`

O script falha se `PrismBar.exe`, `PrismBar.pri`, `PrismBar.Core.dll`, `PrismBar.XamlTap.dll` ou `Assets\PrismBar.ico` não estiverem presentes no diretório de publish. O `LICENSE` (GPL-3.0) é incluído na raiz do ZIP e copiado como `LICENSE.txt` pelo instalador.

## Gerar o instalador Windows 11

```powershell
pwsh installer/package-setup.ps1 -Version 0.1.0
```

Saídas em `artifacts/`:

- `PrismBar-0.1.0-win-x64-Setup.exe`
- `PrismBar-0.1.0-win-x64-Setup.exe.sha256`

O instalador (`PrismBar.iss`) é compilado com Inno Setup e usa:

- interface em português (pt-BR) e tema escuro nativo sempre ativo (`WizardStyle=modern dark`, exclusivo do Inno Setup 6.6+);
- ícone `src/PrismBar.App/Assets/PrismBar.ico` e exibição do arquivo `LICENSE` (GPL-3.0) na etapa de licença;
- encerramento seguro de instâncias abertas do `PrismBar.exe` antes de instalar ou atualizar (fechamento gracioso via `WM_CLOSE` com fallback para `taskkill`);
- empacotamento de `artifacts/publish/win-x64`, atalho no Menu Iniciar e opção de iniciar o PrismBar ao concluir.

O comando `package-setup.ps1` aceita `-PublishDirectory`, `-Runtime win-x64` e `-IsccPath` para apontar um `ISCC.exe` específico.

## Release automática

O workflow `.github/workflows/release.yml` é acionado pelo push de tags `v*` (por exemplo, `v0.1.0`), executa `build.ps1 -Configuration Release`, gera o ZIP portátil e o instalador com seus `.sha256`, e publica a GitHub Release com notas em português e todos os arquivos anexados.

## Executar o pacote portátil

Descompacte o ZIP em qualquer pasta e execute `PrismBar.exe`. O app abre a janela de configurações e permanece na bandeja do sistema; fechar a janela libera sua memória e o clique no ícone da bandeja a recria sob demanda. A configuração fica em `%LOCALAPPDATA%\PrismBar\settings.json`; falhas não tratadas de inicialização são registradas em `%LOCALAPPDATA%\PrismBar\startup-crash.log`.

Para desenvolvimento, `PRISMBAR_CORE_PATH` pode apontar para um `PrismBar.Core.dll` fora do diretório do executável; o helper `PrismBar.XamlTap.dll` deve ficar no mesmo diretório desse Core.
