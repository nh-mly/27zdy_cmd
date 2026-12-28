#pragma once
#include <QByteArray>
#include <QString>
#include <google/protobuf/message.h>
#include <memory>
namespace rm {
class MessageCodec {
public:
    static QByteArray encode(const google::protobuf::Message& message);
    static std::unique_ptr<google::protobuf::Message> decode(const QString& topic, const QByteArray& data, QString* error = nullptr);
    static QString validateCommand(const QString& topic, const QByteArray& data);
};
}

