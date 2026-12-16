#pragma once
#include <QObject>
#include <QVariant>
#include <QVector>
#include <QHash>
#include <QPair>

class PxDocument;

class UndoManager : public QObject {
    Q_OBJECT
public:
    explicit UndoManager(PxDocument *doc, QObject *parent = nullptr);

    void pushChange(int row, int col, const QVariant &oldVal, const QVariant &newVal);
    void beginGroup();
    void endGroup();

    void undo();
    void redo();

    bool canUndo() const;
    bool canRedo() const;

    void clear();
    void setMaxSize(int n) { m_max = qMax(1, n); }

signals:
    void changed();

private:
    struct Entry { int row, col; QVariant oldVal, newVal; };
    struct Action {
        QVector<Entry> entries;           // одно Undo = список правок
    };

    void applyAction(const Action &a, bool forward);

    PxDocument *m_doc;
    QVector<Action> m_stack;
    int m_pos = -1;                        // индекс последнего применённого действия
    int m_max = 100;
    int m_groupDepth = 0;
    QHash<QPair<int,int>, QVariant> m_groupFirstOld;
    QHash<QPair<int,int>, int> m_groupIndex;
};
