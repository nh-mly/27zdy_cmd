#include "AppConfig.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostAddress>
namespace rm {
QString AppConfig::validate() const {
    if (mode != "field" && mode != "local") return QStringLiteral("模式仅支持 field/local");
    if (competition != "rmul3v3" && competition != "rmul1v1" && competition != "series") return QStringLiteral("赛事配置无效");
    if (penaltyHandling != "local" && penaltyHandling != "upstream") return QStringLiteral("判罚显示配置无效");
    if (mqttHost.trimmed().isEmpty() || QHostAddress(udpBind).isNull()) return QStringLiteral("服务器或 UDP 绑定地址无效");
    if (mqttPort < 1 || mqttPort > 65535 || udpPort < 1 || udpPort > 65535) return QStringLiteral("端口超出范围");
    const int base = robotId >= 101 ? robotId - 100 : robotId;
    if (robotId > 109 || base < 1 || base > 9 || base == 2 || (robotId > 9 && robotId < 101))
        return QStringLiteral("请选择有效的机器人 ID");
    if (competition == "rmul3v3" && base != 1 && base != 3 && base != 7) return QStringLiteral("联盟赛 3V3 仅支持 1/3/7 号机器人");
    if (competition == "rmul1v1" && base != 3) return QStringLiteral("联盟赛步兵对抗仅支持 3 号机器人");
    if (mode == "field" && (mqttHost != "192.168.12.1" || mqttPort != 3333 || udpBind != "192.168.12.2" || udpPort != 3334))
        return QStringLiteral("现场模式要求服务器 192.168.12.1:3333，终端 192.168.12.2:3334");
    if (fragmentTimeoutMs < 20 || fragmentTimeoutMs > 2000 || reconnectMs < 500 || videoTimeoutMs < 300)
        return QStringLiteral("超时配置不在允许范围内");
    return {};
}
AppConfig AppConfig::load(const QString& path, QString* error) {
    AppConfig c; QFile file(path); if (!file.open(QIODevice::ReadOnly)) { if (error) *error = file.errorString(); return c; }
    QJsonParseError pe; auto doc = QJsonDocument::fromJson(file.readAll(), &pe);
    if (!doc.isObject()) { if (error) *error = QStringLiteral("配置 JSON 无效: %1").arg(pe.errorString()); return c; }
    const auto o = doc.object();
    c.mode = o.value("mode").toString(c.mode); c.mqttHost = o.value("mqtt_host").toString(c.mqttHost); c.udpBind = o.value("udp_bind").toString(c.udpBind);
    c.competition = o.value("competition").toString(c.competition); c.penaltyHandling = o.value("penalty_handling").toString(c.penaltyHandling);
    c.mqttPort = o.value("mqtt_port").toInt(c.mqttPort); c.udpPort = o.value("udp_port").toInt(c.udpPort); c.robotId = o.value("robot_id").toInt(c.robotId);
    c.reconnectMs = o.value("reconnect_ms").toInt(c.reconnectMs); c.fragmentTimeoutMs = o.value("fragment_timeout_ms").toInt(c.fragmentTimeoutMs); c.videoTimeoutMs = o.value("video_timeout_ms").toInt(c.videoTimeoutMs);
    auto invalid = c.validate(); if (!invalid.isEmpty()) { if (error) *error = invalid; return AppConfig{}; } return c;
}
bool AppConfig::save(const QString& path, QString* error) const {
    const auto invalid = validate(); if (!invalid.isEmpty()) { if (error) *error = invalid; return false; }
    QDir().mkpath(QFileInfo(path).absolutePath()); QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { if (error) *error = f.errorString(); return false; }
    QJsonObject o{{"mode",mode},{"competition",competition},{"penalty_handling",penaltyHandling},{"mqtt_host",mqttHost},{"mqtt_port",mqttPort},{"udp_bind",udpBind},{"udp_port",udpPort},{"robot_id",robotId},{"reconnect_ms",reconnectMs},{"fragment_timeout_ms",fragmentTimeoutMs},{"video_timeout_ms",videoTimeoutMs}};
    auto data = QJsonDocument(o).toJson();
    if (f.write(data) != data.size() || !f.commit()) { if (error) *error = f.errorString(); return false; } return true;
}
}

