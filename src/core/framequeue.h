#ifndef FRAMEQUEUE_H // 防止本头文件被重复展开。
#define FRAMEQUEUE_H // 定义头文件保护标记。

#include <QMutex> // 提供保护共享队列的互斥锁。
#include <QMutexLocker> // 自动加锁，并在离开作用域时自动解锁。
#include <QQueue> // 提供先进先出的队列容器。


template<class T, int Capacity> // T 表示元素类型，Capacity 表示最大元素数量。
class BoundedFrameQueue // 定义一个有容量限制的线程安全队列。
{
    static_assert(Capacity > 0, "Queue capacity must be positive"); // 编译时检查容量必须为正。

public:
    bool tryPush(T item) // 尝试放入一个元素，通过值参数接收数据。
    {
        QMutexLocker locker(&m_mutex); // 访问共享状态前先取得互斥锁。

        if (m_closed || m_queue.size() >= Capacity) { // 已关闭或已满时不允许继续放入。
            return false; // 返回失败，由调用者决定如何报告和停止接收。
        }

        m_queue.enqueue(item); // 复制帧对象；其中的 QByteArray 通常先共享像素存储。
        return true; // 告诉调用者已经成功放入。
    }

    QQueue<T> takeBatch(int maximum = 16) // 一次最多取出指定数量，默认取 16 个。
    {
        QQueue<T> batch; // 创建当前调用独占的结果队列。
        QMutexLocker locker(&m_mutex); // 保护下面对共享队列的读取和移除。

        while (!m_queue.isEmpty() && batch.size() < maximum) { // 有数据且未达到本批上限时继续。
            batch.enqueue(m_queue.dequeue()); // 从共享队头取出一个元素，追加到本批结果。
        }

        return batch; // 返回本批数据，离开函数时自动解锁。
    }

    void reset() // 为一条新的接收会话准备队列。
    {
        QMutexLocker locker(&m_mutex); // 清空和修改状态也必须使用同一把锁。
        m_queue.clear(); // 丢弃上一条连接留下的待处理数据。
        m_closed = false; // 打开队列，允许生产者放入数据。
    }

    void close() // 停止接收或发生错误时关闭队列。
    {
        QMutexLocker locker(&m_mutex); // 保护队列和关闭状态。
        m_closed = true; // 拒绝后续放入操作。
        m_queue.clear(); // 丢弃本次连接尚未交出去的数据。
    }

    int size() const // 查询当前等待交接的元素数量。
    {
        QMutexLocker locker(&m_mutex); // 查询同样需要加锁，防止与修改同时发生。
        return m_queue.size(); // 返回这一时刻的队列长度。
    }

private:
    mutable QMutex m_mutex; // mutable 允许 const 查询函数执行必要的加锁操作。
    QQueue<T> m_queue; // 保存实际排队的元素，最早放入的最先取出。
    bool m_closed = true; // 初始关闭，正式开始接收前由 reset 打开。
};

#endif // 结束头文件保护。