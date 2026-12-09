#ifndef RAWSTREAMRECEIVER_H
#define RAWSTREAMRECEIVER_H

#include "core/memory/alignedbuffer.h"
#include "core/types/rawframe.h"
#include "devices/camera/rawframeassembler.h"
#include <QObject>
#include <QSize>
#include <QString>
#include <QUrl>
#include <memory>

class HttpClient;
class LatestFrameStore;
class QNetworkReply;

/**
 * @brief Camera 10081 RAW continuous stream receiver.
 * Intended to be moved to m_cameraThread via moveToThread; uses no internal mutexes
 * and relies on streamId session stamps to isolate reconnects.
 */
class RawStreamReceiver : public QObject
{
    Q_OBJECT
public:
    RawStreamReceiver(LatestFrameStore *store,
                      std::shared_ptr<FrameBufferPool> pool,
                      QObject *parent = nullptr);
    ~RawStreamReceiver() override;

public slots:
    void startStream(quint64 streamId, const QUrl &url, const QSize &sensorSize);
    void stopStream(quint64 streamId);
    void stopAll();

signals:
    void firstFrameArrived(quint64 streamId, const QSize &sensorSize);
    void statsUpdated(quint64 streamId, double fps, double maxGapMs, quint64 totalFrames);
    void streamStopped(quint64 streamId);
    void streamFailed(quint64 streamId, const QString &reason);

private:
    void closeActiveReply();
    void handleReadyRead();
    void handleFinished();
    void failCurrentSession(const QString &reason);

    LatestFrameStore *m_store = nullptr;
    std::shared_ptr<FrameBufferPool> m_pool;
    HttpClient *m_http = nullptr;
    QNetworkReply *m_reply = nullptr;
    RawFrameAssembler m_assembler;

    QSize m_sensorSize;
    quint64 m_streamId = 0;
    quint64 m_sequence = 0;
    bool m_active = false;

    qint64 m_lastFrameNs = 0;
    qint64 m_lastStatsNs = 0;
    quint64 m_periodFrames = 0;
    double m_maxGapMs = 0.0;
};

#endif // RAWSTREAMRECEIVER_H
