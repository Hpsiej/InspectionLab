#ifndef RAWSTREAMWORKER_H // 防止头文件重复展开。
#define RAWSTREAMWORKER_H // 定义头文件保护标记。

#include <QObject> // 提供信号槽和父子对象管理。
#include <QString> // 保存 IP 和错误说明。
#include <functional> // 提供 std::function 回调类型。
#include "rawframe.h" // 使用完整 RAW 帧的数据结构。
#include "rawframeassembler.h" // 使用已有组帧器。

class HttpClient; // 这里只保存指针，完整定义放在 cpp 中包含。
class QNetworkReply; // 表示当前网络请求的响应。

class RawStreamWorker : public QObject // 在接收线程中执行网络接收和组帧。
{
    Q_OBJECT // 启用信号槽。

public:
    using FrameSink =
        std::function<bool(quint64, const RawFrame &)>; // 接收连接编号和完整帧，返回是否接受成功。

    explicit RawStreamWorker(
        FrameSink sink, // 创建时传入完整帧的交付动作。
        QObject *parent = nullptr); // 后面移入线程时，不给 Worker 设置父对象。

    ~RawStreamWorker() override; // 销毁前清理接收资源。

public slots:
    void start(const QString &ip, quint64 session); // 启动指定编号的一次连接。
    void stop(); // 停止接收，并通知外部清理完成。

signals:
    void errorOccurred(quint64 session, const QString &message); // 报告哪次连接发生错误。
    void stopped(quint64 session); // 报告哪次连接已经停止。

private:
    void clearConnection(); // 清理网络请求和组帧状态，不发送通知。
    void fail(const QString &message); // 清理后统一报告错误。
    void openRaw(const QString &ip); // 创建 RAW 请求并连接网络回调。
    void consume(QNetworkReply *reply); // 读取响应字节、组帧并交付。

    FrameSink m_sink; // 保存外部提供的完整帧交付动作。
    HttpClient *m_http = nullptr; // 首次启动时在接收线程中创建。
    QNetworkReply *m_reply = nullptr; // 保存当前活动的网络响应。
    RawFrameAssembler m_assembler; // 本 Worker 独占的组帧状态。

    const QSize m_frameSize{640, 480}; // 当前使用固定传感器尺寸。
    quint64 m_session = 0; // 当前连接的编号，用来区分重连前后的结果。
    quint64 m_sequence = 0; // 当前连接内的软件帧序号。
};

#endif // 结束头文件保护。