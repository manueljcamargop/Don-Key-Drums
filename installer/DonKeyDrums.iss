; Instalador de Windows Full para Don-Key Drums (Inno Setup 6)
; Incluye VST3, Standalone y el kit de bateria acustica MuldjordKit.

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef Vst3Dir
  #define Vst3Dir "..\build\DonKeyDrums_artefacts\Release\VST3"
#endif
#ifndef StandaloneDir
  #define StandaloneDir "..\build\DonKeyDrums_artefacts\Release\Standalone"
#endif
#ifndef KitDir
  #define KitDir "..\dist_kit\MuldjordKit"
#endif
#ifndef RootDir
  #define RootDir ".."
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={{7B2E4F12-6C11-4A84-9D08-3B2F61A00110}
AppName=Don-Key Drums
AppVersion={#AppVersion}
AppVerName=Don-Key Drums {#AppVersion} (Full)
AppPublisher=Don-Key Audio (Manuel Camargo)
AppPublisherURL=https://github.com/manueljcamargop/Don-Key-Drums
DefaultDirName={commonpf64}\Don-Key\Don-Key Drums
DisableDirPage=yes
DirExistsWarning=no
UsePreviousAppDir=no
DisableProgramGroupPage=yes
OutputDir={#OutputDir}
OutputBaseFilename=Don-Key Drums {#AppVersion} (Windows x64) Instalador
Compression=lzma2
SolidCompression=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName=Don-Key Drums {#AppVersion} (VST3 / Standalone)
UninstallFilesDir={commonpf64}\Don-Key\Don-Key Drums
VersionInfoCompany=Don-Key Audio
VersionInfoDescription=Instalador de Don-Key Drums
VersionInfoProductName=Don-Key Drums
VersionInfoProductVersion={#AppVersion}

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#Vst3Dir}\Don - Key Drums.vst3\*"; DestDir: "{commoncf64}\VST3\Don - Key Drums.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StandaloneDir}\Don - Key Drums.exe"; DestDir: "{commonpf64}\Don-Key\Don-Key Drums"; Flags: ignoreversion
Source: "{#KitDir}\*"; DestDir: "{commonappdata}\Don - Key Drums\Kits\MuldjordKit"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#RootDir}\resources\CREDITS.txt"; DestDir: "{commonpf64}\Don-Key\Don-Key Drums"; Flags: ignoreversion

[Icons]
Name: "{commonprograms}\Don-Key Drums"; Filename: "{commonpf64}\Don-Key\Don-Key Drums\Don - Key Drums.exe"

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Don - Key Drums.vst3"

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Don - Key Drums.vst3"
Type: filesandordirs; Name: "{commonappdata}\Don - Key Drums\Kits\MuldjordKit"
