#include "subtitleworker.h"
#include "whispersubtitle.h"
#include "audiopreprocessor.h"
#include "subtitlepostprocessor.h"
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

SubtitleWorker::SubtitleWorker(QObject* parent)
    : QObject(parent)
{
}

SubtitleWorker::~SubtitleWorker()
{
}

void SubtitleWorker::setConfig(const SubtitleGenConfig& config) {
    m_config = config;
}

void SubtitleWorker::start() {
    if (m_config.videoPath.isEmpty()) {
        emit failed(QStringLiteral("视频路径为空"));
        return;
    }

    QFileInfo videoFile(m_config.videoPath);
    QString outputSrtPath = m_config.outputSrtPath;
    if (outputSrtPath.isEmpty()) {
        outputSrtPath = videoFile.absolutePath() + "/" + videoFile.baseName() + ".srt";
    }

    emit progressChanged(0, 100, QStringLiteral("开始生成字幕..."));

    QString tempDirPath;
    QTemporaryDir tempDir;
    tempDir.setAutoRemove(true);
    if (tempDir.isValid()) {
        tempDirPath = tempDir.path();
    } else {
        tempDirPath = QDir::tempPath();
    }

    QString audioPath = tempDirPath + "/" + videoFile.baseName() + "_processed.wav";

    if (m_config.enableAudioPreprocess) {
        emit progressChanged(5, 100, QStringLiteral("正在预处理音频..."));

        AudioPreprocessor preprocessor;
        preprocessor.setCancelFlag(&cancel_);

        AudioPreprocessConfig preprocessConfig;
        preprocessConfig.enableDenoise = m_config.enableDenoise;
        preprocessConfig.enableNormalize = m_config.enableNormalize;
        preprocessConfig.enableSilenceRemoval = m_config.enableSilenceRemoval;
        preprocessor.setConfig(preprocessConfig);

        if (checkCanceled()) {
            emit canceled();
            return;
        }

        bool preprocessSuccess = preprocessor.processAudio(m_config.videoPath, audioPath);
        if (!preprocessSuccess) {
            emit progressChanged(5, 100, QStringLiteral("预处理失败，使用原始音频..."));
            QFileInfo info(m_config.videoPath);
            audioPath = tempDirPath + "/" + info.baseName() + "_raw.wav";

            QStringList extractArgs;
            extractArgs << "-i" << m_config.videoPath
                        << "-vn"
                        << "-ar" << "16000"
                        << "-ac" << "1"
                        << "-f" << "wav"
                        << "-y"
                        << audioPath;

            QProcess ffmpeg;
            ffmpeg.start("ffmpeg", extractArgs);
            if (!ffmpeg.waitForFinished(120000)) {
                emit failed(QStringLiteral("音频提取失败"));
                return;
            }
        }
    } else {
        emit progressChanged(5, 100, QStringLiteral("正在提取音频..."));

        QStringList extractArgs;
        extractArgs << "-i" << m_config.videoPath
                    << "-vn"
                    << "-ar" << "16000"
                    << "-ac" << "1"
                    << "-f" << "wav"
                    << "-y"
                    << audioPath;

        QProcess ffmpeg;
        ffmpeg.start("ffmpeg", extractArgs);
        if (!ffmpeg.waitForFinished(120000)) {
            emit failed(QStringLiteral("音频提取失败"));
            return;
        }
    }

    if (checkCanceled()) {
        emit canceled();
        return;
    }

    emit progressChanged(25, 100, QStringLiteral("正在加载Whisper模型..."));

    WhisperSubtitle whisper;
    whisper.setCancelFlag(&cancel_);

    if (!whisper.loadModel(m_config.modelPath, m_config.useGpu, m_config.gpuDevice)) {
        emit failed(QStringLiteral("模型加载失败：") + whisper.getLastError());
        return;
    }

    emit progressChanged(40, 100, QStringLiteral("正在转录音频..."));

    QString rawSrtPath = tempDirPath + "/raw_subtitle.srt";
    bool transcribeSuccess = whisper.generateSubtitleFromAudio(audioPath, rawSrtPath,
                                                              m_config.language,
                                                              m_config.translateToChinese);

    if (!transcribeSuccess) {
        emit failed(QStringLiteral("音频转录失败：") + whisper.getLastError());
        return;
    }

    if (checkCanceled()) {
        emit canceled();
        return;
    }

    QString finalSrtPath = outputSrtPath;

    if (m_config.enablePostProcess) {
        emit progressChanged(85, 100, QStringLiteral("正在后处理字幕..."));

        SubtitlePostProcessor postProcessor;
        postProcessor.setCancelFlag(&cancel_);

        postProcessor.setSentenceSplitEnabled(m_config.postProcessSentenceSplit);
        postProcessor.setShortSentenceMergeEnabled(m_config.postProcessShortMerge);
        postProcessor.setDuplicateRemovalEnabled(m_config.postProcessDuplicateRemoval);
        postProcessor.setTermReplacementEnabled(m_config.postProcessTermReplacement);
        postProcessor.setMaxCharsPerSubtitle(m_config.maxCharsPerSubtitle);
        postProcessor.setMinDurationMs(m_config.minDurationMs);
        postProcessor.setMaxDurationMs(m_config.maxDurationMs);

        if (!postProcessor.process(rawSrtPath, finalSrtPath)) {
            emit progressChanged(85, 100, QStringLiteral("后处理失败，使用原始字幕..."));
            if (QFile::exists(finalSrtPath)) QFile::remove(finalSrtPath);
            QFile::copy(rawSrtPath, finalSrtPath);
        }
    } else {
        if (rawSrtPath != finalSrtPath) {
            if (QFile::exists(finalSrtPath)) QFile::remove(finalSrtPath);
            QFile::copy(rawSrtPath, finalSrtPath);
        }
    }

    if (checkCanceled()) {
        emit canceled();
        return;
    }

    emit progressChanged(100, 100, QStringLiteral("字幕生成完成"));
    emit finished(finalSrtPath, whisper.detectedLanguage());
}
