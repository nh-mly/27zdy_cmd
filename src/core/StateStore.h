#pragma once
#include <QObject>
#include <QHash>
#include <QVariantMap>
namespace rm {
class StateStore : public QObject {
    Q_OBJECT
public:
    explicit StateStore(QObject* parent = nullptr) : QObject(parent) {}
    bool apply(const QString& topic, const QByteArray& bytes, qint64 nowMs, QString* error = nullptr);
    QVariantMap fields(const QString& topic) const;
    bool fresh(const QString& topic, qint64 nowMs) const;
    void clear();
signals:
    void changed();
private:
    struct Entry { QVariantMap fields; qint64 receivedMs = 0; };
    QHash<QString, Entry> entries_;
};
}

