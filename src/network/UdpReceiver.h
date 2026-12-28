#pragma once
#include <QObject>
#include <QUdpSocket>
#include "core/AppConfig.h"
#include "video/VideoFrame.h"
namespace rm {
class UdpReceiver : public QObject {
    Q_OBJECT
public:
    explicit UdpReceiver(SharedVideoMailbox mailbox, QObject* parent = nullptr) : QObject(parent), mailbox_(std::move(mailbox)) {}
public slots:
    void start(rm::AppConfig config);
    void stop();
signals:
    void diagnostic(const QString& text);
private:
    QUdpSocket* socket_ = nullptr;
    SharedVideoMailbox mailbox_;
};
}

