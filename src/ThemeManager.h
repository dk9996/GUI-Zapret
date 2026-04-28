#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QPalette>

// Применяет тему ко всему приложению через QApplication::setPalette().
// Темы определены статически как наборы цветов QPalette.
// Стиль базовый — Fusion, потому что он корректно отрисовывает все
// группы цветов из палитры (нативный Windows-стиль игнорирует
// большинство ролей и вышло бы криво).
class ThemeManager : public QObject
{
    Q_OBJECT
public:
    enum class Theme {
        Auto,        // следует за системной темой Windows
        Light,
        Dark,
        Ocean,       // синие тона
        Forest,      // зелёные тона
        Sunset,      // оранжево-розовые
        Crimson      // красные тона
    };
    Q_ENUM(Theme)

    static ThemeManager &instance();

    // Применить тему к приложению немедленно.
    // Сохранение в Settings — отдельная задача вызывающего.
    void apply(Theme t);

    Theme current() const { return m_current; }

    // Список тем для отображения в UI.
    static QStringList allNames();
    static Theme fromIndex(int i);
    static int toIndex(Theme t);

    // Сериализация в строку (для settings.json) — стабильнее чем enum-int.
    static QString toString(Theme t);
    static Theme fromString(const QString &s);

private:
    ThemeManager() = default;

    QPalette buildPalette(Theme t) const;

    // Определяет, использует ли система тёмную тему (Windows 10+)
    static bool systemPrefersDark();

    Theme m_current = Theme::Auto;
};
