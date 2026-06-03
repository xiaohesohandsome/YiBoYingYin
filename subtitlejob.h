#pragma once

#include <QObject>
#include <QProcess>
#include <QProgressDialog>
#include <QTemporaryDir>
#include <memory>

/**
 * @brief 字幕生成任务类（基于外部 whisper 可执行文件）
 *
 * 通过调用外部 whisper 命令行工具生成字幕。
 * 步骤：ffmpeg 提取音频 -> whisper 转录 -> 返回 SRT 路径。
 * 支持取消、进度显示。
 */
class SubtitleJob : public QObject {
    Q_OBJECT
public:
    explicit SubtitleJob(QWidget* parentForDialogs = nullptr, QObject* parent = nullptr);
    ~SubtitleJob() override;

    /**
     * @brief 启动字幕生成
     * @param mediaPath 视频/音频文件路径
     * @param whisperExe whisper 可执行文件路径
     * @param modelPath 模型文件路径
     */
    void start(const QString& mediaPath,
               const QString& whisperExe,
               const QString& modelPath);

    void cancel(); // 取消任务

    void setThreadHint(int threads) { threadHint_ = threads; }
    void setExtraWhisperArgs(const QStringList& args) { extraWhisperArgs_ = args; }

signals:
    void finished(const QString& srtPath);     // 成功：返回生成的 .srt 路径
    void canceled();                            // 用户取消
    void error(const QString& message);         // 失败：错误信息

private slots:
    void onAudioDone(int code, QProcess::ExitStatus st);
    void onWhisperDone(int code, QProcess::ExitStatus st);
    void onAnyError(QProcess::ProcessError);

private:
    void startFfmpeg();
    void startWhisper();

    QWidget* parentForDialogs_ = nullptr;
    std::unique_ptr<QProgressDialog> progress_;
    std::unique_ptr<QTemporaryDir> tmpDir_;
    QString mediaPath_;
    QString whisperExe_;
    QString modelPath_;
    QString pcmPath_;
    QString outSrtPath_;

    QProcess* ffProc_ = nullptr;
    QProcess* whProc_ = nullptr;

    int threadHint_ = -1;
    QStringList extraWhisperArgs_;
};
