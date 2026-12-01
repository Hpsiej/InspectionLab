#include "rawstreamworker.h" // 引入本类声明。
#include "network/httpclient.h" // 使用已有 HTTP 请求类。
#include "cameraendpoints.h" // 使用 RAW 接口的端口和路径。
#include <QHostAddress> // 验证 IPv4 地址。
#include <QNetworkReply> // 读取响应、取消请求和获取错误。
#include <QNetworkRequest> // 获取 HTTP 状态码。
#include <QUrl> // 构造请求地址。

RawStreamWorker::RawStreamWorker(FrameSink sink, QObject *parent)
    : QObject(parent) // 初始化 QObject 基类。
    , m_sink(sink) // 保存调用者提供的帧交付动作。
{
    // 此处不创建网络对象，等进入接收线程执行 start 后再创建。
}

RawStreamWorker::~RawStreamWorker()
{
    clearConnection(); // 销毁前清理，不在析构中发送停止通知。
}

void RawStreamWorker::clearConnection()
{
    if (m_reply != nullptr) { // 存在活动请求时才需要取消。
        disconnect(m_reply, nullptr, this, nullptr); // 先断开响应发给本 Worker 的回调。
        m_reply->abort(); // 中止当前网络请求。
        m_reply->deleteLater(); // 安排响应对象在合适时机销毁。
        m_reply = nullptr; // 不再保存这个响应对象。
    }

    m_assembler.reset(QSize()); // 清除残包和残帧，并恢复未配置状态。
}

void RawStreamWorker::stop()
{
    clearConnection(); // 清理当前接收资源。
    emit stopped(m_session); // 告诉外部，这次连接已经停止。
}

void RawStreamWorker::fail(const QString &message)
{
    clearConnection(); // 错误后先结束当前连接。
    emit errorOccurred(m_session, message); // 再报告连接编号和错误原因。
}

void RawStreamWorker::start(const QString &ip, quint64 session)
{
    clearConnection(); // 先清理可能存在的旧请求。
    m_session = session; // 保存本次连接的编号。
    m_sequence = 0; // 新连接重新计数。

    if (!m_sink) { // 检查是否设置了完整帧的接收方。
        fail(tr("未设置 RAW 帧交付函数")); // 没有接收方就不能开始工作。
        return; // 结束本次启动。
    }

    const QHostAddress address(ip); // 解析用户提供的地址。

    if (address.protocol() != QAbstractSocket::IPv4Protocol
        || address.toString() != ip) { // 要求标准 IPv4 地址。
        fail(tr("请输入有效的 IPv4 地址")); // 报告地址错误。
        return; // 不创建网络请求。
    }

    if (!m_assembler.reset(m_frameSize)) { // 按固定尺寸初始化组帧器。
        fail(tr("RAW 图像尺寸配置无效")); // 报告组帧初始化失败。
        return; // 不继续启动。
    }

    if (m_http == nullptr) { // 首次启动才创建网络客户端。
        m_http = new HttpClient(this); // 在执行 start 的接收线程中创建网络对象。
    }

    openRaw(ip); // 打开持续 RAW 请求。
}

void RawStreamWorker::openRaw(const QString &ip)
{
    QUrl url; // 创建请求地址。
    url.setScheme(QStringLiteral("http")); // 使用 HTTP。
    url.setHost(ip); // 设置相机 IP。
    url.setPort(CameraEndpoints::RawVideo.port); // 设置 RAW 服务端口。
    url.setPath(QString::fromLatin1(
        CameraEndpoints::RawVideo.path)); // 设置 RAW 接口路径。

    QNetworkReply *reply = m_http->get(url); // 异步发出请求，不等待整条流结束。
    m_reply = reply; // 保存当前活动响应。
    reply->setReadBufferSize(1024 * 1024); // 给响应对象设置读取缓冲上限。

    connect(reply, &QNetworkReply::readyRead,
            this, [this, reply]() { // 有网络字节可以读取时执行。
                if (reply != m_reply) { // 忽略已经不属于当前连接的响应。
                    return; // 不处理旧请求。
                }

                consume(reply); // 读取并解析本次到达的数据。
            });

    connect(reply, &QNetworkReply::finished,
            this, [this, reply]() { // 整条请求结束时执行，不是每帧执行。
                if (reply != m_reply) { // 忽略已经失效的请求。
                    return; // 不再读取旧响应。
                }

                const int status = reply->attribute(
                                            QNetworkRequest::HttpStatusCodeAttribute).toInt(); // 读取 HTTP 状态码。

                const QString message =
                    reply->error() == QNetworkReply::NoError
                        ? tr("相机结束了 RAW 数据流，HTTP %1").arg(status) // 服务器正常结束持续流。
                        : tr("RAW 接收失败：%1，HTTP %2")
                              .arg(reply->errorString()).arg(status); // 保存网络错误说明。

                fail(message); // 持续流结束后统一清理并通知外部。
            });
}

void RawStreamWorker::consume(QNetworkReply *reply)
{
    const int status = reply->attribute(
                                QNetworkRequest::HttpStatusCodeAttribute).toInt(); // 读取 HTTP 响应状态。

    if (status != 200) { // 错误页面不能作为 RAW 数据解析。
        fail(tr("RAW 接口返回 HTTP %1").arg(status)); // 停止错误响应。
        return; // 不继续读取像素。
    }

    const QByteArray chunk = reply->readAll(); // 取出当前已经到达的网络字节。
    QString error; // 保存组帧器返回的错误说明。
    bool accepted = true; // 记录本次解析得到的帧是否都被接收方接受。

    const auto deliverFrame =
        [this, &accepted](const QByteArray &pixels) { // 每组出完整帧时执行。
            if (!accepted) { // 本批次已经交付失败时，不再继续交付后面的帧。
                return; // 等 append 返回后统一终止连接。
            }

            RawFrame frame; // 创建描述这一张完整帧的数据对象。
            frame.pixels = pixels; // 保存完整像素数据，QByteArray 支持隐式共享。
            frame.size = m_frameSize; // 保存传感器尺寸。
            frame.receivedAt = QDateTime::currentDateTimeUtc(); // 记录本机组出完整帧的时间。
            frame.sequence = ++m_sequence; // 为这一帧分配当前连接内的递增序号。

            accepted = m_sink(m_session, frame); // 同步交给外部接收动作，记录是否成功。
        };

    const bool parsed =
        m_assembler.append(chunk, error, deliverFrame); // 解析本次数据，可能产生零帧或多帧。

    if (!parsed) { // 发现包头、包长或缓存等解析错误。
        fail(tr("RAW 数据解析失败：%1").arg(error)); // 清理并报告具体原因。
        return; // 不再继续处理当前连接。
    }

    if (!accepted) { // 接收方拒绝了某帧，例如队列满或连接已失效。
        fail(tr("RAW 帧交付失败，已停止本次接收")); // 明确失败，不假装帧数据完整。
    }
}