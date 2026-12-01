#include "rawframeassembler.h"

RawFrameAssembler::RawFrameAssembler() {}



bool RawFrameAssembler::reset(QSize size)
{
    // ① 清空三个 QByteArray。提示：每个对象都有 clear()。
    m_pending.clear();
    m_pixels.clear();

    // ② 把 m_frameBytes 设为 0：即使下面检查失败，也不再沿用旧尺寸。
    m_frameBytes = 0;

    if (size.width() <= 0 || size.height() <= 0) { // 宽、高必须是正数。
        return false;
    }

    const qint64 bytes = qint64(size.width()) * size.height() * 2; // 每像素 2 字节，先用 64 位计算。
    constexpr qint64 maxFrameBytes = 32LL * 1024 * 1024;          // 本程序设置的保护上限，不是厂家参数。

    if (bytes > maxFrameBytes) { // 拒绝异常尺寸，不让后续代码按错误长度积累数据。
        return false;
    }

    // ③ 将通过检查的 bytes 存入 m_frameBytes。提示：用 static_cast<int>(bytes)。
    m_frameBytes = static_cast<int>(bytes); // 已检查范围，明确转换为 int。


    // ④ 返回成功。
    return true;




}

bool RawFrameAssembler::append(
    const QByteArray &chunk,      // 本次到达的网络数据。
    QString &error,              // 向调用者返回错误说明。
    const FrameHandler &onFrame) // 调用者提供的完整帧处理动作。
{
     error.clear(); // 不把上一次的错误带进来。
    if (!onFrame) { // 检查调用者是否提供了有效的处理动作。
        error = QStringLiteral("未设置完整帧处理函数"); // 给出明确的错误原因。
        return false; // 没有接收方，就不继续解析本次数据。
    }
    if (m_frameBytes == 0) { // reset() 还没有成功，组帧器不知道一张图有多大。
        error = QStringLiteral("请先设置有效的图像尺寸");
        return false;
    }
    constexpr int maxPendingBytes = 32 * 1024 * 1024; // 网络缓存最多允许 32 MiB。

    if (chunk.size() > maxPendingBytes - m_pending.size()) { // 检查追加后是否超过上限。
        error = QStringLiteral("RAW 网络缓存超出上限");
        return false; // CameraStream 会停止连接，并清空组帧器。
    }

    m_pending.append(chunk); // 新字节只追加一次；不要把这行放进循环。
    int cursor = 0;          // 已经处理了多少字节，也是下一个包的起始位置。

    while (m_pending.size() - cursor >= 8) { // 剩余数据至少放得下外层头，才允许读取包长。
        const char *header = m_pending.constData() + cursor; // 指向当前包，不一定是缓存的第 0 字节。

        if (header[0] != '$') { // 检查的是当前包的起始标记。
            error = QStringLiteral("RAW 包头标记错误");
            return false; // 协议失去同步；调用者应停止接收，下次连接重新 reset。
        }

        const quint32 bodyBytes = qFromBigEndian<quint32>(header + 4); // 当前包偏移 4～7 是大端包体长度。
        constexpr quint32 maxBodyBytes = 16u * 1024u * 1024u;         // 本程序接受的单包上限。

        if (bodyBytes < 8 || bodyBytes > maxBodyBytes) { // 包体里至少要放得下 8 字节内部头。
            error = QStringLiteral("RAW 包体长度无效");
            return false;
        }

        const int packetBytes = 8 + static_cast<int>(bodyBytes); // 整包 = 外层头 + 包体。

        if (m_pending.size() - cursor < packetBytes) { // 包头合法，但是包体还没到齐。
            break; // 保留这个半包；先去循环外清理已经处理完的那些包。
        }

        const int pixelBytes = static_cast<int>(bodyBytes) - 8; // 从包体长度中扣掉内部头。
        m_pixels.append(header + 16, pixelBytes);               // 跳过两层头，只把像素复制到帧缓存。
        cursor += packetBytes;                                  // 整包已经消费，游标指向下一个包。

        while (m_pixels.size() >= m_frameBytes) { // 缓存里有完整帧，就继续逐帧取出。

            const QByteArray frame =
                m_pixels.left(m_frameBytes); // 取出最前面的一张完整帧。

            m_pixels.remove(
                0, m_frameBytes); // 从像素缓存中移除这一帧，后面的完整帧或残帧继续保留。

            onFrame(frame); // 立即调用外部提供的处理动作，把这一帧交出去。
        }
    }

    m_pending.remove(0, cursor); // 一次性移除已处理的包；没收完的尾部原样保留。
    return true;                 // 数据合法。注意：合法不等于已经得到一张图。







}

