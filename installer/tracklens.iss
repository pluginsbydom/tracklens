; Built by scripts/build-installer.ps1.
#ifndef AppVersion
  #error Run scripts/build-installer.ps1
#endif
; TestRoot builds a copy that installs into one folder without admin rights, for testing.
#ifdef TestRoot
  #define AppDir TestRoot + "\app"
  #define VstDir TestRoot + "\VST3"
#else
  ; The plugin looks for its worker here.
  #define AppDir "{autopf}\Plugins by Dom\TrackLens"
  #define VstDir "{commoncf}\VST3"
#endif

[Setup]
#ifdef TestRoot
AppId=TrackLens-installer-test
PrivilegesRequired=lowest
OutputBaseFilename=TrackLens-test-setup
#else
AppId={{2E9D4C71-85AB-4F36-A1D7-60B7C4E9F802}
PrivilegesRequired=admin
OutputBaseFilename=TrackLens-{#AppVersion}-Setup
#endif
AppName=TrackLens
AppVersion={#AppVersion}
AppPublisher=Plugins by Dom
AppPublisherURL=https://github.com/pluginsbydom/tracklens
AppSupportURL=https://github.com/pluginsbydom/tracklens/issues
AppCopyright=Copyright (c) 2026 Plugins by Dom
VersionInfoVersion={#AppVersion}
DefaultDirName={#AppDir}
DisableDirPage=yes
DisableProgramGroupPage=yes
InfoBeforeFile=LICENSING.txt
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=build\out
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\TrackLens.exe

[InstallDelete]
Type: filesandordirs; Name: "{app}\worker"
Type: filesandordirs; Name: "{app}\licenses"
Type: filesandordirs; Name: "{#VstDir}\TrackLens.vst3"

[Files]
Source: "..\build-ninja\TrackLens_artefacts\Release\VST3\TrackLens.vst3\*"; DestDir: "{#VstDir}\TrackLens.vst3"; Flags: recursesubdirs ignoreversion
Source: "..\build-ninja\TrackLens_artefacts\Release\Standalone\TrackLens.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\worker\dist\tracklens_worker\*"; DestDir: "{app}\worker"; Flags: recursesubdirs ignoreversion
Source: "build\licenses\*"; DestDir: "{app}\licenses"; Flags: recursesubdirs ignoreversion
Source: "LICENSING.txt"; DestDir: "{app}"; Flags: ignoreversion

#ifndef TestRoot
[Icons]
Name: "{autoprograms}\TrackLens"; Filename: "{app}\TrackLens.exe"
#endif
