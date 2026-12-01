#ifndef CAMERAENDPOINTS_H // 防止本头文件被重复展开。
#define CAMERAENDPOINTS_H // 定义头文件保护标记。

#include <QtGlobal> // 提供 quint16 等 Qt 基础类型。

namespace CameraEndpoints { // 集中保存相机接口地址，不负责发送请求。

struct Endpoint // 描述一个相机接口的端口和路径。
{
    quint16 port; // 保存 HTTP 服务端口。
    const char *path; // 保存接口路径，不包含相机 IP。
};

inline constexpr Endpoint RawVideo{
    10081, "/video/raw"}; // 当前使用的 RAW 视频接口。

} // 结束 CameraEndpoints 命名空间。


#endif // 结束头文件保护。

