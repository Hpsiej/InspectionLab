#include "app/application.h"
#include "algorithms/thermal/temperatureconverter.h"
#include "algorithms/thermal/thermalrenderer.h"
#include "core/log/logger.h"
#include "core/types/rawframe.h"
#include "core/types/temperaturelut.h"
#include "devices/camera/cameraconfig.h"
#include "devices/camera/cameralutclient.h"
#include "devices/camera/cameraservice.h"
#include "devices/camera/rawstreamreceiver.h"
#include "ui/mainwindow.h"
#include "ui/widgets/temperaturelegend.h"
#include "workflows/previewcontroller.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

Application::Application(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<RawFrame>("RawFrame");
    qRegisterMetaType<RadiationModel>("RadiationModel");
    qRegisterMetaType<RadiometricParams>("RadiometricParams");
    qRegisterMetaType<TemperatureCalibrationPoint>("TemperatureCalibrationPoint");
    qRegisterMetaType<QVector<TemperatureCalibrationPoint>>("QVector<TemperatureCalibrationPoint>");
    qRegisterMetaType<TemperatureRange>("TemperatureRange");
    qRegisterMetaType<ConstTemperatureLutPtr>("ConstTemperatureLutPtr");
    qRegisterMetaType<RenderResult>("RenderResult");
    qRegisterMetaType<CameraService::State>("CameraService::State");

    LogHub::instance().initialize(true);
    Log::info(QStringLiteral("系统"), QStringLiteral("InspectionLab 启动，日志与内存池初始化完成"));

    const std::size_t frameBytes =
        std::size_t(CameraConfig::DefaultSensorSize.width())
        * std::size_t(CameraConfig::DefaultSensorSize.height()) * 2u;
    m_framePool = makeFrameBufferPool(frameBytes, 8, 240);

    m_previewPool.setMaxThreadCount(1);

    m_receiver = new RawStreamReceiver(&m_latestStore, m_framePool);
    m_receiver->moveToThread(&m_cameraThread);
    connect(&m_cameraThread, &QThread::finished, m_receiver, &QObject::deleteLater);
    m_cameraThread.setObjectName(QStringLiteral("camera_io"));
    m_cameraThread.start();

    m_camera = new CameraService(m_receiver, &m_latestStore, this);
    m_lutClient = new CameraLutClient(this);
    m_preview = new PreviewController(&m_latestStore, &m_previewPool, this);
    m_window = std::make_unique<MainWindow>();

#ifdef Q_OS_WIN
    // 取得这个 Qt 窗口对应的 Windows 原生句柄。
    const HWND hwnd = reinterpret_cast<HWND>(m_window->winId());

    // 使用 Windows 定义的属性编号，兼容旧版 MinGW 头文件。
    constexpr DWORD darkModeAttribute     = 20;
    constexpr DWORD captionColorAttribute = 35;
    constexpr DWORD textColorAttribute    = 36;

    const BOOL darkMode = TRUE;
    const COLORREF captionColor = RGB(0, 0, 0);
    const COLORREF textColor = RGB(240, 241, 243);

    DwmSetWindowAttribute(hwnd, darkModeAttribute,
                          &darkMode, sizeof(darkMode));
    DwmSetWindowAttribute(hwnd, captionColorAttribute,
                          &captionColor, sizeof(captionColor));
    DwmSetWindowAttribute(hwnd, textColorAttribute,
                          &textColor, sizeof(textColor));
#endif

    connect(m_camera, &CameraService::sessionOpened,
            m_lutClient, &CameraLutClient::fetchCalibration);

    connect(m_camera, &CameraService::stateChanged,
            this, [this](CameraService::State state, const QString &message) {
                const bool active = (state == CameraService::State::Connecting
                                     || state == CameraService::State::Streaming);
                if (state == CameraService::State::Disconnected
                    || state == CameraService::State::Disconnecting) {
                    m_lutClient->cancel();
                }
                if (state == CameraService::State::Disconnected
                    || state == CameraService::State::Connecting) {
                    m_preview->clearTemperatureLut();
                }
                m_preview->setEnabled(active);
                if (m_window) {
                    m_window->updateCameraState(state, message);
                }
            });

    connect(m_lutClient, &CameraLutClient::calibrationDataReceived,
            this, [this](quint64 streamId,
                         int lutIndex,
                         const QVector<TemperatureCalibrationPoint> &points,
                         const RadiometricParams &params) {
                if (!m_camera || streamId != m_camera->activeSession()) {
                    return;
                }
                if (m_camera->state() != CameraService::State::Connecting
                    && m_camera->state() != CameraService::State::Streaming) {
                    return;
                }

                ConstTemperatureLutPtr lut = TemperatureConverter::buildLut(lutIndex, points, params);
                if (!lut) {
                    Log::warn(QStringLiteral("标定"),
                              QStringLiteral("温度标定表 #%1 有效锚点不足，暂按原始 AD 拉伸显示")
                                  .arg(lutIndex));
                    return;
                }

                if (params.applyCompensation) {
                    const QString modelName = (params.model == RadiationModel::SakumaHattori)
                                                  ? QStringLiteral("SH")
                                                  : QStringLiteral("SB");
                    Log::ok(QStringLiteral("标定"),
                            QStringLiteral("温度标定表 #%1 已加载并完成辐射修正（%2 个锚点，模型 %3，发射率 %4，环境 %5 °C，反射 %6 °C，距离 %7 m，湿度 %8%，偏移 %9 °C，范围 %10 ~ %11 °C）")
                                .arg(lut->lutIndex())
                                .arg(lut->pointCount())
                                .arg(modelName)
                                .arg(params.emissivity, 0, 'f', 2)
                                .arg(params.ambientTempC, 0, 'f', 1)
                                .arg(params.reflectedTempC, 0, 'f', 1)
                                .arg(params.distanceMeters, 0, 'f', 2)
                                .arg(params.relativeHumidity * 100.0, 0, 'f', 0)
                                .arg(params.offsetCelsius, 0, 'f', 1)
                                .arg(lut->tableMinCelsius(), 0, 'f', 1)
                                .arg(lut->tableMaxCelsius(), 0, 'f', 1));
                } else {
                    Log::ok(QStringLiteral("标定"),
                            QStringLiteral("温度标定表 #%1 已加载（%2 个标定点，未启用辐射补偿，黑体范围 %3 ~ %4 °C）")
                                .arg(lut->lutIndex())
                                .arg(lut->pointCount())
                                .arg(lut->tableMinCelsius(), 0, 'f', 1)
                                .arg(lut->tableMaxCelsius(), 0, 'f', 1));
                }
                m_preview->setTemperatureLut(std::move(lut));
            });

    connect(m_camera, &CameraService::streamStatsUpdated,
            m_window.get(), &MainWindow::updateStreamStats);
    connect(m_preview, &PreviewController::imageReady,//预览图片整理好在这里接收之后显示
            m_window.get(), &MainWindow::showImage);
    connect(m_preview, &PreviewController::temperatureRangeReady,  //温度范围计算好之后传到这个里面
            m_window->temperatureLegend(), &TemperatureLegend::setTemperatureRange);

    connect(m_window.get(), &MainWindow::paletteChanged,
            m_preview, &PreviewController::setPaletteKey);//收到调色板之后在这里面进行设置

    connect(m_window.get(), &MainWindow::connectRequested,
            m_camera, &CameraService::connectCamera);
    connect(m_window.get(), &MainWindow::disconnectRequested,
            m_camera, &CameraService::disconnectCamera);
    connect(m_window.get(), &MainWindow::closeRequested,
            this, &Application::beginCloseSequence);

    m_closeGuardTimer.setSingleShot(true);
    m_closeGuardTimer.setInterval(1500);
    connect(&m_closeGuardTimer, &QTimer::timeout, this, &Application::finalizeClose);
}

Application::~Application()
{
    if (!m_finalized) {
        m_closing = true;
        finalizeClose();
    }
}

void Application::show()
{
    if (m_window) {
        m_window->show();
    }
}

void Application::beginCloseSequence()
{
    if (m_closing) {
        return;
    }
    m_closing = true;
    Log::info(QStringLiteral("系统"), QStringLiteral("正在执行退出清理流程..."));

    if (m_lutClient) {
        m_lutClient->cancel();
    }
    if (m_preview) {
        m_preview->setEnabled(false);
    }
    m_latestStore.closeAll();

    if (!m_camera || m_camera->shutdownAsync()) {
        finalizeClose();
        return;
    }

    connect(m_camera, &CameraService::stopped, this, &Application::finalizeClose);
    m_closeGuardTimer.start();
}

void Application::finalizeClose()
{
    if (m_finalized) {
        return;
    }
    m_finalized = true;
    m_closeGuardTimer.stop();

    if (m_lutClient) {
        m_lutClient->cancel();
    }
    if (m_preview) {
        m_preview->setEnabled(false);
    }
    m_latestStore.closeAll();

    // Drain bounded preview pool before shutting down camera I/O thread and destroying resources.
    m_previewPool.waitForDone();

    if (m_cameraThread.isRunning()) {
        m_cameraThread.quit();
        m_cameraThread.wait();
    }

    if (m_framePool) {
        const auto st = m_framePool->stats();
        Log::info(QStringLiteral("内存池"),
                  QStringLiteral("退出统计：命中 %1 次，新建 %2 次，峰值持有 %3 块，未释放 %4 块")
                      .arg(st.hitCount)
                      .arg(st.missCount)
                      .arg(st.peakInUse)
                      .arg(st.inUseCount));
    }

    LogHub::instance().shutdown();

    if (m_window) {
        m_window->allowImmediateClose();
        m_window->close();
    }
}
