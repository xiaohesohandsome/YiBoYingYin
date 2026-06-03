#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>

enum class ExportMode {
    SubtitleOnly = 0,
    SoftSubtitle = 1,
    HardSubtitle = 2,
    Both = 3
};

/**
 * @brief 字幕嵌入与导出器
 *
 * 支持将 SRT 字幕文件嵌入到视频中，生成：
 * 1. 软字幕：字幕作为独立轨道 mux 到 MP4/MKV（不烧录）
 * 2. 硬字幕：使用 FFmpeg subtitles 滤镜烧录到视频
 * 3. 仅字幕：直接导出 SRT 文件
 *
 * 支持自定义字幕样式参数。
 */
class SubtitleEmbedder : public QObject
{
    Q_OBJECT
public:
    explicit SubtitleEmbedder(QObject* parent = nullptr);
    ~SubtitleEmbedder() override;

    bool exportSubtitle(const QString& subtitlePath,
                       const QString& outputPath,
                       ExportMode mode,
                       const QString& videoPath = QString());

    /**
     * @brief 生成软字幕 MP4/MKV
     * @param videoPath 源视频路径
     * @param subtitlePath SRT 字幕路径
     * @param outputPath 输出路径
     * @return 是否成功
     */
    bool createSoftSubtitle(const QString& videoPath,
                           const QString& subtitlePath,
                           const QString& outputPath);

    /**
     * @brief 生成硬字幕（烧录字幕）视频
     * @param videoPath 源视频路径
     * @param subtitlePath SRT 字幕路径
     * @param outputPath 输出路径
     * @return 是否成功
     */
    bool createHardSubtitle(const QString& videoPath,
                           const QString& subtitlePath,
                           const QString& outputPath);

    /**
     * @brief 复制字幕文件到目标位置
     * @param subtitlePath 源字幕路径
     * @param outputPath 目标路径
     * @return 是否成功
     */
    bool copySubtitleFile(const QString& subtitlePath, const QString& outputPath);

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
    void exportFinished(const QString& outputPath);
    void exportFailed(const QString& error);

private:
    bool runFfmpegCommand(const QStringList& args, const QString& description);
    bool checkCanceled();
    QString generateAssFromSrt(const QString& srtPath, const QString& outputPath);
    QString getDefaultOutputPath(const QString& videoPath, const QString& subtitlePath, ExportMode mode);

    std::atomic_bool* m_cancelFlag = nullptr;
    QString m_lastError;
};

QString exportModeToString(ExportMode mode);
