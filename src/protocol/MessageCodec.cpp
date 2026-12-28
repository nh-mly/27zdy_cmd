#include "MessageCodec.h"
#include "Topics.h"
#include "ProtocolLimits.h"
#include "rm2027.pb.h"
namespace rm {
QByteArray MessageCodec::encode(const google::protobuf::Message& m) {
    const auto bytes = m.SerializeAsString();
    return QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size()));
}
std::unique_ptr<google::protobuf::Message> MessageCodec::decode(const QString& topic, const QByteArray& bytes, QString* error) {
    std::unique_ptr<google::protobuf::Message> m;
    if (topic == topics::Game) m = std::make_unique<rm2027::GameStatus>();
    else if (topic == topics::Static) m = std::make_unique<rm2027::RobotStaticStatus>();
    else if (topic == topics::Dynamic) m = std::make_unique<rm2027::RobotDynamicStatus>();
    else if (topic == topics::Logistics) m = std::make_unique<rm2027::GlobalLogisticsStatus>();
    else if (topic == topics::Respawn) m = std::make_unique<rm2027::RobotRespawnStatus>();
    else if (topic == topics::PerformanceSync) m = std::make_unique<rm2027::RobotPerformanceSelectionSync>();
    else if (topic == topics::CustomUp) m = std::make_unique<rm2027::CustomByteBlock>();
    else if (topic == topics::Common) m = std::make_unique<rm2027::CommonCommand>();
    else if (topic == topics::Performance) m = std::make_unique<rm2027::RobotPerformanceSelectionCommand>();
    else if (topic == topics::Keyboard) m = std::make_unique<rm2027::KeyboardMouseControl>();
    else if (topic == topics::CustomDown) m = std::make_unique<rm2027::CustomControl>();
    else if (topic == topics::Modules) m = std::make_unique<rm2027::RobotModuleStatus>();
    else if (topic == topics::Penalty) m = std::make_unique<rm2027::PenaltyInfo>();
    else if (topic == topics::Global) m = std::make_unique<rm2027::GlobalUnitStatus>();
    if (!m) { if (error) *error = QStringLiteral("未知 Topic: %1").arg(topic); return {}; }
    if (bytes.size() > 65536 || !m->ParseFromArray(bytes.constData(), static_cast<int>(bytes.size()))) {
        if (error) *error = QStringLiteral("Protobuf 消息格式错误: %1").arg(topic);
        return {};
    }
    if (topic == topics::CustomUp && static_cast<rm2027::CustomByteBlock*>(m.get())->data().size() > limits::CustomUpBytes) {
        if (error) *error = QStringLiteral("上传自定义数据超过 300 字节"); return {};
    }
    return m;
}
QString MessageCodec::validateCommand(const QString& topic, const QByteArray& bytes) {
    if (topic != topics::Common && topic != topics::Performance && topic != topics::Keyboard && topic != topics::CustomDown)
        return QStringLiteral("该 Topic 不是本终端支持的发送指令");
    QString error; auto m = decode(topic, bytes, &error); if (!m) return error;
    if (topic == topics::Common) {
        const auto& c = static_cast<const rm2027::CommonCommand&>(*m);
        if (!c.has_cmd_type() || c.cmd_type() < 1 || c.cmd_type() > 6) return QStringLiteral("常用指令类型必须为 1~6");
        if (!c.has_param()) return QStringLiteral("请设置指令参数");
        if (c.cmd_type() == 1 && (c.param() == 0 || c.param() % 10 != 0)) return QStringLiteral("17mm 兑换数量必须是正的 10 的倍数");
        if (c.cmd_type() == 2 && c.param() == 0) return QStringLiteral("42mm 兑换数量必须大于 0");
    } else if (topic == topics::Performance) {
        const auto& c = static_cast<const rm2027::RobotPerformanceSelectionCommand&>(*m);
        if (!c.has_shooter() || !c.has_chassis() || c.shooter() < 1 || c.shooter() > 2 || c.chassis() < 1 || c.chassis() > 2)
            return QStringLiteral("性能体系取值必须为 1 或 2");
        if (c.has_sentry_control() && c.sentry_control() > 1) return QStringLiteral("哨兵控制方式必须为 0 或 1");
    } else if (topic == topics::Keyboard) {
        const auto& c = static_cast<const rm2027::KeyboardMouseControl&>(*m);
        if (c.keyboard_value() > 0xffffU) return QStringLiteral("键盘位掩码只允许 bit0~15");
    } else if (static_cast<const rm2027::CustomControl&>(*m).data().size() > limits::CustomDownBytes)
        return QStringLiteral("下发自定义数据不得超过 60 字节");
    return {};
}
}

