#pragma once

#include <QObject>
#include <QString>
#include <QList>
#include <QPair>

enum class SubtitleFormat {
    SRT,
    VTT,
    ASS
};

struct SubtitleSegment {
    int index = 0;
    qint64 startMs = 0;
    qint64 endMs = 0;
    QString text;
};

class SubtitleConverter : public QObject {
    Q_OBJECT

public:
    explicit SubtitleConverter(QObject* parent = nullptr);

    static QList<SubtitleSegment> parseSrt(const QString& filePath);
    static QList<SubtitleSegment> parseVtt(const QString& filePath);
    static QList<SubtitleSegment> parseAss(const QString& filePath);

    static bool writeSrt(const QList<SubtitleSegment>& segments, const QString& filePath);
    static bool writeVtt(const QList<SubtitleSegment>& segments, const QString& filePath);
    static bool writeAss(const QList<SubtitleSegment>& segments, const QString& filePath);

    static QList<SubtitleSegment> parseFile(const QString& filePath);
    static bool convert(const QString& inputPath, const QString& outputPath,
                        SubtitleFormat outputFormat);

    static SubtitleFormat detectFormat(const QString& filePath);
    static QString formatExtension(SubtitleFormat format);
    static QString formatName(SubtitleFormat format);

private:
    static qint64 parseTimeToMs(const QString& time, SubtitleFormat format);
    static QString msToSrtTime(qint64 ms);
    static QString msToVttTime(qint64 ms);
    static QString msToAssTime(qint64 ms);
};
