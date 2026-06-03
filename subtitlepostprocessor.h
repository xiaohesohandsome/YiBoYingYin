#pragma once

#include <QtCore/QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QPair>
#include <QHash>
#include <QMap>
#include <atomic>
#include "subtitleentry.h"

/**
 * @brief 字幕后处理器
 *
 * 对 whisper 生成的原始字幕进行优化处理，包括：
 * - 断句优化：按标点、最大字数、最大持续时间重新分句
 * - 短句合并：太短的片段自动和前后句合并
 * - 重复文本消除：清理连续重复字幕
 * - 术语替换：AI、专有名词、人名地名统一修正
 * - 时间轴修正：避免前后字幕重叠、过短、过长
 *
 * 处理完成后输出标准 SRT 格式文件。
 */
class SubtitlePostProcessor : public QObject
{
    Q_OBJECT
public:
    explicit SubtitlePostProcessor(QObject* parent = nullptr);
    ~SubtitlePostProcessor() override;

    /**
     * @brief 处理字幕文件
     * @param inputPath 输入 SRT 文件路径
     * @param outputPath 输出 SRT 文件路径
     * @return 是否成功
     */
    bool process(const QString& inputPath, const QString& outputPath);

    /**
     * @brief 直接处理字幕文本列表（内存接口）
     * @param entries 字幕条目列表（会被修改）
     * @return 处理后的字幕条目
     */
    QVector<SubtitleEntry> processEntries(const QVector<SubtitleEntry>& entries);

    /**
     * @brief 设置是否启用断句优化
     */
    void setSentenceSplitEnabled(bool enabled) { m_sentenceSplitEnabled = enabled; }

    /**
     * @brief 设置是否启用短句合并
     */
    void setShortSentenceMergeEnabled(bool enabled) { m_shortSentenceMergeEnabled = enabled; }

    /**
     * @brief 设置是否启用重复消除
     */
    void setDuplicateRemovalEnabled(bool enabled) { m_duplicateRemovalEnabled = enabled; }

    /**
     * @brief 设置是否启用术语替换
     */
    void setTermReplacementEnabled(bool enabled) { m_termReplacementEnabled = enabled; }

    /**
     * @brief 设置是否启用时间轴修正
     */
    void setTimelineCorrectionEnabled(bool enabled) { m_timelineCorrectionEnabled = enabled; }

    /**
     * @brief 设置最大字幕字数（超过则尝试拆分）
     */
    void setMaxCharsPerSubtitle(int maxChars) { m_maxCharsPerSubtitle = maxChars; }

    /**
     * @brief 设置字幕最短持续时间（毫秒）
     */
    void setMinDurationMs(qint64 minMs) { m_minDurationMs = minMs; }

    /**
     * @brief 设置字幕最长持续时间（毫秒）
     */
    void setMaxDurationMs(qint64 maxMs) { m_maxDurationMs = maxMs; }

    /**
     * @brief 添加术语替换规则
     * @param original 原文
     * @param replacement 替换文本
     */
    void addTermRule(const QString& original, const QString& replacement);

    /**
     * @brief 批量添加术语替换规则
     */
    void setTermRules(const QHash<QString, QString>& rules);

    /**
     * @brief 获取最后一条错误信息
     */
    QString getLastError() const { return m_lastError; }

    /**
     * @brief 设置取消标志
     */
    void setCancelFlag(std::atomic_bool* flag) { m_cancelFlag = flag; }

    /**
     * @brief 请求取消
     */
    void requestCancel() { if (m_cancelFlag) m_cancelFlag->store(true); }

signals:
    void progressChanged(int current, int total, const QString& status);

private:
    QVector<SubtitleEntry> parseSrtFile(const QString& filePath);
    bool writeSrtFile(const QString& filePath, const QVector<SubtitleEntry>& entries);

    QVector<SubtitleEntry> splitSentences(const QVector<SubtitleEntry>& entries);
    QVector<SubtitleEntry> mergeShortSentences(const QVector<SubtitleEntry>& entries);
    QVector<SubtitleEntry> removeDuplicates(const QVector<SubtitleEntry>& entries);
    QVector<SubtitleEntry> replaceTerms(const QVector<SubtitleEntry>& entries);
    QVector<SubtitleEntry> traditionalToSimplified(const QVector<SubtitleEntry>& entries);
    QVector<SubtitleEntry> correctTimeline(const QVector<SubtitleEntry>& entries);

    QString splitLongSentence(const QString& text, qint64 startMs, qint64 endMs,
                              QVector<QPair<qint64, qint64>>& timeRanges);
    int findBestSplitPoint(const QString& text, int maxChars);
    bool isSentenceEnd(QChar ch);
    bool currentFirstEndsWithPunctuation(const QString& text);

    qint64 parseTimeToMs(const QString& timeStr);

    bool m_sentenceSplitEnabled = true;
    bool m_shortSentenceMergeEnabled = true;
    bool m_duplicateRemovalEnabled = true;
    bool m_termReplacementEnabled = false;
    bool m_timelineCorrectionEnabled = true;

    int m_maxCharsPerSubtitle = 40;
    qint64 m_minDurationMs = 500;
    qint64 m_maxDurationMs = 8000;

    QHash<QString, QString> m_termRules;
    QString m_lastError;
    std::atomic_bool* m_cancelFlag = nullptr;

    static const QStringList CHINESE_PUNCTUATIONS;
    static const QStringList ENGLISH_PUNCTUATIONS;
};

QString msToTimeStringStatic(qint64 ms);
