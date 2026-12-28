#include "InputService.h"
#include "protocol/ProtocolLimits.h"
#include <QApplication>
#include <QWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QCursor>
#include <algorithm>
namespace rm {
InputService::InputService(QWidget* area, CommandService* commands, QObject* parent) : QObject(parent), capture_(area), commands_(commands) {
    qApp->installEventFilter(this); timer_.setInterval(limits::ControlIntervalMs); timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &InputService::send);
}
void InputService::clear() { keys_ = 0; dx_ = dy_ = wheel_ = 0; left_ = right_ = mid_ = false; }
void InputService::setEnabled(bool enabled) {
    if (enabled == enabled_) return;
    clear(); enabled_ = enabled;
    if (enabled) {
        capture_->setFocus(); anchor_ = capture_->mapToGlobal(capture_->rect().center()); QCursor::setPos(anchor_);
        capture_->setCursor(Qt::BlankCursor); capture_->grabMouse(); capture_->grabKeyboard(); timer_.start();
    } else {
        timer_.stop(); capture_->releaseMouse(); capture_->releaseKeyboard(); capture_->unsetCursor();
        // May be rate-limited or disconnected; the robot MUST implement a watchdog.
        send();
        QTimer::singleShot(limits::ControlIntervalMs + 2, this, [this] { if (!enabled_) { clear(); send(); } });
    }
    emit enabledChanged(enabled);
}
void InputService::send() {
    rm2027::KeyboardMouseControl m;
    m.set_mouse_x(dx_); m.set_mouse_y(dy_); m.set_mouse_z(wheel_);
    m.set_left_button_down(left_); m.set_right_button_down(right_); m.set_mid_button_down(mid_); m.set_keyboard_value(keys_);
    commands_->keyboard(m); dx_ = dy_ = wheel_ = 0;
}
bool InputService::eventFilter(QObject* object, QEvent* event) {
    if (!enabled_) return QObject::eventFilter(object, event);
    if (event->type() == QEvent::ApplicationDeactivate || (object == capture_ && event->type() == QEvent::FocusOut)) { setEnabled(false); return false; }
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        auto* e = static_cast<QKeyEvent*>(event);
        if (e->key() == Qt::Key_Escape) { setEnabled(false); return true; }
        if (e->isAutoRepeat()) return true;
        const int mapping[] = {Qt::Key_W,Qt::Key_S,Qt::Key_A,Qt::Key_D,Qt::Key_Shift,Qt::Key_Control,Qt::Key_Q,Qt::Key_E,Qt::Key_R,Qt::Key_F,Qt::Key_G,Qt::Key_Z,Qt::Key_X,Qt::Key_C,Qt::Key_V,Qt::Key_B};
        for (int i = 0; i < 16; ++i) if (e->key() == mapping[i]) { if (event->type() == QEvent::KeyPress) keys_ |= (1U << i); else keys_ &= ~(1U << i); }
        return true;
    }
    if (event->type() == QEvent::MouseMove) {
        auto* e = static_cast<QMouseEvent*>(event); const auto delta = e->globalPosition().toPoint() - anchor_;
        dx_ = std::clamp(dx_ + delta.x(), -32767, 32767); dy_ = std::clamp(dy_ - delta.y(), -32767, 32767);
        if (!delta.isNull()) QCursor::setPos(anchor_); return true;
    }
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
        const auto b = static_cast<QMouseEvent*>(event)->buttons(); left_ = b.testFlag(Qt::LeftButton); right_ = b.testFlag(Qt::RightButton); mid_ = b.testFlag(Qt::MiddleButton); return true;
    }
    if (event->type() == QEvent::Wheel) { wheel_ += static_cast<QWheelEvent*>(event)->angleDelta().y(); return true; }
    return QObject::eventFilter(object, event);
}
}
