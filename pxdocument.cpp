#include <algorithm>
#include <limits>
#include <QMap>
#include "pxdocument.h"
#include <cstring>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QTextCodec>


#ifdef Q_OS_WIN
#include <windows.h>
#endif
PxDocument::PxDocument() { m_codec = QTextCodec::codecForName("CP1251"); }
PxDocument::~PxDocument() { close(); }

QString PxDocument::typeName(int t) {
    switch (t) {
        case pxfAlpha:       return QStringLiteral("Alpha");
        case pxfDate:        return QStringLiteral("Date");
        case pxfShort:       return QStringLiteral("Short");
        case pxfLong:        return QStringLiteral("Long");
        case pxfCurrency:    return QStringLiteral("Currency");
        case pxfNumber:      return QStringLiteral("Number");
        case pxfLogical:     return QStringLiteral("Logical");
        case pxfMemoBLOb:    return QStringLiteral("Memo");
        case pxfBLOb:        return QStringLiteral("Blob");
        case pxfFmtMemoBLOb: return QStringLiteral("FmtMemo");
        case pxfOLE:         return QStringLiteral("OLE");
        case pxfGraphic:     return QStringLiteral("Graphic");
        case pxfTime:        return QStringLiteral("Time");
        case pxfTimestamp:   return QStringLiteral("Timestamp");
        case pxfAutoInc:     return QStringLiteral("AutoInc");
        case pxfBCD:         return QStringLiteral("BCD");
        case pxfBytes:       return QStringLiteral("Bytes");
        default:             return QString("Type_%1").arg(t);
    }
}

bool PxDocument::isEditableType(int t) {
    switch (t) {
        case pxfAlpha: case pxfShort: case pxfLong: case pxfAutoInc:
        case pxfLogical: case pxfNumber: case pxfCurrency:
            return true;
        default: return false;
    }
}

bool PxDocument::isStringType(int t) {
    switch (t) {
        case pxfAlpha: case pxfMemoBLOb: case pxfBLOb: case pxfFmtMemoBLOb:
        case pxfOLE: case pxfGraphic: case pxfBytes:
            return true;
        default: return false;
    }
}

bool PxDocument::hasUnsupportedFields() const {
    for (const Field &f : m_fields)
        switch (f.type) {
            case pxfMemoBLOb: case pxfBLOb: case pxfFmtMemoBLOb:
            case pxfOLE: case pxfGraphic: case pxfBCD: case pxfBytes:
                return true;
            default: break;
        }
    return false;
}

bool PxDocument::open(const QString &path) {
    close();
    QByteArray p = path.toLocal8Bit();
    m_fp = std::fopen(p.constData(), "r+b");
    m_readOnly = false;
    if (!m_fp) { m_fp = std::fopen(p.constData(), "rb"); m_readOnly = true; }
    if (!m_fp) { m_lastError = "Не удалось открыть файл: " + path; return false; }

    m_doc = PX_new();
    if (PX_open_fp(m_doc, m_fp) != 0) {
        PX_delete(m_doc); m_doc = nullptr;
        std::fclose(m_fp); m_fp = nullptr;
        m_lastError = "PX_open_fp: файл не похож на Paradox DB";
        return false;
    }
    // перекодировку делаем сами через QTextCodec, pxlib отдаёт байты как есть

    int n = PX_get_num_fields(m_doc);
    if (n <= 0) { close(); m_lastError = "PX_get_num_fields вернул <= 0"; return false; }
    m_fields.resize(n);
    int off = 0;
    for (int i = 0; i < n; ++i) {
        pxfield_t *pf = PX_get_field(m_doc, i);
        Field &f = m_fields[i];
        f.name = QString::fromLatin1(pf->px_fname);
        f.type = pf->px_ftype; f.length = pf->px_flen;
        f.decimals = pf->px_fdc; f.offset = off;
        off += pf->px_flen;
    }
    m_recSize = PX_get_recordsize(m_doc);
    m_path = path;
    invalidateCache();
    // бэкап рядом с программой для «отменить изменения при выходе»
    const QString dst = QDir(QCoreApplication::applicationDirPath())
            .absoluteFilePath(QStringLiteral(".NGCorector_")
            + QFileInfo(path).fileName() + QStringLiteral(".bak"));
    QFile::remove(dst);
    if (QFile::copy(path, dst)) m_backupPath = dst;
    loadAllToMemory();
    return true;
}

void PxDocument::close(bool dropBackup) {
    if (m_doc) { PX_close(m_doc); PX_delete(m_doc); m_doc = nullptr; }
    if (m_fp)  { std::fclose(m_fp); m_fp = nullptr; }
    m_fields.clear(); m_path.clear(); m_recSize = 0;
    m_dataCache.clear(); m_dirtyCells.clear(); m_cacheLoaded = false;
    if (dropBackup && !m_backupPath.isEmpty()) {
        QFile::remove(m_backupPath);
        m_backupPath.clear();
    }
    invalidateCache();
}

bool PxDocument::flush() {
    if (!m_fp) { m_lastError = "Файл не открыт"; return false; }
    return std::fflush(m_fp) == 0;
}

int PxDocument::recordCount() const { return m_doc ? PX_get_num_records(m_doc) : 0; }

PxDocument::Field PxDocument::field(int idx) const {
    if (idx < 0 || idx >= m_fields.size()) return Field();
    return m_fields[idx];
}

void PxDocument::freeRetrieved(pxval_t **rec) {
    if (!rec) return;
    for (int i = 0; i < m_fields.size(); ++i) {
        pxval_t *v = rec[i];
        if (!v) continue;
        if (!v->isnull && isStringType(v->type) && v->value.str.val)
            std::free(v->value.str.val);
        std::free(v);
    }
    std::free(rec);
}

bool PxDocument::readRow(int row, QVector<QVariant> &out) {
    if (!m_doc) return false;
    if (row == m_cachedRow && m_cachedValues.size() == m_fields.size()) {
        out = m_cachedValues; return true;
    }
    pxval_t **rec = PX_retrieve_record(m_doc, row);
    if (!rec) { m_lastError = QString("PX_retrieve_record(%1) failed").arg(row); return false; }

    out.resize(m_fields.size());
    for (int i = 0; i < m_fields.size(); ++i) {
        const Field &f = m_fields[i];
        pxval_t *v = rec[i];
        if (!v || v->isnull) { out[i] = QVariant(); continue; }
        switch (f.type) {
            case pxfAlpha: {
                QString s = decodeAlpha(v->value.str.val, v->value.str.len);
                while (s.endsWith(QChar('\0'))) s.chop(1);
                out[i] = s;
                break;
            }
            case pxfShort: case pxfLong: case pxfAutoInc:
                out[i] = qlonglong(v->value.lval); break;
            case pxfLogical:
                out[i] = (v->value.lval != 0); break;
            case pxfNumber: case pxfCurrency:
                out[i] = v->value.dval; break;
            case pxfDate: {
                char *s = PX_date2string(m_doc, v->value.lval, "Y-m-d");
                out[i] = s ? QString::fromLatin1(s) : QVariant();
                if (s) std::free(s);
                break;
            }
            case pxfTime: {
                char *s = PX_time2string(m_doc, v->value.lval, "H:i:s");
                out[i] = s ? QString::fromLatin1(s) : QVariant();
                if (s) std::free(s);
                break;
            }
            case pxfTimestamp: {
                char *s = PX_timestamp2string(m_doc, v->value.dval, "Y-m-d H:i:s");
                out[i] = s ? QString::fromLatin1(s) : QVariant();
                if (s) std::free(s);
                break;
            }
            default:
                out[i] = QString("<%1>").arg(typeName(f.type)); break;
        }
    }
    freeRetrieved(rec);
    m_cachedRow = row;
    m_cachedValues = out;
    return true;
}

QVariant PxDocument::value(int row, int col) {
    if (!m_doc || col < 0 || col >= m_fields.size()) return QVariant();
    if (row < 0 || row >= recordCount()) return QVariant();
    
    // Если кэш загружен, берем актуальное значение из него (включая несохраненные правки)
    if (m_cacheLoaded && row < m_dataCache.size() && col < m_dataCache[row].size()) {
        return m_dataCache[row][col];
    }
    
    // Иначе читаем с диска
    QVector<QVariant> vals;
    if (!readRow(row, vals)) return QString("#READ_ERR");
    return vals[col];
}

pxval_t **PxDocument::recordFromDisk(int row, QVector<char*> &allocs) {
    pxval_t **src = PX_retrieve_record(m_doc, row);
    if (!src) return nullptr;
    int n = m_fields.size();
    pxval_t **rec = (pxval_t**)std::calloc(n, sizeof(pxval_t*));
    for (int i = 0; i < n; ++i) {
        pxval_t *v = (pxval_t*)std::calloc(1, sizeof(pxval_t));
        *v = *src[i];
        if (!src[i]->isnull && isStringType(src[i]->type) && src[i]->value.str.val) {
            int len = src[i]->value.str.len;
            char *dup = (char*)std::malloc(len + 1);
            std::memcpy(dup, src[i]->value.str.val, len);
            dup[len] = '\0';
            v->value.str.val = dup;
            v->value.str.len = len;
            allocs.append(dup);
        }
        rec[i] = v;
    }
    freeRetrieved(src);
    return rec;
}

void PxDocument::freeRecord(pxval_t **rec, QVector<char*> &allocs) {
    if (rec) {
        for (int i = 0; i < m_fields.size(); ++i) std::free(rec[i]);
        std::free(rec);
    }
    for (char *s : allocs) std::free(s);
    allocs.clear();
}

void PxDocument::applyVariant(pxval_t *v, const Field &f, const QVariant &q, QByteArray &keep) {
    if (!q.isValid() || q.isNull() || (q.type() == QVariant::String && q.toString().isEmpty())) {
        v->isnull = 1; return;
    }
    v->isnull = 0;
    switch (f.type) {
        case pxfAlpha:
            keep = encodeAlpha(q.toString());
            if (keep.size() > f.length) keep.truncate(f.length);
            v->value.str.val = keep.data();
            v->value.str.len = keep.size();
            break;
        case pxfShort: case pxfLong: case pxfAutoInc:
            v->value.lval = q.toLongLong(); break;
        case pxfLogical:
            v->value.lval = q.toBool() ? 1 : 0; break;
        case pxfNumber: case pxfCurrency:
            v->value.dval = q.toDouble(); break;
        default: v->isnull = 1; break;
    }
}


bool PxDocument::setValueRaw(int row, int col, const QVariant &v, bool doFlush) {
    if (!m_doc) { m_lastError = "Файл не открыт"; return false; }
    if (m_readOnly) { m_lastError = "Файл открыт только для чтения"; return false; }
    if (col < 0 || col >= m_fields.size() || row < 0 || row >= recordCount()) return false;
    if (!isEditableType(m_fields[col].type)) {
        m_lastError = QString("Тип %1 пока не редактируется").arg(typeName(m_fields[col].type));
        return false;
    }
    if (!m_cacheLoaded) loadAllToMemory();
    m_dataCache[row][col] = v;
    m_dirtyCells.insert({row, col});
    if (!m_silent) emit cellChanged(row, col);
    return true;
}
bool PxDocument::setValue(int row, int col, const QVariant &v, bool doFlush) {
    if (!m_doc) { m_lastError = "Файл не открыт"; return false; }
    if (m_readOnly) { m_lastError = "Файл открыт только для чтения"; return false; }
    if (col < 0 || col >= m_fields.size() || row < 0 || row >= recordCount()) return false;
    if (!isEditableType(m_fields[col].type)) {
        m_lastError = QString("Тип %1 пока не редактируется").arg(typeName(m_fields[col].type));
        return false;
    }
    if (!m_cacheLoaded) loadAllToMemory();
    m_dataCache[row][col] = v;
    m_dirtyCells.insert({row, col});
    if (!m_silent) emit cellChanged(row, col);
    return true;
}

int PxDocument::appendRecord() {
    if (!m_doc || m_readOnly) { m_lastError = "Нет файла или только чтение"; return -1; }
    if (hasUnsupportedFields()) { m_lastError = "BLOB/BCD/Bytes не поддержаны при вставке"; return -1; }
    int n = m_fields.size();
    pxval_t **rec = (pxval_t**)std::calloc(n, sizeof(pxval_t*));
    for (int i = 0; i < n; ++i) {
        pxval_t *v = (pxval_t*)std::calloc(1, sizeof(pxval_t));
        v->type = m_fields[i].type; v->isnull = 1;
        rec[i] = v;
    }
    int recno = PX_insert_record(m_doc, rec);
    for (int i = 0; i < n; ++i) std::free(rec[i]);
    std::free(rec);
    if (recno < 0) { m_lastError = "PX_insert_record failed"; return -1; }
    invalidateCache(); flush();
    return recno;
}

bool PxDocument::deleteRecord(int row) {
    if (!m_doc || m_readOnly) { m_lastError = "Нет файла или только чтение"; return false; }
    if (row < 0 || row >= recordCount()) return false;
    if (PX_delete_record(m_doc, row) != 0) {
        m_lastError = QString("PX_delete_record(%1) failed").arg(row); return false;
    }
    invalidateCache(); flush();
    return true;
}

bool PxDocument::saveAs(const QString &path) {
    if (!m_doc) return false;
    if (hasUnsupportedFields()) { m_lastError = "Save As с BLOB/BCD/Bytes не поддержан"; return false; }
    int n = m_fields.size();
    pxfield_t *fields = (pxfield_t*)std::calloc(n, sizeof(pxfield_t));
    for (int i = 0; i < n; ++i) {
        fields[i].px_fname = ::strdup(m_fields[i].name.toLatin1().constData());
        fields[i].px_ftype = char(m_fields[i].type);
        fields[i].px_flen  = m_fields[i].length;
        fields[i].px_fdc   = m_fields[i].decimals;
    }
    FILE *fp = std::fopen(path.toLocal8Bit().constData(), "w+b");
    if (!fp) {
        for (int i = 0; i < n; ++i) std::free(fields[i].px_fname);
        std::free(fields);
        m_lastError = "Не удалось создать файл: " + path; return false;
    }
    pxdoc_t *nd = PX_new();
    if (PX_create_fp(nd, fields, n, fp, pxfFileTypNonIndexDB) != 0) {
        PX_delete(nd); std::fclose(fp);
        m_lastError = "PX_create_fp failed"; return false;
    }
    // копия создаётся в той же кодировке, что и исходник
    int total = recordCount();
    for (int r = 0; r < total; ++r) {
        QVector<char*> allocs;
        pxval_t **rec = recordFromDisk(r, allocs);
        if (!rec) continue;
        PX_insert_record(nd, rec);
        freeRecord(rec, allocs);
    }
    PX_close(nd); PX_delete(nd); std::fclose(fp);
    return true;
}

QString PxDocument::decodeAlpha(const char *data, int len) const {
    if (!data || len <= 0) return QString();
    QString s = m_codec ? m_codec->toUnicode(data, len) : QString::fromLocal8Bit(data, len);
    while (s.endsWith(QChar('\0'))) s.chop(1);
    return s;
}

QByteArray PxDocument::encodeAlpha(const QString &s) const {
    return m_codec ? m_codec->fromUnicode(s) : s.toLocal8Bit();
}


bool PxDocument::columnStats(int col, double *mn, double *mx, int stride) {
    if (!m_doc || col < 0 || col >= m_fields.size()) return false;
    const int n = recordCount();
    bool any = false; double lo = 0, hi = 0;
    for (int r = 0; r < n; r += qMax(1, stride)) {
        pxval_t **rec = PX_retrieve_record(m_doc, r);
        if (!rec) continue;
        pxval_t *v = rec[col];
        double d = 0; bool ok = false;
        if (v && !v->isnull) {
            if (v->type == pxfNumber || v->type == pxfCurrency || v->type == pxfTimestamp)
                { d = v->value.dval; ok = true; }
            else { d = double(v->value.lval); ok = true; }
        }
        freeRetrieved(rec);
        if (!ok) continue;
        if (!any) { lo = hi = d; any = true; }
        else { lo = qMin(lo, d); hi = qMax(hi, d); }
    }
    if (!any) return false;
    if (mn) *mn = lo;
    if (mx) *mx = hi;
    return true;
}

bool PxDocument::diffWithBackup() {
    if (m_backupPath.isEmpty() || m_path.isEmpty()) return false;
    QFile a(m_path), b(m_backupPath);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly)) return true;
    return a.readAll() != b.readAll();
}

bool PxDocument::restoreFromBackup() {
    if (m_backupPath.isEmpty() || m_path.isEmpty()) return false;
    QFile b(m_backupPath);
    if (!b.open(QIODevice::ReadOnly)) return false;
    const QByteArray data = b.readAll();
    b.close();
    const QString target = m_path;
    const QString tmp = target + QStringLiteral(".ngrestore");
    QFile::remove(tmp);
    {
        QFile out(tmp);
        if (!out.open(QIODevice::WriteOnly)) return false;   // текущий файл не трогаем
        if (out.write(data) != data.size()) { out.close(); QFile::remove(tmp); return false; }
        out.close();
    }
    close(false);                    // отпускаем дескриптор, бэкап оставляем
        {
        bool replaced = false;
#ifdef Q_OS_WIN
        // Под Windows используем MoveFileEx с заменой — ::rename не умеет заменять
        replaced = MoveFileExW((const wchar_t*)tmp.utf16(),
                               (const wchar_t*)target.utf16(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
#else
        replaced = (::rename(tmp.toLocal8Bit().constData(),
                             target.toLocal8Bit().constData()) == 0);
#endif
        if (!replaced) {
            QFile::remove(tmp);   // подмена не удалась — файл остаётся как был
            return false;
        }
    }    QFile::remove(tmp);
    QFile::remove(m_backupPath);
    m_backupPath.clear();
    return open(target);             // open() создаст новый бэкап от восстановленного файла
}

void PxDocument::dropBackup() {
    if (!m_backupPath.isEmpty()) {
        QFile::remove(m_backupPath);
        m_backupPath.clear();
    }
}

bool PxDocument::commitBackup() {
    if (m_path.isEmpty() || m_backupPath.isEmpty()) return false;
    flush();                                   // сбрасываем текущие правки на диск
    QFile::remove(m_backupPath);
    return QFile::copy(m_path, m_backupPath);  // бэкап = состояние на момент Save
}
void PxDocument::loadAllToMemory() {
    if (m_cacheLoaded || !m_doc) return;
    const int rows = recordCount();
    const int cols = m_fields.size();
    m_dataCache.resize(rows);
    for (int r = 0; r < rows; ++r) {
        m_dataCache[r].resize(cols);
        QVector<QVariant> vals;
        if (readRow(r, vals)) {
            m_dataCache[r] = vals;
        }
    }
    m_cacheLoaded = true;
    m_dirtyCells.clear();
}

bool PxDocument::flushToDisk() {
    if (!m_cacheLoaded || m_dirtyCells.isEmpty()) return true;
    if (m_readOnly) { m_lastError = "Файл открыт только для чтения"; return false; }
    
    for (const auto &cell : m_dirtyCells) {
        int row = cell.first;
        int col = cell.second;
        const QVariant &v = m_dataCache[row][col];
        
        // Записываем через pxlib
        QVector<char*> allocs;
        pxval_t **rec = recordFromDisk(row, allocs);
        if (!rec) continue;
        
        QByteArray keep;
        applyVariant(rec[col], m_fields[col], v, keep);
        PX_update_record(m_doc, rec, row);
        freeRecord(rec, allocs);
    }
    
    m_dirtyCells.clear();
    flush();
    return true;
}

bool PxDocument::hasUnsavedChanges() const {
    return m_cacheLoaded && !m_dirtyCells.isEmpty();
}

int PxDocument::timeColumn() const {
    for (int i = 0; i < m_fields.size(); ++i)
        if (m_fields[i].name.compare("Time", Qt::CaseInsensitive) == 0) return i;
    return -1;
}

static QVector<qint64> monoTimes(const QVector<QVariant> &col) {
    QVector<qint64> out; out.reserve(col.size());
    qint64 prev = std::numeric_limits<qint64>::min();
    qint64 off = 0;
    for (const QVariant &v : col) {
        qint64 t = qRound64(v.toDouble()) + off;
        if (t < prev) { off += 86400000; t += 86400000; }
        prev = t; out.append(t);
    }
    return out;
}

bool PxDocument::importExtendedData() {
    if (!isOpen()) { m_lastError = QStringLiteral("Файл не открыт"); return false; }
    if (!m_cacheLoaded) loadAllToMemory();
    const QVector<QVector<QVariant>> old = m_dataCache;   // снимок правок
    const int oldRows = old.size();
    const int tcol = timeColumn();
    const QString p = m_path;
    close(false);
    if (!open(p)) return false;                            // хэндл видит новый размер файла
    const int newRows = recordCount();
    QMap<qint64,int> byTime; QVector<qint64> oldT;
    if (tcol >= 0) {
        QVector<QVariant> oc, nc;
        for (int i = 0; i < oldRows; ++i) oc.append(old[i][tcol]);
        for (int r = 0; r < newRows; ++r) nc.append(value(r, tcol));
        oldT = monoTimes(oc);
        const QVector<qint64> newT = monoTimes(nc);
        for (int r = 0; r < newRows; ++r) byTime.insert(newT[r], r);
    }
    setSilent(true);
    for (int i = 0; i < oldRows; ++i) {
        int target = i;
        if (tcol >= 0) {
            auto it = byTime.find(oldT[i]);
            if (it == byTime.end()) continue;              // времени нет на диске — пропускаем
            target = it.value();
        }
        if (target < 0 || target >= newRows) continue;
        for (int col = 0; col < m_fields.size(); ++col) {
            const QVariant ov = old[i][col];
            if (ov != value(target, col)) setValue(target, col, ov, false);  // вернуть правку
        }
    }
    setSilent(false);
    commitBackup();                                        // точка отката = новый диск
    return true;
}

bool PxDocument::spliceFromFile(const QString &srcPath) {
    if (!isOpen()) { m_lastError = QStringLiteral("Файл не открыт"); return false; }
    if (!m_cacheLoaded) loadAllToMemory();
    const int tcol = timeColumn();
    if (tcol < 0) { m_lastError = QStringLiteral("В открытом файле нет колонки Time"); return false; }
    PxDocument src;
    if (!src.open(srcPath)) { m_lastError = src.lastError(); return false; }
    src.loadAllToMemory();
    const int stcol = src.timeColumn();
    if (stcol < 0) { m_lastError = QStringLiteral("В файле-источнике нет колонки Time"); return false; }
    const int nOpen = recordCount(), nSrc = src.recordCount();
    if (nOpen <= 0 || nSrc <= 0) { m_lastError = QStringLiteral("Пустой файл"); return false; }

    QVector<QVariant> oc; for (int r=0;r<nOpen;++r) oc.append(value(r,tcol));
    const QVector<qint64> oT = monoTimes(oc);
    const qint64 openLast = oT.last();
    QVector<qint64> diffs; for (int r=1;r<nOpen;++r) diffs.append(oT[r]-oT[r-1]);
    qint64 step = 1;
    if (!diffs.isEmpty()) { std::sort(diffs.begin(), diffs.end()); step = diffs[diffs.size()/2]; }
    if (step <= 0) step = 1;

    QVector<QVariant> sc; for (int r=0;r<nSrc;++r) sc.append(src.value(r,stcol));
    const QVector<qint64> sT = monoTimes(sc);
    qint64 dayOff = 0;
    while (sT[0] + dayOff <= openLast) dayOff += 86400000;
    const qint64 srcFirst = sT[0] + dayOff;
    const qint64 gap = srcFirst - openLast;

    QVector<int> srcColFor(m_fields.size(), -1);
    for (int cc=0;cc<m_fields.size();++cc)
        for (int s=0;s<src.fieldCount();++s)
            if (src.field(s).name.compare(m_fields[cc].name, Qt::CaseInsensitive)==0) { srcColFor[cc]=s; break; }
    auto isNum = [&](int t){ return t==pxfNumber||t==pxfCurrency||t==pxfShort||t==pxfLong; };
    auto ensureRow = [&](int row){
        if (m_dataCache.size() <= row) m_dataCache.resize(row+1);
        if (m_dataCache[row].size() < m_fields.size()) m_dataCache[row].resize(m_fields.size());
    };

    setSilent(true);
    if (gap > step) {   // пропуск больше шага записи -> достраиваем прямыми
        QVector<QVariant> lastV(m_fields.size()), firstV(m_fields.size());
        for (int cc=0;cc<m_fields.size();++cc) {
            lastV[cc] = value(nOpen-1, cc);
            const int s = srcColFor[cc];
            firstV[cc] = (s>=0) ? src.value(0,s) : lastV[cc];
        }
        for (qint64 t = openLast + step; t < srcFirst; t += step) {
            const double frac = double(t - openLast) / double(gap);
            const int row = appendRecord(); ensureRow(row);
            for (int cc=0;cc<m_fields.size();++cc) {
                QVariant v;
                if (cc == tcol) v = QVariant(double(t % 86400000));
                else if (isNum(m_fields[cc].type)) {
                    const double a = lastV[cc].toDouble(), b = firstV[cc].toDouble();
                    v = QVariant(a + (b-a)*frac);
                } else v = lastV[cc];
                setValue(row, cc, v, false);
            }
        }
    }
    for (int r=0;r<nSrc;++r) {   // перенос строк источника
        const int row = appendRecord(); ensureRow(row);
        for (int cc=0;cc<m_fields.size();++cc) {
            const int s = srcColFor[cc];
            QVariant v;
            if (cc == tcol) v = QVariant(double((sT[r]+dayOff) % 86400000));
            else if (s>=0) v = src.value(r,s);
            else v = value(nOpen-1, cc);
            setValue(row, cc, v, false);
        }
    }
    setSilent(false);
    return true;
}
