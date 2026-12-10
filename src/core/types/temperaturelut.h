#ifndef TEMPERATURELUT_H
#define TEMPERATURELUT_H

#include <QMetaType>
#include <QVector>
#include <QtGlobal>
#include <memory>
#include <utility>

/**
 * @brief 相机底层黑体-目标辐射反演物理模型类型（对应官方 SDK RadiationType）。
 */
enum class RadiationModel
{
    StefanBoltzmann = 0, // SB: 四次方全辐射模型
    SakumaHattori = 1    // SH: Sakuma-Hattori 普朗克窄带积分模型
};

/**
 * @brief 相机全局测温补偿参数（对应 REST GET /isp/instrument/jconfig 与 /admin/info）。
 */
struct RadiometricParams
{
    bool applyCompensation = false;
    RadiationModel model = RadiationModel::StefanBoltzmann;
    double emissivity = 1.0;            // emissivity: 被测物发射率 (0, 1]
    double reflectedTempC = 20.0;       // reflect-t: 反射温度 (°C)
    double ambientTempC = 20.0;         // ambient-t: 大气/环境温度 (°C)
    double distanceMeters = 1.0;        // distance: 被测物距离 (m)
    double relativeHumidity = 0.5;      // rh: 相对湿度 [0, 1]
    double lensTransmissivity = 1.0;    // lens-transmissivity: 外部光学窗口透射率 (0, 1]
    double lensTempC = 20.0;            // lens-t: 外部光学窗口温度 (°C)
    double offsetCelsius = 0.0;         // offset: 系统误差温度偏移 (°C)
};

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
                   RadiometricParams params,
                   QVector<float> table)
        : m_lutIndex(lutIndex)
        , m_pointCount(pointCount)
        , m_minCelsius(minCelsius)
        , m_maxCelsius(maxCelsius)
        , m_params(params)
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
    const RadiometricParams &radiometricParams() const noexcept { return m_params; }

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
    RadiometricParams m_params;
    QVector<float> m_table;
};

using ConstTemperatureLutPtr = std::shared_ptr<const TemperatureLut>;

Q_DECLARE_METATYPE(RadiationModel)
Q_DECLARE_METATYPE(RadiometricParams)
Q_DECLARE_METATYPE(TemperatureCalibrationPoint)
Q_DECLARE_METATYPE(QVector<TemperatureCalibrationPoint>)
Q_DECLARE_METATYPE(TemperatureRange)
Q_DECLARE_METATYPE(ConstTemperatureLutPtr)

#endif // TEMPERATURELUT_H
