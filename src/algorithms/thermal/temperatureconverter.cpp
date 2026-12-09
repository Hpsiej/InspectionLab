#include "algorithms/thermal/temperatureconverter.h"
#include <QtEndian>
#include <QtMath>
#include <algorithm>
#include <limits>

ConstTemperatureLutPtr TemperatureConverter::buildLut(int lutIndex,
                                                      QVector<TemperatureCalibrationPoint> points)
{
    QVector<TemperatureCalibrationPoint> validPoints;
    validPoints.reserve(points.size());
    for (const TemperatureCalibrationPoint &pt : points) {
        if (pt.ad >= 0 && pt.ad < TemperatureLut::TableSize && qIsFinite(pt.celsius)) {
            validPoints.append(pt);
        }
    }

    if (validPoints.size() < 2) {
        return nullptr;
    }

    std::sort(validPoints.begin(), validPoints.end(),
              [](const TemperatureCalibrationPoint &a, const TemperatureCalibrationPoint &b) {
                  return a.ad < b.ad;
              });

    QVector<TemperatureCalibrationPoint> deduped;
    deduped.reserve(validPoints.size());
    for (const TemperatureCalibrationPoint &pt : validPoints) {
        if (!deduped.isEmpty() && deduped.last().ad == pt.ad) {
            deduped.last().celsius = pt.celsius;
        } else {
            deduped.append(pt);
        }
    }

    if (deduped.size() < 2) {
        return nullptr;
    }

    QVector<float> table(TemperatureLut::TableSize);

    for (int ad = 0; ad <= deduped.first().ad; ++ad) {
        table[ad] = deduped.first().celsius;
    }

    for (int i = 0; i + 1 < deduped.size(); ++i) {
        const TemperatureCalibrationPoint &from = deduped.at(i);
        const TemperatureCalibrationPoint &to = deduped.at(i + 1);
        const int adSpan = to.ad - from.ad;
        if (adSpan <= 0) {
            continue;
        }
        for (int ad = from.ad; ad <= to.ad; ++ad) {
            const float ratio = static_cast<float>(ad - from.ad) / static_cast<float>(adSpan);
            table[ad] = from.celsius + (to.celsius - from.celsius) * ratio;
        }
    }

    for (int ad = deduped.last().ad; ad < TemperatureLut::TableSize; ++ad) {
        table[ad] = deduped.last().celsius;
    }

    float minC = std::numeric_limits<float>::max();
    float maxC = std::numeric_limits<float>::lowest();
    for (const TemperatureCalibrationPoint &pt : deduped) {
        minC = qMin(minC, pt.celsius);
        maxC = qMax(maxC, pt.celsius);
    }

    return std::make_shared<TemperatureLut>(lutIndex,
                                            deduped.size(),
                                            minC,
                                            maxC,
                                            std::move(table));
}

TemperatureRange TemperatureConverter::scanFrameRange(const RawFrame &frame,
                                                      const TemperatureLut &lut) noexcept
{
    if (!frame.isValid() || !lut.isValid()) {
        return {};
    }

    const int pixelCount = frame.size.width() * frame.size.height();
    if (pixelCount <= 0) {
        return {};
    }

    const uchar *raw = frame.constBytes();
    const float *table = lut.constData();
    float minC = std::numeric_limits<float>::max();
    float maxC = std::numeric_limits<float>::lowest();

    for (int i = 0; i < pixelCount; ++i) {
        const quint16 ad = qFromLittleEndian<quint16>(raw + i * 2);
        const float temp = table[ad];
        if (temp < minC) {
            minC = temp;
        }
        if (temp > maxC) {
            maxC = temp;
        }
    }

    TemperatureRange range;
    range.valid = true;
    range.minCelsius = minC;
    range.maxCelsius = maxC;
    return range;
}

int TemperatureConverter::mapCelsiusToPaletteIndex(float celsius,
                                                   float minCelsius,
                                                   float maxCelsius) noexcept
{
    const float upper = (maxCelsius > minCelsius) ? maxCelsius : (minCelsius + 1.0f);
    const float ratio = (celsius - minCelsius) / (upper - minCelsius);
    return qBound(0, qRound(ratio * 255.0f), 255);
}
