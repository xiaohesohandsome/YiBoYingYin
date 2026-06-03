#pragma once

#include <QObject>
#include <QThread>
#include <QList>
#include <atomic>

struct SubtitleConfig {
    QString modelPath;
    bool    useGpu = true;
    int     gpuDevice = 0;
    QString language = "auto";
    bool    translateToChinese = false;

    bool    enablePreprocess = true;
    bool    enablePostProcess = true;

    QString translationService;
    QString baiduAppId;
    QString baiduSecretKey;
    QString tencentSecretId;
    QString tencentSecretKey;
    QString localModelDir;
    QString localPythonPath;
};

class SubtitleWorker;

class SubtitleBatchWorker : public QObject {
    Q_OBJECT
public:
    explicit SubtitleBatchWorker(QObject* parent = nullptr);

    void setVideos(const QList<QString>& videoPaths, const SubtitleConfig& cfg);
    void start();
    void requestCancel() { cancel_.store(true); }

signals:
    void finished();
    void progressUpdated(const QString& text);
    void singleVideoFinished(const QString& videoPath, const QString& srtPath);
    void singleVideoFailed(const QString& videoPath, const QString& msg);

private slots:
    void onSingleFinished(const QString& srtPath, const QString& detectedLanguage);
    void onSingleFailed(const QString& msg);
    void onSingleCanceled();

private:
    void processNext();
    void finishAll();

    QList<QString>  videoPaths_;
    SubtitleConfig  cfg_;
    int             totalVideos_ = 0;
    int             currentIndex_ = 0;
    int             completedVideos_ = 0;
    int             failedVideos_ = 0;
    std::atomic_bool cancel_{false};

    QThread*        currentThread_ = nullptr;
    SubtitleWorker* currentWorker_ = nullptr;
};
