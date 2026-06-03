#include "videoplayer.h"

/**
 * @brief 初始化音频信息
 * @return 成功返回0，失败返回负数
 *
 * 步骤：
 * 1. 初始化解码器
 * 2. 初始化音频重采样
 * 3. 初始化SDL音频子系统
 */
int VideoPlayer::initAudioInfo() {
    int ret = initDecoder(&_aDecodeCtx, &_aStream, AVMEDIA_TYPE_AUDIO);
    RET(initDecoder);

    // 初始化音频重采样
    ret = initSwr();
    RET(initSwr);

    // 初始化SDL
    ret = initSDL();
    RET(initSDL);

    return 0;
}

/**
 * @brief 初始化音频重采样
 * @return 成功返回0，失败返回负数
 *
 * 设置重采样输入输出参数，创建重采样上下文，分配frame内存。
 */
int VideoPlayer::initSwr() {
    // 重采样输入参数（从解码器获取）
    _aSwrInSpec.sampleFmt = _aDecodeCtx->sample_fmt;
    _aSwrInSpec.sampleRate = _aDecodeCtx->sample_rate;
    _aSwrInSpec.chLayout = _aDecodeCtx->channel_layout;
    _aSwrInSpec.chs = _aDecodeCtx->channels;

    // 重采样输出参数（固定为16位立体声，44100Hz）
    _aSwrOutSpec.sampleFmt = AV_SAMPLE_FMT_S16;
    _aSwrOutSpec.sampleRate = 44100;
    _aSwrOutSpec.chLayout = AV_CH_LAYOUT_STEREO;
    _aSwrOutSpec.chs = av_get_channel_layout_nb_channels(_aSwrOutSpec.chLayout);
    _aSwrOutSpec.bytesPerSampleFrame = _aSwrOutSpec.chs * av_get_bytes_per_sample(_aSwrOutSpec.sampleFmt);

    // 创建重采样上下文
    _aSwrCtx = swr_alloc_set_opts(nullptr,
                                  // 输出参数
                                  _aSwrOutSpec.chLayout,
                                  _aSwrOutSpec.sampleFmt,
                                  _aSwrOutSpec.sampleRate,
                                  // 输入参数
                                  _aSwrInSpec.chLayout,
                                  _aSwrInSpec.sampleFmt,
                                  _aSwrInSpec.sampleRate,
                                  0, nullptr);
    if (!_aSwrCtx) {
        qDebug() << "swr_alloc_set_opts error";
        return -1;
    }

    // 初始化重采样上下文
    int ret = swr_init(_aSwrCtx);
    RET(swr_init);

    // 分配输入frame
    _aSwrInFrame = av_frame_alloc();
    if (!_aSwrInFrame) {
        qDebug() << "av_frame_alloc error";
        return -1;
    }

    // 分配输出frame
    _aSwrOutFrame = av_frame_alloc();
    if (!_aSwrOutFrame) {
        qDebug() << "av_frame_alloc error";
        return -1;
    }

    // 为输出frame的data[0]分配内存（最多4096个采样）
    ret = av_samples_alloc(_aSwrOutFrame->data,
                           _aSwrOutFrame->linesize,
                           _aSwrOutSpec.chs,
                           4096, _aSwrOutSpec.sampleFmt, 1);
    RET(av_samples_alloc);

    return 0;
}

/**
 * @brief 释放音频资源
 *
 * 清空音频包列表，释放解码器、重采样上下文、frame，关闭SDL音频设备。
 */
void VideoPlayer::freeAudio() {
    _aSwrOutIdx = 0;
    _aSwrOutSize = 0;
    _aTime = 0;
    _aCanFree = false;
    _aSeekTime = -1;

    clearAudioPktList();
    avcodec_free_context(&_aDecodeCtx);
    swr_free(&_aSwrCtx);
    av_frame_free(&_aSwrInFrame);
    if (_aSwrOutFrame) {
        av_freep(&_aSwrOutFrame->data[0]); // 释放手动分配的内存
        av_frame_free(&_aSwrOutFrame);
    }

    // 停止并关闭音频设备
    SDL_PauseAudio(1);
    SDL_CloseAudio();
}

/**
 * @brief SDL音频回调静态函数（转发给成员函数）
 */
void VideoPlayer::sdlAudioCallbackFunc(void *userdata, uint8_t *stream, int len) {
    VideoPlayer *player = (VideoPlayer *)userdata;
    player->sdlAudioCallback(stream, len);
}

/**
 * @brief 初始化SDL音频设备
 * @return 成功返回0，失败返回负数
 */
int VideoPlayer::initSDL() {
    SDL_AudioSpec spec;
    spec.freq = _aSwrOutSpec.sampleRate;
    spec.format = AUDIO_S16LSB;
    spec.channels = _aSwrOutSpec.chs;
    spec.samples = 512;
    spec.callback = sdlAudioCallbackFunc;
    spec.userdata = this;

    if (SDL_OpenAudio(&spec, nullptr)) {
        qDebug() << "SDL_OpenAudio error" << SDL_GetError();
        return -1;
    }

    _sdlBufferSamples = spec.samples;

    return 0;
}

/**
 * @brief 添加音频包到列表
 * @param pkt 待添加的包
 */
void VideoPlayer::addAudioPkt(AVPacket &pkt) {
    _aMutex.lock();
    _aPktList.push_back(pkt);
    _aMutex.signal();
    _aMutex.unlock();
}

/**
 * @brief 清空音频包列表
 */
void VideoPlayer::clearAudioPktList() {
    _aMutex.lock();
    for (AVPacket &pkt : _aPktList) {
        av_packet_unref(&pkt);
    }
    _aPktList.clear();
    _aMutex.unlock();
}

/**
 * @brief SDL音频回调函数（在音频线程中调用）
 * @param stream 目标缓冲区
 * @param len 需要填充的字节数
 *
 * 从重采样输出缓冲区拷贝PCM数据到SDL缓冲区，如果数据不足则解码新的音频包。
 */
void VideoPlayer::sdlAudioCallback(Uint8 *stream, int len) {
    // 清零（静音）
    SDL_memset(stream, 0, len);

    while (len > 0) {
        if (_state == Paused) break;
        if (_state == Stopped) {
            _aCanFree = true;
            break;
        }

        // 如果当前PCM数据已经用完，解码新的包
        if (_aSwrOutIdx >= _aSwrOutSize) {
            _aSwrOutSize = decodeAudio();
            _aSwrOutIdx = 0;
            if (_aSwrOutSize <= 0) {
                // 没有数据时输出静音
                _aSwrOutSize = 1024;
                memset(_aSwrOutFrame->data[0], 0, _aSwrOutSize);
            }
        }

        // 本次可填充的大小
        int fillLen = _aSwrOutSize - _aSwrOutIdx;
        fillLen = std::min(fillLen, len);

        // 计算音量
        int volumn = _mute ? 0 : ((_volumn * 1.0 / Max) * SDL_MIX_MAXVOLUME);

        // 混合音频数据到缓冲区（支持音量调整）
        SDL_MixAudio(stream,
                     _aSwrOutFrame->data[0] + _aSwrOutIdx,
                     fillLen, volumn);

        len -= fillLen;
        stream += fillLen;
        _aSwrOutIdx += fillLen;
    }
}

/**
 * @brief 解码音频包，返回重采样后的PCM数据大小
 * @return 重采样输出的字节数，0表示无数据
 *
 * 从音频包列表中取出一个包，解码得到AVFrame，然后重采样为指定格式。
 * 更新音频时钟 _aTime。
 */
int VideoPlayer::decodeAudio() {
    _aMutex.lock();

    if (_aPktList.empty() || _state == Stopped) {
        _aMutex.unlock();
        return 0;
    }

    // 取出头部包
    AVPacket pkt = _aPktList.front();
    _aPktList.pop_front();

    _aMutex.unlock();

    // 更新音频时钟
    if (pkt.pts != AV_NOPTS_VALUE) {
        _aTime = av_q2d(_aStream->time_base) * pkt.pts;
        emit timeChanged(this);
    }

    // 如果当前时间早于seek目标，丢弃此包
    if (_aSeekTime >= 0) {
        if (_aTime < _aSeekTime) {
            av_packet_unref(&pkt);
            return 0;
        } else {
            _aSeekTime = -1;
        }
    }

    // 发送包到解码器
    int ret = avcodec_send_packet(_aDecodeCtx, &pkt);
    av_packet_unref(&pkt);
    RET(avcodec_send_packet);

    // 接收解码后的frame
    ret = avcodec_receive_frame(_aDecodeCtx, _aSwrInFrame);
    if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
        return 0;
    } else RET(avcodec_receive_frame);

    // 计算重采样输出的样本数
    int outSamples = av_rescale_rnd(_aSwrOutSpec.sampleRate,
                                    _aSwrInFrame->nb_samples,
                                    _aSwrInSpec.sampleRate, AV_ROUND_UP);

    // 执行重采样
    ret = swr_convert(_aSwrCtx,
                      _aSwrOutFrame->data,
                      outSamples,
                      (const uint8_t **)_aSwrInFrame->data,
                      _aSwrInFrame->nb_samples);
    RET(swr_convert);

    // 返回输出数据大小（字节）
    return ret * _aSwrOutSpec.bytesPerSampleFrame;
}
