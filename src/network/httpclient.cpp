#include "httpclient.h" // 引入本类声明。
#include <QNetworkAccessManager> // 提供发送 HTTP 请求的方法。
#include <QNetworkRequest> // 设置请求地址、超时和请求策略。
#include <QNetworkReply> // 表示异步请求的响应。

HttpClient::HttpClient(QObject *parent)
    : QObject(parent) // 建立可选的父子关系。
    , m_manager(new QNetworkAccessManager(this)) // 创建管理器，由当前对象负责销毁。
{
    // 网络管理器创建一次，后续请求重复使用。
}

QNetworkReply *HttpClient::get(const QUrl &url, int timeoutMs)
{
    QNetworkRequest request(url); // 使用传入的完整地址建立请求。

    request.setTransferTimeout(
        timeoutMs); // 设置无数据传输的超时，不是限制整条视频连接的总时长。

    request.setAttribute(
        QNetworkRequest::CacheLoadControlAttribute,
        QNetworkRequest::AlwaysNetwork); // 获取服务端当前数据，不使用缓存响应。

    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::ManualRedirectPolicy); // 将重定向交给调用者判断。

    return m_manager->get(request); // 发出请求，立即返回响应对象，不等待下载结束。
}