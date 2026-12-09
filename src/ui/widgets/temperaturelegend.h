#ifndef TEMPERATURELEGEND_H
#define TEMPERATURELEGEND_H

#include "core/types/temperaturelut.h"
#include <QObject>
#include <QString>

class QEvent;
class QLabel;

/**
 * @brief 热像右侧伪彩色图例与最高/最低温度标签控制器（遵循 LogPanel 绑定器模式，不侵入 .ui）。
 */
class TemperatureLegend : public QObject
{
    Q_OBJECT
public:
    TemperatureLegend(QLabel *barLabel,
                      QLabel *maxTempLabel,
                      QLabel *minTempLabel,
                      QObject *parent = nullptr);

    QString paletteKey() const { return m_paletteKey; }
    TemperatureRange temperatureRange() const { return m_range; }

public slots:
    void setPaletteKey(const QString &paletteKey);
    void setTemperatureRange(const TemperatureRange &range);
    void clearTemperature();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void renderPaletteBar();
    void refreshTemperatureLabels();

    QLabel *m_barLabel = nullptr;
    QLabel *m_maxTempLabel = nullptr;
    QLabel *m_minTempLabel = nullptr;
    QString m_paletteKey = QStringLiteral("iron");
    TemperatureRange m_range;
};

#endif // TEMPERATURELEGEND_H
