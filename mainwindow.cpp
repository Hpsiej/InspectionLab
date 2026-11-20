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
#include <QtEndian> // 提供按指定字节序读取整数的函数。
#include <QPixmap> // 用于把 QImage 交给 QLabel 显示。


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





void MainWindow::on_snapshotButton_clicked()
{

    const QString ip = ui->ipEdit->text().trimmed(); // 从输入框读取 IP，并去掉首尾空白。

    const QHostAddress address(ip); // 将字符串解析为网络地址，便于检查格式是否合法。

    if (address.protocol() != QAbstractSocket::IPv4Protocol // 要求输入的是 IPv4。
        || address.toString() != ip) { // 要求使用完整的标准地址写法。
        ui->snapshotStatusLabel->setText(
            tr("请输入有效的 IPv4 地址")); // 将输入错误显示在快照状态标签上。
        return; // 输入无效，结束本次点击处理。
    }

    const QString urlText =
        QStringLiteral("http://%1:10080/isp/snapshot").arg(ip); // 拼接官方快照接口地址。

    const QUrl url(urlText); // 将地址字符串转换为 QUrl 对象。

    QNetworkRequest request(url); // 创建请求，并指定目标地址。

    request.setTransferTimeout(5000); // 连续 5 秒没有数据传输时，让请求超时。

    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::ManualRedirectPolicy); // 不自动跟随服务器返回的跳转地址。

    auto *manager = new QNetworkAccessManager(this); // 创建本次请求的管理器，窗口是它的父对象。

    ui->snapshotButton->setEnabled(false); // 请求期间禁用快照按钮，防止重复申请。

    ui->snapshotStatusLabel->setText(
        tr("正在请求相机生成快照……")); // 显示当前操作状态。

    QNetworkReply *reply = manager->get(request); // 异步发送 GET 请求，并取得响应对象指针。

    connect(reply, &QNetworkReply::finished, // 当请求成功或失败结束时触发回调。
            this, [this, reply, manager,ip]() { // 捕获指针，供稍后执行的回调使用。

                ui->snapshotButton->setEnabled(true); // 请求已结束，恢复按钮。

                manager->deleteLater(); // 安排稍后清理管理器及其拥有的响应对象。

                const int statusCode =
                    reply->attribute(
                             QNetworkRequest::HttpStatusCodeAttribute).toInt(); // 读取服务器返回的 HTTP 状态码。

                if (reply->error() != QNetworkReply::NoError) { // 检查网络连接、超时和 HTTP 错误。
                    ui->snapshotStatusLabel->setText(
                        tr("快照请求失败：%1，HTTP 状态码：%2")
                            .arg(reply->errorString())
                            .arg(statusCode)); // 显示错误原因和状态码，便于排查。
                    return; // 请求失败，不继续解析。
                }

                if (statusCode != 200) { // 检查接口是否返回预期的成功状态。
                    ui->snapshotStatusLabel->setText(
                        tr("快照接口返回非预期状态：%1").arg(statusCode)); // 显示异常状态。
                    return; // 停止处理这次响应。
                }

                const QByteArray body = reply->readAll(); // 读取响应正文；这一步预期得到 JSON，而不是像素。

                QJsonParseError parseError; // 用来记录 JSON 解析是否出现错误。

                const QJsonDocument document =
                    QJsonDocument::fromJson(body, &parseError); // 将原始字节解析成 JSON 文档。

                if (parseError.error != QJsonParseError::NoError) { // 检查 JSON 语法是否正确。
                    ui->snapshotStatusLabel->setText(
                        tr("快照响应解析失败：%1").arg(parseError.errorString())); // 显示解析错误。
                    return; // 无法解析时停止处理。
                }

                if (!document.isObject()) { // 要求 JSON 最外层是对象，即大括号结构。
                    ui->snapshotStatusLabel->setText(
                        tr("快照响应不是预期的 JSON 对象")); // 提示数据结构不正确。
                    return; // 结构不正确，不能继续按字段名读取。
                }

                const QJsonObject object = document.object(); // 取得 JSON 对象，供下面读取字段。

                const QJsonValue pathValue =
                    object.value(QStringLiteral("path")); // 按官方字段名称读取 path 的值。

                if (!pathValue.isString()) { // 确认字段存在且内容确实是字符串。
                    ui->snapshotStatusLabel->setText(
                        tr("快照响应缺少字符串类型的 path 字段")); // 避免把错误数据误当成文件路径。
                    return; // 字段无效，结束处理。
                }

                const QString filePath = pathValue.toString(); // 将 JSON 字符串转换为 QString。

                if (filePath.isEmpty()) { // 路径不能为空。
                    ui->snapshotStatusLabel->setText(
                        tr("相机返回的快照路径为空")); // 提示设备响应不完整。
                    return; // 没有路径就无法进行下一阶段的下载。
                }


                downloadSnapshot(ip, filePath); // 已取得路径，接着下载这份快照。
            }); // 完成信号与回调连接；回调会在请求结束时运行。
}


void MainWindow::downloadSnapshot(const QString &ip, const QString &filePath)
{
    // 相机服务器地址；末尾的 / 表示从服务器根目录开始解析相对路径。
    const QUrl baseUrl(
        QStringLiteral("http://%1:10080/").arg(ip));

    // 将相机返回的路径转换为 URL，再根据服务器地址得到完整下载地址。
    const QUrl downloadUrl = baseUrl.resolved(QUrl(filePath));

    // 确认下载地址有效，并且仍然指向刚才的相机和端口。
    if (!downloadUrl.isValid()
        || downloadUrl.scheme() != baseUrl.scheme()
        || downloadUrl.host() != baseUrl.host()
        || downloadUrl.port() != baseUrl.port()) {
        ui->snapshotStatusLabel->setText(
            tr("相机返回的快照下载地址无效")); // 显示路径异常。
        return; // 地址不正确，不发送下载请求。
    }

    QNetworkRequest request(downloadUrl); // 为文件下载创建新的 HTTP 请求。

    request.setTransferTimeout(5000); // 持续 5 秒没有数据传输时终止等待。

    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::ManualRedirectPolicy); // 不自动跟随跳转。

    auto *manager = new QNetworkAccessManager(this); // 创建本次下载使用的管理器。

    ui->snapshotButton->setEnabled(false); // 下载期间不允许再次申请快照。

    ui->snapshotStatusLabel->setText(
        tr("正在下载快照文件……")); // 告诉用户已进入第二次请求。

    QNetworkReply *reply = manager->get(request); // 发出异步下载请求。

    connect(reply, &QNetworkReply::finished, // 下载成功或失败结束后执行回调。
            this, [this, reply, manager]() { // 捕获回调中需要使用的指针。

                ui->snapshotButton->setEnabled(true); // 下载结束，恢复按钮。

                manager->deleteLater(); // 安排稍后清理管理器及其拥有的响应对象。

                const int statusCode =
                    reply->attribute(
                             QNetworkRequest::HttpStatusCodeAttribute).toInt(); // 读取 HTTP 状态码。

                if (reply->error() != QNetworkReply::NoError) { // 检查连接、超时和服务器错误。
                    ui->snapshotStatusLabel->setText(
                        tr("下载失败：%1，HTTP 状态码：%2")
                            .arg(reply->errorString())
                            .arg(statusCode)); // 显示失败原因。
                    return; // 下载失败，不解析数据。
                }

                if (statusCode != 200) { // 要求返回正常的文件响应。
                    ui->snapshotStatusLabel->setText(
                        tr("下载返回非预期状态：%1").arg(statusCode)); // 显示异常状态码。
                    return; // 停止处理。
                }

                const QByteArray data = reply->readAll(); // 将下载的二进制正文读入内存。

                if (data.size() < 16) { // 官方像素数据从第 16 字节开始，因此至少要有完整文件头。
                    ui->snapshotStatusLabel->setText(
                        tr("文件长度不足：只有 %1 字节").arg(data.size())); // 提示文件头不完整。
                    return; // 避免访问不存在的字节。
                }

                const quint16 width =
                    qFromBigEndian<quint16>(data.constData() + 2); // 从偏移 2 读取两字节大端整数，即宽度。

                const quint16 height =
                    qFromBigEndian<quint16>(data.constData() + 4); // 从偏移 4 读取两字节大端整数，即高度。

                const quint8 depth =
                    static_cast<quint8>(data.at(6)); // 读取第 6 字节，并按无符号数解释。

                const quint8 type =
                    static_cast<quint8>(data.at(7)); // 读取第 7 字节，得到官方使用的类型编号。

                if (width == 0 || height == 0) { // 图像宽、高不能为零。
                    ui->snapshotStatusLabel->setText(
                        tr("文件头中的宽度或高度无效")); // 提示数据不符合预期。
                    return; // 暂停后续处理。
                }

                const QString headerHex =
                    QString::fromLatin1(data.left(16).toHex(' ')); // 将文件头转成可阅读的十六进制文本。

                ui->snapshotStatusLabel->setText(
                    tr("下载完成\n"
                       "文件大小：%1 字节\n"
                       "图像尺寸：%2 × %3\n"
                       "depth：%4\n"
                       "type：%5\n"
                       "文件头：%6")
                        .arg(data.size()) // 填入下载文件的总字节数。
                        .arg(width) // 填入文件头中记录的宽度。
                        .arg(height) // 填入文件头中记录的高度。
                        .arg(static_cast<int>(depth)) // 将单字节数值转换为 int 后显示。
                        .arg(static_cast<int>(type)) // 显示实际图像类型。
                        .arg(headerHex)); // 显示前 16 字节，供核对格式。

                QString decodeError; // 接收解析函数返回的错误说明。

                const QImage image =
                    decodeRawSnapshot(data, decodeError); // 把本次下载的快照转换为灰度图。

                if (image.isNull()) { // 空图像意味着解析失败。
                    ui->imageLabel->clear(); // 清除旧图，避免误以为旧图是本次快照。

                    ui->snapshotStatusLabel->setText(
                        tr("下载成功，但图像解析失败：%1").arg(decodeError)); // 显示具体原因。

                    return; // 结束本次处理。
                }

                const QPixmap pixmap =
                    QPixmap::fromImage(image); // 转换为界面显示使用的图片对象。

                ui->imageLabel->setPixmap(
                    pixmap.scaled(
                        ui->imageLabel->contentsRect().size(), // 按标签的可用区域缩放。
                        Qt::KeepAspectRatio, // 保持宽高比例，不拉伸变形。
                        Qt::SmoothTransformation)); // 使用平滑缩放。

                ui->snapshotStatusLabel->setText(
                    tr("快照显示成功：%1 × %2 像素")
                        .arg(image.width()).arg(image.height())); // 显示原始图像尺寸。


            }); // 回调定义结束。
}

QImage MainWindow::decodeRawSnapshot(const QByteArray &data, QString &error)
{
    error.clear(); // 清除之前的错误信息。

    // 至少要有完整的 16 字节文件头，并检查厂家格式标记。
    if (data.size() < 16 || data.at(0) != 'P' || data.at(1) != '7') {
        error = tr("不是有效的厂家 P7 快照文件"); // 记录失败原因。
        return QImage(); // 返回空图像。
    }

    const int width =
        qFromBigEndian<quint16>(data.constData() + 2); // 从偏移 2 读取大端宽度。

    const int height =
        qFromBigEndian<quint16>(data.constData() + 4); // 从偏移 4 读取大端高度。

    const int depth =
        static_cast<quint8>(data.at(6)); // 读取像素深度字段。

    const int type =
        static_cast<quint8>(data.at(7)); // 读取图像类型字段。

    const quint32 lineSize =
        qFromBigEndian<quint32>(data.constData() + 8); // 此快照的行跨度按大端读取，单位是字节。

    // 当前只解析两字节原始像素，不把其他格式强行当成灰度数据。
    if (width <= 0 || height <= 0 || depth != 2 || type != 0) {
        error = tr("暂不支持此快照格式：%1×%2，depth=%3，type=%4")
                    .arg(width).arg(height).arg(depth).arg(type);
        return QImage(); // 格式不匹配，停止解析。
    }

    if (lineSize < static_cast<quint32>(width * 2)) { // 每行必须放得下全部有效像素。
        error = tr("快照的行跨度无效"); // 文件参数不合理。
        return QImage(); // 避免错误读取。
    }

    const qint64 requiredSize =
        16 + qint64(height - 1) * lineSize + qint64(width) * 2; // 计算读到最后一个像素需要的长度。

    if (qint64(data.size()) < requiredSize) { // 检查文件是否包含完整像素。
        error = tr("快照数据不完整：需要至少 %1 字节，实际 %2 字节")
                    .arg(requiredSize).arg(data.size());
        return QImage(); // 防止越界访问。
    }

    quint16 minimum = 65535; // 初始化最小值，随后不断向下更新。
    quint16 maximum = 0; // 初始化最大值，随后不断向上更新。

    for (int y = 0; y < height; ++y) { // 第一遍扫描每一行。
        const char *row =
            data.constData() + 16 + qint64(y) * lineSize; // 跳过文件头，再找到第 y 行。

        for (int x = 0; x < width; ++x) { // 扫描这一行的有效像素。
            const quint16 value =
                qFromLittleEndian<quint16>(row + x * 2); // 每个像素占两字节，按小端读取。

            minimum = qMin(minimum, value); // 更新整帧最小值。
            maximum = qMax(maximum, value); // 更新整帧最大值。
        }
    }

    QImage image(width, height, QImage::Format_Grayscale8); // 创建每像素一字节的显示图像。

    if (image.isNull()) { // 检查图像内存是否创建成功。
        error = tr("无法分配图像内存"); // 记录错误。
        return QImage(); // 创建失败，不能继续写像素。
    }

    image.fill(0); // 将图像和可能存在的行尾填充初始化为零。

    const int range = int(maximum) - int(minimum); // 计算这一帧原始数值的范围。

    for (int y = 0; y < height; ++y) { // 第二遍扫描，生成显示灰度。
        const char *row =
            data.constData() + 16 + qint64(y) * lineSize; // 找到输入数据的当前行。

        uchar *output = image.scanLine(y); // 找到输出图像的当前行。

        for (int x = 0; x < width; ++x) { // 逐个转换像素。
            const quint16 value =
                qFromLittleEndian<quint16>(row + x * 2); // 读取原始数值。

            const int gray = range == 0
                                 ? 0 // 整帧数值相同时显示黑色，避免除以零。
                                 : (int(value) - int(minimum)) * 255 / range; // 将原始范围映射到 0～255。

            output[x] = static_cast<uchar>(gray); // 写入当前像素的灰度值。
        }
    }

    return image; // 返回拥有独立像素内存的图像。
}
