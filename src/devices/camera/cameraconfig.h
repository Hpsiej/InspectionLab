#ifndef CAMERACONFIG_H
#define CAMERACONFIG_H

#include <QSize>
#include <QtGlobal>

namespace CameraConfig {

inline constexpr quint16 RestPort = 10080;
inline constexpr quint16 RawPort = 10081;
inline constexpr const char *RawVideoPath = "/video/raw";

inline const QSize DefaultSensorSize{640, 480};

inline constexpr int TransferTimeoutMs = 5000;
inline constexpr quint32 MaxBodyBytes = 16u * 1024u * 1024u;
inline constexpr int MaxPendingBytes = 32 * 1024 * 1024;
inline constexpr qint64 MaxFrameBytes = 32LL * 1024 * 1024;
inline constexpr qint64 ReadBufferBytes = 4LL * 1024 * 1024;

} // namespace CameraConfig

#endif // CAMERACONFIG_H
