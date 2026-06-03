#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <QList>

class AudioPreprocessor;
class SubtitlePostProcessor;

/**
 * @brief 字幕生成配置结构
 */
struct SubtitleGenConfig {
    QString videoPath;
    QString outputSrtPath;
    QString modelPath;
    bool useGpu = false;
    int gpuDevice = 0;
    QString language = "auto";
    bool translateToChinese = false;

    bool enableAudioPreprocess = true;
    bool enableDenoise = true;
    bool enableNormalize = true;
    bool enableSilenceRemoval = true;

    bool enablePostProcess = true;
    bool postProcessSentenceSplit = true;
    bool postProcessShortMerge = true;
    bool postProcessDuplicateRemoval = true;
    bool postProcessTermReplacement = false;

    int maxCharsPerSubtitle = 40;
    qint64 minDurationMs = 500;
    qint64 maxDurationMs = 8000;
};

/**
 * @brief 字幕生成工作类（支持预处理+分段+后处理）
 *
 * 封装字幕生成任务的完整流程：
 * 1. 音频预处理（降噪、标准化、静音检测）
 * 2. Whisper 分段转写
 * 3. 字幕后处理（断句优化、短句合并、重复消除）
 *
 * 完成后发射 finished/failed/canceled 信号。
 */
class SubtitleWorker : public QObject {
    Q_OBJECT
public:
    explicit SubtitleWorker(QObject* parent = nullptr);
    ~SubtitleWorker() override;

    void setConfig(const SubtitleGenConfig& config);
    SubtitleGenConfig config() const { return m_config; }

public slots:
    void start();
    void requestCancel() { cancel_.store(true); }

signals:
    void progressChanged(int current, int total, const QString& status);
    void finished(const QString& srtPath, const QString& detectedLanguage);
    void failed(const QString& msg);
    void canceled();

private:
    bool checkCanceled() { return cancel_.load(); }

    SubtitleGenConfig m_config;
    std::atomic_bool cancel_{false};
};
