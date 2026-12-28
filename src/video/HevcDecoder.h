#pragma once
#include <QImage>
#include <QByteArray>
#include <QString>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
namespace rm {
class HevcDecoder {
public:
    HevcDecoder() = default;
    ~HevcDecoder();
    HevcDecoder(const HevcDecoder&) = delete;
    HevcDecoder& operator=(const HevcDecoder&) = delete;
    bool open(QString* error);
    void reset();
    QImage decode(const QByteArray& bytes, QString* status);
private:
    AVCodecContext* context_ = nullptr;
    AVFrame* frame_ = nullptr;
    SwsContext* scaler_ = nullptr;
    bool synchronized_ = false;
    QByteArray vps_, sps_, pps_;
};
}

