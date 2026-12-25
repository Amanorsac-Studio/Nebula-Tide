; Nebula Tide — Inno Setup installer script
; Build (from project root):
;   ISCC.exe /DAppVersion=1.0.0-beta1 installer\NebulaTide.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#define AppName "Nebula Tide"
#define AppPublisher "Nebula Tide"
#ifndef BuildDir
  #define BuildDir "..\build\NebulaTide_artefacts\Release"
#endif
#ifndef Sounds
  #define Sounds "..\NebulaTide.ntlib"
#endif

; /DTestRoot=<empty folder> makes a copy that installs into that folder without
; administrator rights and touches nothing else: for checking, never for release.
#ifdef TestRoot
  #define AppDir     TestRoot + "\app-v1"
  #define Vst3Dir    TestRoot + "\vst3"
  #define SharedDir  TestRoot + "\data\Nebula Tide"
  #define OwnDir     TestRoot + "\data\Nebula Tide V1"
  #define DocsDir    TestRoot + "\docs"
  #define KeyRoot    "HKCU"
  #define IdV1       "0B1D6E54-7C0B-4C8E-9C36-7E5700000001"
  #define IdV2       "0B1D6E54-7C0B-4C8E-9C36-7E5700000002"
  #define IdX        "0B1D6E54-7C0B-4C8E-9C36-7E570000000A"
#else
  #define AppDir     "{autopf}\Nebula Tide"
  #define Vst3Dir    "{commoncf64}\VST3"
  #define SharedDir  "{commonappdata}\Nebula Tide"
  #define OwnDir     "{commonappdata}\Nebula Tide V1"
  #define DocsDir    "{userdocs}\Amanorsac Studio\Nebula Tide"
  #define KeyRoot    "HKLM64"
  #define IdV1       "7E2B9C41-0A63-4E5B-9B1D-4A2C6F1E8B30"
  #define IdV2       "C4F18A7D-52E9-4B36-8A11-9D73E0B4C215"
  #define IdX        "7E2B9D31-6A4F-4C58-B0D7-3F1C85A6E942"
#endif

[Setup]
AppId={{{#IdV1}}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={#AppDir}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputBaseFilename=NebulaTide-{#AppVersion}-Setup
OutputDir=output
SetupIconFile=..\build\NebulaTide_artefacts\JuceLibraryCode\icon.ico
UninstallDisplayIcon={app}\Nebula Tide.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
#ifdef TestRoot
PrivilegesRequired=lowest
#else
PrivilegesRequired=admin
#endif
; Start the uninstall list afresh. Earlier versions put the shared sound library
; on it, and by default an update keeps those old entries.
UninstallLogMode=overwrite

[Tasks]
Name: "vst3"; Description: "Install VST3 plugin (for DAWs such as Ableton, Cubase, Reaper, FL Studio)"; GroupDescription: "Components:"
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
; standalone app
Source: "{#BuildDir}\Standalone\Nebula Tide.exe"; DestDir: "{app}"; Flags: ignoreversion
; The encrypted sound container, shared by the app and the VST3
; — C:\ProgramData\Nebula Tide V1\NebulaTide.ntlib
#if FileExists(Sounds)
; Not the "Nebula Tide" folder, which version 2 up to 2.2.4 and Nebula Tide X
; use: their library lacks sixteen of version 1's sounds, and is not ours to
; replace.
Source: "{#Sounds}"; DestDir: "{#OwnDir}"; DestName: "NebulaTide.ntlib"; Flags: ignoreversion
#endif

; VST3 into the system VST3 folder
Source: "{#BuildDir}\VST3\Nebula Tide.vst3\*"; DestDir: "{#Vst3Dir}\Nebula Tide.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3

[InstallDelete]
; remove the old unencrypted sound folders left by versions up to 1.1.7
Type: filesandordirs; Name: "{#SharedDir}\presets"
Type: filesandordirs; Name: "{app}\presets"
Type: filesandordirs; Name: "{#Vst3Dir}\presets"

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\Nebula Tide.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\Nebula Tide.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Nebula Tide.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

[Code]
// Where version 1 kept its library up to 1.3.3.
function SharedFile: String;
begin
  Result := ExpandConstant('{#SharedDir}\NebulaTide.ntlib');
end;

function Installed(Id: String): Boolean;
begin
  Result := RegKeyExists({#KeyRoot}, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{' + Id + '}_is1');
end;

// Version 2 up to 2.2.4 and Nebula Tide X read their sounds from that folder.
function SharedFileInUse: Boolean;
begin
  Result := Installed('{#IdV2}') or Installed('{#IdX}');
end;

procedure RemoveSharedFile;
begin
  DeleteFile(SharedFile);
  RemoveDir(ExtractFileDir(SharedFile));      // only if nothing else is in it
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Size: Integer;
begin
#if FileExists(Sounds)
  // Version 1's old copy is no longer read. A larger file is version 2's.
  if (CurStep = ssPostInstall) and not SharedFileInUse and FileExists(SharedFile)
     and FileSize(SharedFile, Size) and (Size <= {#FileSize(Sounds)}) then
    RemoveSharedFile;
#endif
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if (Step = usPostUninstall) and not SharedFileInUse then
    RemoveSharedFile;
end;
