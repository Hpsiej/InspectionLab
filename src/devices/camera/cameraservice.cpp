#include "devices/camera/cameraservice.h"
#include "core/log/logger.h"
#include "core/stream/latestframestore.h"
#include "devices/camera/cameraconfig.h"
#include "devices/camera/rawstreamreceiver.h"
#include <QAbstractSocket>
#include <QHostAddress>
#include <QMetaObject>
#include <QUrl>

CameraService::CameraService(RawStreamReceiver *receiver,
                             LatestFrameStore *store,
                             QObject *parent)
    : QObject(parent)
    , m_receiver(receiver)
    , m_store(store)
{
    if (m_receiver) {
        connect(m_receiver, &RawStreamReceiver::firstFrameArrived,
                this, &CameraService::handleFirstFrame,
                Qt::QueuedConnection);
        connect(m_receiver, &RawStreamReceiver::statsUpdated,
                this, &CameraService::handleStatsUpdated,
                Qt::QueuedConnection);
        connect(m_receiver, &RawStreamReceiver::streamStopped,
                this, &CameraService::handleStreamStopped,
                Qt::QueuedConnection);
        connect(m_receiver, &RawStreamReceiver::streamFailed,
                this, &CameraService::handleStreamFailed,
                Qt::QueuedConnection);
    }
}

void CameraService::setState(State next, const QString &message)
{
    m_state = next;
    emit stateChanged(m_state, message);
}

void CameraService::connectCamera(const QString &ip)
{
    if (m_state != State::Disconnected) {
        Log::warn(QStringLiteral("相机"), QStringLiteral("当前相机正在连接或运行中，忽略重复连接请求"));
        return;
    }

    const QString trimmedIp = ip.trimmed();
    const QHostAddress address(trimmedIp);
    if (address.protocol() != QAbstractSocket::IPv4Protocol
        || address.toString() != trimmedIp) {
        const QString msg = QStringLiteral("无效的 IPv4 地址：%1").arg(trimmedIp);
        Log::error(QStringLiteral("相机"), msg);
        setState(State::Disconnected, msg);
        return;
    }

    if (!m_receiver || !m_store) {
        const QString msg = QStringLiteral("相机接收模块未初始化");
        Log::error(QStringLiteral("相机"), msg);
        setState(State::Disconnected, msg);
        return;
    }

    const quint64 streamId = ++m_session;
    m_stopMessage.clear();
    m_store->openSession(streamId);

    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(trimmedIp);
    url.setPort(CameraConfig::RawPort);
    url.setPath(QString::fromLatin1(CameraConfig::RawVideoPath));

    Log::info(QStringLiteral("相机"),
              QStringLiteral("正在连接 RAW 视频流 %1 ...").arg(url.toString()));

    setState(State::Connecting, QStringLiteral("正在连接，等待首帧图像"));
    emit sessionOpened(streamId, trimmedIp);

    const QSize size = CameraConfig::DefaultSensorSize;
    RawStreamReceiver *receiver = m_receiver;
    QMetaObject::invokeMethod(
        receiver,
        [receiver, streamId, url, size]() {
            receiver->startStream(streamId, url, size);
        },
        Qt::QueuedConnection);
}

void CameraService::disconnectCamera()
{
    if (m_state == State::Disconnected || m_state == State::Disconnecting) {
        return;
    }
    Log::info(QStringLiteral("相机"), QStringLiteral("正在断开相机连接..."));
    beginDisconnect(QStringLiteral("已断开相机"));
}

bool CameraService::shutdownAsync()
{
    if (m_state == State::Disconnected) {
        return true;
    }
    if (m_state == State::Disconnecting) {
        return false;
    }
    beginDisconnect(QStringLiteral("应用正在退出"));
    return false;
}

void CameraService::beginDisconnect(const QString &reason)
{
    m_stopMessage = reason;
    const quint64 activeId = m_session;
    if (m_store) {
        m_store->closeSession(activeId);
    }

    setState(State::Disconnecting, QStringLiteral("正在停止接收"));

    if (!m_receiver) {
        setState(State::Disconnected, m_stopMessage);
        emit stopped();
        return;
    }

    RawStreamReceiver *receiver = m_receiver;
    QMetaObject::invokeMethod(
        receiver,
        [receiver, activeId]() {
            receiver->stopStream(activeId);
        },
        Qt::QueuedConnection);
}

void CameraService::handleFirstFrame(quint64 streamId, const QSize & /*sensorSize*/)
{
    if (streamId != m_session || m_state != State::Connecting) {
        return;
    }
    setState(State::Streaming, QStringLiteral("正在接收视频"));
}

void CameraService::handleStatsUpdated(quint64 streamId, double fps, double maxGapMs, quint64 totalFrames)
{
    if (streamId != m_session || m_state != State::Streaming) {
        return;
    }
    emit streamStatsUpdated(fps, maxGapMs, totalFrames);
}

void CameraService::handleStreamStopped(quint64 streamId)
{
    if (streamId != m_session || m_state != State::Disconnecting) {
        return;
    }
    Log::info(QStringLiteral("相机"), m_stopMessage);
    setState(State::Disconnected, m_stopMessage);
    emit stopped();
}

void CameraService::handleStreamFailed(quint64 streamId, const QString &reason)
{
    if (streamId != m_session) {
        return;
    }

    if (m_store) {
        m_store->closeSession(streamId);
    }

    if (m_state == State::Disconnecting) {
        setState(State::Disconnected, m_stopMessage);
        emit stopped();
        return;
    }

    if (m_state == State::Connecting || m_state == State::Streaming) {
        Log::error(QStringLiteral("相机"), reason);
        setState(State::Disconnected, reason);
    }
}
