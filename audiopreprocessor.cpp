#include "audiopreprocessor.h"
#include <QProcess>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QRegularExpression>
#include <QTemporaryDir>

AudioPreprocessor::AudioPreprocessor(QObject* parent)
    : QObject(parent)
{
}

AudioPreprocessor::~AudioPreprocessor()
{
}

bool AudioPreprocessor::checkCanceled() {
    return m_cancelFlag && m_cancelFlag->load();
}

QString msToTimeString(qint64 ms) {
    qint64 totalSeconds = ms / 1000;
    qint64 milliseconds = ms % 1000;
    qint64 hours = totalSeconds / 3600;
    qint64 minutes = (totalSeconds % 3600) / 60;
    qint64 seconds = totalSeconds % 60;

    return QString("%1:%2:%3.%4")
        .arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0'))
        .arg(seconds, 2, 10, QChar('0'))
        .arg(milliseconds, 3, 10, QChar('0'));
}

qint64 AudioPreprocessor::parseDurationToMs(const QString& duration) {
    QRegularExpression re("(\\d+):(\\d+):(\\d+\\.?\\d*)");
    QRegularExpressionMatch match = re.match(duration);

    if (match.hasMatch()) {
        bool ok;
        int hours = match.captured(1).toInt(&ok);
        int minutes = match.captured(2).toInt(&ok);
        double seconds = match.captured(3).toDouble(&ok);

        if (ok) {
            return static_cast<qint64>(hours * 3600000 + minutes * 60000 + seconds * 1000);
        }
    }

    return 0;
}

bool AudioPreprocessor::runFfmpegCommand(const QStringList& args, const QString& description) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);

    qDebug() << QStringLiteral("[AudioPreprocessor] %1: ffmpeg %2").arg(description).arg(args.join(" "));

    process.start("ffmpeg", args);

    if (!process.waitForStarted(10000)) {
        m_lastError = QStringLiteral("启动 ffmpeg 失败: %1").arg(description);
        return false;
    }

    if (!process.waitForFinished(300000)) {
        process.kill();
        m_lastError = QStringLiteral("ffmpeg 执行超时: %1").arg(description);
        return false;
    }

    if (process.exitCode() != 0) {
        QString errorOutput = QString::fromUtf8(process.readAll());
        m_lastError = QStringLiteral("ffmpeg 执行失败: %1\n%2").arg(description).arg(errorOutput);
        return false;
    }

    return true;
}

bool AudioPreprocessor::runFfmpegCommandWithOutput(const QStringList& args, QString& output) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);

    qDebug() << "[AudioPreprocessor] Running:" << args.join(" ");

    process.start("ffmpeg", args);

    if (!process.waitForStarted(10000)) {
        m_lastError = "Failed to start ffmpeg";
        return false;
    }

    if (!process.waitForFinished(300000)) {
        process.kill();
        m_lastError = "ffmpeg execution timeout";
        return false;
    }

    output = QString::fromUtf8(process.readAllStandardError());

    return process.exitCode() == 0;
}

QList<AudioSegment> AudioPreprocessor::preprocess(const QString& inputPath, const QString& outputDir) {
    m_lastError.clear();
    emit progressChanged(0, 100, QStringLiteral("开始音频预处理..."));

    if (!QFile::exists(inputPath)) {
        m_lastError = QStringLiteral("输入文件不存在: %1").arg(inputPath);
        return QList<AudioSegment>();
    }

    QString outputDirectory = outputDir;
    if (outputDirectory.isEmpty()) {
        static QTemporaryDir tempDir;
        outputDirectory = tempDir.path();
    }

    QFileInfo inputInfo(inputPath);
    QString baseName = inputInfo.baseName();
    QString processedAudioPath = outputDirectory + "/" + baseName + "_processed.wav";

    emit progressChanged(10, 100, QStringLiteral("正在提取音频..."));

    QStringList extractArgs;
    extractArgs << "-i" << inputPath
                << "-vn"
                << "-ar" << QString::number(m_config.targetSampleRate)
                << "-ac" << QString::number(m_config.targetChannels)
                << "-f" << "wav"
                << "-y"
                << processedAudioPath;

    if (!runFfmpegCommand(extractArgs, QStringLiteral("音频提取"))) {
        return QList<AudioSegment>();
    }

    if (checkCanceled()) {
        m_lastError = QStringLiteral("操作已取消");
        return QList<AudioSegment>();
    }

    if (m_config.enableDenoise || m_config.enableNormalize) {
        emit progressChanged(30, 100, QStringLiteral("正在降噪处理..."));

        QString tempPath = outputDirectory + "/" + baseName + "_denoised.wav";
        QStringList filterParts;

        if (m_config.enableDenoise) {
            filterParts.append(QString("afftdn=n=%1:nt=%2:sf=%3:af=true")
                .arg(m_config.denoiseNoiseLevel)
                .arg(m_config.denoiseNoiseType)
                .arg(m_config.denoiseSmoothFactor));
        }

        if (m_config.enableNormalize) {
            filterParts.append(QString("loudnorm=I=%1")
                .arg(m_config.normalizeLevel));
        }

        QString filter = filterParts.join(",");
        QStringList denoiseArgs;
        denoiseArgs << "-i" << processedAudioPath
                    << "-af" << filter
                    << "-ar" << QString::number(m_config.targetSampleRate)
                    << "-ac" << QString::number(m_config.targetChannels)
                    << "-y"
                    << tempPath;

        if (!runFfmpegCommand(denoiseArgs, QStringLiteral("降噪和标准化"))) {
            QFile::remove(processedAudioPath);
            return QList<AudioSegment>();
        }

        QFile::remove(processedAudioPath);
        processedAudioPath = tempPath;
    }

    if (checkCanceled()) {
        m_lastError = QStringLiteral("操作已取消");
        QFile::remove(processedAudioPath);
        return QList<AudioSegment>();
    }

    if (m_config.enableSilenceRemoval) {
        emit progressChanged(60, 100, QStringLiteral("正在检测静音区域..."));

        QList<QPair<qint64, qint64>> silenceRegions = detectSilenceRegions(processedAudioPath);

        if (!silenceRegions.isEmpty()) {
            emit progressChanged(75, 100, QStringLiteral("正在分割音频..."));

            QList<AudioSegment> segments = splitBySilence(processedAudioPath, silenceRegions, outputDirectory);

            QFile::remove(processedAudioPath);

            emit progressChanged(100, 100, QStringLiteral("预处理完成"));
            return segments;
        }
    }

    emit progressChanged(100, 100, QStringLiteral("预处理完成"));

    QList<AudioSegment> result;
    result.append(AudioSegment(processedAudioPath, 0, 0));
    return result;
}

bool AudioPreprocessor::processAudio(const QString& inputPath, const QString& outputPath) {
    m_lastError.clear();

    if (!QFile::exists(inputPath)) {
        m_lastError = QStringLiteral("输入文件不存在: %1").arg(inputPath);
        return false;
    }

    QString tempPath = outputPath;
    if (outputPath.isEmpty()) {
        QTemporaryDir tempDir;
        tempPath = tempDir.path() + "/processed.wav";
    }

    if (!m_config.enableDenoise && !m_config.enableNormalize) {
        QStringList copyArgs;
        copyArgs << "-i" << inputPath
                 << "-ar" << QString::number(m_config.targetSampleRate)
                 << "-ac" << QString::number(m_config.targetChannels)
                 << "-y"
                 << tempPath;

        return runFfmpegCommand(copyArgs, QStringLiteral("音频格式转换"));
    }

    QStringList filterParts;

    if (m_config.enableDenoise) {
        filterParts.append(QString("afftdn=n=%1:nt=%2:sf=%3:af=true")
            .arg(m_config.denoiseNoiseLevel)
            .arg(m_config.denoiseNoiseType)
            .arg(m_config.denoiseSmoothFactor));
    }

    if (m_config.enableNormalize) {
        filterParts.append(QString("loudnorm=I=%1")
            .arg(m_config.normalizeLevel));
    }

    QString filter = filterParts.join(",");

    QStringList args;
    args << "-i" << inputPath
         << "-af" << filter
         << "-ar" << QString::number(m_config.targetSampleRate)
         << "-ac" << QString::number(m_config.targetChannels)
         << "-y"
         << tempPath;

    return runFfmpegCommand(args, QStringLiteral("音频处理"));
}

QList<QPair<qint64, qint64>> AudioPreprocessor::detectSilenceRegions(const QString& inputPath) {
    QList<QPair<qint64, qint64>> regions;

    QString silenceLog;
    QStringList args;
    args << "-i" << inputPath
         << "-af" << QString("silencedetect=noise=%1dB:d=%2")
                    .arg(m_config.silenceThresholdDb)
                    .arg(m_config.silenceMinDurationMs / 1000.0)
         << "-f" << "null"
         << "-";

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start("ffmpeg", args);

    if (!process.waitForFinished(180000)) {
        process.kill();
        return regions;
    }

    silenceLog = QString::fromUtf8(process.readAllStandardError());

    QRegularExpression re("\\[silencedetect\\s*@\\s*[^\\]]*\\]\\s*silence_(start|end):\\s*([\\d:\\.]+)");
    QRegularExpressionMatchIterator it = re.globalMatch(silenceLog);

    qint64 lastSilenceEnd = -1;

    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        QString type = match.captured(1);
        QString timeStr = match.captured(2);

        qint64 timeMs = parseDurationToMs(timeStr);

        if (type == "start") {
            lastSilenceEnd = timeMs;
        } else if (type == "end" && lastSilenceEnd >= 0) {
            regions.append(qMakePair(lastSilenceEnd, timeMs));
            lastSilenceEnd = -1;
        }
    }

    return regions;
}

QList<AudioSegment> AudioPreprocessor::splitBySilence(const QString& inputPath,
                                                      const QList<QPair<qint64, qint64>>& silenceRegions,
                                                      const QString& outputDir) {
    QList<AudioSegment> segments;

    if (silenceRegions.isEmpty()) {
        QFileInfo info(inputPath);
        segments.append(AudioSegment(inputPath, 0, 0));
        return segments;
    }

    QFileInfo inputInfo(inputPath);
    QString baseName = inputInfo.baseName();

    qint64 audioDuration = 0;
    {
        QProcess process;
        process.start("ffprobe",
                     QStringList() << "-i" << inputPath << "-show_entries" << "format=duration"
                                   << "-v" << "quiet" << "-of" << "csv=p=0");
        if (process.waitForFinished(10000)) {
            QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
            audioDuration = static_cast<qint64>(output.toDouble() * 1000);
        }
    }

    qint64 currentPos = m_config.silencePaddingMs;

    for (int i = 0; i < silenceRegions.size(); ++i) {
        if (checkCanceled()) break;

        qint64 silenceStart = silenceRegions[i].first;
        qint64 silenceEnd = silenceRegions[i].second;

        qint64 segmentStart = currentPos;
        qint64 segmentEnd = silenceStart - m_config.silencePaddingMs;

        if (segmentEnd > segmentStart + 1000) {
            QString outputPath = QString("%1/%2_segment_%3.wav")
                .arg(outputDir)
                .arg(baseName)
                .arg(i + 1);

            QString startTimeStr = msToTimeString(segmentStart);
            QString durationStr = msToTimeString(segmentEnd - segmentStart);

            QStringList args;
            args << "-i" << inputPath
                 << "-ss" << startTimeStr
                 << "-t" << durationStr
                 << "-ar" << QString::number(m_config.targetSampleRate)
                 << "-ac" << QString::number(m_config.targetChannels)
                 << "-y"
                 << outputPath;

            if (runFfmpegCommand(args, QString("分割片段 %1").arg(i + 1))) {
                segments.append(AudioSegment(outputPath, segmentStart, segmentEnd));
            }
        }

        currentPos = silenceEnd + m_config.silencePaddingMs;
    }

    if (currentPos < audioDuration - m_config.silencePaddingMs) {
        qint64 segmentStart = currentPos;
        qint64 segmentEnd = audioDuration;

        QString outputPath = QString("%1/%2_segment_%3.wav")
            .arg(outputDir)
            .arg(baseName)
            .arg(segments.size() + 1);

        QString startTimeStr = msToTimeString(segmentStart);
        QString durationStr = msToTimeString(segmentEnd - segmentStart);

        QStringList args;
        args << "-i" << inputPath
             << "-ss" << startTimeStr
             << "-t" << durationStr
             << "-ar" << QString::number(m_config.targetSampleRate)
             << "-ac" << QString::number(m_config.targetChannels)
             << "-y"
             << outputPath;

        if (runFfmpegCommand(args, QString("分割片段最后一段"))) {
            segments.append(AudioSegment(outputPath, segmentStart, segmentEnd));
        }
    }

    return segments;
}
