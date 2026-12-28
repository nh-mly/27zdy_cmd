#pragma once
#include <QObject>
#include <QThread>
#include <QTimer>
#include "core/StateStore.h"
#include "core/AppConfig.h"
#include "network/MqttClient.h"
#include "network/UdpReceiver.h"
#include "services/CommandService.h"
#include "services/InputService.h"
#include "video/VideoPipeline.h"
#include "ui/MainWindow.h"
namespace rm {
class ApplicationController : public QObject {
    Q_OBJECT
public:
    explicit ApplicationController(QString configPath,QObject* parent=nullptr);
    ~ApplicationController() override;
    MainWindow& window() { return window_; }
    StateStore& state() { return state_; }
    SharedVideoMailbox mailbox() const { return mailbox_; }
    void start();
    void stop();
    void localMode();
    void saveReport(const QString& path);
private:
    void refresh();
    MainWindow window_;
    StateStore state_;
    CommandService commands_;
    InputService input_;
    QThread networkThread_, videoThread_;
    SharedVideoMailbox mailbox_=std::make_shared<VideoMailbox>();
    MqttClient* mqtt_;
    UdpReceiver* udp_;
    VideoPipeline* video_;
    QTimer refreshTimer_;
    QString configPath_;
    AppConfig config_;
    bool running_=false, ready_=false;
    bool shuttingDown_=false;
};
}

