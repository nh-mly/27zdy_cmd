#pragma once
#include <QObject>
#include <QTimer>
#include "core/AppConfig.h"
#include "VideoFrame.h"
#include "FrameAssembler.h"
#include "HevcDecoder.h"
namespace rm {
class VideoPipeline : public QObject {
    Q_OBJECT
public:
    explicit VideoPipeline(SharedVideoMailbox mailbox, QObject* parent = nullptr) : QObject(parent), mailbox_(std::move(mailbox)) {}
public slots:
    void start(rm::AppConfig config);
    void stop();
private:
    void process();
    SharedVideoMailbox mailbox_;
    QTimer* timer_ = nullptr;
    FrameAssembler assembler_;
    std::unique_ptr<HevcDecoder> decoder_;
    qint64 lastInputMs_ = 0;
    bool streamTimedOut_ = false;
    int videoTimeoutMs_ = 1500;
};
}

