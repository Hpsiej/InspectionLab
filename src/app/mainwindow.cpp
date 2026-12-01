#include "mainwindow.h" // 引入窗口声明。
#include "ui_mainwindow.h" // 访问 Designer 控件。
#include <QEvent> // 检查图像区域的尺寸变化事件。
#include <QPixmap> // 将 QImage 转换为 QLabel 显示的图片。
#include <QSizePolicy> // 配置图像标签参与布局的方式。

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent) // 初始化窗口基类。
    , ui(new Ui::MainWindow) // 创建界面访问对象。
{
    ui->setupUi(this); // 创建控件和布局。

    ui->ipEdit->setInputMask(
        QStringLiteral("900.900.900.900;_")); // 保留现有 IP 输入格式。

    ui->imageLabel->setSizePolicy(
        QSizePolicy::Ignored, QSizePolicy::Ignored); // 避免图片的建议尺寸反过来撑大布局。

    ui->imageLabel->setScaledContents(false); // 由我们等比例缩放，避免标签自动拉伸变形。
    ui->imageLabel->installEventFilter(this); // 让窗口观察图像区域的尺寸变化。

    m_camera = new CameraController(this); // 创建统一相机入口，内部组织接收和处理模块。

    connect(ui->connectButton, &QPushButton::clicked,
            this, &MainWindow::handleConnectClicked); // 绑定连接按钮。

    connect(m_camera, &CameraController::stateChanged,
            this, &MainWindow::updateCameraState); // 根据相机实际状态更新界面。

    connect(m_camera, &CameraController::imageReady,
            this, [this](const QImage &image) { // 在主线程接收显示图像。
                m_displayImage = image; // 保留原始大小图像。
                renderImage(); // 立即刷新画面，不需要定时轮询。
            });

    connect(m_camera, &CameraController::errorOccurred,
            this, [this](const QString &message) { // 接收错误通知。
                ui->statusbar->showMessage(message, 8000); // 在状态栏显示错误，单位为毫秒。
            });

    updateCameraState(m_camera->state(), tr("未连接")); // 初始化按钮和状态文字。
}
void MainWindow::handleConnectClicked()
{
    const CameraController::State state = m_camera->state(); // 以相机对象的状态为依据。

    if (state == CameraController::State::Disconnected) { // 未连接时发起连接。
        QString ip = ui->ipEdit->text().trimmed(); // 读取地址并去掉首尾空白。
        ip.remove(QLatin1Char(' ')); // 去掉输入掩码可能留下的内部空格。
        m_camera->connectCamera(ip); // 将连接交给相机模块。
        return; // 本次点击处理结束。
    }

    if (state == CameraController::State::Connecting
        || state == CameraController::State::Streaming) { // 等待图像或显示过程中都允许断开。
        m_camera->disconnectCamera(); // 请求相机模块停止。
    }
}
void MainWindow::updateCameraState(
    CameraController::State state, const QString &message)
{
    ui->resultLabel->setText(message); // 显示相机模块提供的状态说明。

    const bool disconnected =
        state == CameraController::State::Disconnected; // 判断是否允许修改地址。

    const bool stopping =
        state == CameraController::State::Disconnecting; // 判断是否正在等待停止。

    ui->ipEdit->setEnabled(disconnected); // 只有未连接时才能编辑地址。
    ui->connectButton->setEnabled(!stopping); // 停止完成前禁止重复点击。

    if (disconnected) { // 未连接时显示连接操作。
        ui->connectButton->setText(tr("连接相机")); // 恢复连接按钮文字。
    } else if (stopping) { // 正在等待后台停止。
        ui->connectButton->setText(tr("正在断开")); // 明确显示当前不可重复操作。
    } else {
        ui->connectButton->setText(tr("断开相机")); // 连接中和显示中都允许断开。
    }

    if (disconnected || state == CameraController::State::Connecting) { // 断开或开始新连接时清除旧图。
        m_displayImage = QImage(); // 不保留上一条连接的画面。
        ui->imageLabel->clear(); // 清除标签中的旧图片。
        ui->imageLabel->setText(tr("等待视频")); // 显示等待提示。
    }
}
void MainWindow::renderImage()
{
    if (m_displayImage.isNull()) { // 尚未收到图像时没有可绘制内容。
        return; // 保留等待提示。
    }

    const QSize area =
        ui->imageLabel->contentsRect().size(); // 获取标签内部可用区域。

    if (area.isEmpty()) { // 控件还没有有效显示尺寸时不进行缩放。
        return; // 等布局调整完成。
    }

    const QImage scaled = m_displayImage.scaled(
        area,
        Qt::KeepAspectRatio,
        Qt::FastTransformation); // 保持宽高比，使用开销较低的缩放方式。

    ui->imageLabel->setPixmap(
        QPixmap::fromImage(scaled)); // 在主线程更新图像控件。
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->imageLabel
        && event->type() == QEvent::Resize) { // 只关注图像控件的尺寸变化。
        renderImage(); // 用保存的原图重新适配显示区域。
    }

    return QMainWindow::eventFilter(watched, event); // 不拦截事件，继续交给 Qt 正常处理。
}

MainWindow::~MainWindow()
{
    delete m_camera; // 先结束相机内部接收和处理线程。
    delete ui; // 再释放界面访问对象。
}