#pragma once
#include <QObject>
#include <QHash>
#include <QElapsedTimer>
#include "rm2027.pb.h"
#include "core/MatchPolicy.h"
namespace rm {
class CommandService : public QObject {
    Q_OBJECT
public:
    explicit CommandService(QObject* parent = nullptr) : QObject(parent) { clock_.start(); }
    void setConnection(bool ready, quint64 generation) { ready_ = ready; generation_ = generation; if (!ready) last_.clear(); }
    void configure(const AppConfig& config, const StateStore* state) { policy_.configure(config); state_ = state; }
    void observe(const QString& topic, qint64 nowMs) { if (state_) policy_.observe(topic, *state_, nowMs); }
    OperationAccess access(qint64 nowMs) const { return state_ ? policy_.access(*state_, nowMs) : OperationAccess{}; }
    bool common(quint32 type, quint32 parameter);
    bool performance(quint32 shooter, quint32 chassis);
    bool custom(const QByteArray& data);
    bool keyboard(const rm2027::KeyboardMouseControl& input);
signals:
    void publishRequested(const QString& topic, const QByteArray& payload, quint64 generation);
    void feedback(const QString& text);
private:
    bool submit(const QString& topic, const google::protobuf::Message& message);
    bool ready_ = false;
    quint64 generation_ = 0;
    QHash<QString, qint64> last_;
    QElapsedTimer clock_;
    MatchPolicy policy_;
    const StateStore* state_ = nullptr;
};
}

