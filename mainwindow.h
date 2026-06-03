#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QAction>
#include <QMessageBox>
#include <QListWidget>
#include <QFileDialog>
#include <QSettings>
#include <QCheckBox>
#include <QLineEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QProgressDialog>
#include <QThread>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QColorDialog>
#include <QFontMetrics>
#include <memory>

#include "videoplayer.h"
#include "videoslider.h"
#include "videowidget.h"
#include "subtitlejob.h"
#include "subtitleworker.h"
#include "subtitlebatchworker.h"
#include "translationmanager.h"
#include "subtitleembedder.h"
#include "subtitleconverter.h"

/**
 * @brief 主窗口类
 *
 * 整合播放器、视频显示、字幕生成、字幕导出等功能。
 * 负责 UI 布局、信号槽连接、用户交互响应。
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    // ----- 播放器相关槽函数 -----
    void onPlayerStateChanged(VideoPlayer *player);
    void onPlayerTimeChanged(VideoPlayer *player);
    void onPlayerInitFinished(VideoPlayer *player);
    void onPlayerPlayFailed(VideoPlayer *player);
    void onSliderClicked(VideoSlider *slider);
    void on_stopBtn_clicked();
    void on_openFileBtn_clicked();
    void on_currentSlider_valueChanged(int value);
    void on_volumnSlider_valueChanged(int value);
    void on_playBtn_clicked();
    void on_muteBtn_clicked();

    // ----- 播放列表相关槽函数 -----
    void on_playlistBtn_clicked();                 // 显示/隐藏播放列表
    void on_addFilesBtn_clicked();                 // 添加文件
    void on_selectDirBtn_clicked();                // 添加目录
    void on_removeSelectedBtn_clicked();           // 删除选中
    void on_clearListBtn_clicked();                // 清空列表
    void on_fileListWidget_itemDoubleClicked(QListWidgetItem *item); // 双击播放

    // ----- 字幕菜单功能槽函数 -----
    void on_subtitleFunc1_clicked();                // 生成原字幕
    void on_subtitleFunc2_clicked();                // 生成中文字幕

    // ----- 字幕生成与翻译槽函数 -----
    void onSubtitleFinished(const QString& srtPath); // 单个字幕生成完成
    void onSubtitleFailed(const QString& msg);       // 单个字幕生成失败
    void onSubtitleCanceled();                        // 单个字幕生成取消
    void onActionGenerateAllSubtitles();              // 批量生成所有字幕
    void onBatchSubtitleFinished();                   // 批量生成完成
    void onBatchSubtitleProgress(const QString& progressText); // 批量生成进度
    void onSubtitleSettings();                         // 打开字幕设置对话框

    // 翻译相关
    void handleSubtitleTranslationFinished(const QString& translatedPath);
    void handleProgressUpdated(int current, int total);
    void handleTranslationError(const QString& error);

    // ----- 字幕导出槽函数 -----
    void onExportSoftSubtitle();                // 导出软字幕
    void onExportHardSubtitle();                 // 导出硬字幕（烧录）
    void onExportBoth();                         // 导出两种字幕
    void onExportProgress(int current, int total, const QString& status);
    void onExportFinished(const QString& outputPath);
    void onExportFailed(const QString& error);

private:
    // ----- 核心播放器对象 -----
    VideoPlayer *_player;

    // ----- UI 控件 -----
    QWidget *mainWidget;                // 主容器
    VideoWidget *videoWidget;            // 视频显示区域
    QPushButton *openFileBtn;            // 打开文件按钮
    QPushButton *playBtn;                // 播放/暂停
    QPushButton *stopBtn;                // 停止
    QPushButton *muteBtn;                // 静音
    QPushButton *subtitlesBtn;           // 字幕及翻译按钮
    QPushButton *playlistBtn;             // 播放列表显示/隐藏
    VideoSlider *currentSlider;           // 播放进度条
    VideoSlider *volumnSlider;            // 音量进度条
    QLabel *currentLabel;                 // 当前时间显示
    QLabel *timeSplitLabel;               // "/" 分隔符
    QLabel *durationLabel;                 // 总时长显示
    QLabel *volumnLabel;                   // 音量数值显示
    QMenu *subtitlesMenu;                  // 字幕下拉菜单

    // ----- 播放列表控件 -----
    QWidget *playlistWidget;               // 播放列表容器
    QListWidget *fileListWidget;           // 视频文件列表
    QPushButton *addFilesBtn;              // 添加文件按钮
    QPushButton *selectDirBtn;             // 添加目录按钮
    QPushButton *removeSelectedBtn;        // 删除选中按钮
    QPushButton *clearListBtn;             // 清空列表按钮
    QPushButton *listSubtitleBtn;          // 一键生成字幕按钮
    QVBoxLayout *playlistLayout;           // 播放列表布局
    QHBoxLayout *videoAndPlaylistLayout;    // 视频+播放列表的水平布局
    bool isPlaylistVisible;                 // 播放列表是否显示

    // ----- 字幕生成相关 -----
    std::unique_ptr<SubtitleJob> subtitleJob_; // 管理一次生成任务（未使用）
    QString currentMediaPath_;                 // 当前媒体文件路径

    QThread* subtitleThread_ = nullptr;        // 字幕生成线程
    SubtitleWorker* subtitleWorker_ = nullptr; // 字幕生成工作对象
    QProgressDialog* subtitleProgress_ = nullptr; // 进度对话框
    SubtitleBatchWorker* subtitleBatchWorker_ = nullptr; // 批量字幕工作器
    QString m_modelPathOverride;                 // 用户临时选择的模型路径

    // ----- 字幕设置（持久化）-----
    QString subtitleModelPath_;         // 模型文件路径
    bool    subtitleUseGpu_ = true;     // 是否使用GPU
    int     subtitleGpuDevice_ = 0;     // GPU设备号
    QString subtitleLanguage_ = "auto"; // 识别语言

    bool    subtitleEnablePreprocess_ = true;  // 音频预处理开关
    bool    subtitleEnablePostProcess_ = true;  // 字幕后处理开关

    // 翻译配置
    QString translationService_ = "none";  // "baidu", "tencent", "local", "none"
    QString baiduAppId_;
    QString baiduSecretKey_;
    QString tencentSecretId_;
    QString tencentSecretKey_;
    QString localModelDir_;
    QString localPythonPath_;

    // ----- 字幕导出相关 -----
    SubtitleEmbedder* subtitleEmbedder_ = nullptr;     // 字幕嵌入导出器
    QThread* exportThread_ = nullptr;                   // 导出线程
    QString currentSubtitlePath_;                       // 当前字幕文件路径
    bool wasPlayingBeforeExport_ = false;               // 导出前是否正在播放

    // ----- 私有工具函数 -----
    QString getTimeText(int value);                    // 格式化时间
    bool isVideoFile(const QString &fileName);         // 判断是否为视频文件
    bool isFileInPlaylist(const QString &filePath);    // 检查文件是否已在播放列表
    void addVideoToPlaylist(const QString &filePath);  // 添加视频到播放列表（去重）
    void applyGeneratedSubtitle(const QString& path);  // 应用生成的字幕
    void loadSubtitleSettings();                        // 加载字幕设置
    void saveSubtitleSettings() const;                  // 保存字幕设置
    void generateSubtitleInternal(bool needTranslate);  // 内部字幕生成逻辑
    void startTranslation(const QString& sourceSrtPath, const QString& targetSrtPath); // 启动翻译
    void onSubtitleGenerated(const QString& srtPath, const QString& detectedLanguage);
    void onTranslationFinished(const QString& srtPath); // 翻译完成处理
    void exportSubtitle(ExportMode mode);               // 字幕导出逻辑
    void exportSubtitleFile(SubtitleFormat format);     // 导出指定格式字幕文件
    void applyTheme();                                   // 应用全局主题样式
    void showMessage(const QString& title, const QString& text, QMessageBox::Icon icon = QMessageBox::Information);
};

#endif // MAINWINDOW_H
