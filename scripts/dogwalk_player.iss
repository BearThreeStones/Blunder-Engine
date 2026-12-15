; Inno Setup 6 installer script for Dog Walk (Blunder Player).
; Build with:
;   ISCC.exe /DSourceDir="dist\DogWalkPlayer" /DOutputDir="dist" scripts\dogwalk_player.iss

#ifndef SourceDir
  #define SourceDir "..\dist\DogWalkPlayer"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={{8F9F4D2A-3C1E-4B8F-9A67-5D2E1B9E4A10}
AppName=Dog Walk
AppVersion=0.1.0
AppPublisher=Blunder Engine
DefaultDirName={localappdata}\Blunder\DogWalkPlayer
DefaultGroupName=Dog Walk
PrivilegesRequired=lowest
OutputDir={#OutputDir}
OutputBaseFilename=DogWalkPlayer-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Additional icons:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Dog Walk"; Filename: "{app}\engine_player.exe"; WorkingDir: "{app}"
Name: "{group}\Uninstall Dog Walk"; Filename: "{uninstallexe}"
Name: "{userdesktop}\Dog Walk"; Filename: "{app}\engine_player.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\engine_player.exe"; WorkingDir: "{app}"; Description: "Launch Dog Walk"; Flags: nowait postinstall skipifsilent
