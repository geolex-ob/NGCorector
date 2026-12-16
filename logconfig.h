#pragma once
#include <QColor>
#include <QList>
#include <QString>

struct CurveConfig {
    int column = -1;
    double min = 0.0;
    double max = 1.0;
    QColor color = Qt::red;
    qreal width = 1.0;
};

struct TrackConfig {
    QString title;
    bool logScale = false;
    QList<CurveConfig> curves;
};

struct LabelConfig {
    int column = -1;
    int row = -1;
    double dx = 36;
    double dy = -30;
};

struct LogConfig {
    QList<TrackConfig> tracks;
    QList<LabelConfig> labels;
    bool load(const QString &path);
    bool save(const QString &path) const;
};
