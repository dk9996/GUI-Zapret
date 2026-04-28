#include "HostlistManager.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

QString HostlistManager::userHostlistPath(const QString &zapretDir)
{
    return QDir(zapretDir).filePath("lists/list-general-user.txt");
}

QStringList HostlistManager::readDomains(const QString &zapretDir)
{
    QStringList result;
    QFile f(userHostlistPath(zapretDir));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return result;

    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        result << line;
    }
    return result;
}

bool HostlistManager::contains(const QString &zapretDir, const QString &domain)
{
    return readDomains(zapretDir).contains(domain, Qt::CaseInsensitive);
}

bool HostlistManager::addDomain(const QString &zapretDir, const QString &domain)
{
    const QString d = domain.trimmed().toLower();
    if (d.isEmpty()) return false;
    if (contains(zapretDir, d)) return false;

    const QString path = userHostlistPath(zapretDir);
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile f(path);
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return false;

    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);

    // Если файл не пустой и не заканчивается на \n — добавим перевод строки
    if (f.size() > 0) {
        f.seek(f.size() - 1);
        char last = 0;
        f.read(&last, 1);
        if (last != '\n')
            out << '\n';
    }

    out << d << '\n';
    return true;
}

bool HostlistManager::removeDomain(const QString &zapretDir, const QString &domain)
{
    const QString path = userHostlistPath(zapretDir);
    QStringList lines;

    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        QTextStream in(&f);
        in.setEncoding(QStringConverter::Utf8);
        while (!in.atEnd())
            lines << in.readLine();
    }

    bool changed = false;
    for (int i = lines.size() - 1; i >= 0; --i) {
        if (lines[i].trimmed().compare(domain.trimmed(), Qt::CaseInsensitive) == 0) {
            lines.removeAt(i);
            changed = true;
        }
    }

    if (!changed) return false;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    for (const QString &l : lines)
        out << l << '\n';
    return true;
}
