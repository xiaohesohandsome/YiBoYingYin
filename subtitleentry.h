#pragma once

#include <QtGlobal>
#include <QString>

struct SubtitleEntry {
    int index = 0;
    qint64 startTimeMs = 0;
    qint64 endTimeMs = 0;
    QString text;

    SubtitleEntry() = default;
    SubtitleEntry(int idx, qint64 start, qint64 end, const QString& t)
        : index(idx), startTimeMs(start), endTimeMs(end), text(t) {}
    SubtitleEntry(qint64 start, qint64 end, const QString& t)
        : index(0), startTimeMs(start), endTimeMs(end), text(t) {}
};
