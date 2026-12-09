#include "workflows/previewcontroller.h"
#include "core/stream/latestframestore.h"

#include <QThreadPool>
#include <QtConcurrentRun>
#include <exception>

PreviewController::PreviewController(LatestFrameStore *store, QThreadPool *pool,
                                     QObject *parent)
    : QObject(parent), m_store(store), m_pool(pool)
{
    if (m_store) {
        connect(m_store, &LatestFrameStore::frameUpdated,
                this, &PreviewController::trySchedule, Qt::QueuedConnection);
    }

    connect(&m_watcher, &QFutureWatcher<RenderResult>::finished,
            this, &PreviewController::handleRenderFinished);
}

void PreviewController::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (enabled) {
        trySchedule();  // 开启时，存储里可能已经有首帧
    } else {
        invalidate();
    }
}

void PreviewController::invalidate()
{
    ++m_previewEpoch;
    m_lastStream = 0;
    m_lastSequence = 0;
    m_lastRevision = 0;
}

void PreviewController::bumpDisplayRevision()
{
    ++m_displayRevision;
    trySchedule();
}

void PreviewController::setPaletteKey(const QString &key)
{
    if (m_paletteKey == key) {
        return;
    }

    m_paletteKey = key;
    bumpDisplayRevision();
}

void PreviewController::setTemperatureLut(ConstTemperatureLutPtr lut)
{
    m_temperatureLut = std::move(lut);
    bumpDisplayRevision();
}

void PreviewController::clearTemperatureLut()
{
    if (!m_temperatureLut) {
        return;
    }
    m_temperatureLut.reset();
    bumpDisplayRevision();
}
void PreviewController::trySchedule()
{
    if (!m_enabled || m_busy || !m_store || !m_pool) {
        return;
    }

    const RawFrame frame = m_store->latestSnapshot();//永远在这个里面取出这个最新的一阵
    if (!frame.isValid()) {
        return;
    }

    if (frame.streamId == m_lastStream &&
        frame.sequence == m_lastSequence &&
        m_displayRevision == m_lastRevision) {
        return;  // 同一会话、同一帧、同一显示设置，已经提交过
    }

    RenderRequest req;
    req.frame = frame;
    req.previewEpoch = m_previewEpoch;
    req.displayRevision = m_displayRevision;
    req.paletteKey = m_paletteKey;
    req.temperatureLut = m_temperatureLut;

    m_lastStream = frame.streamId;
    m_lastSequence = frame.sequence;
    m_lastRevision = m_displayRevision;
    m_busy = true;

    m_watcher.setFuture(QtConcurrent::run(m_pool, [req] {
        try {
            return ThermalRenderer::render(req);
        } catch (const std::exception &e) {
            return RenderResult::failure(req, QString::fromUtf8(e.what()));
        } catch (...) {
            return RenderResult::failure(req, QStringLiteral("未知预览渲染异常"));
        }
    }));
}
void PreviewController::handleRenderFinished()
{
    const RenderResult result = m_watcher.result();
    m_busy = false;

    if (m_enabled &&
        result.previewEpoch == m_previewEpoch &&
        result.displayRevision == m_displayRevision) {
        if (result.ok && !result.image.isNull()) {
            emit imageReady(result.image, result.sequence);
            emit temperatureRangeReady(result.temperatureRange);
        } else {
            emit renderFailed(result.error);
        }
    }

    trySchedule();
}
