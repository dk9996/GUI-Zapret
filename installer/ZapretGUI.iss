; ZapretGUI installer for Inno Setup
;
; Сборка:
;   1. Установить Inno Setup 6: https://jrsoftware.org/isdl.php
;   2. Перед сборкой установщика — собрать ZapretGUI в Release и
;      развернуть Qt-зависимости рядом с exe командой windeployqt.
;   3. Открыть этот .iss в Inno Setup Compiler → Build → Compile.
;
; После компиляции получится setup.exe в папке Output\

#define MyAppName "Zapret GUI"
#define MyAppVersion "1.1.0"
#define MyAppPublisher "ZapretGUI"
#define MyAppExeName "ZapretGUI.exe"

; Папка с собранным приложением (.exe + Qt DLL после windeployqt).
; При сборке через ISCC можно задать путь ключом /DBuildDir.
#ifndef BuildDir
  #define BuildDir "..\out\build\qt-release\bin"
#endif

[Setup]
AppId={{A8F39C2D-4E6B-4F1B-9C8E-1A2B3C4D5E6F}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
VersionInfoVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={localappdata}\Programs\ZapretGUI
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=ZapretGUI-Setup-{#MyAppVersion}
Compression=lzma2/ultra
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\{#MyAppExeName}
SetupIconFile=..\resources\icon.ico
LicenseFile=
DisableDirPage=auto
DisableReadyPage=no

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Создать ярлык на рабочем столе"; \
    GroupDescription: "Дополнительные значки:"

[Files]
; Берём всё содержимое папки сборки. После windeployqt там будут
; ZapretGUI.exe + DLL Qt + папка platforms\ + другое.
Source: "{#BuildDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; Папка для zapret будет создана пустой; программа сама скачает релиз
; через кнопку "Скачать/обновить" при первом запуске.

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Удалить {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; \
    Tasks: desktopicon

[Run]
; shellexec — запуск через ShellExecute, чтобы Windows прочла манифест exe
;             и показала UAC-промпт (программа требует requireAdministrator).
; Без этого флага установщик пытается запустить exe напрямую как
; дочерний процесс, без эскалации, и программа падает.
Filename: "{app}\{#MyAppExeName}"; Description: "Запустить {#MyAppName}"; \
    Flags: nowait postinstall skipifsilent shellexec

; Автозапуск настраивается из самой программы через Task Scheduler
; (HKCU\Run не подходит для admin-программ — Windows запускает оттуда
; без UAC-эскалации, и наш exe падает с Access Denied).

[UninstallRun]
; При удалении программы — удаляем задачу из планировщика, если она была
; создана. /F не показывает подтверждение, ошибку игнорируем (если задачи
; нет, schtasks вернёт ненулевой код — это нормально).
Filename: "schtasks.exe"; Parameters: "/Delete /TN ""ZapretGUI Autostart"" /F"; \
    Flags: runhidden; RunOnceId: "DelAutostartTask"

[UninstallDelete]
; При удалении не трогаем настройки в %APPDATA%\ZapretGUI и скачанный
; zapret в {app}\zapret\ (его пользователь скачивал отдельно).
; Если хочешь чистое удаление — раскомментируй:
; Type: filesandordirs; Name: "{app}\zapret"
; Type: filesandordirs; Name: "{userappdata}\ZapretGUI"

[Code]
function InitializeSetup(): Boolean;
begin
  Result := True;
end;
