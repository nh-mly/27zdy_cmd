#pragma once
#include <QWidget>
#include <QImage>
namespace rm {
class VideoWidget : public QWidget {
    Q_OBJECT
public:
    explicit VideoWidget(QWidget* parent = nullptr);
    void setFrame(const QImage& image, bool stale);
    void setMessage(const QString& text);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QImage image_;
    bool stale_ = false;
    QString message_ = QStringLiteral("等待官方图传");
};
}

