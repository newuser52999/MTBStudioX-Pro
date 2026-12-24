; MTBStudioX Pro Editor installer (Inno Setup 6). Built by
; .github/workflows/windows-qt-editor.yml from the verified portable folder.
; Per-user install: no administrator rights, nothing outside the user's
; profile, clean uninstall. Pass /DAppVersion=... and /DSourceDir=...
#ifndef AppVersion
  #define AppVersion "0.0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\..\..\dist\MTBStudioX Pro Editor"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\..\..\dist"
#endif

[Setup]
AppId={{6F0B5D7E-3C8A-4B71-9E52-5B2D2A9C7E11}
AppName=MTBStudioX Pro Editor
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
VersionInfoProductVersion={#AppVersion}
AppPublisher=MTBStudioX
DefaultDirName={localappdata}\Programs\MTBStudioX Pro Editor
DefaultGroupName=MTBStudioX Pro
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=MTBStudioX-Pro-Editor-{#AppVersion}-x64-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\MTBStudioX Editor.exe
LicenseFile={#SourceDir}\THIRD_PARTY_NOTICES.txt

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\MTBStudioX Pro Editor"; Filename: "{app}\MTBStudioX Editor.exe"
Name: "{autoprograms}\MTBStudioX Pro (runtime)"; Filename: "{app}\MTBStudioX Pro.exe"
Name: "{autoprograms}\MTBStudioX Test Cinema GPU"; Filename: "{app}\Test Cinema GPU.cmd"; WorkingDir: "{app}"; IconFilename: "{app}\MTBStudioX Editor.exe"

[Registry]
; Double-clicking a .mtbx project opens it in the editor (per-user only).
Root: HKCU; Subkey: "Software\Classes\.mtbx"; ValueType: string; ValueData: "MTBStudioX.Project"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\MTBStudioX.Project"; ValueType: string; ValueData: "MTBStudioX project"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\MTBStudioX.Project\shell\open\command"; ValueType: string; ValueData: """{app}\MTBStudioX Editor.exe"" ""%1"""

[Run]
Filename: "{app}\MTBStudioX Editor.exe"; Description: "Start MTBStudioX Pro Editor"; Flags: nowait postinstall skipifsilent
