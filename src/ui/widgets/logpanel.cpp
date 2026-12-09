#include "ui/widgets/logpanel.h"
#include <QCheckBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>

namespace {
QString formatEntryHtml(const LogEntry &entry)
{
    const char *color = "#e6edf3";
    QString prefix;
    switch (entry.level) {
    case LogLevel::Debug:
        color = "#8b949e";
        break;
    case LogLevel::Info:
        color = "#e6edf3";
        break;
    case LogLevel::Success:
        color = "#3fb950";
        prefix = QStringLiteral("✔ ");
        break;
    case LogLevel::Warning:
        color = "#d29922";
        prefix = QStringLiteral("⚠ ");
        break;
    case LogLevel::Error:
        color = "#f85149";
        prefix = QStringLiteral("✖ ");
        break;
    }

    const QString text =
        QStringLiteral("[%1] [%2] %3%4")
            .arg(entry.timestamp.toString(QStringLiteral("HH:mm:ss.zzz")),
                 entry.category,
                 prefix,
                 entry.message);

    return QStringLiteral("<span style=\"color:%1; white-space:pre-wrap;\">%2</span>")
        .arg(QLatin1String(color), text.toHtmlEscaped());
}
} // namespace

LogPanel::LogPanel(QPlainTextEdit *view, QCheckBox *debugCheck,
                   QPushButton *clearButton, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_debugCheck(debugCheck)
{
    connect(clearButton, &QPushButton::clicked,
            this, &LogPanel::clearLogs);

    connect(m_debugCheck, &QCheckBox::toggled,
            this, &LogPanel::rebuildFromHistory);

    connect(&LogHub::instance(), &LogHub::entriesAvailable,
            this, &LogPanel::pullNewEntries, Qt::QueuedConnection);

    rebuildFromHistory();
}

void LogPanel::clearLogs()
{
    m_clearedBeforeSeq = m_lastSeenSeq;
    m_view->clear();
}

void LogPanel::rebuildFromHistory()
{
    m_view->clear();
    quint64 dropped = 0;
    const QVector<LogEntry> entries = LogHub::instance().fetchAfter(m_clearedBeforeSeq, &dropped);
    appendEntries(entries, dropped);
}

void LogPanel::pullNewEntries()
{
    quint64 dropped = 0;
    const QVector<LogEntry> entries = LogHub::instance().fetchAfter(m_lastSeenSeq, &dropped);
    appendEntries(entries, dropped);
}

void LogPanel::appendEntries(const QVector<LogEntry> &entries, quint64 dropped)
{
    if (entries.isEmpty() && dropped == 0) {
        return;
    }

    QScrollBar *bar = m_view->verticalScrollBar();
    const bool atBottom = !bar || (bar->value() >= bar->maximum() - 4);
    const int previousScroll = bar ? bar->value() : 0;

    if (dropped > 0) {
        m_view->appendHtml(
            QStringLiteral("<span style=\"color:#d29922;\">⚠ 提示：日志缓冲已覆盖 %1 条较早记录</span>")
                .arg(dropped));
    }

    const bool showDebug = m_debugCheck && m_debugCheck->isChecked();
    for (const LogEntry &entry : entries) {
        if (entry.seq > m_lastSeenSeq) {
            m_lastSeenSeq = entry.seq;
        }
        if (!showDebug && entry.level == LogLevel::Debug) {
            continue;
        }
        m_view->appendHtml(formatEntryHtml(entry));
    }

    if (bar) {
        if (atBottom) {
            bar->setValue(bar->maximum());
        } else {
            bar->setValue(previousScroll);
        }
    }
}
