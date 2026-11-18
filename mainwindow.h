#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QImage>     // 用来保存解析后的图像。
#include <QByteArray> // 用来接收下载的二进制数据。
#include <QString>    // 用来传递错误说明。

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void on_readButton_clicked();

    void on_snapshotButton_clicked();

private:
    // 根据本次查询使用的 IP 和相机返回的路径，下载快照文件。
    void downloadSnapshot(const QString &ip, const QString &filePath);
    // 把快照文件转换为灰度图；失败时返回空图像，并填写错误原因。
    QImage decodeRawSnapshot(const QByteArray &data, QString &error);
    Ui::MainWindow *ui;
};
#endif // MAINWINDOW_H
