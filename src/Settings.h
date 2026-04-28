#pragma once

#include <QString>
#include <QStringList>
#include <QDateTime>

// Настройки в JSON. Хранятся в %APPDATA%\ZapretGUI\settings.json,
// чтобы при обновлении программы (переустановке) не терялись.
class Settings
{
public:
    Settings();

    void load();
    void save() const;

    // Папка с распакованным zapret. По умолчанию рядом с программой:
    // <programDir>\zapret\.
    QString zapretDir;

    // Активный .bat
    QString activeBat;

    // Список доменов для проверки
    QStringList domains;

    // Маски имён .bat
    QStringList batPatterns;

    // === Новое: настройки поведения ===

    // Сворачивать в трей при закрытии окна
    bool minimizeToTray = true;

    // Автоматически проверять обновления zapret раз в сутки
    bool checkUpdates = true;

    // Показывать в трее уведомление, если найдено обновление
    bool notifyOnUpdate = true;

    // Когда последний раз проверяли обновления — чтобы не дёргать GitHub чаще раза в день
    QDateTime lastUpdateCheck;

    // Известная свежая версия из GitHub (показываем как "доступно")
    QString latestKnownVersion;

    // Выбранная тема: "auto" | "light" | "dark" | "ocean" | "forest" | "sunset"
    QString theme = "auto";

    // === Удобный доступ к "обычной" zapret-папке рядом с программой ===

    // Папка по умолчанию: <директория exe>\zapret
    static QString defaultZapretDir();

    // Папка хранения настроек: %APPDATA%\ZapretGUI
    static QString configDir();

private:
    static QString configPath();
    static QStringList defaultDomains();
    static QStringList defaultBatPatterns();
};
