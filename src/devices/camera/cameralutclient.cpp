#include "devices/camera/cameralutclient.h"
#include "core/log/logger.h"
#include "devices/camera/cameraconfig.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QtMath>
#include <limits>

namespace {
constexpr int ShortRequestTimeoutMs = 5000;
constexpr int TableRequestTimeoutMs = 15000;
constexpr int RadiationFlagTagIndex = 36;
constexpr double AbsoluteZeroCelsius = -273.15;
} // namespace

CameraLutClient::CameraLutClient(QObject *parent)
    : QObject(parent)
{
}

bool CameraLutClient::parseLutIndex(const QByteArray &body, int *lutIndexOut)
{
    if (!lutIndexOut) {
        return false;
    }

    const QByteArray trimmed = body.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    bool ok = false;
    int index = trimmed.toInt(&ok);
    if (ok && index >= 0) {
        *lutIndexOut = index;
        return true;
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(trimmed, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        doc = QJsonDocument::fromJson(QByteArray("[") + trimmed + QByteArray("]"), &parseError);
    }

    if (parseError.error == QJsonParseError::NoError && doc.isArray() && !doc.array().isEmpty()) {
        const QJsonValue first = doc.array().first();
        if (first.isDouble()) {
            index = first.toInt(-1);
            if (index >= 0) {
                *lutIndexOut = index;
                return true;
            }
        } else if (first.isString()) {
            index = first.toString().trimmed().toInt(&ok);
            if (ok && index >= 0) {
                *lutIndexOut = index;
                return true;
            }
        }
    }

    return false;
}

QVector<TemperatureCalibrationPoint> CameraLutClient::parseCalibrationPoints(const QByteArray &jsonBody)
{
    QVector<TemperatureCalibrationPoint> points;

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(jsonBody, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        return points;
    }

    const QJsonArray array = document.array();
    points.reserve(array.size());
    for (const QJsonValue &val : array) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject item = val.toObject();
        const int ad = item.value(QStringLiteral("r")).toInt(-1);
        const double celsius =
            item.value(QStringLiteral("t")).toDouble(std::numeric_limits<double>::quiet_NaN());
        if (ad >= 0 && ad <= 65535 && qIsFinite(celsius)) {
            points.append({ad, static_cast<float>(celsius)});
        }
    }

    return points;
}

bool CameraLutClient::parseInstrumentConfig(const QByteArray &jsonBody, RadiometricParams *paramsOut)
{
    if (!paramsOut) {
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBody, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject obj = doc.object();
    if (!obj.contains(QStringLiteral("emissivity"))) {
        return false;
    }

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double emissivity = obj.value(QStringLiteral("emissivity")).toDouble(nan);
    if (!qIsFinite(emissivity) || emissivity <= 0.0 || emissivity > 1.0) {
        return false;
    }

    RadiometricParams parsed = *paramsOut;
    parsed.applyCompensation = true;
    parsed.emissivity = emissivity;

    const double reflectT = obj.value(QStringLiteral("reflect-t")).toDouble(nan);
    if (qIsFinite(reflectT) && reflectT > AbsoluteZeroCelsius) {
        parsed.reflectedTempC = reflectT;
    }

    const double ambientT = obj.value(QStringLiteral("ambient-t")).toDouble(nan);
    if (qIsFinite(ambientT) && ambientT > AbsoluteZeroCelsius) {
        parsed.ambientTempC = ambientT;
    }

    const double distance = obj.value(QStringLiteral("distance")).toDouble(nan);
    if (qIsFinite(distance) && distance >= 0.0) {
        parsed.distanceMeters = distance;
    }

    const double rh = obj.value(QStringLiteral("rh")).toDouble(nan);
    if (qIsFinite(rh) && rh >= 0.0 && rh <= 1.0) {
        parsed.relativeHumidity = rh;
    }

    const double lensTrans = obj.value(QStringLiteral("lens-transmissivity")).toDouble(nan);
    if (qIsFinite(lensTrans) && lensTrans > 0.0 && lensTrans <= 1.0) {
        parsed.lensTransmissivity = lensTrans;
    }

    const double lensT = obj.value(QStringLiteral("lens-t")).toDouble(nan);
    if (qIsFinite(lensT) && lensT > AbsoluteZeroCelsius) {
        parsed.lensTempC = lensT;
    }

    const double offset = obj.value(QStringLiteral("offset")).toDouble(nan);
    if (qIsFinite(offset)) {
        parsed.offsetCelsius = offset;
    }

    *paramsOut = parsed;
    return true;
}

RadiationModel CameraLutClient::parseRadiationModel(const QByteArray &adminInfoJsonBody)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(adminInfoJsonBody, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return RadiationModel::StefanBoltzmann;
    }

    const QString tag0 = doc.object().value(QStringLiteral("device-tag0")).toString();
    if (tag0.size() > RadiationFlagTagIndex
        && tag0.at(RadiationFlagTagIndex) == QLatin1Char('1')) {
        return RadiationModel::SakumaHattori;
    }
    return RadiationModel::StefanBoltzmann;
}

QNetworkRequest CameraLutClient::makeJsonRequest(const QString &ip, const QString &path, int timeoutMs)
{
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(ip);
    url.setPort(CameraConfig::RestPort);
    const int queryPos = path.indexOf(QLatin1Char('?'));
    if (queryPos >= 0) {
        url.setPath(path.left(queryPos));
        url.setQuery(path.mid(queryPos + 1));
    } else {
        url.setPath(path);
    }

    QNetworkRequest req(url);
    req.setTransferTimeout(timeoutMs);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::HttpPipeliningAllowedAttribute, false);
    req.setRawHeader("Accept", "application/json");
    return req;
}

void CameraLutClient::cancel()
{
    ++m_requestGeneration;
    m_activeStreamId = 0;

    const QList<QNetworkReply *> replies = m_network.findChildren<QNetworkReply *>();
    for (QNetworkReply *reply : replies) {
        if (reply && !reply->isFinished()) {
            reply->abort();
        }
    }
}

void CameraLutClient::fetchCalibration(quint64 streamId, const QString &ip)
{
    cancel();
    m_activeStreamId = streamId;
    const quint64 generation = m_requestGeneration;

    QNetworkReply *indexReply = m_network.get(
        makeJsonRequest(ip, QStringLiteral("/sensor/lut"), ShortRequestTimeoutMs));

    connect(indexReply, &QNetworkReply::finished, this,
            [this, indexReply, streamId, generation, ip]() {
                const int status =
                    indexReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const QByteArray body = indexReply->readAll();
                const bool httpOk = (indexReply->error() == QNetworkReply::NoError)
                                    && status >= 200 && status < 300;
                indexReply->deleteLater();

                if (generation != m_requestGeneration || streamId != m_activeStreamId) {
                    return;
                }

                int lutIndex = -1;
                if (!httpOk || !parseLutIndex(body, &lutIndex)) {
                    Log::warn(QStringLiteral("标定"),
                              QStringLiteral("读取相机温度标定表索引失败（HTTP %1），暂按原始 AD 拉伸显示")
                                  .arg(status));
                    return;
                }

                const QString tablePath = QStringLiteral("/sensor/luts/%1?list").arg(lutIndex);
                QNetworkReply *tableReply = m_network.get(
                    makeJsonRequest(ip, tablePath, TableRequestTimeoutMs));

                connect(tableReply, &QNetworkReply::finished, this,
                        [this, tableReply, streamId, generation, ip, lutIndex]() {
                            const int tableStatus =
                                tableReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                            const QByteArray tableBody = tableReply->readAll();
                            const bool tableOk = (tableReply->error() == QNetworkReply::NoError)
                                                 && tableStatus >= 200 && tableStatus < 300;
                            tableReply->deleteLater();

                            if (generation != m_requestGeneration || streamId != m_activeStreamId) {
                                return;
                            }

                            const QVector<TemperatureCalibrationPoint> points =
                                tableOk ? parseCalibrationPoints(tableBody)
                                        : QVector<TemperatureCalibrationPoint>{};
                            if (points.size() < 2) {
                                Log::warn(QStringLiteral("标定"),
                                          QStringLiteral("读取相机温度标定表内容失败（HTTP %1），暂按原始 AD 拉伸显示")
                                              .arg(tableStatus));
                                return;
                            }

                            fetchRadiometricConfig(streamId, generation, ip, lutIndex, points);
                        });
            });
}

void CameraLutClient::fetchRadiometricConfig(quint64 streamId,
                                             quint64 generation,
                                             const QString &ip,
                                             int lutIndex,
                                             const QVector<TemperatureCalibrationPoint> &points)
{
    QNetworkReply *infoReply = m_network.get(
        makeJsonRequest(ip, QStringLiteral("/admin/info"), ShortRequestTimeoutMs));

    connect(infoReply, &QNetworkReply::finished, this,
            [this, infoReply, streamId, generation, ip, lutIndex, points]() {
                const int infoStatus =
                    infoReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const QByteArray infoBody = infoReply->readAll();
                const bool infoOk = (infoReply->error() == QNetworkReply::NoError)
                                    && infoStatus >= 200 && infoStatus < 300;
                infoReply->deleteLater();

                if (generation != m_requestGeneration || streamId != m_activeStreamId) {
                    return;
                }

                const RadiationModel model = infoOk ? parseRadiationModel(infoBody)
                                                    : RadiationModel::StefanBoltzmann;

                QNetworkReply *cfgReply = m_network.get(
                    makeJsonRequest(ip, QStringLiteral("/isp/instrument/jconfig"), ShortRequestTimeoutMs));

                connect(cfgReply, &QNetworkReply::finished, this,
                        [this, cfgReply, streamId, generation, lutIndex, points, model]() {
                            const int cfgStatus =
                                cfgReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                            const QByteArray cfgBody = cfgReply->readAll();
                            const bool cfgOk = (cfgReply->error() == QNetworkReply::NoError)
                                               && cfgStatus >= 200 && cfgStatus < 300;
                            cfgReply->deleteLater();

                            if (generation != m_requestGeneration || streamId != m_activeStreamId) {
                                return;
                            }

                            RadiometricParams params;
                            params.model = model;
                            if (!cfgOk || !parseInstrumentConfig(cfgBody, &params)) {
                                params.applyCompensation = false;
                                Log::warn(QStringLiteral("标定"),
                                          QStringLiteral("读取全局测温补偿参数失败（HTTP %1），使用出厂黑体温度表")
                                              .arg(cfgStatus));
                            }

                            emit calibrationDataReceived(streamId, lutIndex, points, params);
                        });
            });
}
