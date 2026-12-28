#include "StateStore.h"
#include "protocol/MessageCodec.h"
#include "protocol/Topics.h"
#include <google/protobuf/descriptor.h>
#include <cmath>
namespace rm {
bool StateStore::apply(const QString& topic, const QByteArray& bytes, qint64 now, QString* error) {
    auto m = MessageCodec::decode(topic, bytes, error); if (!m) return false;
    const auto* d = m->GetDescriptor(); const auto* r = m->GetReflection(); QVariantMap values;
    for (int i = 0; i < d->field_count(); ++i) {
        const auto* f = d->field(i);
        if (f->is_repeated()) {
            QVariantList array;
            for (int j = 0; j < r->FieldSize(*m, f); ++j) {
                if (f->cpp_type() == google::protobuf::FieldDescriptor::CPPTYPE_UINT32) array.append(r->GetRepeatedUInt32(*m, f, j));
                else if (f->cpp_type() == google::protobuf::FieldDescriptor::CPPTYPE_INT32) array.append(r->GetRepeatedInt32(*m, f, j));
            }
            values.insert(QString::fromStdString(f->name()), array); continue;
        }
        if (!r->HasField(*m, f)) continue;
        QVariant v;
        switch (f->cpp_type()) {
        case google::protobuf::FieldDescriptor::CPPTYPE_UINT32: v = r->GetUInt32(*m, f); break;
        case google::protobuf::FieldDescriptor::CPPTYPE_UINT64: v = QVariant::fromValue<qulonglong>(r->GetUInt64(*m, f)); break;
        case google::protobuf::FieldDescriptor::CPPTYPE_INT32: v = r->GetInt32(*m, f); break;
        case google::protobuf::FieldDescriptor::CPPTYPE_BOOL: v = r->GetBool(*m, f); break;
        case google::protobuf::FieldDescriptor::CPPTYPE_FLOAT: {
            auto n = r->GetFloat(*m, f); if (!std::isfinite(n)) { if (error) *error = QStringLiteral("状态中包含非有限浮点数"); return false; } v = n; break;
        }
        case google::protobuf::FieldDescriptor::CPPTYPE_STRING: { const auto s = r->GetString(*m, f); v = QByteArray(s.data(), static_cast<qsizetype>(s.size())); break; }
        default: continue;
        }
        values.insert(QString::fromStdString(f->name()), v);
    }
    // Each received message is a snapshot; absent optional fields stay unknown.
    entries_.insert(topic, Entry{values, now}); emit changed(); return true;
}
QVariantMap StateStore::fields(const QString& topic) const { return entries_.value(topic).fields; }
bool StateStore::fresh(const QString& topic, qint64 now) const {
    const auto it = entries_.constFind(topic); if (it == entries_.cend()) return false;
    const qint64 maxAge = topic == topics::Dynamic ? 1500 : (topic == topics::Game ? 2000 : 3500);
    return now >= it->receivedMs && now - it->receivedMs <= maxAge;
}
void StateStore::clear() { entries_.clear(); emit changed(); }
}

