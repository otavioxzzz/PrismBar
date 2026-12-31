; PrismBar — instalador Windows 11 (Inno Setup 6.6+)
; Interface em pt-BR com tema escuro nativo sempre ativo (WizardStyle=modern dark).

#ifndef MyAppVersion
  #define MyAppVersion "0.1.1"
#endif

#ifndef MyVersionNumeric
  #define MyVersionNumeric "0.1.1.0"
#endif

#ifndef PublishDir
  #define PublishDir "..\artifacts\publish\win-x64"
#endif

[Setup]
AppId={{B1DE19F2-BF5C-4B63-9345-BEFA52CE2DC4}
AppName=PrismBar
AppVersion={#MyAppVersion}
AppVerName=PrismBar {#MyAppVersion}
AppPublisher=otavioxzzz
AppPublisherURL=https://github.com/otavioxzzz/PrismBar
AppSupportURL=https://github.com/otavioxzzz/PrismBar/issues
AppUpdatesURL=https://github.com/otavioxzzz/PrismBar/releases
AppCopyright=Copyright (C) 2026 otavioxzzz
VersionInfoVersion={#MyVersionNumeric}
VersionInfoCompany=otavioxzzz
VersionInfoDescription=Instalador do PrismBar
VersionInfoProductName=PrismBar
VersionInfoProductVersion={#MyVersionNumeric}
VersionInfoCopyright=Copyright (C) 2026 otavioxzzz
DefaultDirName={autopf}\PrismBar
DefaultGroupName=PrismBar
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputDir=..\artifacts
OutputBaseFilename=PrismBar-{#MyAppVersion}-win-x64-Setup
SetupIconFile=..\src\PrismBar.App\Assets\PrismBar.ico
UninstallDisplayIcon={app}\Assets\PrismBar.ico
UninstallDisplayName=PrismBar
WizardStyle=modern dark
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
PrivilegesRequired=admin
Compression=lzma2/max
SolidCompression=yes
; O encerramento é feito de forma controlada no [Code] apenas para o PrismBar.exe;
; isso evita que o Restart Manager tente fechar o explorer.exe, que mantém o helper
; PrismBar.XamlTap.dll carregado até o Explorer ser reiniciado.
CloseApplications=no
RestartApplications=no

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Files]
Source: "{#PublishDir}\*"; DestDir: "{app}"; Excludes: "*.old"; Flags: ignoreversion recursesubdirs createallsubdirs restartreplace
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion restartreplace

[Icons]
Name: "{group}\PrismBar"; Filename: "{app}\PrismBar.exe"; WorkingDir: "{app}"; IconFilename: "{app}\Assets\PrismBar.ico"; Comment: "Personalizar a barra de tarefas do Windows 11"
Name: "{group}\Desinstalar PrismBar"; Filename: "{uninstallexe}"; Comment: "Remover o PrismBar do computador"

[Run]
Filename: "{app}\PrismBar.exe"; Description: "Iniciar o PrismBar"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Code]
function IsPrismBarRunning(): Boolean;
var
  ResultCode: Integer;
begin
  Result :=
    Exec(
      'cmd.exe',
      '/C tasklist /FI "IMAGENAME eq PrismBar.exe" /NH /FO CSV | findstr /I /C:"PrismBar.exe" >nul',
      '',
      SW_HIDE,
      ewWaitUntilTerminated,
      ResultCode) and (ResultCode = 0);
end;

function CloseRunningPrismBar(): Boolean;
var
  Hwnd: HWND;
  Attempt: Integer;
  ResultCode: Integer;
begin
  if not IsPrismBarRunning() then
  begin
    Result := True;
    Exit;
  end;

  Hwnd := FindWindowByWindowName('PrismBar Tray');
  if Hwnd <> 0 then
    PostMessage(Hwnd, $0010, 0, 0)
  else
    Exec('taskkill.exe', '/IM PrismBar.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  for Attempt := 1 to 50 do
  begin
    if not IsPrismBarRunning() then
    begin
      Result := True;
      Exit;
    end;
    Sleep(100);
  end;

  Exec('taskkill.exe', '/F /IM PrismBar.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  for Attempt := 1 to 30 do
  begin
    if not IsPrismBarRunning() then
    begin
      Result := True;
      Exit;
    end;
    Sleep(100);
  end;

  Result := not IsPrismBarRunning();
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  NeedsRestart := False;
  if not CloseRunningPrismBar() then
    Result := 'Não foi possível encerrar todas as instâncias do PrismBar. Feche o aplicativo pela bandeja do sistema e tente novamente.'
  else
    Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  Result := CloseRunningPrismBar();
  if not Result then
    MsgBox('Não foi possível encerrar o PrismBar. Feche o aplicativo pela bandeja do sistema e tente novamente.', mbError, MB_OK);
end;
