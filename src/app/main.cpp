#include "ApplicationController.h"
#include "core/Logger.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QStandardPaths>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTimer>
int main(int argc,char* argv[]) {
    QApplication app(argc,argv); QCoreApplication::setOrganizationName("RoboMasterTeam"); QCoreApplication::setApplicationName("RMCustomTerminal"); QCoreApplication::setApplicationVersion("0.1.0");
    rm::Logger::install(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/logs");
    QFile style(":/default.qss"); if(style.open(QIODevice::ReadOnly)) app.setStyleSheet(QString::fromUtf8(style.readAll()));
    QCommandLineParser parser; parser.setApplicationDescription(QStringLiteral("RoboMaster 2027 基础版自定义终端")); parser.addHelpOption(); parser.addVersionOption();
    parser.addOptions({{{"c","config"},"Config file","path"},{"local","Use loopback configuration"},{"connect","Connect on startup"},{"hidden","Render without showing a desktop window (verification)"},{"quit-after-ms","Exit after a bounded smoke run","milliseconds"},{"screenshot","Save window screenshot before exit","path"},{"report","Save diagnostic JSON before exit","path"}}); parser.process(app);
    const auto configPath=parser.isSet("config")?parser.value("config"):QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)+"/local.json";
    rm::ApplicationController controller(configPath); if(!parser.isSet("hidden")) controller.window().show();
    if(parser.isSet("local")) controller.localMode();
    if(parser.isSet("connect")) QTimer::singleShot(0,&controller,&rm::ApplicationController::start);
    if(parser.isSet("quit-after-ms")) {
        bool ok=false; const auto duration=parser.value("quit-after-ms").toInt(&ok); if(!ok||duration<100||duration>300000) return 2;
        QTimer::singleShot(duration,&app,[&] {
            if(parser.isSet("screenshot")) {const auto path=parser.value("screenshot");QDir().mkpath(QFileInfo(path).absolutePath());controller.window().grab().save(path);}
            controller.saveReport(parser.value("report")); app.quit();
        });
    }
    return app.exec();
}
