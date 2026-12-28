#pragma once
#include <QByteArray>
#include <QImage>
#include <QString>
#include <QMutex>
#include <QMutexLocker>
#include <deque>
#include <memory>
namespace rm {
struct VideoMailbox {
    QMutex mutex;
    std::deque<QByteArray> packets;
    qsizetype packetBytes = 0;
    bool overflow = false;
    QImage latestImage;
    QString state = QStringLiteral("图传未启动");
    quint64 decoded = 0, dropped = 0, received = 0;
    qint64 lastImageMs = 0, lastPacketMs = 0;
    void clear() {
        QMutexLocker lock(&mutex); packets.clear(); packetBytes = 0; overflow = false;
        latestImage = {}; state = QStringLiteral("等待图传"); decoded = dropped = received = 0; lastImageMs = lastPacketMs = 0;
    }
};
using SharedVideoMailbox = std::shared_ptr<VideoMailbox>;
}

