; Nebula Tide — Inno Setup installer script
; Build (from project root):
;   ISCC.exe /DAppVersion=2.0.0 installer\NebulaTide.iss

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif
#define AppName "Nebula Tide V2"
#define AppPublisher "Amanorsac Studio"
#ifndef BuildDir
  #define BuildDir "..\build\NebulaTide_artefacts\Release"
#endif
#ifndef Sounds
  #define Sounds "..\NebulaTide.ntlib"
#endif

; /DTestRoot=<empty folder> makes a copy that installs into that folder without
; administrator rights and touches nothing else: for checking, never for release.
#ifdef TestRoot
  #define AppDir     TestRoot + "\app-v2"
  #define Vst3Dir    TestRoot + "\vst3"
  #define SharedDir  TestRoot + "\data\Nebula Tide"
  #define OwnDir     TestRoot + "\data\Nebula Tide V2"
  #define DocsDir    TestRoot + "\docs"
  #define KeyRoot    "HKCU"
  #define IdV1       "0B1D6E54-7C0B-4C8E-9C36-7E5700000001"
  #define IdV2       "0B1D6E54-7C0B-4C8E-9C36-7E5700000002"
  #define IdX        "0B1D6E54-7C0B-4C8E-9C36-7E570000000A"
#else
  #define AppDir     "{autopf}\Nebula Tide V2"
  #define Vst3Dir    "{commoncf64}\VST3"
  #define SharedDir  "{commonappdata}\Nebula Tide"
  #define OwnDir     "{commonappdata}\Nebula Tide V2"
  #define DocsDir    "{userdocs}\Amanorsac Studio\Nebula Tide"
  #define KeyRoot    "HKLM64"
  #define IdV1       "7E2B9C41-0A63-4E5B-9B1D-4A2C6F1E8B30"
  #define IdV2       "C4F18A7D-52E9-4B36-8A11-9D73E0B4C215"
  #define IdX        "7E2B9D31-6A4F-4C58-B0D7-3F1C85A6E942"
#endif

[Setup]
; a different GUID from version 1, so Windows installs this beside it
; rather than treating it as an upgrade and uninstalling the old one
AppId={{{#IdV2}}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={#AppDir}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputBaseFilename=NebulaTide-{#AppVersion}-Setup
OutputDir=output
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
SetupIconFile=..\build\NebulaTide_artefacts\JuceLibraryCode\icon.ico
UninstallDisplayIcon={app}\Nebula Tide V2.exe

[Tasks]
Name: "vst3"; Description: "Install VST3 plugin (for DAWs such as Ableton, Cubase, Reaper, FL Studio)"; GroupDescription: "Components:"
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

; ─────────────────────────────────────────────────────────────────────────
;  The sound library is 264 MB and people should be able to see where it is
;  going and put it somewhere else — a second drive, or off the system disk.
;  It also gives anyone whose install goes wrong a path to point the app at
;  afterwards, instead of a blank screen with nowhere to go.
; ─────────────────────────────────────────────────────────────────────────
[Code]
var
  SoundsPage: TInputDirWizardPage;

function SameDir(A, B: String): Boolean;
begin
  Result := CompareText(RemoveBackslashUnlessRoot(Trim(A)), RemoveBackslashUnlessRoot(Trim(B))) = 0;
end;

function OwnDir: String;
begin
  Result := ExpandConstant('{#OwnDir}');
end;

// Version 1's folder. Version 2 shared it up to 2.2.4, and Nebula Tide X uses it.
function SharedDir: String;
begin
  Result := ExpandConstant('{#SharedDir}');
end;

// Documents\Amanorsac Studio\<Product>\ - the same place productDataDir()
// in PluginProcessor.cpp looks. If one moves, the other moves with it.
function PointerFile: String;
begin
  Result := ExpandConstant('{#DocsDir}') + '\library-path.txt';
end;

function PointerDir: String;
var
  Text: AnsiString;
begin
  Result := '';
  if LoadStringFromFile(PointerFile, Text) then
  begin
    Result := Trim(UTF8Decode(Text));           // the app writes UTF-8
    if Result = '' then
      Result := Trim(String(Text));             // older installers did not
  end;
end;

procedure InitializeWizard;
var
  Chosen: String;
begin
  SoundsPage := CreateInputDirPage(wpSelectComponents,
    'Sound Library Location',
    'Where should the Nebula Tide V2 sounds be installed?',
    'The sound library is about 264 MB. It is shared by the app and the plugin,' + #13#10 +
    'so both read it from the same place.' + #13#10 + #13#10 +
    'You can change this later in the app under SETTINGS, and the app can be' + #13#10 +
    'pointed at this folder again if anything goes wrong.',
    False, '');
  SoundsPage.Add('');

  // A folder the person picked is kept. The shared one was only ever the old
  // default, so an update moves to version 2's own.
  Chosen := PointerDir;
  if (Chosen = '') or SameDir(Chosen, SharedDir) or not DirExists(Chosen) then
    Chosen := OwnDir;
  SoundsPage.Values[0] := Chosen;
end;

function NextButtonClick(PageID: Integer): Boolean;
begin
  Result := True;
  if (PageID = SoundsPage.ID) and SameDir(SoundsPage.Values[0], SharedDir) then
  begin
    SuppressibleMsgBox('That folder belongs to Nebula Tide 1. Please choose another one.', mbError, MB_OK, IDOK);
    SoundsPage.Values[0] := OwnDir;
    Result := False;
  end;
end;

function SoundsDir(Param: String): String;
begin
  Result := SoundsPage.Values[0];
end;

// The app searches its own folder without being told, so library-path.txt is
// needed only for a folder somebody picked.
procedure CurStepChanged(CurStep: TSetupStep);
var
  Old: String;
  Lines: TArrayOfString;
begin
  if CurStep <> ssPostInstall then Exit;
  if SameDir(SoundsPage.Values[0], OwnDir) then
  begin
    // A picked folder that is not there right now, such as on a drive that is
    // unplugged, is still their choice: leave the file alone.
    Old := PointerDir;
    if (Old <> '') and (SameDir(Old, SharedDir) or DirExists(Old)) then
      DeleteFile(PointerFile);
  end
  else
  begin
    ForceDirectories(ExtractFileDir(PointerFile));
    SetArrayLength(Lines, 1);
    Lines[0] := SoundsPage.Values[0];
    SaveStringsToUTF8FileWithoutBOM(PointerFile, Lines, False);
  end;
end;

[Files]
; standalone app
Source: "{#BuildDir}\Standalone\Nebula Tide V2.exe"; DestDir: "{app}"; Flags: ignoreversion

; the encrypted sound container, into the folder chosen on the Sound Library page
#if FileExists(Sounds)
Source: "{#Sounds}"; DestDir: "{code:SoundsDir}"; DestName: "NebulaTide.ntlib"; Flags: ignoreversion
#endif

; attribution for the Creative Commons material in the library (CC-BY requires
; the credit to travel with the work, so it ships beside the app)
#if FileExists("..\CREDITS.txt")
Source: "..\CREDITS.txt"; DestDir: "{app}"; Flags: ignoreversion
#endif

; VST3 into the system VST3 folder
Source: "{#BuildDir}\VST3\Nebula Tide V2.vst3\*"; DestDir: "{#Vst3Dir}\Nebula Tide V2.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3

[InstallDelete]
; remove the old unencrypted sound folders left by versions up to 1.1.7
Type: filesandordirs; Name: "{app}\presets"

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\Nebula Tide V2.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\Nebula Tide V2.exe"; Tasks: desktopicon

[Run]
; runasoriginaluser: setup runs as administrator, and without this flag the app
; launched from the final page inherits that, and Windows silently refuses
; drag and drop from Explorer (a normal-rights process) into an elevated window.
Filename: "{app}\Nebula Tide V2.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent runasoriginaluser
