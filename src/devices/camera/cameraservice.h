#ifndef CAMERASERVICE_H
#define CAMERASERVICE_H

#include <QObject>
#include <QSize>
#include <QString>

class LatestFrameStore;
class RawStreamReceiver;

/**
 * @brief Main-thread camera hardware facade managing connection state and stream sessions.
 */
class CameraService : public QObject
{
    Q_OBJECT
public:
    enum class State
    {
        Disconnected,
        Connecting,
        Streaming,
        Disconnecting
    };
    Q_ENUM(State)

    CameraService(RawStreamReceiver *receiver,
                  LatestFrameStore *store,
                  QObject *parent = nullptr);

    State state() const { return m_state; }
    quint64 activeSession() const { return m_session; }

    void connectCamera(const QString &ip);
    void disconnectCamera();
    bool shutdownAsync();

signals:
    void sessionOpened(quint64 streamId, const QString &ip);
    void stateChanged(CameraService::State state, const QString &message);
    void streamStatsUpdated(double fps, double maxGapMs, quint64 totalFrames);
    void stopped();

private slots:
    void handleFirstFrame(quint64 streamId, const QSize &sensorSize);
    void handleStatsUpdated(quint64 streamId, double fps, double maxGapMs, quint64 totalFrames);
    void handleStreamStopped(quint64 streamId);
    void handleStreamFailed(quint64 streamId, const QString &reason);

private:
    void setState(State next, const QString &message);
    void beginDisconnect(const QString &reason);

    RawStreamReceiver *m_receiver = nullptr;
    LatestFrameStore *m_store = nullptr;
    State m_state = State::Disconnected;
    quint64 m_session = 0;
    QString m_stopMessage;
};

#endif // CAMERASERVICE_H
