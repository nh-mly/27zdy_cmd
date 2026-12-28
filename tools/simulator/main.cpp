// Loopback-only developer fixture, not a production MQTT broker.
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QSet>
#include <QFile>
#include <QtEndian>
#include <QDebug>
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include "rm2027.pb.h"
#include <algorithm>
#include <memory>
#include <vector>
static QByteArray be16(quint16 n) { QByteArray b(2,0);qToBigEndian(n,reinterpret_cast<uchar*>(b.data()));return b; }
static QByteArray mqttPacket(quint8 type,const QByteArray& body) {
    QByteArray header(1,static_cast<char>(type));quint32 size=static_cast<quint32>(body.size());
    do {quint8 digit=size%128;size/=128;if(size)digit|=128;header.append(static_cast<char>(digit));}while(size);return header+body;
}
struct Client {QByteArray pending;QSet<QString> subscriptions;bool connected=false;};
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);QCommandLineParser parser;parser.addHelpOption();
    parser.addOptions({{"port","MQTT loopback port","port","3333"},{"udp-port","UDP destination port","port","3334"},{"video","Annex-B HEVC file with AUDs","path"},{"quit-after-ms","Stop after duration","ms","0"},{"command-log","Write received command topics","path"}});parser.process(app);
    QTcpServer server;QUdpSocket udp;QElapsedTimer clock;clock.start();
    const int port=parser.value("port").toInt(),udpPort=parser.value("udp-port").toInt();
    if(port<1||port>65535||udpPort<1||udpPort>65535||!server.listen(QHostAddress::LocalHost,static_cast<quint16>(port))) {qCritical()<<"Simulator bind failed";return 1;}
    QHash<QTcpSocket*,std::shared_ptr<Client>> clients;
    auto publish=[&](const QString& topic,const google::protobuf::Message& m) {
        const auto name=topic.toUtf8(),body=be16(static_cast<quint16>(name.size()))+name+rm::MessageCodec::encode(m);
        for(auto it=clients.cbegin();it!=clients.cend();++it)if(it.value()->connected&&it.value()->subscriptions.contains(topic)&&it.key()->bytesToWrite()<1024*1024)it.key()->write(mqttPacket(0x30,body));
    };
    QObject::connect(&server,&QTcpServer::newConnection,&app,[&] {
        while(server.hasPendingConnections()) {
            auto* s=server.nextPendingConnection();auto c=std::make_shared<Client>();clients[s]=c;
            QObject::connect(s,&QTcpSocket::disconnected,&app,[&,s]{clients.remove(s);s->deleteLater();});
            QObject::connect(s,&QTcpSocket::readyRead,&app,[&,s,c] {
                c->pending+=s->readAll();if(c->pending.size()>1024*1024){s->abort();return;}
                while(c->pending.size()>=2) {
                    int index=1,mult=1,remaining=0;quint8 digit=0;bool complete=false;
                    for(int i=0;i<4&&index<c->pending.size();++i){digit=static_cast<quint8>(c->pending[index++]);remaining+=(digit&127)*mult;mult*=128;if(!(digit&128)){complete=true;break;}}
                    if(!complete){if(index>=5)s->abort();return;}if(remaining>1024*1024){s->abort();return;}
                    if(c->pending.size()<index+remaining)return;
                    const auto type=static_cast<quint8>(c->pending[0]);const auto body=c->pending.mid(index,remaining);c->pending.remove(0,index+remaining);
                    if((type>>4)==1) {if(body.size()<12){s->abort();return;}c->connected=true;s->write(QByteArray::fromHex("20020000"));}
                    else if((type>>4)==8&&c->connected) {
                        if(body.size()<5){s->abort();return;}QByteArray ack=body.left(2);int p=2;
                        while(p+2<=body.size()) {const auto len=qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(body.constData()+p));p+=2;if(p+len+1>body.size()){s->abort();return;}c->subscriptions.insert(QString::fromUtf8(body.mid(p,len)));p+=len;ack.append(static_cast<char>(qMin(1,static_cast<int>(static_cast<quint8>(body[p++])))));}
                        s->write(mqttPacket(0x90,ack));
                    } else if((type>>4)==3&&c->connected) {
                        if(body.size()<2){s->abort();return;}const auto len=qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(body.constData()));if(body.size()<2+len){s->abort();return;}
                        const auto topic=QString::fromUtf8(body.mid(2,len));int payload=2+len;const int qos=(type>>1)&3;
                        if(qos==1){if(body.size()<payload+2){s->abort();return;}s->write(mqttPacket(0x40,body.mid(payload,2)));payload+=2;}
                        QString error;auto decoded=rm::MessageCodec::decode(topic,body.mid(payload),&error);
                        if(!decoded){qWarning()<<error;continue;}
                        qInfo().noquote()<<"RECEIVED"<<topic<<decoded->ShortDebugString().c_str();
                        if(parser.isSet("command-log")){QFile f(parser.value("command-log"));if(f.open(QIODevice::Append))f.write((topic+"\n").toUtf8());}
                    } else if((type>>4)==12)s->write(QByteArray::fromHex("d000"));
                    else if((type>>4)==14){s->disconnectFromHost();return;}
                }
            });
        }
    });
    QTimer telemetry;telemetry.setInterval(100);int tick=0;
    QObject::connect(&telemetry,&QTimer::timeout,&app,[&] {
        ++tick;rm2027::RobotDynamicStatus d;d.set_current_health(350);d.set_current_heat(static_cast<float>((tick%100)*1.5));d.set_remaining_ammo(180);d.set_can_remote_heal(true);d.set_can_remote_ammo(true);publish(rm::topics::Dynamic,d);
        if(tick%2==0){rm2027::GameStatus g;g.set_current_round(1);g.set_total_rounds(3);g.set_current_stage(4);g.set_stage_countdown_sec(qMax(0,420-static_cast<int>(clock.elapsed()/1000)));g.set_is_paused(false);g.set_game_result(255);g.set_end_reason(255);publish(rm::topics::Game,g);}
        if(tick%10==0){rm2027::RobotStaticStatus s;s.set_robot_id(3);s.set_connection_state(1);s.set_alive_state(1);s.set_max_health(400);s.set_max_heat(200);publish(rm::topics::Static,s);rm2027::GlobalLogisticsStatus l;l.set_remaining_economy(600);publish(rm::topics::Logistics,l);rm2027::RobotRespawnStatus r;r.set_is_pending_respawn(false);publish(rm::topics::Respawn,r);rm2027::RobotPerformanceSelectionSync p;p.set_shooter(1);p.set_chassis(2);publish(rm::topics::PerformanceSync,p);}
    });telemetry.start();
    QList<QByteArray> frames;QTimer videoTimer;quint16 frameId=65530;qsizetype frameIndex=0;
    if(parser.isSet("video")) {
        QFile f(parser.value("video"));if(!f.open(QIODevice::ReadOnly)||f.size()>64*1024*1024){qCritical()<<"Invalid fixture video";return 2;}const auto bytes=f.readAll();QList<qsizetype> aud;
        for(qsizetype i=0;i+5<bytes.size();){qsizetype prefix=0;if(bytes[i]==0&&bytes[i+1]==0&&bytes[i+2]==0&&bytes[i+3]==1)prefix=4;else if(bytes[i]==0&&bytes[i+1]==0&&bytes[i+2]==1)prefix=3;
            if(prefix){if(((static_cast<quint8>(bytes[i+prefix])>>1)&63)==35)aud.push_back(i);i+=prefix+2;}else ++i;}
        if(aud.isEmpty()){qCritical()<<"HEVC fixture requires AUD NAL units";return 2;}
        for(qsizetype i=0;i<aud.size();++i){const auto start=i==0?0:aud[i],end=i+1<aud.size()?aud[i+1]:bytes.size();frames.push_back(bytes.mid(start,end-start));}
        videoTimer.setInterval(16);videoTimer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&videoTimer,&QTimer::timeout,&app,[&] {
            const auto& frame=frames[frameIndex++%frames.size()];const int chunk=1392;const int count=(static_cast<int>(frame.size())+chunk-1)/chunk;
            for(int i=0;i<count;++i){QByteArray p(8,0);auto* b=reinterpret_cast<uchar*>(p.data());qToBigEndian(frameId,b);qToBigEndian(static_cast<quint16>(i),b+2);qToBigEndian(static_cast<quint32>(frame.size()),b+4);p+=frame.mid(i*chunk,chunk);udp.writeDatagram(p,QHostAddress::LocalHost,static_cast<quint16>(udpPort));}++frameId;
        });videoTimer.start();
    }
    const auto duration=parser.value("quit-after-ms").toInt();if(duration>0)QTimer::singleShot(duration,&app,&QCoreApplication::quit);
    qInfo()<<"Loopback simulator listening on"<<port<<"video frames"<<frames.size();return app.exec();
}
