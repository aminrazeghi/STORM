; Inno Setup script for the Ryujin installer; run by packaging/package-windows.ps1, which
; passes AppVersion, SourceDir (the assembled app), OutputDir and RepoRoot.
;
; Installs per user without administrator rights. OpenFOAM cannot run from a path with spaces
; or non-ASCII characters, so the default folder avoids them and the folder page refuses them.
; The license page shows the MS-MPI redistributable terms, which users must accept.

#ifndef AppVersion
  #error AppVersion is not defined
#endif

[Setup]
AppId={{B3E1D9A4-7C52-4F06-A1D8-5E2C9F7B6A31}
AppName=Ryujin
AppVersion={#AppVersion}
AppVerName=Ryujin {#AppVersion}
AppPublisher=amin razeghiyadaki
AppPublisherURL=https://github.com/aminrazeghi/STORM
DefaultDirName={code:DefaultInstallDir}
DefaultGroupName=Ryujin
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=ryujin-{#AppVersion}-windows-x86_64-setup
SetupIconFile={#RepoRoot}\packaging\windows\ryujin.ico
UninstallDisplayIcon={app}\appRyujin.exe
LicenseFile={#SourceDir}\licenses\MS-MPI\MicrosoftMPI_Redistributable_EULA.rtf
InfoBeforeFile={#SourceDir}\licenses\README.txt
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Ryujin"; Filename: "{app}\appRyujin.exe"
Name: "{autodesktop}\Ryujin"; Filename: "{app}\appRyujin.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\appRyujin.exe"; Description: "Start Ryujin"; Flags: nowait postinstall skipifsilent

[Code]
// True when OpenFOAM cannot use Path: spaces or characters outside printable ASCII.
function PathProblem(Path: String): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to Length(Path) do
    if (Ord(Path[I]) <= 32) or (Ord(Path[I]) > 126) then
    begin
      Result := True;
      Exit;
    end;
end;

// %LOCALAPPDATA%\Programs\Ryujin, unless the user name puts a space or non-ASCII character in
// it; then C:\Ryujin.
function DefaultInstallDir(Param: String): String;
begin
  if IsAdminInstallMode then
    Result := ExpandConstant('{sd}\Ryujin')
  else
    Result := ExpandConstant('{localappdata}\Programs\Ryujin');
  if PathProblem(Result) then
    Result := ExpandConstant('{sd}\Ryujin');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpSelectDir) and PathProblem(WizardDirValue) then
  begin
    MsgBox('OpenFOAM, which Ryujin runs, cannot work from a folder whose path contains spaces or ' +
           'non-ASCII characters.' + #13#10#13#10 + 'Choose a folder such as ' + ExpandConstant('{sd}') + '\Ryujin.',
           mbError, MB_OK);
    Result := False;
  end;
end;

// Also for silent installs (/DIR=...), which skip the folder page.
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if PathProblem(ExpandConstant('{app}')) then
    Result := 'OpenFOAM cannot work from ' + ExpandConstant('{app}') + ': choose a folder without spaces or non-ASCII characters.';
end;
