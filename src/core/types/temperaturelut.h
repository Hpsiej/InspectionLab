#ifndef TEMPERATURELUT_H
#define TEMPERATURELUT_H

#include <QMetaType>
#include <QVector>
#include <QtGlobal>
#include <memory>
#include <utility>

/**
 * @brief 相机 REST 标定接口返回的单个 (16-bit AD -> 摄氏度) 锚点。
 */
struct TemperatureCalibrationPoint
{
    int ad = 0;
    float celsius = 0.0f;
};

/**
 * @brief 单帧热像温度极值统计结果。
 */
struct TemperatureRange
{
    bool valid = false;
    float minCelsius = 0.0f;
    float maxCelsius = 0.0f;
};

/**
 * @brief 只读的 16 位 AD (0..65535) 到摄氏温度查找表。
 */
class TemperatureLut
{
public:
    static constexpr int TableSize = 65536;

    TemperatureLut() = default;
    TemperatureLut(int lutIndex,
                   int pointCount,
                   float minCelsius,
                   float maxCelsius,
                   QVector<float> table)
        : m_lutIndex(lutIndex)
        , m_pointCount(pointCount)
        , m_minCelsius(minCelsius)
        , m_maxCelsius(maxCelsius)
        , m_table(std::move(table))
    {
    }

    bool isValid() const noexcept
    {
        return m_table.size() == TableSize;
    }

    int lutIndex() const noexcept { return m_lutIndex; }
    int pointCount() const noexcept { return m_pointCount; }
    float tableMinCelsius() const noexcept { return m_minCelsius; }
    float tableMaxCelsius() const noexcept { return m_maxCelsius; }

    float toCelsius(quint16 ad) const noexcept
    {
        return isValid() ? m_table.constData()[ad] : 0.0f;
    }

    const float *constData() const noexcept
    {
        return isValid() ? m_table.constData() : nullptr;
    }

private:
    int m_lutIndex = -1;
    int m_pointCount = 0;
    float m_minCelsius = 0.0f;
    float m_maxCelsius = 0.0f;
    QVector<float> m_table;
};

using ConstTemperatureLutPtr = std::shared_ptr<const TemperatureLut>;

Q_DECLARE_METATYPE(TemperatureCalibrationPoint)
Q_DECLARE_METATYPE(QVector<TemperatureCalibrationPoint>)
Q_DECLARE_METATYPE(TemperatureRange)
Q_DECLARE_METATYPE(ConstTemperatureLutPtr)

#endif // TEMPERATURELUT_H
