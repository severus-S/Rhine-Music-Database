#pragma once
#include <QJsonArray>
#include <QJsonObject>

namespace LyricTimeline {

inline int activeLineIndex(const QJsonObject &document, double positionMs, double offsetMs = 0) {
    const auto lines = document["lines"].toArray();
    const auto position = positionMs + document["offsetMs"].toDouble() + offsetMs;
    qsizetype lower = 0;
    qsizetype upper = lines.size();
    while (lower < upper) {
        const auto middle = (lower + upper) / 2;
        if (lines.at(middle).toObject()["startMs"].toDouble() <= position) {
            lower = middle + 1;
        } else {
            upper = middle;
        }
    }
    return int(lower) - 1;
}

}
