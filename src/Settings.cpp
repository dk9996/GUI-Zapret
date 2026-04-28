#include "Settings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

Settings::Settings()
{
    domains = defaultDomains();
    batPatterns = defaultBatPatterns();
    zapretDir = defaultZapretDir();
}

QString Settings::defaultZapretDir()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath("zapret");
}

QString Settings::configDir()
{
    // %APPDATA%\ZapretGUI (а не AppLocalDataLocation — чтобы перенос профиля
    // на другой компьютер прихватывал настройки)
    QString p = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(p);
    return p;
}

QString Settings::configPath()
{
    return QDir(configDir()).filePath("settings.json");
}

QStringList Settings::defaultDomains()
{
    return {
        "youtube.com",
        "www.youtube.com",
        "googlevideo.com",
        "discord.com",
        "rutracker.org"
    };
}

QStringList Settings::defaultBatPatterns()
{
    return { "general*.bat", "discord*.bat" };
}

void Settings::load()
{
    QFile f(configPath());
    if (!f.open(QIODevice::ReadOnly))
        return;

    auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;

    auto obj = doc.object();

    if (obj.contains("zapretDir"))
        zapretDir = obj.value("zapretDir").toString();
    activeBat = obj.value("activeBat").toString();

    if (obj.contains("domains") && obj.value("domains").isArray()) {
        domains.clear();
        for (auto v : obj.value("domains").toArray())
            domains << v.toString();
    }
    if (obj.contains("batPatterns") && obj.value("batPatterns").isArray()) {
        batPatterns.clear();
        for (auto v : obj.value("batPatterns").toArray())
            batPatterns << v.toString();
    }

    if (obj.contains("minimizeToTray"))
        minimizeToTray = obj.value("minimizeToTray").toBool(true);
    if (obj.contains("checkUpdates"))
        checkUpdates = obj.value("checkUpdates").toBool(true);
    if (obj.contains("notifyOnUpdate"))
        notifyOnUpdate = obj.value("notifyOnUpdate").toBool(true);

    const QString iso = obj.value("lastUpdateCheck").toString();
    if (!iso.isEmpty())
        lastUpdateCheck = QDateTime::fromString(iso, Qt::ISODate);
    latestKnownVersion = obj.value("latestKnownVersion").toString();

    if (obj.contains("theme"))
        theme = obj.value("theme").toString("auto");
}

void Settings::save() const
{
    QJsonObject obj;
    obj["zapretDir"] = zapretDir;
    obj["activeBat"] = activeBat;
    obj["domains"] = QJsonArray::fromStringList(domains);
    obj["batPatterns"] = QJsonArray::fromStringList(batPatterns);

    obj["minimizeToTray"] = minimizeToTray;
    obj["checkUpdates"] = checkUpdates;
    obj["notifyOnUpdate"] = notifyOnUpdate;

    if (lastUpdateCheck.isValid())
        obj["lastUpdateCheck"] = lastUpdateCheck.toString(Qt::ISODate);
    obj["latestKnownVersion"] = latestKnownVersion;
    obj["theme"] = theme;

    QFile f(configPath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}
