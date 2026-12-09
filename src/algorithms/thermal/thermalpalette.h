#ifndef THERMALPALETTE_H
#define THERMALPALETTE_H

#include <QColor>
#include <QString>
#include <QVector>

/** @brief 少量常用热像调色板。数值 ratio 必须位于 0~1。 */
namespace ThermalPalette {
struct Entry {int sdkId;QString key;QString label;bool official;};
const QVector<Entry> &entries();
QVector<QRgb> table(const QString &paletteName,bool inverse=false);

QColor colorAt(const QString &paletteName, double ratio, bool inverse = false);

} // namespace ThermalPalette

#endif
