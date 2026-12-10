#include "algorithms/thermal/temperatureconverter.h"
#include <QtEndian>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr float KelvinZeroOffsetF = 273.15f;
constexpr double KelvinZeroOffsetD = 273.15;

// -39°C ~ +66°C 饱和水汽密度查表（单位：0.01 g/m^3，共 106 项，与官方 Radiation 库完全一致）
constexpr int kSaturationVaporTable[106] = {
    2,     3,     3,     3,     4,     4,     5,     7,     10,    15,    25,    34,
    41,    48,    56,    61,    67,    74,    81,    89,    98,    108,   118,   128,
    140,   152,   166,   181,   198,   215,   234,   254,   275,   299,   324,   353,
    381,   413,   447,   484,   518,   554,   592,   633,   676,   722,   770,   822,
    876,   933,   994,   1057,  1125,  1196,  1271,  1350,  1434,  1522,  1614,  1722,
    1814,  1922,  2036,  2155,  2280,  2411,  2549,  2700,  2845,  3004,  3170,  3345,
    3528,  3719,  3919,  4122,  4337,  4560,  4791,  5031,  5280,  5537,  5802,  6076,
    6359,  6649,  6947,  7253,  7567,  7887,  8214,  8547,  8885,  9229,  9577,  9928,
    10282, 10639, 10996, 11353, 11709, 12062, 12411, 12756, 13093, 13422
};

// Sakuma-Hattori 窄带普朗克模型常数
constexpr double kShA1 = 9.386408025702358e-06;
constexpr double kShA0 = 0.00017080748313597145;
constexpr double kShC2 = 0.0143877684819;
constexpr double kShR = 6741.910090447507;
constexpr double kShBOverA = 18.197321346808852;

inline double sakumaHattoriSignal(double kelvin) noexcept
{
    return kShR / (std::exp(kShC2 / (kelvin * kShA1 + kShA0)) - 1.0);
}

} // namespace

double TemperatureConverter::computeAtmosphericTransmittance(double ambientKelvin,
                                                             double distanceMeters,
                                                             double relativeHumidity) noexcept
{
    const double d = qMax(0.0, distanceMeters);
    const double rh = qBound(0.0, relativeHumidity, 1.0);
    const double ambientC = ambientKelvin - KelvinZeroOffsetD;

    double vaporDensity = 0.0;
    if (ambientC < -39.0) {
        vaporDensity = 0.02;
    } else if (ambientC > 66.0) {
        vaporDensity = 134.22;
    } else {
        const int idx = qBound(0, static_cast<int>(ambientC + 0.5) + 39, 105);
        vaporDensity = static_cast<double>(kSaturationVaporTable[idx]) / 100.0;
    }

    const double absorberPath = (vaporDensity * d * rh + d * 1.1106) / 100000.0;
    if (absorberPath < 0.165) {
        return std::exp(std::pow(absorberPath, 0.5) * -0.598);
    }
    return std::pow(0.165 / absorberPath, 0.122) * 0.784;
}

void TemperatureConverter::applyRadiometricCompensation(QVector<float> &kelvinTable,
                                                        int fromIndex,
                                                        int toIndex,
                                                        const RadiometricParams &params) noexcept
{
    if (kelvinTable.isEmpty()) {
        return;
    }

    const int start = qMax(0, fromIndex);
    const int end = qMin(kelvinTable.size() - 1, toIndex);
    if (start > end) {
        return;
    }

    const double eps = qBound(0.01, params.emissivity, 1.0);
    const double tReflK = qMax(1.0, params.reflectedTempC + KelvinZeroOffsetD);
    const double tAtmK = qMax(1.0, params.ambientTempC + KelvinZeroOffsetD);
    const double distM = qMax(0.0, params.distanceMeters);
    const double rh = qBound(0.0, params.relativeHumidity, 1.0);
    const double tauExt = qBound(0.01, params.lensTransmissivity, 1.0);
    const double tExtK = qMax(1.0, params.lensTempC + KelvinZeroOffsetD);

    const double tauAtm = qMax(1e-6, computeAtmosphericTransmittance(tAtmK, distM, rh));
    const double invTotalTrans = 1.0 / eps / tauAtm / tauExt;
    float *values = kelvinTable.data();

    if (params.model == RadiationModel::SakumaHattori) {
        const double wRefl = sakumaHattoriSignal(tReflK) * ((1.0 - eps) / eps);
        const double wAtm = sakumaHattoriSignal(tAtmK) * ((1.0 - tauAtm) / eps / tauAtm);
        const double wExt = sakumaHattoriSignal(tExtK) * ((1.0 - tauExt) / eps / tauAtm / tauExt);

        for (int i = start; i <= end; ++i) {
            const double rawK = static_cast<double>(values[i]);
            if (rawK < 1e-6) {
                continue;
            }
            const double wObj = sakumaHattoriSignal(rawK) * invTotalTrans - wRefl - wAtm - wExt;
            if (wObj <= 0.0) {
                values[i] = 0.0f;
            } else {
                const double objK = kShC2 / (std::log(kShR / wObj + 1.0) * kShA1) - kShBOverA;
                values[i] = static_cast<float>(objK);
            }
        }
        return;
    }

    const double wRefl = std::pow(tReflK, 4.0) * ((1.0 - eps) / eps);
    const double wAtm = std::pow(tAtmK, 4.0) * ((1.0 - tauAtm) / eps / tauAtm);
    const double wExt = std::pow(tExtK, 4.0) * ((1.0 - tauExt) / eps / tauAtm / tauExt);

    for (int i = start; i <= end; ++i) {
        const double rawK = static_cast<double>(values[i]);
        if (rawK < 1e-6) {
            continue;
        }
        const double wObj = std::pow(rawK, 4.0) * invTotalTrans - wRefl - wAtm - wExt;
        if (wObj <= 0.0) {
            values[i] = 0.0f;
        } else {
            values[i] = static_cast<float>(std::pow(wObj, 0.25));
        }
    }
}

ConstTemperatureLutPtr TemperatureConverter::buildLut(int lutIndex,
                                                      QVector<TemperatureCalibrationPoint> points,
                                                      const RadiometricParams &params)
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

    if (params.applyCompensation) {
        for (int ad = 0; ad < TemperatureLut::TableSize; ++ad) {
            table[ad] += KelvinZeroOffsetF;
        }

        applyRadiometricCompensation(table, 0, TemperatureLut::TableSize - 1, params);

        const float offsetF = qIsFinite(params.offsetCelsius)
                                  ? static_cast<float>(params.offsetCelsius)
                                  : 0.0f;
        for (int ad = 0; ad < TemperatureLut::TableSize; ++ad) {
            table[ad] = (table[ad] - KelvinZeroOffsetF) + offsetF;
        }
    }

    float minC = table.at(deduped.first().ad);
    float maxC = table.at(deduped.last().ad);
    if (minC > maxC) {
        std::swap(minC, maxC);
    }

    return std::make_shared<TemperatureLut>(lutIndex,
                                            deduped.size(),
                                            minC,
                                            maxC,
                                            params,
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
