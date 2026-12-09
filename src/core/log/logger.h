#ifndef LOGGER_H
#define LOGGER_H

#include <QDateTime>
#include <QFile>
#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <deque>

enum class LogLevel
{
    Debug = 0,
    Info,
    Success,
    Warning,
    Error
};
Q_DECLARE_METATYPE(LogLevel)

struct LogEntry
{
    quint64 seq = 0;
    QDateTime timestamp;
    LogLevel level = LogLevel::Info;
    QString category;
    QString message;
};
Q_DECLARE_METATYPE(LogEntry)

/**
 * @brief Thread-safe multi-sink logging hub with bounded ring buffer, sequence-based
 *        incremental fetching, coalesced UI notification, and periodic batched file flushing.
 */
class LogHub : public QObject
{
    Q_OBJECT
public:
    static LogHub &instance();

    void initialize(bool captureQtMessages = true);
    void shutdown();

    void post(LogLevel level, const QString &category, const QString &message);
    QVector<LogEntry> fetchAfter(quint64 lastSeenSeq, quint64 *droppedCount = nullptr) const;
    QString logFilePath() const;

signals:
    void entriesAvailable();

private:
    explicit LogHub(QObject *parent = nullptr);
    ~LogHub() override;

    static void qtMessageBridge(QtMsgType type, const QMessageLogContext &ctx, const QString &msg);
    void flushPendingToFile();

    mutable QMutex m_mutex;
    std::deque<LogEntry> m_ring;
    std::deque<LogEntry> m_pendingDisk;
    quint64 m_nextSeq = 1;
    quint64 m_diskDroppedCount = 0;
    bool m_initialized = false;
    QString m_logFilePath;
    QFile m_file;
    QTimer m_flushTimer;
    QtMessageHandler m_prevHandler = nullptr;
    bool m_installedHandler = false;
    mutable std::atomic_bool m_uiNotifyPending{false};

    static constexpr int MaxRingCapacity = 1000;
    static constexpr int MaxDiskQueue = 4096;
};

namespace Log {
inline void debug(const QString &cat, const QString &msg)
{
    LogHub::instance().post(LogLevel::Debug, cat, msg);
}
inline void info(const QString &cat, const QString &msg)
{
    LogHub::instance().post(LogLevel::Info, cat, msg);
}
inline void ok(const QString &cat, const QString &msg)
{
    LogHub::instance().post(LogLevel::Success, cat, msg);
}
inline void warn(const QString &cat, const QString &msg)
{
    LogHub::instance().post(LogLevel::Warning, cat, msg);
}
inline void error(const QString &cat, const QString &msg)
{
    LogHub::instance().post(LogLevel::Error, cat, msg);
}
} // namespace Log

#endif // LOGGER_H
