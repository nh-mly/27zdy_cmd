#include "VideoWidget.h"
#include <QPainter>
#include <QLinearGradient>
namespace rm {
VideoWidget::VideoWidget(QWidget* parent) : QWidget(parent) { setMinimumSize(640,360); setFocusPolicy(Qt::StrongFocus); setMouseTracking(true); }
void VideoWidget::setFrame(const QImage& image, bool stale) { image_ = image; stale_ = stale; update(); }
void VideoWidget::setMessage(const QString& message) { if (message_ != message) { message_ = message; update(); } }
void VideoWidget::paintEvent(QPaintEvent*) {
    QPainter p(this); p.fillRect(rect(), QColor("#080f19"));
    if (!image_.isNull()) {
        const auto size = image_.size().scaled(this->size(),Qt::KeepAspectRatio);
        const QRect target(QPoint((width()-size.width())/2,(height()-size.height())/2),size);
        p.drawImage(target,image_);
        if (stale_) { p.fillRect(rect(),QColor(0,0,0,150)); p.setPen(QColor("#ffcb71")); p.drawText(rect(),Qt::AlignCenter,QStringLiteral("画面已过期 · 等待图传恢复")); }
    } else {
        p.setPen(QPen(QColor("#142238"),1));
        for (int x = 0; x < width(); x += 48) p.drawLine(x,0,x,height());
        for (int y = 0; y < height(); y += 48) p.drawLine(0,y,width(),y);
        p.setPen(QColor("#b5c5d9")); auto font = p.font(); font.setPointSize(16); p.setFont(font);
        p.drawText(rect().adjusted(30,0,-30,-24),Qt::AlignCenter|Qt::TextWordWrap,message_);
        font.setPointSize(10); p.setFont(font); p.setPen(QColor("#647a96"));
        p.drawText(rect().adjusted(20,60,-20,0),Qt::AlignCenter,QStringLiteral("官方图传  /  UDP 3334  /  H.265"));
    }
}
}

