#include "subtitlebatchworker.h"
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include "subtitleworker.h"
#include "translationmanager.h"

SubtitleBatchWorker::SubtitleBatchWorker(QObject* parent)
    : QObject(parent)
{
}

void SubtitleBatchWorker::setVideos(const QList<QString>& videoPaths, const SubtitleConfig& cfg) {
    videoPaths_       = videoPaths;
    cfg_              = cfg;
    totalVideos_      = videoPaths_.size();
    currentIndex_     = 0;
    completedVideos_  = 0;
    failedVideos_     = 0;
    cancel_.store(false);
}

void SubtitleBatchWorker::start() {
    if (videoPaths_.isEmpty()) {
        emit finished();
        return;
    }

    if (cfg_.modelPath.isEmpty()) {
        emit progressUpdated(tr("错误：模型路径为空，请在字幕设置中选择模型文件。"));
        emit finished();
        return;
    }

    emit progressUpdated(tr("开始批量生成字幕… 共 %1 个视频").arg(totalVideos_));
    processNext();
}

void SubtitleBatchWorker::processNext() {
    if (cancel_.load() || currentIndex_ >= totalVideos_) {
        finishAll();
        return;
    }

    QString videoPath = videoPaths_[currentIndex_];
    QFileInfo vInfo(videoPath);
    emit progressUpdated(tr("[%1/%2] 正在处理：%3")
                             .arg(currentIndex_ + 1).arg(totalVideos_).arg(vInfo.fileName()));

    currentWorker_ = new SubtitleWorker();
    currentThread_ = new QThread();

    QString outSrt = vInfo.absolutePath() + "/" + vInfo.baseName() + ".srt";

    SubtitleGenConfig config;
    config.videoPath = videoPath;
    config.outputSrtPath = outSrt;
    config.modelPath = cfg_.modelPath;
    config.language = cfg_.language;
    config.translateToChinese = false;
    config.useGpu = cfg_.useGpu;
    config.gpuDevice = cfg_.gpuDevice;
    config.enableAudioPreprocess = cfg_.enablePreprocess;
    config.enablePostProcess = cfg_.enablePostProcess;
    currentWorker_->setConfig(config);

    currentWorker_->moveToThread(currentThread_);

    connect(currentThread_, &QThread::started, currentWorker_, &SubtitleWorker::start);
    connect(currentWorker_, &SubtitleWorker::finished, this, &SubtitleBatchWorker::onSingleFinished);
    connect(currentWorker_, &SubtitleWorker::failed, this, &SubtitleBatchWorker::onSingleFailed);
    connect(currentWorker_, &SubtitleWorker::canceled, this, &SubtitleBatchWorker::onSingleCanceled);

    connect(currentWorker_, &SubtitleWorker::finished, currentThread_, &QThread::quit);
    connect(currentWorker_, &SubtitleWorker::failed, currentThread_, &QThread::quit);
    connect(currentWorker_, &SubtitleWorker::canceled, currentThread_, &QThread::quit);
    connect(currentThread_, &QThread::finished, currentWorker_, &QObject::deleteLater);
    connect(currentThread_, &QThread::finished, currentThread_, &QObject::deleteLater);

    currentThread_->start();
}

void SubtitleBatchWorker::onSingleFinished(const QString& srtPath, const QString& detectedLanguage) {
    QString videoPath = videoPaths_[currentIndex_];
    emit singleVideoFinished(videoPath, srtPath);

    bool isChinese = (detectedLanguage == "zh" || detectedLanguage == "chinese" ||
                      detectedLanguage == "yue" || detectedLanguage == "cantonese");

    if (!cancel_.load() && cfg_.translateToChinese && cfg_.translationService != "none" && !isChinese) {
        QFileInfo vInfo(videoPath);
        QString zhSrtPath = vInfo.absolutePath() + "/" + vInfo.baseName() + ".zh.srt";

        TranslationManager::Service svc = TranslationManager::None;
        if (cfg_.translationService == "baidu") svc = TranslationManager::Baidu;
        else if (cfg_.translationService == "tencent") svc = TranslationManager::Tencent;
        else if (cfg_.translationService == "local") svc = TranslationManager::Local;

        if (svc != TranslationManager::None) {
            TranslationManager* tm = TranslationManager::instance();
            TranslationManager::TranslationConfig tcfg;
            tcfg.service = svc;
            tcfg.baiduAppId = cfg_.baiduAppId;
            tcfg.baiduSecretKey = cfg_.baiduSecretKey;
            tcfg.tencentSecretId = cfg_.tencentSecretId;
            tcfg.tencentSecretKey = cfg_.tencentSecretKey;
            tcfg.localModelDir = cfg_.localModelDir;
            tcfg.localPythonPath = cfg_.localPythonPath;
            tm->setConfig(tcfg);

            emit progressUpdated(tr("[%1/%2] 正在翻译：%3")
                                     .arg(currentIndex_ + 1).arg(totalVideos_).arg(vInfo.fileName()));

            tm->translateSubtitleFile(srtPath, zhSrtPath, svc);
        }
    }

    completedVideos_++;
    currentIndex_++;
    QTimer::singleShot(0, this, &SubtitleBatchWorker::processNext);
}

void SubtitleBatchWorker::onSingleFailed(const QString& msg) {
    QString videoPath = videoPaths_[currentIndex_];
    emit singleVideoFailed(videoPath, msg);
    emit progressUpdated(tr("[%1/%2] 失败：%3")
                             .arg(currentIndex_ + 1).arg(totalVideos_).arg(msg));
    failedVideos_++;
    completedVideos_++;
    currentIndex_++;
    QTimer::singleShot(0, this, &SubtitleBatchWorker::processNext);
}

void SubtitleBatchWorker::onSingleCanceled() {
    emit progressUpdated(tr("已取消"));
    completedVideos_++;
    currentIndex_++;
    finishAll();
}

void SubtitleBatchWorker::finishAll() {
    QString summary = tr("批量处理完成：共 %1 个视频，成功 %2 个，失败 %3 个")
                          .arg(totalVideos_)
                          .arg(completedVideos_ - failedVideos_)
                          .arg(failedVideos_);
    emit progressUpdated(summary);
    emit finished();
}
