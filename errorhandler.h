#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMap>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QMutex>
#include <QMutexLocker>

enum class ErrorCode {
    None = 0,

    SubtitleModelNotFound,
    SubtitleModelLoadFailed,
    SubtitleAudioExtractFailed,
    SubtitleTranscribeFailed,
    SubtitleWriteFailed,
    SubtitleCanceled,

    TranslationNotConfigured,
    TranslationBaiduFailed,
    TranslationTencentFailed,
    TranslationLocalFailed,
    TranslationLocalNotRunning,
    TranslationNetworkError,

    ExportNoSubtitle,
    ExportFfmpegFailed,
    ExportFileWriteFailed,

    PlaylistEmpty,
    FileNotFound,
    FileOpenFailed,

    Unknown
};

struct ErrorInfo {
    ErrorCode   code = ErrorCode::None;
    QString     title;
    QString     message;
    QString     suggestion;
    QString     detail;
};

class ErrorHandler : public QObject {
    Q_OBJECT

public:
    static ErrorHandler& instance();

    ErrorInfo getErrorInfo(ErrorCode code) const;
    QString formatUserMessage(ErrorCode code, const QString& extraDetail = QString()) const;
    QString formatUserMessage(ErrorCode code, const QStringList& extraDetails) const;

    void logError(ErrorCode code, const QString& extraDetail = QString());
    void logError(const QString& category, const QString& message);

    void setLogFilePath(const QString& path);
    QString logFilePath() const;

    QStringList recentErrors(int count = 20) const;

signals:
    void errorOccurred(ErrorCode code, const QString& message);

private:
    ErrorHandler(QObject* parent = nullptr);
    ~ErrorHandler() override;
    ErrorHandler(const ErrorHandler&) = delete;
    ErrorHandler& operator=(const ErrorHandler&) = delete;

    void initErrorMap();
    void writeLog(const QString& entry);

    QMap<ErrorCode, ErrorInfo> errorMap_;
    QString logFilePath_;
    mutable QMutex logMutex_;
    QStringList recentErrors_;
    static const int MAX_RECENT_ERRORS = 100;
};
