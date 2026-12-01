#include "rawstreamclient.h" // 引入接收模块声明。
#include "rawstreamworker.h" // 创建和调用 Worker，需要完整定义。
#include <QMutexLocker> // 自动管理互斥锁。
#include <QMetaObject> // 安排跨线程或排队函数调用。

RawStreamClient::RawStreamClient(QObject *parent)
    : QObject(parent) // 接收模块本身由调用者所在的主线程管理。
{
    qRegisterMetaType<RawFrame>("RawFrame"); // 注册完整帧类型，支持排队信号参数复制。

    m_worker = new RawStreamWorker(
        [this](quint64 session, const RawFrame &frame) { // 定义 Worker 的帧交付动作。
            return acceptFrame(session, frame); // 在 Worker 调用它的线程中执行入队。
        });

    m_worker->moveToThread(&m_thread); // 将 Worker 的线程归属设置为接收线程。

    connect(&m_thread, &QThread::finished,
            m_worker, &QObject::deleteLater); // 线程结束时按 Qt 机制销毁 Worker。

    connect(m_worker, &RawStreamWorker::errorOccurred,
            this, &RawStreamClient::handleError,
            Qt::QueuedConnection); // 将错误处理安排回主线程。

    connect(m_worker, &RawStreamWorker::stopped,
            this, &RawStreamClient::handleStopped,
            Qt::QueuedConnection); // 将停止确认安排回主线程。

    m_thread.setObjectName(QStringLiteral("RawReceiveThread")); // 给线程命名，便于调试。
    m_thread.start(); // 启动接收线程的事件循环，此时尚未连接相机。
}
bool RawStreamClient::start(const QString &ip)
{
    Q_ASSERT(QThread::currentThread() == thread()); // 调试时检查只能从本对象所属线程调用。

    quint64 session = 0; // 保存本次启动对应的连接编号。

    {
        QMutexLocker locker(&m_mutex); // 保护启动状态与队列初始化,加锁，内部处理完成放开

        if (m_running || m_stopping) { // 已在接收或尚未停止完成时，不重复启动。
            return false; // 告诉调用者，本次启动请求没有被接受。
        }

        session = ++m_session; // 为本次连接分配新的编号。
        m_frames.reset(); // 清空旧帧并打开队列。
        m_running = true; // 开始接受属于本次连接的数据。
        m_deliveryPending = false; // 新连接尚未安排取帧任务。
    }

    RawStreamWorker *worker = m_worker; // 保存要在后台执行任务的对象。

    QMetaObject::invokeMethod(
        worker,
        [worker, ip, session]() { // 按值保存地址和连接编号，供稍后执行使用。
            worker->start(ip, session); // 在接收线程中执行网络初始化。
        },
        Qt::QueuedConnection); // 排队执行，不让主线程等待网络连接。

    return true; // 表示启动任务已经安排，实际结果通过帧或错误通知返回。
}
bool RawStreamClient::acceptFrame(quint64 session, const RawFrame &frame)
{
    bool needPost = false; // 记录是否需要新安排一个取帧事件。

    {
        QMutexLocker locker(&m_mutex); // 保护连接检查、入队和通知标记。

        if (session != m_session || !m_running) { // 拒绝旧连接或已经停止接收的数据。
            return false; // Worker 将结束这次接收。
        }

        if (!m_frames.tryPush(frame)) { // 尝试把完整帧放入有界队列。
            m_running = false; // 队列满时立即禁止继续交付。
            m_frames.close(); // 清除本次待交付帧，避免继续使用不完整采集。
            m_deliveryPending = false; // 当前接收不再安排有效取帧任务。
            return false; // Worker 会清理网络并发出交付失败通知。
        }

        if (!m_deliveryPending) { // 当前没有已安排的取帧任务。
            m_deliveryPending = true; // 先标记，防止后续帧重复安排。
            needPost = true; // 离开锁后再向事件循环投递。
        }
    }

    if (needPost) { // 仅在本次负责安排通知时执行。
        scheduleDelivery(session); // 给主线程安排一次取帧事件。
    }

    return true; // 表示这一帧已经成功进入队列。
}

void RawStreamClient::scheduleDelivery(quint64 session)
{
    QMetaObject::invokeMethod(
        this,
        [this, session]() { // 保存此次通知对应的连接编号。
            deliver(session); // 在 RawStreamClient 所属的主线程中取帧。
        },
        Qt::QueuedConnection); // 只投递通知，不在接收线程直接分发图像。
}
void RawStreamClient::deliver(quint64 session)
{
    QQueue<RawFrame> batch; // 保存本次从共享队列取出的数据。

    {
        QMutexLocker locker(&m_mutex); // 检查连接状态，并与取帧操作保持一致。

        if (session != m_session || !m_running) { // 旧通知或已结束连接不能继续分发。
            return; // 不修改新连接的通知标记。
        }

        batch = m_frames.takeBatch(16); // 一次最多取 16 帧，避免长时间占用主线程。
    }

    while (!batch.isEmpty()) { // 依次分发本批完整帧。
        const RawFrame frame = batch.dequeue(); // 取出本批中最早的一帧。
        bool newest = false; // 默认不认为它是当前最新帧。

        {
            QMutexLocker locker(&m_mutex); // 分发前再次检查连接状态。

            if (session != m_session || !m_running) { // 外部可能在前一帧通知中停止了接收。
                return; // 剩余本批数据随局部变量销毁，不继续发送。
            }

            newest = batch.isEmpty() && m_frames.size() == 0; // 检查时，本批和共享队列都没有更新帧。
        }

        emit frameReceived(frame, newest); // 解锁后再通知外部，避免槽函数回调造成死锁。
    }

    bool needPost = false; // 判断是否还有数据需要下一轮处理。

    {
        QMutexLocker locker(&m_mutex); // 检查剩余数据与更新通知标记必须一起完成。

        if (session != m_session || !m_running) { // 分发过程中连接可能已经改变。
            return; // 不干扰新连接。
        }

        if (m_frames.size() > 0) { // 分发期间又收到数据，或原来就超过 16 帧。
            needPost = true; // 保持已有通知标记，继续安排下一批。
        } else {
            m_deliveryPending = false; // 当前已经取空，下一张帧负责重新安排通知。
        }
    }

    if (needPost) { // 共享队列还有未交付数据。
        scheduleDelivery(session); // 排到事件循环后面，让其他界面事件有机会执行。
    }
}
void RawStreamClient::stop()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 要求从本对象所属线程发起停止。

    {
        QMutexLocker locker(&m_mutex); // 统一修改接收状态和队列。

        if (m_stopping) { // 已经有一次停止操作在等待完成。
            return; // 不重复安排。
        }

        m_running = false; // 立即禁止继续接收和分发帧。
        m_stopping = true; // 等待 Worker 完成网络清理。
        m_frames.close(); // 清空尚未交付的帧，并关闭队列。
        m_deliveryPending = false; // 已投递的通知稍后会因状态检查而失效。
    }

    RawStreamWorker *worker = m_worker; // 保存后台对象指针。

    QMetaObject::invokeMethod(
        worker,
        [worker]() { // 停止操作必须在网络对象所属线程执行。
            worker->stop(); // Worker 清理后会发出 stopped。
        },
        Qt::QueuedConnection); // 正常断开采用异步方式，不阻塞主线程。
}
void RawStreamClient::handleError(quint64 session, const QString &message)
{
    {
        QMutexLocker locker(&m_mutex); // 保护状态检查和错误后的清理。

        if (session != m_session || m_stopping) { // 忽略旧连接错误，主动停止期间等待停止确认。
            return; // 不让旧事件覆盖当前状态。
        }

        m_running = false; // 当前连接已经失败。
        m_frames.close(); // 不再分发该连接的剩余数据。
        m_deliveryPending = false; // 清除当前取帧任务标记。
    }

    emit errorOccurred(message); // 解锁后向上层报告错误。
}

void RawStreamClient::handleStopped(quint64 session)
{
    {
        QMutexLocker locker(&m_mutex); // 保护连接编号和停止状态。

        if (session != m_session || !m_stopping) { // 只接受当前正在等待的停止确认。
            return; // 忽略其他通知。
        }

        m_running = false; // 确认当前不再接收数据。
        m_stopping = false; // 停止操作完成，现在允许重新启动。
        m_frames.close(); // 确保队列关闭且没有残留帧。
        m_deliveryPending = false; // 清除本次连接的通知状态。
    }

    emit stopped(); // 解锁后告诉上层，可以恢复连接按钮。
}
RawStreamClient::~RawStreamClient()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 本模块应在创建它的主线程销毁。

    {
        QMutexLocker locker(&m_mutex); // 先使所有正在途中的帧和通知失效。
        ++m_session; // 旧 Worker 交付携带的编号不再匹配。
        m_running = false; // 不再接受数据。
        m_stopping = true; // 销毁过程中不允许重新启动。
        m_frames.close(); // 释放尚未交付的队列数据。
        m_deliveryPending = false; // 清除通知状态。
    }

    if (m_thread.isRunning()) { // 后台线程仍运行时，先完成资源清理。
        RawStreamWorker *worker = m_worker; // 保存后台对象指针。

        QMetaObject::invokeMethod(
            worker,
            [worker]() { // 在接收线程清理网络对象。
                worker->stop(); // 执行已有停止逻辑。
            },
            Qt::BlockingQueuedConnection); // 析构时等待清理完成，不能提前释放共享成员。

        m_thread.quit(); // 请求后台事件循环退出。
        m_thread.wait(); // 等待线程真正结束，再继续销毁成员。
    }
}