#ifndef HTTPCLIENT_H
#define HTTPCLIENT_H

#include "devices/camera/cameraconfig.h"
#include <QObject>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * @brief Thread-confined HTTP GET helper reusing a single QNetworkAccessManager.
 */
class HttpClient : public QObject
{
    Q_OBJECT
public:
    explicit HttpClient(QObject *parent = nullptr);

    QNetworkReply *get(const QUrl &url, int timeoutMs = CameraConfig::TransferTimeoutMs);

private:
    QNetworkAccessManager *m_manager = nullptr;
};

#endif // HTTPCLIENT_H
