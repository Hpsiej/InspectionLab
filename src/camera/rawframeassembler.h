#ifndef RAWFRAMEASSEMBLER_H
#define RAWFRAMEASSEMBLER_H
#include <QByteArray>
#include <QSize>
#include <QString>
#include <QtEndian> // 提供按指定字节序读取整数的函数。
#include <functional> // 提供 std::function，用来接收调用者传入的处理动作。

class RawFrameAssembler
{
public:
    RawFrameAssembler();
    using FrameHandler =
        std::function<void(const QByteArray &)>; // 定义一种函数类型：接收一帧数据，不返回结果。

    bool reset(QSize size);   // 开始一条新连接：清理旧状态，再按尺寸计算帧长。
    bool append(
        const QByteArray &chunk,       // 本次收到的网络字节。
        QString &error,               // 解析失败时，通过引用填写错误说明。
        const FrameHandler &onFrame); // 每拼出一帧，就调用这个处理动作。



private:
    QByteArray m_pending;     // 尚未拆完的网络包，里面可能还有包头。
    QByteArray m_pixels;      // 已经去掉包头、正在积累的像素。

    int m_frameBytes = 0;     // 完整一帧需要多少字节；0 表示还没配置。
};

#endif // RAWFRAMEASSEMBLER_H
