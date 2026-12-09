#pragma once

#include "algorithms/thermal/thermalrenderer.h"
#include <QFutureWatcher>
#include <QObject>

class LatestFrameStore;
class QThreadPool;

class PreviewController : public QObject
{
    Q_OBJECT

public:
    PreviewController(LatestFrameStore *store, QThreadPool *pool,
                      QObject *parent = nullptr);

    void setEnabled(bool enabled);   // 开启或停止预览
    void invalidate();               // 让上一代已经提交的结果失效
    void bumpDisplayRevision();      // 显示设置变化时，允许重画同一帧
    void setPaletteKey(const QString &key);
    void setTemperatureLut(ConstTemperatureLutPtr lut);
    void clearTemperatureLut();
    bool isBusy() const { return m_busy; }

signals:
    void imageReady(const QImage &image, quint64 sequence);
    void temperatureRangeReady(const TemperatureRange &range);
    void renderFailed(const QString &reason);

private:
    void trySchedule();              // 尝试提交一次计算
    void handleRenderFinished();     // 回主线程取结果

    LatestFrameStore *m_store;
    QThreadPool *m_pool;
    QFutureWatcher<RenderResult> m_watcher;

    bool m_enabled = false;
    bool m_busy = false;
    quint64 m_previewEpoch = 0;
    quint64 m_displayRevision = 1;

    quint64 m_lastStream = 0;
    quint64 m_lastSequence = 0;
    quint64 m_lastRevision = 0;
    QString m_paletteKey = QStringLiteral("iron");
    ConstTemperatureLutPtr m_temperatureLut;
};