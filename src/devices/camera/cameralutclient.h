#ifndef CAMERALUTCLIENT_H
#define CAMERALUTCLIENT_H

#include "core/types/temperaturelut.h"
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVector>

class QNetworkRequest;

/**
 * @brief 相机 REST 10080 端口温度标定与测温参数协议客户端（仅负责网络协议拉取与 JSON 解析，不含插值与辐射算法）。
 */
class CameraLutClient : public QObject
{
    Q_OBJECT
public:
    explicit CameraLutClient(QObject *parent = nullptr);

    static bool parseLutIndex(const QByteArray &body, int *lutIndexOut);
    static QVector<TemperatureCalibrationPoint> parseCalibrationPoints(const QByteArray &jsonBody);
    static bool parseInstrumentConfig(const QByteArray &jsonBody, RadiometricParams *paramsOut);
    static RadiationModel parseRadiationModel(const QByteArray &adminInfoJsonBody);

public slots:
    void fetchCalibration(quint64 streamId, const QString &ip);
    void cancel();

signals:
    void calibrationDataReceived(quint64 streamId,
                                 int lutIndex,
                                 const QVector<TemperatureCalibrationPoint> &points,
                                 const RadiometricParams &params);

private:
    static QNetworkRequest makeJsonRequest(const QString &ip, const QString &path, int timeoutMs);
    void fetchRadiometricConfig(quint64 streamId,
                                quint64 generation,
                                const QString &ip,
                                int lutIndex,
                                const QVector<TemperatureCalibrationPoint> &points);

    QNetworkAccessManager m_network;
    quint64 m_activeStreamId = 0;
    quint64 m_requestGeneration = 0;
};

#endif // CAMERALUTCLIENT_H
