#ifndef APPLICATION_H
#define APPLICATION_H

#include "core/memory/alignedbuffer.h"
#include "core/stream/latestframestore.h"
#include <QObject>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <memory>

class CameraLutClient;
class CameraService;
class MainWindow;
class PreviewController;
class RawStreamReceiver;

/**
 * @brief Composition root: explicitly owns background threads, thread pools,
 *        shared frame infrastructure, services, workflows, UI, and shutdown order.
 */
class Application : public QObject
{
    Q_OBJECT
public:
    explicit Application(QObject *parent = nullptr);
    ~Application() override;

    void show();

private slots:
    void beginCloseSequence();
    void finalizeClose();

private:
    bool m_closing = false;
    bool m_finalized = false;

    std::shared_ptr<FrameBufferPool> m_framePool;
    LatestFrameStore m_latestStore;

    QThread m_cameraThread;
    QThreadPool m_previewPool;

    RawStreamReceiver *m_receiver = nullptr;
    CameraService *m_camera = nullptr;
    CameraLutClient *m_lutClient = nullptr;
    PreviewController *m_preview = nullptr;
    std::unique_ptr<MainWindow> m_window;
    QTimer m_closeGuardTimer;
};

#endif // APPLICATION_H
