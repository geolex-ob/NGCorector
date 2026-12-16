#include <QSet>
#include <QPair>
#pragma once
#include <QSet>
#include <QPair>
#include <QString>
#include <QVariant>
#include <QVector>
#include <QTextCodec>
#include <cstdio>
#include <cstdlib>
extern "C" {
#include <paradox.h>
}

class PxDocument : public QObject {
    Q_OBJECT
public:
    struct Field {
        QString name;
        int type = 0;
        int length = 0;
        int decimals = 0;
        int offset = 0;
    };

    PxDocument();
    ~PxDocument();

    bool open(const QString &path);
    bool flush();
    bool saveAs(const QString &path);
    void close(bool dropBackup = true);

    bool isOpen() const     { return m_doc != nullptr; }
    bool isReadOnly() const { return m_readOnly; }
    QString path() const    { return m_path; }

    int recordCount() const;
    int fieldCount() const { return m_fields.size(); }
    Field field(int idx) const;

    static QString typeName(int type);
    static bool isEditableType(int type);
    static bool isStringType(int type);
    bool hasUnsupportedFields() const;

    void loadAllToMemory();
    bool flushToDisk();
    bool hasUnsavedChanges() const;
    bool importExtendedData();
    bool spliceFromFile(const QString &srcPath);


    QVariant value(int row, int col);
    bool columnStats(int col, double *mn, double *mx, int stride = 1);
    bool setValue(int row, int col, const QVariant &v, bool doFlush = true);
    bool setValueRaw(int row, int col, const QVariant &v, bool doFlush = true);
    void setSilent(bool s) { m_silent = s; }

    bool hasBackup() const { return !m_backupPath.isEmpty(); }
    QString backupPath() const { return m_backupPath; }
    bool diffWithBackup();   // true если файл отличается от бэкапа
    bool restoreFromBackup();
    bool commitBackup();
    void dropBackup();

    int  appendRecord();
    bool deleteRecord(int row);

    QString lastError() const { return m_lastError; }

signals:
    void cellChanged(int row, int col);

private:
    bool readRow(int row, QVector<QVariant> &out);
    QString decodeAlpha(const char *data, int len) const;
    QByteArray encodeAlpha(const QString &s) const;
    void freeRetrieved(pxval_t **rec);
    pxval_t **recordFromDisk(int row, QVector<char*> &allocs);
    void freeRecord(pxval_t **rec, QVector<char*> &allocs);
    void applyVariant(pxval_t *v, const Field &f, const QVariant &q, QByteArray &keep);
    void invalidateCache() { m_cachedRow = -1; }
    int timeColumn() const;

    pxdoc_t *m_doc = nullptr;
    FILE    *m_fp  = nullptr;
    QString  m_path;
    QString  m_lastError;
    QVector<Field> m_fields;
    int  m_recSize = 0;
    bool m_readOnly = false;
    QTextCodec *m_codec = nullptr;   // всегда CP1251
    bool m_silent = false;
    QString m_backupPath;
    // Кэш всех данных в памяти
    QVector<QVector<QVariant>> m_dataCache;
    QSet<QPair<int,int>> m_dirtyCells;
    bool m_cacheLoaded = false;
    int  m_cachedRow = -1;
    QVector<QVariant> m_cachedValues;
};
