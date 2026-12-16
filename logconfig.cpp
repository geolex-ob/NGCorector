#include "logconfig.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>

bool LogConfig::load(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;
    tracks.clear();
    const QJsonArray ta = doc.object().value("tracks").toArray();
    for (const QJsonValue &tv : ta) {
        TrackConfig tr;
        const QJsonObject to = tv.toObject();
        tr.title = to.value("title").toString();
        tr.logScale = to.value("log").toBool(false);
        const QJsonArray ca = to.value("curves").toArray();
        for (const QJsonValue &cv : ca) {
            const QJsonObject co = cv.toObject();
            CurveConfig cc;
            cc.column = co.value("col").toInt(-1);
            cc.min = co.value("min").toDouble(0);
            cc.max = co.value("max").toDouble(1);
            cc.color = QColor(co.value("color").toString("#ff0000"));
            cc.width = co.value("width").toDouble(1);
            if (cc.column >= 0) tr.curves.append(cc);
        }
        tracks.append(tr);
    }
    const QJsonArray la = doc.object().value("labels").toArray();
    for (const QJsonValue &lv : la) {
        const QJsonObject lo = lv.toObject();
        LabelConfig lb;
        lb.column = lo.value("col").toInt(-1);
        lb.row = lo.value("row").toInt(-1);
        lb.dx = lo.value("dx").toDouble(36);
        lb.dy = lo.value("dy").toDouble(-30);
        if (lb.column >= 0 && lb.row >= 0) labels.append(lb);
    }
    return true;
}

bool LogConfig::save(const QString &path) const {
    QJsonArray ta;
    for (const TrackConfig &tr : tracks) {
        QJsonObject to;
        to["title"] = tr.title;
        to["log"] = tr.logScale;
        QJsonArray ca;
        for (const CurveConfig &cc : tr.curves) {
            QJsonObject co;
            co["col"] = cc.column;
            co["min"] = cc.min;
            co["max"] = cc.max;
            co["color"] = cc.color.name();
            co["width"] = cc.width;
            ca.append(co);
        }
        to["curves"] = ca;
        ta.append(to);
    }
    QJsonArray la;
    for (const LabelConfig &lb : labels) {
        QJsonObject lo;
        lo["col"] = lb.column;
        lo["row"] = lb.row;
        lo["dx"] = lb.dx;
        lo["dy"] = lb.dy;
        la.append(lo);
    }
    QJsonObject root;
    root["tracks"] = ta;
    root["labels"] = la;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}
