#ifndef TEMPERATUREFRAMEPROCESSOR_H // 防止头文件重复展开。
#define TEMPERATUREFRAMEPROCESSOR_H // 定义头文件保护标记。

#include <QObject> // 提供信号槽和父子对象管理。
#include <QThread> // 管理图像处理线程。
#include <QImage> // 保存转换后的图像。
#include <QString> // 保存错误说明。
#include "camera/rawframe.h" // 使用完整 RAW 帧。

class TemperatureFrameWorker; // 后台计算对象，只在 cpp 中定义。

class TemperatureFrameProcessor : public QObject // 对外提供图像处理接口。
{
    Q_OBJECT // 启用信号槽。

public:
    explicit TemperatureFrameProcessor(QObject *parent = nullptr); // 创建处理模块。
    ~TemperatureFrameProcessor() override; // 销毁时等待后台计算结束。

    void submit(const RawFrame &frame); // 提交预览帧，忙时只保留最新待处理帧。
    void clear(); // 丢弃待处理帧，并使已经提交的旧结果失效。

signals:
    void imageReady(const QImage &image); // 在主线程通知外部，显示图像已生成。
    void errorOccurred(const QString &message); // 在主线程报告转换错误。

private:
    void dispatchPending(); // 将待处理帧送往后台，一次只安排一个任务。
    void finish(quint64 epoch, const QImage &image); // 在主线程接收一次计算结果。

    QThread m_thread; // 本模块拥有的处理线程。
    TemperatureFrameWorker *m_worker = nullptr; // 在处理线程中执行像素转换。

    RawFrame m_pendingFrame; // 保存最新的一张待处理帧。
    bool m_hasPending = false; // 表示是否确实有待处理帧。
    bool m_busy = false; // 表示已安排的任务尚未完成结果交接。
    quint64 m_epoch = 0; // 预览代次，用来屏蔽清理之前的旧结果。
};

#endif // 结束头文件保护。