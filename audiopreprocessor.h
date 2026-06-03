#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QPair>
#include <atomic>

/**
 * @brief 音频预处理配置结构
 */
struct AudioPreprocessConfig {
    bool enableDenoise = true;
    QString denoiseNoiseType = "l";
    int denoiseNoiseLevel = -25;
    int denoiseSmoothFactor = 3;

    bool enableNormalize = true;
    double normalizeLevel = -20.0;

    bool enableSilenceRemoval = true;
    double silenceThresholdDb = -30.0;
    int silenceMinDurationMs = 500;
    int silencePaddingMs = 100;

    int targetSampleRate = 16000;
    int targetChannels = 1;
};

/**
 * @brief 音频片段结构
 */
struct AudioSegment {
    QString filePath;
    qint64 startTimeMs;
    qint64 endTimeMs;
    qint64 durationMs;
    bool isValid;

    AudioSegment() : startTimeMs(0), endTimeMs(0), durationMs(0), isValid(false) {}

    AudioSegment(const QString& path, qint64 start, qint64 end)
        : filePath(path), startTimeMs(start), endTimeMs(end),
          durationMs(end - start), isValid(true) {}
};

/**
 * @brief 音频预处理器
 *
 * 在 whisper 转录前对音频进行预处理，包括：
 * 1. 降噪：使用 FFmpeg afftdn 滤镜去除背景噪声
 * 2. 响度标准化：使用 loudnorm 滤镜标准化音频响度
 * 3. 静音检测与分段：使用 silencedetect 检测静音区域
 * 4. 音频分段：根据静音区域将长音频切分为多个语音片段
 *
 * 这些预处理可以：
 * - 降低 whisper 处理总时长
 * - 提高长视频识别稳定性
 * - 为分段并行处理创造条件
 */
class AudioPreprocessor : public QObject
{
    Q_OBJECT
public:
    explicit AudioPreprocessor(QObject* parent = nullptr);
    ~AudioPreprocessor() override;

    /**
     * @brief 设置预处理配置
     */
    void setConfig(const AudioPreprocessConfig& config) { m_config = config; }

    /**
     * @brief 获取当前配置
     */
    AudioPreprocessConfig config() const { return m_config; }

    /**
     * @brief 对音频进行完整预处理（降噪+标准化+分段）
     * @param inputPath 输入音视频文件路径
     * @param outputDir 输出目录（为空则使用系统临时目录）
     * @return 生成的音频片段列表
     */
    QList<AudioSegment> preprocess(const QString& inputPath, const QString& outputDir = QString());

    /**
     * @brief 仅进行降噪和标准化（不分段）
     * @param inputPath 输入音频路径
     * @param outputPath 输出音频路径
     * @return 是否成功
     */
    bool processAudio(const QString& inputPath, const QString& outputPath);

    /**
     * @brief 检测音频中的静音区域
     * @param inputPath 输入音频路径
     * @return 静音区域列表 (startMs, endMs)
     */
    QList<QPair<qint64, qint64>> detectSilenceRegions(const QString& inputPath);

    /**
     * @brief 根据静音区域切分音频
     * @param inputPath 输入音频路径
     * @param silenceRegions 静音区域列表
     * @param outputDir 输出目录
     * @return 音频片段列表
     */
    QList<AudioSegment> splitBySilence(const QString& inputPath,
                                       const QList<QPair<qint64, qint64>>& silenceRegions,
                                       const QString& outputDir);

    /**
     * @brief 设置取消标志
     */
    void setCancelFlag(std::atomic_bool* flag) { m_cancelFlag = flag; }

    /**
     * @brief 请求取消当前操作
     */
    void cancel() { if (m_cancelFlag) m_cancelFlag->store(true); }

    /**
     * @brief 获取最后一条错误信息
     */
    QString getLastError() const { return m_lastError; }

signals:
    void progressChanged(int current, int total, const QString& status);

private:
    bool runFfmpegCommand(const QStringList& args, const QString& description);
    bool runFfmpegCommandWithOutput(const QStringList& args, QString& output);
    qint64 parseDurationToMs(const QString& duration);
    bool checkCanceled();

    AudioPreprocessConfig m_config;
    std::atomic_bool* m_cancelFlag = nullptr;
    QString m_lastError;
};

QString msToTimeString(qint64 ms);
