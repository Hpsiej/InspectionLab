#ifndef RAWFRAMEASSEMBLER_H
#define RAWFRAMEASSEMBLER_H

#include "core/memory/alignedbuffer.h"
#include <QByteArray>
#include <QSize>
#include <QString>
#include <functional>
#include <memory>

/**
 * @brief Parses the vendor 8-byte interleaved + 8-byte header RAW stream directly
 *        into pooled 64-byte aligned buffers, avoiding intermediate full-frame copies.
 */
class RawFrameAssembler
{
public:
    using FrameHandler = std::function<void(ConstFrameBufferPtr)>;

    RawFrameAssembler() = default;

    bool reset(QSize size, std::shared_ptr<FrameBufferPool> pool);
    void clear();

    bool append(const QByteArray &chunk, QString &error, const FrameHandler &onFrame);

private:
    std::shared_ptr<FrameBufferPool> m_pool;
    QByteArray m_pending;
    MutableFrameBufferPtr m_writingBuffer;
    int m_writtenBytes = 0;
    int m_frameBytes = 0;
};

#endif // RAWFRAMEASSEMBLER_H
