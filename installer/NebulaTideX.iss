; Nebula Tide X - Inno Setup installer script
; Build (from project root):
;   ISCC.exe /DAppVersion=1.0.0 /DSounds=<path to NebulaTide.ntlib> installer\NebulaTideX.iss
;
; /DTestRoot=<empty folder> makes a copy that installs into that folder without
; administrator rights and touches nothing else: for checking, never for release.

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build-x\NebulaTideX_artefacts"
#endif
#ifndef Sounds
  #define Sounds "..\NebulaTide.ntlib"
#endif
#if !FileExists(Sounds)
  #error The sound library was not found. Pass /DSounds=<path to NebulaTide.ntlib>.
#endif
#ifndef VcRedist
  #error Pass /DVcRedist=<path to vc_redist.x64.exe>. Without it the app does not start on a clean computer.
#endif
#define AppName "Nebula Tide X"
#define Exe "Nebula Tide X.exe"

#ifdef TestRoot
  #define AppDir  TestRoot + "\app"
  #define Vst3Dir TestRoot + "\vst3"
  #define SoundsDefault TestRoot + "\sounds"
  #define DocsDir TestRoot + "\docs"
#else
  #define AppDir  "{autopf}\Nebula Tide X"
  #define Vst3Dir "{commoncf64}\VST3"
  #define SoundsDefault "{commonappdata}\Nebula Tide"
  #define DocsDir "{userdocs}\Amanorsac Studio\Nebula Tide"
#endif

[Setup]
; its own GUID, so it installs beside Nebula Tide and Nebula Tide V2
#ifdef TestRoot
AppId={{0B1D6E54-7C0B-4C8E-9C36-7E570000000A}
PrivilegesRequired=lowest
#else
AppId={{7E2B9D31-6A4F-4C58-B0D7-3F1C85A6E942}
PrivilegesRequired=admin
#endif
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Amanorsac Studio
VersionInfoVersion={#AppVersion}
DefaultDirName={#AppDir}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputBaseFilename=NebulaTideX-{#AppVersion}-Setup
OutputDir=output
Compression=lzma2/max
SolidCompression=yes
; The loops and transitions are in the app and again in the plugin. Looking back
; far enough to see that takes about 250 MB off the installer.
LZMAUseSeparateProcess=yes
LZMADictionarySize=393216
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
SetupIconFile={#BuildDir}\JuceLibraryCode\icon.ico
UninstallDisplayIcon={app}\{#Exe}

[Tasks]
Name: "vst3"; Description: "Install the VST3 plugin (for DAWs such as Studio One, Ableton, Cubase, Reaper, FL Studio)"; GroupDescription: "Components:"
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#BuildDir}\Release\Standalone\{#Exe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CREDITS.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\fonts\OFL-Geist.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Release\VST3\Nebula Tide X.vst3\*"; DestDir: "{#Vst3Dir}\Nebula Tide X.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3

; The sound library is the one Nebula Tide V2 uses, in the same place. One that
; is already there stays as it is, and uninstalling X leaves it alone while
; Nebula Tide 1 or V2 is installed (see CurUninstallStepChanged).
Source: "{#Sounds}"; DestDir: "{code:SoundsDir}"; DestName: "NebulaTide.ntlib"; Flags: onlyifdoesntexist uninsneveruninstall

; Microsoft's C++ runtime, which the app and the plugin need
Source: "{#VcRedist}"; DestDir: "{tmp}"; DestName: "vc_redist.x64.exe"; Flags: deleteafterinstall; Check: NeedsRuntime

[Icons]
#ifndef TestRoot
Name: "{group}\{#AppName}"; Filename: "{app}\{#Exe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#Exe}"; Tasks: desktopicon
#endif

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Installing Microsoft's C++ runtime..."; Check: NeedsRuntime
; runasoriginaluser: started as administrator, Windows would silently refuse
; drag and drop between the app and everything else, the DAW included.
Filename: "{app}\{#Exe}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Code]
var
  SoundsPage: TInputDirWizardPage;

// Where the library was put before, by this installer or by V2's.
function PointerFile: String;
begin
  Result := ExpandConstant('{#DocsDir}') + '\library-path.txt';
end;

function KnownSounds: String;
var
  Text: AnsiString;
begin
  Result := '';
  if LoadStringFromFile(PointerFile, Text) then
    if FileExists(AddBackslash(Trim(String(Text))) + 'NebulaTide.ntlib') then
      Result := Trim(String(Text));
end;

procedure InitializeWizard;
begin
  SoundsPage := CreateInputDirPage(wpSelectDir,
    'Sound Library Location',
    'Where should the Nebula Tide sounds be installed?',
    'The sound library is about 264 MB. The app, the plugin and Nebula Tide V2 all' + #13#10 +
    'share it. If it is already in this folder, it is used as it is.',
    False, '');
  SoundsPage.Add('');
  SoundsPage.Values[0] := KnownSounds;
  if SoundsPage.Values[0] = '' then
    SoundsPage.Values[0] := ExpandConstant('{#SoundsDefault}');
end;

function SoundsDir(Param: String): String;
begin
  Result := SoundsPage.Values[0];
end;

function NeedsRuntime: Boolean;
var
  Major, Minor: Cardinal;
begin
  Result := not (RegQueryDWordValue(HKLM64, 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'Major', Major)
             and RegQueryDWordValue(HKLM64, 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'Minor', Minor)
             and ((Major > 14) or ((Major = 14) and (Minor >= {#VcMinor}))));
end;

// Nebula Tide 1 and V2 read the same library.
function SoundsStillNeeded: Boolean;
begin
#ifdef TestAlone
  Result := False;
#else
  Result := RegKeyExists(HKLM64, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{C4F18A7D-52E9-4B36-8A11-9D73E0B4C215}_is1')
         or RegKeyExists(HKLM64, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7E2B9C41-0A63-4E5B-9B1D-4A2C6F1E8B30}_is1');
#endif
end;

// The app looks for this file first (userChosenLibraryDir in PluginProcessor.cpp).
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    ForceDirectories(ExtractFileDir(PointerFile));
    SaveStringToFile(PointerFile, SoundsPage.Values[0], False);
  end;
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Dir: String;
begin
  if (Step = usPostUninstall) and not SoundsStillNeeded then
  begin
    Dir := KnownSounds;
    if Dir <> '' then
    begin
      DeleteFile(AddBackslash(Dir) + 'NebulaTide.ntlib');
      RemoveDir(Dir);
    end;
  end;
end;
