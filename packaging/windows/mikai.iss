; Compile only through package.ps1, which supplies an explicit validated file
; inventory. No recursive source glob, downloaded AI payload or state deletion.
#ifndef AppVersion
  #error AppVersion must be supplied by package.ps1
#endif
#ifndef StageDir
  #error StageDir must be supplied by package.ps1
#endif
#ifndef OutputDir
  #error OutputDir must be supplied by package.ps1
#endif
#ifndef PayloadFiles
  #error PayloadFiles must be supplied by package.ps1
#endif

[Setup]
AppId={{0D3BBE76-AC5C-48E3-9EBF-8563798364AA}
AppName=Mikai Ja Nai
AppVersion={#AppVersion}
AppVerName=Mikai Ja Nai {#AppVersion}
#ifndef VersionInfoVersion
  #define VersionInfoVersion AppVersion + ".0"
#endif
VersionInfoVersion={#VersionInfoVersion}
VersionInfoDescription=Mikai Ja Nai Setup
DefaultDirName={localappdata}\Programs\Mikai
DefaultGroupName=Mikai Ja Nai
DisableProgramGroupPage=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=mikai-{#AppVersion}-windows-x64-setup
SetupIconFile=..\..\resources\app\mikai.ico
UninstallDisplayIcon={app}\mikai.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
DisableWelcomePage=no
LicenseFile={#StageDir}\LICENSE
CloseApplications=yes
CloseApplicationsFilter=mikai.exe
RestartApplications=no
Uninstallable=yes
UninstallLogMode=append
UsePreviousAppDir=yes
UsePreviousTasks=yes
ChangesAssociations=yes
; Deliberately unsigned; do not imply a trusted publisher or auto-elevation.

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
#include PayloadFiles

[Icons]
Name: "{group}\Mikai Ja Nai"; Filename: "{app}\mikai.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Mikai Ja Nai"; Filename: "{app}\mikai.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\mikai.exe"; Description: "Launch Mikai Ja Nai"; Flags: nowait postinstall skipifsilent unchecked

[Registry]
; URI registration uses no unconditional uninstall flags: the owner and
; executable must still match when the uninstall code removes each value.
Root: HKCU; Subkey: "Software\Classes\Mikai.Playback"; ValueType: string; ValueName: "MikaiRegistrationOwner"; ValueData: "{{7D1829D9-6F44-47BA-B79B-871D57145C86}"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\Mikai.Playback"; ValueType: string; ValueName: ""; ValueData: "URL:Mikai Ja Nai playback link"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\Mikai.Playback"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\Mikai.Playback\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mikai.exe"",0"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\Mikai.Playback\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mikai.exe"" -- ""%1"""; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\mikai-janai"; ValueType: string; ValueName: "MikaiRegistrationOwner"; ValueData: "{{7D1829D9-6F44-47BA-B79B-871D57145C86}"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\mikai-janai"; ValueType: string; ValueName: ""; ValueData: "URL:Mikai Ja Nai playback link"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\mikai-janai"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\mikai-janai\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\mikai.exe"",0"; Check: CanRegisterPlaybackLinks
Root: HKCU; Subkey: "Software\Classes\mikai-janai\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\mikai.exe"" -- ""%1"""; Check: CanRegisterPlaybackLinks

; Video/default/startup integrations remain opt-in within the application.
; Playback links are advertised at install. Cleanup requires the exact executable
; AND ownership marker, never only a product or protocol name.
[Code]
const
  CurrentVersion = '{#AppVersion}';
  // Inno registers a per-user install here; the AppId braces are literal.
  InstalledProductKey =
    'Software\Microsoft\Windows\CurrentVersion\Uninstall\{0D3BBE76-AC5C-48E3-9EBF-8563798364AA}_is1';
  RegistrationOwner = '{7D1829D9-6F44-47BA-B79B-871D57145C86}';
  OwnerValue = 'MikaiRegistrationOwner';
  AppKey = 'Software\Mikai\DefaultVideoPlayer';
  ProgIdKey = 'Software\Classes\Mikai.Video';
  PlaybackProgIdKey = 'Software\Classes\Mikai.Playback';
  PlaybackProtocolKey = 'Software\Classes\mikai-janai';
  CapabilitiesKey = 'Software\Mikai\DefaultVideoPlayer\Capabilities';
  RegisteredAppsKey = 'Software\RegisteredApplications';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

var
  InstalledVersion: String;
  InstallMode: String;
  WelcomeLabel2Base: String;
  FinishedLabelBase: String;

function VersionPart(Value: String; Index: Integer): Integer;
var
  Separator, I: Integer;
begin
  Result := 0;
  for I := 1 to Index - 1 do
  begin
    Separator := Pos('.', Value);
    if Separator = 0 then exit;
    Value := Copy(Value, Separator + 1, Length(Value));
  end;
  Separator := Pos('.', Value);
  if Separator > 0 then
    Value := Copy(Value, 1, Separator - 1);
  Result := StrToIntDef(Trim(Value), 0);
end;

function CompareVersions(A, B: String): Integer;
var
  I, Left, Right: Integer;
begin
  Result := 0;
  for I := 1 to 4 do
  begin
    Left := VersionPart(A, I);
    Right := VersionPart(B, I);
    if Left < Right then
    begin
      Result := -1;
      exit;
    end;
    if Left > Right then
    begin
      Result := 1;
      exit;
    end;
  end;
end;

function DetectionInstalledVersion(): String;
begin
  Result := '';
  if not RegQueryStringValue(HKCU, InstalledProductKey, 'DisplayVersion', Result) then
    Result := '';
end;

function DetectionInstalledDir(): String;
begin
  // Same value Inno reads for UsePreviousAppDir. {app} is not expandable on
  // the Welcome page because the destination page has not initialised it yet.
  Result := '';
  if not RegQueryStringValue(HKCU, InstalledProductKey, 'Inno Setup: App Path', Result) then
    Result := '';
end;

function InitializeSetup(): Boolean;
var
  Comparison: Integer;
begin
  Result := True;
  InstalledVersion := DetectionInstalledVersion();
  InstallMode := 'install';
  if InstalledVersion = '' then exit;
  Comparison := CompareVersions(InstalledVersion, CurrentVersion);
  if Comparison = 0 then
    // Same number does not mean the same build; Setup cannot order two builds.
    InstallMode := 'sameversion'
  else if Comparison < 0 then
    InstallMode := 'upgrade'
  else
    InstallMode := 'downgrade';
  if InstallMode = 'downgrade' then
  begin
    Log('Refusing downgrade: installed ' + InstalledVersion + ' is newer than ' + CurrentVersion);
    if not WizardSilent then
      MsgBox('Mikai Ja Nai ' + InstalledVersion + ' is newer than the ' + CurrentVersion +
        ' package in this setup. Setup will not replace a newer installation. ' +
        'Uninstall it first if you really need the older version.', mbError, MB_OK);
    Result := False;
  end;
end;

procedure InitializeWizard();
begin
  WelcomeLabel2Base := WizardForm.WelcomeLabel2.Caption;
  FinishedLabelBase := WizardForm.FinishedLabel.Caption;
end;

procedure UpdateInstallModePage();
var
  ModeText, NextCaption, Where, Destination: String;
begin
  if WizardSilent then exit;
  Destination := DetectionInstalledDir();
  Where := ' is already installed';
  if Destination <> '' then
    Where := Where + ' at ' + Destination;
  NextCaption := '';
  if InstallMode = 'sameversion' then
  begin
    ModeText := 'Mikai Ja Nai ' + InstalledVersion + Where + '.' + #13#10 + #13#10 +
      'This package contains version ' + CurrentVersion + '. Both report the same ' +
      'version number, so Setup cannot determine which build is newer.' + #13#10 + #13#10 +
      'Choosing Update updates or repairs the existing installation in place, ' +
      'reinstalling its files and keeping your settings. You can confirm or change ' +
      'the destination on the next pages.';
    NextCaption := 'Update';
  end
  else if InstallMode = 'upgrade' then
  begin
    ModeText := 'Mikai Ja Nai ' + InstalledVersion + Where + '.' + #13#10 + #13#10 +
      'This package contains version ' + CurrentVersion + '. Choosing Update will ' +
      'update the existing installation. You can confirm or change the destination ' +
      'on the next pages.';
    NextCaption := 'Update';
  end
  else if InstallMode = 'install' then
    ModeText := 'No registered Mikai Ja Nai installation was found for this Windows user.' + #13#10 + #13#10 +
      'Setup will install version ' + CurrentVersion + '. Portable or manually copied ' +
      'copies are not detected automatically, so if you already use one, select its ' +
      'folder on the following pages. Setup installs only to the folder you choose.'
  else
    exit;

  WizardForm.WelcomeLabel2.Caption :=
    WelcomeLabel2Base + #13#10#13#10 + ModeText;
  if NextCaption <> '' then
    WizardForm.NextButton.Caption := NextCaption;
end;

procedure UpdateFinishedPage();
var
  ModeText: String;
begin
  if InstallMode = 'sameversion' then
    ModeText := 'Mikai Ja Nai ' + CurrentVersion + ' was updated or repaired successfully.'
  else if InstallMode = 'upgrade' then
    ModeText := 'Mikai Ja Nai was upgraded from ' + InstalledVersion + ' to ' +
      CurrentVersion + '.'
  else
    exit;
  WizardForm.FinishedLabel.Caption :=
    FinishedLabelBase + #13#10#13#10 + ModeText;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpWelcome then
    UpdateInstallModePage
  else if CurPageID = wpFinished then
    UpdateFinishedPage;
end;

function SameRegistryString(const Key, Name, Expected: String): Boolean;
var
  Actual: String;
begin
  Result := RegQueryStringValue(HKCU, Key, Name, Actual) and
    (CompareText(Actual, Expected) = 0);
end;

function CanRegisterPlaybackLinks(): Boolean;
begin
  Result :=
    ((not RegKeyExists(HKCU, PlaybackProgIdKey)) or
      SameRegistryString(PlaybackProgIdKey, OwnerValue, RegistrationOwner)) and
    ((not RegKeyExists(HKCU, PlaybackProtocolKey)) or
      SameRegistryString(PlaybackProtocolKey, OwnerValue, RegistrationOwner));
  if not Result then
    Log('Preserving a playback-link registration not owned by Mikai Ja Nai');
end;

procedure DeleteValue(const Key, Name: String);
begin
  if RegValueExists(HKCU, Key, Name) then
    if not RegDeleteValue(HKCU, Key, Name) then
      Log('Could not remove owned registry value HKCU\' + Key + '\' + Name);
end;

procedure PruneKey(const Key: String);
begin
  // This API removes ONLY an empty key. Never use RegDeleteKeyIncludingSubkeys.
  if not RegDeleteKeyIfEmpty(HKCU, Key) then
    Log('Retaining non-empty or inaccessible registry key HKCU\' + Key);
end;

function SameOwnedDisplayValue(const Key, Name, EnglishValue,
  UkrainianValue, LegacyEnglishValue, LegacyUkrainianValue: String): Boolean;
begin
  Result := SameRegistryString(Key, Name, EnglishValue) or
    SameRegistryString(Key, Name, UkrainianValue) or
    SameRegistryString(Key, Name, LegacyEnglishValue) or
    SameRegistryString(Key, Name, LegacyUkrainianValue);
end;

procedure RemoveContextVerb(const Extension, Command, Icon: String);
var
  Key: String;
begin
  Key := 'Software\Classes\SystemFileAssociations\' + Extension + '\shell\Mikai.OpenVideo';
  if not SameRegistryString(Key, OwnerValue, RegistrationOwner) or
     not SameRegistryString(Key + '\command', '', Command) then
    exit;
  DeleteValue(Key + '\command', '');
  // Remove only known localized values written by Mikai; preserve user edits.
  if SameOwnedDisplayValue(Key, '', 'Open with Mikai Ja Nai',
    'Відкрити за допомогою Mikai Ja Nai', 'Open with Mikai',
    'Відкрити за допомогою Mikai') then DeleteValue(Key, '');
  if SameRegistryString(Key, 'Icon', Icon) then DeleteValue(Key, 'Icon');
  DeleteValue(Key, OwnerValue);
  PruneKey(Key + '\command');
  PruneKey(Key);
end;

procedure RemovePlaybackLinkRegistration(const Key, Command, Icon: String);
begin
  if not SameRegistryString(Key, OwnerValue, RegistrationOwner) or
     not SameRegistryString(Key + '\shell\open\command', '', Command) then
    exit;
  DeleteValue(Key + '\shell\open\command', '');
  if SameRegistryString(Key, '', 'URL:Mikai Ja Nai playback link') then
    DeleteValue(Key, '');
  if SameRegistryString(Key, 'URL Protocol', '') then
    DeleteValue(Key, 'URL Protocol');
  if SameRegistryString(Key + '\DefaultIcon', '', Icon) then
    DeleteValue(Key + '\DefaultIcon', '');
  DeleteValue(Key, OwnerValue);
  PruneKey(Key + '\shell\open\command');
  PruneKey(Key + '\shell\open');
  PruneKey(Key + '\shell');
  PruneKey(Key + '\DefaultIcon');
  PruneKey(Key);
end;

procedure RemoveDefaultRegistration(const Command, Icon: String);
var
  Associations: String;
  Extensions: TArrayOfString;
  I: Integer;
begin
  if not SameRegistryString(AppKey, OwnerValue, RegistrationOwner) or
     not SameRegistryString(ProgIdKey, OwnerValue, RegistrationOwner) or
     not SameRegistryString(ProgIdKey + '\shell\open\command', '', Command) then
    exit;
  // Never touch extension defaults, UserChoice, OpenWith lists or another
  // installation's capabilities published under a different command.
  if SameRegistryString(RegisteredAppsKey, 'Mikai', CapabilitiesKey) then
    DeleteValue(RegisteredAppsKey, 'Mikai');
  Extensions := ['.mkv', '.mp4', '.webm', '.avi', '.mov', '.m4v',
    '.ts', '.m2ts', '.mpeg', '.mpg', '.flv'];
  Associations := CapabilitiesKey + '\FileAssociations';
  for I := 0 to GetArrayLength(Extensions) - 1 do
    if SameRegistryString(Associations, Extensions[I], 'Mikai.Video') then
      DeleteValue(Associations, Extensions[I]);
  if SameRegistryString(CapabilitiesKey, 'ApplicationName', 'Mikai Ja Nai') or
     SameRegistryString(CapabilitiesKey, 'ApplicationName', 'Mikai') then
    DeleteValue(CapabilitiesKey, 'ApplicationName');
  if SameOwnedDisplayValue(CapabilitiesKey, 'ApplicationDescription',
    'Play local video files with Mikai Ja Nai.',
    'Відтворюйте локальні відеофайли за допомогою Mikai Ja Nai.',
    'Play local video files with Mikai.',
    'Відтворюйте локальні відеофайли за допомогою Mikai.') then
    DeleteValue(CapabilitiesKey, 'ApplicationDescription');
  if SameRegistryString(CapabilitiesKey, 'ApplicationIcon', Icon) then
    DeleteValue(CapabilitiesKey, 'ApplicationIcon');
  DeleteValue(AppKey, OwnerValue);
  DeleteValue(ProgIdKey + '\shell\open\command', '');
  if SameRegistryString(ProgIdKey + '\DefaultIcon', '', Icon) then
    DeleteValue(ProgIdKey + '\DefaultIcon', '');
  if SameOwnedDisplayValue(ProgIdKey, '', 'Mikai Ja Nai video file',
    'Відеофайл Mikai Ja Nai', 'Mikai video file',
    'Відеофайл Mikai') then DeleteValue(ProgIdKey, '');
  DeleteValue(ProgIdKey, OwnerValue);
  if SameRegistryString(CapabilitiesKey + '\UrlAssociations',
    'mikai-janai', 'Mikai.Playback') then
    DeleteValue(CapabilitiesKey + '\UrlAssociations', 'mikai-janai');
  PruneKey(CapabilitiesKey + '\UrlAssociations');
  PruneKey(Associations);
  PruneKey(CapabilitiesKey);
  PruneKey(AppKey);
  PruneKey(ProgIdKey + '\shell\open\command');
  PruneKey(ProgIdKey + '\shell\open');
  PruneKey(ProgIdKey + '\shell');
  PruneKey(ProgIdKey + '\DefaultIcon');
  PruneKey(ProgIdKey);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Exe, Command, LinkCommand, Icon: String;
  Extensions: TArrayOfString;
  I: Integer;
begin
  if CurUninstallStep <> usUninstall then exit;
  Exe := ExpandConstant('{app}\mikai.exe');
  Command := '"' + Exe + '" --open-video "%1"';
  LinkCommand := '"' + Exe + '" -- "%1"';
  Icon := '"' + Exe + '",0';
  if SameRegistryString(RunKey, 'Mikai', '"' + Exe + '"') then
    DeleteValue(RunKey, 'Mikai');
  Extensions := ['.mkv', '.mp4', '.webm', '.avi', '.mov', '.m4v',
    '.ts', '.m2ts', '.mpeg', '.mpg', '.flv'];
  for I := 0 to GetArrayLength(Extensions) - 1 do
    RemoveContextVerb(Extensions[I], Command, Icon);
  RemoveDefaultRegistration(Command, Icon);
  RemovePlaybackLinkRegistration(PlaybackProgIdKey, LinkCommand, Icon);
  RemovePlaybackLinkRegistration(PlaybackProtocolKey, LinkCommand, Icon);
  // Retain the existing settings-reset policy within this application's exact
  // QSettings namespace. Other Mikai products and moved registrations survive.
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Mikai\Mikai Wrapper');
  PruneKey('Software\Mikai');
end;
