#include <QtTest>
#include "core/MatchPolicy.h"
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include "rm2027.pb.h"
using namespace rm;
class PolicyTests:public QObject {
    Q_OBJECT
private:
    void snapshot(StateStore& state,MatchPolicy& policy,int stage,int id,qint64 now,int round=1) {
        rm2027::GameStatus game;game.set_current_round(round);game.set_current_stage(stage);game.set_is_paused(false);
        QVERIFY(state.apply(topics::Game,MessageCodec::encode(game),now));policy.observe(topics::Game,state,now);
        rm2027::RobotStaticStatus stat;stat.set_robot_id(id);stat.set_connection_state(1);stat.set_alive_state(1);
        QVERIFY(state.apply(topics::Static,MessageCodec::encode(stat),now));
        rm2027::GlobalLogisticsStatus l;l.set_remaining_economy(200);state.apply(topics::Logistics,MessageCodec::encode(l),now);
    }
    void penalty(StateStore& state,MatchPolicy& policy,int type,int seconds,int count,qint64 now) {
        rm2027::PenaltyInfo p;p.set_penalty_type(type);p.set_penalty_effect_sec(seconds);p.set_total_penalty_num(count);
        QVERIFY(state.apply(topics::Penalty,MessageCodec::encode(p),now));policy.observe(topics::Penalty,state,now);
    }
private slots:
    void countdownStaleOfflineAndWrongIdentity() {
        StateStore state;MatchPolicy policy;AppConfig c;policy.configure(c);
        QVERIFY(!policy.access(state,100).control);
        snapshot(state,policy,3,3,100);QVERIFY(!policy.access(state,100).control);
        snapshot(state,policy,4,3,200);QVERIFY(policy.access(state,200).control);QVERIFY(!policy.access(state,4000).control);
        snapshot(state,policy,4,1,300);QVERIFY(!policy.access(state,300).control);
        snapshot(state,policy,4,3,400);rm2027::RobotStaticStatus off;off.set_robot_id(3);off.set_connection_state(0);off.set_alive_state(1);state.apply(topics::Static,MessageCodec::encode(off),400);QVERIFY(!policy.access(state,400).control);
    }
    void performanceLockSurvivesReconfigureUntilNextRound() {
        StateStore state;MatchPolicy policy;AppConfig c;policy.configure(c);snapshot(state,policy,1,3,100);QVERIFY(policy.access(state,100).performance);
        snapshot(state,policy,4,3,200);QVERIFY(!policy.access(state,200).performance);
        state.clear();policy.configure(c);snapshot(state,policy,1,3,300);QVERIFY(!policy.access(state,300).performance);
        snapshot(state,policy,1,3,400,2);QVERIFY(policy.access(state,400).performance);
    }
    void rolesAndCompetitionCommandRestrictions() {
        StateStore state;MatchPolicy policy;AppConfig c;c.robotId=1;policy.configure(c);snapshot(state,policy,4,1,100);
        auto access=policy.access(state,100);QVERIFY(access.control);QVERIFY(access.exchange42);QVERIFY(!access.exchange17);QVERIFY(!access.performance);
        rm2027::CommonCommand m;m.set_cmd_type(2);m.set_param(10);QVERIFY(policy.validate(topics::Common,MessageCodec::encode(m),state,100).isEmpty());
        m.set_param(21);QVERIFY(!policy.validate(topics::Common,MessageCodec::encode(m),state,100).isEmpty());
        for(int type:{1,3,4,5,6}){m.set_cmd_type(type);m.set_param(10);QVERIFY(!policy.validate(topics::Common,MessageCodec::encode(m),state,100).isEmpty());}
        c.robotId=7;policy.configure(c);snapshot(state,policy,4,7,200);QVERIFY(!policy.access(state,200).control);QVERIFY(!policy.access(state,200).exchange17);
        c.robotId=3;c.competition="rmul1v1";policy.configure(c);snapshot(state,policy,4,3,300);QVERIFY(policy.access(state,300).control);QVERIFY(!policy.access(state,300).exchange17);QVERIFY(!policy.access(state,300).performance);
    }
    void yellowDuplicateDoesNotExtendAndNewEventStacks() {
        StateStore state;MatchPolicy policy;AppConfig c;policy.configure(c);snapshot(state,policy,4,3,100);
        penalty(state,policy,1,5,1,100);QVERIFY(policy.access(state,200).localMask);QVERIFY(!policy.access(state,200).control);
        penalty(state,policy,1,5,1,1000);QVERIFY(!policy.access(state,5101).localMask);
        penalty(state,policy,1,5,2,5200);penalty(state,policy,1,5,3,5300);QVERIFY(policy.access(state,12000).localMask);QVERIFY(!policy.access(state,15201).localMask);
    }
    void redAndOverheatPersistAndUpstreamNeverDoubleMasks() {
        StateStore state;MatchPolicy policy;AppConfig c;policy.configure(c);snapshot(state,policy,4,3,100);
        penalty(state,policy,3,0,1,100);QVERIFY(policy.access(state,200).redCard);QVERIFY(policy.access(state,200).localMask);
        policy.configure(c);snapshot(state,policy,1,3,300);QVERIFY(policy.access(state,300).redCard);
        snapshot(state,policy,4,3,400,2);QVERIFY(!policy.access(state,400).redCard);
        penalty(state,policy,5,0,1,500);QVERIFY(policy.access(state,500).localMask);
        rm2027::RobotDynamicStatus dynamic;dynamic.set_current_heat(0);state.apply(topics::Dynamic,MessageCodec::encode(dynamic),600);policy.observe(topics::Dynamic,state,600);QVERIFY(!policy.access(state,600).localMask);
        penalty(state,policy,5,0,1,700);QVERIFY(!policy.access(state,700).localMask);
        c.penaltyHandling="upstream";policy.configure(c);penalty(state,policy,1,5,2,800);QVERIFY(!policy.access(state,800).localMask);QVERIFY(!policy.access(state,800).control);
    }
    void repeatedFieldsAndModuleFault() {
        StateStore state;MatchPolicy policy;AppConfig c;policy.configure(c);snapshot(state,policy,4,3,100);
        rm2027::GlobalUnitStatus global;global.add_robot_health(0);global.add_robot_health(350);state.apply(topics::Global,MessageCodec::encode(global),100);
        const auto array=state.fields(topics::Global).value("robot_health").toList();QCOMPARE(array.size(),2);QCOMPARE(array[0].toUInt(),0U);
        rm2027::RobotModuleStatus modules;modules.set_main_controller(2);state.apply(topics::Modules,MessageCodec::encode(modules),100);QVERIFY(!policy.access(state,100).control);
    }
    void profileValidation() {
        AppConfig c;c.robotId=4;QVERIFY(!c.validate().isEmpty());c.competition="series";QVERIFY(c.validate().isEmpty());c.competition="rmul1v1";QVERIFY(!c.validate().isEmpty());c.robotId=103;QVERIFY(c.validate().isEmpty());
    }
};
QTEST_GUILESS_MAIN(PolicyTests)
#include "PolicyTests.moc"
