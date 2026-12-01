#ifndef CAMERACONTROLLER_H // 防止头文件重复展开。
#define CAMERACONTROLLER_H // 定义头文件保护标记。

#include <QObject> // 提供信号槽和父子对象管理。
#include <QImage> // 向窗口提供显示图像。
#include <QString> // 保存地址和状态说明。
#include "rawframe.h" // 向其他业务提供完整 RAW 帧。

class RawStreamClient; // 相机接收模块。
class TemperatureFrameProcessor; // 图像处理模块。

class CameraController : public QObject // 对外代表软件中的这台相机。
{
    Q_OBJECT // 启用信号槽。

public:
    enum class State { // 定义相机对外状态。
        Disconnected, // 未连接，可以发起连接。
        Connecting, // 正在等待第一张有效图像。
        Streaming, // 正在提供显示图像。
        Disconnecting // 正在等待后台停止。
    };
    Q_ENUM(State) // 将枚举加入 Qt 元对象系统，便于调试和后续扩展。

    explicit CameraController(QObject *parent = nullptr); // 创建相机模块。
    ~CameraController() override; // 依次结束接收和处理模块。

    State state() const; // 查询当前状态。
    void connectCamera(const QString &ip); // 请求连接指定相机。
    void disconnectCamera(); // 请求主动断开相机。

signals:
    void stateChanged(CameraController::State state, const QString &message); // 通知状态和说明文字。
    void imageReady(const QImage &image); // 向窗口提供处理后的图像。
    void rawFrameReady(const RawFrame &frame); // 向后续采集、分析等业务提供原始帧。
    void errorOccurred(const QString &message); // 报告相机或图像处理错误。

private:
    void setState(State state, const QString &message); // 统一更新状态并发出通知。
    void beginStop(const QString &message); // 开始停止，并保存停止后的说明。
    void handleError(const QString &message); // 统一处理接收或转换错误。

    RawStreamClient *m_stream = nullptr; // 接收模块，由当前相机对象拥有。
    TemperatureFrameProcessor *m_processor = nullptr; // 图像处理模块，由当前相机对象拥有。

    State m_state = State::Disconnected; // 初始处于未连接状态。
    QString m_stopMessage; // 保存停止完成后应显示的原因。
};

#endif // 结束头文件保护。