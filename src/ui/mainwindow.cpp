#include "ui/mainwindow.h"
#include "algorithms/thermal/thermalpalette.h"
#include "ui/widgets/logpanel.h"
#include "ui/widgets/temperaturelegend.h"
#include <inspection_ui/ui_mainwindow.h>
#include <QCloseEvent>
#include <QComboBox>
#include <QEvent>
#include <QPixmap>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSizePolicy>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->paletteCombo->clear();
    for (const auto &entry : ThermalPalette::entries()) {
        ui->paletteCombo->addItem(entry.label, entry.key);
    }

    const QString initialPaletteKey = QStringLiteral("iron");
    ui->paletteCombo->setCurrentIndex(ui->paletteCombo->findData(initialPaletteKey));

    m_temperatureLegend = new TemperatureLegend(ui->paletteBarLabel,
                                                ui->maxTempLabel,
                                                ui->minTempLabel,
                                                this);
    m_temperatureLegend->setPaletteKey(initialPaletteKey);

    connect(ui->paletteCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if (index >= 0) {
                    const QString key = ui->paletteCombo->itemData(index).toString();
                    m_temperatureLegend->setPaletteKey(key);
                    emit paletteChanged(key);
                }
            });

    const QRegularExpression ipRegex(
        QStringLiteral("^((25[0-5]|2[0-4]\\d|1\\d\\d|[1-9]?\\d)\\.){0,3}"
                       "(25[0-5]|2[0-4]\\d|1\\d\\d|[1-9]?\\d)$"));
    ui->ipEdit->setValidator(new QRegularExpressionValidator(ipRegex, ui->ipEdit));

    ui->imageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    ui->imageLabel->setScaledContents(false);
    ui->imageLabel->installEventFilter(this);

    m_logPanel = new LogPanel(ui->logView, ui->debugCheck,
                              ui->clearLogButton, this);
    ui->mainSplitter->setStretchFactor(0, 4);
    ui->mainSplitter->setStretchFactor(1, 1);

    connect(ui->connectButton, &QPushButton::clicked,
            this, &MainWindow::handleConnectClicked);

    updateCameraState(CameraService::State::Disconnected, QStringLiteral("未连接"));
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::allowImmediateClose()
{
    m_allowClose = true;
}

void MainWindow::handleConnectClicked()
{
    if (m_cameraState == CameraService::State::Disconnected) {
        emit connectRequested(ui->ipEdit->text().trimmed());
        return;
    }

    if (m_cameraState == CameraService::State::Connecting
        || m_cameraState == CameraService::State::Streaming) {
        emit disconnectRequested();
    }
}

void MainWindow::showImage(const QImage &image, quint64 sequence)
{
    m_displayImage = image;
    renderImage();

    if (sequence != m_lastDisplayedSequence) {
        m_lastDisplayedSequence = sequence;
        ++m_displayedFrames;
    }
}

void MainWindow::updateCameraState(CameraService::State state, const QString &message)
{
    m_cameraState = state;
    ui->resultLabel->setText(message);
    ui->statusbar->showMessage(message, 5000);

    const bool disconnected = (state == CameraService::State::Disconnected);
    const bool stopping = (state == CameraService::State::Disconnecting);

    ui->ipEdit->setEnabled(disconnected);
    ui->connectButton->setEnabled(!stopping);

    if (disconnected) {
        ui->connectButton->setText(QStringLiteral("连接相机"));
    } else if (stopping) {
        ui->connectButton->setText(QStringLiteral("正在断开"));
    } else {
        ui->connectButton->setText(QStringLiteral("断开相机"));
    }

    if (disconnected || state == CameraService::State::Connecting) {
        m_displayImage = QImage();
        ui->imageLabel->clear();
        ui->imageLabel->setText(QStringLiteral("等待视频"));
        if (m_temperatureLegend) {
            m_temperatureLegend->clearTemperature();
        }

        m_displayedFrames = 0;
        m_lastDisplayedSequence = 0;
        m_displayFpsClock.invalidate();
        ui->previewFpsLabel->setText(QStringLiteral("RAW -- / 显示 -- fps"));
    }

    if (state == CameraService::State::Connecting || state == CameraService::State::Streaming) {
        if (!m_displayFpsClock.isValid()) {
            m_displayFpsClock.start();
        }
    }
}

void MainWindow::updateStreamStats(double fps, double /*maxGapMs*/, quint64 /*totalFrames*/)
{
    if (m_displayFpsClock.isValid()) {
        const qint64 elapsedMs = m_displayFpsClock.restart();
        if (elapsedMs > 0) {
            const double displayFps = 1000.0 * m_displayedFrames / elapsedMs;
            ui->previewFpsLabel->setText(
                QStringLiteral("RAW %1 / 显示 %2 fps")
                    .arg(fps, 0, 'f', 1)
                    .arg(displayFps, 0, 'f', 1));
            m_displayedFrames = 0;
        }
    }
}

void MainWindow::renderImage()
{
    if (m_displayImage.isNull()) {
        return;
    }
    const QSize area = ui->imageLabel->contentsRect().size();
    if (area.isEmpty()) {
        return;
    }

    const QImage scaled = m_displayImage.scaled(
        area, Qt::KeepAspectRatio, Qt::FastTransformation);
    ui->imageLabel->setPixmap(QPixmap::fromImage(scaled));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->imageLabel && event->type() == QEvent::Resize) {
        renderImage();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_allowClose) {
        QMainWindow::closeEvent(event);
        return;
    }

    event->ignore();
    setEnabled(false);
    emit closeRequested();
}
