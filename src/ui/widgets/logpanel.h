#ifndef LOGPANEL_H
#define LOGPANEL_H

#include "core/log/logger.h"
#include <QObject>

class QCheckBox;
class QPlainTextEdit;
class QPushButton;

/**
 * @brief Color-coded live log viewer widget that pulls incremental batches from LogHub.
 */
class LogPanel : public QObject
{
    Q_OBJECT
public:
    LogPanel(QPlainTextEdit *view, QCheckBox *debugCheck,
             QPushButton *clearButton, QObject *parent = nullptr);

public slots:
    void clearLogs();

private slots:
    void pullNewEntries();
    void rebuildFromHistory();

private:
    void appendEntries(const QVector<LogEntry> &entries, quint64 dropped);

    QPlainTextEdit *m_view = nullptr;
    QCheckBox *m_debugCheck = nullptr;
    QPushButton *m_clearButton = nullptr;
    quint64 m_lastSeenSeq = 0;
    quint64 m_clearedBeforeSeq = 0;
};

#endif // LOGPANEL_H
