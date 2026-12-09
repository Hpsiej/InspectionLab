#include "ui/widgets/temperaturelegend.h"
#include "algorithms/thermal/thermalpalette.h"
#include <QEvent>
#include <QImage>
#include <QLabel>
#include <QPixmap>
#include <QSizePolicy>

TemperatureLegend::TemperatureLegend(QLabel *barLabel,
                                     QLabel *maxTempLabel,
                                     QLabel *minTempLabel,
                                     QObject *parent)
    : QObject(parent)
    , m_barLabel(barLabel)
    , m_maxTempLabel(maxTempLabel)
    , m_minTempLabel(minTempLabel)
{
    if (m_barLabel) {
        m_barLabel->setStyleSheet(
            QStringLiteral("QLabel#paletteBarLabel { border: 1px solid #59636d; background-color: #100b18; }"));
        m_barLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
        m_barLabel->setScaledContents(false);
        m_barLabel->installEventFilter(this);
    }

    refreshTemperatureLabels();
    renderPaletteBar();
}

void TemperatureLegend::setPaletteKey(const QString &paletteKey)
{
    if (paletteKey.isEmpty()) {
        return;
    }
    const bool changed = (m_paletteKey != paletteKey);
    m_paletteKey = paletteKey;
    const bool hasNoPixmap = m_barLabel && m_barLabel->pixmap(Qt::ReturnByValue).isNull();
    if (changed || hasNoPixmap) {
        renderPaletteBar();
    }
}

void TemperatureLegend::setTemperatureRange(const TemperatureRange &range)
{
    m_range = range;
    refreshTemperatureLabels();
}

void TemperatureLegend::clearTemperature()
{
    m_range = TemperatureRange{};
    refreshTemperatureLabels();
}

bool TemperatureLegend::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_barLabel && event && event->type() == QEvent::Resize) {
        renderPaletteBar();
    }
    return QObject::eventFilter(watched, event);
}

void TemperatureLegend::renderPaletteBar()
{
    if (!m_barLabel) {
        return;
    }

    const QSize area = m_barLabel->contentsRect().size();
    if (area.width() <= 0 || area.height() <= 0) {
        return;
    }

    const QVector<QRgb> colors = ThermalPalette::table(m_paletteKey);
    if (colors.size() < 256) {
        return;
    }
    const QRgb *table = colors.constData();

    QImage bar(area.width(), area.height(), QImage::Format_RGB32);
    if (bar.isNull()) {
        return;
    }

    const int maxY = qMax(1, area.height() - 1);
    for (int y = 0; y < area.height(); ++y) {
        const int idx = qBound(0, 255 - (y * 255) / maxY, 255);
        QRgb *line = reinterpret_cast<QRgb *>(bar.scanLine(y));
        const QRgb pixel = table[idx];
        for (int x = 0; x < area.width(); ++x) {
            line[x] = pixel;
        }
    }

    m_barLabel->setPixmap(QPixmap::fromImage(bar));
}

void TemperatureLegend::refreshTemperatureLabels()
{
    if (m_range.valid) {
        if (m_maxTempLabel) {
            m_maxTempLabel->setText(QStringLiteral("%1 °C").arg(m_range.maxCelsius, 0, 'f', 1));
        }
        if (m_minTempLabel) {
            m_minTempLabel->setText(QStringLiteral("%1 °C").arg(m_range.minCelsius, 0, 'f', 1));
        }
    } else {
        if (m_maxTempLabel) {
            m_maxTempLabel->setText(QStringLiteral("-- °C"));
        }
        if (m_minTempLabel) {
            m_minTempLabel->setText(QStringLiteral("-- °C"));
        }
    }
}
