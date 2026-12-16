#include <QCoreApplication>
#include <QSettings>
#pragma once
#include <QWidget>
#include <QScrollBar>
#include "logconfig.h"
#include "sensorsdictionary.h"
#include <QLabel>
class PxDocument;

class LogView : public QWidget {
    Q_OBJECT
public:
    explicit LogView(QWidget *parent = nullptr);
    void setDocument(PxDocument *doc);
    void invalidateDataCache();
    void setSensors(const SensorsDictionary *dict) { m_sensors = dict; update(); }
    void setUndo(class UndoManager *u) { m_undo = u; }
    void setPencilEnabled(bool on);
    void setLineToolEnabled(bool on);
    void setNoiseToolEnabled(bool on);
    void setNoisePercent(double p) { m_noisePercent = p; QSettings settings(QCoreApplication::applicationDirPath() + QStringLiteral("/NGCorector.ini"), QSettings::IniFormat); settings.setValue("noisePercent", p); }
    double noisePercent() const { return m_noisePercent; }
    void setLabelToolEnabled(bool on);
    void setGasToolEnabled(bool on);
    void setGasStepSec(int s) { m_gasStepSec = qBound(60, s, 200); QSettings settings(QCoreApplication::applicationDirPath() + QStringLiteral("/NGCorector.ini"), QSettings::IniFormat); settings.setValue("gasStepSec", m_gasStepSec); }
    int gasStepSec() const { return m_gasStepSec; }
    void setTimeScaleMinutes(double m);
    double timeScaleMinutes() const { return m_scaleMs / 60000.0; }
    void setConfigPath(const QString &path);
    bool saveConfigAs(const QString &path);
    bool loadConfigFrom(const QString &path);
    void saveConfig();

signals:
    void message(const QString &);
    void scaleChanged(double minutes);

protected:
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void showSelectionStatsDialog(int ti);
    void applyExactValuesDialog(int ti);
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void showEvent(QShowEvent *) override;

private:
    int headerHeight() const;
    int trackAt(const QPoint &pos) const;
    QString curveName(int column) const;
    QString timeLabel(int row) const;
    void buildDefaultConfig();
    QRect plotRect(int track) const;
    int rowAt(int y) const;
    double xToValue(int track, int curve, int x) const;
    bool hitCurve(const QPoint &pos, int *track, int *curve) const;
    void drawAt(const QPoint &pos);
    void applyLineSegment();
    void applyNoise();
    int gasColumnForGid(int gid);
    int gasAnchorColumn();
    qint64 gasAnchorTime();
    void applyGasSteps();
    qint64 rowTime(int row) const;
    double valueShiftPerPx() const;
    double valToFrac(int track, const CurveConfig &c, double v) const;
    double fracToVal(int track, const CurveConfig &c, double f) const;
    void applyTrackRange(int track, double mn, double mx);
    QRect logCheckRect(int track) const;
    void viewRange(int *first, int *nRows) const;
    bool curveForColumn(int col, int *track, CurveConfig *out) const;
    QPointF anchorPoint(const LabelConfig &lb, const QRect &tr, int first, int nRows) const;
    QRectF labelRect(int idx) const;
    int labelAt(const QPoint &pos) const;
    void resolveOverlap(int idx);
    void addLabelAt(int track, int curve, const QPoint &pos);
    void updateDrawTip(const QPoint &pos, int row, double val, int col);
    void rebuildTimes();
    void syncScroll();
    qreal rowFrac(int row) const;
    static qint64 niceTick(qint64 scale);
    QString timeLabelMs(qint64 ms) const;
    void ensureCache();
    void updateCacheCell(int row, int col);

    PxDocument *m_doc = nullptr;
    const SensorsDictionary *m_sensors = nullptr;
    LogConfig m_cfg;
    QString m_cfgPath;
    QScrollBar *m_vbar;
    int m_rowsVisible = 2000;
    int m_timeCol = -1;
    bool m_pencil = false;
    bool m_drawing = false;
    int m_selTrack = -1, m_selCurve = -1;
    int m_hoverTrack = -1, m_hoverCurve = -1;
    int m_lastDrawRow = -1;
    class UndoManager *m_undo = nullptr;
    QMetaObject::Connection m_docConn;
    bool m_lineTool = false;
    bool m_lineArmed = false;
    int m_lineStartRow = -1;  double m_lineStartVal = 0;
    int m_lineCurRow   = -1;  double m_lineCurVal   = 0;
    bool m_noiseTool = false;
    double m_noisePercent = 5.0;
    bool m_gasTool = false;
    int m_gasStepSec = 60;
    bool m_gasDragging = false;
    int m_gasStartRow = -1, m_gasCurRow = -1;
    int m_gasMinRow = -1, m_gasMaxRow = -1;
    QVector<double> m_gasVals;
    // выделение участка (Shift+LMB) и групповое смещение значения
    bool m_shiftDragging = false;
    int m_shiftTrack = -1;
    int m_shiftRow0 = -1, m_shiftRow1 = -1;
    bool m_valDragging = false;
    int m_valCol = -1;
    int m_valPressX = -1;
    double m_valDelta = 0;
    QVector<double> m_valOrig;
    int m_valRow0 = 0, m_valRow1 = 0;
    bool m_labelTool = false;
    int m_dragLabel = -1;
    QLabel *m_drawTip = nullptr;
    QColor m_tipColor;
    QVector<qint64> m_times;
    bool m_timeValid = false;
    double m_scaleMs = 3600000.0;   // 1 час по умолчанию
    qint64 m_t0 = 0;
    double m_lastDrawValue = 0;
    QVector<int> m_cacheCols;
    QVector<QVector<double>> m_cacheData;
    int m_cacheRows = -1;
    int m_cacheRev = -1;
    int m_docRev = 0;
    QMetaObject::Connection m_cacheConn;
};
