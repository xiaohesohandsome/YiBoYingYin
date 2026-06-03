#include "videoplayer.h"
#include <thread>
extern "C" {
#include <libavutil/imgutils.h>
}

/**
 * @brief 初始化视频信息
 * @return 成功返回0，失败返回负数
 */
int VideoPlayer::initVideoInfo() {
    int ret = initDecoder(&_vDecodeCtx, &_vStream, AVMEDIA_TYPE_VIDEO);
    RET(initDecoder);

    // 初始化像素格式转换
    ret = initSws();
    RET(initSws);

    return 0;
}

/**
 * @brief 初始化像素格式转换（SWS）
 * @return 成功返回0，失败返回负数
 *
 * 将解码后的视频帧转换为 RGB24 格式，并调整尺寸为16的倍数。
 */
int VideoPlayer::initSws() {
    int inW = _vDecodeCtx->width;
    int inH = _vDecodeCtx->height;

    // 输出参数：宽高调整为16的倍数（某些格式要求）
    _vSwsOutSpec.width = inW >> 4 << 4;   // 先除以16再乘以16
    _vSwsOutSpec.height = inH >> 4 << 4;
    _vSwsOutSpec.pixFmt = AV_PIX_FMT_RGB24;
    _vSwsOutSpec.size = av_image_get_buffer_size(_vSwsOutSpec.pixFmt,
                                                 _vSwsOutSpec.width,
                                                 _vSwsOutSpec.height, 1);

    // 创建转换上下文
    _vSwsCtx = sws_getContext(inW, inH, _vDecodeCtx->pix_fmt,
                              _vSwsOutSpec.width, _vSwsOutSpec.height, _vSwsOutSpec.pixFmt,
                              SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!_vSwsCtx) {
        qDebug() << "sws_getContext error";
        return -1;
    }

    // 分配输入frame
    _vSwsInFrame = av_frame_alloc();
    if (!_vSwsInFrame) {
        qDebug() << "av_frame_alloc error";
        return -1;
    }

    // 分配输出frame
    _vSwsOutFrame = av_frame_alloc();
    if (!_vSwsOutFrame) {
        qDebug() << "av_frame_alloc error";
        return -1;
    }

    // 为输出frame分配图像缓冲区
    int ret = av_image_alloc(_vSwsOutFrame->data,
                             _vSwsOutFrame->linesize,
                             _vSwsOutSpec.width,
                             _vSwsOutSpec.height,
                             _vSwsOutSpec.pixFmt,
                             1);
    RET(av_image_alloc);

    return 0;
}

/**
 * @brief 添加视频包到列表
 * @param pkt 待添加的包
 */
void VideoPlayer::addVideoPkt(AVPacket &pkt) {
    _vMutex.lock();
    _vPktList.push_back(pkt);
    _vMutex.signal();
    _vMutex.unlock();
}

/**
 * @brief 清空视频包列表
 */
void VideoPlayer::clearVideoPktList() {
    _vMutex.lock();
    for (AVPacket &pkt : _vPktList) {
        av_packet_unref(&pkt);
    }
    _vPktList.clear();
    _vMutex.unlock();
}

/**
 * @brief 释放视频资源
 */
void VideoPlayer::freeVideo() {
    clearVideoPktList();
    avcodec_free_context(&_vDecodeCtx);
    av_frame_free(&_vSwsInFrame);
    if (_vSwsOutFrame) {
        av_freep(&_vSwsOutFrame->data[0]); // 释放手动分配的内存
        av_frame_free(&_vSwsOutFrame);
    }
    sws_freeContext(_vSwsCtx);
    _vSwsCtx = nullptr;
    _vStream = nullptr;
    _vTime = 0;
    _vCanFree = false;
    _vSeekTime = -1;
}

/**
 * @brief 视频解码线程主函数
 *
 * 循环从视频包列表中取出包，解码并转换格式，然后通过信号发送给显示组件。
 * 如果存在音频，则等待音频时钟同步。
 */
void VideoPlayer::decodeVideo() {
    while (true) {
        // 暂停且无seek时等待
        if (_state == Paused && _vSeekTime == -1) {
            continue;
        }

        if (_state == Stopped) {
            _vCanFree = true;
            break;
        }

        _vMutex.lock();
        if (_vPktList.empty()) {
            _vMutex.unlock();
            continue;
        }

        // 取出头部包
        AVPacket pkt = _vPktList.front();
        _vPktList.pop_front();
        _vMutex.unlock();

        // 更新视频时钟
        if (pkt.dts != AV_NOPTS_VALUE) {
            _vTime = av_q2d(_vStream->time_base) * pkt.dts;
        }

        // 发送到解码器
        int ret = avcodec_send_packet(_vDecodeCtx, &pkt);
        av_packet_unref(&pkt);
        CONTINUE(avcodec_send_packet);

        while (true) {
            ret = avcodec_receive_frame(_vDecodeCtx, _vSwsInFrame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                break;
            } else BREAK(avcodec_receive_frame);

            // 如果当前时间早于seek目标，丢弃该帧
            if (_vSeekTime >= 0) {
                if (_vTime < _vSeekTime) {
                    continue;
                } else {
                    _vSeekTime = -1;
                }
            }

            // 像素格式转换
            sws_scale(_vSwsCtx,
                      _vSwsInFrame->data, _vSwsInFrame->linesize,
                      0, _vDecodeCtx->height,
                      _vSwsOutFrame->data, _vSwsOutFrame->linesize);

            // 如果有音频，进行音视频同步（等待音频时钟）
            if (_hasAudio) {
                while (_vTime > _aTime && _state == Playing) {
                    SDL_Delay(1);
                }
            }

            // 拷贝转换后的图像数据并发送信号
            uint8_t *data = (uint8_t *)av_malloc(_vSwsOutSpec.size);
            memcpy(data, _vSwsOutFrame->data[0], _vSwsOutSpec.size);
            emit frameDecoded(this, data, _vSwsOutSpec);
            qDebug() << "渲染了一帧" << _vTime << _aTime;
        }
    }
}
