; SPDX-License-Identifier: GPL-3.0-or-later
; Bait & Tackle's Windows installer, BaitAndTackle-Setup.exe, made with
; Inno Setup 6 by .github/workflows/bait-and-tackle-release.yml from the
; Windows archives scripts/package_release.py packed, unpacked:
;
;   iscc /DX64Dir=<x64 folder> /DX86Dir=<x86 folder> /DAppVersion=0.2.0
;        /DOutDir=<folder> packaging\windows\bait-and-tackle.iss
;
; It holds both builds, or the one of them given, and installs the x64 one
; on 64-bit Windows (Windows on Arm runs it emulated) and the x86 one
; otherwise. It installs for the current user, with no administrator
; prompt, unless the player chooses all users, or the command line says
; /ALLUSERS. The uninstaller, unins000.exe, is beside the program.
;
; The game updates itself by running it as
;
;   BaitAndTackle-Setup.exe /SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL
;       /CURRENTUSER|/ALLUSERS [/RELAUNCH=1]
;
; and closing. That run waits for the game to close, at most a minute, and
; stops with exit code 1, having changed nothing, if it does not. With
; /RELAUNCH=1 it starts the game again afterwards, as the player who
; started the update even when the install ran as administrator.

#if !defined(X64Dir) && !defined(X86Dir)
  #error Give the builds' folders: /DX64Dir=... and /DX86Dir=...
#endif
#ifndef AppVersion
  #error Give the version: /DAppVersion=MAJOR.MINOR.PATCH
#endif
#ifndef OutDir
  #define OutDir "."
#endif

[Setup]
AppId={{E363407D-AECC-483D-A170-165947DFE3C3}
AppName=Bait & Tackle
AppVersion={#AppVersion}
AppVerName=Bait & Tackle {#AppVersion}
AppPublisher=Bait & Tackle, a fork of WORMHEAD
AppPublisherURL=https://github.com/DotairZee/bait-and-tackle
AppSupportURL=https://github.com/DotairZee/bait-and-tackle/issues
AppUpdatesURL=https://github.com/DotairZee/bait-and-tackle/releases/latest
VersionInfoVersion={#AppVersion}
; No ampersand in the folder's name, so a command line that names it
; without quotes still works.
DefaultDirName={autopf}\Bait and Tackle
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline dialog
#ifdef X64Dir
ArchitecturesInstallIn64BitMode=x64compatible
  #ifndef X86Dir
ArchitecturesAllowed=x64compatible
  #endif
#endif
; One setup at a time.
SetupMutex=BaitAndTackleSetup
InfoBeforeFile=install-notice.txt
SetupIconFile=..\..\branding\bait-and-tackle\bait-and-tackle.ico
UninstallDisplayIcon={app}\bait-and-tackle.exe
OutputDir={#OutDir}
OutputBaseFilename=BaitAndTackle-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

; An update replaces the app's folders whole, so a page or a font the new
; version no longer has does not stay behind.
[InstallDelete]
Type: filesandordirs; Name: "{app}\art"
Type: filesandordirs; Name: "{app}\fonts"
Type: filesandordirs; Name: "{app}\pages"
Type: filesandordirs; Name: "{app}\third-party"

[Files]
#ifdef X64Dir
Source: "{#X64Dir}\*"; DestDir: "{app}"; Check: Is64BitInstallMode; Flags: ignoreversion recursesubdirs createallsubdirs
#endif
#ifdef X86Dir
  #ifdef X64Dir
Source: "{#X86Dir}\*"; DestDir: "{app}"; Check: not Is64BitInstallMode; Flags: ignoreversion recursesubdirs createallsubdirs
  #else
Source: "{#X86Dir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
  #endif
#endif

[Icons]
Name: "{autoprograms}\Bait & Tackle"; Filename: "{app}\bait-and-tackle.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Bait & Tackle"; Filename: "{app}\bait-and-tackle.exe"; WorkingDir: "{app}"; Tasks: desktopicon

; In a check box's text "&&" shows one ampersand.
[Run]
Filename: "{app}\bait-and-tackle.exe"; Description: "{cm:LaunchProgram,Bait && Tackle}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\bait-and-tackle.exe"; Flags: nowait runasoriginaluser; Check: Relaunching

; Uninstalling removes only the program. The player's settings and log, in
; %APPDATA%\bait-and-tackle, stay.

[Code]
const
  // The game holds this mutex while it runs.
  RUNNING_MUTEX = 'BaitAndTackleRunning';
  // How long a silent run waits for the game to close, in half seconds.
  WAIT_STEPS = 120;
  WAIT_STEP_MS = 500;

function GameRunning(): Boolean;
begin
  Result := CheckForMutexes(RUNNING_MUTEX);
end;

// True once the game is closed. A silent run waits for it; a run with a
// window asks the player to close it.
function GameClosed(Silent: Boolean): Boolean;
var
  Step: Integer;
begin
  if Silent then
  begin
    Step := 0;
    while GameRunning() and (Step < WAIT_STEPS) do
    begin
      Sleep(WAIT_STEP_MS);
      Step := Step + 1;
    end;
    Result := not GameRunning();
    if not Result then
      Log('Bait & Tackle is still running, so nothing is changed.');
    Exit;
  end;
  while GameRunning() do
    if MsgBox('Bait & Tackle is running. Close it, then choose OK.', mbInformation, MB_OKCANCEL) <> IDOK then
    begin
      Result := False;
      Exit;
    end;
  Result := True;
end;

function InitializeSetup(): Boolean;
begin
  Result := GameClosed(WizardSilent());
end;

function InitializeUninstall(): Boolean;
begin
  Result := GameClosed(UninstallSilent());
end;

function Relaunching(): Boolean;
begin
  Result := WizardSilent() and (ExpandConstant('{param:RELAUNCH|0}') = '1');
end;
