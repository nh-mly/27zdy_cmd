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
struct Client {QByteArray pending;QSet<QString> subscriptions;bool connected=false;int robotId=3;};
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);QCommandLineParser parser;parser.addHelpOption();
    parser.addOptions({{"port","MQTT loopback port","port","3333"},{"udp-port","UDP destination port","port","3334"},{"video","Annex-B HEVC file with AUDs","path"},{"quit-after-ms","Stop after duration","ms","0"},{"command-log","Write received command topics","path"},{"competition","rmul3v3 or rmul1v1","name","rmul3v3"},{"scenario","normal/countdown/yellow/red/overheat/offline/respawn/prepare","name","normal"}});parser.process(app);
    const auto competition=parser.value("competition"),scenario=parser.value("scenario");
    if(competition!="rmul3v3"&&competition!="rmul1v1"){qCritical()<<"Invalid competition";return 2;}
    if(!QStringList{"normal","countdown","yellow","red","overheat","offline","respawn","prepare"}.contains(scenario)){qCritical()<<"Invalid scenario";return 2;}
    QHash<int,int> shooters,chassis;QHash<int,quint32> ammunition;quint32 economy=200;
    QTcpServer server;QUdpSocket udp;QElapsedTimer clock;clock.start();
    const int port=parser.value("port").toInt(),udpPort=parser.value("udp-port").toInt();
    if(port<1||port>65535||udpPort<1||udpPort>65535||!server.listen(QHostAddress::LocalHost,static_cast<quint16>(port))) {qCritical()<<"Simulator bind failed";return 1;}
    QHash<QTcpSocket*,std::shared_ptr<Client>> clients;
    auto publish=[&](const QString& topic,const google::protobuf::Message& m,int recipient=0) {
        const auto name=topic.toUtf8(),body=be16(static_cast<quint16>(name.size()))+name+rm::MessageCodec::encode(m);
        for(auto it=clients.cbegin();it!=clients.cend();++it)if(it.value()->connected&&(!recipient||it.value()->robotId==recipient)&&it.value()->subscriptions.contains(topic)&&it.key()->bytesToWrite()<1024*1024)it.key()->write(mqttPacket(0x30,body));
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
                    if((type>>4)==1) {if(body.size()<12){s->abort();return;}const auto* b=reinterpret_cast<const uchar*>(body.constData());
                        const int protocolLength=qFromBigEndian<quint16>(b);int idOffset=2+protocolLength+4;
                        if(idOffset+2>body.size()){s->abort();return;}const int idLength=qFromBigEndian<quint16>(b+idOffset);idOffset+=2;
                        if(idOffset+idLength>body.size()){s->abort();return;}bool validId=false;c->robotId=QString::fromUtf8(body.mid(idOffset,idLength)).toInt(&validId);
                        const int base=c->robotId%100;if(!validId||(base!=1&&base!=3&&base!=7)||(competition=="rmul1v1"&&base!=3)){s->write(QByteArray::fromHex("20020002"));s->disconnectFromHost();return;}
                        c->connected=true;s->write(QByteArray::fromHex("20020000"));}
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
                        // Minimal fixture business: selection only in prepare; exchange only during play.
                        if(topic==rm::topics::Performance&&scenario=="prepare"&&competition=="rmul3v3"&&c->robotId%100==3){
                            const auto& m=static_cast<const rm2027::RobotPerformanceSelectionCommand&>(*decoded);
                            if(m.shooter()>=1&&m.shooter()<=2&&m.chassis()>=1&&m.chassis()<=2){shooters[c->robotId]=m.shooter();chassis[c->robotId]=m.chassis();}
                        }
                        if(topic==rm::topics::Common&&competition=="rmul3v3"&&scenario=="normal"){
                            const auto& m=static_cast<const rm2027::CommonCommand&>(*decoded);const auto cost=m.cmd_type()==1?quint64(m.param()):quint64(m.param())*10;
                            const bool allowed=(c->robotId%100==3&&m.cmd_type()==1&&m.param()>0&&m.param()%10==0)||(c->robotId%100==1&&m.cmd_type()==2&&m.param()>0);
                            if(allowed&&cost<=economy){economy-=static_cast<quint32>(cost);ammunition[c->robotId]+=m.param();}
                        }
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
        ++tick;const qint64 elapsed=clock.elapsed();const bool duel=competition=="rmul1v1";
        const int stage=scenario=="prepare"?1:((scenario=="countdown"&&elapsed<5000)?3:4);
        const bool penaltyActive=elapsed>=1000&&elapsed<8000;
        const bool dead=scenario=="red"&&elapsed>=1000;
        const bool respawning=scenario=="respawn"&&elapsed<5000;
        QSet<int> identities;for(const auto& client:clients)if(client->connected)identities.insert(client->robotId);
        for(int id:identities){const int base=id%100;
            const int shooter=shooters.value(id,1),drive=chassis.value(id,1);
            const int maxHealth=duel?200:(base==1?100:(base==7?400:(drive==1?350:300)));
            const int maxHeat=duel?80:(base==1?0:(base==7?260:(shooter==1?88:230)));
            const bool hot=scenario=="overheat"&&penaltyActive;
            const bool offline=scenario=="offline"&&elapsed>=1000;
            rm2027::RobotDynamicStatus d;d.set_current_health(dead||respawning?0:(scenario=="respawn"?maxHealth/5:maxHealth));d.set_current_heat(hot?maxHeat+20:(scenario=="overheat"||maxHeat==0?0:float((tick%30)*0.7)));
            d.set_remaining_ammo(ammunition.value(id,duel?200:(base==7?750:0)));d.set_current_buffer_energy(60);d.set_can_remote_heal(false);d.set_can_remote_ammo(false);publish(rm::topics::Dynamic,d,id);
            if(tick%2==0){rm2027::GameStatus g;g.set_current_round(1);g.set_total_rounds(3);g.set_current_stage(stage);g.set_stage_countdown_sec(stage==1?(duel?120:180):(stage==3?qMax(0,5-int(elapsed/1000)):qMax(0,(duel?120:300)-int(elapsed/1000))));g.set_is_paused(false);g.set_game_result(255);g.set_end_reason(255);publish(rm::topics::Game,g,id);}
            if(tick%10==0){
                rm2027::RobotStaticStatus st;st.set_robot_id(id);st.set_connection_state(offline?0:1);st.set_field_state(0);st.set_alive_state(dead||respawning?2:1);st.set_max_health(maxHealth);st.set_max_heat(maxHeat);st.set_max_power(duel?120:(base==1?50:(base==7?100:(drive==1?75:90))));st.set_heat_cooldown_rate(duel?12:(base==1?0:(base==7?30:(shooter==1?24:14))));publish(rm::topics::Static,st,id);
                rm2027::GlobalLogisticsStatus l;l.set_remaining_economy(economy);publish(rm::topics::Logistics,l,id);
                rm2027::RobotRespawnStatus r;r.set_is_pending_respawn(respawning);r.set_total_respawn_progress(5);r.set_current_respawn_progress(qMin(5,int(elapsed/1000)));r.set_can_pay_for_respawn(false);publish(rm::topics::Respawn,r,id);
                rm2027::RobotPerformanceSelectionSync ps;if(base==3&&!duel){ps.set_shooter(shooter);ps.set_chassis(drive);}publish(rm::topics::PerformanceSync,ps,id);
                rm2027::RobotModuleStatus m;m.set_main_controller(offline?0:1);m.set_power_manager(1);m.set_rfid(1);m.set_armor(1);m.set_capacitor(1);m.set_video_transmission(1);if(base==1){m.set_big_shooter(1);m.set_modular_42mm(0);}else m.set_small_shooter(1);publish(rm::topics::Modules,m,id);
                if(!duel){rm2027::GlobalUnitStatus u;u.set_total_cp_ally(qMax(0,600-int(elapsed/2000)));u.set_total_cp_enemy(qMax(0,600-int(elapsed/1000)));for(int hp:{100,350,0,400,100,350,0,400})u.add_robot_health(hp);publish(rm::topics::Global,u,id);}
                if(elapsed>=1000&&(scenario=="yellow"||scenario=="red"||scenario=="overheat")){
                    rm2027::PenaltyInfo p;p.set_penalty_type(scenario=="yellow"?1:(scenario=="red"?3:5));p.set_total_penalty_num(1);p.set_penalty_effect_sec(scenario=="yellow"?5:0);publish(rm::topics::Penalty,p,id);
                }
            }
        }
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
            if((scenario=="red"&&clock.elapsed()>=1000)||(scenario=="overheat"&&clock.elapsed()>=1000&&clock.elapsed()<8000))return;
            const auto& frame=frames[frameIndex++%frames.size()];const int chunk=1392;const int count=(static_cast<int>(frame.size())+chunk-1)/chunk;
            for(int i=0;i<count;++i){QByteArray p(8,0);auto* b=reinterpret_cast<uchar*>(p.data());qToBigEndian(frameId,b);qToBigEndian(static_cast<quint16>(i),b+2);qToBigEndian(static_cast<quint32>(frame.size()),b+4);p+=frame.mid(i*chunk,chunk);udp.writeDatagram(p,QHostAddress::LocalHost,static_cast<quint16>(udpPort));}++frameId;
        });videoTimer.start();
    }
    const auto duration=parser.value("quit-after-ms").toInt();if(duration>0)QTimer::singleShot(duration,&app,&QCoreApplication::quit);
    qInfo()<<"Loopback simulator listening on"<<port<<"video frames"<<frames.size();return app.exec();
}
