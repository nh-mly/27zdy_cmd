#include "HevcDecoder.h"
#include <vector>
#include <cstring>
extern "C" {
#include <libavutil/error.h>
}
namespace {
QString avError(int code) { char text[AV_ERROR_MAX_STRING_SIZE]{}; av_strerror(code,text,sizeof(text)); return QString::fromUtf8(text); }
struct Nal { int type; QByteArray bytes; };
std::vector<Nal> splitNals(const QByteArray& bytes) {
    struct Start { qsizetype offset, prefix; }; std::vector<Start> starts;
    for (qsizetype i = 0; i + 3 < bytes.size();) {
        if (bytes[i] == 0 && bytes[i+1] == 0 && bytes[i+2] == 1) { starts.push_back({i,3}); i += 3; }
        else if (bytes[i] == 0 && bytes[i+1] == 0 && bytes[i+2] == 0 && bytes[i+3] == 1) { starts.push_back({i,4}); i += 4; }
        else ++i;
    }
    std::vector<Nal> nals;
    for (size_t i = 0; i < starts.size(); ++i) {
        const auto start = starts[i]; const auto end = i + 1 < starts.size() ? starts[i+1].offset : bytes.size();
        if (end - start.offset >= start.prefix + 2) nals.push_back({(static_cast<unsigned char>(bytes[start.offset + start.prefix]) >> 1) & 0x3f, bytes.mid(start.offset, end - start.offset)});
    }
    return nals;
}
}
namespace rm {
HevcDecoder::~HevcDecoder() { sws_freeContext(scaler_); av_frame_free(&frame_); avcodec_free_context(&context_); }
bool HevcDecoder::open(QString* error) {
    if (context_) return true;
    const auto* codec = avcodec_find_decoder(AV_CODEC_ID_HEVC);
    if (!codec) { *error = QStringLiteral("FFmpeg 缺少 HEVC 解码器"); return false; }
    context_ = avcodec_alloc_context3(codec); frame_ = av_frame_alloc();
    if (!context_ || !frame_) { *error = QStringLiteral("解码器内存分配失败"); return false; }
    context_->thread_count = 2; context_->thread_type = FF_THREAD_SLICE; context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
    const int result = avcodec_open2(context_, codec, nullptr);
    if (result < 0) { *error = avError(result); avcodec_free_context(&context_); return false; } return true;
}
void HevcDecoder::reset() { if (context_) avcodec_flush_buffers(context_); synchronized_ = false; }
QImage HevcDecoder::decode(const QByteArray& bytes, QString* status) {
    if (!open(status)) return {};
    bool randomAccess = false;
    for (const auto& nal : splitNals(bytes)) {
        if (nal.type == 32) vps_ = nal.bytes;
        else if (nal.type == 33) sps_ = nal.bytes;
        else if (nal.type == 34) pps_ = nal.bytes;
        else if (nal.type >= 16 && nal.type <= 21) randomAccess = true;
    }
    QByteArray packetBytes = bytes;
    if (!synchronized_) {
        if (!randomAccess || vps_.isEmpty() || sps_.isEmpty() || pps_.isEmpty()) { *status = QStringLiteral("已收包，等待 H.265 参数集与关键帧"); return {}; }
        packetBytes = vps_ + sps_ + pps_ + bytes; synchronized_ = true;
    }
    AVPacket* packet = av_packet_alloc(); if (!packet) { *status = QStringLiteral("视频包内存分配失败"); return {}; }
    int result = av_new_packet(packet, static_cast<int>(packetBytes.size()));
    if (result < 0) { av_packet_free(&packet); *status = avError(result); return {}; }
    std::memcpy(packet->data, packetBytes.constData(), static_cast<size_t>(packetBytes.size()));
    result = avcodec_send_packet(context_, packet); av_packet_free(&packet);
    if (result < 0) { *status = QStringLiteral("解码重同步：%1").arg(avError(result)); reset(); return {}; }
    QImage latest;
    while ((result = avcodec_receive_frame(context_, frame_)) >= 0) {
        if (frame_->width < 1 || frame_->height < 1 || frame_->width > 3840 || frame_->height > 2160) { *status = QStringLiteral("视频尺寸超出基础版支持范围"); reset(); return {}; }
        scaler_ = sws_getCachedContext(scaler_, frame_->width, frame_->height, static_cast<AVPixelFormat>(frame_->format), frame_->width, frame_->height, AV_PIX_FMT_RGB24, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (!scaler_) { *status = QStringLiteral("视频色彩转换初始化失败"); return {}; }
        QImage image(frame_->width, frame_->height, QImage::Format_RGB888);
        uint8_t* output[] = {image.bits(),nullptr,nullptr,nullptr}; int strides[] = {static_cast<int>(image.bytesPerLine()),0,0,0};
        sws_scale(scaler_, frame_->data, frame_->linesize, 0, frame_->height, output, strides); latest = std::move(image); av_frame_unref(frame_);
    }
    if (result != AVERROR(EAGAIN) && result != AVERROR_EOF) { *status = QStringLiteral("解码失败：%1").arg(avError(result)); reset(); }
    else *status = latest.isNull() ? QStringLiteral("图传解码中") : QStringLiteral("图传在线");
    return latest;
}
}

