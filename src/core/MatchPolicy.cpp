#include "MatchPolicy.h"
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include "rm2027.pb.h"
#include <QtMath>
namespace rm {
void MatchPolicy::configure(const AppConfig& config) {
    if (configured_ && (config.robotId != config_.robotId || config.competition != config_.competition || config.mqttHost != config_.mqttHost || config.mqttPort != config_.mqttPort)) {
        *this = MatchPolicy{};
    }
    config_ = config; configured_ = true;
}
void MatchPolicy::observe(const QString& topic, const StateStore& state, qint64 now) {
    const auto game = state.fields(topics::Game);
    if (topic == topics::Game && game.contains("current_round")) {
        const auto round = game.value("current_round").toUInt();
        if (round_ != 0 && round != 0 && round != round_) {
            performanceLocked_ = redCard_ = overheat_ = false; penaltyEvents_.clear(); blackoutUntil_ = effectUntil_ = 0; lastPenaltyType_ = 0;
        }
        if (round) round_ = round;
        if (game.value("current_stage").toUInt() >= 4) performanceLocked_ = true;
    }
    if (topic == topics::Dynamic && overheat_) {
        const auto d = state.fields(topics::Dynamic);
        if (d.contains("current_heat") && d.value("current_heat").toDouble() == 0) overheat_ = false;
    }
    if (topic != topics::Penalty) return;
    const auto p = state.fields(topic);
    if (!p.contains("penalty_type")) return;
    const int type = p.value("penalty_type").toInt();
    if (type < 1 || type > 6) return;
    if (type == 3) redCard_ = true;
    // A retransmitted event must not extend masking. Counters are scoped to a round.
    const auto token = QString::number(type) + ":" + (p.contains("total_penalty_num") ? p.value("total_penalty_num").toString() : "unknown");
    if (penaltyEvents_.contains(token)) return;
    penaltyEvents_.insert(token); lastPenaltyType_ = type;
    const qint64 duration = p.value("penalty_effect_sec").toLongLong() * 1000;
    if (type == 1 || type == 2) blackoutUntil_ = qMax(blackoutUntil_, now) + duration;
    effectUntil_ = qMax(effectUntil_, now + duration);
    if (type == 5) overheat_ = true;
}
QString MatchPolicy::controlReason(const StateStore& state, qint64 now) const {
    if (!configured_) return QStringLiteral("赛事条件尚未配置");
    if (config_.competition != "series" && config_.robotId % 100 == 7) return QStringLiteral("联盟赛哨兵全自动运行，人工控制已禁用");
    if (redCard_) return QStringLiteral("红牌罚下，本局禁止操作");
    if (now < blackoutUntil_) return QStringLiteral("判罚生效期间，操作已暂停");
    if (overheat_) return QStringLiteral("超热量处罚中，等待官方热量归零状态");
    const auto g = state.fields(topics::Game);
    if (!state.fresh(topics::Game, now) || !g.contains("current_stage") || !g.contains("is_paused")) return QStringLiteral("比赛状态未知或已过期");
    const int stage = g.value("current_stage").toInt();
    if (stage == 3) return QStringLiteral("五秒倒计时，机器人控制禁用");
    if (stage != 1 && stage != 4) return QStringLiteral("当前阶段不开放机器人控制");
    if (g.value("is_paused").toBool()) return QStringLiteral("比赛暂停，机器人控制禁用");
    const auto s = state.fields(topics::Static);
    if (!state.fresh(topics::Static, now) || !s.contains("robot_id") || !s.contains("connection_state") || !s.contains("alive_state")) return QStringLiteral("机器人状态未知或已过期");
    if (s.value("robot_id").toInt() != config_.robotId) return QStringLiteral("返回机器人 ID 与选择身份不一致");
    if (s.value("connection_state").toInt() != 1) return QStringLiteral("机器人离线");
    if (s.value("alive_state").toInt() != 1) return QStringLiteral("机器人非存活状态");
    if (state.fresh(topics::Modules, now)) {
        const auto modules = state.fields(topics::Modules);
        for (const auto& name : {"main_controller", "power_manager"}) if (modules.contains(name) && modules.value(name).toInt() != 1) return QStringLiteral("主控或电源模块异常，控制已禁用");
    }
    return {};
}
OperationAccess MatchPolicy::access(const StateStore& state, qint64 now) const {
    OperationAccess a; a.controlReason = controlReason(state, now); a.control = a.controlReason.isEmpty(); a.redCard = redCard_;
    const int id = config_.robotId % 100;
    const auto g = state.fields(topics::Game);
    const bool playing = state.fresh(topics::Game, now) && g.value("current_stage").toInt() == 4;
    a.genericCommands = config_.competition == "series";
    a.exchange17 = a.control && playing && (config_.competition == "series" || (config_.competition == "rmul3v3" && id == 3));
    a.exchange42 = a.control && playing && (config_.competition == "series" || (config_.competition == "rmul3v3" && id == 1));
    a.performanceReason = a.controlReason;
    if (a.performanceReason.isEmpty() && (config_.competition == "rmul1v1" || (config_.competition == "rmul3v3" && id != 3))) a.performanceReason = QStringLiteral("该赛事/身份不适用性能体系选择");
    if (a.performanceReason.isEmpty() && (performanceLocked_ || g.value("current_stage").toInt() != 1)) a.performanceReason = QStringLiteral("仅准备阶段可选择；已开始的本局保持锁定");
    a.performance = a.performanceReason.isEmpty();
    const QStringList names{QStringLiteral("无"),QStringLiteral("黄牌"),QStringLiteral("双方黄牌"),QStringLiteral("红牌"),QStringLiteral("超功率"),QStringLiteral("超热量"),QStringLiteral("超射速")};
    if (redCard_) a.penaltyText = QStringLiteral("红牌罚下 · 本局无法复活");
    else if (now < blackoutUntil_) a.penaltyText = QStringLiteral("%1 · 遮挡剩余 %2 秒").arg(names.value(lastPenaltyType_)).arg((blackoutUntil_ - now + 999)/1000);
    else if (overheat_) a.penaltyText = QStringLiteral("超热量 · 等待热量归零");
    else if (now < effectUntil_) a.penaltyText = QStringLiteral("%1 · 效果中").arg(names.value(lastPenaltyType_));
    else a.penaltyText = lastPenaltyType_ ? QStringLiteral("最近：%1（时长已结束）").arg(names.value(lastPenaltyType_)) : QStringLiteral("未收到判罚");
    a.maskText = a.penaltyText;
    a.localMask = config_.penaltyHandling == "local" && (redCard_ || now < blackoutUntil_ || overheat_);
    return a;
}
QString MatchPolicy::validate(const QString& topic, const QByteArray& bytes, const StateStore& state, qint64 now) const {
    const auto shape = MessageCodec::validateCommand(topic, bytes); if (!shape.isEmpty()) return shape;
    const auto a = access(state, now);
    if (topic == topics::Performance) return a.performance ? QString{} : a.performanceReason;
    if (topic == topics::CustomDown || topic == topics::Keyboard) return a.controlReason;
    const auto message = MessageCodec::decode(topic, bytes);
    const auto& c = static_cast<const rm2027::CommonCommand&>(*message);
    if (config_.competition != "series") {
        if (config_.competition == "rmul1v1") return QStringLiteral("步兵对抗不开放局内兑换或复活操作");
        const quint32 expected = config_.robotId % 100 == 1 ? 2 : (config_.robotId % 100 == 3 ? 1 : 0);
        if (!expected || c.cmd_type() != expected) return QStringLiteral("该联盟赛身份不允许此赛事指令；复活由官方自动读条处理");
    }
    if (!a.control) return a.controlReason;
    if (c.cmd_type() == 1 || c.cmd_type() == 2) {
        if (!a.exchange17 && c.cmd_type() == 1) return QStringLiteral("当前阶段不允许兑换 17mm 发弹量");
        if (!a.exchange42 && c.cmd_type() == 2) return QStringLiteral("当前阶段不允许兑换 42mm 发弹量");
        const auto economy = state.fields(topics::Logistics);
        if (!state.fresh(topics::Logistics, now) || !economy.contains("remaining_economy")) return QStringLiteral("经济状态未知或已过期");
        const quint64 cost = c.cmd_type() == 1 ? c.param() : static_cast<quint64>(c.param()) * 10;
        if (config_.competition == "rmul3v3" && economy.value("remaining_economy").toULongLong() < cost) return QStringLiteral("当前金币不足");
    }
    return {};
}
}
