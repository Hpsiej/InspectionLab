#ifndef RAWSTREAMCLIENT_H // 防止头文件重复展开。
#define RAWSTREAMCLIENT_H // 定义头文件保护标记。

#include <QObject> // 提供信号槽和父子对象管理。
#include <QThread> // 管理接收线程。
#include <QMutex> // 保护跨线程共享的接收状态。
#include <QString> // 表示相机地址和错误说明。
#include "rawframe.h" // 使用完整帧数据类型。
#include "core/framequeue.h" // 使用已有的有界队列。

class RawStreamWorker; // 这里只保存 Worker 指针。

class RawStreamClient : public QObject // 对外提供 RAW 接收接口。
{
    Q_OBJECT // 启用 Qt 信号槽。

public:
    explicit RawStreamClient(QObject *parent = nullptr); // 创建接收模块。
    ~RawStreamClient() override; // 销毁时停止 Worker 并等待线程退出。

    bool start(const QString &ip); // 接受启动请求时返回 true，不代表已经收到图像。
    void stop(); // 异步停止接收，完成后发出 stopped。

signals:
    void frameReceived(const RawFrame &frame, bool newest); // 提供完整帧及检查时是否为最新帧。
    void errorOccurred(const QString &message); // 向外报告当前连接错误。
    void stopped(); // 通知外部，停止操作已经完成。

private:
    bool acceptFrame(quint64 session, const RawFrame &frame); // 在接收线程执行，检查代次并入队。
    void scheduleDelivery(quint64 session); // 向本对象所属线程安排一次取帧事件。
    void deliver(quint64 session); // 在主线程分批取帧并向外发送。
    void handleError(quint64 session, const QString &message); // 在主线程处理 Worker 错误。
    void handleStopped(quint64 session); // 在主线程处理 Worker 停止通知。

    QThread m_thread; // 本模块拥有的接收线程。
    RawStreamWorker *m_worker = nullptr; // 运行在接收线程中的 Worker。

    QMutex m_mutex; // 保护连接编号、状态标记及它们与队列操作的组合。
    BoundedFrameQueue<RawFrame, 64> m_frames; // 实际创建最多容纳 64 帧的队列。

    quint64 m_session = 0; // 每次接受新连接时递增。
    bool m_running = false; // 当前是否允许接收和分发帧。
    bool m_stopping = false; // 当前是否正在等待后台停止。
    bool m_deliveryPending = false; // 是否已经安排或正在执行取帧任务。
};

#endif // 结束头文件保护。