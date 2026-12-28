#include "MqttClient.h"
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include "protocol/ProtocolLimits.h"
#include <QMqttSubscription>
#include <QDateTime>
namespace rm {
MqttClient::MqttClient(QObject* parent) : QObject(parent) {}
void MqttClient::initialize() {
    if (client_) return;
    client_ = new QMqttClient(this); reconnect_ = new QTimer(this); ruleState_ = new StateStore(this);
    reconnect_->setSingleShot(true); clock_.start();
    connect(reconnect_, &QTimer::timeout, this, &MqttClient::attempt);
    connect(client_, &QMqttClient::messageReceived, this, [this](const QByteArray& data, const QMqttTopicName& topic) {
        if (running_) {
            QString error; const auto now = QDateTime::currentMSecsSinceEpoch();
            if (!ruleState_->apply(topic.name(), data, now, &error)) { emit commandResult(error); return; }
            policy_.observe(topic.name(), *ruleState_, now); emit message(topic.name(), data);
        }
    });
    connect(client_, &QMqttClient::connected, this, [this] {
        if (!running_) { client_->disconnectFromHost(); return; }
        ++generation_; ready_ = false; sent_.clear(); reconnect_->stop();
        const auto all = topics::subscriptions(); pendingSubscriptions_ = static_cast<int>(all.size());
        emit status(false, QStringLiteral("MQTT 已连接，正在订阅"), generation_);
        const auto generation = generation_;
        for (const auto& topic : all) {
            auto* s = client_->subscribe(QMqttTopicFilter(topic), 1);
            if (!s) { emit commandResult(QStringLiteral("订阅失败: %1").arg(topic)); client_->disconnectFromHost(); return; }
            auto complete = [this, s, generation](QMqttSubscription::SubscriptionState state) {
                if (!running_ || generation != generation_) return;
                if (state == QMqttSubscription::Error) { emit commandResult(QStringLiteral("订阅被服务器拒绝")); client_->disconnectFromHost(); }
                if (state == QMqttSubscription::Subscribed && --pendingSubscriptions_ == 0) {
                    ready_ = true; emit status(true, QStringLiteral("MQTT 在线 · ID %1").arg(config_.robotId), generation_);
                }
            };
            connect(s, &QMqttSubscription::stateChanged, this, complete);
            if (s->state() == QMqttSubscription::Subscribed) complete(s->state());
        }
    });
    connect(client_, &QMqttClient::disconnected, this, [this] {
        ready_ = false; sent_.clear(); ruleState_->clear(); emit status(false, running_ ? QStringLiteral("MQTT 断开，等待重连") : QStringLiteral("MQTT 已停止"), generation_);
        if (running_) reconnect_->start(config_.reconnectMs);
    });
    connect(client_, &QMqttClient::errorChanged, this, [this](QMqttClient::ClientError e) {
        if (e != QMqttClient::NoError) {
            emit commandResult(QStringLiteral("MQTT 错误 %1").arg(static_cast<int>(e)));
            if (running_ && client_->state() == QMqttClient::Disconnected) reconnect_->start(config_.reconnectMs);
        }
    });
}
void MqttClient::start(AppConfig config) {
    initialize(); stop(); config_ = config;
    const auto error = config.validate(); if (!error.isEmpty()) { emit commandResult(error); return; }
    policy_.configure(config);
    client_->setHostname(config.mqttHost); client_->setPort(static_cast<quint16>(config.mqttPort));
    client_->setClientId(QString::number(config.robotId)); client_->setCleanSession(true);
    client_->setProtocolVersion(QMqttClient::MQTT_3_1_1); client_->setKeepAlive(10);
    running_ = true; attempt();
}
void MqttClient::attempt() {
    if (!running_) return;
    if (client_->state() == QMqttClient::Disconnected) {
        emit status(false, QStringLiteral("连接 %1:%2").arg(config_.mqttHost).arg(config_.mqttPort), generation_);
        client_->connectToHost();
    }
}
void MqttClient::stop() {
    running_ = false; ready_ = false; ++generation_; sent_.clear();
    if (reconnect_) reconnect_->stop();
    if (ruleState_) ruleState_->clear();
    if (client_ && client_->state() != QMqttClient::Disconnected) client_->disconnectFromHost();
    emit status(false, QStringLiteral("MQTT 已停止"), generation_);
}
void MqttClient::publish(const QString& topic, const QByteArray& payload, quint64 generation) {
    if (!ready_ || !running_ || generation != generation_) {
        emit commandResult(QStringLiteral("未发送：连接不可用或请求已过期")); return;
    }
    const auto error = MessageCodec::validateCommand(topic, payload);
    if (!error.isEmpty()) { emit commandResult(error); return; }
    const auto ruleError = policy_.validate(topic, payload, *ruleState_, QDateTime::currentMSecsSinceEpoch());
    if (!ruleError.isEmpty()) { if (topic != topics::Keyboard) emit commandResult(QStringLiteral("未发送：%1").arg(ruleError)); return; }
    const auto now = clock_.elapsed(); const int interval = (topic == topics::Keyboard || topic == topics::CustomDown) ? limits::ControlIntervalMs : limits::EventIntervalMs;
    if (sent_.contains(topic) && now - sent_.value(topic) < interval) return;
    // QoS 0 for control: never replay old control values after reconnect; event commands use QoS 1.
    const quint8 qos = (topic == topics::Keyboard || topic == topics::CustomDown) ? 0 : 1;
    if (client_->publish(QMqttTopicName(topic), payload, qos, false) < 0) { emit commandResult(QStringLiteral("MQTT 发送失败")); return; }
    sent_[topic] = now;
    if (topic != topics::Keyboard) emit commandResult(QStringLiteral("已提交 %1；执行结果以返回状态为准").arg(topic));
}
}

