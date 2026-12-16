#include <QRegularExpressionValidator>
#include <QHeaderView>
#include <QTableWidget>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QDoubleValidator>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QInputDialog>
#include <QCoreApplication>
#include <QSettings>
#include <iostream>
#include "logview.h"
#include "pxdocument.h"
#include <QPainter>
#include <QMenu>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <algorithm>
#include <QRandomGenerator>
#include <QKeyEvent>
#include <QLabel>
#include <limits>
#include <cmath>
#include "undomanager.h"
#include <QFileInfo>
#include <QRegularExpression>
#include <QDialog>
#include "curvedialog.h"

static const QColor kPalette[] = {
    QColor(0x00,0x00,0xff), QColor(0x00,0xa0,0x00), QColor(0xff,0x00,0xff),
    QColor(0xff,0x80,0x00), QColor(0x00,0xa0,0xa0), QColor(0xa0,0x00,0xa0),
    QColor(0x80,0x40,0x00), QColor(0xff,0x00,0x00)
};
static const int kPaletteN = int(sizeof(kPalette)/sizeof(kPalette[0]));

static QString fmtLabelValue(double v, bool log) {
    if (!log) return QString::number(v, 'f', 2);
    const int dec = 5;
    QString s = QString::number(v, 'f', dec);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s;
}

static QString fmtScale(double v) {
    QString s = QString::number(v, 'f', 5);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s;
}

LogView::LogView(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    // Загружаем настройки инструментов из QSettings
    QSettings settings(QCoreApplication::applicationDirPath() + QStringLiteral("/NGCorector.ini"), QSettings::IniFormat);
    m_noisePercent = settings.value("noisePercent", 5.0).toDouble();
    m_gasStepSec = settings.value("gasStepSec", 60).toInt();
    std::cerr << "[DEBUG QSettings] Loaded noise: " << m_noisePercent << ", gas: " << m_gasStepSec << std::endl;
    m_vbar = new QScrollBar(Qt::Vertical, this);
    connect(m_vbar, &QScrollBar::valueChanged, this, [this](int v){
        if (m_timeValid) m_t0 = v;
        update();
    });
    m_drawTip = new QLabel(this);
    m_drawTip->setStyleSheet(QStringLiteral(
        "background:rgba(20,24,32,235); color:#f2f5fa; border:1px solid #4a90d9;"
        "border-radius:4px; padding:4px 7px; font-size:11px;"));
    m_drawTip->setAttribute(Qt::WA_ShowWithoutActivating);
    m_drawTip->hide();
}

void LogView::setDocument(PxDocument *doc) {
    disconnect(m_cacheConn);
    m_cacheRows = -1;
    m_cacheConn = connect(doc, &PxDocument::cellChanged, this, [this](int row, int col){ updateCacheCell(row, col); });
    if (m_docConn) QObject::disconnect(m_docConn);
    m_doc = doc;
    if (doc)
        m_docConn = connect(doc, &PxDocument::cellChanged,
                            this, [this](int, int){ update(); });
    m_timeCol = -1;
    if (doc)
        for (int i = 0; i < doc->fieldCount(); ++i)
            if (!doc->field(i).name.compare("Time", Qt::CaseInsensitive)) { m_timeCol = i; break; }
    rebuildTimes();
    syncScroll();
    if (!m_timeValid)
        emit message(QStringLiteral("Колонка Time не найдена или пуста — графики в режиме строк"));
    update();
}

void LogView::setConfigPath(const QString &path) {
    m_cfgPath = path;
    // уже загруженный набор сохраняем между открытиями файлов;
    // default.ngc читается, а если его и конфига нет — строим дефолт
    if (!m_cfg.load(path) && m_cfg.tracks.isEmpty()) buildDefaultConfig();
    update();
}

void LogView::saveConfig() { if (!m_cfgPath.isEmpty()) m_cfg.save(m_cfgPath); }

void LogView::buildDefaultConfig() {
    m_cfg.tracks.clear();
    if (!m_doc) return;
    QList<int> numeric;
    for (int i = 0; i < m_doc->fieldCount(); ++i) {
        const int t = m_doc->field(i).type;
        if (t == pxfNumber || t == pxfCurrency) numeric.append(i);
    }
    int colorIdx = 0;
    for (int base = 0; base < numeric.size() && m_cfg.tracks.size() < 4; base += 4) {
        TrackConfig tr;
        for (int k = base; k < numeric.size() && k < base + 4; ++k) {
            CurveConfig cc;
            cc.column = numeric[k];
            cc.color = kPalette[colorIdx % kPaletteN];
            cc.width = 1.0;
            double mn = 0, mx = 1;
            if (m_doc->columnStats(cc.column, &mn, &mx, 10)) {
                if (mn == mx) { mn -= 1; mx += 1; }
                cc.min = mn; cc.max = mx;
            }
            tr.curves.append(cc);
            ++colorIdx;
        }
        if (tr.logScale && !tr.curves.isEmpty()) {
            double mn = tr.curves[0].min, mx = tr.curves[0].max;
            for (const CurveConfig &c : tr.curves) { mn = qMin(mn, c.min); mx = qMax(mx, c.max); }
            for (CurveConfig &c : tr.curves) { c.min = mn; c.max = mx; }
        }
        m_cfg.tracks.append(tr);
    }
    saveConfig();
}

int LogView::headerHeight() const {
    int maxCurves = 1;
    for (const TrackConfig &t : m_cfg.tracks) maxCurves = qMax(maxCurves, t.curves.size());
    return 20 + maxCurves * 18;
}

int LogView::trackAt(const QPoint &pos) const {
    const int nT = m_cfg.tracks.size();
    if (nT == 0) return -1;
    const int gutter = 70;
    const int tw = (width() - gutter) / nT;
    if (pos.x() < gutter) return -1;
    const int i = (pos.x() - gutter) / tw;
    return (i >= 0 && i < nT) ? i : -1;
}

QString LogView::curveName(int column) const {
    if (!m_doc || column < 0 || column >= m_doc->fieldCount()) return "?";
    const QString raw = m_doc->field(column).name;
    QString prefix; int gid = 0;
    static const QRegularExpression re(QStringLiteral("^([A-Za-z]*)(\\d+)$"));
    auto m = re.match(raw);
    if (m.hasMatch() && m_sensors && m_sensors->isLoaded()) {
        gid = m.captured(2).toInt();
        if (m_sensors->contains(gid)) {
            const auto inf = m_sensors->info(gid);
            if (!inf.fullName.isEmpty()) return inf.fullName;
        }
    }
    return raw;
}

QString LogView::timeLabel(int row) const {
    if (!m_doc || m_timeCol < 0) return QString::number(row);
    const qint64 ms = qRound64(m_doc->value(row, m_timeCol).toDouble());
    const qint64 s = ms / 1000;
    return QString("%1:%2:%3").arg(s/3600, 2, 10, QChar('0'))
                              .arg((s/60)%60, 2, 10, QChar('0'))
                              .arg(s%60, 2, 10, QChar('0'));
}

void LogView::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    m_vbar->setGeometry(width()-16, 0, 16, height());
    syncScroll();
}

void LogView::showEvent(QShowEvent *e) { QWidget::showEvent(e); update(); }

void LogView::wheelEvent(QWheelEvent *e) {
    if (!m_doc) return;
    const int dy = e->angleDelta().y();
    if (e->modifiers() & Qt::ControlModifier) {
        if (m_timeValid) {
            const QList<double> presets = {1,3,5,15,30,60,120,240,360};
            int i = presets.indexOf(timeScaleMinutes());
            if (i < 0) i = 5;
            i = qBound(0, i + (dy > 0 ? -1 : 1), presets.size()-1);
            setTimeScaleMinutes(presets[i]);
        } else {
            const int rows = m_doc->recordCount();
            m_rowsVisible = qBound(100, int(m_rowsVisible * (dy > 0 ? 0.8 : 1.25)), qMax(100, rows));
            syncScroll();
        }
    } else if (m_timeValid) {
        m_vbar->setValue(m_vbar->value() - int(dy / 120.0 * m_scaleMs / 8.0));
    } else {
        m_vbar->setValue(m_vbar->value() - dy / 4);
    }
    update();
}

void LogView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    if (!m_doc || !m_doc->isOpen()) {
        p.drawText(rect(), Qt::AlignCenter, "Откройте файл .db");
        return;
    }
    const int rows = m_doc->recordCount();
    const int nT = m_cfg.tracks.size();
    const int gutter = 70;
    if (nT == 0) {
        p.drawText(rect(), Qt::AlignCenter, "Нет треков — правая кнопка мыши, чтобы добавить");
        return;
    }
    const int hh = headerHeight();
    const int tw = (width() - gutter - 16) / nT;
    int first = 0, nRows = 1;
    viewRange(&first, &nRows);
    const int last = first + nRows;

    // собираем данные используемых колонок одним проходом
    QList<int> used;
    for (const TrackConfig &t : m_cfg.tracks)
        for (const CurveConfig &c : t.curves)
            if (c.column >= 0 && !used.contains(c.column)) used.append(c.column);
    QVector<QVector<double>> data(used.size());
    for (int i = 0; i < used.size(); ++i) data[i].resize(nRows);
    if (m_drawing) {
        // пока рисуем карандашом — читаем живые значения (кэш может отставать из-за тихих правок)
        for (int r = first; r < last; ++r)
            for (int i = 0; i < used.size(); ++i)
                data[i][r-first] = m_doc->value(r, used[i]).toDouble();
    } else {
        ensureCache();
        for (int i = 0; i < used.size(); ++i) {
            const QVector<double> &full = m_cacheData[i];
            for (int r = 0; r < nRows; ++r) data[i][r] = full[first + r];
        }
    }

    // сетка и метки времени
    p.setPen(QPen(QColor(200,200,200), 1, Qt::DotLine));
    if (m_timeValid && m_scaleMs > 0) {
        const qint64 tick = niceTick(qint64(m_scaleMs));
        for (qint64 t = (m_t0 / tick) * tick; t <= m_t0 + qint64(m_scaleMs); t += tick) {
            if (t < m_t0) continue;
            const qreal y = hh + qreal(t - m_t0) / m_scaleMs * (height()-hh);
            p.drawLine(QPointF(gutter, y), QPointF(width()-16, y));
            p.setPen(Qt::black);
            p.drawText(QRect(0, int(y)-9, gutter-4, 18), Qt::AlignRight|Qt::AlignVCenter, timeLabelMs(t));
            p.setPen(QPen(QColor(200,200,200), 1, Qt::DotLine));
        }
    } else {
        const int step = qMax(1, m_rowsVisible / 6);
        for (int r = first - (first % step); r < last; r += step) {
            const qreal y = hh + qreal(r - first) * (height()-hh) / nRows;
            p.drawLine(QPointF(gutter, y), QPointF(width()-16, y));
            p.setPen(Qt::black);
            p.drawText(QRect(0, int(y)-9, gutter-4, 18), Qt::AlignRight|Qt::AlignVCenter, timeLabel(r));
            p.setPen(QPen(QColor(200,200,200), 1, Qt::DotLine));
        }
    }

    for (int ti = 0; ti < nT; ++ti) {
        const QRect tr(gutter + ti*tw, hh, tw, height()-hh);
        const QRect hr(gutter + ti*tw, 0, tw, hh);

        // шапка
        p.fillRect(hr, QColor(246,246,246));
        const QRect cb = logCheckRect(ti);
        p.setPen(QPen(QColor(90,90,90), 1));
        p.setBrush(Qt::white);
        p.drawRect(cb);
        if (m_cfg.tracks[ti].logScale) {
            p.setPen(QPen(QColor(30,120,60), 2));
            p.drawLine(cb.left()+2, cb.center().y(), cb.center().x(), cb.bottom()-2);
            p.drawLine(cb.center().x(), cb.bottom()-2, cb.right()-2, cb.top()+2);
        }
        p.setPen(Qt::black);
        const QString title = m_cfg.tracks[ti].title.isEmpty()
                                  ? QString("Колонка %1").arg(ti+1) : m_cfg.tracks[ti].title;
        p.drawText(QRect(cb.right()+4, hr.top(), hr.right()-cb.right()-6, 20),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   title + (m_cfg.tracks[ti].logScale ? QStringLiteral("  (log)") : QString()));
        int y = 20;
        for (const CurveConfig &c : m_cfg.tracks[ti].curves) {
            QRect cr(hr.left(), y, hr.width(), 18);
            p.setPen(c.color);
            p.drawText(cr.adjusted(4,0,0,0), Qt::AlignVCenter|Qt::AlignLeft,  fmtScale(c.min));
            p.drawText(cr, Qt::AlignVCenter|Qt::AlignCenter, curveName(c.column));
            p.drawText(cr.adjusted(0,0,-4,0), Qt::AlignVCenter|Qt::AlignRight, fmtScale(c.max));
            y += 18;
        }

        // вертикальные пунктирные направляющие по числу кривых
        p.setPen(QPen(QColor(210,210,210), 1, Qt::DashLine));
        const int nC = qMax(1, m_cfg.tracks[ti].curves.size());
        for (int k = 1; k < nC; ++k) {
            const qreal x = tr.left() + qreal(k)*tr.width()/nC;
            p.drawLine(QPointF(x, tr.top()), QPointF(x, tr.bottom()));
        }

        // кривые
        for (int ci = 0; ci < m_cfg.tracks[ti].curves.size(); ++ci) {
            const CurveConfig &c = m_cfg.tracks[ti].curves[ci];
            const int di = used.indexOf(c.column);
            if (di < 0) continue;
            QPolygonF poly;
            const int H = qMax(1, tr.height() - 1);
            auto adjVal = [&](int r) {
                double vv = data[di][r];
                if (m_valDragging && ti == m_shiftTrack && c.column == m_valCol) {
                    const int rr = first + r;
                    if (rr >= m_valRow0 && rr <= m_valRow1) vv += m_valDelta;
                }
                return vv;
            };
            for (int r = 0; r < nRows; ++r) {
                const double fx = valToFrac(ti, c, adjVal(r));
                poly << QPointF(tr.left() + 4 + fx*(tr.width()-8), tr.top() + rowFrac(first + r)*(tr.height()-1));
            }
            qreal w = c.width;
            const bool sel = (ti == m_selTrack && ci == m_selCurve);
            const bool hov = (!m_drawing && ti == m_hoverTrack && ci == m_hoverCurve);
            if (sel) w += 1.2; else if (hov) w += 0.6;
            p.setPen(QPen(c.color, w));
            p.drawPolyline(poly);
            if (sel && m_lastDrawRow >= 0) {
                const int rr = m_lastDrawRow - first;
                if (rr >= 0 && rr < nRows) {
                    const double fx2 = valToFrac(ti, c, data[di][rr]);
                    p.setBrush(c.color);
                    p.drawEllipse(QPointF(tr.left()+4+fx2*(tr.width()-8),
                                          tr.top()+rowFrac(first+rr)*(tr.height()-1)), 3, 3);
                    p.setBrush(Qt::NoBrush);
                }
            }
        }

        if (m_gasDragging && ti == m_selTrack && m_selCurve >= 0 &&
            m_selCurve < m_cfg.tracks[ti].curves.size() && !m_gasVals.isEmpty()) {
            const CurveConfig &gc = m_cfg.tracks[ti].curves[m_selCurve];
            p.setPen(QPen(gc.color, 1));
            QPolygonF poly;
            for (int rr = qMax(first, m_gasMinRow); rr <= qMin(last - 1, m_gasMaxRow); ++rr)
                poly << QPointF(tr.left() + 4 + valToFrac(ti, gc, m_gasVals[rr - m_gasMinRow]) * (tr.width() - 8),
                                tr.top() + rowFrac(rr) * (tr.height() - 1));
            p.drawPolyline(poly);
        }
        if (ti == m_shiftTrack && m_shiftRow0 >= 0) {
            const int ra = qMin(m_shiftRow0, m_shiftRow1);
            const int rb = qMax(m_shiftRow0, m_shiftRow1);
            auto yOfSel = [&](int row) { return tr.top() + rowFrac(row) * (tr.height() - 1); };
            p.fillRect(QRectF(tr.left()+1, yOfSel(ra), tr.width()-2,
                              qMax(1.0, yOfSel(rb) - yOfSel(ra))), QColor(70, 120, 200, 55));
            p.setPen(QPen(QColor(40, 90, 180), 1, Qt::DashLine));
            p.drawLine(QPointF(tr.left()+1, yOfSel(ra)), QPointF(tr.right()-1, yOfSel(ra)));
            p.drawLine(QPointF(tr.left()+1, yOfSel(rb)), QPointF(tr.right()-1, yOfSel(rb)));
        }
        if (m_lineArmed && ti == m_selTrack && m_selCurve >= 0 &&
            m_selCurve < m_cfg.tracks[ti].curves.size()) {
            const CurveConfig &lc = m_cfg.tracks[ti].curves[m_selCurve];
            const double span = (lc.max > lc.min) ? (lc.max - lc.min) : 1.0;
            auto xOf = [&](double v) { return tr.left() + 4 + valToFrac(ti, lc, v) * (tr.width() - 8); };
            auto yOf = [&](int row)  { return tr.top() + rowFrac(row) * (tr.height() - 1); };
            if (m_noiseTool) {
                // метка на линии графика, следующая за курсором (без выделения области)
                auto markAt = [&](int row, double radius, bool filled) {
                    const double v = m_doc->value(row, lc.column).toDouble();
                    const QPointF pt(xOf(v), yOf(row));
                    p.setPen(QPen(lc.color, 1.5));
                    p.setBrush(filled ? QBrush(lc.color) : QBrush(Qt::white));
                    p.drawEllipse(pt, radius, radius);
                    p.setPen(QPen(lc.color, 1, Qt::DashLine));
                    p.drawLine(QPointF(pt.x()-9, pt.y()), QPointF(pt.x()+9, pt.y()));
                    p.drawLine(QPointF(pt.x(), pt.y()-9), QPointF(pt.x(), pt.y()+9));
                };
                markAt(m_lineStartRow, 3.0, false);
                markAt(m_lineCurRow, 5.0, true);
            } else {
                p.setPen(QPen(lc.color, 1.5, Qt::DashLine));
                p.drawLine(QPointF(xOf(m_lineStartVal), yOf(m_lineStartRow)),
                           QPointF(xOf(m_lineCurVal),   yOf(m_lineCurRow)));
                p.setBrush(lc.color);
                p.drawEllipse(QPointF(xOf(m_lineStartVal), yOf(m_lineStartRow)), 4, 4);
                p.drawEllipse(QPointF(xOf(m_lineCurVal),   yOf(m_lineCurRow)),   4, 4);
                p.setBrush(Qt::NoBrush);
            }
        }
        // цифровые метки этого трека
        for (int li = 0; li < m_cfg.labels.size(); ++li) {
            const LabelConfig &lb = m_cfg.labels[li];
            int ltr = -1; CurveConfig lc;
            if (!curveForColumn(lb.column, &ltr, &lc) || ltr != ti) continue;
            if (lb.row < first || lb.row >= first + nRows) continue;
            const QPointF ap = anchorPoint(lb, tr, first, nRows);
            const QRectF br = labelRect(li);
            p.setPen(QPen(lc.color, 1));
            p.drawLine(QPointF(br.center().x(), br.center().y()), ap);
            p.setBrush(lc.color);
            p.drawEllipse(ap, 2.5, 2.5);
            p.setBrush(QColor(255, 255, 255, 235));
            p.setPen(QPen(lc.color, (li == m_dragLabel) ? 2 : 1));
            p.drawRoundedRect(br, 3, 3);
            p.setPen(QColor(25, 30, 40));
            p.drawText(br, Qt::AlignCenter,
                       fmtLabelValue(m_doc->value(lb.row, lb.column).toDouble(),
                                     m_cfg.tracks[ltr].logScale));
        }
        p.setBrush(Qt::NoBrush);          // рамки рисуем без заливки
        p.setBrush(Qt::NoBrush);          // рамки рисуем без заливки
        p.setBrush(Qt::NoBrush);          // рамки рисуем без заливки
        p.setPen(QPen(Qt::black, 2));
        p.drawRect(tr.adjusted(0,0,-1,-1));
        p.drawRect(hr.adjusted(0,0,-1,-1));
    }
}

void LogView::contextMenuEvent(QContextMenuEvent *e) {
    if (!m_doc || !m_doc->isOpen()) return;
    const int ti = trackAt(e->pos());
    
    // === РЕЖИМ 1: Выделение активно — только меню работы с выделением ===
    if (m_shiftRow0 >= 0 && ti >= 0 && ti == m_shiftTrack) {
        QMenu menu(this);
        const int ra = qMin(m_shiftRow0, m_shiftRow1);
        const int rb = qMax(m_shiftRow0, m_shiftRow1);
        menu.addAction(QStringLiteral("Выделено: строки %1–%2 (%3 строк)")
            .arg(ra).arg(rb).arg(rb - ra + 1))->setEnabled(false);
        menu.addSeparator();
        QAction *exactVals = menu.addAction(QStringLiteral("Редактировать групповые значения параметров"));
        QAction *showStats = menu.addAction(QStringLiteral("Рассчитать значения для параметров"));
        menu.addSeparator();
        QAction *clearSel = menu.addAction(QStringLiteral("Снять выделение"));
        QAction *chosen = menu.exec(e->globalPos());
        if (!chosen) return;
        if (chosen == exactVals) applyExactValuesDialog(ti);
        else if (chosen == showStats) showSelectionStatsDialog(ti);
        else if (chosen == clearSel) {
            m_shiftTrack = -1;
            m_shiftRow0 = m_shiftRow1 = -1;
        }
        update();
        return;
    }
    
    // === РЕЖИМ 2: Нет выделения — меню настройки колонок ===
    QMenu menu(this);
    QAction *addTrack = menu.addAction("Добавить колонку");
    QAction *delTrack = (ti >= 0) ? menu.addAction("Удалить колонку") : nullptr;
    menu.addSeparator();
    QAction *addCurve = (ti >= 0) ? menu.addAction("Добавить параметр в колонку…") : nullptr;
    QList<QAction*> cfgActs, delActs;
    if (ti >= 0) {
        const auto &curves = m_cfg.tracks[ti].curves;
        for (int i = 0; i < curves.size(); ++i) {
            cfgActs << menu.addAction(QString("Настроить параметр: %1…").arg(curveName(curves[i].column)));
            delActs << menu.addAction(QString("Удалить параметр: %1").arg(curveName(curves[i].column)));
        }
    }

    QAction *chosen = menu.exec(e->globalPos());
    if (!chosen) return;

    if (chosen == addTrack) { m_cfg.tracks.append(TrackConfig()); }
    else if (chosen == delTrack) { m_cfg.tracks.removeAt(ti); }
    else if (chosen == addCurve) {
        CurveConfig def; def.color = kPalette[m_cfg.tracks[ti].curves.size() % kPaletteN];
        if (m_cfg.tracks[ti].logScale && !m_cfg.tracks[ti].curves.isEmpty()) {
            def.min = m_cfg.tracks[ti].curves[0].min;
            def.max = m_cfg.tracks[ti].curves[0].max;
        }
        CurveDialog dlg(m_doc, def, m_sensors, this);
        if (dlg.exec() == QDialog::Accepted) {
            CurveConfig nc = dlg.config();
            if (m_cfg.tracks[ti].logScale) {
                if (!m_cfg.tracks[ti].curves.isEmpty()) {
                    nc.min = m_cfg.tracks[ti].curves[0].min;
                    nc.max = m_cfg.tracks[ti].curves[0].max;
                }
                nc.min = qMax(1e-5, nc.min);
                nc.max = qMax(nc.min * 10.0, nc.max);
            }
            m_cfg.tracks[ti].curves.append(nc);
            if (m_cfg.tracks[ti].logScale) applyTrackRange(ti, nc.min, nc.max);
        }
    } else {
        for (int i = 0; i < cfgActs.size(); ++i) {
            if (chosen == cfgActs[i]) {
                CurveDialog dlg(m_doc, m_cfg.tracks[ti].curves[i], m_sensors, this);
                if (dlg.exec() == QDialog::Accepted) {
                    CurveConfig nc = dlg.config();
                    if (m_cfg.tracks[ti].logScale) {
                        nc.min = qMax(1e-5, nc.min);
                        nc.max = qMax(nc.min * 10.0, nc.max);
                    }
                    m_cfg.tracks[ti].curves[i] = nc;
                    if (m_cfg.tracks[ti].logScale)
                        applyTrackRange(ti, nc.min, nc.max);   // единый масштаб только у log-колонки
                }
                break;
            }
            if (chosen == delActs[i]) { m_cfg.tracks[ti].curves.removeAt(i); break; }
        }
    }

    saveConfig();
    update();
}



void LogView::showSelectionStatsDialog(int ti) {
    if (!m_doc || ti < 0 || ti >= m_cfg.tracks.size()) return;
    if (m_shiftRow0 < 0) return;
    
    const int ra = qMin(m_shiftRow0, m_shiftRow1);
    const int rb = qMax(m_shiftRow0, m_shiftRow1);
    const auto &curves = m_cfg.tracks[ti].curves;
    
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Статистика по участку %1–%2").arg(ra).arg(rb));
    QVBoxLayout *lay = new QVBoxLayout(&dlg);
    
    QTableWidget *table = new QTableWidget;
    table->setColumnCount(5);
    table->setHorizontalHeaderLabels({"Параметр", "Min", "Max", "Среднее", "Отсчётов"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    
    int row = 0;
    for (const CurveConfig &c : curves) {
        if (c.column < 0) continue;
        const int ft = m_doc->field(c.column).type;
        if (!(ft == pxfNumber || ft == pxfCurrency || ft == pxfShort || ft == pxfLong)) continue;
        
        double mn = 1e300, mx = -1e300, sum = 0;
        int n = 0;
        for (int r = ra; r <= rb; ++r) {
            const QVariant v = m_doc->value(r, c.column);
            if (v.isNull() || !v.isValid()) continue;
            const double d = v.toDouble();
            if (mn > d) mn = d;
            if (mx < d) mx = d;
            sum += d;
            ++n;
        }
        const double avg = n ? sum / n : 0.0;
        
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(curveName(c.column)));
        table->setItem(row, 1, new QTableWidgetItem(QString::number(n ? mn : 0, 'g', 10)));
        table->setItem(row, 2, new QTableWidgetItem(QString::number(n ? mx : 0, 'g', 10)));
        table->setItem(row, 3, new QTableWidgetItem(QString::number(n ? avg : 0, 'g', 10)));
        table->setItem(row, 4, new QTableWidgetItem(QString::number(n)));
        ++row;
    }
    
    lay->addWidget(table);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    
    dlg.resize(550, 300);
    dlg.exec();
}

void LogView::applyExactValuesDialog(int ti) {
    if (!m_doc || ti < 0 || ti >= m_cfg.tracks.size()) return;
    if (m_shiftRow0 < 0) return;
    
    const int ra = qMin(m_shiftRow0, m_shiftRow1);
    const int rb = qMax(m_shiftRow0, m_shiftRow1);
    const auto &curves = m_cfg.tracks[ti].curves;
    
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Точные значения для участка %1–%2").arg(ra).arg(rb));
    QVBoxLayout *lay = new QVBoxLayout(&dlg);
    
    QMap<int, QLineEdit*> inputs;
    for (int ci = 0; ci < curves.size(); ++ci) {
        const CurveConfig &c = curves[ci];
        if (c.column < 0) continue;
        const int ft = m_doc->field(c.column).type;
        if (!(ft == pxfNumber || ft == pxfCurrency || ft == pxfShort || ft == pxfLong)) continue;
        
        QHBoxLayout *row = new QHBoxLayout;
        row->addWidget(new QLabel(curveName(c.column) + ":"));
        QLineEdit *ed = new QLineEdit;
        ed->setPlaceholderText(QStringLiteral("(пусто = не менять; разделитель — точка)"));
        // Paradox-7: десятичный разделитель — только точка
        ed->setValidator(new QRegularExpressionValidator(
            QRegularExpression(QStringLiteral("^-?[0-9]*\\.?[0-9]*$")), ed));
        row->addWidget(ed);
        lay->addLayout(row);
        inputs.insert(c.column, ed);
    }
    
    if (inputs.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Нет параметров"),
            QStringLiteral("В выбранной колонке нет числовых параметров для редактирования."));
        return;
    }
    
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    
    if (dlg.exec() != QDialog::Accepted) return;
    
    if (m_undo) m_undo->beginGroup();
    for (auto it = inputs.begin(); it != inputs.end(); ++it) {
        const int col = it.key();
        const QString txt = it.value()->text().trimmed();
        if (txt.isEmpty()) continue;
        const double newVal = txt.toDouble();
        for (int r = ra; r <= rb; ++r) {
            if (m_undo) m_undo->pushChange(r, col, m_doc->value(r, col), newVal);
            m_doc->setValue(r, col, newVal, false);
        }
    }
    if (m_undo) m_undo->endGroup();
    update();
}

void LogView::setPencilEnabled(bool on) {
    if (on) { m_lineTool = false; m_noiseTool = false; m_labelTool = false; m_gasTool = false; m_lineArmed = false; }
    m_pencil = on;
    if (!on) m_drawTip->hide();
    if (!on) {
        m_drawing = false;
        m_selTrack = m_selCurve = -1;
        m_hoverTrack = m_hoverCurve = -1;
        m_lastDrawRow = -1;
        m_lastDrawValue = 0;
    }
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

QRect LogView::plotRect(int ti) const {
    const int nT = qMax(1, m_cfg.tracks.size());
    const int gutter = 70;
    const int tw = (width() - gutter - 16) / nT;
    const int hh = headerHeight();
    return QRect(gutter + ti*tw, hh, tw, height()-hh);
}

qreal LogView::rowFrac(int row) const {
    if (m_timeValid && m_scaleMs > 0 && row >= 0 && row < m_times.size())
        return qreal(m_times[row] - m_t0) / m_scaleMs;
    int f = 0, n = 1; viewRange(&f, &n);
    return qreal(row - f) / qMax(1, n - 1);
}

int LogView::rowAt(int y) const {
    if (!m_doc) return 0;
    const int hh = headerHeight();
    const double frac = double(y - hh) / qMax(1, height()-hh);
    int f = 0, n = 1; viewRange(&f, &n);
    if (m_timeValid && m_scaleMs > 0) {
        const qint64 t = m_t0 + qint64(frac * m_scaleMs);
        const int idx = int(std::lower_bound(m_times.begin(), m_times.end(), t) - m_times.begin());
        return qBound(f, idx, f + n - 1);
    }
    return qBound(f, f + int(frac * n), f + n - 1);
}

double LogView::xToValue(int ti, int ci, int x) const {
    const CurveConfig &c = m_cfg.tracks[ti].curves[ci];
    const QRect tr = plotRect(ti);
    double fx = double(x - (tr.left()+4)) / qMax(1, tr.width()-8);
    return fracToVal(ti, c, fx);
}

bool LogView::hitCurve(const QPoint &pos, int *track, int *curve) const {
    if (!m_doc) return false;
    const int row = rowAt(pos.y());
    double best = 9.0;
    bool found = false;
    for (int ti = 0; ti < m_cfg.tracks.size(); ++ti) {
        const QRect tr = plotRect(ti);
        if (!tr.contains(pos)) continue;
        for (int ci = 0; ci < m_cfg.tracks[ti].curves.size(); ++ci) {
            const CurveConfig &c = m_cfg.tracks[ti].curves[ci];
            if (c.column < 0) continue;
            const int ft = m_doc->field(c.column).type;
            if (!(ft == pxfNumber || ft == pxfCurrency || ft == pxfShort || ft == pxfLong))
                continue;                       // рисуем только числовые
            const double v = m_doc->value(row, c.column).toDouble();
            const double fx = valToFrac(ti, c, v);
            const double cx = tr.left() + 4 + fx*(tr.width()-8);
            const double d = qAbs(cx - pos.x());
            if (d < best) { best = d; found = true; *track = ti; *curve = ci; }
        }
    }
    return found;
}

void LogView::drawAt(const QPoint &pos) {
    if (!m_doc || m_selTrack < 0 || m_selCurve < 0) return;
    if (m_selTrack >= m_cfg.tracks.size() ||
        m_selCurve >= m_cfg.tracks[m_selTrack].curves.size()) return;
    const CurveConfig &c = m_cfg.tracks[m_selTrack].curves[m_selCurve];
    const int row = rowAt(pos.y());
    const double val = xToValue(m_selTrack, m_selCurve, pos.x());
    if (m_undo) m_undo->pushChange(row, c.column, m_doc->value(row, c.column), val);
    if (m_lastDrawRow < 0) {
        if (!m_doc->setValue(row, c.column, val, false)) {
            std::cerr << "[DEBUG] drawAt setValue FAILED at row " << row
                      << " col " << c.column << " err: " << m_doc->lastError().toStdString() << std::endl;
        }
    } else {
        // интерполируем значения по всем строкам между прошлой и текущей точкой
        const int r0 = qMin(m_lastDrawRow, row);
        const int r1 = qMax(m_lastDrawRow, row);
        const double v0 = m_lastDrawValue;
        const int n = qMax(1, r1 - r0);
        for (int r = r0; r <= r1; ++r) {
            const double f = double(r - r0) / n;
            const QVariant v = v0 + f * (val - v0);
            if (m_undo) m_undo->pushChange(r, c.column, m_doc->value(r, c.column), v);
            if (!m_doc->setValue(r, c.column, v, false)) {
                    std::cerr << "[DEBUG] drawAt setValue FAILED at row " << r
                              << " col " << c.column << " err: " << m_doc->lastError().toStdString() << std::endl;
                }
        }
    }
    m_lastDrawRow = row;
    m_lastDrawValue = val;
    updateDrawTip(pos, row, val, c.column);
    update(); // Принудительная перерисовка после изменения данных
}

void LogView::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && m_doc) {
        for (int ti = 0; ti < m_cfg.tracks.size(); ++ti) {
            if (!logCheckRect(ti).contains(e->pos())) continue;
            TrackConfig &tr = m_cfg.tracks[ti];
            tr.logScale = !tr.logScale;
            if (tr.logScale && !tr.curves.isEmpty()) {
                const double mn = qMax(1e-5, tr.curves[0].min);
                const double mx = qMax(mn * 10.0, tr.curves[0].max);
                applyTrackRange(ti, mn, mx);
            }
            saveConfig();
            update();
            e->accept();
            return;
        }
    }
    if (e->button() == Qt::LeftButton && m_doc && !(e->modifiers() & Qt::ShiftModifier)
        && (m_labelTool || (!m_pencil && !m_lineTool && !m_noiseTool))) {
        const int li = labelAt(e->pos());
        if (li >= 0) { m_dragLabel = li; update(); e->accept(); return; }
        if (m_labelTool) {
            int ti = -1, ci = -1;
            if (hitCurve(e->pos(), &ti, &ci)) { addLabelAt(ti, ci, e->pos()); e->accept(); return; }
        }
    }
    if ((e->modifiers() & Qt::ShiftModifier) && e->button() == Qt::LeftButton && m_doc) {
        const int ti = trackAt(e->pos());
        if (ti >= 0) {
            m_shiftTrack = ti;
            m_shiftRow0 = m_shiftRow1 = rowAt(e->pos().y());
            m_shiftDragging = true;
            update();
            e->accept();
            return;
        }
    }
    if (!m_pencil && !m_lineTool && !m_noiseTool && m_shiftTrack >= 0 && m_shiftRow0 >= 0
        && e->button() == Qt::LeftButton && m_doc) {
        int ti = -1, ci = -1;
        if (hitCurve(e->pos(), &ti, &ci) && ti == m_shiftTrack) {
            const CurveConfig &c = m_cfg.tracks[ti].curves[ci];
            const int ft = m_doc->field(c.column).type;
            if (ft == pxfNumber || ft == pxfCurrency || ft == pxfShort || ft == pxfLong) {
                m_valDragging = true;
                m_valCol = c.column;
                m_valPressX = e->pos().x();
                m_valDelta = 0;
                m_valRow0 = qMin(m_shiftRow0, m_shiftRow1);
                m_valRow1 = qMax(m_shiftRow0, m_shiftRow1);
                m_valOrig.resize(m_valRow1 - m_valRow0 + 1);
                for (int r = m_valRow0; r <= m_valRow1; ++r)
                    m_valOrig[r - m_valRow0] = m_doc->value(r, c.column).toDouble();
                if (m_undo) m_undo->beginGroup();
                update();
                e->accept();
                return;
            }
        }
    }
    if (m_gasTool && e->button() == Qt::LeftButton && m_doc) {
        int ti = -1, ci = -1;
        if (hitCurve(e->pos(), &ti, &ci)) {
            m_selTrack = ti; m_selCurve = ci;
            m_gasDragging = true;
            const int r = rowAt(e->pos().y());
            m_gasStartRow = m_gasCurRow = m_gasMinRow = m_gasMaxRow = r;
            m_gasVals.resize(1);
            m_gasVals[0] = xToValue(ti, ci, e->pos().x());
            update();
            e->accept();
            return;
        }
    }
    if (m_noiseTool && e->button() == Qt::LeftButton && m_doc) {
        int ti = -1, ci = -1;
        if (hitCurve(e->pos(), &ti, &ci)) {
            m_selTrack = ti; m_selCurve = ci;
            m_lineArmed = true;
            m_lineStartRow = rowAt(e->pos().y());
            m_lineCurRow = m_lineStartRow;
            update();
            e->accept();
            return;
        }
    }
    if (m_lineTool && e->button() == Qt::LeftButton && m_doc) {
        int ti = -1, ci = -1;
        if (hitCurve(e->pos(), &ti, &ci)) {
            m_selTrack = ti; m_selCurve = ci;
            m_lineArmed = true;
            m_lineStartRow = rowAt(e->pos().y());
            m_lineStartVal = m_doc->value(m_lineStartRow,
                                 m_cfg.tracks[ti].curves[ci].column).toDouble();
            m_lineCurRow = m_lineStartRow;
            m_lineCurVal = m_lineStartVal;
            update();
            e->accept();
            return;
        }
    }
    if (m_pencil && e->button() == Qt::LeftButton && m_doc) {
        int ti = -1, ci = -1;
        if (hitCurve(e->pos(), &ti, &ci)) {
            m_drawing = true;
            m_selTrack = ti; m_selCurve = ci;
            m_lastDrawRow = -1; m_lastDrawValue = 0;
            if (m_undo) m_undo->beginGroup();
            drawAt(e->pos());
            update();
            e->accept();
            return;
        }
    }
    QWidget::mousePressEvent(e);
}

void LogView::mouseMoveEvent(QMouseEvent *e) {
    if (m_gasDragging) {
        const int r = rowAt(e->pos().y());
        const double v = xToValue(m_selTrack, m_selCurve, e->pos().x());
        if (r != m_gasCurRow) {
            const int a = qMin(m_gasCurRow, r), b = qMax(m_gasCurRow, r);
            if (a < m_gasMinRow) { m_gasVals.insert(0, m_gasMinRow - a, 0.0); m_gasMinRow = a; }
            if (b > m_gasMaxRow) { m_gasVals.resize(b - m_gasMinRow + 1); m_gasMaxRow = b; }
            const double v0 = m_gasVals[m_gasCurRow - m_gasMinRow];
            const double dn = double(r - m_gasCurRow);
            for (int rr = a; rr <= b; ++rr)
                m_gasVals[rr - m_gasMinRow] = v0 + (v - v0) * (double(rr - m_gasCurRow) / dn);
            m_gasCurRow = r;
        }
        update();
        e->accept();
        return;
    }
    if (m_dragLabel >= 0) {
        LabelConfig &lb = m_cfg.labels[m_dragLabel];
        int ltr = -1; CurveConfig lc;
        if (curveForColumn(lb.column, &ltr, &lc)) {
            const QRect tr = plotRect(ltr);
            int f = 0, nr = 1; viewRange(&f, &nr);
            lb.row = rowAt(e->pos().y());
            const QPointF ap = anchorPoint(lb, tr, f, nr);
            lb.dx = e->pos().x() - ap.x();
            lb.dy = e->pos().y() - ap.y();
            resolveOverlap(m_dragLabel);
        }
        update();
        e->accept();
        return;
    }
    if (m_shiftDragging) {
        m_shiftRow1 = rowAt(e->pos().y());
        update();
        e->accept();
        return;
    }
    if (m_valDragging) {
        m_valDelta = (e->pos().x() - m_valPressX) * valueShiftPerPx();
        update();
        e->accept();
        return;
    }
    if (m_drawing) { drawAt(e->pos()); update(); e->accept(); return; }
    if (m_lineArmed) {
        m_lineCurRow = rowAt(e->pos().y());
        m_lineCurVal = m_doc->value(m_lineCurRow,
                             m_cfg.tracks[m_selTrack].curves[m_selCurve].column).toDouble();
        update();
        e->accept();
        return;
    }
    if (m_pencil || m_lineTool) {
        int ti = -1, ci = -1;
        const bool h = hitCurve(e->pos(), &ti, &ci);
        const int nt = h ? ti : -1, nc = h ? ci : -1;
        if (nt != m_hoverTrack || nc != m_hoverCurve) {
            m_hoverTrack = nt; m_hoverCurve = nc;
            update();
        }
    }
    QWidget::mouseMoveEvent(e);
}

void LogView::mouseReleaseEvent(QMouseEvent *e) {
    if (m_gasDragging && e->button() == Qt::LeftButton) {
        applyGasSteps();
        m_gasDragging = false;
        update();
        e->accept();
        return;
    }
    if (m_dragLabel >= 0 && e->button() == Qt::LeftButton) {
        m_dragLabel = -1;
        saveConfig();
        update();
        e->accept();
        return;
    }
    if (m_valDragging && e->button() == Qt::LeftButton) {
        const int col = m_valCol;
        const double d = m_valDelta;
        m_valDragging = false;
        if (qAbs(d) > 1e-12) {
            for (int r = m_valRow0; r <= m_valRow1; ++r) {
                const QVariant nv = m_valOrig[r - m_valRow0] + d;
                if (m_undo) m_undo->pushChange(r, col, m_valOrig[r - m_valRow0], nv);
                m_doc->setValue(r, col, nv, false);
            }
            if (m_undo) m_undo->endGroup();
        } else if (m_undo) {
            m_undo->endGroup();      // пустая группа удалится сама (empty group will be removed by itself)
        }
        update();
        e->accept();
        return;
    }
    if (m_shiftDragging && e->button() == Qt::LeftButton) {
        m_shiftDragging = false;
        update();
        e->accept();
        return;
    }
    if (m_lineArmed && e->button() == Qt::LeftButton) {
        if (m_noiseTool) applyNoise(); else applyLineSegment();
        m_lineArmed = false;
        update();
        e->accept();
        return;
    }
    if (m_drawing && e->button() == Qt::LeftButton) {
        m_drawing = false;
        m_drawTip->hide();
        m_cacheRows = -1;   // после рисования перестроить кэш один раз
        if (m_undo) m_undo->endGroup();
        update();
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void LogView::setLineToolEnabled(bool on) {
    if (on) { m_pencil = false; m_noiseTool = false; m_labelTool = false; m_gasTool = false; m_drawing = false; m_lastDrawRow = -1; }
    m_lineTool = on;
    if (!on) m_lineArmed = false;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void LogView::applyLineSegment() {
    if (!m_doc || m_selTrack < 0 || m_selCurve < 0) return;
    if (m_selTrack >= m_cfg.tracks.size() ||
        m_selCurve >= m_cfg.tracks[m_selTrack].curves.size()) return;
    const CurveConfig &c = m_cfg.tracks[m_selTrack].curves[m_selCurve];
    int r0 = m_lineStartRow, r1 = m_lineCurRow;
    if (r0 > r1) std::swap(r0, r1);
    if (r1 - r0 < 2) return;                    // промежуточных строк нет — ничего не меняем
    // концы берём из данных графика и НЕ изменяем
    const double v0 = m_doc->value(r0, c.column).toDouble();
    const double v1 = m_doc->value(r1, c.column).toDouble();
    if (m_undo) m_undo->beginGroup();
    const int n = r1 - r0;
    for (int r = r0 + 1; r < r1; ++r) {
        const double f = double(r - r0) / n;
        const QVariant v = v0 + f * (v1 - v0);
        if (m_undo) m_undo->pushChange(r, c.column, m_doc->value(r, c.column), v);
        m_doc->setValue(r, c.column, v, false);
    }
    if (m_undo) m_undo->endGroup();
}

void LogView::setNoiseToolEnabled(bool on) {
    if (on) { m_pencil = false; m_lineTool = false; m_labelTool = false; m_gasTool = false; m_drawing = false; m_lastDrawRow = -1; }
    m_noiseTool = on;
    if (!on) m_lineArmed = false;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void LogView::applyNoise() {
    if (!m_doc || m_selTrack < 0 || m_selCurve < 0) return;
    if (m_selTrack >= m_cfg.tracks.size() ||
        m_selCurve >= m_cfg.tracks[m_selTrack].curves.size()) return;
    const CurveConfig &c = m_cfg.tracks[m_selTrack].curves[m_selCurve];
    int r0 = m_lineStartRow, r1 = m_lineCurRow;
    if (r0 > r1) std::swap(r0, r1);
    if (r1 - r0 < 2) return;                    // концы не трогаем
    const double range = qMax(1e-9, c.max - c.min);
    const double amp = range * m_noisePercent / 100.0;
    if (m_undo) m_undo->beginGroup();
    for (int r = r0 + 1; r < r1; ++r) {
        const double oldV = m_doc->value(r, c.column).toDouble();
        const double d = (QRandomGenerator::global()->generateDouble() * 2.0 - 1.0) * amp;
        const QVariant v = oldV + d;
        if (m_undo) m_undo->pushChange(r, c.column, oldV, v);
        m_doc->setValue(r, c.column, v, false);
    }
    if (m_undo) m_undo->endGroup();
}

void LogView::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) {
        m_shiftTrack = -1;
        m_shiftRow0 = m_shiftRow1 = -1;
        m_valDragging = false;
        update();
    }
    QWidget::keyPressEvent(e);
}

double LogView::valueShiftPerPx() const {
    if (m_shiftTrack < 0 || m_valCol < 0 || m_shiftTrack >= m_cfg.tracks.size()) return 0;
    const QRect tr = plotRect(m_shiftTrack);
    for (const CurveConfig &c : m_cfg.tracks[m_shiftTrack].curves)
        if (c.column == m_valCol) {
            const double f1 = 0.5 + 1.0 / qMax(1, tr.width() - 8);
            return fracToVal(m_shiftTrack, c, f1) - fracToVal(m_shiftTrack, c, 0.5);
        }
    return 0;
}

void LogView::setLabelToolEnabled(bool on) {
    if (on) { m_pencil = false; m_lineTool = false; m_noiseTool = false; m_gasTool = false; m_drawing = false; }
    m_labelTool = on;
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void LogView::viewRange(int *first, int *nRows) const {
    if (m_timeValid && m_scaleMs > 0 && !m_times.isEmpty()) {
        const qint64 t1 = m_t0 + qint64(m_scaleMs);
        int a = int(std::lower_bound(m_times.begin(), m_times.end(), m_t0) - m_times.begin());
        int b = int(std::upper_bound(m_times.begin(), m_times.end(), t1) - m_times.begin());
        a = qBound(0, a, m_times.size());
        b = qBound(a, b, m_times.size());
        *first = a;
        *nRows = qMax(1, b - a);
        return;
    }
    const int f = m_vbar->value();
    const int last = m_doc ? qMin(m_doc->recordCount(), f + m_rowsVisible) : f;
    *first = f;
    *nRows = qMax(1, last - f);
}

bool LogView::curveForColumn(int col, int *track, CurveConfig *out) const {
    for (int ti = 0; ti < m_cfg.tracks.size(); ++ti)
        for (const CurveConfig &c : m_cfg.tracks[ti].curves)
            if (c.column == col) { *track = ti; *out = c; return true; }
    return false;
}

QPointF LogView::anchorPoint(const LabelConfig &lb, const QRect &tr, int first, int nRows) const {
    int ti = -1; CurveConfig c;
    if (!curveForColumn(lb.column, &ti, &c)) return QPointF();
    const double v = m_doc->value(lb.row, lb.column).toDouble();
    const double fx = valToFrac(ti, c, v);
    return QPointF(tr.left() + 4 + fx * (tr.width() - 8),
                   tr.top() + rowFrac(lb.row) * (tr.height() - 1));
}

QRectF LogView::labelRect(int idx) const {
    const LabelConfig &lb = m_cfg.labels[idx];
    int ti = -1; CurveConfig c;
    if (!curveForColumn(lb.column, &ti, &c)) return QRectF();
    int f = 0, nr = 1; viewRange(&f, &nr);
    const QPointF ap = anchorPoint(lb, plotRect(ti), f, nr);
    const QString txt = fmtLabelValue(m_doc->value(lb.row, lb.column).toDouble(),
                                      m_cfg.tracks[ti].logScale);
    QFontMetrics fm(font());
    const double w = fm.horizontalAdvance(txt) + 14;
    return QRectF(ap.x() + lb.dx, ap.y() + lb.dy, w, 18);
}

int LogView::labelAt(const QPoint &pos) const {
    for (int i = m_cfg.labels.size() - 1; i >= 0; --i) {
        const LabelConfig &lb = m_cfg.labels[i];
        int f = 0, nr = 1; viewRange(&f, &nr);
        if (lb.row < f || lb.row >= f + nr) continue;
        if (labelRect(i).contains(pos)) return i;
    }
    return -1;
}

void LogView::resolveOverlap(int idx) {
    LabelConfig &lb = m_cfg.labels[idx];
    int ti = -1; CurveConfig c;
    if (!curveForColumn(lb.column, &ti, &c)) return;
    for (int pass = 0; pass < 24; ++pass) {
        const QRectF me = labelRect(idx);
        bool hit = false;
        for (int j = 0; j < m_cfg.labels.size(); ++j) {
            if (j == idx) continue;
            int tj = -1; CurveConfig cj;
            if (!curveForColumn(m_cfg.labels[j].column, &tj, &cj) || tj != ti) continue;
            const QRectF other = labelRect(j);
            if (!me.intersects(other)) continue;
            hit = true;
            if (me.center().y() < other.center().y())
                lb.dy -= (me.bottom() - other.top()) + 4;
            else
                lb.dy += (other.bottom() - me.top()) + 4;
            break;
        }
        if (!hit) break;
    }
}

void LogView::addLabelAt(int track, int curve, const QPoint &pos) {
    const CurveConfig &c = m_cfg.tracks[track].curves[curve];
    int count = 0;
    for (const LabelConfig &lb : m_cfg.labels) if (lb.column == c.column) ++count;
    if (count >= 500) {
        emit message(QStringLiteral("Лимит меток: 500 на параметр %1").arg(curveName(c.column)));
        return;
    }
    LabelConfig lb;
    lb.column = c.column;
    lb.row = rowAt(pos.y());
    int f = 0, nr = 1; viewRange(&f, &nr);
    const QPointF ap = anchorPoint(lb, plotRect(track), f, nr);
    lb.dx = pos.x() - ap.x() + 24;
    lb.dy = -30;
    m_cfg.labels.append(lb);
    resolveOverlap(m_cfg.labels.size() - 1);
    saveConfig();
    emit message(QStringLiteral("Метка добавлена: %1, строка %2 (%3/500)")
                     .arg(curveName(c.column)).arg(lb.row).arg(count + 1));
    update();
}

void LogView::updateDrawTip(const QPoint &pos, int row, double val, int col) {
    if (!m_drawTip) return;
    // окно окрашивается в цвет редактируемого параметра, без названия
    int ti = -1; CurveConfig c;
    QColor bg(70, 130, 200);
    if (curveForColumn(col, &ti, &c)) bg = c.color;
    const double lum = 0.2126 * bg.redF() + 0.7152 * bg.greenF() + 0.0722 * bg.blueF();
    const QColor fg = lum > 0.55 ? QColor(15, 18, 24) : QColor(255, 255, 255);
    const QColor border = lum > 0.55 ? bg.darker(170) : bg.lighter(170);
    if (bg != m_tipColor) {
        m_tipColor = bg;
        m_drawTip->setStyleSheet(QStringLiteral(
            "background:%1; color:%2; border:1px solid %3;"
            "border-radius:4px; padding:4px 8px; font-size:11px; font-weight:600;")
            .arg(bg.name(), fg.name(), border.name()));
    }
    m_drawTip->setText(QStringLiteral("%1 · %2")
                           .arg(timeLabel(row))
                           .arg(fmtLabelValue(val, ti >= 0 && m_cfg.tracks[ti].logScale)));
    m_drawTip->adjustSize();
    QPoint p(pos.x() + 14, pos.y() - m_drawTip->height() - 12);
    p.setX(qBound(2, p.x(), width() - m_drawTip->width() - 2));
    p.setY(qBound(2, p.y(), height() - m_drawTip->height() - 2));
    m_drawTip->move(p);
    m_drawTip->show();
    m_drawTip->raise();
}

void LogView::setTimeScaleMinutes(double m) {
    m_scaleMs = qMax(0.01, m) * 60000.0;
    syncScroll();
    emit scaleChanged(timeScaleMinutes());
    emit message(m_timeValid
        ? QStringLiteral("Масштаб: %1 мин — на экране только этот интервал времени")
            .arg(timeScaleMinutes())
        : QStringLiteral("Масштаб недоступен: колонка Time не найдена, режим строк"));
    update();
}

void LogView::rebuildTimes() {
    m_times.clear();
    m_timeValid = false;
    if (!m_doc || m_timeCol < 0) return;
    const int n = m_doc->recordCount();
    m_times.reserve(n);
    qint64 prev = std::numeric_limits<qint64>::min();
    qint64 dayOffset = 0;
    for (int r = 0; r < n; ++r) {
        qint64 t = qRound64(m_doc->value(r, m_timeCol).toDouble()) + dayOffset;
        if (t < prev) {                    // переход через сутки: накапливаем смещение
            dayOffset += 86400000;
            t += 86400000;
        }
        prev = t;
        m_times.append(t);
    }
    m_timeValid = !m_times.isEmpty();
    if (m_timeValid) m_t0 = m_times.first();
}

void LogView::syncScroll() {
    if (!m_doc) return;
    if (m_timeValid && m_scaleMs > 0 && !m_times.isEmpty()) {
        const qint64 base = m_times.first();
        const qint64 maxT0 = qMax(base, m_times.last() - qint64(m_scaleMs));
        m_t0 = qBound(base, m_t0, maxT0);
        m_vbar->setRange(int(qBound<qint64>(0, base, INT_MAX)),
                         int(qBound<qint64>(0, maxT0, INT_MAX)));
        m_vbar->setValue(int(qBound<qint64>(0, m_t0, INT_MAX)));
        m_vbar->setPageStep(int(qMin<qint64>(m_scaleMs, INT_MAX)));
        m_vbar->setSingleStep(int(qMin<qint64>(m_scaleMs / 20, INT_MAX)));
    } else {
        m_vbar->setRange(0, qMax(0, m_doc->recordCount() - m_rowsVisible));
        m_vbar->setPageStep(m_rowsVisible);
    }
}

qint64 LogView::niceTick(qint64 scale) {
    const qint64 ticks[] = {1000, 5000, 10000, 30000, 60000, 300000,
                            600000, 1800000, 3600000, 7200000};
    for (qint64 t : ticks) if (scale / t <= 6) return t;
    return 7200000;
}

QString LogView::timeLabelMs(qint64 ms) const {
    const qint64 s = ms / 1000;
    return QString("%1:%2:%3").arg(s / 3600, 2, 10, QChar('0'))
                              .arg((s / 60) % 60, 2, 10, QChar('0'))
                              .arg(s % 60, 2, 10, QChar('0'));
}

double LogView::valToFrac(int track, const CurveConfig &c, double v) const {
    const bool lg = (track >= 0 && track < m_cfg.tracks.size()) && m_cfg.tracks[track].logScale;
    if (lg) {
        const double lo = qMax(1e-12, c.min);
        const double hi = qMax(lo * 10.0, c.max);
        const double lv = qMax(lo, v);
        return qBound(0.0, (std::log10(lv) - std::log10(lo)) / (std::log10(hi) - std::log10(lo)), 1.0);
    }
    const double span = (c.max > c.min) ? (c.max - c.min) : 1.0;
    return qBound(0.0, (v - c.min) / span, 1.0);
}

double LogView::fracToVal(int track, const CurveConfig &c, double f) const {
    f = qBound(0.0, f, 1.0);
    const bool lg = (track >= 0 && track < m_cfg.tracks.size()) && m_cfg.tracks[track].logScale;
    if (lg) {
        const double lo = qMax(1e-12, c.min);
        const double hi = qMax(lo * 10.0, c.max);
        return std::pow(10.0, std::log10(lo) + f * (std::log10(hi) - std::log10(lo)));
    }
    return c.min + f * (c.max - c.min);
}

void LogView::applyTrackRange(int track, double mn, double mx) {
    if (track < 0 || track >= m_cfg.tracks.size()) return;
    for (CurveConfig &c : m_cfg.tracks[track].curves) { c.min = mn; c.max = mx; }
}

QRect LogView::logCheckRect(int track) const {
    const int nT = qMax(1, m_cfg.tracks.size());
    const int gutter = 70;
    const int tw = (width() - gutter - 16) / nT;
    return QRect(gutter + track * tw + 4, 4, 12, 12);
}

void LogView::setGasToolEnabled(bool on) {
    if (on) { m_pencil = false; m_lineTool = false; m_noiseTool = false; m_labelTool = false; m_drawing = false; }
    m_gasTool = on;
    if (!on) m_gasDragging = false;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

qint64 LogView::rowTime(int row) const {
    if (m_timeValid && row >= 0 && row < m_times.size()) return m_times[row];
    return qint64(row) * 1000;      // нет колонки Time: строка = 1 секунда
}

int LogView::gasColumnForGid(int gid) {
    if (!m_doc) return -1;
    const QString want = QString::number(gid);
    const QString swant = QStringLiteral("S") + want;
    int fallback = -1;
    for (int i = 0; i < m_doc->fieldCount(); ++i) {
        const QString nm = m_doc->field(i).name.trimmed();
        if (nm.compare(swant, Qt::CaseInsensitive) == 0) return i;
        if (nm.compare(want, Qt::CaseInsensitive) == 0 && fallback < 0) fallback = i;
    }
    return fallback;
}

int LogView::gasAnchorColumn() {
    if (!m_doc) return -1;
    QList<int> priority;
    for (int g : {1600, 1700}) {           // суммарный газ — высший приоритет
        const int col = gasColumnForGid(g);
        if (col >= 0 && !priority.contains(col)) priority.append(col);
    }
    for (int g = 1601; g <= 1627; ++g) {   // далее по возрастанию номера = по убыванию приоритета
        const int col = gasColumnForGid(g);
        if (col >= 0 && !priority.contains(col)) priority.append(col);
    }
    const int n = m_doc->recordCount();
    for (int col : priority)
        for (int r = 0; r < n; ++r)
            if (m_doc->value(r, col).toDouble() != 0.0) return col;
    return -1;
}

qint64 LogView::gasAnchorTime() {
    const int col = gasAnchorColumn();
    if (col < 0) return -1;
    const int n = m_doc->recordCount();
    for (int r = 0; r + 1 < n; ++r) {
        const double v = m_doc->value(r, col).toDouble();
        if (v == 0.0) continue;
        if (m_doc->value(r + 1, col).toDouble() == v)   // выход на плато (начало прямой ступеньки)
            return m_timeValid ? rowTime(r) : qint64(r);
    }
    return -1;
}

void LogView::applyGasSteps() {
    if (!m_doc || m_selTrack < 0 || m_selCurve < 0) return;
    if (m_selTrack >= m_cfg.tracks.size() ||
        m_selCurve >= m_cfg.tracks[m_selTrack].curves.size()) return;
    const CurveConfig &c = m_cfg.tracks[m_selTrack].curves[m_selCurve];
    const int lo = m_gasMinRow, hi = m_gasMaxRow;
    if (hi <= lo) return;
    const qint64 S = qint64(m_gasStepSec) * 1000;

    auto writeAvg = [&](int a, int b) {
        double sum = 0; int n = 0;
        for (int r = a; r <= b; ++r) { sum += m_gasVals[r - lo]; ++n; }
        if (n <= 0) return;
        const QVariant avg = sum / n;
        for (int r = a; r <= b; ++r) {
            if (m_undo) m_undo->pushChange(r, c.column, m_doc->value(r, c.column), avg);
            m_doc->setValue(r, c.column, avg, false);
        }
    };

    if (m_undo) m_undo->beginGroup();
    // сетка якорится к началу плато существующих газовых данных (суммарный газ, затем 1601..1627);
    // если данных нет — прежнее поведение: 0-я секунда минуты начала движения
    const qint64 minuteMs = 60000;
    const qint64 anchor = gasAnchorTime();
    const qint64 tGrid = (anchor >= 0) ? anchor
        : (m_timeValid
            ? (rowTime(m_gasStartRow) / minuteMs) * minuteMs
            : (qint64(m_gasStartRow) / 60) * 60);
    const qint64 vLo = m_timeValid ? rowTime(lo) : qint64(lo);
    const qint64 vHi = m_timeValid ? rowTime(hi) : qint64(hi);
    const qint64 kLo = qint64(std::floor(double(vLo - tGrid) / double(S)));
    const qint64 kHi = qint64(std::floor(double(vHi - tGrid) / double(S)));
    for (qint64 k = kLo; k <= kHi; ++k) {
        const qint64 tA = tGrid + k * S;
        const qint64 tB = tA + S;
        int a = lo, b = hi;
        if (m_timeValid) {
            a = int(std::lower_bound(m_times.begin(), m_times.end(), tA) - m_times.begin());
            b = int(std::lower_bound(m_times.begin(), m_times.end(), tB) - m_times.begin()) - 1;
            a = qBound(lo, a, hi);
            b = qBound(lo, b, hi);
        } else {
            a = qBound(lo, int(tA), hi);
            b = qMin(hi, a + int(S / 1000) - 1);
        }
        if (a <= b) writeAvg(a, b);
    }
    if (m_undo) m_undo->endGroup();
}

bool LogView::saveConfigAs(const QString &path) {
    return m_cfg.save(path);
}

bool LogView::loadConfigFrom(const QString &path) {
    if (!m_cfg.load(path)) return false;
    update();
    return true;
}

void LogView::mouseDoubleClickEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && m_doc) {
        const int li = labelAt(e->pos());
        if (li >= 0) {
            m_cfg.labels.removeAt(li);
            if (m_dragLabel == li) m_dragLabel = -1;
            else if (m_dragLabel > li) --m_dragLabel;
            saveConfig();
            update();
            e->accept();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(e);
}

void LogView::ensureCache() {
    if (!m_doc) { m_cacheCols.clear(); m_cacheData.clear(); m_cacheRows = -1; return; }
    const int n = m_doc->recordCount();
    QList<int> used;
    for (const TrackConfig &t : m_cfg.tracks)
        for (const CurveConfig &c : t.curves)
            if (c.column >= 0 && !used.contains(c.column)) used.append(c.column);
    const QVector<int> usedVec = used.toVector();
    // ранний выход только если совпадают и строки, и ревизия, и НАБОР колонок
    if (m_cacheRows == n && m_cacheRev == m_docRev && !m_cacheCols.isEmpty()
        && m_cacheCols == usedVec) return;
    m_cacheCols = usedVec;
    m_cacheData.resize(used.size());
    for (int i = 0; i < used.size(); ++i) m_cacheData[i].resize(n);
    for (int r = 0; r < n; ++r)
        for (int i = 0; i < used.size(); ++i)
            m_cacheData[i][r] = m_doc->value(r, used[i]).toDouble();
    m_cacheRows = n;
    m_cacheRev = m_docRev;
}

void LogView::updateCacheCell(int row, int col) {
    if (m_cacheRows <= 0) return;               // кэш ещё не построен
    int di = m_cacheCols.indexOf(col);
    if (di < 0 || row < 0 || row >= m_cacheRows) return;
    m_cacheData[di][row] = m_doc->value(row, col).toDouble();
    update();   // живая перерисовка графика после правки ячейки
}

void LogView::invalidateDataCache() {
    m_cacheRows = -1;
    m_cacheCols.clear();
    m_cacheData.clear();
    update();
}