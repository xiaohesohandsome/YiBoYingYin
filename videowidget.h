#ifndef VIDEOWIDGET_H
#define VIDEOWIDGET_H

#include <QWidget>
#include <QImage>
#include <QMenu>
#include <QAction>
#include <QVector>
#include "videoplayer.h"
#include "subtitleentry.h"

/**
 * @brief 视频显示组件，负责渲染视频帧和字幕
 *
 * 主要功能：
 * - 显示解码后的视频帧
 * - 自动加载和显示字幕
 * - 提供右键菜单切换字幕模式（关闭、原字幕、中文字幕）
 * - 字幕与播放时间同步
 */
class VideoWidget : public QWidget {
    Q_OBJECT
public:
    enum class SubtitleMode {
        Off,        // 关闭字幕
        Original,   // 原字幕
        Chinese     // 中文字幕
    };

    explicit VideoWidget(QWidget *parent = nullptr);
    ~VideoWidget();

    void setSubtitleMode(SubtitleMode mode);
    void setVideoPlayer(VideoPlayer *player);
    void setCurrentVideoFile(const QString &videoPath);
    bool tryLoadSubtitle(const QString &subtitlePath);
    void clearSubtitle();

public slots:
    void onPlayerFrameDecoded(VideoPlayer *player, uint8_t *data, VideoPlayer::VideoSwsSpec &spec);
    void onPlayerStateChanged(VideoPlayer *player);
    void enableSubtitle(bool enable);
    void updateSubtitleTime();

private:
    // 核心数据
    QImage *_image = nullptr;
    QRect _rect;
    VideoPlayer *_player = nullptr;
    QString _currentVideoPath;

    // 字幕相关
    QMenu *_contextMenu = nullptr;
    QAction *_subtitleOnAction = nullptr;
    QAction *_subtitleOffAction = nullptr;
    QAction *_subtitleZhAction = nullptr;
    QTimer *_subtitleTimer = nullptr;
    QString _currentSubtitlePath;
    bool _subtitleEnabled = false;
    bool _preferChinese = false;
    QVector<SubtitleEntry> _subtitleEntries; // 字幕条目列表

    SubtitleMode _mode = SubtitleMode::Off;

    // 私有函数
    void paintEvent(QPaintEvent *event) override;
    void freeImage();
    void parseSubtitleFile(const QString &filePath);
    QString getSubtitleForTime(qint64 timeMs);
    void drawSubtitle(QPainter &painter);
    QString findMatchingSubtitle(const QString &videoPath);
    QString findChineseSubtitle(const QString &videoPath);
    void resetSubtitleData();
    qint64 parseTimeStringToMs(const QString &timeStr);
};

#endif // VIDEOWIDGET_H
