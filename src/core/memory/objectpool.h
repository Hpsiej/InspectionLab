#pragma once

#include <cstddef>     // std::size_t
#include <functional>  // std::function
#include <memory>      // std::unique_ptr、std::shared_ptr
#include <stdexcept>   // std::invalid_argument、std::runtime_error
#include <utility>     // std::move
#include <vector>      // std::vector
#include <mutex>
#include <algorithm>  // std::min、std::max

template <typename T>
class ObjectPool
{
public:
    // Factory 是一种函数类型：调用时无需参数，返回一个新建的 T 对象。
    using Factory = std::function<std::unique_ptr<T>()>;
    using Resetter = std::function<void(T &)>;
    struct Stats
    {
        std::size_t freeCount = 0;   // 读取时，空闲区有多少个对象
        std::size_t inUseCount = 0;  // 当前有多少个对象处于借用流程中
        std::size_t peakInUse = 0;   // inUseCount 曾经达到的最大值
        std::size_t hitCount = 0;    // 借用时，从空闲区取到对象的累计次数
        std::size_t missCount = 0;   // 借用时，发现空闲区为空的累计次数
    };

    ObjectPool(std::size_t initialCount,
               std::size_t maxCachedCount,
               Factory factory,
               Resetter resetter = {})
        : m_state(std::make_shared<State>(maxCachedCount))
        , m_factory(std::move(factory))
        , m_resetter(std::move(resetter))
    {
        if (!m_factory) {
            throw std::invalid_argument("ObjectPool requires a factory");
        }

        if (initialCount > maxCachedCount) {
            throw std::invalid_argument("initialCount exceeds maxCachedCount");
        }

        // 给存放指针的 vector 预留位置。
        m_state->freeObjects.reserve(maxCachedCount);

        // 真正创建 initialCount 个对象，并把所有权放进空闲区。
        warmUp(initialCount);
    }

    ObjectPool(const ObjectPool &) = delete;
    ObjectPool &operator=(const ObjectPool &) = delete;

    std::shared_ptr<T> acquire()
    {
        std::unique_ptr<T> object;

        // ① 有空闲对象，就从 vector 末尾取一个。
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);

            if (!m_state->freeObjects.empty()) {
                object = std::move(m_state->freeObjects.back());
                m_state->freeObjects.pop_back();
                ++m_state->hitCount;
            } else {
                ++m_state->missCount;
            }

            ++m_state->inUseCount;
            m_state->peakInUse = std::max(m_state->peakInUse,
                                          m_state->inUseCount);
        }

        // ② 池中没有空闲对象，就用你上一课写好的工厂创建一个。
        try {
            if (!object) {
                object = createOne();
            }

            if (m_resetter) {
                m_resetter(*object);
            }
        } catch (...) {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            --m_state->inUseCount;
            throw;
        }

        // ③ 记住归还位置。即使池先销毁，借出的对象也可以继续使用。
        std::weak_ptr<State> owner = m_state;

        auto returnToPool = [owner](T *ptr) noexcept {
            std::unique_ptr<T> returned(ptr);

            if (auto state = owner.lock()) {
                try {
                    std::lock_guard<std::mutex> lock(state->mutex);

                    --state->inUseCount;  // 最后一个使用者已经放手

                    if (state->freeObjects.size() < state->maxCached) {
                        state->freeObjects.push_back(std::move(returned));
                    }
                } catch (...) {
                    // 归还失败时，returned 在离开函数时释放对象。
                }
            }
        };

        // ④ 把对象交给 shared_ptr，并约定最后一个使用者放手时执行 returnToPool。
        return std::shared_ptr<T>(object.release(), std::move(returnToPool));
    }

    void warmUp(std::size_t targetFreeCount)
    {
        // 目标空闲数最多只能到达池的缓存上限。
        const std::size_t target =
            std::min(targetFreeCount, m_state->maxCached);

        std::size_t needed = 0;

        // 第一步：持锁查看空闲区，算出还差多少个。
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);

            const std::size_t currentFree = m_state->freeObjects.size();
            if (currentFree >= target) {
                return;
            }

            needed = target - currentFree;
        }

        // 第二步：释放锁后再创建对象，先暂存在当前线程的 batch 中。
        std::vector<std::unique_ptr<T>> batch;
        batch.reserve(needed);

        for (std::size_t i = 0; i < needed; ++i) {
            batch.push_back(createOne());
        }

        // 第三步：重新加锁，把新对象交给池。
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);

            for (auto &item : batch) {
                if (m_state->freeObjects.size() >= target) {
                    break;
                }

                m_state->freeObjects.push_back(std::move(item));
            }
        }
    }
    void trimTo(std::size_t keepFreeCount)
    {
        // 临时接管要释放的对象。
        std::vector<std::unique_ptr<T>> excess;

        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            auto &freeObjects = m_state->freeObjects;

            while (freeObjects.size() > keepFreeCount) {
                // 把最后一个对象的所有权转移到 excess。
                excess.push_back(std::move(freeObjects.back()));

                // 此时最后一格的 unique_ptr 已经为空，移除这一格。
                freeObjects.pop_back();
            }
        }  // lock 在这里析构，空闲区已经解锁。

    }  // excess 在这里析构，里面的 unique_ptr 随之释放各自的对象。

    // 本节只在创建对象池的线程中读取。
    std::size_t freeCount() const
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        return m_state->freeObjects.size();
    }
    Stats stats() const
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);

        Stats result;
        result.freeCount  = m_state->freeObjects.size();
        result.inUseCount = m_state->inUseCount;
        result.peakInUse  = m_state->peakInUse;
        result.hitCount   = m_state->hitCount;
        result.missCount  = m_state->missCount;
        return result;
    }

private:
    struct State
    {
        explicit State(std::size_t limit)
            : maxCached(limit)
        {
        }
        std::mutex mutex;
        std::vector<std::unique_ptr<T>> freeObjects;
        const std::size_t maxCached;
        std::size_t inUseCount = 0;
        std::size_t peakInUse = 0;
        std::size_t hitCount = 0;
        std::size_t missCount = 0;


    };

    std::unique_ptr<T> createOne() const
    {
        auto object = m_factory();

        if (!object) {
            throw std::runtime_error("ObjectPool factory returned null");
        }

        return object;
    }

    std::shared_ptr<State> m_state;
    Factory m_factory;//创建，如何创建
    Resetter m_resetter;//重置，每次借出时如何操作
};