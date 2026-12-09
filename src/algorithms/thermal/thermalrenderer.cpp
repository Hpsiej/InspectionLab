#include "algorithms/thermal/thermalrenderer.h"
#include "algorithms/thermal/temperatureconverter.h"
#include "algorithms/thermal/thermalpalette.h"
#include <QtEndian>  // qFromLittleEndian
#include <utility>   // std::move

constexpr quint64 MaxFrameBytes = 32ULL * 1024 * 1024;

RenderResult resultFor(const RenderRequest &req)
{
    RenderResult result;
    result.streamId = req.frame.streamId;
    result.sequence = req.frame.sequence;
    result.previewEpoch = req.previewEpoch;
    result.displayRevision = req.displayRevision;
    return result;
}

RenderResult RenderResult::success(const RenderRequest &req, QImage image)
{
    RenderResult result = resultFor(req);
    result.ok = true;
    result.image = std::move(image);
    return result;
}

RenderResult RenderResult::failure(const RenderRequest &req, QString message)
{
    RenderResult result = resultFor(req);  // ok 默认是 false
    result.error = std::move(message);
    return result;
}

RenderResult ThermalRenderer::render(const RenderRequest &req)
{
    const RawFrame &frame = req.frame;

    // 先确认宽、高、缓冲和有效字节数相互匹配。
    if (!frame.isValid()) {
        return RenderResult::failure(req, QStringLiteral("RAW 帧无效或长度不匹配"));
    }

    // 保留现有预览的 32 MiB 输入上限，之后才遍历内存、分配输出图像。
    if (frame.buffer->size() > MaxFrameBytes) {
        return RenderResult::failure(req, QStringLiteral("RAW 帧超过大小上限"));
    }

    const int width = frame.size.width();
    const int height = frame.size.height();
    const int pixelCount = width * height;  // 上限检查后，像素数能放进 int
    const uchar *raw = frame.constBytes();

    const QVector<QRgb> colors = ThermalPalette::table(req.paletteKey);
    if (colors.size() < 256) {
        return RenderResult::failure(req, QStringLiteral("调色板数据长度无效"));
    }
    const QRgb *colorTable = colors.constData();

    QImage image(width, height, QImage::Format_RGB32);
    if (image.isNull()) {
        return RenderResult::failure(req, QStringLiteral("预览图像内存分配失败"));
    }

    if (req.temperatureLut && req.temperatureLut->isValid()) {
        const TemperatureLut &lut = *req.temperatureLut;
        const TemperatureRange range = TemperatureConverter::scanFrameRange(frame, lut);

        for (int row = 0; row < height; ++row) {
            const uchar *input = raw + row * width * 2;
            auto *output = reinterpret_cast<QRgb *>(image.scanLine(row));

            for (int col = 0; col < width; ++col) {
                const quint16 ad = qFromLittleEndian<quint16>(input + col * 2);
                const float celsius = lut.toCelsius(ad);
                const int index = TemperatureConverter::mapCelsiusToPaletteIndex(
                    celsius, range.minCelsius, range.maxCelsius);
                output[col] = colorTable[index];
            }
        }

        RenderResult result = RenderResult::success(req, std::move(image));
        result.temperatureRange = range;
        return result;
    }

    // 尚未拿到温度标定表时，回退到原始 16 位 AD 极值拉伸显示。
    int minimum = 65535;
    int maximum = 0;

    for (int i = 0; i < pixelCount; ++i) {
        const int value = qFromLittleEndian<quint16>(raw + i * 2);
        minimum = qMin(minimum, value);
        maximum = qMax(maximum, value);
    }

    const int range = qMax(1, maximum - minimum);
    for (int row = 0; row < height; ++row) {
        const uchar *input = raw + row * width * 2;
        auto *output = reinterpret_cast<QRgb *>(image.scanLine(row));

        for (int col = 0; col < width; ++col) {
            const int value = qFromLittleEndian<quint16>(input + col * 2);
            const int index = (value - minimum) * 255 / range;
            output[col] = colorTable[index];
        }
    }

    return RenderResult::success(req, std::move(image));
}

