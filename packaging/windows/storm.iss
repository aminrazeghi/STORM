; Inno Setup script for the STORM installer; run by packaging/package-windows.ps1, which
; passes AppVersion, SourceDir (the assembled app), OutputDir and RepoRoot.
;
; Installs per user without administrator rights. OpenFOAM cannot run from a path with spaces
; or non-ASCII characters, so the default folder avoids them and the folder page refuses them.
; The license page shows the MS-MPI redistributable terms, which users must accept.
;
; STORM updates itself with this installer (src/InstallerUpdate.h): it downloads the new one
; and runs it with /SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS /RELAUNCH=yes and
; /OPEN=<project>, then quits. The installer keeps the folder and install mode of the
; installation it updates (UsePreviousAppDir, UsePreviousPrivileges) and, given /RELAUNCH=yes,
; starts STORM again with that project once it is done.

#ifndef AppVersion
  #error AppVersion is not defined
#endif

[Setup]
AppId={{B3E1D9A4-7C52-4F06-A1D8-5E2C9F7B6A31}
AppName=STORM
AppVersion={#AppVersion}
AppVerName=STORM {#AppVersion}
AppPublisher=amin razeghiyadaki
AppPublisherURL=https://github.com/aminrazeghi/STORM
DefaultDirName={code:DefaultInstallDir}
DefaultGroupName=STORM
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=storm-{#AppVersion}-windows-x86_64-setup
SetupIconFile={#RepoRoot}\packaging\windows\storm.ico
UninstallDisplayIcon={app}\appSTORM.exe
LicenseFile={#SourceDir}\licenses\MS-MPI\MicrosoftMPI_Redistributable_EULA.rtf
InfoBeforeFile={#SourceDir}\licenses\README.txt
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; .storm project files open with STORM (per user, or for all users with administrator rights)
ChangesAssociations=yes

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Registry]
Root: HKA; Subkey: "Software\Classes\.storm"; ValueType: string; ValueName: ""; ValueData: "STORM.Project"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.storm"; ValueType: string; ValueName: "Content Type"; ValueData: "application/x-storm-project"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\STORM.Project"; ValueType: string; ValueName: ""; ValueData: "STORM project"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\STORM.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\appSTORM.exe"",0"
Root: HKA; Subkey: "Software\Classes\STORM.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\appSTORM.exe"" ""%1"""

[Icons]
Name: "{autoprograms}\STORM"; Filename: "{app}\appSTORM.exe"
Name: "{autodesktop}\STORM"; Filename: "{app}\appSTORM.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\appSTORM.exe"; Description: "Start STORM"; Flags: nowait postinstall skipifsilent
; After an update STORM started (silent, so the entry above is skipped), as the user, not as an
; administrator the installer may have become
Filename: "{app}\appSTORM.exe"; Parameters: "{code:RelaunchParameters}"; Flags: nowait runasoriginaluser; Check: RelaunchAsked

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

// %LOCALAPPDATA%\Programs\STORM, unless the user name puts a space or non-ASCII character in
// it; then C:\STORM.
function DefaultInstallDir(Param: String): String;
begin
  if IsAdminInstallMode then
    Result := ExpandConstant('{sd}\STORM')
  else
    Result := ExpandConstant('{localappdata}\Programs\STORM');
  if PathProblem(Result) then
    Result := ExpandConstant('{sd}\STORM');
end;

// /RELAUNCH=yes: STORM ran this installer to update itself, and is started again after
function RelaunchAsked: Boolean;
begin
  Result := CompareText(ExpandConstant('{param:RELAUNCH|no}'), 'yes') = 0;
end;

// /OPEN=<project>: the project STORM had open, which it opens again
function RelaunchParameters(Param: String): String;
var
  Project: String;
begin
  Project := ExpandConstant('{param:OPEN|}');
  if Project = '' then
    Result := ''
  else
    Result := AddQuotes(Project);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpSelectDir) and PathProblem(WizardDirValue) then
  begin
    MsgBox('OpenFOAM, which STORM runs, cannot work from a folder whose path contains spaces or ' +
           'non-ASCII characters.' + #13#10#13#10 + 'Choose a folder such as ' + ExpandConstant('{sd}') + '\STORM.',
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
