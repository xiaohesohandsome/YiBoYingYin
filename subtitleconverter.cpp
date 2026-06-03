#include "subtitleconverter.h"
#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QFileInfo>

SubtitleConverter::SubtitleConverter(QObject* parent)
    : QObject(parent)
{
}

SubtitleFormat SubtitleConverter::detectFormat(const QString& filePath) {
    QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "srt") return SubtitleFormat::SRT;
    if (ext == "vtt") return SubtitleFormat::VTT;
    if (ext == "ass" || ext == "ssa") return SubtitleFormat::ASS;
    return SubtitleFormat::SRT;
}

QString SubtitleConverter::formatExtension(SubtitleFormat format) {
    switch (format) {
    case SubtitleFormat::SRT: return "srt";
    case SubtitleFormat::VTT: return "vtt";
    case SubtitleFormat::ASS: return "ass";
    }
    return "srt";
}

QString SubtitleConverter::formatName(SubtitleFormat format) {
    switch (format) {
    case SubtitleFormat::SRT: return "SRT";
    case SubtitleFormat::VTT: return "WebVTT";
    case SubtitleFormat::ASS: return "ASS";
    }
    return "SRT";
}

qint64 SubtitleConverter::parseTimeToMs(const QString& time, SubtitleFormat format) {
    QRegularExpression re;
    if (format == SubtitleFormat::SRT) {
        re.setPattern(QStringLiteral("(\\d+):(\\d+):(\\d+)[,.](\\d+)"));
    } else if (format == SubtitleFormat::VTT) {
        re.setPattern(QStringLiteral("(\\d+):(\\d+):(\\d+)\\.?(\\d*)"));
    } else {
        re.setPattern(QStringLiteral("(\\d+):(\\d+):(\\d+)\\.?(\\d*)"));
    }

    auto match = re.match(time.trimmed());
    if (!match.hasMatch()) return 0;

    int h = match.captured(1).toInt();
    int m = match.captured(2).toInt();
    int s = match.captured(3).toInt();
    QString msStr = match.captured(4).leftJustified(3, '0').left(3);
    int ms = msStr.toInt();

    return h * 3600000LL + m * 60000LL + s * 1000LL + ms;
}

QString SubtitleConverter::msToSrtTime(qint64 ms) {
    int h = ms / 3600000;
    ms %= 3600000;
    int m = ms / 60000;
    ms %= 60000;
    int s = ms / 1000;
    ms %= 1000;
    return QString("%1:%2:%3,%4")
        .arg(h)
        .arg(m, 2, 10, QChar('0'))
        .arg(s, 2, 10, QChar('0'))
        .arg(ms, 3, 10, QChar('0'));
}

QString SubtitleConverter::msToVttTime(qint64 ms) {
    int h = ms / 3600000;
    ms %= 3600000;
    int m = ms / 60000;
    ms %= 60000;
    int s = ms / 1000;
    ms %= 1000;
    return QString("%1:%2:%3.%4")
        .arg(h)
        .arg(m, 2, 10, QChar('0'))
        .arg(s, 2, 10, QChar('0'))
        .arg(ms, 3, 10, QChar('0'));
}

QString SubtitleConverter::msToAssTime(qint64 ms) {
    int h = ms / 3600000;
    ms %= 3600000;
    int m = ms / 60000;
    ms %= 60000;
    int s = ms / 1000;
    int cs = (ms % 1000) / 10;
    return QString("%1:%2:%3.%4")
        .arg(h)
        .arg(m, 2, 10, QChar('0'))
        .arg(s, 2, 10, QChar('0'))
        .arg(cs, 2, 10, QChar('0'));
}

QList<SubtitleSegment> SubtitleConverter::parseSrt(const QString& filePath) {
    QList<SubtitleSegment> segments;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return segments;

    QTextStream stream(&file);
    QString content = stream.readAll();
    file.close();

    QStringList blocks = content.split(QRegularExpression(QStringLiteral("\\n\\s*\\n")),
                                       Qt::SkipEmptyParts);

    int autoIdx = 1;
    for (const QString& block : blocks) {
        QStringList lines = block.split(QStringLiteral("\n"), Qt::SkipEmptyParts);
        if (lines.size() < 2) continue;

        SubtitleSegment seg;
        bool ok = false;
        int timeLineIdx = 0;
        seg.index = lines[0].trimmed().toInt(&ok);
        if (ok) {
            timeLineIdx = 1;
        } else {
            seg.index = autoIdx;
            timeLineIdx = 0;
        }

        if (lines.size() < timeLineIdx + 1) continue;

        QString timeLine = lines[timeLineIdx].trimmed();
        QStringList timeParts = timeLine.split(QStringLiteral(" --> "));
        if (timeParts.size() != 2) continue;

        seg.startMs = parseTimeToMs(timeParts[0].trimmed(), SubtitleFormat::SRT);
        seg.endMs = parseTimeToMs(timeParts[1].trimmed(), SubtitleFormat::SRT);

        for (int i = timeLineIdx + 1; i < lines.size(); ++i) {
            if (!seg.text.isEmpty()) seg.text += "\n";
            seg.text += lines[i];
        }

        seg.index = autoIdx++;
        segments.append(seg);
    }

    return segments;
}

QList<SubtitleSegment> SubtitleConverter::parseVtt(const QString& filePath) {
    QList<SubtitleSegment> segments;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return segments;

    QTextStream stream(&file);
    QString content = stream.readAll();
    file.close();

    if (!content.startsWith("WEBVTT")) return segments;

    QStringList blocks = content.split(QRegularExpression(QStringLiteral("\\n\\s*\\n")),
                                       Qt::SkipEmptyParts);

    int idx = 1;
    for (const QString& block : blocks) {
        if (block.trimmed().startsWith("WEBVTT")) continue;

        QStringList lines = block.split(QStringLiteral("\n"), Qt::SkipEmptyParts);
        if (lines.isEmpty()) continue;

        int timeLineIdx = 0;
        for (int i = 0; i < lines.size(); ++i) {
            if (lines[i].contains("-->")) {
                timeLineIdx = i;
                break;
            }
        }

        if (timeLineIdx >= lines.size()) continue;

        QString timeLine = lines[timeLineIdx].trimmed();
        QStringList timeParts = timeLine.split(QStringLiteral(" --> "));
        if (timeParts.size() != 2) continue;

        SubtitleSegment seg;
        seg.index = idx++;
        seg.startMs = parseTimeToMs(timeParts[0].trimmed(), SubtitleFormat::VTT);
        seg.endMs = parseTimeToMs(timeParts[1].trimmed().split(QStringLiteral(" ")).first(), SubtitleFormat::VTT);

        for (int i = timeLineIdx + 1; i < lines.size(); ++i) {
            if (!seg.text.isEmpty()) seg.text += "\n";
            seg.text += lines[i];
        }

        segments.append(seg);
    }

    return segments;
}

QList<SubtitleSegment> SubtitleConverter::parseAss(const QString& filePath) {
    QList<SubtitleSegment> segments;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return segments;

    QTextStream stream(&file);
    QString content = stream.readAll();
    file.close();

    QStringList lines = content.split(QStringLiteral("\n"));

    int idx = 1;
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (!trimmed.startsWith("Dialogue:")) continue;

        QString dialogueContent = trimmed.mid(9);
        QStringList parts = dialogueContent.split(QStringLiteral(","));

        if (parts.size() < 10) continue;

        SubtitleSegment seg;
        seg.index = idx++;
        seg.startMs = parseTimeToMs(parts[1].trimmed(), SubtitleFormat::ASS);
        seg.endMs = parseTimeToMs(parts[2].trimmed(), SubtitleFormat::ASS);

        QString text = parts.mid(9).join(",");
        text.replace("\\N", "\n");
        text.replace("\\n", "\n");
        text.replace("\\{", "{");
        text.replace("\\}", "}");
        text.replace("\\\\", "\\");
        seg.text = text;

        segments.append(seg);
    }

    return segments;
}

bool SubtitleConverter::writeSrt(const QList<SubtitleSegment>& segments, const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    QTextStream out(&file);
    for (int i = 0; i < segments.size(); ++i) {
        const auto& seg = segments[i];
        out << (i + 1) << "\n";
        out << msToSrtTime(seg.startMs) << " --> " << msToSrtTime(seg.endMs) << "\n";
        out << seg.text << "\n\n";
    }

    file.close();
    return true;
}

bool SubtitleConverter::writeVtt(const QList<SubtitleSegment>& segments, const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    QTextStream out(&file);
    out << "WEBVTT\n\n";

    for (const auto& seg : segments) {
        out << msToVttTime(seg.startMs) << " --> " << msToVttTime(seg.endMs) << "\n";
        out << seg.text << "\n\n";
    }

    file.close();
    return true;
}

bool SubtitleConverter::writeAss(const QList<SubtitleSegment>& segments, const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    QTextStream out(&file);

    out << "[Script Info]\n";
    out << "Title: Generated by YiBoyingyin\n";
    out << "ScriptType: v4.00+\n";
    out << "Collisions: Normal\n";
    out << "PlayDepth: 0\n\n";

    out << "[V4+ Styles]\n";
    out << "Format: Name, Fontname, Fontsize, PrimaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n";

    out << "Style: Default,"
        << "Arial," << 24 << ","
        << "&HFFFFFF," << "&H000000," << "&H000000,"
        << "0,0,"
        << "0,0,100,100,0,0,1,"
        << 2.0 << ","
        << 0 << ","
        << "2,";
    out << 10 << "," << 10 << "," << 10 << ",1\n\n";

    out << "[Events]\n";
    out << "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n\n";

    for (const auto& seg : segments) {
        QString text = seg.text;
        text.replace("\\", "\\\\");
        text.replace("{", "\\{");
        text.replace("}", "\\}");
        text.replace("\n", "\\N");

        out << "Dialogue: 0,"
            << msToAssTime(seg.startMs) << ","
            << msToAssTime(seg.endMs) << ","
            << "Default,,0,0,0,,"
            << text << "\n";
    }

    file.close();
    return true;
}

QList<SubtitleSegment> SubtitleConverter::parseFile(const QString& filePath) {
    SubtitleFormat fmt = detectFormat(filePath);
    switch (fmt) {
    case SubtitleFormat::SRT: return parseSrt(filePath);
    case SubtitleFormat::VTT: return parseVtt(filePath);
    case SubtitleFormat::ASS: return parseAss(filePath);
    }
    return {};
}

bool SubtitleConverter::convert(const QString& inputPath, const QString& outputPath,
                                 SubtitleFormat outputFormat) {
    QList<SubtitleSegment> segments = parseFile(inputPath);
    if (segments.isEmpty()) return false;

    switch (outputFormat) {
    case SubtitleFormat::SRT: return writeSrt(segments, outputPath);
    case SubtitleFormat::VTT: return writeVtt(segments, outputPath);
    case SubtitleFormat::ASS: return writeAss(segments, outputPath);
    }
    return false;
}
