#ifndef TEMPERATURECONVERTER_H
#define TEMPERATURECONVERTER_H

#include "core/types/rawframe.h"
#include "core/types/temperaturelut.h"
#include <QVector>

/**
 * @brief 纯温度标定插值、辐射率/大气/环境补偿与帧温度极值换算算法（无网络、无 QObject、无外部私有 DLL、无 UI 依赖）。
 */
class TemperatureConverter
{
public:
    static ConstTemperatureLutPtr buildLut(int lutIndex,
                                           QVector<TemperatureCalibrationPoint> points,
                                           const RadiometricParams &params = RadiometricParams{});

    static double computeAtmosphericTransmittance(double ambientKelvin,
                                                  double distanceMeters,
                                                  double relativeHumidity) noexcept;

    static void applyRadiometricCompensation(QVector<float> &kelvinTable,
                                             int fromIndex,
                                             int toIndex,
                                             const RadiometricParams &params) noexcept;

    static TemperatureRange scanFrameRange(const RawFrame &frame,
                                           const TemperatureLut &lut) noexcept;

    static int mapCelsiusToPaletteIndex(float celsius,
                                        float minCelsius,
                                        float maxCelsius) noexcept;
};

#endif // TEMPERATURECONVERTER_H
