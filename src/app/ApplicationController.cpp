#include "ApplicationController.h"
#include "protocol/Topics.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
namespace rm {
ApplicationController::ApplicationController(QString path,QObject* parent) : QObject(parent),input_(window_.videoWidget(),&commands_),configPath_(std::move(path)) {
    qRegisterMetaType<rm::AppConfig>();
    QString error;
    const auto bundled=QCoreApplication::applicationDirPath()+"/config/default.json";
    config_=AppConfig::load(QFileInfo::exists(configPath_)?configPath_:bundled,&error); window_.setConfig(config_);
    if(!error.isEmpty()) window_.appendLog(QStringLiteral("配置使用默认值：%1").arg(error));
    mqtt_=new MqttClient; udp_=new UdpReceiver(mailbox_); video_=new VideoPipeline(mailbox_);
    mqtt_->moveToThread(&networkThread_); udp_->moveToThread(&networkThread_); video_->moveToThread(&videoThread_);
    connect(&networkThread_,&QThread::finished,mqtt_,&QObject::deleteLater); connect(&networkThread_,&QThread::finished,udp_,&QObject::deleteLater); connect(&videoThread_,&QThread::finished,video_,&QObject::deleteLater);
    connect(mqtt_,&MqttClient::message,this,[this](const QString& topic,const QByteArray& payload) {
        if(shuttingDown_ || !running_) return;
        const auto now=QDateTime::currentMSecsSinceEpoch();
        QString error;
        if(!state_.apply(topic,payload,now,&error)) { qWarning().noquote()<<error; window_.appendLog(error); }
        else { commands_.observe(topic,now); refresh(); }
    });
    connect(mqtt_,&MqttClient::status,this,[this](bool ready,const QString& text,quint64 generation) {
        if(shuttingDown_) return;
        ready_=ready&&running_; commands_.setConnection(ready_,generation); if(!ready_) { input_.setEnabled(false); state_.clear(); }
        window_.setMqttStatus(ready_,text); window_.appendLog(text); qInfo().noquote()<<text;
        refresh();
    });
    connect(mqtt_,&MqttClient::commandResult,&window_,&MainWindow::appendLog); connect(udp_,&UdpReceiver::diagnostic,&window_,&MainWindow::appendLog);
    connect(&commands_,&CommandService::publishRequested,mqtt_,&MqttClient::publish,Qt::QueuedConnection);
    connect(&commands_,&CommandService::feedback,&window_,&MainWindow::appendLog);
    connect(&window_,&MainWindow::connectRequested,this,&ApplicationController::start); connect(&window_,&MainWindow::disconnectRequested,this,&ApplicationController::stop);
    connect(&window_,&MainWindow::commonRequested,&commands_,&CommandService::common); connect(&window_,&MainWindow::performanceRequested,&commands_,&CommandService::performance); connect(&window_,&MainWindow::customRequested,&commands_,&CommandService::custom);
    connect(&window_,&MainWindow::inputRequested,&input_,&InputService::setEnabled); connect(&input_,&InputService::enabledChanged,&window_,&MainWindow::setInputEnabled);
    networkThread_.setObjectName("Network"); videoThread_.setObjectName("Video"); networkThread_.start(); videoThread_.start();
    refreshTimer_.setInterval(16); connect(&refreshTimer_,&QTimer::timeout,this,&ApplicationController::refresh); refreshTimer_.start();
}
ApplicationController::~ApplicationController() {
    shuttingDown_=true; refreshTimer_.stop();
    disconnect(mqtt_,nullptr,&window_,nullptr);disconnect(udp_,nullptr,&window_,nullptr);
    stop(); networkThread_.quit(); videoThread_.quit(); networkThread_.wait(); videoThread_.wait();
}
void ApplicationController::start() {
    if(running_) return;
    config_=window_.config(); const auto error=config_.validate();
    if(!error.isEmpty()) { window_.appendLog(error); return; }
    QString saveError; if(!config_.save(configPath_,&saveError)) window_.appendLog(QStringLiteral("配置保存失败：%1").arg(saveError));
    state_.clear(); mailbox_->clear(); running_=true; window_.setRunning(true);
    commands_.configure(config_,&state_);
    window_.appendLog(config_.mode=="local"?QStringLiteral("本地联调：数据为模拟测试场景，不代表官方业务验收"):QStringLiteral("现场模式：请核对赛事配置、机器人身份及官方判罚链路"));
    window_.appendLog(config_.penaltyHandling=="local"?QStringLiteral("判罚遮挡由终端执行；事件去重及效果时长仍需实机验证"):QStringLiteral("上游遮挡模式：仅在确认官方已完整执行判罚效果后使用"));
    const auto cfg=config_;
    QMetaObject::invokeMethod(video_,[this,cfg]{video_->start(cfg);},Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(udp_,[this,cfg]{udp_->start(cfg);},Qt::QueuedConnection);
    QMetaObject::invokeMethod(mqtt_,[this,cfg]{mqtt_->start(cfg);},Qt::QueuedConnection);
}
void ApplicationController::stop() {
    if(!running_) return;
    input_.setEnabled(false); running_=false; ready_=false; commands_.setConnection(false,0);
    QMetaObject::invokeMethod(mqtt_,&MqttClient::stop,Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(udp_,&UdpReceiver::stop,Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(video_,&VideoPipeline::stop,Qt::BlockingQueuedConnection);
    state_.clear(); mailbox_->clear(); {QMutexLocker lock(&mailbox_->mutex); mailbox_->state=QStringLiteral("图传已停止");}
    window_.setRunning(false); window_.setMqttStatus(false,QStringLiteral("MQTT 已停止")); refresh();
}
void ApplicationController::localMode() { if(running_) return; config_.mode="local"; config_.mqttHost="127.0.0.1"; config_.udpBind="127.0.0.1"; window_.setConfig(config_); }
void ApplicationController::refresh() {
    const auto now=QDateTime::currentMSecsSinceEpoch(); window_.refreshState(state_,now);
    const auto access=commands_.access(now);
    if(!access.control || !ready_)input_.setEnabled(false);
    window_.setOperationAccess(access);
    QImage image; QString status; bool stale; quint64 decoded,dropped,received;
    {
        QMutexLocker lock(&mailbox_->mutex); image=mailbox_->latestImage; status=mailbox_->state;
        decoded=mailbox_->decoded; dropped=mailbox_->dropped; received=mailbox_->received;
        stale=mailbox_->lastImageMs && now-mailbox_->lastImageMs>config_.videoTimeoutMs;
        if(running_ && mailbox_->lastPacketMs && now-mailbox_->lastPacketMs>config_.videoTimeoutMs) status=QStringLiteral("图传断流，原因待确认；可能为网络或比赛机制");
        else if(stale) status=QStringLiteral("画面已过期 · %1").arg(status);
    }
    if(access.redCard || access.localMask || stale) image={};
    if(access.localMask)status=access.penaltyText;
    window_.setVideo(image,stale,status,decoded,dropped,received);
}
void ApplicationController::saveReport(const QString& path) {
    if(path.isEmpty()) return;
    const auto now=QDateTime::currentMSecsSinceEpoch(); QJsonObject report{{"mqtt_ready",ready_},{"running",running_},{"robot_id",config_.robotId},{"competition",config_.competition}};
    const auto access=commands_.access(now);
    report.insert("access",QJsonObject{{"control",access.control},{"performance",access.performance},{"exchange17",access.exchange17},{"exchange42",access.exchange42},{"reason",access.controlReason},{"local_mask",access.localMask},{"penalty",access.penaltyText}});
    QJsonObject states; for(const auto& topic:topics::subscriptions()) states.insert(topic,QJsonObject{{"fresh",state_.fresh(topic,now)},{"fields",QJsonObject::fromVariantMap(state_.fields(topic))}});
    report.insert("states",states);
    {QMutexLocker lock(&mailbox_->mutex);report.insert("video",QJsonObject{{"decoded",static_cast<qint64>(mailbox_->decoded)},{"received",static_cast<qint64>(mailbox_->received)},{"dropped",static_cast<qint64>(mailbox_->dropped)},{"state",mailbox_->state}});}
    QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); if(f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(report).toJson());
}
}

