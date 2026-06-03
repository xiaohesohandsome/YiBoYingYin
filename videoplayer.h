#ifndef VIDEOPLAYER_H
#define VIDEOPLAYER_H

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <QObject>
#include <QDebug>
#include <list>
#include "condmutex.h"

/**
 * @def ERROR_BUF
 * 定义错误缓冲区，用于存储 av_strerror 的输出
 */
#define ERROR_BUF \
char errbuf[1024]; \
    av_strerror(ret, errbuf, sizeof (errbuf));

/**
 * @def CODE
 * 检查返回值 ret，如果小于0则打印错误并执行指定代码块
 */
#define CODE(func,code) \
if (ret < 0) { \
        ERROR_BUF; \
        qDebug() << #func << "error" << errbuf; \
        code; \
}

/**
 * @def END
 * 检查返回值，失败时调用 fataError() 并返回
 */
#define END(func) CODE(func,fataError(); return;)

/**
 * @def RET
 * 检查返回值，失败时直接返回 ret
 */
#define RET(func) CODE(func, return ret;)

/**
 * @def CONTINUE
 * 检查返回值，失败时继续循环（continue）
 */
#define CONTINUE(func) CODE(func, continue;)

/**
 * @def BREAK
 * 检查返回值，失败时跳出循环（break）
 */
#define BREAK(func) CODE(func, break;)

/**
 * @brief 视频播放器类，基于 FFmpeg + SDL
 *
 * 负责音视频文件的解封装、解码、音视频同步，并提供播放控制接口。
 * 音频通过 SDL 播放，视频通过信号将解码后的帧传递给 VideoWidget 显示。
 * 支持播放、暂停、停止、跳转、音量控制、静音等功能。
 */
class VideoPlayer : public QObject {
    Q_OBJECT
public:
    // 播放器状态枚举
    typedef enum {
        Stopped = 0,  // 停止状态
        Playing,      // 播放中
        Paused        // 暂停
    } State;

    // 音量范围枚举
    typedef enum {
        Min = 0,      // 最小音量
        Max = 100     // 最大音量
    } Volumn;

    // 视频帧规格结构体，传递给外部用于显示
    typedef struct {
        int width;               // 图像宽度
        int height;              // 图像高度
        AVPixelFormat pixFmt;    // 像素格式（固定为 RGB24）
        int size;                // 图像数据大小（字节）
    } VideoSwsSpec;

    explicit VideoPlayer(QObject *parent = nullptr);
    ~VideoPlayer();

    /** 播放（如果已停止则启动读取线程，否则恢复播放） */
    void play();
    /** 暂停播放 */
    void pause();
    /** 停止播放并释放资源 */
    void stop();
    /** 是否正在播放中 */
    bool isPlaying();
    /** 获取当前状态 */
    State getState();
    /** 设置要播放的文件名 */
    void setFilename(QString &filename);
    /** 获取当前播放的文件路径 */
    QString getCurrentFile() const { return _filename; }

    /** 获取总时长（秒） */
    int getDuration();
    /** 获取当前播放时间（秒） */
    int getTime();
    /** 跳转到指定时间（秒） */
    void setTime(int seekTime);
    /** 设置音量（0-100） */
    void setVolumn(int volumn);
    /** 获取当前音量 */
    int getVolumn();
    /** 设置静音状态 */
    void setMute(bool mute);
    /** 获取静音状态 */
    bool isMute();
    /** 获取当前播放时间（毫秒），用于字幕同步，已补偿SDL音频缓冲延迟 */
    qint64 getCurrentTimeMs() const {
        double delaySec = 0.0;
        if (_aSwrOutSpec.sampleRate > 0 && _aSwrOutSpec.chs > 0) {
            double sdlBufferSec = static_cast<double>(_sdlBufferSamples) / _aSwrOutSpec.sampleRate;
            int bytesPerSample = 2 * _aSwrOutSpec.chs;
            double internalBufSec = 0.0;
            if (_aSwrOutSize > _aSwrOutIdx && bytesPerSample > 0) {
                internalBufSec = static_cast<double>(_aSwrOutSize - _aSwrOutIdx) / (bytesPerSample * _aSwrOutSpec.sampleRate);
            }
            delaySec = sdlBufferSec + internalBufSec + 0.08;
        }
        double adjustedTime = _aTime - delaySec;
        if (adjustedTime < 0) adjustedTime = 0;
        return static_cast<qint64>(adjustedTime * 1000);
    }

signals:
    /** 播放器状态改变信号 */
    void stateChanged(VideoPlayer *player);
    /** 播放时间改变信号（每秒多次） */
    void timeChanged(VideoPlayer *player);
    /** 初始化完成信号（音频/视频流已准备好） */
    void initFinished(VideoPlayer *player);
    /** 播放失败信号 */
    void playFailed(VideoPlayer *player);
    /** 视频帧解码完成信号，携带图像数据和规格 */
    void frameDecoded(VideoPlayer *player, uint8_t *data, VideoSwsSpec &spec);

private:
    /******** 音频相关成员 ********/
    typedef struct {
        int sampleRate;          // 采样率
        AVSampleFormat sampleFmt; // 采样格式
        int chLayout;            // 声道布局
        int chs;                 // 声道数
        int bytesPerSampleFrame; // 每采样帧字节数
    } AudioSwrSpec;

    AVCodecContext *_aDecodeCtx = nullptr;      // 音频解码上下文
    AVStream *_aStream = nullptr;                // 音频流
    std::list<AVPacket> _aPktList;               // 音频包列表
    CondMutex _aMutex;                           // 音频包列表锁
    SwrContext *_aSwrCtx = nullptr;              // 音频重采样上下文
    AudioSwrSpec _aSwrInSpec;                    // 重采样输入参数
    AudioSwrSpec _aSwrOutSpec;                   // 重采样输出参数
    AVFrame *_aSwrInFrame = nullptr;             // 重采样输入帧
    AVFrame *_aSwrOutFrame = nullptr;            // 重采样输出帧
    int _aSwrOutIdx = 0;                          // 当前输出缓冲区读取索引
    int _aSwrOutSize = 0;                         // 当前输出缓冲区有效大小
    int _volumn = Max;                            // 当前音量
    bool _mute = false;                           // 静音标志
    double _aTime = 0;                            // 音频时钟（秒）
    bool _hasAudio = false;                       // 是否有音频流
    bool _aCanFree = false;                       // 音频资源是否可以释放（用于线程同步）
    int _aSeekTime = -1;                           // 音频 seek 目标时间（秒）
    int _sdlBufferSamples = 512;                    // SDL缓冲区样本数

    /** 初始化音频信息：解码器、重采样、SDL */
    int initAudioInfo();
    /** 初始化音频重采样 */
    int initSwr();
    /** 初始化 SDL 音频设备 */
    int initSDL();
    /** 添加音频包到列表 */
    void addAudioPkt(AVPacket &pkt);
    /** 清空音频包列表 */
    void clearAudioPktList();
    /** SDL 音频回调静态函数 */
    static void sdlAudioCallbackFunc(void *userdata, Uint8 *stream, int len);
    /** SDL 音频回调成员函数 */
    void sdlAudioCallback(Uint8 *stream, int len);
    /** 解码一个音频包，返回重采样后 PCM 大小 */
    int decodeAudio();

    /******** 视频相关成员 ********/
    AVCodecContext *_vDecodeCtx = nullptr;       // 视频解码上下文
    AVStream *_vStream = nullptr;                 // 视频流
    AVFrame *_vSwsInFrame = nullptr;              // 像素转换输入帧
    AVFrame *_vSwsOutFrame = nullptr;             // 像素转换输出帧
    SwsContext *_vSwsCtx = nullptr;               // 像素转换上下文
    VideoSwsSpec _vSwsOutSpec;                    // 输出图像规格
    std::list<AVPacket> _vPktList;                 // 视频包列表
    CondMutex _vMutex;                             // 视频包列表锁
    double _vTime = 0;                              // 视频时钟（秒）
    bool _hasVideo = false;                         // 是否有视频流
    bool _vCanFree = false;                         // 视频资源是否可以释放
    int _vSeekTime = -1;                            // 视频 seek 目标时间（秒）

    /** 初始化视频信息：解码器、像素转换 */
    int initVideoInfo();
    /** 初始化像素格式转换 */
    int initSws();
    /** 添加视频包到列表 */
    void addVideoPkt(AVPacket &pkt);
    /** 清空视频包列表 */
    void clearVideoPktList();
    /** 视频解码线程函数 */
    void decodeVideo();

    /******** 公共成员 ********/
    State _state = Stopped;                // 当前状态
    bool _fmtCtxCanFree = false;            // 解封装上下文是否可以释放
    QString _filename;                      // 当前文件名
    AVFormatContext *_fmtCtx = nullptr;      // 解封装上下文
    int _seekTime = -1;                      // 外部设置的 seek 目标时间

    /** 初始化解码器（根据媒体类型） */
    int initDecoder(AVCodecContext **decodeCtx, AVStream **stream, AVMediaType type);

    /** 改变状态并发送信号 */
    void setState(State state);
    /** 读取文件数据的主循环（运行在独立线程） */
    void readFile();
    /** 释放所有资源（等待子线程结束） */
    void free();
    /** 释放音频资源 */
    void freeAudio();
    /** 释放视频资源 */
    void freeVideo();
    /** 发生致命错误时调用 */
    void fataError();
};

#endif // VIDEOPLAYER_H
