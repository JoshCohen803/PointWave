; PointWave installer (Inno Setup 6).
; Don't run this script directly: build the CMake "installer" target, which passes
; the version from CMakeLists.txt and the path to the built exe:
;   cmake --build build --config Release --target installer

#ifndef AppVersion
  #error AppVersion is not defined. Build the "installer" CMake target instead.
#endif
#ifndef AppExe
  #error AppExe is not defined. Build the "installer" CMake target instead.
#endif
#ifndef OutputDir
  #define OutputDir "Output"
#endif

[Setup]
; Never change AppId: Windows uses it to recognise upgrades of the same app.
AppId={{0FB98854-2ADA-4D1C-8FDC-B3BF4B089BFF}
AppName=PointWave
AppVersion={#AppVersion}
AppVerName=PointWave {#AppVersion}
AppPublisher=PointWave
VersionInfoVersion={#AppVersion}
; Per-user install by default (no admin prompt), so the in-app updater can
; install silently. "Install for all users" is still offered in the wizard.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DefaultDirName={autopf}\PointWave
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=PointWave-{#AppVersion}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\resources\icon.ico
UninstallDisplayIcon={app}\PointWave.exe
CloseApplications=yes
RestartApplications=no
; Tell Windows the icons changed, so the taskbar and Start menu don't keep showing a cached old icon.
ChangesAssociations=yes

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\PointWave"; Filename: "{app}\PointWave.exe"
Name: "{autodesktop}\PointWave"; Filename: "{app}\PointWave.exe"; Tasks: desktopicon

[Registry]
; Per-user (or per-machine for an all-users install) file types, so no admin rights are needed:
; double-clicking a .pwsession opens it in PointWave, and PointWave is offered under
; "Open with" for WAV, MP3 and FLAC without taking over the default player.
Root: HKA; Subkey: "Software\Classes\.pwsession"; ValueType: string; ValueName: ""; ValueData: "PointWave.Project"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\PointWave.Project"; ValueType: string; ValueName: ""; ValueData: "PointWave Project"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\PointWave.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\PointWave.exe,0"
Root: HKA; Subkey: "Software\Classes\PointWave.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\PointWave.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\PointWave.Audio"; ValueType: string; ValueName: ""; ValueData: "Audio file"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\PointWave.Audio\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\PointWave.exe,0"
Root: HKA; Subkey: "Software\Classes\PointWave.Audio\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\PointWave.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "PointWave.Audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "PointWave.Audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "PointWave.Audio"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Applications\PointWave.exe"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "PointWave"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Applications\PointWave.exe\SupportedTypes"; ValueType: string; ValueName: ".wav"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\PointWave.exe\SupportedTypes"; ValueType: string; ValueName: ".mp3"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\PointWave.exe\SupportedTypes"; ValueType: string; ValueName: ".flac"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\PointWave.exe\SupportedTypes"; ValueType: string; ValueName: ".pwsession"; ValueData: ""

[Run]
; Refresh Windows' icon cache (the taskbar keeps an old icon for the same exe path otherwise).
Filename: "{sys}\ie4uinit.exe"; Parameters: "-show"; Flags: runhidden skipifdoesntexist
; Normal interactive install: offer to launch at the end.
Filename: "{app}\PointWave.exe"; Description: "{cm:LaunchProgram,PointWave}"; Flags: nowait postinstall skipifsilent
; In-app updater: "PointWave-x.y.z-Setup.exe /VERYSILENT /RELAUNCH" restarts PointWave when done.
Filename: "{app}\PointWave.exe"; Flags: nowait; Check: ShouldRelaunch

[Code]
// When the in-app updater runs us, give PointWave a moment to finish quitting first.
function InitializeSetup: Boolean;
begin
  if WizardSilent then
    Sleep(1500);
  Result := True;
end;

function ShouldRelaunch: Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/RELAUNCH') = 0 then
      Result := True;
end;
