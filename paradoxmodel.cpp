#include "paradoxmodel.h"
#include "undomanager.h"
#include <QRegularExpression>

ParadoxModel::ParadoxModel(QObject *parent) : QAbstractTableModel(parent) {}

void ParadoxModel::setDocument(PxDocument *doc) {
    if (m_docConn) QObject::disconnect(m_docConn);
    beginResetModel(); m_doc = doc; endResetModel();
    if (doc)
        m_docConn = connect(doc, &PxDocument::cellChanged, this, [this](int r, int c) {
            const QModelIndex i = index(r, c);
            if (i.isValid()) emit dataChanged(i, i, {Qt::DisplayRole, Qt::EditRole});
        });
}

void ParadoxModel::setSensors(const SensorsDictionary *dict) {
    m_sensors = dict;
    refresh();
}

void ParadoxModel::refresh() { beginResetModel(); endResetModel(); }

bool ParadoxModel::splitColumn(const QString &name, QString *prefix, int *gid) {
    static const QRegularExpression re(QStringLiteral("^([A-Za-z]*)(\\d+)$"));
    auto m = re.match(name.trimmed());
    if (!m.hasMatch()) return false;
    *prefix = m.captured(1);
    *gid = m.captured(2).toInt();
    return true;
}

int ParadoxModel::rowCount(const QModelIndex &) const { return m_doc ? m_doc->recordCount() : 0; }
int ParadoxModel::columnCount(const QModelIndex &) const { return m_doc ? m_doc->fieldCount() : 0; }

static bool isTimeColumn(const PxDocument &doc, int col) {
    return doc.field(col).name.trimmed().compare(QStringLiteral("Time"), Qt::CaseInsensitive) == 0;
}

static QString formatTimeUs(qint64 ms) {
    if (ms < 0) ms = 0;
    const int h = int(ms / 3600000);
    const int m = int((ms % 3600000) / 60000);
    const int s = int((ms % 60000) / 1000);
    const int r = int(ms % 1000);
    return QStringLiteral("%1:%2:%3.%4")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'))
        .arg(r, 3, 10, QLatin1Char('0'));
}

static bool parseTimeUs(const QString &text, qint64 *us) {
    const QString t = text.trimmed();
    static const QRegularExpression re(QStringLiteral("^(\\d{1,3}):(\\d{1,2}):(\\d{1,2})(?:\\.(\\d{1,3}))?$"));
    const auto m = re.match(t);
    if (m.hasMatch()) {
        const qint64 h  = m.captured(1).toLongLong();
        const int   mi = m.captured(2).toInt();
        const int   s  = m.captured(3).toInt();
        if (mi >= 60 || s >= 60) return false;
        qint64 r = 0;
        if (!m.captured(4).isEmpty()) {
            QString frac = m.captured(4);
            while (frac.size() < 3) frac += QLatin1Char('0');
            r = frac.toLongLong();
        }
        *us = (h * 3600 + mi * 60 + s) * 1000 + r;
        return true;
    }
    bool ok = false;
    const qint64 v = t.toLongLong(&ok);
    if (ok) { *us = v; return true; }
    return false;
}
QVariant ParadoxModel::data(const QModelIndex &index, int role) const {
    if (!m_doc || !index.isValid()) return QVariant();
    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        const QVariant v = m_doc->value(index.row(), index.column());
        if (isTimeColumn(*m_doc, index.column()))
            return formatTimeUs(v.toLongLong());
        return v;
    }
    if (role == Qt::TextAlignmentRole) {
        int t = m_doc->field(index.column()).type;
        if (t == pxfShort || t == pxfLong || t == pxfAutoInc || t == pxfNumber || t == pxfCurrency)
            return int(Qt::AlignRight | Qt::AlignVCenter);
    }
    return QVariant();
}

QVariant ParadoxModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (!m_doc) return QVariant();
    if (orientation != Qt::Horizontal)
        return role == Qt::DisplayRole ? QVariant(section + 1) : QVariant();

    const auto f = m_doc->field(section);
    QString prefix; int gid = 0;
    const bool parsed = splitColumn(f.name, &prefix, &gid);
    const bool known = parsed && m_sensors && m_sensors->isLoaded() && m_sensors->contains(gid);

    if (role == Qt::ToolTipRole) {
        QString tip = QString("Колонка: %1\nТип: %2, длина %3")
                          .arg(f.name).arg(PxDocument::typeName(f.type)).arg(f.length);
        if (known) {
            const auto inf = m_sensors->info(gid);
            tip += QString("\nGID: %1\nНазвание: %2").arg(gid).arg(inf.fullName);
            if (!inf.units.isEmpty()) tip += QString("\nРазмерность: %1").arg(inf.units);
        }
        return tip;
    }
    if (role != Qt::DisplayRole) return QVariant();

    if (known) {
        const auto inf = m_sensors->info(gid);
        QString title = inf.fullName.isEmpty() ? f.name : inf.fullName;
        QString second = f.name;
        if (prefix.compare("D", Qt::CaseInsensitive) == 0) second += " · состояние";
        else if (!inf.units.isEmpty()) second += ", " + inf.units;
        return title + "\n" + second;
    }
    return QString("%1\n[%2, %3]").arg(f.name).arg(PxDocument::typeName(f.type)).arg(f.length);
}

bool ParadoxModel::setData(const QModelIndex &index, const QVariant &value, int role) {
    if (!m_doc || !index.isValid() || role != Qt::EditRole) return false;
    QVariant store = value;
    if (isTimeColumn(*m_doc, index.column())) {
        qint64 us = 0;
        if (!parseTimeUs(value.toString(), &us)) return false;
        store = QVariant(us);
    }
    const QVariant oldVal = m_doc->value(index.row(), index.column());
    if (!m_doc->setValue(index.row(), index.column(), store)) return false;
    if (m_undo) m_undo->pushChange(index.row(), index.column(), oldVal, store);
    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
    return true;
}

Qt::ItemFlags ParadoxModel::flags(const QModelIndex &index) const {
    if (!index.isValid()) return Qt::NoItemFlags;
    Qt::ItemFlags fl = QAbstractTableModel::flags(index);
    if (m_doc && !m_doc->isReadOnly() && !m_doc->hasUnsupportedFields()
        && PxDocument::isEditableType(m_doc->field(index.column()).type))
        fl |= Qt::ItemIsEditable;
    return fl;
}

bool ParadoxModel::appendRecord() {
    if (!m_doc) return false;
    int recno = m_doc->appendRecord();
    refresh();
    return recno >= 0;
}

bool ParadoxModel::removeRecord(int row) {
    if (!m_doc || !m_doc->deleteRecord(row)) return false;
    refresh();
    return true;
}
