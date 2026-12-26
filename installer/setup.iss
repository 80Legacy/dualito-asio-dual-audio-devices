; Build with: ISCC.exe installer\setup.iss
[Setup]
AppId={{B7A1E0C4-6C1F-4B0E-8F53-2D9C6A7E1F30}
AppName=Dualito - ASIO Dual Audio Devices
AppVersion=1.3.0
AppVerName=Dualito 1.3.0
AppPublisher=80Legacy
AppPublisherURL=https://github.com/80Legacy/dualito-asio-dual-audio-devices
DefaultDirName={autopf}\Dualito
DisableProgramGroupPage=yes
DisableDirPage=yes
DisableWelcomePage=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename=Dualito-Setup
SetupIconFile=..\assets\dualito.ico
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Dualito.exe
LicenseFile=..\LICENSE
CloseApplications=yes
ShowLanguageDialog=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
en.ChooseDevices=Choose the two audio devices now
es.ChooseDevices=Elegir ahora los dos equipos de audio
en.DeleteSettings=Also delete your Dualito settings?
es.DeleteSettings=¿Borrar también tus ajustes de Dualito?

[Messages]
en.WelcomeLabel2=This will install [name/ver] on your computer.%n%nIt joins two audio interfaces into one device for your DAW. Close your DAW before continuing.%n%nASIO is a registered trademark of Steinberg Media Technologies GmbH.
es.WelcomeLabel2=Se instalará [name/ver] en tu equipo.%n%nUne dos interfaces de audio en un solo dispositivo para tu DAW. Cierra tu DAW antes de continuar.%n%nASIO es una marca registrada de Steinberg Media Technologies GmbH.

[InstallDelete]
; Left over from version 1.0
Type: files; Name: "{app}\DualAudioConfig.exe"
Type: files; Name: "{autoprograms}\Dual Audio Devices.lnk"

[Files]
Source: "..\build\DualAudioDevices.dll"; DestDir: "{app}"; Flags: ignoreversion regserver 64bit
Source: "..\build\Dualito.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.es.md"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
; Dualito.exe closes at once when the user turned this off in its menu.
Root: HKLM; Subkey: "SOFTWARE\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Dualito"; ValueData: """{app}\Dualito.exe"" /startup"; Flags: uninsdeletevalue

[Icons]
Name: "{autoprograms}\Dualito"; Filename: "{app}\Dualito.exe"

[Run]
Filename: "{app}\Dualito.exe"; Parameters: "/startup"; Flags: nowait runasoriginaluser
Filename: "{app}\Dualito.exe"; Description: "{cm:ChooseDevices}"; Flags: postinstall nowait skipifsilent runasoriginaluser

[Code]
procedure CloseDualito;
var
  Tries: Integer;
begin
  for Tries := 1 to 30 do begin
    if FindWindowByClassName('DualitoApp') = 0 then
      Break;
    PostMessage(FindWindowByClassName('DualitoApp'), 16, 0, 0);  // WM_CLOSE
    Sleep(100);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  CloseDualito;
  Result := '';
end;

function InitializeUninstall: Boolean;
begin
  CloseDualito;
  Result := True;
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usPostUninstall then
    if SuppressibleMsgBox(CustomMessage('DeleteSettings'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
      DelTree(ExpandConstant('{userappdata}\Dual Audio Devices'), True, True, True);
end;
