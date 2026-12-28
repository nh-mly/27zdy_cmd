#include "UdpReceiver.h"
#include "protocol/ProtocolLimits.h"
#include <QDateTime>
namespace rm {
void UdpReceiver::start(AppConfig config) {
    stop(); socket_ = new QUdpSocket(this);
    socket_->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, 4 * 1024 * 1024);
    if (!socket_->bind(QHostAddress(config.udpBind), static_cast<quint16>(config.udpPort), QUdpSocket::DontShareAddress)) {
        const auto text = QStringLiteral("UDP 绑定失败 %1:%2：%3").arg(config.udpBind).arg(config.udpPort).arg(socket_->errorString());
        { QMutexLocker lock(&mailbox_->mutex); mailbox_->state = text; }
        emit diagnostic(text); stop(); return;
    }
    emit diagnostic(QStringLiteral("UDP 已监听 %1:%2").arg(config.udpBind).arg(config.udpPort));
    connect(socket_, &QUdpSocket::readyRead, this, [this] {
        while (socket_->hasPendingDatagrams()) {
            if (socket_->pendingDatagramSize() < limits::HeaderSize || socket_->pendingDatagramSize() > limits::MaxDatagram) {
                socket_->readDatagram(nullptr, 0); QMutexLocker lock(&mailbox_->mutex); ++mailbox_->dropped; continue;
            }
            QByteArray packet(static_cast<qsizetype>(socket_->pendingDatagramSize()), Qt::Uninitialized);
            if (socket_->readDatagram(packet.data(), packet.size()) != packet.size()) continue;
            QMutexLocker lock(&mailbox_->mutex);
            if (mailbox_->packetBytes + packet.size() > 4 * 1024 * 1024 || mailbox_->packets.size() >= 4096) {
                mailbox_->dropped += mailbox_->packets.size(); mailbox_->packets.clear(); mailbox_->packetBytes = 0; mailbox_->overflow = true;
            }
            mailbox_->packetBytes += packet.size(); mailbox_->packets.push_back(std::move(packet));
            ++mailbox_->received; mailbox_->lastPacketMs = QDateTime::currentMSecsSinceEpoch();
        }
    });
}
void UdpReceiver::stop() { if (socket_) { socket_->close(); delete socket_; socket_ = nullptr; } }
}

