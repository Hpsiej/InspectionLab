#ifndef TEMPERATURECONVERTER_H
#define TEMPERATURECONVERTER_H

#include "core/types/rawframe.h"
#include "core/types/temperaturelut.h"
#include <QVector>

/**
 * @brief 纯温度标定插值与帧温度极值换算算法（无网络、无 QObject、无 UI 依赖）。
 */
class TemperatureConverter
{
public:
    static ConstTemperatureLutPtr buildLut(int lutIndex,
                                           QVector<TemperatureCalibrationPoint> points);

    static TemperatureRange scanFrameRange(const RawFrame &frame,
                                           const TemperatureLut &lut) noexcept;

    static int mapCelsiusToPaletteIndex(float celsius,
                                        float minCelsius,
                                        float maxCelsius) noexcept;
};

#endif // TEMPERATURECONVERTER_H
