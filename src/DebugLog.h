#pragma once

// Очень простой файловый лог для диагностики крашей.
// Пишет в %TEMP%\ZapretGUI-debug.log с flush после каждой строки —
// важно, чтобы при краше последняя запись точно попала на диск.
//
// Использовать как:
//   DLOG("autotune: start");
//   DLOG("autotune: bat=" << batName << " idx=" << i);
//
// Для отключения логирования (например, в финальном Release) просто
// определи DLOG_DISABLED перед include.

#include <QString>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QStandardPaths>
#include <QDir>
#include <QMutex>

class DebugLog
{
public:
    static void write(const QString &text)
    {
        static QMutex mu;
        QMutexLocker lock(&mu);

        static QString path;
        if (path.isEmpty()) {
            path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                       .filePath("ZapretGUI-debug.log");
        }

        QFile f(path);
        if (!f.open(QIODevice::Append | QIODevice::Text)) return;
        QTextStream out(&f);
        out << QDateTime::currentDateTime().toString("HH:mm:ss.zzz")
            << " | " << text << "\n";
        out.flush();
        f.close(); // Закрываем сразу — на случай краша файл точно сброшен
    }
};

#ifndef DLOG_DISABLED
#  define DLOG(msg) do { \
       QString _dlog_buf; QTextStream _dlog_ss(&_dlog_buf); _dlog_ss << msg; \
       DebugLog::write(_dlog_buf); \
   } while(0)
#else
#  define DLOG(msg) do {} while(0)
#endif
