#include "recalcdialog.h"
#include "pxdocument.h"
#include "sensorsdictionary.h"
#include "undomanager.h"
#include <QListWidget>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QProgressDialog>
#include <QCoreApplication>

static int colForGid(PxDocument *doc, int gid) {
    const QString want = QStringLiteral("S") + QString::number(gid);
    for (int i = 0; i < doc->fieldCount(); ++i)
        if (!doc->field(i).name.compare(want, Qt::CaseInsensitive)) return i;
    return -1;
}

static QString nameFor(const SensorsDictionary *s, int gid, PxDocument *doc) {
    if (s && s->isLoaded() && s->contains(gid)) {
        const auto inf = s->info(gid);
        QString t = inf.fullName;
        if (!inf.units.isEmpty()) t += QStringLiteral(", ") + inf.units;
        return t;
    }
    const int c = colForGid(doc, gid);
    return c >= 0 ? doc->field(c).name : QString::number(gid);
}

SumRecalcDialog::SumRecalcDialog(Mode mode, PxDocument *doc,
                                 const SensorsDictionary *s, QWidget *parent)
    : QDialog(parent), m_mode(mode), m_doc(doc), m_sensors(s)
{
    auto *v = new QVBoxLayout(this);
    if (mode == Capacities) {
        m_fixedTarget = 720;
        setWindowTitle(QStringLiteral("Пересчёт суммарного объёма емкостей"));
        v->addWidget(new QLabel(QStringLiteral("Сумма будет записана в параметр 720 — %1")
                                    .arg(nameFor(s, 720, doc)), this));
    } else {
        setWindowTitle(QStringLiteral("Пересчёт суммарного газа хроматографа"));
        v->addWidget(new QLabel(QStringLiteral("Целевой параметр суммы:"), this));
        m_targetCombo = new QComboBox(this);
        for (int g : {1600, 1700})
            m_targetCombo->addItem(QString("%1 — %2").arg(g).arg(nameFor(s, g, doc)), g);
        v->addWidget(m_targetCombo);
        connect(m_targetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int){ rebuildList(); });
    }
    v->addWidget(new QLabel(QStringLiteral("Параметры, входящие в сумму:"), this));
    m_list = new QListWidget(this);
    v->addWidget(m_list);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    v->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    rebuildList();
    resize(430, 480);
}

void SumRecalcDialog::rebuildList() {
    m_list->clear();
    int lo, hi;
    if (m_mode == Capacities)          { lo = 711;  hi = 718;  }
    else if (targetGid() == 1600)      { lo = 1601; hi = 1627; }
    else                               { lo = 1701; hi = 1721; }
    for (int g = lo; g <= hi; ++g) {
        if (colForGid(m_doc, g) < 0) continue;      // показываем только существующие в файле
        auto *it = new QListWidgetItem(QString("%1 — %2").arg(g).arg(nameFor(m_sensors, g, m_doc)));
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Checked);
        it->setData(Qt::UserRole, g);
        m_list->addItem(it);
    }
}

int SumRecalcDialog::targetGid() const {
    if (m_mode == Capacities) return m_fixedTarget;
    return m_targetCombo ? m_targetCombo->currentData().toInt() : 1600;
}

QVector<int> SumRecalcDialog::selectedGids() const {
    QVector<int> out;
    for (int i = 0; i < m_list->count(); ++i) {
        auto *it = m_list->item(i);
        if (it->checkState() == Qt::Checked) out << it->data(Qt::UserRole).toInt();
    }
    return out;
}

bool runSumRecalc(PxDocument *doc, UndoManager *undo, int targetGid,
                  const QVector<int> &srcGids, QWidget *parent, const QString &title)
{
    const int tcol = colForGid(doc, targetGid);
    if (tcol < 0) {
        QMessageBox::warning(parent, title,
            QString("Колонка S%1 не найдена в открытом файле").arg(targetGid));
        return false;
    }
    QVector<int> scols;
    for (int g : srcGids) { const int c = colForGid(doc, g); if (c >= 0) scols << c; }
    if (scols.isEmpty()) {
        QMessageBox::warning(parent, title, QStringLiteral("Не выбрано ни одного параметра для суммы"));
        return false;
    }
    const int n = doc->recordCount();
    QProgressDialog dlg(title, QStringLiteral("Отмена"), 0, n, parent);
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(0);
    dlg.setValue(0);
    parent->setDisabled(true);
    doc->setSilent(true);
    if (undo) undo->beginGroup();
    bool canceled = false;
    for (int r = 0; r < n; ++r) {
        double sum = 0;
        for (int c : scols) sum += doc->value(r, c).toDouble();
        if (undo) undo->pushChange(r, tcol, doc->value(r, tcol), sum);
        doc->setValue(r, tcol, sum, false);
        if ((r & 255) == 0) {
            dlg.setValue(r);
            QCoreApplication::processEvents(QEventLoop::AllEvents);
            if (dlg.wasCanceled()) { canceled = true; break; }
        }
    }
    dlg.setValue(n);
    if (canceled) {
        undo->undo();                 // откатываем всю группу
    } else {
        if (undo) undo->endGroup();
    }
    doc->setSilent(false);
    // на диск не пишем: сохранение только явное (Save / «Сохранить и выйти»);
    // интерфейс обновится через cellChanged + invalidateDataCache/refresh
    parent->setDisabled(false);
    return !canceled;
}
