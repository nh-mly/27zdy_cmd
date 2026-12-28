#pragma once
#include <QObject>
#include <QTimer>
#include <QPoint>
#include <QElapsedTimer>
#include "CommandService.h"
class QWidget;
namespace rm {
class InputService : public QObject {
    Q_OBJECT
public:
    InputService(QWidget* captureArea, CommandService* commands, QObject* parent = nullptr);
    bool enabled() const { return enabled_; }
public slots:
    void setEnabled(bool enabled);
signals:
    void enabledChanged(bool enabled);
protected:
    bool eventFilter(QObject* object, QEvent* event) override;
private:
    void send();
    void clear();
    QWidget* capture_;
    CommandService* commands_;
    QTimer timer_;
    quint32 keys_ = 0;
    int dx_ = 0, dy_ = 0, wheel_ = 0;
    bool enabled_ = false, left_ = false, right_ = false, mid_ = false;
    QPoint anchor_;
};
}

