#include "ThemeManager.h"
#include <QApplication>
#include <QStyle>
#include <QStyleFactory>
#include <QPalette>
#include <QColor>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

ThemeManager &ThemeManager::instance()
{
    static ThemeManager s;
    return s;
}

QStringList ThemeManager::allNames()
{
    return {
        "Авто (как в системе)",
        "Светлая",
        "Тёмная",
        "Океан",
        "Лес",
        "Закат",
        "Алый"
    };
}

ThemeManager::Theme ThemeManager::fromIndex(int i)
{
    switch (i) {
    case 0: return Theme::Auto;
    case 1: return Theme::Light;
    case 2: return Theme::Dark;
    case 3: return Theme::Ocean;
    case 4: return Theme::Forest;
    case 5: return Theme::Sunset;
    case 6: return Theme::Crimson;
    }
    return Theme::Auto;
}

int ThemeManager::toIndex(Theme t)
{
    switch (t) {
    case Theme::Auto:    return 0;
    case Theme::Light:   return 1;
    case Theme::Dark:    return 2;
    case Theme::Ocean:   return 3;
    case Theme::Forest:  return 4;
    case Theme::Sunset:  return 5;
    case Theme::Crimson: return 6;
    }
    return 0;
}

QString ThemeManager::toString(Theme t)
{
    switch (t) {
    case Theme::Auto:    return "auto";
    case Theme::Light:   return "light";
    case Theme::Dark:    return "dark";
    case Theme::Ocean:   return "ocean";
    case Theme::Forest:  return "forest";
    case Theme::Sunset:  return "sunset";
    case Theme::Crimson: return "crimson";
    }
    return "auto";
}

ThemeManager::Theme ThemeManager::fromString(const QString &s)
{
    if (s == "light")   return Theme::Light;
    if (s == "dark")    return Theme::Dark;
    if (s == "ocean")   return Theme::Ocean;
    if (s == "forest")  return Theme::Forest;
    if (s == "sunset")  return Theme::Sunset;
    if (s == "crimson") return Theme::Crimson;
    return Theme::Auto;
}

bool ThemeManager::systemPrefersDark()
{
#ifdef Q_OS_WIN
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    DWORD value = 1;
    DWORD size = sizeof(value);
    DWORD type = 0;
    LONG res = RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type,
                                reinterpret_cast<LPBYTE>(&value), &size);
    RegCloseKey(hKey);
    if (res != ERROR_SUCCESS || type != REG_DWORD) return false;
    return value == 0;
#else
    return false;
#endif
}

void ThemeManager::apply(Theme t)
{
    m_current = t;

    if (qApp->style()->objectName().toLower() != "fusion")
        qApp->setStyle(QStyleFactory::create("Fusion"));

    Theme effective = t;
    if (effective == Theme::Auto)
        effective = systemPrefersDark() ? Theme::Dark : Theme::Light;

    qApp->setPalette(buildPalette(effective));
}

QPalette ThemeManager::buildPalette(Theme t) const
{
    QPalette p;

    auto setColors = [&p](
        QColor window, QColor windowText,
        QColor base, QColor alternateBase, QColor text,
        QColor button, QColor buttonText,
        QColor highlight, QColor highlightedText,
        QColor link)
    {
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, windowText);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, alternateBase);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, buttonText);
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, highlightedText);
        p.setColor(QPalette::Link, link);
        p.setColor(QPalette::ToolTipBase, base);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, QColor(text).darker(150));

        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(windowText).darker(160));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(text).darker(160));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(buttonText).darker(160));
    };

    switch (t) {
    case Theme::Light:
    case Theme::Auto:
        setColors(
            QColor(0xF0, 0xF0, 0xF0),
            QColor(0x20, 0x20, 0x20),
            QColor(0xFF, 0xFF, 0xFF),
            QColor(0xF7, 0xF7, 0xF7),
            QColor(0x10, 0x10, 0x10),
            QColor(0xE7, 0xE7, 0xE7),
            QColor(0x10, 0x10, 0x10),
            QColor(0x32, 0x6B, 0xD6),
            QColor(0xFF, 0xFF, 0xFF),
            QColor(0x18, 0x4D, 0xB0)
        );
        break;

    case Theme::Dark:
        setColors(
            QColor(0x2B, 0x2B, 0x2B),
            QColor(0xE0, 0xE0, 0xE0),
            QColor(0x1E, 0x1E, 0x1E),
            QColor(0x33, 0x33, 0x33),
            QColor(0xE6, 0xE6, 0xE6),
            QColor(0x3A, 0x3A, 0x3A),
            QColor(0xE6, 0xE6, 0xE6),
            QColor(0x42, 0x85, 0xF4),
            QColor(0xFF, 0xFF, 0xFF),
            QColor(0x69, 0xA8, 0xF5)
        );
        break;

    case Theme::Ocean:
        setColors(
            QColor(0x12, 0x1F, 0x33),
            QColor(0xCC, 0xE0, 0xF0),
            QColor(0x0B, 0x18, 0x2C),
            QColor(0x1A, 0x2C, 0x4A),
            QColor(0xE0, 0xEE, 0xFB),
            QColor(0x1F, 0x35, 0x57),
            QColor(0xE0, 0xEE, 0xFB),
            QColor(0x2A, 0xB7, 0xCA),
            QColor(0x07, 0x1A, 0x29),
            QColor(0x5E, 0xC9, 0xDB)
        );
        break;

    case Theme::Forest:
        setColors(
            QColor(0xEB, 0xF1, 0xE8),
            QColor(0x1E, 0x2D, 0x1A),
            QColor(0xF8, 0xFB, 0xF6),
            QColor(0xE0, 0xEA, 0xDA),
            QColor(0x14, 0x22, 0x10),
            QColor(0xD4, 0xE2, 0xCC),
            QColor(0x14, 0x22, 0x10),
            QColor(0x3F, 0x8E, 0x4F),
            QColor(0xFF, 0xFF, 0xFF),
            QColor(0x2E, 0x6F, 0x3D)
        );
        break;

    case Theme::Sunset:
        setColors(
            QColor(0x2A, 0x1B, 0x24),
            QColor(0xFA, 0xE3, 0xD1),
            QColor(0x1E, 0x12, 0x1A),
            QColor(0x36, 0x22, 0x2C),
            QColor(0xFD, 0xEA, 0xD8),
            QColor(0x40, 0x29, 0x35),
            QColor(0xFD, 0xEA, 0xD8),
            QColor(0xE8, 0x6A, 0x4F),
            QColor(0xFF, 0xFF, 0xFF),
            QColor(0xF0, 0x97, 0x65)
        );
        break;

    case Theme::Crimson:
        // Алый: тёмная тема с яркими красными акцентами.
        // НЕ бордовый — фон холодный графитово-серый, чтобы красный
        // на нём играл насыщенно, а не уходил в коричневые/винные тона.
        setColors(
            QColor(0x21, 0x1A, 0x1B),  // window — графит с лёгким красноватым оттенком
            QColor(0xF3, 0xDC, 0xDC),  // windowText — светло-розоватый
            QColor(0x18, 0x12, 0x13),  // base — поля ввода почти чёрные
            QColor(0x2C, 0x22, 0x24),  // alternateBase
            QColor(0xF7, 0xE3, 0xE3),  // text
            QColor(0x33, 0x26, 0x28),  // button
            QColor(0xF7, 0xE3, 0xE3),  // buttonText
            QColor(0xEF, 0x2D, 0x3C),  // highlight — яркий алый
            QColor(0xFF, 0xFF, 0xFF),  // highlightedText
            QColor(0xF6, 0x5A, 0x66)   // link — приглушённый алый, чуть темнее highlight
        );
        break;
    }

    return p;
}
