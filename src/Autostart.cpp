#include "Autostart.h"
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QFile>
#include <QTemporaryFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringDecoder>

const char *Autostart::TaskName = "ZapretGUI Autostart";

// Последнее сообщение от schtasks или внутреннее объяснение
static QString g_lastError;

QString Autostart::lastError()
{
    return g_lastError;
}

Autostart::RunResult Autostart::runSchtasks(const QStringList &args,
                                            const QByteArray &stdinData)
{
    QProcess p;
    p.setProgram("schtasks.exe");
    p.setArguments(args);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start();
    if (!p.waitForStarted(3000))
        return {-1, "Не удалось запустить schtasks.exe"};
    if (!stdinData.isEmpty()) {
        p.write(stdinData);
        p.closeWriteChannel();
    }
    if (!p.waitForFinished(15000)) {
        p.kill();
        return {-1, "schtasks таймаут"};
    }
    // schtasks на русской Windows пишет в OEM-866. fromLocal8Bit нередко
    // путается и возвращает мусор — используем явный IBM866-декодер.
    QByteArray raw = p.readAll();
    QString out;
    QStringDecoder dec("IBM866");
    if (dec.isValid())
        out = dec.decode(raw);
    else
        out = QString::fromLocal8Bit(raw);
    return {p.exitCode(), out};
}

bool Autostart::isEnabled()
{
    auto r = runSchtasks({"/Query", "/TN", TaskName});
    // exitCode == 0 — задача найдена; 1 — не найдена; другое — ошибка
    return r.exitCode == 0;
}

QString Autostart::readTaskXml()
{
    auto r = runSchtasks({"/Query", "/TN", TaskName, "/XML"});
    if (r.exitCode != 0) return {};
    return r.output;
}

QString Autostart::currentBatName()
{
    if (!isEnabled()) return {};
    const QString xml = readTaskXml();
    // В XML нас интересует <Arguments>...</Arguments> внутри <Exec>.
    // Парсим простым регексом — XML-парсер тащить ради одного тэга избыточно.
    QRegularExpression re("<Arguments>([^<]*)</Arguments>");
    auto m = re.match(xml);
    if (!m.hasMatch()) return {};
    const QString args = m.captured(1);
    QRegularExpression re2("--autostart-bat=&quot;([^&]+)&quot;");
    auto m2 = re2.match(args);
    if (m2.hasMatch()) return m2.captured(1);
    // Возможен вариант с обычными кавычками если XML не экранировал
    QRegularExpression re3("--autostart-bat=\"([^\"]+)\"");
    auto m3 = re3.match(args);
    if (m3.hasMatch()) return m3.captured(1);
    return {};
}

QString Autostart::buildTaskXml(const QString &exePath, const QString &args)
{
    // Минимальный XML для Task Scheduler 1.2 (совместим с Windows 7+).
    // Всё, что появилось в более поздних схемах (1.3, 1.4) — выкинуто:
    //   - <DisallowStartOnRemoteAppSession>  (1.4, Win10 1709+)
    //   - <UseUnifiedSchedulingEngine>       (1.3, Win8+)
    // Если эти теги есть, schtasks на старых машинах ругается:
    // "The task XML contains a value which is incorrectly formatted".
    //
    // Принципы:
    //   - <Principals><RunLevel>HighestAvailable — даёт админ-права без UAC
    //     при логоне (если у пользователя они есть).
    //   - <Settings><DisallowStartIfOnBatteries>false — иначе на ноуте
    //     задача не запустится без зарядки.
    //
    // Экранируем XML-сущности в args.
    QString xmlArgs = args;
    xmlArgs.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;")
           .replace('"', "&quot;").replace('\'', "&apos;");

    QString xmlExe = exePath;
    xmlExe.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;");

    return QString(
        "<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n"
        "<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\n"
        "  <RegistrationInfo>\n"
        "    <Description>Запуск Zapret GUI при входе пользователя</Description>\n"
        "  </RegistrationInfo>\n"
        "  <Triggers>\n"
        "    <LogonTrigger>\n"
        "      <Enabled>true</Enabled>\n"
        "    </LogonTrigger>\n"
        "  </Triggers>\n"
        "  <Principals>\n"
        "    <Principal id=\"Author\">\n"
        "      <LogonType>InteractiveToken</LogonType>\n"
        "      <RunLevel>HighestAvailable</RunLevel>\n"
        "    </Principal>\n"
        "  </Principals>\n"
        "  <Settings>\n"
        "    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\n"
        "    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\n"
        "    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\n"
        "    <AllowHardTerminate>true</AllowHardTerminate>\n"
        "    <StartWhenAvailable>true</StartWhenAvailable>\n"
        "    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\n"
        "    <IdleSettings>\n"
        "      <StopOnIdleEnd>false</StopOnIdleEnd>\n"
        "      <RestartOnIdle>false</RestartOnIdle>\n"
        "    </IdleSettings>\n"
        "    <AllowStartOnDemand>true</AllowStartOnDemand>\n"
        "    <Enabled>true</Enabled>\n"
        "    <Hidden>false</Hidden>\n"
        "    <RunOnlyIfIdle>false</RunOnlyIfIdle>\n"
        "    <WakeToRun>false</WakeToRun>\n"
        "    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>\n"
        "    <Priority>7</Priority>\n"
        "  </Settings>\n"
        "  <Actions Context=\"Author\">\n"
        "    <Exec>\n"
        "      <Command>%1</Command>\n"
        "      <Arguments>%2</Arguments>\n"
        "    </Exec>\n"
        "  </Actions>\n"
        "</Task>\n"
    ).arg(xmlExe, xmlArgs);
}

bool Autostart::installTask(const QString &args)
{
    g_lastError.clear();

    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString xml = buildTaskXml(exe, args);

    QString tmpPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QString("zapret-autostart-%1.xml")
            .arg(QCoreApplication::applicationPid()));

    {
        QFile f(tmpPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            g_lastError = "Не удалось создать временный файл: " + tmpPath;
            return false;
        }
        // BOM
        f.write(QByteArray("\xFF\xFE", 2));
        // Сам XML в UTF-16 LE
        const QString xml16 = xml;
        const ushort *u = xml16.utf16();
        f.write(reinterpret_cast<const char*>(u), int(xml16.size() * 2));
    }

    auto r = runSchtasks({
        "/Create", "/TN", TaskName, "/XML", tmpPath, "/F"
    });

    QFile::remove(tmpPath);

    if (r.exitCode != 0) {
        // schtasks возвращает английские сообщения и/или код ошибки.
        // Чаще всего: "ERROR: Access is denied." (нужны админ-права),
        // или "ERROR: The task XML contains a value which is incorrectly formatted".
        QString out = r.output.trimmed();
        if (out.isEmpty())
            out = QString("schtasks завершился с кодом %1").arg(r.exitCode);
        g_lastError = out;
        return false;
    }
    return true;
}

bool Autostart::enableProgramOnly()
{
    return installTask("--minimized");
}

bool Autostart::enableWithBat(const QString &batName)
{
    if (batName.isEmpty()) return enableProgramOnly();
    return installTask(QString("--minimized --autostart-bat=\"%1\"").arg(batName));
}

bool Autostart::disable()
{
    g_lastError.clear();
    auto r = runSchtasks({"/Delete", "/TN", TaskName, "/F"});
    if (r.exitCode == 0 || r.exitCode == 1)
        return true;
    g_lastError = r.output.trimmed();
    if (g_lastError.isEmpty())
        g_lastError = QString("schtasks /Delete завершился с кодом %1").arg(r.exitCode);
    return false;
}
