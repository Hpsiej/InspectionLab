#pragma once

#include <cstddef>  // std::size_t：表示容量等大小
#include <cstdint>  // std::uint8_t：表示一个字节
#include <new>      // 对齐分配、对齐释放相关声明
#include <stdexcept>
#include "core/memory/objectpool.h"  // 文件末尾会用到 ObjectPool<T>
#include <memory>                   // shared_ptr、make_shared、make_unique

class AlignedByteBuffer
{
public:
    // 所有实例共用的编译期常量：首地址按 64 字节对齐。
    static constexpr std::size_t Alignment = 64;

    // capacityBytes：调用者希望申请多少字节。
    explicit AlignedByteBuffer(std::size_t capacityBytes, bool prefaultPages = true)
        : m_capacity(capacityBytes)
    {
        if (m_capacity == 0) {
            return;  // m_data 在成员声明处已初始化为 nullptr
        }

        void *memory = ::operator new[](m_capacity, std::align_val_t{Alignment});
        m_data = static_cast<std::uint8_t *>(memory);

        if (prefaultPages) {
            volatile std::uint8_t *touch = m_data;
            for (std::size_t offset = 0; offset < m_capacity; offset += 4096) {
                touch[offset] = 0;
            }
            touch[m_capacity - 1] = 0;
        }
    }

    ~AlignedByteBuffer()
    {
        if (m_data != nullptr) {
            // 用与申请时匹配的对齐释放函数释放内存。
            ::operator delete[](m_data, std::align_val_t{Alignment});
        }
    }

    // 禁止复制，避免两个对象共同拥有同一块裸指针内存。
    AlignedByteBuffer(const AlignedByteBuffer &) = delete;
    AlignedByteBuffer &operator=(const AlignedByteBuffer &) = delete;

    // 返回这块内存的容量，单位是字节。
    std::size_t capacity() const noexcept
    {
        return m_capacity;
    }

    // 提供只读访问入口。
    const std::uint8_t *data() const noexcept
    {
        return m_data;
    }

    // 提供可写访问入口。
    std::uint8_t *writableData() noexcept
    {
        return m_data;
    }
    std::size_t size() const noexcept
    {
        return m_size;
    }

    void setSize(std::size_t bytes)
    {
        if (bytes > m_capacity) {  // 恰好写满是合法的，所以用 >
            throw std::out_of_range("buffer size exceeds capacity");
        }
        m_size = bytes;            // 检查通过后才更新，出错时保留原长度
    }

    void reset() noexcept
    {
        m_size = 0;                // 下次从头写，底层内存继续复用
    }

private:
    const std::size_t m_capacity;    // 创建时确定，此后不变。
    std::uint8_t *m_data = nullptr;  // 指向像素内存的首地址。
    std::size_t m_size = 0;  // 当前帧已经写好的字节数
};



using FrameBufferPool = ObjectPool<AlignedByteBuffer>;
using MutableFrameBufferPtr = std::shared_ptr<AlignedByteBuffer>;
using ConstFrameBufferPtr = std::shared_ptr<const AlignedByteBuffer>;

inline std::shared_ptr<FrameBufferPool> makeFrameBufferPool(
    std::size_t frameBytes,
    std::size_t initialCount = 8,
    std::size_t maxCachedCount = 240)
{
    // 池需要新对象时，创建一块能容纳整帧的缓冲。
    auto createBuffer = [frameBytes] {
        return std::make_unique<AlignedByteBuffer>(frameBytes, true);
    };

    // 不论取到新块还是复用块，交给写入者前都把有效长度归零。
    auto resetBuffer = [](AlignedByteBuffer &buffer) noexcept {
        buffer.reset();
    };

    return std::make_shared<FrameBufferPool>(
        initialCount, maxCachedCount, createBuffer, resetBuffer);
}