# Zapret GUI

Графическая оболочка для [zapret-discord-youtube (Flowseal)](https://github.com/Flowseal/zapret-discord-youtube) — позволяет управлять обходом DPI без правки .bat-файлов вручную.

## Возможности

- Запуск и остановка любой конфигурации zapret в один клик
- Автоматический подбор лучшей конфигурации перебором всех .bat
- Управление списком доменов и проверка их доступности
- Редактор `lists/list-general-user.txt` прямо в окне
- Автозапуск при входе в Windows через Task Scheduler
- Скачивание и обновление zapret из GitHub Releases
- Сворачивание в трей, single-instance, 7 тем оформления
- Скрытие консольных окон cmd и winws

## Установка

Скачай готовый установщик из раздела [Releases](../../releases) и запусти. Установщик создаст ярлык в меню Пуск и опционально настроит автозапуск.

При первом запуске программа предложит скачать актуальную сборку zapret или указать путь к уже распакованной.

## Сборка из исходников

Требования:
- Windows 10 или новее
- Visual Studio 2022 с компонентом «Разработка классических приложений на C++»
- Qt 6.11.0 (компонент MSVC 2022 64-bit), путь по умолчанию `C:\Qt\6.11.0\msvc2022_64`
- CMake 3.21+ (входит в VS 2022)
- Опционально: [Inno Setup 6](https://jrsoftware.org/isdl.php) для сборки установщика

Шаги:

```powershell
git clone https://github.com/<ваш-ник>/zapret-gui.git
cd zapret-gui
Copy-Item CMakeUserPresets.json.example CMakeUserPresets.json
# Открой CMakeUserPresets.json и поправь CMAKE_PREFIX_PATH под свою установку Qt
```

Открой папку `zapret-gui` в Visual Studio (`Файл → Открыть → Папка`). Выбери конфигурацию `qt-release` и нажми `Сборка → Перестроить всё`.

После сборки развёрни Qt-DLL рядом с exe:

```powershell
& 'C:\Qt\6.11.0\msvc2022_64\bin\windeployqt.exe' --release --no-translations 'out\build\qt-release\bin\ZapretGUI.exe'
```

Готовый exe будет в `out\build\qt-release\bin\`.

## Сборка установщика

В папке `installer\` лежит скрипт Inno Setup `ZapretGUI.iss`. Открой его в Inno Setup Compiler и нажми `Compile`. Результат — `installer\Output\ZapretGUI-Setup-X.Y.Z.exe`.

## Структура проекта

```
src/
  main.cpp                # точка входа, парсинг аргументов
  MainWindow.{h,cpp}      # главное окно, 5 вкладок
  BatController.{h,cpp}   # запуск/остановка bat, скрытие окон winws
  BatTester.{h,cpp}       # автоподбор конфигурации
  DomainChecker.{h,cpp}   # HTTPS-проверка доступности доменов
  Settings.{h,cpp}        # JSON-конфиг в %APPDATA%\ZapretGUI\
  Autostart.{h,cpp}       # управление задачей в Task Scheduler
  HostlistManager.{h,cpp} # редактор list-general-user.txt
  Updater.{h,cpp}         # проверка релизов Flowseal на GitHub
  ThemeManager.{h,cpp}    # 7 тем оформления через QPalette
  SingleInstance.{h,cpp}  # защита от двух экземпляров с ping/pong
  DraggableTable.{h,cpp}  # таблица с drag-and-drop ротацией строк
  DebugLog.h              # файловый лог в %TEMP%\ZapretGUI-debug.log

resources/                # иконки, ресурсы Qt
installer/ZapretGUI.iss   # Inno Setup
CMakeLists.txt            # сборочный файл
```

## Лицензия

MIT — см. [LICENSE](LICENSE).

Программа использует [zapret-discord-youtube (Flowseal)](https://github.com/Flowseal/zapret-discord-youtube), который основан на [zapret (bol-van)](https://github.com/bol-van/zapret).
