#include "mainwindow.h"
#include "camera/rawframe.h" // 让编译器读取新的完整帧定义。
#include "core/framequeue.h" // 让编译器读取新的队列模板定义。
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    MainWindow w;
    w.show();
    return QApplication::exec();
}
