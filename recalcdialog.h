#pragma once
#include <QDialog>
#include <QVector>
class PxDocument; class SensorsDictionary; class UndoManager;
class QListWidget; class QComboBox; class QLabel;

class SumRecalcDialog : public QDialog {
    Q_OBJECT
public:
    enum Mode { Capacities, Gas };
    SumRecalcDialog(Mode mode, PxDocument *doc, const SensorsDictionary *s,
                    QWidget *parent = nullptr);
    int targetGid() const;
    QVector<int> selectedGids() const;
private:
    void rebuildList();
    Mode m_mode;
    PxDocument *m_doc;
    const SensorsDictionary *m_sensors;
    QComboBox *m_targetCombo = nullptr;
    QListWidget *m_list = nullptr;
    int m_fixedTarget = 0;
};

bool runSumRecalc(PxDocument *doc, UndoManager *undo, int targetGid,
                  const QVector<int> &srcGids, QWidget *parent, const QString &title);
