#include <QtTest>
#include <QtEndian>
#include <QDateTime>
#include "video/FrameAssembler.h"
#include "video/HevcDecoder.h"
#include "core/StateStore.h"
#include "core/AppConfig.h"
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include "services/CommandService.h"
using namespace rm;
static QByteArray packet(quint16 id,quint16 index,quint32 total,const QByteArray& data) {
    QByteArray b(8,0); auto* p=reinterpret_cast<uchar*>(b.data());qToBigEndian(id,p);qToBigEndian(index,p+2);qToBigEndian(total,p+4);return b+data;
}
class CoreTests:public QObject {
    Q_OBJECT
private slots:
    void reorderedAndDuplicate() {
        FrameAssembler a; QVERIFY(!a.push(packet(1,1,6,"def"),0));QVERIFY(!a.push(packet(1,1,6,"def"),1));
        QCOMPARE(a.bufferedBytes(),3);auto f=a.push(packet(1,0,6,"abc"),2);QVERIFY(f);QCOMPARE(f->bytes,QByteArray("abcdef"));QCOMPARE(a.bufferedBytes(),0);
        QVERIFY(!a.push(packet(1,0,6,"abc"),3));
    }
    void lossTimeoutAndWrap() {
        FrameAssembler a(100);auto first=a.push(packet(65535,0,1,"a"),0);QVERIFY(first);
        auto second=a.push(packet(0,0,1,"b"),1);QVERIFY(second);QVERIFY(!second->discontinuity);
        QVERIFY(!a.push(packet(65535,0,1,"a"),2));QVERIFY(!a.push(packet(1,0,2,"c"),3));QVERIFY(a.expire(104));
        QCOMPARE(a.bufferedBytes(),0);auto next=a.push(packet(2,0,1,"d"),105);QVERIFY(next);QVERIFY(next->discontinuity);
    }
    void invalidPacketsAndMemoryBound() {
        FrameAssembler a;QVERIFY(!a.push("short",0));QVERIFY(!a.push(packet(1,0,9000000,"a"),0));
        QVERIFY(!a.push(packet(1,3,3,"a"),0));
        for(int i=1;i<=30;++i) a.push(packet(static_cast<quint16>(i),0,100,"abc"),i);
        QVERIFY(a.bufferedBytes()<=24);QVERIFY(a.dropped()>0);
    }
    void conflictingDuplicateAndMissingIndex() {
        FrameAssembler a;QVERIFY(!a.push(packet(1,0,6,"abc"),0));QVERIFY(!a.push(packet(1,0,6,"xyz"),1));QCOMPARE(a.bufferedBytes(),0);
        QVERIFY(!a.push(packet(2,1,3,"abc"),2));QCOMPARE(a.bufferedBytes(),0);
    }
    void protobufPresenceAnd2027Fields() {
        rm2027::GameStatus g;g.set_current_stage(0);g.set_game_result(255);g.set_end_reason(255);
        const auto bytes=MessageCodec::encode(g);auto m=MessageCodec::decode(topics::Game,bytes);QVERIFY(m);
        const auto& result=static_cast<const rm2027::GameStatus&>(*m);QVERIFY(result.has_current_stage());QVERIFY(!result.has_is_paused());QCOMPARE(result.game_result(),255U);QCOMPARE(result.end_reason(),255U);
        QString error;QVERIFY(!MessageCodec::decode(topics::Game,QByteArray::fromHex("80"),&error));QVERIFY(!error.isEmpty());
    }
    void stateUnknownZeroAndStale() {
        StateStore state;QVERIFY(!state.fresh(topics::Dynamic,100));QVERIFY(state.fields(topics::Dynamic).isEmpty());
        rm2027::RobotDynamicStatus d;d.set_current_health(0);QVERIFY(state.apply(topics::Dynamic,MessageCodec::encode(d),100));
        QVERIFY(state.fields(topics::Dynamic).contains("current_health"));QVERIFY(!state.fields(topics::Dynamic).contains("remaining_ammo"));
        QCOMPARE(state.fields(topics::Dynamic).value("current_health").toUInt(),0U);QVERIFY(state.fresh(topics::Dynamic,200));QVERIFY(!state.fresh(topics::Dynamic,1700));
        state.clear();QVERIFY(state.fields(topics::Dynamic).isEmpty());
    }
    void commandBoundsAndRate() {
        CommandService service;QSignalSpy publish(&service,&CommandService::publishRequested);QVERIFY(!service.common(1,10));
        StateStore state;AppConfig config;const auto now=QDateTime::currentMSecsSinceEpoch();service.configure(config,&state);
        rm2027::GameStatus game;game.set_current_round(1);game.set_current_stage(4);game.set_is_paused(false);state.apply(topics::Game,MessageCodec::encode(game),now);service.observe(topics::Game,now);
        rm2027::RobotStaticStatus stat;stat.set_robot_id(3);stat.set_alive_state(1);stat.set_connection_state(1);state.apply(topics::Static,MessageCodec::encode(stat),now);
        rm2027::GlobalLogisticsStatus logistics;logistics.set_remaining_economy(200);state.apply(topics::Logistics,MessageCodec::encode(logistics),now);
        service.setConnection(true,12);QVERIFY(!service.common(1,11));QVERIFY(service.common(1,10));QVERIFY(!service.common(1,20));QCOMPARE(publish.size(),1);
        QVERIFY(service.custom(QByteArray(60,'a')));QVERIFY(!service.custom(QByteArray(61,'a')));
        rm2027::KeyboardMouseControl key;key.set_keyboard_value(65536);QVERIFY(!service.keyboard(key));key.set_keyboard_value(65535);QVERIFY(service.keyboard(key));
        QCOMPARE(publish.last().at(2).toULongLong(),12ULL);service.setConnection(false,13);QVERIFY(!service.common(3,0));
    }
    void fieldAndLocalConfiguration() {
        AppConfig c;QVERIFY(c.validate().isEmpty());c.mqttHost="127.0.0.1";QVERIFY(!c.validate().isEmpty());
        c.mode="local";c.udpBind="127.0.0.1";QVERIFY(c.validate().isEmpty());c.robotId=0;QVERIFY(!c.validate().isEmpty());c.robotId=103;QVERIFY(c.validate().isEmpty());
        QTemporaryDir directory;QString error;QVERIFY(c.save(directory.filePath("config.json"),&error));const auto loaded=AppConfig::load(directory.filePath("config.json"),&error);QCOMPARE(loaded.robotId,103);QCOMPARE(loaded.mqttHost,QString("127.0.0.1"));
    }
    void decoderWaitsForKeyframe() {
        HevcDecoder d;QString status;QVERIFY(d.open(&status));QVERIFY(d.decode(QByteArray::fromHex("000000010201aa"),&status).isNull());QVERIFY(status.contains(QStringLiteral("关键帧")));
    }
};
QTEST_GUILESS_MAIN(CoreTests)
#include "CoreTests.moc"

