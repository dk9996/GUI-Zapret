#pragma once

#include <QString>

// Управление автозапуском через Windows Task Scheduler.
//
// Почему не HKCU\...\Run:
// Программа использует манифест "requireAdministrator" (нужно для WinDivert).
// Запуск из Run-ключа происходит в контексте обычного пользователя без
// UAC-эскалации, поэтому admin-программа падает с Access Denied.
//
// Решение — задача в Task Scheduler с триггером "At log on" и флагом
// "Run with highest privileges". Создание/удаление через schtasks.exe
// (он есть в любой Windows). Создание требует админ-прав, но наша
// программа сама запущена от админа, поэтому проблем нет.
class Autostart
{
public:
    static const char *TaskName;  // "ZapretGUI Autostart"

    // Запущена ли наша задача в планировщике
    static bool isEnabled();

    // Какой bat прописан в задаче (через --autostart-bat=...)
    // Пустая строка — задачи нет, либо она без bat-аргумента.
    static QString currentBatName();

    // Создать/перезаписать задачу: только программа (без обхода)
    static bool enableProgramOnly();

    // Создать/перезаписать задачу: программа + конкретный bat
    static bool enableWithBat(const QString &batName);

    // Удалить задачу
    static bool disable();

    // Текст последней ошибки (для отображения пользователю).
    // Заполняется при неудаче enable*/disable.
    static QString lastError();

private:
    // Сформировать XML-описание задачи
    static QString buildTaskXml(const QString &exePath, const QString &args);

    // Прочитать XML существующей задачи (для извлечения args)
    static QString readTaskXml();

    // Создать/обновить задачу с заданными аргументами командной строки
    static bool installTask(const QString &args);

    // Запустить schtasks с аргументами; для /XML — передать XML через stdin.
    // Возвращает (exitCode, stdout/stderr).
    struct RunResult { int exitCode = -1; QString output; };
    static RunResult runSchtasks(const QStringList &args,
                                 const QByteArray &stdinData = {});
};
