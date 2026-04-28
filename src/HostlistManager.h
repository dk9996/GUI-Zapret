#pragma once

#include <QString>
#include <QStringList>

// Простые операции над пользовательским hostlist'ом сборки Flowseal.
// Файл — обычный текстовый, по одному домену на строку, # для комментариев.
class HostlistManager
{
public:
    // Путь к user-hostlist в указанной папке zapret
    static QString userHostlistPath(const QString &zapretDir);

    static QStringList readDomains(const QString &zapretDir);

    // Дописать домен (если его ещё нет). true — добавлен, false — уже был
    // или ошибка записи.
    static bool addDomain(const QString &zapretDir, const QString &domain);

    static bool removeDomain(const QString &zapretDir, const QString &domain);

    static bool contains(const QString &zapretDir, const QString &domain);
};
