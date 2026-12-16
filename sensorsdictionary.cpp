#include "sensorsdictionary.h"
#include "pxdocument.h"

bool SensorsDictionary::load(const QString &path, QString *error) {
    clear();
    PxDocument doc;
    if (!doc.open(path)) {
        if (error) *error = doc.lastError();
        return false;
    }
    int gi = -1, fi = -1, ui = -1;
    for (int i = 0; i < doc.fieldCount(); ++i) {
        const QString n = doc.field(i).name;
        if (!n.compare("GID", Qt::CaseInsensitive))       gi = i;
        else if (!n.compare("FullName", Qt::CaseInsensitive)) fi = i;
        else if (!n.compare("Units", Qt::CaseInsensitive))    ui = i;
    }
    if (gi < 0 || fi < 0) {
        if (error) *error = "В файле нет полей GID и/или FullName";
        return false;
    }
    const int n = doc.recordCount();
    for (int r = 0; r < n; ++r) {
        const QVariant g = doc.value(r, gi);
        bool ok = false;
        const int gid = g.toInt(&ok);
        if (!ok) continue;
        Info inf;
        inf.fullName = doc.value(r, fi).toString().trimmed();
        if (ui >= 0) inf.units = doc.value(r, ui).toString().trimmed();
        m_map.insert(gid, inf);
    }
    m_path = path;
    if (m_map.isEmpty()) {
        if (error) *error = "Словарь пуст: не найдено ни одного GID";
        return false;
    }
    return true;
}
