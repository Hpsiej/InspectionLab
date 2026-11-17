#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QHostAddress>          // 提供 IP 地址解析与检查功能。
#include <QUrl>                  // 表示网址，例如 http://192.168.1.100:10080/sensor/dimension。
#include <QNetworkAccessManager> // 负责发送 HTTP 请求。
#include <QNetworkRequest>       // 保存请求地址、超时等请求设置。
#include <QNetworkReply>         // 表示一次请求的响应，提供返回数据和错误信息。
#include <QByteArray>            // 保存网络返回的原始字节。
#include <QJsonDocument>         // 将 JSON 文本解析为 Qt 可以访问的数据。
#include <QJsonObject>           // 表示 JSON 对象，通过字段名称读取值。
#include <QJsonValue>            // 表示 JSON 中的一个值，例如 w 对应的数字。
#include <QJsonParseError>       // 保存 JSON 解析过程中出现的错误。


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    ui->ipEdit->setInputMask(QStringLiteral("900.900.900.900;_")); // 设置 IP 输入格式；下划线表示尚未输入的位置。

}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::on_readButton_clicked()
{
    const QString ip = ui->ipEdit->text().trimmed(); // 获取输入框文字，去除首尾空白，存入只读变量 ip。
    const QHostAddress address(ip); // 尝试把 ip 字符串解析为网络地址，供下面检查。
    if (address.protocol() != QAbstractSocket::IPv4Protocol // 检查解析结果是否为 IPv4 地址。
        || address.toString() != ip) { // 检查是否使用完整、规范的写法，避免缩写或前导零。
        ui->resultLabel->setText(
            tr("请输入有效的 IPv4 地址，例如 192.168.1.100")); // 在标签上提示输入错误。
        return; // 立即退出本次槽函数，不再发送请求。
    }
    const QString urlText =
        QStringLiteral("http://%1:10080/sensor/dimension").arg(ip); // 用实际 IP 替换 %1，生成接口网址。
    const QUrl url(urlText); // 把网址字符串转换为 Qt 网络模块使用的 QUrl 对象。
    QNetworkRequest request(url); // 创建请求对象，指定这次要访问的网址
    request.setTransferTimeout(5000); // 将无数据传输的超时时间设为 5000 毫秒，避免一直等待。

    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::ManualRedirectPolicy); // 如果服务器要求跳转，不自动访问其他地址。
    auto *manager = new QNetworkAccessManager(this); // 创建网络管理器，this 让窗口负责其生命周期。

    ui->readButton->setEnabled(false); // 暂时禁用按钮，防止一次请求尚未结束又重复点击。

    ui->resultLabel->setText(
        tr("正在查询 %1……").arg(ip)); // 告诉用户请求已经开始。

    QNetworkReply *reply = manager->get(request); // 发起 HTTP GET 请求，并取得代表此次响应的指针。

    connect(reply, &QNetworkReply::finished, // 监听 reply 的 finished 信号：成功或失败结束时都会发出。
            this, [this, reply, manager]() { // 窗口仍存在时执行回调，并让回调能访问这三个指针。

                ui->readButton->setEnabled(true); // 请求已经结束，恢复按钮，允许再次查询。

                manager->deleteLater(); // 安排稍后销毁管理器及其拥有的 reply；当前回调中仍可读取 reply。

                const int statusCode =
                    reply->attribute(
                             QNetworkRequest::HttpStatusCodeAttribute).toInt(); // 取得 HTTP 状态码；正常成功通常为 200。

                if (statusCode == 401) { // 401 表示设备要求身份验证，当前无认证请求未被接受。
                    ui->resultLabel->setText(
                        tr("设备要求身份验证，请确认该接口是否允许免登录访问")); // 显示真实原因。
                    return; // 退出回调，不继续解析错误响应。
                }

                if (reply->error() != QNetworkReply::NoError) { // 检查连接失败、超时等网络请求错误。
                    ui->resultLabel->setText(
                        tr("查询失败：%1").arg(reply->errorString())); // errorString() 返回可读的错误说明。
                    return; // 请求失败，停止处理。
                }

                if (statusCode != 200) { // 即使没有网络错误，也检查接口是否返回预期状态码。
                    ui->resultLabel->setText(
                        tr("接口返回异常，HTTP 状态码：%1").arg(statusCode)); // 显示服务器实际返回的状态码。
                    return; // 响应状态不符合预期，不继续读取尺寸。
                }

                const QByteArray body = reply->readAll(); // 读取完整响应正文，保存为原始字节数组。

                QJsonParseError parseError; // 创建一个变量，用来接收 JSON 解析错误。

                const QJsonDocument document =
                    QJsonDocument::fromJson(body, &parseError); // 解析响应正文，并把解析结果或错误写入相应对象。

                if (parseError.error != QJsonParseError::NoError) { // 判断正文是否符合 JSON 语法。
                    ui->resultLabel->setText(
                        tr("JSON 解析失败：%1").arg(parseError.errorString())); // 显示具体解析错误。
                    return; // 无法解析，结束处理。
                }

                if (!document.isObject()) { // 检查 JSON 最外层是不是对象，即由大括号包围的数据。
                    ui->resultLabel->setText(
                        tr("返回的数据格式不符：预期为 JSON 对象")); // 提示实际结构与接口预期不同。
                    return; // 数据结构不符合要求，不继续取字段。
                }

                const QJsonObject object = document.object(); // 取得 JSON 对象，以便按字段名查找数据。

                const int width =
                    object.value(QStringLiteral("w")).toInt(); // 读取 w 字段并转成整数，表示图像宽度。

                const int height =
                    object.value(QStringLiteral("h")).toInt(); // 读取 h 字段并转成整数，表示图像高度。

                if (width <= 0 || height <= 0) { // 宽、高必须为正数；字段缺失或无法转为整数时默认得到 0。
                    ui->resultLabel->setText(
                        tr("返回数据中的 w、h 缺失或尺寸无效")); // 告诉用户不能把这份数据当作有效尺寸。
                    return; // 结束处理，避免显示错误尺寸。
                }

                ui->resultLabel->setText(
                    tr("图像尺寸：%1 × %2 像素").arg(width).arg(height)); // 依次替换两个占位符，显示实际宽、高。
            }); // 完成信号与回调的连接；回调会在请求结束后执行。
}




