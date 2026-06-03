#pragma once

#include <QObject>
#include <QVector>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QHash>
#include <QMutex>

class QNetworkAccessManager;
class LocalTranslator;

/**
 * @brief 翻译管理器（单例）
 *
 * 提供百度翻译和腾讯翻译 API 的封装，支持单句翻译和字幕文件翻译。
 * 包含限速、缓存、批量处理、退避重试等功能。
 */
class TranslationManager : public QObject
{
    Q_OBJECT
public:
    enum Service {
        None    = 0,
        Baidu   = 1,
        Tencent = 2,
        Local   = 3
    };
    Q_ENUM(Service)

    // 翻译配置结构
    struct TranslationConfig {
        Service service = None;

        QString baiduAppId;
        QString baiduSecretKey;

        QString tencentSecretId;
        QString tencentSecretKey;

        QString localModelDir;
        QString localPythonPath;

        int maxQps = 5;
        int requestTimeoutMs = 15000;

        int maxBatchSize  = 16;
        int maxBatchBytes = 16 * 1024;
    };

    static TranslationManager* instance();
    void setConfig(const TranslationConfig& cfg) { m_config = cfg; }
    TranslationConfig config() const { return m_config; }

    /**
     * @brief 单句翻译（带缓存）
     * @param text 原文
     * @param fromLang 源语言代码（如 "auto", "zh", "en"）
     * @param toLang 目标语言代码
     * @param service 使用的服务
     * @return 翻译结果，失败返回空
     */
    QString translateText(const QString& text,
                          const QString& fromLang,
                          const QString& toLang,
                          Service service);

    /**
     * @brief 翻译整个字幕文件
     * @param inputPath 输入 SRT 文件路径
     * @param outputPath 输出 SRT 文件路径
     * @param service 使用的服务
     * @return 是否成功
     *
     * 过程中会发出 progressUpdated 和 subtitleTranslationFinished 信号。
     */
    bool translateSubtitleFile(const QString& inputPath,
                               const QString& outputPath,
                               Service service);

signals:
    void translationFinished(const QString& result);      // 单句翻译完成
    void translationError(const QString& error);          // 翻译错误
    void progressUpdated(int current, int total);         // 字幕翻译进度更新
    void subtitleTranslationFinished(const QString& outputPath); // 字幕翻译完成

private:
    explicit TranslationManager(QObject* parent = nullptr);
    static TranslationManager* m_instance;

    // 速率限制
    void rateLimitSleepIfNeeded(Service service);

    // --- 百度 ---
    QString generateBaiduSign(const QString& text, const QString& appId,
                              const QString& secretKey, int salt);
    QString baiduTranslate(const QString& text, const QString& from, const QString& to);
    bool    baiduTranslateBatch(const QStringList& texts, const QString& from, const QString& to,
                             QStringList& outResults);

    // --- 腾讯 ---
    QString tencentTranslate(const QString& text, const QString& from, const QString& to);
    bool    tencentTranslateBatch(const QStringList& texts, const QString& from, const QString& to,
                               QStringList& outResults);

    // --- 本地翻译 ---
    bool    localTranslateBatch(const QStringList& texts, QStringList& outResults);
    bool    ensureLocalTranslator();

    // --- 字幕工具 ---
    QList<QPair<QString, QString>> parseSrtFile(const QString& filePath);
    bool saveTranslatedSrt(const QString& filePath,
                           const QList<QPair<QString, QString>>& translatedSegments);

    struct Item {
        int index;      // 任意位置索引（用于排序，实际未使用）
        QString text;   // 原文
    };
    QVector<QVector<Item>> makeBatches(const QVector<Item>& all) const;

private:
    QNetworkAccessManager* m_networkManager = nullptr;
    LocalTranslator* m_localTranslator = nullptr;

    QMutex m_mutex;
    QHash<QString, QString> m_cache; // 翻译缓存

    TranslationConfig m_config;
    qint64 m_lastRequestMs = 0;       // 上次请求时间戳（用于限速）
};
