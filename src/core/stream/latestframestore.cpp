#include "core/stream/latestframestore.h"
#include <QMutexLocker>

LatestFrameStore::LatestFrameStore(QObject *parent)
    : QObject(parent)
{
}

void LatestFrameStore::openSession(quint64 streamId)
{
    QMutexLocker lock(&m_mutex);
    m_activeStreamId = streamId;
    m_open = true;
    m_latest = RawFrame{};
    m_notifyPending = false;
}

void LatestFrameStore::closeSession(quint64 streamId)
{
    QMutexLocker lock(&m_mutex);
    if (streamId != m_activeStreamId) {
        return;  // 旧连接迟到的停止通知
    }

    m_open = false;
    m_latest = RawFrame{};
    m_notifyPending = false;
}

void LatestFrameStore::closeAll()
{
    QMutexLocker lock(&m_mutex);
    m_open = false;
    m_latest = RawFrame{};
    m_notifyPending = false;
}

bool LatestFrameStore::publish(const RawFrame &frame)
{
    if (!frame.isValid()) {
        return false;
    }

    {
        QMutexLocker lock(&m_mutex);
        if (!m_open || frame.streamId != m_activeStreamId) {
            return false;
        }

        m_latest = frame;  // 即使已发过提醒，也要更新为最新帧

        if (m_notifyPending) {
            return true;
        }
        m_notifyPending = true;
    }

    emit frameUpdated();  // 此时已解锁
    return true;
}

RawFrame LatestFrameStore::latestSnapshot() const
{
    QMutexLocker lock(&m_mutex);
    m_notifyPending = false;
    return m_latest;  // 关闭或刚打开时，m_latest 已被设为空帧
}