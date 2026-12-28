#pragma once
#include "AppConfig.h"
#include "StateStore.h"
#include <QSet>
namespace rm {
struct OperationAccess {
    bool control = false, performance = false, exchange17 = false, exchange42 = false;
    bool genericCommands = false, localMask = false, redCard = false;
    QString controlReason, performanceReason, penaltyText, maskText;
};
class MatchPolicy {
public:
    void configure(const AppConfig& config);
    void observe(const QString& topic, const StateStore& state, qint64 nowMs);
    OperationAccess access(const StateStore& state, qint64 nowMs) const;
    QString validate(const QString& topic, const QByteArray& payload, const StateStore& state, qint64 nowMs) const;
    bool performanceLocked() const { return performanceLocked_; }
private:
    QString controlReason(const StateStore& state, qint64 nowMs) const;
    AppConfig config_;
    bool configured_ = false, performanceLocked_ = false, redCard_ = false, overheat_ = false;
    quint32 round_ = 0;
    QSet<QString> penaltyEvents_;
    qint64 blackoutUntil_ = 0, effectUntil_ = 0;
    int lastPenaltyType_ = 0;
};
}
