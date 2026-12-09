#pragma once

#include "core/memory/alignedbuffer.h"  // ConstFrameBufferPtr

#include <QDateTime>
#include <QMetaType>
#include <QSize>
#include <QtGlobal>
#include <chrono>



inline qint64 steadyClockNs() noexcept
{
    using namespace std::chrono;

    // 起点由时钟实现决定。两次读数相减，得到经过的纳秒数。
    return duration_cast<nanoseconds>(
               steady_clock::now().time_since_epoch()).count();
}

struct RawFrame
{
    ConstFrameBufferPtr buffer;       // 共享持有一块只读像素内存
    QSize size;                       // 图像宽、高，单位为像素
    quint64 streamId = 0;             // 本次连接会话的编号
    quint64 sequence = 0;             // 本次会话内的软件帧序号
    QDateTime receivedAtUtc;          // 主机收到完整帧时的 UTC 时间
    qint64 receivedMonotonicNs = 0;   // 同一事件对应的单调时钟读数

    bool isValid() const noexcept
    {
        if (!buffer || size.width() <= 0 || size.height() <= 0) {
            return false;
        }

        // Gray16 每个像素占 2 字节。先转为 64 位，再做乘法。
        const quint64 expectedBytes =
            quint64(size.width()) * quint64(size.height()) * 2;

        return buffer->size() == expectedBytes;
    }

    const uchar *constBytes() const noexcept
    {
        return buffer ? buffer->data() : nullptr;
    }
};



Q_DECLARE_METATYPE(RawFrame)