#ifndef RAWFRAME_H // 防止这个头文件被重复展开。
#define RAWFRAME_H // 定义头文件保护标记。

#include <QByteArray> // 保存一帧原始像素字节。
#include <QSize> // 保存原始图像的宽和高。
#include <QDateTime> // 保存本机接收到完整帧的时间。
#include <QtGlobal> // 提供 quint64 等固定宽度整数类型。
#include <QMetaType> // 让自定义类型可以注册到 Qt 元类型系统。

struct RawFrame // 描述一张完整的原始相机帧。
{
    QByteArray pixels; // 只保存像素，不包含网络包头，每个像素占两个字节。
    QSize size; // 保存原始尺寸，当前相机使用 640×480。
    QDateTime receivedAt; // 保存本机组出完整帧时记录的接收时间。
    quint64 sequence = 0; // 保存软件分配的帧序号，正式接收时从 1 开始递增。
};

Q_DECLARE_METATYPE(RawFrame) // 声明 RawFrame 可以作为 Qt 自定义参数类型。

#endif // RAWFRAME_H
