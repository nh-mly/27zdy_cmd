#include "CommandService.h"
#include "protocol/Topics.h"
#include "protocol/ProtocolLimits.h"
#include "protocol/MessageCodec.h"
#include <QDateTime>
namespace rm {
bool CommandService::submit(const QString& topic, const google::protobuf::Message& m) {
    if (!ready_) { emit feedback(QStringLiteral("尚未连接，指令未发送")); return false; }
    const auto bytes = MessageCodec::encode(m); const auto error = MessageCodec::validateCommand(topic, bytes);
    if (!error.isEmpty()) { emit feedback(error); return false; }
    if (!state_) { emit feedback(QStringLiteral("尚未接入比赛规则状态")); return false; }
    const auto ruleError = policy_.validate(topic, bytes, *state_, QDateTime::currentMSecsSinceEpoch());
    if (!ruleError.isEmpty()) { if (topic != topics::Keyboard) emit feedback(ruleError); return false; }
    const auto now = clock_.elapsed(); const int interval = (topic == topics::Keyboard || topic == topics::CustomDown) ? limits::ControlIntervalMs : limits::EventIntervalMs;
    if (last_.contains(topic) && now - last_[topic] < interval) {
        if (topic != topics::Keyboard) emit feedback(QStringLiteral("操作过快，已按协议限频")); return false;
    }
    last_[topic] = now; emit publishRequested(topic, bytes, generation_); return true;
}
bool CommandService::common(quint32 type, quint32 param) { rm2027::CommonCommand m; m.set_cmd_type(type); m.set_param(param); return submit(topics::Common, m); }
bool CommandService::performance(quint32 shooter, quint32 chassis) { rm2027::RobotPerformanceSelectionCommand m; m.set_shooter(shooter); m.set_chassis(chassis); return submit(topics::Performance, m); }
bool CommandService::custom(const QByteArray& bytes) { rm2027::CustomControl m; m.set_data(bytes.constData(), static_cast<size_t>(bytes.size())); return submit(topics::CustomDown, m); }
bool CommandService::keyboard(const rm2027::KeyboardMouseControl& m) { return submit(topics::Keyboard, m); }
}

