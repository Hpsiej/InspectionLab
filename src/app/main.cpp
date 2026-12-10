#include "app/application.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication qtApp(argc, argv);
    qtApp.setApplicationName(QStringLiteral("InspectionLab"));
    qtApp.setOrganizationName(QStringLiteral("InspectionLab"));

    Application app;
    app.show();

    return QApplication::exec();
}
\

//git add -A -- InspectionLab.pro src ui