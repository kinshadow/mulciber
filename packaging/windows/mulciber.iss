; The Windows installer, for Inno Setup 6.3 or later. It installs exactly what is in the portable .zip:
;
;   ISCC /DSource=<folder of the unpacked .zip> /DOutput=<folder for the installer> mulciber.iss
;
; See docs/distribution.md for what it must do.

#ifndef Source
  #error "Say where the unpacked package is, with /DSource=<folder>"
#endif
#ifndef Output
  #define Output "."
#endif
#define Version GetStringFileInfo(AddBackslash(Source) + "bin\mulciber.exe", "ProductVersion")
#if Version == ""
  #error "There is no bin\mulciber.exe with a version in the source folder"
#endif
#define Id "io.github.kinshadow.mulciber"
#define ModelId Id + ".model"
#dim Extensions[10] {".3mf", ".stl", ".obj", ".ply", ".gltf", ".glb", ".dae", ".fbx", ".3ds", ".off"}
#define Program "{app}\bin\mulciber.exe"

[Setup]
; Never change this: it is how a later version finds an earlier one.
AppId={#Id}
AppName=Mulciber
AppVersion={#Version}
AppPublisher=io.github.kinshadow
AppComments=View and edit 3D models for printing
VersionInfoVersion={#Version}
DefaultDirName={autopf}\Mulciber
LicenseFile={#AddBackslash(Source)}licenses\Mulciber.txt
; For one user at first, without administrator rights. Asks whether it is for everyone instead.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; The oldest that Qt supports.
MinVersion=10.0.17763
; The app holds this while it runs. Setup asks the user to close it, and never ends it by itself, so
; that unsaved work can be saved.
AppMutex={#Id},Global\{#Id}
CloseApplications=no
; Half of a new version over an old one would not start.
AllowCancelDuringInstall=no
DisableProgramGroupPage=yes
ChangesAssociations=yes
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\icon\mulciber.ico
UninstallDisplayIcon={#Program}
UninstallDisplayName=Mulciber
OutputDir={#Output}
OutputBaseFilename=Mulciber-{#Version}-windows-x64

[Tasks]
Name: startmenu; Description: "Add Mulciber to the Start menu"
Name: desktop; Description: "Put an icon on the desktop"; Flags: unchecked
Name: openwith; Description: "Offer Mulciber under ""Open with"" for 3MF, STL, OBJ and other 3D files. This doesn't change which program opens them"

[InstallDelete]
; What an earlier version had there and this one may not have. Only in a folder that has Mulciber.
Type: filesandordirs; Name: "{app}\bin\mulciber_plugins"; Check: HasEarlierVersion
Type: filesandordirs; Name: "{app}\bin\mulciber_python"; Check: HasEarlierVersion
Type: filesandordirs; Name: "{app}\licenses"; Check: HasEarlierVersion
Type: filesandordirs; Name: "{app}\plugins"; Check: HasEarlierVersion
Type: filesandordirs; Name: "{app}\qml"; Check: HasEarlierVersion
Type: filesandordirs; Name: "{app}\translations"; Check: HasEarlierVersion
; For a choice that is no longer wanted.
Type: files; Name: "{autoprograms}\Mulciber.lnk"; Tasks: not startmenu
Type: files; Name: "{autodesktop}\Mulciber.lnk"; Tasks: not desktop

[Files]
Source: "{#AddBackslash(Source)}*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Mulciber"; Filename: "{#Program}"; Tasks: startmenu
Name: "{autodesktop}\Mulciber"; Filename: "{#Program}"; Tasks: desktop

[Registry]
; A kind of file that Mulciber opens. Nothing uses it until the user chooses it.
Root: HKA; Subkey: "Software\Classes\{#ModelId}"; ValueType: string; ValueData: "3D model"; Flags: uninsdeletekey; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#ModelId}\DefaultIcon"; ValueType: string; ValueData: "{#Program},0"; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#ModelId}\shell\open"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "Mulciber"; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#ModelId}\shell\open\command"; ValueType: string; ValueData: """{#Program}"" ""%1"""; Tasks: openwith
; The list in the settings of Windows, under Default apps.
Root: HKA; Subkey: "Software\{#Id}"; Flags: uninsdeletekey; Tasks: openwith
Root: HKA; Subkey: "Software\{#Id}\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Mulciber"; Tasks: openwith
Root: HKA; Subkey: "Software\{#Id}\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "View and edit 3D models for printing"; Tasks: openwith
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "Mulciber"; ValueData: "Software\{#Id}\Capabilities"; Flags: uninsdeletevalue; Tasks: openwith
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: none; ValueName: "Mulciber"; Flags: deletevalue; Tasks: not openwith
Root: HKA; Subkey: "Software\{#Id}"; ValueType: none; Flags: deletekey; Tasks: not openwith
Root: HKA; Subkey: "Software\Classes\{#ModelId}"; ValueType: none; Flags: deletekey; Tasks: not openwith
#sub OpenWith
Root: HKA; Subkey: "Software\{#Id}\Capabilities\FileAssociations"; ValueType: string; ValueName: "{#Extensions[Number]}"; ValueData: "{#ModelId}"; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#Extensions[Number]}"; Flags: uninsdeletekeyifempty; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#Extensions[Number]}\OpenWithProgids"; Flags: uninsdeletekeyifempty; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#Extensions[Number]}\OpenWithProgids"; ValueType: string; ValueName: "{#ModelId}"; ValueData: ""; Flags: uninsdeletevalue; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\{#Extensions[Number]}\OpenWithProgids"; ValueType: none; ValueName: "{#ModelId}"; Flags: deletevalue; Tasks: not openwith
#endsub
#define Number
#for {Number = 0; Number < 10; Number++} OpenWith

[Run]
Filename: "{#Program}"; Description: "Start Mulciber"; Flags: nowait postinstall skipifsilent
; After an update from inside the app. Never with administrator rights.
Filename: "{#Program}"; Parameters: "{code:FileToOpen}"; Flags: nowait runasoriginaluser; Check: StartsAgain

[Code]
{ The app starts this with /UPDATE=1 while it ends itself, so that may take a moment. If it still runs
  after that, such as with a second window, the usual question about AppMutex comes. }
function InitializeSetup: Boolean;
var
  Tries: Integer;
begin
  if ExpandConstant('{param:UPDATE|0}') = '1' then
    for Tries := 1 to 60 do
    begin
      if not CheckForMutexes('{#Id},Global\{#Id}') then
        break;
      Sleep(250);
    end;
  Result := True;
end;

function StartsAgain: Boolean;
begin
  Result := ExpandConstant('{param:STARTAPP|0}') = '1';
end;

function FileToOpen(Param: String): String;
begin
  Result := ExpandConstant('{param:OPENFILE|}');
  if Result <> '' then
    Result := '"' + Result + '"';
end;

function HasEarlierVersion: Boolean;
begin
  Result := FileExists(ExpandConstant('{#Program}'));
end;

{ Where the app keeps the profile, logs and recovery copies of this user. }
function DataFolder: String;
begin
  Result := ExpandConstant('{localappdata}\io.github.kinshadow\mulciber');
end;

function WantsNoData: Boolean;
begin
  if UninstallSilent then
    Result := ExpandConstant('{param:REMOVEDATA|0}') = '1'
  else
    Result := MsgBox('Do you also want to delete your settings, and any unsaved work that Mulciber kept?' + #13#10#13#10 +
      DataFolder + #13#10#13#10 + 'Choose No if you may install Mulciber again.',
      mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if (Step = usPostUninstall) and DirExists(DataFolder) and WantsNoData then
  begin
    DelTree(DataFolder, True, True, True);
    { Only if it is empty. }
    RemoveDir(ExtractFileDir(DataFolder));
  end;
end;
