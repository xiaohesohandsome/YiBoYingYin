#ifndef WHISPER_SUBTITLE_H
#define WHISPER_SUBTITLE_H

#include <QObject>
#include <QString>
#include <QDebug>
#include <QFile>
#include <QProcess>
#include <atomic>

#include "whisper.h"

/**
 * @brief Whisper 字幕生成封装类
 *
 * 集成 whisper.cpp 库，提供模型加载、音频转录、SRT 生成等功能。
 * 支持 CPU/GPU 推理，可通过取消标志中断长时间操作。
 */
class WhisperSubtitle : public QObject
{
    Q_OBJECT

public:
    explicit WhisperSubtitle(QObject *parent = nullptr);
    ~WhisperSubtitle();

    /**
     * @brief 加载 Whisper 模型
     * @param modelPath 模型文件路径
     * @param useGpu 是否使用 GPU
     * @param gpuDevice GPU 设备号
     * @return 是否加载成功
     */
    bool loadModel(const QString &modelPath, bool useGpu = false, int gpuDevice = 0);

    /**
     * @brief 生成视频字幕
     * @param videoPath 视频文件路径
     * @param outputSrtPath 输出 SRT 文件路径
     * @param language 语言代码（"auto", "zh", "en" 等）
     * @param translate 是否翻译为中文（whisper 原生翻译）
     * @return 是否成功
     */
    bool generateSubtitle(const QString &videoPath,
                          const QString &outputSrtPath,
                          const QString &language = "auto",
                          bool translate = false);

    /**
     * @brief 从音频文件生成字幕（不重新提取音频）
     * @param audioPath 预处理后的音频文件路径
     * @param outputSrtPath 输出 SRT 文件路径
     * @param language 语言代码
     * @param translate 是否翻译
     * @return 是否成功
     */
    bool generateSubtitleFromAudio(const QString &audioPath,
                                  const QString &outputSrtPath,
                                  const QString &language = "auto",
                                  bool translate = false);

    QString getLastError() const { return m_lastError; }

    QString detectedLanguage() const { return m_detectedLanguage; }

    /**
     * @brief 直接转录音频文件（调试用）
     */
    QString transcribeAudio(const QString &audioPath, const QString &language = "auto");

    /**
     * @brief 设置取消标志指针，以便在耗时操作中检查取消
     * @param flag 原子布尔指针
     */
    void setCancelFlag(std::atomic_bool* flag) { cancel_ = flag; }

private:
    bool extractAudioFromVideo(const QString &videoPath, QString &audioPath);
    std::vector<float> readAudioFile(const QString &audioPath);
    QString transcribePCM(const std::vector<float> &pcmf32, const QString &language, bool translate);
    bool saveTranscriptionAsSRT(const QString &transcription, const QString &outputPath);

    struct whisper_context *m_context = nullptr;
    QString m_lastError;
    QString m_detectedLanguage;
    std::atomic_bool* cancel_ = nullptr; // 指向外部取消标志，不负责生命周期
};

#endif // WHISPER_SUBTITLE_H
