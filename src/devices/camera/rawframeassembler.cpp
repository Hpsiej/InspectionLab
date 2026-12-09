#include "devices/camera/rawframeassembler.h"
#include "devices/camera/cameraconfig.h"
#include <QtEndian>
#include <cstring>

bool RawFrameAssembler::reset(QSize size, std::shared_ptr<FrameBufferPool> pool)
{
    clear();
    m_frameBytes = 0;
    m_pool = std::move(pool);

    if (!m_pool || size.width() <= 0 || size.height() <= 0) {
        return false;
    }

    const qint64 bytes = qint64(size.width()) * size.height() * 2;
    if (bytes <= 0 || bytes > CameraConfig::MaxFrameBytes) {
        return false;
    }

    auto probe = m_pool->acquire();
    if (!probe || probe->capacity() < static_cast<std::size_t>(bytes)) {
        return false;
    }

    m_frameBytes = static_cast<int>(bytes);
    return true;
}

void RawFrameAssembler::clear()
{
    m_pending.clear();
    m_writingBuffer.reset();
    m_writtenBytes = 0;
}

bool RawFrameAssembler::append(const QByteArray &chunk, QString &error, const FrameHandler &onFrame)
{
    error.clear();
    if (!onFrame) {
        error = QStringLiteral("未设置完整帧处理函数");
        return false;
    }
    if (m_frameBytes == 0 || !m_pool) {
        error = QStringLiteral("组帧器未初始化有效图像尺寸或内存池");
        return false;
    }
    if (chunk.size() > CameraConfig::MaxPendingBytes - m_pending.size()) {
        error = QStringLiteral("RAW 网络缓存超出上限");
        clear();
        return false;
    }

    m_pending.append(chunk);
    int cursor = 0;

    while (m_pending.size() - cursor >= 8) {
        const char *header = m_pending.constData() + cursor;
        if (header[0] != '$') {
            error = QStringLiteral("RAW 包头标记错误");
            clear();
            return false;
        }

        const quint32 bodyBytes = qFromBigEndian<quint32>(header + 4);
        if (bodyBytes < 8 || bodyBytes > CameraConfig::MaxBodyBytes) {
            error = QStringLiteral("RAW 包体长度无效");
            clear();
            return false;
        }

        const int packetBytes = 8 + static_cast<int>(bodyBytes);
        if (m_pending.size() - cursor < packetBytes) {
            break;
        }

        const char *pixelSrc = header + 16;
        int remaining = static_cast<int>(bodyBytes) - 8;
        int srcOffset = 0;

        while (remaining > 0) {
            if (!m_writingBuffer) {
                m_writingBuffer = m_pool->acquire();
                m_writtenBytes = 0;
                if (!m_writingBuffer
                    || m_writingBuffer->capacity() < static_cast<std::size_t>(m_frameBytes)) {
                    error = QStringLiteral("RAW 内存池缓冲区容量不足");
                    clear();
                    return false;
                }
            }

            const int spaceLeft = m_frameBytes - m_writtenBytes;
            const int toCopy = qMin(remaining, spaceLeft);
            std::memcpy(m_writingBuffer->writableData() + m_writtenBytes,
                        pixelSrc + srcOffset,
                        static_cast<std::size_t>(toCopy));

            m_writtenBytes += toCopy;
            srcOffset += toCopy;
            remaining -= toCopy;

            if (m_writtenBytes == m_frameBytes) {
                m_writingBuffer->setSize(static_cast<std::size_t>(m_frameBytes));
                ConstFrameBufferPtr completed = std::move(m_writingBuffer);
                m_writtenBytes = 0;
                onFrame(completed);
            }
        }

        cursor += packetBytes;
    }

    if (cursor > 0) {
        m_pending.remove(0, cursor);
    }
    return true;
}
