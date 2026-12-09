#pragma once

#include "core/types/rawframe.h"
#include "core/types/temperaturelut.h"
#include <QImage>
#include <QMetaType>
#include <QString>

struct RenderRequest
{
    RawFrame frame;
    quint64 previewEpoch = 0;       // 本次预览的代次
    quint64 displayRevision = 1;    // 提交时的显示设置版本
    QString paletteKey = QStringLiteral("iron");
    ConstTemperatureLutPtr temperatureLut;
};

struct RenderResult
{
    bool ok = false;
    QImage image;
    quint64 streamId = 0;
    quint64 sequence = 0;
    quint64 previewEpoch = 0;
    quint64 displayRevision = 0;
    TemperatureRange temperatureRange;
    QString error;

    static RenderResult success(const RenderRequest &req, QImage image);
    static RenderResult failure(const RenderRequest &req, QString message);
};

class ThermalRenderer
{
public:
    static RenderResult render(const RenderRequest &req);
};

Q_DECLARE_METATYPE(RenderResult)