#pragma once
#include <QString>
namespace rm {
struct AppConfig {
    QString mode = "field", mqttHost = "192.168.12.1", udpBind = "192.168.12.2";
    QString competition = "rmul3v3";
    QString penaltyHandling = "local"; // local overlay, or verified upstream masking
    int mqttPort = 3333, udpPort = 3334, robotId = 3;
    int reconnectMs = 2000, fragmentTimeoutMs = 120, videoTimeoutMs = 1500;
    QString validate() const;
    static AppConfig load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;
};
}

