#pragma once
#include <QAbstractTableModel>
#include "pxdocument.h"
#include "sensorsdictionary.h"

class ParadoxModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit ParadoxModel(QObject *parent = nullptr);
    void setDocument(PxDocument *doc);
    void setUndo(class UndoManager *u) { m_undo = u; }
    void setSensors(const SensorsDictionary *dict);

    int rowCount(const QModelIndex &p = QModelIndex()) const override;
    int columnCount(const QModelIndex &p = QModelIndex()) const override;
    QVariant data(const QModelIndex &i, int role = Qt::DisplayRole) const override;
    QVariant headerData(int s, Qt::Orientation o, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &i, const QVariant &v, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;

    bool appendRecord();
    bool removeRecord(int row);
    void refresh();

private:
    static bool splitColumn(const QString &name, QString *prefix, int *gid);
    PxDocument *m_doc = nullptr;
    class UndoManager *m_undo = nullptr;
    QMetaObject::Connection m_docConn;
    const SensorsDictionary *m_sensors = nullptr;
};
