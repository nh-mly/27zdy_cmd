#pragma once
#include <QObject>
#include <QHash>
#include <QElapsedTimer>
#include "rm2027.pb.h"
namespace rm {
class CommandService : public QObject {
    Q_OBJECT
public:
    explicit CommandService(QObject* parent = nullptr) : QObject(parent) { clock_.start(); }
    void setConnection(bool ready, quint64 generation) { ready_ = ready; generation_ = generation; if (!ready) last_.clear(); }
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
};
}

