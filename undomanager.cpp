#include "undomanager.h"
#include "pxdocument.h"

UndoManager::UndoManager(PxDocument *doc, QObject *parent)
    : QObject(parent), m_doc(doc) {}

void UndoManager::clear() {
    m_stack.clear();
    m_pos = -1;
    m_groupDepth = 0;
    m_groupFirstOld.clear();
    emit changed();
}

bool UndoManager::canUndo() const { return m_pos >= 0; }
bool UndoManager::canRedo() const { return m_pos + 1 < m_stack.size(); }

void UndoManager::beginGroup() {
    if (++m_groupDepth == 1) {
        m_groupFirstOld.clear();
        m_groupIndex.clear();
        // создаём пустое действие впереди
        Action a;
        // обрезаем redo-хвост
        if (m_pos + 1 < m_stack.size()) m_stack.remove(m_pos + 1, m_stack.size() - m_pos - 1);
        m_stack.append(a);
        m_pos = m_stack.size() - 1;
    }
}

void UndoManager::endGroup() {
    if (--m_groupDepth == 0) {
        // если группа пустая (ничего не рисовалось) — убираем
        if (m_stack[m_pos].entries.isEmpty()) {
            m_stack.removeLast();
            --m_pos;
        }
        m_groupFirstOld.clear();
        m_groupIndex.clear();
        emit changed();
    }
}

void UndoManager::pushChange(int row, int col, const QVariant &oldVal, const QVariant &newVal) {
    if (!m_doc) return;
    if (oldVal == newVal) return;
    const QPair<int,int> key{row, col};
    if (m_groupDepth > 0) {
        // группа: сохраняем только первое "старое" значение
        if (!m_groupFirstOld.contains(key)) {
            m_groupFirstOld.insert(key, oldVal);
        }
        Entry e{row, col, m_groupFirstOld.value(key), newVal};
        auto &ents = m_stack[m_pos].entries;
        const auto it = m_groupIndex.constFind(key);
        if (it != m_groupIndex.constEnd()) { ents[it.value()].newVal = newVal; return; }
        m_groupIndex.insert(key, ents.size());
        ents.append(e);
    } else {
        // одиночное действие
        if (m_pos + 1 < m_stack.size()) m_stack.remove(m_pos + 1, m_stack.size() - m_pos - 1);
        Action a;
        a.entries.append({row, col, oldVal, newVal});
        m_stack.append(a);
        m_pos = m_stack.size() - 1;
        if (m_stack.size() > m_max) {
            m_stack.removeFirst();
            --m_pos;
        }
        emit changed();
    }
}

void UndoManager::applyAction(const Action &a, bool forward) {
    if (!m_doc) return;
    const int n = a.entries.size();
    // undo — применяем в обратном порядке, redo — в прямом
    const int start = forward ? 0 : n - 1;
    const int step  = forward ? 1 : -1;
    for (int i = start; i >= 0 && i < n; i += step) {
        const Entry &e = a.entries[i];
        const QVariant v = forward ? e.newVal : e.oldVal;
        m_doc->setValue(e.row, e.col, v, false);   // сам эмитит cellChanged
    }
    emit changed();
}

void UndoManager::undo() {
    if (!canUndo()) return;
    applyAction(m_stack[m_pos], false);
    --m_pos;
}

void UndoManager::redo() {
    if (!canRedo()) return;
    ++m_pos;
    applyAction(m_stack[m_pos], true);
}
