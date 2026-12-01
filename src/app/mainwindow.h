#ifndef MAINWINDOW_H // 防止头文件重复展开。
#define MAINWINDOW_H // 定义头文件保护标记。

#include <QMainWindow> // 提供主窗口。
#include <QImage> // 保存原始分辨率的显示图像。
#include "camera/cameracontroller.h" // 窗口只使用相机控制接口。

class QEvent; // 声明事件类型，具体定义放在 cpp 中。

QT_BEGIN_NAMESPACE // 与 Qt 生成代码保持一致。
namespace Ui {
class MainWindow; // 声明 Designer 生成的界面访问类。
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow // 应用主窗口。
{
    Q_OBJECT // 启用信号槽。

public:
    explicit MainWindow(QWidget *parent = nullptr); // 创建窗口。
    ~MainWindow() override; // 退出时先结束相机模块。

protected:
    bool eventFilter(QObject *watched, QEvent *event) override; // 观察图像控件的尺寸变化。

private:
    void handleConnectClicked(); // 根据相机状态执行连接或断开。
    void updateCameraState(CameraController::State state, const QString &message); // 更新按钮和状态文字。
    void renderImage(); // 按图像区域大小绘制当前图片。

    Ui::MainWindow *ui; // 访问界面控件。
    CameraController *m_camera = nullptr; // 窗口唯一直接使用的相机对象。
    QImage m_displayImage; // 保存未缩放的显示图，供窗口变化时重新绘制。
};

#endif // 结束头文件保护。