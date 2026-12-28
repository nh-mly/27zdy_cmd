#include "FrameAssembler.h"
#include "protocol/ProtocolLimits.h"
#include <QtEndian>
namespace rm {
void FrameAssembler::erase(quint16 id, bool loss) {
    auto it = frames_.find(id); if (it == frames_.end()) return;
    bufferedBytes_ -= it->received; frames_.erase(it);
    if (loss) { ++dropped_; discontinuity_ = true; }
}
void FrameAssembler::reset() { frames_.clear(); bufferedBytes_ = 0; lastDelivered_.reset(); lastDeliveryMs_ = 0; discontinuity_ = true; }
bool FrameAssembler::expire(qint64 now) {
    bool lost = false;
    const auto ids = frames_.keys();
    for (auto id : ids) if (now - frames_[id].createdMs > timeoutMs_) { erase(id, true); lost = true; }
    if (lastDelivered_ && now - lastDeliveryMs_ > 1500) { lastDelivered_.reset(); discontinuity_ = true; }
    return lost;
}
std::optional<EncodedFrame> FrameAssembler::push(const QByteArray& packet, qint64 now) {
    expire(now);
    if (packet.size() <= limits::HeaderSize || packet.size() > limits::MaxDatagram) { ++dropped_; discontinuity_ = true; return {}; }
    const auto* p = reinterpret_cast<const uchar*>(packet.constData());
    const quint16 id = qFromBigEndian<quint16>(p), index = qFromBigEndian<quint16>(p + 2);
    const quint32 total = qFromBigEndian<quint32>(p + 4);
    const auto payload = packet.mid(limits::HeaderSize);
    if (total == 0 || total > limits::MaxFrameBytes || payload.size() > total || index >= total) { ++dropped_; discontinuity_ = true; return {}; }
    if (lastDelivered_) { const auto distance = static_cast<quint16>(id - *lastDelivered_); if (distance == 0 || distance >= 0x8000) return {}; }
    if (!frames_.contains(id)) {
        if (frames_.size() >= limits::MaxPendingFrames) {
            auto oldest = frames_.begin(); for (auto it = frames_.begin(); it != frames_.end(); ++it) if (it->createdMs < oldest->createdMs) oldest = it;
            erase(oldest.key(), true);
        }
        frames_.insert(id, Partial{total, now, {}, 0});
    }
    auto& f = frames_[id];
    if (f.total != total) { erase(id, true); return {}; }
    if (f.chunks.contains(index)) { if (f.chunks[index] != payload) erase(id, true); return {}; }
    if (f.chunks.size() >= 8192 || f.received + payload.size() > total || bufferedBytes_ + payload.size() > static_cast<qsizetype>(limits::MaxPendingBytes)) {
        erase(id, true); return {};
    }
    f.chunks.insert(index, payload); f.received += payload.size(); bufferedBytes_ += payload.size();
    if (f.received != f.total) return {};
    int expected = 0; QByteArray joined; joined.reserve(static_cast<qsizetype>(f.total));
    for (auto it = f.chunks.cbegin(); it != f.chunks.cend(); ++it) {
        if (it.key() != expected++) { erase(id, true); return {}; } joined.append(it.value());
    }
    if (lastDelivered_ && static_cast<quint16>(id - *lastDelivered_) != 1) discontinuity_ = true;
    const bool lost = discontinuity_; erase(id, false); lastDelivered_ = id; lastDeliveryMs_ = now;
    const auto ids = frames_.keys();
    for (auto other : ids) if (static_cast<quint16>(other - id) >= 0x8000) erase(other, true);
    discontinuity_ = false;
    return EncodedFrame{id, joined, lost};
}
}

