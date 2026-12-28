#pragma once
#include <QByteArray>
#include <QMap>
#include <optional>
namespace rm {
struct EncodedFrame { quint16 id; QByteArray bytes; bool discontinuity; };
class FrameAssembler {
public:
    explicit FrameAssembler(int timeoutMs = 120) : timeoutMs_(timeoutMs) {}
    std::optional<EncodedFrame> push(const QByteArray& packet, qint64 nowMs);
    bool expire(qint64 nowMs);
    void reset();
    quint64 dropped() const { return dropped_; }
    qsizetype bufferedBytes() const { return bufferedBytes_; }
private:
    struct Partial { quint32 total; qint64 createdMs; QMap<quint16,QByteArray> chunks; qsizetype received = 0; };
    void erase(quint16 id, bool loss);
    QMap<quint16,Partial> frames_;
    qsizetype bufferedBytes_ = 0;
    quint64 dropped_ = 0;
    int timeoutMs_;
    std::optional<quint16> lastDelivered_;
    qint64 lastDeliveryMs_ = 0;
    bool discontinuity_ = true;
};
}

