#pragma once
#include <QMainWindow>
#include "pxdocument.h"
#include "paradoxmodel.h"
#include "sensorsdictionary.h"
#include "logview.h"
#include "undomanager.h"

namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onOpen();
    bool openPath(const QString &path, bool interactive);
    QString defaultNgcPath() const;
    void cleanVolumeSpikes();
    int columnForGid(int gid) const;
    int despikeColumn(int col);
    void persistLastFile(const QString &path);
    static QString readLastFile();
    void onSave();
    void onAddRecord();
    void onUpdateUndoActions();

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    QStringList m_despikeLog;
    QString sensorsPath() const;
    void loadSensors(bool interactive);

    Ui::MainWindow *ui;
    PxDocument m_doc;
    ParadoxModel m_model;
    SensorsDictionary m_sensors;
    UndoManager *m_undo = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actRedo = nullptr;
    LogView *m_log = nullptr;
};
