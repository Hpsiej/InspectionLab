#ifndef HTTPCLIENT_H // 防止头文件重复展开。
#define HTTPCLIENT_H // 定义头文件保护标记。

#include <QObject> // 使用 Qt 父子对象机制管理网络对象。
#include <QUrl> // 表示调用者提供的完整请求地址。

class QNetworkAccessManager; // 前置声明，头文件中只保存它的指针。
class QNetworkReply; // 前置声明，get() 返回响应对象指针。

class HttpClient : public QObject // 封装公共 HTTP 请求设置。
{
public:
    explicit HttpClient(QObject *parent = nullptr); // 创建网络客户端。

    QNetworkReply *get(
        const QUrl &url,       // 调用者提供完整 URL。
        int timeoutMs = 5000); // 默认连续五秒没有数据传输时超时。

private:
    QNetworkAccessManager *m_manager = nullptr; // 同一个客户端复用一个网络管理器。
};

#endif // 结束头文件保护。