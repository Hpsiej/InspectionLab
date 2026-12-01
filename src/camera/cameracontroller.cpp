#include "cameracontroller.h" // 引入相机控制类声明。
#include "rawstreamclient.h" // 使用 RAW 接收模块。
#include "processing/temperatureframeprocessor.h" // 使用图像处理模块。
#include <QThread> // 使用当前线程检查，不在这里创建线程。

CameraController::CameraController(QObject *parent)
    : QObject(parent) // 相机控制对象留在主线程。
    , m_stream(new RawStreamClient(this)) // 创建接收模块及其内部线程。
    , m_processor(new TemperatureFrameProcessor(this)) // 创建处理模块及其内部线程。
{
    connect(m_stream, &RawStreamClient::frameReceived,
            this, [this](const RawFrame &frame, bool /*newest*/) { // 在主线程接收完整帧。
                if (m_state != State::Connecting
                    && m_state != State::Streaming) { // 断开期间不再分发数据。
                    return; // 忽略不需要的帧。
                }

                emit rawFrameReady(frame); // 每张完整 RAW 都提供给后续业务。

                if (m_state == State::Connecting
                    || m_state == State::Streaming) { // 外部 RAW 槽可能触发了停止，需要再次检查。
                    m_processor->submit(frame); // 提交预览，处理器内部只保留最新待处理帧。
                }
            });

    connect(m_processor, &TemperatureFrameProcessor::imageReady,
            this, [this](const QImage &image) { // 在主线程接收转换完成的图像。
                if (m_state == State::Connecting) { // 第一张有效图像到达。
                    setState(State::Streaming, tr("正在接收视频")); // 此时才确认进入显示状态。
                }

                if (m_state == State::Streaming) { // 停止过程中不再向窗口发布图像。
                    emit imageReady(image); // 转发图像，窗口只负责显示。
                }
            });

    connect(m_stream, &RawStreamClient::errorOccurred,
            this, &CameraController::handleError); // 接收错误进入统一处理流程。

    connect(m_processor, &TemperatureFrameProcessor::errorOccurred,
            this, &CameraController::handleError); // 图像转换错误也进入统一处理流程。

    connect(m_stream, &RawStreamClient::stopped,
            this, [this]() { // 收到接收模块的停止确认。
                if (m_state != State::Disconnecting) { // 只接受当前正在等待的停止通知。
                    return; // 忽略不符合当前状态的通知。
                }

                setState(State::Disconnected, m_stopMessage); // 停止完成后才允许重新连接。
            });
}
CameraController::State CameraController::state() const
{
    return m_state; // 返回当前相机状态，调用者应位于主线程。
}

void CameraController::setState(State state, const QString &message)
{
    m_state = state; // 先更新内部状态。
    emit stateChanged(m_state, message); // 再通知外部，槽函数查询时能得到新状态。
}

void CameraController::connectCamera(const QString &ip)
{
    Q_ASSERT(QThread::currentThread() == thread()); // 要求从相机对象所属的主线程调用。

    if (m_state != State::Disconnected) { // 正在连接、显示或停止时，不重复启动。
        return; // 当前状态不允许开始另一条连接。
    }

    m_processor->clear(); // 清除旧预览帧，并使旧转换结果失效。
    m_stopMessage.clear(); // 不沿用上一次停止原因。

    if (!m_stream->start(ip.trimmed())) { // 请求接收模块启动，返回值表示任务是否被接受。
        const QString message = tr("接收模块尚未准备好，请稍后重试"); // 保存启动失败说明。
        setState(State::Disconnected, message); // 保持未连接状态。
        emit errorOccurred(message); // 同时提供错误通知。
        return; // 不进入连接中状态。
    }

    setState(State::Connecting, tr("正在连接，等待第一张图像")); // 启动被接受，等待异步结果。
}
void CameraController::disconnectCamera()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 要求从主线程调用。

    if (m_state == State::Disconnected
        || m_state == State::Disconnecting) { // 未连接或已经停止中，不重复操作。
        return; // 直接结束。
    }

    beginStop(tr("已断开相机")); // 主动断开完成后显示这条说明。
}

void CameraController::beginStop(const QString &message)
{
    m_stopMessage = message; // 保存停止完成后应该显示的原因。
    m_processor->clear(); // 丢弃待处理预览，并禁止旧结果重新显示。
    setState(State::Disconnecting, tr("正在停止接收")); // 先禁止新帧继续进入处理器。
    m_stream->stop(); // 异步安排网络清理，等待 stopped 通知。
}

void CameraController::handleError(const QString &message)
{
    if (m_state != State::Connecting
        && m_state != State::Streaming) { // 只处理活动连接中的错误。
        return; // 停止过程中不重复发起停止。
    }

    beginStop(message); // 错误也要走完整停止流程，最终保留具体错误原因。
    emit errorOccurred(message); // 立即向外报告错误。
}
CameraController::~CameraController()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 相机对象在主线程销毁。

    m_state = State::Disconnecting; // 退出期间不再允许业务分发。
    m_processor->clear(); // 先使旧预览结果失效。

    QObject::disconnect(m_stream, nullptr, this, nullptr); // 关闭时不再接收模块的业务通知。
    QObject::disconnect(m_processor, nullptr, this, nullptr); // 关闭时不再向窗口转发处理结果。

    delete m_stream; // 先结束数据来源，内部会清理网络并等待接收线程。
    delete m_processor; // 再结束图像处理，等待正在执行的转换完成。
}