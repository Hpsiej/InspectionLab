#include "core/log/logger.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTextStream>
#include <cstdio>

namespace {
const char *levelTag(LogLevel level)
{
    switch (level) {
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Info:
        return "INFO";
    case LogLevel::Success:
        return "OK";
    case LogLevel::Warning:
        return "WARN";
    case LogLevel::Error:
        return "ERROR";
    }
    return "INFO";
}
} // namespace

LogHub &LogHub::instance()
{
    static LogHub hub;
    return hub;
}

LogHub::LogHub(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<LogLevel>("LogLevel");
    qRegisterMetaType<LogEntry>("LogEntry");
    m_flushTimer.setInterval(500);
    connect(&m_flushTimer, &QTimer::timeout, this, &LogHub::flushPendingToFile);
}

LogHub::~LogHub()
{
    shutdown();
}

void LogHub::initialize(bool captureQtMessages)
{
    {
        QMutexLocker lock(&m_mutex);
        if (m_initialized) {
            return;
        }
        m_initialized = true;

        const QString fileName =
            QStringLiteral("inspection_%1.log")
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd")));

        QStringList candidateDirs;
        if (!QCoreApplication::applicationDirPath().isEmpty()) {
            candidateDirs << (QCoreApplication::applicationDirPath() + QStringLiteral("/logs"));
        }
        const QString appData =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (!appData.isEmpty()) {
            candidateDirs << (appData + QStringLiteral("/logs"));
        }

        for (const QString &dirPath : candidateDirs) {
            QDir dir;
            if (!dir.mkpath(dirPath)) {
                continue;
            }
            const QString candidateFile = dirPath + QLatin1Char('/') + fileName;
            m_file.setFileName(candidateFile);
            if (m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
                m_logFilePath = QFileInfo(candidateFile).absoluteFilePath();
                break;
            }
        }
    }

    m_flushTimer.start();

    if (captureQtMessages && !m_installedHandler) {
        m_prevHandler = qInstallMessageHandler(&LogHub::qtMessageBridge);
        m_installedHandler = true;
    }
}

void LogHub::shutdown()
{
    m_flushTimer.stop();

    if (m_installedHandler) {
        qInstallMessageHandler(m_prevHandler);
        m_prevHandler = nullptr;
        m_installedHandler = false;
    }

    flushPendingToFile();

    QMutexLocker lock(&m_mutex);
    if (m_file.isOpen()) {
        m_file.close();
    }
    m_initialized = false;
}

void LogHub::post(LogLevel level, const QString &category, const QString &message)
{
    {
        QMutexLocker lock(&m_mutex);

        LogEntry entry;
        entry.seq = m_nextSeq++;
        entry.timestamp = QDateTime::currentDateTime();
        entry.level = level;
        entry.category = category.isEmpty() ? QStringLiteral("系统") : category;
        entry.message = message;

        if (static_cast<int>(m_ring.size()) >= MaxRingCapacity) {
            m_ring.pop_front();
        }
        m_ring.push_back(entry);

        if (static_cast<int>(m_pendingDisk.size()) >= MaxDiskQueue) {
            m_pendingDisk.pop_front();
            ++m_diskDroppedCount;
        }
        m_pendingDisk.push_back(std::move(entry));
    }

    if (!m_uiNotifyPending.exchange(true, std::memory_order_acq_rel)) {
        emit entriesAvailable();
    }
}

QVector<LogEntry> LogHub::fetchAfter(quint64 lastSeenSeq, quint64 *droppedCount) const
{
    m_uiNotifyPending.store(false, std::memory_order_release);

    QMutexLocker lock(&m_mutex);
    QVector<LogEntry> result;

    if (droppedCount) {
        *droppedCount = 0;
        if (!m_ring.empty() && m_ring.front().seq > lastSeenSeq + 1) {
            *droppedCount = m_ring.front().seq - (lastSeenSeq + 1);
        }
    }

    for (const LogEntry &entry : m_ring) {
        if (entry.seq > lastSeenSeq) {
            result.append(entry);
        }
    }
    return result;
}

QString LogHub::logFilePath() const
{
    QMutexLocker lock(&m_mutex);
    return m_logFilePath;
}

void LogHub::flushPendingToFile()
{
    std::deque<LogEntry> batch;
    quint64 dropped = 0;
    {
        QMutexLocker lock(&m_mutex);
        if (!m_file.isOpen() || (m_pendingDisk.empty() && m_diskDroppedCount == 0)) {
            return;
        }
        batch.swap(m_pendingDisk);
        dropped = m_diskDroppedCount;
        m_diskDroppedCount = 0;
    }

    QTextStream stream(&m_file);
    stream.setCodec("UTF-8");

    if (dropped > 0) {
        stream << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
               << " [WARN] [日志] 磁盘写入缓冲溢出，已丢弃 " << dropped << " 条较早日志\n";
    }

    for (const LogEntry &entry : batch) {
        stream << entry.timestamp.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
               << " [" << levelTag(entry.level) << "] [" << entry.category << "] "
               << entry.message << '\n';
    }
    stream.flush();
}

void LogHub::qtMessageBridge(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    thread_local bool inBridge = false;
    if (inBridge) {
        return;
    }
    inBridge = true;

    LogLevel level = LogLevel::Info;
    switch (type) {
    case QtDebugMsg:
        level = LogLevel::Debug;
        break;
    case QtInfoMsg:
        level = LogLevel::Info;
        break;
    case QtWarningMsg:
        level = LogLevel::Warning;
        break;
    case QtCriticalMsg:
    case QtFatalMsg:
        level = LogLevel::Error;
        break;
    }

    const QString category =
        (ctx.category && qstrcmp(ctx.category, "default") != 0)
            ? QStringLiteral("Qt/%1").arg(QString::fromUtf8(ctx.category))
            : QStringLiteral("Qt");

    LogHub::instance().post(level, category, msg);

    const QtMessageHandler prev = LogHub::instance().m_prevHandler;
    if (prev) {
        prev(type, ctx, msg);
    } else {
        std::fprintf(stderr, "[%s] %s\n", levelTag(level), msg.toLocal8Bit().constData());
    }

    inBridge = false;
}
