#pragma once
#include <QHash>
#include <QString>

class SensorsDictionary {
public:
    struct Info {
        QString fullName;
        QString units;
    };
    bool load(const QString &path, QString *error);
    void clear() { m_map.clear(); m_path.clear(); }
    bool isLoaded() const { return !m_map.isEmpty(); }
    bool contains(int gid) const { return m_map.contains(gid); }
    Info info(int gid) const { return m_map.value(gid); }
    int count() const { return m_map.size(); }
    QString path() const { return m_path; }
private:
    QHash<int, Info> m_map;
    QString m_path;
};
