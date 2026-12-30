# Installer e empacotamento

Scripts de build e empacotamento do bootstrap. O pacote gerado é um **ZIP portátil**; MSIX/WiX assinado é um marco posterior.

## Pré-requisitos

- Ferramentas da seção [Requisitos de build](../README.md#requisitos-de-build) no `PATH`.
- `VCPKG_ROOT` definido para o build nativo.
- PowerShell 7+ recomendado (`pwsh`).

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
6. Cópia de `PrismBar.Core.dll` (e `.pdb`, se existir) para `artifacts\publish\win-x64`.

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

O script falha se `PrismBar.App.exe`, `PrismBar.Core.dll` ou `Assets\PrismBar.ico` não estiverem presentes no diretório de publish.

## Executar o pacote portátil

Descompacte o ZIP em qualquer pasta e execute `PrismBar.App.exe`. O app inicia na bandeja do sistema. A configuração fica em `%LOCALAPPDATA%\PrismBar\settings.json`.

Para desenvolvimento, `PRISMBAR_CORE_PATH` pode apontar para um `PrismBar.Core.dll` fora do diretório do executável.
