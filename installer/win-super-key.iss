#define AppName "Win Super Key"
#define AppGuid "{CED74BAD-22B5-4066-8DE0-562F62515C94}"
#define AppExe "win-super-key.exe"
#define RunKey "Software\Microsoft\Windows\CurrentVersion\Run"
#ifndef SourceExe
  #define SourceExe AddBackslash(SourcePath) + "..\build\Release\" + AppExe
#endif
; The string version from CMake (0.1.4), not the four-number one (0.1.4.0).
#define AppVersion GetStringFileInfo(SourceExe, "ProductVersion")
#if AppVersion == ""
  #error Could not read the file version from SourceExe
#endif

[Setup]
AppId={{#AppGuid}
AppName={#AppName}
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
DefaultDirName={autopf}\{#AppName}
UsePreviousAppDir=yes
DisableProgramGroupPage=yes
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppExe}
ShowLanguageDialog=no
SetupIconFile=..\assets\app.ico
OutputDir=..\dist
OutputBaseFilename=win-super-key-setup-{#AppVersion}
CloseApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
ru.AlreadyInstalled=%1 %2 уже установлен. Что сделать?
en.AlreadyInstalled=%1 %2 is already installed. What would you like to do?
ru.InstallerVersion=Версия установщика: %1.
en.InstallerVersion=Installer version: %1.
ru.Reinstall=Переустановить
en.Reinstall=Reinstall
ru.Remove=Удалить
en.Remove=Uninstall
ru.Cancel=Отмена
en.Cancel=Cancel
ru.CannotUninstall=Не удалось запустить деинсталлятор %1.
en.CannotUninstall=Could not start the %1 uninstaller.
ru.CannotCloseApp=Не удалось закрыть %1. Завершите программу и повторите попытку.
en.CannotCloseApp=Could not close %1. Exit the application and try again.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; DestName: "{#AppExe}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "{#RunKey}"; ValueType: string; ValueName: "win-super-key"; ValueData: """{app}\{#AppExe}"""; Check: HasAutostart

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AppGuid}_is1';
  TrayWindowClass = 'WinSuperKeyTrayWindow';
  WM_CLOSE = $0010;
  TaskkillNotFound = 128;

var
  AlreadyInstalled: Boolean;

function FindWindowEx(Parent, After: HWND; ClassName: String; WindowName: Cardinal): HWND;
  external 'FindWindowExW@user32.dll stdcall';
function PostMessage(Wnd: HWND; Msg: UINT; WParam, LParam: Longint): BOOL;
  external 'PostMessageW@user32.dll stdcall';
function GetTickCount64: Int64;
  external 'GetTickCount64@kernel32.dll stdcall';

function CloseRunningApp: Boolean;
var
  Wnd, NextWnd: HWND;
  Deadline, Remaining: Int64;
  Locator, Wmi, Processes: Variant;
  ExitCode: Integer;
begin
  Wnd := FindWindowEx(0, 0, TrayWindowClass, 0);
  while Wnd <> 0 do begin
    NextWnd := FindWindowEx(0, Wnd, TrayWindowClass, 0);
    PostMessage(Wnd, WM_CLOSE, 0, 0);
    Wnd := NextWnd;
  end;

  // Older versions destroy the window on WM_CLOSE while the process keeps running.
  Deadline := GetTickCount64 + 3000;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Wmi := Locator.ConnectServer('.', 'root\cimv2');
    repeat
      Processes := Wmi.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = ''{#AppExe}''');
      if Processes.Count = 0 then begin
        Result := True;
        Exit;
      end;
      Sleep(100);
    until GetTickCount64 >= Deadline;
  except
    Log('Could not query running processes: ' + GetExceptionMessage);
    Remaining := Deadline - GetTickCount64;
    if Remaining > 0 then
      Sleep(Cardinal(Remaining));
  end;

  Result := Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM {#AppExe}', '',
    SW_HIDE, ewWaitUntilTerminated, ExitCode) and
    ((ExitCode = 0) or (ExitCode = TaskkillNotFound));
  if not Result then
    Log('Could not close {#AppExe}; taskkill result: ' + IntToStr(ExitCode));
end;

function HasAutostart: Boolean;
begin
  Result := RegValueExists(HKCU, '{#RunKey}', 'win-super-key');
end;

function InitializeSetup: Boolean;
var
  InstalledVersion, Details, UninstallCommand: String;
  ErrorCode: Integer;
begin
  AlreadyInstalled := RegKeyExists(HKCU, UninstallKey);
  Result := True;
  if not AlreadyInstalled or WizardSilent then
    Exit;

  RegQueryStringValue(HKCU, UninstallKey, 'DisplayVersion', InstalledVersion);
  Details := '';
  if InstalledVersion <> '{#AppVersion}' then
    Details := FmtMessage(CustomMessage('InstallerVersion'), ['{#AppVersion}']);

  Result := False;
  case TaskDialogMsgBox(
    FmtMessage(CustomMessage('AlreadyInstalled'), ['{#AppName}', InstalledVersion]),
    Details, mbConfirmation, MB_YESNOCANCEL, [CustomMessage('Reinstall'),
    CustomMessage('Remove'), CustomMessage('Cancel')], 0) of
    IDYES: Result := True;
    IDNO: begin
      if RegQueryStringValue(HKCU, UninstallKey, 'UninstallString', UninstallCommand) then
        if Exec('>', UninstallCommand, '', SW_SHOWNORMAL, ewNoWait, ErrorCode) then
          Exit;
      MsgBox(FmtMessage(CustomMessage('CannotUninstall'), ['{#AppName}']), mbError, MB_OK);
    end;
  end;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = wpSelectDir) and AlreadyInstalled;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not CloseRunningApp then
    Result := FmtMessage(CustomMessage('CannotCloseApp'), ['{#AppName}']);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  case CurUninstallStep of
    usUninstall:
      if not CloseRunningApp then
        RaiseException(FmtMessage(CustomMessage('CannotCloseApp'), ['{#AppName}']));
    usPostUninstall:
      RegDeleteValue(HKCU, '{#RunKey}', 'win-super-key');
  end;
end;
