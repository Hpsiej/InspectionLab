#include "temperatureframeprocessor.h" // 引入本模块声明。
#include <QMetaObject> // 提供排队函数调用。
#include <QtEndian> // 按小端字节序读取原始像素。

class TemperatureFrameWorker : public QObject // 仅负责后台像素转换。
{
public:
    TemperatureFrameWorker() : QObject(nullptr) {} // 不设置父对象，随后移动到处理线程。

    QImage render(const RawFrame &frame) const; // 根据输入帧生成独立的灰度图像。
};
QImage TemperatureFrameWorker::render(const RawFrame &frame) const
{
    const int width = frame.size.width(); // 获取原始图像宽度。
    const int height = frame.size.height(); // 获取原始图像高度。

    if (width <= 0 || height <= 0) { // 拒绝无效尺寸。
        return QImage(); // 返回空图像表示转换失败。
    }

    const qint64 expectedBytes = qint64(width) * height * 2; // 每个 RAW 像素占两个字节。

    if (expectedBytes > 32LL * 1024 * 1024
        || frame.pixels.size() != expectedBytes) { // 限制异常大小，并检查是否正好一帧。
        return QImage(); // 长度不符合预期时不访问像素。
    }

    int minimum = 65535; // 初始化为 16 位无符号数最大值，方便寻找实际最小值。
    int maximum = 0; // 初始化最大值。

    for (int offset = 0; offset < frame.pixels.size(); offset += 2) { // 每次读取一个两字节像素。
        const int value = qFromLittleEndian<quint16>(
            frame.pixels.constData() + offset); // 按小端格式解析原始数值。

        minimum = qMin(minimum, value); // 更新当前帧最小值。
        maximum = qMax(maximum, value); // 更新当前帧最大值。
    }

    QImage image(width, height, QImage::Format_Grayscale8); // 分配一张每像素一字节的灰度图。

    if (image.isNull()) { // 检查图像内存是否成功分配。
        return QImage(); // 失败时不能继续写入。
    }

    image.fill(0); // 初始化像素及可能存在的行尾填充。
    const int range = qMax(1, maximum - minimum); // 防止整张图数值相同时除以零。

    for (int row = 0; row < height; ++row) { // 逐行生成显示图像。
        uchar *output = image.scanLine(row); // 获取输出图像当前行的可写地址。

        const char *input =
            frame.pixels.constData() + row * width * 2; // 定位 RAW 数据的当前行。

        for (int column = 0; column < width; ++column) { // 遍历当前行的每个像素。
            const int value = qFromLittleEndian<quint16>(
                input + column * 2); // 读取当前像素的 16 位原始数值。

            const int gray =
                (value - minimum) * 255 / range; // 将当前帧数值范围映射到 0～255。

            output[column] = static_cast<uchar>(gray); // 写入一个 8 位灰度值。
        }
    }

    return image; // 返回自己管理像素内存的图像。
}
TemperatureFrameProcessor::TemperatureFrameProcessor(QObject *parent)
    : QObject(parent) // 对外管理对象留在创建它的主线程。
    , m_worker(new TemperatureFrameWorker) // 创建尚未设置父对象的后台计算对象。
{
    m_worker->moveToThread(&m_thread); // 将计算对象移入处理线程。

    connect(&m_thread, &QThread::finished,
            m_worker, &QObject::deleteLater); // 线程结束时清理后台对象。

    m_thread.setObjectName(QStringLiteral("PreviewProcessingThread")); // 设置便于调试的线程名称。
    m_thread.start(); // 启动事件循环，等待图像处理任务。
}

void TemperatureFrameProcessor::submit(const RawFrame &frame)
{
    Q_ASSERT(QThread::currentThread() == thread()); // 要求在本对象所属的主线程提交。

    m_pendingFrame = frame; // 用新帧替换尚未开始处理的旧预览帧。
    m_hasPending = true; // 标记当前有待处理数据。

    dispatchPending(); // 空闲时立即安排，忙时保留最新帧等待。
}
void TemperatureFrameProcessor::dispatchPending()
{
    if (m_busy || !m_hasPending) { // 已有任务在途，或没有待处理帧时不安排。
        return; // 避免给后台事件队列不断追加图像任务。
    }

    const RawFrame frame = m_pendingFrame; // 为本次任务保存一份输入数据。
    const quint64 epoch = m_epoch; // 保存本次任务所属的预览代次。

    m_pendingFrame = RawFrame(); // 释放待处理位置对这张帧的持有。
    m_hasPending = false; // 当前待处理位置已经取空。
    m_busy = true; // 在提交前就标记忙，防止重复安排。

    TemperatureFrameWorker *worker = m_worker; // 保存执行计算的对象。

    const bool queued = QMetaObject::invokeMethod(
        worker,
        [this, worker, frame, epoch]() { // 按值保存输入帧和代次，供后台稍后使用。
            const QImage image = worker->render(frame); // 在处理线程执行像素转换。

            QMetaObject::invokeMethod(
                this,
                [this, image, epoch]() { // 按值保存输出图像，等待主线程处理结果。
                    finish(epoch, image); // 返回主线程后更新状态并通知外部。
                },
                Qt::QueuedConnection); // 后台不直接修改处理器的主线程状态。
        },
        Qt::QueuedConnection); // 将计算安排到 Worker 所属线程。

    if (!queued) { // 如果任务没有成功投递，不能一直保持忙状态。
        m_busy = false; // 恢复空闲。
        emit errorOccurred(tr("无法提交图像处理任务")); // 向外报告调度失败。
    }
}
void TemperatureFrameProcessor::finish(quint64 epoch, const QImage &image)
{
    Q_ASSERT(QThread::currentThread() == thread()); // 确认结果处理发生在主线程。
    m_busy = false; // 本次后台任务及结果交接已经完成。

    if (epoch == m_epoch) { // 只有仍属于当前预览代次的结果才能向外发布。
        if (image.isNull()) { // 空图像说明输入检查或内存分配失败。
            emit errorOccurred(tr("RAW 图像转换失败：尺寸、长度或图像分配异常")); // 报告错误。
        } else {
            emit imageReady(image); // 将有效图像交给相机控制类。
        }
    }

    dispatchPending(); // 如果期间来了新帧，继续处理当前最新的一张。
}
void TemperatureFrameProcessor::clear()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 清理请求也由主线程调用。

    ++m_epoch; // 更换预览代次，使之前已提交任务的结果失效。
    m_pendingFrame = RawFrame(); // 丢弃尚未开始计算的待处理帧。
    m_hasPending = false; // 清除待处理标记。

    // 不把 m_busy 设为 false，因为后台旧任务可能仍在计算。
}
TemperatureFrameProcessor::~TemperatureFrameProcessor()
{
    Q_ASSERT(QThread::currentThread() == thread()); // 要求在创建它的主线程中销毁。

    clear(); // 清除待处理数据，并使旧结果失效。
    m_thread.quit(); // 请求处理线程的事件循环退出。
    m_thread.wait(); // 等正在执行的计算返回并让线程结束，再销毁成员。
}