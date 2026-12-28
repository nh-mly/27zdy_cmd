#include <QtTest>
#include <QProcess>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QFile>
#include <QDateTime>
#include "network/MqttClient.h"
#include "services/CommandService.h"
#include "protocol/Topics.h"
#include "protocol/MessageCodec.h"
using namespace rm;
class NetworkTests : public QObject {
    Q_OBJECT
private slots:
    void roundtripReconnectAndResubscribe() {
        QTcpServer reserve; QVERIFY(reserve.listen(QHostAddress::LocalHost,0));const auto port=reserve.serverPort();reserve.close();
        QTemporaryDir directory;const auto logPath=directory.filePath("commands.txt");
        QProcess server;server.setProcessChannelMode(QProcess::MergedChannels);
        auto startServer=[&] {
            server.setProgram(QCoreApplication::applicationDirPath()+"/rm_simulator.exe");
            server.setArguments({"--port",QString::number(port),"--command-log",logPath,"--quit-after-ms","25000"});server.start();
        };
        startServer();QVERIFY(server.waitForStarted());
        AppConfig config;config.mode="local";config.mqttHost="127.0.0.1";config.udpBind="127.0.0.1";config.mqttPort=port;config.reconnectMs=500;
        MqttClient mqtt;CommandService commands;StateStore state;commands.configure(config,&state);bool ready=false;quint64 generation=0;int received=0;
        connect(&mqtt,&MqttClient::status,this,[&](bool online,const QString&,quint64 g){ready=online;generation=g;commands.setConnection(online,g);if(!online)state.clear();});
        connect(&mqtt,&MqttClient::message,this,[&](const QString& topic,const QByteArray& bytes){const auto now=QDateTime::currentMSecsSinceEpoch();state.apply(topic,bytes,now);commands.observe(topic,now);if(topic==topics::Game)++received;});
        connect(&commands,&CommandService::publishRequested,&mqtt,&MqttClient::publish);
        mqtt.start(config);QTRY_VERIFY_WITH_TIMEOUT(ready,5000);QTRY_VERIFY_WITH_TIMEOUT(received>0,3000);
        QTRY_VERIFY_WITH_TIMEOUT(commands.access(QDateTime::currentMSecsSinceEpoch()).control,3000);
        QVERIFY(commands.common(1,10));QVERIFY(commands.custom(QByteArray::fromHex("0102ff")));
        auto logs=[&] {QFile f(logPath);if(!f.open(QIODevice::ReadOnly))return QByteArray{};return f.readAll();};
        QTRY_VERIFY_WITH_TIMEOUT(logs().contains("CommonCommand")&&logs().contains("CustomControl"),3000);
        QTRY_COMPARE_WITH_TIMEOUT(state.fields(topics::Logistics).value("remaining_economy").toUInt(),190U,3000);
        QTRY_COMPARE_WITH_TIMEOUT(state.fields(topics::Dynamic).value("remaining_ammo").toUInt(),10U,3000);
        const auto oldGeneration=generation;
        server.kill();QVERIFY(server.waitForFinished());QTRY_VERIFY_WITH_TIMEOUT(!ready,3000);QVERIFY(!commands.common(3,0));
        startServer();QVERIFY(server.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(ready&&generation!=oldGeneration,6000);const int before=received;QTRY_VERIFY_WITH_TIMEOUT(received>before,3000);
        QTRY_VERIFY_WITH_TIMEOUT(commands.access(QDateTime::currentMSecsSinceEpoch()).control,3000);
        QTRY_VERIFY_WITH_TIMEOUT(state.fresh(topics::Logistics,QDateTime::currentMSecsSinceEpoch()),3000);
        rm2027::CommonCommand stale;stale.set_cmd_type(3);stale.set_param(0);mqtt.publish(topics::Common,MessageCodec::encode(stale),oldGeneration);
        QTest::qWait(150);QVERIFY(!logs().contains("KeyboardMouseControl"));
        QVERIFY(commands.common(1,10));QTRY_VERIFY_WITH_TIMEOUT(logs().count("CommonCommand")==2,3000);
        mqtt.stop();QVERIFY(!ready);server.kill();QVERIFY(server.waitForFinished());
    }
    void preparePerformanceReturnsSelectedAttributes() {
        QTcpServer reserve;QVERIFY(reserve.listen(QHostAddress::LocalHost,0));const auto port=reserve.serverPort();reserve.close();
        QProcess server;server.setProcessChannelMode(QProcess::MergedChannels);
        server.start(QCoreApplication::applicationDirPath()+"/rm_simulator.exe",{"--port",QString::number(port),"--scenario","prepare","--quit-after-ms","15000"});QVERIFY(server.waitForStarted());
        AppConfig config;config.mode="local";config.mqttHost="127.0.0.1";config.udpBind="127.0.0.1";config.mqttPort=port;config.reconnectMs=500;
        MqttClient mqtt;CommandService commands;StateStore state;commands.configure(config,&state);bool connected=false;
        connect(&mqtt,&MqttClient::status,this,[&](bool ready,const QString&,quint64 generation){connected=ready;commands.setConnection(ready,generation);if(!ready)state.clear();});
        connect(&mqtt,&MqttClient::message,this,[&](const QString& topic,const QByteArray& bytes){const auto now=QDateTime::currentMSecsSinceEpoch();state.apply(topic,bytes,now);commands.observe(topic,now);});
        connect(&commands,&CommandService::publishRequested,&mqtt,&MqttClient::publish);
        mqtt.start(config);QTRY_VERIFY_WITH_TIMEOUT(commands.access(QDateTime::currentMSecsSinceEpoch()).performance&&connected,5000);
        QVERIFY(commands.performance(2,2));
        QTRY_COMPARE_WITH_TIMEOUT(state.fields(topics::PerformanceSync).value("shooter").toUInt(),2U,3000);
        QCOMPARE(state.fields(topics::PerformanceSync).value("chassis").toUInt(),2U);
        QCOMPARE(state.fields(topics::Static).value("max_health").toUInt(),300U);
        QCOMPARE(state.fields(topics::Static).value("max_heat").toUInt(),230U);
        QCOMPARE(state.fields(topics::Static).value("max_power").toUInt(),90U);
        QCOMPARE(state.fields(topics::Static).value("heat_cooldown_rate").toFloat(),14.0F);
        QVERIFY(!commands.common(1,10));mqtt.stop();server.kill();QVERIFY(server.waitForFinished());
    }
};
QTEST_GUILESS_MAIN(NetworkTests)
#include "NetworkTests.moc"
