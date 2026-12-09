#pragma once

#include "core/types/rawframe.h"
#include <QMutex>
#include <QObject>

class LatestFrameStore : public QObject
{
    Q_OBJECT

public:
    explicit LatestFrameStore(QObject *parent = nullptr);

    void openSession(quint64 streamId);
    void closeSession(quint64 streamId);
    void closeAll();

    bool publish(const RawFrame &frame);
    RawFrame latestSnapshot() const;

signals:
    void frameUpdated();

private:
    mutable QMutex m_mutex;
    RawFrame m_latest;
    quint64 m_activeStreamId = 0;
    bool m_open = false;
    mutable bool m_notifyPending = false;
};