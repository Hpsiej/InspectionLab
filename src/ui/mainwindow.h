#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "devices/camera/cameraservice.h"
#include <QElapsedTimer>
#include <QImage>
#include <QMainWindow>

class LogPanel;
class TemperatureLegend;
class QCloseEvent;
class QEvent;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

/**
 * @brief Pure presentation shell: forwards user intents as signals and displays camera/log state.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void allowImmediateClose();
    TemperatureLegend *temperatureLegend() const { return m_temperatureLegend; }

public slots:
    void showImage(const QImage &image, quint64 sequence);
    void updateCameraState(CameraService::State state, const QString &message);
    void updateStreamStats(double fps, double maxGapMs, quint64 totalFrames);

signals:
    void connectRequested(const QString &ip);
    void disconnectRequested();
    void closeRequested();
    void paletteChanged(const QString &key);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void handleConnectClicked();

private:
    void renderImage();

    Ui::MainWindow *ui = nullptr;
    LogPanel *m_logPanel = nullptr;
    TemperatureLegend *m_temperatureLegend = nullptr;
    CameraService::State m_cameraState = CameraService::State::Disconnected;
    QImage m_displayImage;
    bool m_allowClose = false;
    QElapsedTimer m_displayFpsClock;
    quint64 m_displayedFrames = 0;
    quint64 m_lastDisplayedSequence = 0;
};

#endif // MAINWINDOW_H
