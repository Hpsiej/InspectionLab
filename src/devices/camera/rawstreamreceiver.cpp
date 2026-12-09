#include "devices/camera/rawstreamreceiver.h"
#include "core/log/logger.h"
#include "core/stream/latestframestore.h"
#include "devices/camera/cameraconfig.h"
#include "devices/camera/httpclient.h"
#include <QNetworkReply>
#include <QNetworkRequest>

RawStreamReceiver::RawStreamReceiver(LatestFrameStore *store,
                                     std::shared_ptr<FrameBufferPool> pool,
                                     QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_pool(std::move(pool))
{
}

RawStreamReceiver::~RawStreamReceiver()
{
    closeActiveReply();
}

void RawStreamReceiver::closeActiveReply()
{
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_assembler.clear();
}

void RawStreamReceiver::startStream(quint64 streamId, const QUrl &url, const QSize &sensorSize)
{
    closeActiveReply();

    m_streamId = streamId;
    m_sensorSize = sensorSize;
    m_sequence = 0;
    m_active = false;
    m_lastFrameNs = 0;
    m_lastStatsNs = steadyClockNs();
    m_periodFrames = 0;
    m_maxGapMs = 0.0;

    if (!m_store || !m_pool) {
        failCurrentSession(QStringLiteral("接收模块未注入有效的帧存储或内存池"));
        return;
    }
    if (!url.isValid() || url.host().isEmpty()) {
        failCurrentSession(QStringLiteral("无效的 RAW 流地址"));
        return;
    }
    if (!m_assembler.reset(sensorSize, m_pool)) {
        failCurrentSession(QStringLiteral("RAW 图像尺寸配置无效或超出内存池块大小"));
        return;
    }

    // Lazily create HttpClient inside the target I/O thread so QNetworkAccessManager shares affinity.
    if (!m_http) {
        m_http = new HttpClient(this);
    }

    m_reply = m_http->get(url, CameraConfig::TransferTimeoutMs);
    m_reply->setReadBufferSize(CameraConfig::ReadBufferBytes);
    m_active = true;

    connect(m_reply, &QNetworkReply::readyRead, this, &RawStreamReceiver::handleReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &RawStreamReceiver::handleFinished);
}

void RawStreamReceiver::stopStream(quint64 streamId)
{
    if (!m_active || streamId != m_streamId) {
        return;
    }
    closeActiveReply();
    m_active = false;
    emit streamStopped(streamId);
}

void RawStreamReceiver::stopAll()
{
    const quint64 id = m_streamId;
    closeActiveReply();
    m_active = false;
    emit streamStopped(id);
}

void RawStreamReceiver::failCurrentSession(const QString &reason)
{
    const quint64 id = m_streamId;
    closeActiveReply();
    m_active = false;
    emit streamFailed(id, reason);
}

void RawStreamReceiver::handleReadyRead()
{
    if (!m_active || !m_reply) {
        return;
    }

    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 0 && status != 200) {
        failCurrentSession(QStringLiteral("RAW 接口返回 HTTP %1").arg(status));
        return;
    }

    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty()) {
        return;
    }

    QString parseError;
    bool sessionClosed = false;

    const auto onFrame = [this, &sessionClosed](ConstFrameBufferPtr buffer) {
        if (sessionClosed || !m_active) {
            return;
        }

        const qint64 nowNs = steadyClockNs();
        if (m_lastFrameNs > 0) {
            const double gapMs = double(nowNs - m_lastFrameNs) / 1e6;
            if (gapMs > m_maxGapMs) {
                m_maxGapMs = gapMs;
            }
        }
        m_lastFrameNs = nowNs;
        ++m_periodFrames;
        ++m_sequence;

        RawFrame frame;
        frame.buffer = std::move(buffer);
        frame.size = m_sensorSize;
        frame.streamId = m_streamId;
        frame.sequence = m_sequence;
        frame.receivedAtUtc = QDateTime::currentDateTimeUtc();
        frame.receivedMonotonicNs = nowNs;

        if (!m_store->publish(frame)) {
            // Main thread has closed this session; stop silently without reporting an error.
            sessionClosed = true;
            return;
        }

        if (m_sequence == 1) {
            Log::ok(QStringLiteral("相机"),
                    QStringLiteral("成功接收首帧 (%1×%2)，RAW 视频流正常")
                        .arg(m_sensorSize.width())
                        .arg(m_sensorSize.height()));
            emit firstFrameArrived(m_streamId, m_sensorSize);
        }

        const qint64 statsElapsedNs = nowNs - m_lastStatsNs;
        if (statsElapsedNs >= 2000000000LL) {
            const double fps = double(m_periodFrames) * 1e9 / double(statsElapsedNs);
            emit statsUpdated(m_streamId, fps, m_maxGapMs, m_sequence);
            m_lastStatsNs = nowNs;
            m_periodFrames = 0;
            m_maxGapMs = 0.0;
        }
    };

    if (!m_assembler.append(chunk, parseError, onFrame)) {
        failCurrentSession(QStringLiteral("RAW 数据解析失败：%1").arg(parseError));
        return;
    }

    if (sessionClosed) {
        closeActiveReply();
        m_active = false;
    }
}

void RawStreamReceiver::handleFinished()
{
    if (!m_active || !m_reply) {
        return;
    }

    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString message =
        (m_reply->error() == QNetworkReply::NoError)
            ? QStringLiteral("相机结束了 RAW 数据流 (HTTP %1)").arg(status)
            : QStringLiteral("RAW 接收失败：%1 (HTTP %2)")
                  .arg(m_reply->errorString())
                  .arg(status);

    failCurrentSession(message);
}
