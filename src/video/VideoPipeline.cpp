#include "VideoPipeline.h"
#include <QDateTime>
namespace rm {
void VideoPipeline::start(AppConfig config) {
    stop(); videoTimeoutMs_ = config.videoTimeoutMs; assembler_ = FrameAssembler(config.fragmentTimeoutMs); decoder_ = std::make_unique<HevcDecoder>();
    QString error; if (!decoder_->open(&error)) { QMutexLocker lock(&mailbox_->mutex); mailbox_->state = error; return; }
    timer_ = new QTimer(this); timer_->setInterval(2); timer_->setTimerType(Qt::PreciseTimer);
    connect(timer_, &QTimer::timeout, this, &VideoPipeline::process); timer_->start(); lastInputMs_ = 0; streamTimedOut_ = false;
}
void VideoPipeline::stop() {
    if (timer_) { timer_->stop(); delete timer_; timer_ = nullptr; }
    decoder_.reset(); assembler_.reset();
}
void VideoPipeline::process() {
    std::deque<QByteArray> packets; bool overflow;
    { QMutexLocker lock(&mailbox_->mutex); packets.swap(mailbox_->packets); mailbox_->packetBytes = 0; overflow = mailbox_->overflow; mailbox_->overflow = false; }
    if (overflow) { assembler_.reset(); decoder_->reset(); }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (lastInputMs_ && now - lastInputMs_ > videoTimeoutMs_ && !streamTimedOut_) { assembler_.reset(); decoder_ = std::make_unique<HevcDecoder>(); streamTimedOut_ = true; }
    const auto droppedBefore = assembler_.dropped();
    if (assembler_.expire(now)) decoder_->reset();
    for (const auto& packet : packets) {
        lastInputMs_ = now; streamTimedOut_ = false;
        auto assembled = assembler_.push(packet, now); if (!assembled) continue;
        if (assembled->discontinuity) decoder_->reset();
        QString status; auto image = decoder_->decode(assembled->bytes, &status);
        QMutexLocker lock(&mailbox_->mutex); mailbox_->state = status;
        if (!image.isNull()) { mailbox_->latestImage = std::move(image); mailbox_->lastImageMs = QDateTime::currentMSecsSinceEpoch(); ++mailbox_->decoded; }
    }
    QMutexLocker lock(&mailbox_->mutex); mailbox_->dropped += assembler_.dropped() - droppedBefore;
}
}
