
#define MyAppNme "HLDS.Auto.Run.X64"
#define MyAppVer "1.0.0.2"
#define MyAppOwn "Hattrick Industries® S.à r.l. et Cie, S.C.A." ; COMPANY
#define MyAppLnk "mailto:hattrick.claudiuhks@gmail.com" ; CONTACT (CLICKABLE)
#define MyAppSup "hattrick.claudiuhks@gmail.com" ; CONTACT (NOT CLICKABLE)
#define MyAppExe "HLDS.Auto.Run.X64.exe"
#define MyAppCpy "Copyright © 2026 — Hattrick Industries® S.à r.l. et Cie, S.C.A."
#define MyAppIco "W:/HLDS.Auto.Run.X64/HLDS.Auto.Run.X64.ICO"
#define MyAppAbv "HLDS.Auto.Run.X64"
#define MyAppArc "x64" ; EITHER x64 OR x86 (x SHOULD BE LOWERCASE)
#define MyAppCpu "AVX2"
#define MyAppCom "Auto starts (and updates, if wanted as well) hlds.exe or srcds.exe, even if the administrator hasn't logged in yet."

[Setup]
AppId={{7F144969-C6A7-2ED9-87E4-5615FCED0384}
AppName={#MyAppNme}
AppVersion={#MyAppVer}
AppVerName={#MyAppNme} {#MyAppVer}
AppPublisher={#MyAppOwn}
AppPublisherURL={#MyAppLnk}
AppSupportURL={#MyAppLnk}
AppUpdatesURL={#MyAppLnk}
DefaultDirName={autopf}/{#MyAppAbv}
UninstallDisplayIcon={app}/{#MyAppExe}
ArchitecturesAllowed={#MyAppArc}compatible

#if MyAppArc = 'x64'
ArchitecturesInstallIn64BitMode={#MyAppArc}compatible
#endif

ArchiveExtraction=full
DefaultGroupName={#MyAppNme}
AllowNoIcons=yes
OutputDir=D:/Source/InnoSetup
OutputBaseFilename=Install-{#MyAppAbv}-Win-{#MyAppArc}-{#MyAppVer}-{#MyAppCpu}
SetupIconFile={#MyAppIco}
SolidCompression=yes
WizardStyle=modern
VersionInfoVersion={#MyAppVer}
VersionInfoCopyright={#MyAppCpy}
AppComments={#MyAppCom}
AppContact={#MyAppSup}
CloseApplications=no
DisableWelcomePage=no
VersionInfoCompany={#MyAppOwn}

[Languages]
Name: "english"; \
  MessagesFile: "compiler:Default.isl"

[Tasks]
; Flags: unchecked
;
; IF USED, unchecked WILL BECOME THE DEFAULT BEHAVIOR
;
Name: "desktopicon"; \
  Description: "{cm:CreateDesktopIcon}"; \
  GroupDescription: "{cm:AdditionalIcons}"

[Files]
; BeforeInstall: PrepInstall
;
; CALLING `PrepInstall` BEFORE INSTALLING THE 1ST FILE,
; TO EXECUTE PRE-INSTALL COMMANDS
;
Source: "https://aka.ms/vc14/vc_redist.x86.exe"; \
  DestDir: "{tmp}"; \
  DestName: "vc_redist.x86.exe"; \
  ExternalSize: "6919464"; \
  BeforeInstall: PrepInstall; \
  Flags: external download ignoreversion deleteafterinstall overwritereadonly 32bit

Source: "https://aka.ms/vc14/vc_redist.x64.exe"; \
  DestDir: "{tmp}"; \
  DestName: "vc_redist.x64.exe"; \
  ExternalSize: "18863624"; \
  Flags: external download ignoreversion deleteafterinstall overwritereadonly 64bit

Source: "W:/{#MyAppAbv}/{#MyAppAbv}-SOURCE.ZIP"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppAbv}-SOURCE.ZIP"; \
  Flags: ignoreversion overwritereadonly

Source: "W:/{#MyAppAbv}/README.TXT"; \
  DestDir: "{app}"; \
  DestName: "README.TXT"; \
  Flags: ignoreversion overwritereadonly

#if MyAppArc = 'x64'
Source: "W:/{#MyAppAbv}/x64/Release/{#MyAppAbv}.pdb"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppAbv}.pdb"; \
  Flags: ignoreversion overwritereadonly
#else
Source: "W:/{#MyAppAbv}/Release/{#MyAppAbv}.pdb"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppAbv}.pdb"; \
  Flags: ignoreversion overwritereadonly
#endif

Source: "W:/{#MyAppAbv}/HLDS.Auto.Run.X64.INI"; \
  DestDir: "{app}"; \
  DestName: "HLDS.Auto.Run.X64.INI"; \
  Flags: ignoreversion overwritereadonly

Source: "W:/{#MyAppAbv}/AS-ADMIN-INSTALL-SERVICE.BAT"; \
  DestDir: "{app}"; \
  DestName: "AS-ADMIN-INSTALL-SERVICE.BAT"; \
  Flags: ignoreversion overwritereadonly

Source: "W:/{#MyAppAbv}/AS-ADMIN-START-SERVICE.BAT"; \
  DestDir: "{app}"; \
  DestName: "AS-ADMIN-START-SERVICE.BAT"; \
  Flags: ignoreversion overwritereadonly

Source: "W:/{#MyAppAbv}/AS-ADMIN-STOP-SERVICE.BAT"; \
  DestDir: "{app}"; \
  DestName: "AS-ADMIN-STOP-SERVICE.BAT"; \
  Flags: ignoreversion overwritereadonly

Source: "W:/{#MyAppAbv}/AS-ADMIN-UNINSTALL-SERVICE.BAT"; \
  DestDir: "{app}"; \
  DestName: "AS-ADMIN-UNINSTALL-SERVICE.BAT"; \
  Flags: ignoreversion overwritereadonly

Source: "D:/Source/InnoSetup/{#MyAppAbv}.iss"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppAbv}-INSTALLER-SOURCE.iss"; \
  Flags: ignoreversion overwritereadonly

#if MyAppArc = 'x64'
Source: "W:/{#MyAppAbv}/x64/Release/{#MyAppExe}"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppExe}"; \
  Flags: ignoreversion overwritereadonly 64bit
#else
Source: "W:/{#MyAppAbv}/Release/{#MyAppExe}"; \
  DestDir: "{app}"; \
  DestName: "{#MyAppExe}"; \
  Flags: ignoreversion overwritereadonly 32bit
#endif

[Icons]
Name: "{group}\{#MyAppNme}"; \
  Filename: "{app}/{#MyAppExe}"

Name: "{group}\{cm:ProgramOnTheWeb,{#MyAppNme}}"; \
  Filename: "{#MyAppLnk}"

Name: "{group}\{cm:UninstallProgram,{#MyAppNme}}"; \
  Filename: "{uninstallexe}"

Name: "{autodesktop}\{#MyAppNme}"; \
  Filename: "{app}/{#MyAppExe}"; \
  Tasks: desktopicon

[Run]
Filename: "{tmp}/vc_redist.x86.exe"; \
  Parameters: "/install /quiet /norestart"; \
  StatusMsg: "Adding dependency 1 of 2: Microsoft Visual C++ Redis. x86 (~6.9 MB)"; \
  Flags: waituntilterminated runhidden runascurrentuser 32bit

Filename: "{tmp}/vc_redist.x64.exe"; \
  Parameters: "/install /quiet /norestart"; \
  StatusMsg: "Adding dependency 2 of 2: Microsoft Visual C++ Redis. x64 (~18.8 MB)"; \
  Flags: waituntilterminated runhidden runascurrentuser 64bit

; Flags: skipifsilent (/NORESTART /VERYSILENT /SUPPRESSMSGBOXES)
;
; IF USED AND THE INSTALL SETUP IS RUNNING IN SILENT MODE,
; INSTALLED APP WON'T AUTOMATICALLY LAUNCH @ SETUP EXIT
;
Filename: "{app}/{#MyAppExe}"; \
  Description: "{cm:LaunchProgram,{#StringChange(MyAppNme, '&', '&&')}}"; \
  Flags: nowait postinstall runascurrentuser

[UninstallRun]
#if MyAppArc = 'x64'
Filename: "{sys}/sc.exe"; \
  Parameters: "stop ""{#MyAppAbv}"""; \
  RunOnceId: "SvcStop"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit

Filename: "{sys}/timeout.exe"; \
  Parameters: "/t 2"; \
  RunOnceId: "TimeOut2Sec"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit

Filename: "{sys}/sc.exe"; \
  Parameters: "delete ""{#MyAppAbv}"""; \
  RunOnceId: "SvcDelete"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit

Filename: "{sys}/timeout.exe"; \
  Parameters: "/t 1"; \
  RunOnceId: "TimeOut1Sec"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit

Filename: "{sys}/taskkill.exe"; \
  Parameters: "/f /im ""{#MyAppExe}"""; \
  RunOnceId: "TaskKillExe"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit

Filename: "{sys}/cmd.exe"; \
  Parameters: "rmdir ""{app}"" /s /q"; \
  RunOnceId: "AppDirDel"; \
  Flags: runhidden waituntilterminated runascurrentuser 64bit
#else
Filename: "{sys}/sc.exe"; \
  Parameters: "stop ""{#MyAppAbv}"""; \
  RunOnceId: "SvcStop"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit

Filename: "{sys}/timeout.exe"; \
  Parameters: "/t 2"; \
  RunOnceId: "TimeOut2Sec"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit

Filename: "{sys}/sc.exe"; \
  Parameters: "delete ""{#MyAppAbv}"""; \
  RunOnceId: "SvcDelete"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit

Filename: "{sys}/timeout.exe"; \
  Parameters: "/t 1"; \
  RunOnceId: "TimeOut1Sec"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit

Filename: "{sys}/taskkill.exe"; \
  Parameters: "/f /im ""{#MyAppExe}"""; \
  RunOnceId: "TaskKillExe"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit

Filename: "{sys}/cmd.exe"; \
  Parameters: "rmdir ""{app}"" /s /q"; \
  RunOnceId: "AppDirDel"; \
  Flags: runhidden waituntilterminated runascurrentuser 32bit
#endif

[UninstallDelete]
Type: filesandordirs; \
  Name: "{app}"

[Messages]
; NO SPACES BEFORE OR AFTER '='
;
SetupWindowTitle=Setup - {#MyAppNme} {#MyAppVer} Win {#MyAppArc} {#MyAppCpu}

WelcomeLabel2=This will INSTALL or UNINSTALL + UPDATE {#MyAppNme} {#MyAppVer} \
  Win {#MyAppArc} {#MyAppCpu} on your PC.%n%n1. If you're CURRENTLY INSTALLING \
  OTHER SOFTWARE in PARALLEL, WAIT for THEM to FINISH before CONTINUING.%n%n2. \
  This will also DOWNLOAD (~25.7 MB) & INSTALL:%n%n    a) Microsoft Visual C++ \
  Redis. x86 (~6.9 MB)%n    b) Microsoft Visual C++ Redis. x64 (~18.8 \
  MB)%n%n3. The PROGRAM you're INSTALLING will HAVE to RUN in an ELEVATED \
  TERMINAL or COMMAND PROMPT.

[Code]
var
  g_OneClick: Boolean;

function UninstallRegPath: String;
begin
  Result := 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\' + \
    '{#SetupSetting("AppId")}' + \
    '_is1'
  StringChange(Result, '{{', '{')
  StringChange(Result, '}}', '}')
end;

function FindUninstallExe: String;
var
  Exe: String;
begin
  Result := ''
  if RegQueryStringValue(HKLM, UninstallRegPath, \
    'UninstallString', Exe) then begin
    Result := RemoveQuotes(Exe)
  end
end;

function FindUninstallPath: String;
var
  Path: String;
begin
  Result := ''
  if RegQueryStringValue(HKLM, UninstallRegPath, \
    'Inno Setup: App Path', Path) then begin
    Result := RemoveQuotes(Path)
  end
end;

function BuildParams: String;
var
  Iter: Integer;
  Args: Integer;
begin
  Result := ''
  Args := ParamCount
  if Args > 0 then begin
    for Iter := 1 to Args do begin
      if Iter = 1 then begin
        Result := ParamStr(Iter)
      end else begin
        Result := Result + ' ' + ParamStr(Iter)
      end
    end
  end
end;

function HasArg(const Arg: String): Boolean;
var
  Iter: Integer;
  Args: Integer;
  Mini: String;
begin
  Result := False
  Args := ParamCount
  if Args > 0 then begin
    Mini := LowerCase(Arg)
    for Iter := 1 to Args do begin
      if LowerCase(ParamStr(Iter)) = Mini then begin
        Result := True
        break
      end
    end
  end
end;

procedure InitializeWizard;
begin
  WizardForm.WelcomeLabel2.Font.Style := [fsBold]
  WizardForm.WelcomeLabel2.Font.Color := clRed
end;

procedure ExitProcess(Code: Integer);
  external 'ExitProcess@kernel32.dll stdcall';

procedure PostQuitMessage(Code: Integer);
  external 'PostQuitMessage@user32.dll stdcall';

procedure PrepInstall;
var
  Code: Integer;
  Sys: String;
  Abv: String;
  Exe: String;
  TaskKill: String;
  SvcApp: String;
begin
  Sys := ExpandConstant('{sys}')
  Abv := ExpandConstant('{#MyAppAbv}')
  Exe := ExpandConstant('{#MyAppExe}')
  TaskKill := Sys + '/taskkill.exe'
  SvcApp := Sys + '/sc.exe'
  Exec(TaskKill, '/f /im "vc_redist.x86.exe"', \
    Sys, SW_HIDE, ewWaitUntilTerminated, Code)
  Exec(TaskKill, '/f /im "vc_redist.x64.exe"', \
    Sys, SW_HIDE, ewWaitUntilTerminated, Code)
  Exec(SvcApp, 'stop "' + Abv + '"', \
    Sys, SW_HIDE, ewWaitUntilTerminated, Code)
  Sleep(2000)
  Exec(SvcApp, 'delete "' + Abv + '"', \
    Sys, SW_HIDE, ewWaitUntilTerminated, Code)
  Sleep(250)
  Exec(TaskKill, '/f /im "' + Exe + '"', \
    Sys, SW_HIDE, ewWaitUntilTerminated, Code)
  Sleep(100)
end;

procedure ReRun(const Exe, Args: String);
var
  Code: Integer;
begin
  Exec(Exe, Args, GetCurrentDir, SW_SHOW, ewNoWait, Code)
end;

procedure UninstallExisting(const Exe, Path, New, Args: String);
var
  Code: Integer;
begin
  if HasArg('/SUPPRESSMSGBOXES') then begin
    Exec(Exe, '/NORESTART /VERYSILENT /SUPPRESSMSGBOXES', \
      Path, SW_HIDE, ewWaitUntilTerminated, Code)
    Sleep(2000)
    ReRun(New, Args)
    ExitProcess(0)
  end else begin
    if IDYES = MsgBox('ALREADY-EXISTING PRODUCT found. \
      Press YES to UNINSTALL EXISTING VERSION or NO to \
      EXIT SETUP. Pressing YES will RE-LAUNCH this SETUP \
      in INSTALL MODE once EXISTING VERSION is UNINSTALLED.', \
      mbInformation, MB_YESNO) then begin
      Exec(Exe, '/NORESTART /VERYSILENT /SUPPRESSMSGBOXES', \
        Path, SW_HIDE, ewWaitUntilTerminated, Code)
      Sleep(2000)
      ReRun(New, Args)
      ExitProcess(0)
    end else begin
      ExitProcess(0)
    end
  end
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Exe: String;
  Path: String;
begin
  if CurStep = ssInstall then begin
    Path := ExpandConstant('{app}')
    Exe := Path + '/unins000.exe'
    if FileExists(Exe) then begin
      UninstallExisting(Exe, Path, \
        ExpandConstant('Install-{#MyAppAbv}-Win-{#MyAppArc}-{#MyAppVer}-{#MyAppCpu}.exe'), \
        BuildParams)
    end else if g_OneClick then begin
      ReRun(ExpandConstant('Install-{#MyAppAbv}-Win-{#MyAppArc}-{#MyAppVer}-{#MyAppCpu}.exe'), \
        '/NORESTART /VERYSILENT /SUPPRESSMSGBOXES')
      ExitProcess(0)
    end
  end
end;

function ShouldSkipPage(PageID: Integer): Boolean;
var
  Exe: String;
begin
  Result := False
  if (wpSelectTasks = PageID) or (PageID = wpReady) then begin
    if g_OneClick then begin
      Result := True
    end else begin
      Exe := FindUninstallExe
      if (Exe <> '') and FileExists(Exe) then begin
        Result := True
      end
    end
  end else if PageID = wpWelcome then begin
    g_OneClick := False
  end else if g_OneClick and \
    ((PageID = wpSelectDir) or (wpSelectProgramGroup = PageID)) then begin
    Result := True
  end
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True
  if (wpWelcome = CurPageID) and \
    (FindUninstallExe = '') and \
    (False = HasArg('/SUPPRESSMSGBOXES')) and \
    (IDYES = MsgBox('Click YES to INSTALL with ONLY ONE CLICK. \
    ONE CLICK INSTALLATION FORCES ALL FEATURES TO BE ENABLED. \
    Click NO to INSTALL USING PAGES.', \
    mbInformation, MB_YESNO)) then begin
    g_OneClick := True
  end
end;
