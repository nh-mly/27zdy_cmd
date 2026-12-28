#pragma once
#include "core/AppConfig.h"
#include "core/MatchPolicy.h"
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QtMqtt/QMqttClient>
namespace rm {
class MqttClient : public QObject {
    Q_OBJECT
public:
    explicit MqttClient(QObject* parent = nullptr);
public slots:
    void start(rm::AppConfig config);
    void stop();
    void publish(const QString& topic, const QByteArray& payload, quint64 generation);
signals:
    void message(const QString& topic, const QByteArray& payload);
    void status(bool connected, const QString& text, quint64 generation);
    void commandResult(const QString& text);
private:
    void initialize();
    void attempt();
    QMqttClient* client_ = nullptr;
    QTimer* reconnect_ = nullptr;
    AppConfig config_;
    QElapsedTimer clock_;
    QHash<QString, qint64> sent_;
    bool running_ = false, ready_ = false;
    quint64 generation_ = 0;
    int pendingSubscriptions_ = 0;
    StateStore* ruleState_ = nullptr;
    MatchPolicy policy_;
};
}
Q_DECLARE_METATYPE(rm::AppConfig)

