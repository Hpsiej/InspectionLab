#include "thermalpalette.h"
#include "resources/officialpalettedata.h"
#include <array>
#include <QtMath>

const QVector<ThermalPalette::Entry> &ThermalPalette::entries()
{
    // SDK编号1..16不同于下拉框下标和REST字符串name。
    static const QVector<Entry> catalog{
        {1,"iron",QStringLiteral("铁红 (Iron)"),true},
        {2,"grey",QStringLiteral("灰白 (Grey)"),true},
        {3,"iron10",QStringLiteral("10段铁红 (Iron10)"),true},
        {4,"rainbow",QStringLiteral("彩虹 (Rainbow)"),true},
        {5,"grey10",QStringLiteral("10段灰白 (Grey10)"),true},
        {6,"greyred",QStringLiteral("灰红 (GreyRed)"),true},
        {7,"midgrey",QStringLiteral("灰中调 (MidGrey)"),true},
        {8,"yellow",QStringLiteral("暗黄 (Yellow)"),true},
        {9,"rain",QStringLiteral("春雨 (Rain)"),true},
        {10,"rain10",QStringLiteral("10段春雨 (Rain10)"),true},
        {11,"blue",QStringLiteral("海蓝 (Blue)"),false},
        {12,"glowbow",QStringLiteral("炽热 (GlowBow)"),true},
        {13,"medical",QStringLiteral("医学 (Medical)"),true},
        {14,"midgreen",QStringLiteral("绿中调 (MidGreen)"),true},
        {15,"prism",QStringLiteral("棱镜 (Prism)"),true},
        {16,"medical10",QStringLiteral("10段医学 (Medical10)"),true}
    };
    return catalog;
}
namespace {
int paletteIndex(const QString &name)
{
    const auto key=name.trimmed().toLower();const auto &catalog=ThermalPalette::entries();
    for(int i=0;i<catalog.size();++i)
        if(key==catalog[i].key || name==catalog[i].label || name==catalog[i].label.section(' ',0,0))return i;
    return 0; // 保持历史未知名称回退铁红的行为。
}
const std::array<QVector<QRgb>,32> &cachedTables()
{
    // C++线程安全的单次初始化；约32KB，两页和各worker共享只读表。
    static const auto tables=[] {
        std::array<QVector<QRgb>,32> out;
        for(int p=0;p<16;++p) {
            out[p].resize(256);out[p+16].resize(256);
            for(int i=0;i<256;++i) {
                out[p][i]=0xff000000U|OfficialPaletteData::presets[p].rgb[i];
                out[p+16][255-i]=out[p][i];
            }
        }
        return out;
    }();
    return tables;
}
}
QVector<QRgb> ThermalPalette::table(const QString &name,bool inverse)
{
    return cachedTables()[paletteIndex(name)+(inverse?16:0)];
}
QColor ThermalPalette::colorAt(const QString &name,double ratio,bool inverse)
{
    return QColor::fromRgb(cachedTables()[paletteIndex(name)+(inverse?16:0)][qRound(qBound(0.0,ratio,1.0)*255)]);
}
