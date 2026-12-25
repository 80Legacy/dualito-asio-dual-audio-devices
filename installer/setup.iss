; Compilar con: ISCC.exe installer\setup.iss
[Setup]
AppId={{B7A1E0C4-6C1F-4B0E-8F53-2D9C6A7E1F30}
AppName=Dual Audio Devices
AppVersion=1.0.0
AppPublisher=Dual Audio Devices
DefaultDirName={autopf}\Dual Audio Devices
DisableProgramGroupPage=yes
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename=DualAudioDevices-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\DualAudioConfig.exe
LicenseFile=..\LICENSE
CloseApplications=yes

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Files]
Source: "..\build\DualAudioDevices.dll"; DestDir: "{app}"; Flags: ignoreversion regserver 64bit
Source: "..\build\DualAudioConfig.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Dual Audio Devices"; Filename: "{app}\DualAudioConfig.exe"

[Run]
Filename: "{app}\DualAudioConfig.exe"; Description: "Elegir ahora los dos equipos"; Flags: postinstall nowait skipifsilent runasoriginaluser

[Code]
procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usPostUninstall then
    if SuppressibleMsgBox('¿Borrar también tus ajustes de Dual Audio Devices?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
      DelTree(ExpandConstant('{userappdata}\Dual Audio Devices'), True, True, True);
end;
