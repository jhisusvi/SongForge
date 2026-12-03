; Instalador de Pillo Studio (Inno Setup). Se compila en GitHub Actions.
#ifndef AppVersion
  #define AppVersion "0.20.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build-pillo\PilloStudio_artefacts\Release"
#endif

[Setup]
AppId={{6C1B7A52-5E0B-4C7B-9C55-2F4C0B1D9A10}
AppName=Pillo Studio
AppVersion={#AppVersion}
AppPublisher=Jhisus
DefaultDirName={autopf}\Pillo Studio
DefaultGroupName=Pillo Studio
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
OutputDir=..\..\installer-out
OutputBaseFilename=PilloStudio-Setup
SetupIconFile=..\Resources\pillo_file.ico
UninstallDisplayIcon={app}\Pillo Studio.exe
WizardStyle=modern

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un icono en el escritorio"; GroupDescription: "Accesos directos:"

[Files]
Source: "{#BuildDir}\Pillo Studio.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Pillo Studio"; Filename: "{app}\Pillo Studio.exe"
Name: "{autodesktop}\Pillo Studio"; Filename: "{app}\Pillo Studio.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Pillo Studio.exe"; Description: "Abrir Pillo Studio"; Flags: nowait postinstall skipifsilent
