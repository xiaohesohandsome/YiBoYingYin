#include "errorhandler.h"
#include <QDir>
#include <QStandardPaths>

ErrorHandler& ErrorHandler::instance() {
    static ErrorHandler inst;
    return inst;
}

ErrorHandler::ErrorHandler(QObject* parent)
    : QObject(parent)
{
    initErrorMap();
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    logFilePath_ = dataDir + "/error.log";
}

ErrorHandler::~ErrorHandler() {}

void ErrorHandler::initErrorMap() {
    errorMap_[ErrorCode::SubtitleModelNotFound] = {
        ErrorCode::SubtitleModelNotFound,
        tr("模型缺失"),
        tr("未设置 Whisper 模型文件"),
        tr("请在字幕设置中选择 ggml-*.bin 模型文件"),
        QString()
    };
    errorMap_[ErrorCode::SubtitleModelLoadFailed] = {
        ErrorCode::SubtitleModelLoadFailed,
        tr("模型加载失败"),
        tr("Whisper 模型加载失败"),
        tr("请检查模型文件是否完整，或尝试重新下载模型"),
        QString()
    };
    errorMap_[ErrorCode::SubtitleAudioExtractFailed] = {
        ErrorCode::SubtitleAudioExtractFailed,
        tr("音频提取失败"),
        tr("无法从视频中提取音频"),
        tr("请确认 FFmpeg 已安装并在 PATH 中，且视频文件格式正确"),
        QString()
    };
    errorMap_[ErrorCode::SubtitleTranscribeFailed] = {
        ErrorCode::SubtitleTranscribeFailed,
        tr("转录失败"),
        tr("音频转录失败"),
        tr("请检查模型是否与音频语言匹配，或尝试使用更小的模型"),
        QString()
    };
    errorMap_[ErrorCode::SubtitleWriteFailed] = {
        ErrorCode::SubtitleWriteFailed,
        tr("字幕写入失败"),
        tr("无法写入字幕文件"),
        tr("请检查输出目录的写入权限"),
        QString()
    };
    errorMap_[ErrorCode::SubtitleCanceled] = {
        ErrorCode::SubtitleCanceled,
        tr("已取消"),
        tr("字幕生成已被取消"),
        QString(),
        QString()
    };

    errorMap_[ErrorCode::TranslationNotConfigured] = {
        ErrorCode::TranslationNotConfigured,
        tr("翻译未配置"),
        tr("未配置翻译服务"),
        tr("请在字幕设置中配置翻译服务的密钥信息"),
        QString()
    };
    errorMap_[ErrorCode::TranslationBaiduFailed] = {
        ErrorCode::TranslationBaiduFailed,
        tr("百度翻译失败"),
        tr("百度翻译请求失败"),
        tr("请检查 App ID 和 Secret Key 是否正确，以及网络连接"),
        QString()
    };
    errorMap_[ErrorCode::TranslationTencentFailed] = {
        ErrorCode::TranslationTencentFailed,
        tr("腾讯翻译失败"),
        tr("腾讯翻译请求失败"),
        tr("请检查 SecretId 和 SecretKey 是否正确，以及网络连接"),
        QString()
    };
    errorMap_[ErrorCode::TranslationLocalFailed] = {
        ErrorCode::TranslationLocalFailed,
        tr("本地翻译失败"),
        tr("本地离线翻译失败"),
        tr("请检查 Python 环境和 CTranslate2 模型是否正确安装"),
        QString()
    };
    errorMap_[ErrorCode::TranslationLocalNotRunning] = {
        ErrorCode::TranslationLocalNotRunning,
        tr("翻译服务未运行"),
        tr("本地翻译进程未运行"),
        tr("请检查 Python 路径和翻译模型目录配置"),
        QString()
    };
    errorMap_[ErrorCode::TranslationNetworkError] = {
        ErrorCode::TranslationNetworkError,
        tr("网络错误"),
        tr("翻译服务网络请求失败"),
        tr("请检查网络连接，或尝试切换到其他翻译服务"),
        QString()
    };

    errorMap_[ErrorCode::ExportNoSubtitle] = {
        ErrorCode::ExportNoSubtitle,
        tr("无字幕文件"),
        tr("未找到字幕文件"),
        tr("请先生成字幕后再导出"),
        QString()
    };
    errorMap_[ErrorCode::ExportFfmpegFailed] = {
        ErrorCode::ExportFfmpegFailed,
        tr("FFmpeg 错误"),
        tr("FFmpeg 执行失败"),
        tr("请确认 FFmpeg 已安装并在 PATH 中"),
        QString()
    };
    errorMap_[ErrorCode::ExportFileWriteFailed] = {
        ErrorCode::ExportFileWriteFailed,
        tr("导出失败"),
        tr("输出文件写入失败"),
        tr("请检查输出路径的写入权限和磁盘空间"),
        QString()
    };

    errorMap_[ErrorCode::PlaylistEmpty] = {
        ErrorCode::PlaylistEmpty,
        tr("播放列表为空"),
        tr("播放列表中没有视频文件"),
        tr("请先添加视频文件到播放列表"),
        QString()
    };
    errorMap_[ErrorCode::FileNotFound] = {
        ErrorCode::FileNotFound,
        tr("文件未找到"),
        tr("指定的文件不存在"),
        tr("请检查文件路径是否正确"),
        QString()
    };
    errorMap_[ErrorCode::FileOpenFailed] = {
        ErrorCode::FileOpenFailed,
        tr("文件打开失败"),
        tr("无法打开指定的文件"),
        tr("请检查文件格式是否受支持，以及文件是否被占用"),
        QString()
    };

    errorMap_[ErrorCode::Unknown] = {
        ErrorCode::Unknown,
        tr("未知错误"),
        tr("发生了未知错误"),
        tr("请查看错误日志获取详细信息"),
        QString()
    };
}

ErrorInfo ErrorHandler::getErrorInfo(ErrorCode code) const {
    auto it = errorMap_.find(code);
    if (it != errorMap_.end()) return it.value();
    return errorMap_[ErrorCode::Unknown];
}

QString ErrorHandler::formatUserMessage(ErrorCode code, const QString& extraDetail) const {
    ErrorInfo info = getErrorInfo(code);
    QString msg = info.message;
    if (!extraDetail.isEmpty()) {
        msg += "\n\n" + extraDetail;
    }
    if (!info.suggestion.isEmpty()) {
        msg += "\n\n💡 " + info.suggestion;
    }
    return msg;
}

QString ErrorHandler::formatUserMessage(ErrorCode code, const QStringList& extraDetails) const {
    return formatUserMessage(code, extraDetails.join("\n"));
}

void ErrorHandler::logError(ErrorCode code, const QString& extraDetail) {
    ErrorInfo info = getErrorInfo(code);
    QString entry = QString("[%1] [%2] %3")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODate))
        .arg(static_cast<int>(code))
        .arg(info.message);
    if (!extraDetail.isEmpty()) {
        entry += " | " + extraDetail;
    }
    writeLog(entry);
    emit errorOccurred(code, info.message);
}

void ErrorHandler::logError(const QString& category, const QString& message) {
    QString entry = QString("[%1] [%2] %3")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODate))
        .arg(category)
        .arg(message);
    writeLog(entry);
}

void ErrorHandler::setLogFilePath(const QString& path) {
    QMutexLocker locker(&logMutex_);
    logFilePath_ = path;
}

QString ErrorHandler::logFilePath() const {
    QMutexLocker locker(&logMutex_);
    return logFilePath_;
}

QStringList ErrorHandler::recentErrors(int count) const {
    QMutexLocker locker(&logMutex_);
    if (count >= recentErrors_.size()) return recentErrors_;
    return recentErrors_.mid(recentErrors_.size() - count);
}

void ErrorHandler::writeLog(const QString& entry) {
    QMutexLocker locker(&logMutex_);
    recentErrors_.append(entry);
    if (recentErrors_.size() > MAX_RECENT_ERRORS) {
        recentErrors_.removeFirst();
    }

    QFile file(logFilePath_);
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&file);
        out << entry << "\n";
        file.close();
    }
}
