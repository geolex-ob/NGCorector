#include <QFileInfo>
#include <QSettings>
#include "mainwindow.h"
#include "recalcdialog.h"
#include "ui_mainwindow.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QStatusBar>
#include <QCoreApplication>
#include <QDir>
#include <QHeaderView>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QCloseEvent>
#include <algorithm>
#include <QIcon>
#include <QFile>
#include <QPushButton>
#include <QToolButton>
#include <QComboBox>
#include <QLabel>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QStyle>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygon>

static QIcon gasPencilIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(40,40,40), 2));
    QPainterPath st;
    st.moveTo(3, 17); st.lineTo(8, 17); st.lineTo(8, 11); st.lineTo(13, 11);
    st.lineTo(13, 6); st.lineTo(19, 6);
    p.drawPath(st);
    p.setPen(QPen(QColor(200,120,30), 2));
    p.drawLine(QPointF(15, 19), QPointF(21, 13));
    p.end();
    return QIcon(pm);
}

static QIcon labelIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(40,40,40), 1.5));
    p.drawLine(QPointF(7, 17), QPointF(13, 10));
    p.setBrush(QColor(70,130,200));
    p.drawEllipse(QPointF(7, 17), 2.5, 2.5);
    p.setBrush(QColor(255,255,255));
    p.drawRoundedRect(QRectF(12, 4, 10, 8), 2, 2);
    p.setPen(QPen(QColor(40,40,40), 1));
    p.drawLine(QPointF(14, 8), QPointF(20, 8));
    p.end();
    return QIcon(pm);
}

static QIcon sigmaSubIcon(const QString &subscript) {
    // Σ крупно + маленький индекс справа снизу: "v" для емкостей, "CH" для газа
    const int S = 32;
    QPixmap pm(S, S);
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(1.0);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QColor ink(43, 74, 153);
    p.setPen(ink);
    QFont f(QStringLiteral("DejaVu Sans"));
    f.setBold(true);
    f.setPixelSize(25);
    p.setFont(f);
    p.drawText(QRectF(0, 1, 21, 26), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Σ"));
    QFont fs(QStringLiteral("DejaVu Sans"));
    fs.setBold(true);
    fs.setPixelSize(subscript.size() > 1 ? 10 : 12);
    p.setFont(fs);
    p.drawText(QRectF(19, 17, 13, 14), Qt::AlignLeft | Qt::AlignBottom, subscript);
    p.end();
    return QIcon(pm);
}

static QIcon sumVolumesIcon() {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(QColor(0x2a, 0x2f, 0x36), 3);
    for (int i = 0; i < 2; ++i) {
        const qreal x = (i == 0) ? 6 : 38;
        QPainterPath body; body.addRoundedRect(QRectF(x, 14, 20, 42), 5, 5);
        QPainterPath cap;  cap.addRect(QRectF(x + 6, 8, 8, 8));
        p.setPen(pen);
        p.setBrush(Qt::white);
        p.drawPath(body.united(cap));
        p.setPen(Qt::NoPen);
        p.setBrush(i == 0 ? QColor(0xe8, 0x11, 0x2d) : QColor(0x8e, 0x44, 0xc8));
        p.drawRoundedRect(QRectF(x + 4, 20, 12, 32), 2, 2);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x1e, 0x5a, 0xa8));
    p.drawRect(QRectF(30, 25, 4, 14));
    p.drawRect(QRectF(25, 30, 14, 4));
    p.end();
    return QIcon(pm);
}

static QIcon despikePeaksIcon() {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen rp(QColor(0xe0, 0x31, 0x31), 3);
    rp.setJoinStyle(Qt::RoundJoin);
    rp.setCapStyle(Qt::RoundCap);
    p.setPen(rp);
    p.setBrush(Qt::NoBrush);
    const QVector<QPointF> peak = {{18,6},{18,12},{15,15},{15,26},{18,29},
                                   {18,38},{16,41},{16,46},{18,49},{18,54}};
    const QVector<QPointF> step = {{26,32},{29,28},{50,28}};
    const QVector<QPointF> dip  = {{18,46},{20,49},{22,46},{22,40}};
    p.drawPolyline(peak.constData(), peak.size());
    p.drawPolyline(step.constData(), step.size());
    p.drawPolyline(dip.constData(), dip.size());
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x4a, 0x90, 0xd9));
    p.drawRoundedRect(QRectF(4, 26, 16, 26), 3, 3);
    p.drawRect(QRectF(8, 20, 46, 4));
    p.drawRect(QRectF(16, 34, 38, 4));
    p.setBrush(Qt::black);
    p.drawRect(QRectF(38, 4, 6, 10));
    const QVector<QPointF> headD = {{34,14},{48,14},{41,20}};
    p.drawPolygon(headD.constData(), headD.size());
    p.drawRect(QRectF(38, 44, 6, 10));
    const QVector<QPointF> headU = {{34,44},{48,44},{41,38}};
    p.drawPolygon(headU.constData(), headU.size());
    p.end();
    return QIcon(pm);
}

static QIcon noiseIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(40,40,40), 2));
    QPainterPath path;
    path.moveTo(3, 12);
    path.lineTo(6, 6);  path.lineTo(9, 17); path.lineTo(12, 8);
    path.lineTo(15, 15); path.lineTo(18, 5); path.lineTo(21, 12);
    p.drawPath(path);
    p.end();
    return QIcon(pm);
}

static QIcon lineIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(40,40,40), 2));
    p.drawLine(QPointF(6, 18), QPointF(18, 6));
    p.setBrush(QColor(220,60,60));
    p.setPen(QPen(QColor(120,20,20), 1));
    p.drawEllipse(QPointF(6, 18), 3.5, 3.5);
    p.drawEllipse(QPointF(18, 6), 3.5, 3.5);
    p.end();
    return QIcon(pm);
}

static QIcon pencilIcon() {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(12, 12);
    p.rotate(45);
    p.setPen(QPen(QColor(40,40,40), 1.5));
    p.setBrush(QColor(240,180,40));
    p.drawRect(QRect(-3, -11, 6, 14));
    p.setBrush(QColor(250,225,190));
    p.drawPolygon(QPolygon() << QPoint(-3,3) << QPoint(3,3) << QPoint(0,10));
    p.setBrush(QColor(60,60,60));
    p.drawPolygon(QPolygon() << QPoint(-1,7) << QPoint(1,7) << QPoint(0,10));
    p.end();
    return QIcon(pm);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // иконка программы: сначала рядом с исходниками, затем рядом с бинарником
    const QStringList iconPaths = {
        QString::fromLocal8Bit(SOURCE_DIR) + QStringLiteral("/ngcorector.ico"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/ngcorector.ico"),
    };
    QString icoUsed;
    for (const QString &p : iconPaths) {
        const QIcon ic(p);
        if (!ic.isNull()) { setWindowIcon(ic); icoUsed = p; break; }
    }
    // PNG из ICO + desktop-файл: ярлык на рабочем столе получает иконку
    if (!icoUsed.isEmpty()) {
        const QString pngPath = QCoreApplication::applicationDirPath()
                                  + QStringLiteral("/ngcorector.png");
        if (!QFile::exists(pngPath))
            QIcon(icoUsed).pixmap(256, 256).save(pngPath, "PNG");
        const QString deskDir = QDir::homePath() + QStringLiteral("/.local/share/applications");
        QDir().mkpath(deskDir);
        const QString deskPath = deskDir + QStringLiteral("/ngcorector.desktop");
        if (!QFile::exists(deskPath)) {
            QFile d(deskPath);
            if (d.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                d.write(QStringLiteral(
                    "[Desktop Entry]\n"
                    "Type=Application\n"
                    "Name=NGCorector\n"
                    "GenericName=Paradox DB editor\n"
                    "Comment=Редактор и просмотрщик баз Paradox DB\n"
                    "Exec=\"%1\"\n"
                    "Icon=%2\n"
                    "Terminal=false\n"
                    "Categories=Science;Engineering;\n"
                    "StartupWMClass=ngcorector\n")
                    .arg(QCoreApplication::applicationFilePath(), pngPath).toUtf8());
                d.close();
                QFile::setPermissions(deskPath,
                    QFile::permissions(deskPath) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
            }
        }
    }
    m_model.setDocument(&m_doc);
    ui->tableView->setModel(&m_model);
    ui->tableView->horizontalHeader()->setStretchLastSection(true);
    ui->tableView->horizontalHeader()->setDefaultSectionSize(170);
    ui->tableView->verticalHeader()->setDefaultSectionSize(22);

    auto *lay = qobject_cast<QVBoxLayout*>(centralWidget()->layout());
    lay->removeWidget(ui->tableView);
    auto *tabs = new QTabWidget(this);
    lay->addWidget(tabs);
    tabs->addTab(ui->tableView, QStringLiteral("Таблица"));
    m_log = new LogView(this);
    tabs->addTab(m_log, QStringLiteral("Графики"));
    tabs->setCurrentIndex(1);

    auto *scaleCombo = new QComboBox(this);
    const QList<QPair<int, QString>> scales = {
        {1, QStringLiteral("1 мин")},   {3, QStringLiteral("3 мин")},
        {5, QStringLiteral("5 мин")},   {15, QStringLiteral("15 мин")},
        {30, QStringLiteral("30 мин")}, {60, QStringLiteral("1 час")},
        {120, QStringLiteral("2 часа")},{240, QStringLiteral("4 часа")},
        {360, QStringLiteral("6 часов")}};
    for (const auto &s : scales) scaleCombo->addItem(s.second, s.first);
    scaleCombo->setCurrentIndex(5);
    scaleCombo->setToolTip(QStringLiteral("Временной масштаб: на экран помещается только выбранный интервал"));
    ui->toolbar->addWidget(new QLabel(QStringLiteral("Масштаб:"), this));
    ui->toolbar->addWidget(scaleCombo);
    connect(scaleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, scaleCombo](int) { m_log->setTimeScaleMinutes(scaleCombo->currentData().toInt()); });
    connect(m_log, &LogView::scaleChanged, this, [scaleCombo](double mins) {
        const int idx = scaleCombo->findData(int(mins));
        if (idx >= 0) {
            scaleCombo->blockSignals(true);
            scaleCombo->setCurrentIndex(idx);
            scaleCombo->blockSignals(false);
        }
    });

    m_undo = new UndoManager(&m_doc, this);
    m_model.setUndo(m_undo);
    m_log->setUndo(m_undo);
    m_actUndo = new QAction(style()->standardIcon(QStyle::SP_ArrowBack),
                            QStringLiteral("Назад"), this);
    m_actUndo->setShortcut(QKeySequence::Undo);
    m_actUndo->setToolTip(QStringLiteral("Отменить последнее действие (Ctrl+Z)"));
    m_actRedo = new QAction(style()->standardIcon(QStyle::SP_ArrowForward),
                            QStringLiteral("Вперёд"), this);
    m_actRedo->setShortcut(QKeySequence::Redo);
    m_actRedo->setToolTip(QStringLiteral("Повторить отменённое (Ctrl+Y)"));
    ui->toolbar->addAction(m_actUndo);
    ui->toolbar->addAction(m_actRedo);
    ui->menuEdit->addAction(m_actUndo);
    ui->menuEdit->addAction(m_actRedo);
    // подменю "Импорт" — отдельной веткой, выше пункта "Выход"
    auto *menuImport = new QMenu(QStringLiteral("Импорт"), this);
    QAction *beforeExit = nullptr;
    for (QAction *a : ui->menuFile->actions()) {
        const QString t = a->text();
        if (t.contains(QStringLiteral("Выход")) ||
            t.contains(QStringLiteral("Exit"), Qt::CaseInsensitive)) { beforeExit = a; break; }
    }
    if (beforeExit) {
        ui->menuFile->insertSeparator(beforeExit);
        ui->menuFile->insertMenu(beforeExit, menuImport);
    } else {
        ui->menuFile->addMenu(menuImport);
    }
    auto *actImport = menuImport->addAction(QStringLiteral("Импорт новых временных данных..."));
    auto *actImportDir = menuImport->addAction(QStringLiteral("Путь к папке импорта данных…"));
    connect(actImportDir, &QAction::triggered, this, [this] {
        QSettings st(QCoreApplication::applicationDirPath() + QStringLiteral("/NGCorector.ini"),
                     QSettings::IniFormat);
        const QString cur = st.value(QStringLiteral("importDir"),
                                     QCoreApplication::applicationDirPath()).toString();
        const QString d = QFileDialog::getExistingDirectory(this,
            QStringLiteral("Путь к папке импорта данных"), cur);
        if (d.isEmpty()) return;
        st.setValue(QStringLiteral("importDir"), d);
        statusBar()->showMessage(QStringLiteral("Папка импорта: %1").arg(d), 5000);
    });
    connect(actImport, &QAction::triggered, this, [this] {
        if (!m_doc.isOpen()) return;
        QSettings st(QCoreApplication::applicationDirPath() + QStringLiteral("/NGCorector.ini"),
                     QSettings::IniFormat);
        const QString startDir = st.value(QStringLiteral("importDir"),
                                          QCoreApplication::applicationDirPath()).toString();
        const QString src = QFileDialog::getOpenFileName(this,
            QStringLiteral("Выберите файл для импорта (следующий по времени)"),
            startDir,
            QStringLiteral("Paradox (*.db);;Все файлы (*)"));
        if (src.isEmpty()) return;
        st.setValue(QStringLiteral("importDir"), QFileInfo(src).absolutePath());
        const int before = m_doc.recordCount();
        const bool ok = (src == m_doc.path()) ? m_doc.importExtendedData()
                                              : m_doc.spliceFromFile(src);
        if (!ok) {
            QMessageBox::critical(this, QStringLiteral("Ошибка"), m_doc.lastError());
            return;
        }
        const int after = m_doc.recordCount();
        m_undo->clear();
        m_model.refresh();
        m_log->setDocument(&m_doc);
        m_log->invalidateDataCache();
        statusBar()->showMessage(QStringLiteral("Импорт: было %1 строк, стало %2 (добавлено %3)")
            .arg(before).arg(after).arg(after - before), 6000);
    });
    connect(m_actUndo, &QAction::triggered, m_undo, &UndoManager::undo);
    connect(m_actRedo, &QAction::triggered, m_undo, &UndoManager::redo);
    connect(m_undo, &UndoManager::changed, this, &MainWindow::onUpdateUndoActions);
    onUpdateUndoActions();

    auto *actPencil = new QAction(pencilIcon(), QStringLiteral("Карандаш"), this);
    actPencil->setCheckable(true);
    actPencil->setShortcut(QKeySequence("P"));
    actPencil->setToolTip(QStringLiteral("Карандаш: наведись на кривую, зажми ЛКМ и рисуй"));
    ui->toolbar->addAction(actPencil);
    ui->menuEdit->addAction(actPencil);
    connect(actPencil, &QAction::toggled, this, [this](bool on) {
        m_log->setPencilEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("Карандаш: наведись на кривую, зажми ЛКМ и рисуй")
                                    : QStringLiteral("Карандаш выключен"), 4000);
    });

    auto *actLine = new QAction(lineIcon(), QStringLiteral("Линия"), this);
    actLine->setCheckable(true);
    actLine->setShortcut(QKeySequence("L"));
    actLine->setToolTip(QStringLiteral("Линия: клик по кривой — начало, веди с зажатой ЛКМ — конец, "
                                       "отпусти — участок станет прямой"));
    ui->toolbar->addAction(actLine);
    ui->menuEdit->addAction(actLine);
    connect(actLine, &QAction::toggled, this, [this](bool on) {
        m_log->setLineToolEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("Линия: клик по кривой — начало, веди с зажатой ЛКМ — конец")
                                    : QStringLiteral("Линия выключена"), 4000);
    });
    // взаимное исключение инструментов
    connect(actPencil, &QAction::toggled, this, [actLine](bool on) { if (on) actLine->setChecked(false); });
    connect(actLine,   &QAction::toggled, this, [actPencil](bool on) { if (on) actPencil->setChecked(false); });

    auto *actNoise = new QAction(noiseIcon(), QStringLiteral("Шум"), this);
    actNoise->setCheckable(true);
    actNoise->setShortcut(QKeySequence("N"));
    actNoise->setToolTip(QStringLiteral("Шум: выдели участок как в инструменте «Линия»; "
                                        "интенсивность — в выпадающем меню кнопки"));
    ui->toolbar->addAction(actNoise);
    ui->menuEdit->addAction(actNoise);

    auto *noiseMenu = new QMenu(QStringLiteral("Интенсивность шума"), this);
    auto *grpNoise = new QActionGroup(this);
    for (double pc : {1.0, 3.0, 5.0, 10.0, 20.0}) {
        auto *a = noiseMenu->addAction(QString::number(pc) + QStringLiteral(" %"));
        a->setCheckable(true);
        a->setChecked(pc == 5.0);
        grpNoise->addAction(a);
        connect(a, &QAction::triggered, this, [this, pc] { m_log->setNoisePercent(pc); });
    }
    // Проверяем, есть ли текущее значение шума в стандартных, если нет — добавляем его
    double currentNoise = m_log ? m_log->noisePercent() : 5.0;
    bool isNoiseStandard = false;
    for (QAction *a : grpNoise->actions()) {
        if (a->text() == QString::number(currentNoise) + QStringLiteral(" %")) {
            isNoiseStandard = true;
            a->setChecked(true);
            break;
        }
    }
    if (!isNoiseStandard && m_log) {
        auto *aCustomNoiseVal = noiseMenu->addAction(QString::number(currentNoise) + QStringLiteral(" % (польз.)"));
        aCustomNoiseVal->setCheckable(true);
        aCustomNoiseVal->setChecked(true);
        grpNoise->addAction(aCustomNoiseVal);
        connect(aCustomNoiseVal, &QAction::triggered, this, [this, currentNoise] { 
            m_log->setNoisePercent(currentNoise); 
        });
    }

    noiseMenu->addSeparator();
    auto *aCustom = noiseMenu->addAction(QStringLiteral("Задать…"));
    connect(aCustom, &QAction::triggered, this, [this, grpNoise] {
        bool ok = false;
        const double v = QInputDialog::getDouble(this, QStringLiteral("Интенсивность шума"),
                                                 QStringLiteral("Процент от диапазона кривой:"),
                                                 m_log ? 5.0 : 5.0, 0.1, 100.0, 2, &ok);
        if (ok) {
            m_log->setNoisePercent(v);
            for (QAction *a : grpNoise->actions()) a->setChecked(false);
        }
    });
    auto *btnNoise = qobject_cast<QToolButton*>(ui->toolbar->widgetForAction(actNoise));
    if (btnNoise) {
        btnNoise->setPopupMode(QToolButton::MenuButtonPopup);
        btnNoise->setMenu(noiseMenu);
    }
    connect(actNoise, &QAction::toggled, this, [this](bool on) {
        m_log->setNoiseToolEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("Шум: клик по кривой и тяни с зажатой ЛКМ до второй точки")
                                    : QStringLiteral("Шум выключен"), 4000);
    });
    connect(actPencil, &QAction::toggled, this, [actNoise](bool on) { if (on) actNoise->setChecked(false); });
    connect(actLine,   &QAction::toggled, this, [actNoise](bool on) { if (on) actNoise->setChecked(false); });
    connect(actNoise,  &QAction::toggled, this, [actPencil, actLine](bool on) {
        if (on) { actPencil->setChecked(false); actLine->setChecked(false); }
    });

    auto *actLabel = new QAction(labelIcon(), QStringLiteral("Метка"), this);
    actLabel->setCheckable(true);
    actLabel->setShortcut(QKeySequence("M"));
    actLabel->setToolTip(QStringLiteral("Метка: клик по кривой ставит цифровую метку (до 500 на параметр); "
                                        "перетаскивание метки плавно ведёт её по кривой"));
    ui->toolbar->addAction(actLabel);
    ui->menuEdit->addAction(actLabel);
    connect(actLabel, &QAction::toggled, this, [this](bool on) {
        m_log->setLabelToolEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("Метка: клик по кривой — добавить; тяни метку — переместить по кривой")
                                    : QStringLiteral("Метки выключены"), 4000);
    });
    connect(m_log, &LogView::message, this, [this](const QString &s) {
        statusBar()->showMessage(s, 5000);
    });
    connect(actPencil, &QAction::toggled, this, [actLabel](bool on) { if (on) actLabel->setChecked(false); });
    connect(actLine,   &QAction::toggled, this, [actLabel](bool on) { if (on) actLabel->setChecked(false); });
    connect(actNoise,  &QAction::toggled, this, [actLabel](bool on) { if (on) actLabel->setChecked(false); });
    connect(actLabel,  &QAction::toggled, this, [actPencil, actLine, actNoise](bool on) {
        if (on) { actPencil->setChecked(false); actLine->setChecked(false); actNoise->setChecked(false); }
    });

    auto *actGas = new QAction(gasPencilIcon(), QStringLiteral("Газ. карандаш"), this);
    actGas->setCheckable(true);
    actGas->setShortcut(QKeySequence("G"));
    actGas->setToolTip(QStringLiteral("Газовый карандаш: рисует линию, по отпускании заменяет её "
                                      "ступеньками со средним значением; шаг ступеньки — в меню кнопки"));
    ui->toolbar->addAction(actGas);
    ui->menuEdit->addAction(actGas);

    auto *gasMenu = new QMenu(QStringLiteral("Шаг ступеньки, с"), this);
    auto *grpGas = new QActionGroup(this);
    for (int s : {60, 90, 120, 150, 180, 200}) {
        auto *a = gasMenu->addAction(QString::number(s) + QStringLiteral(" с"));
        a->setCheckable(true);
        a->setChecked(s == 60);
        grpGas->addAction(a);
        connect(a, &QAction::triggered, this, [this, s] { m_log->setGasStepSec(s); });
    }
    // Проверяем, есть ли текущее значение в стандартных, если нет — добавляем его в меню
    int currentGasStep = m_log ? m_log->gasStepSec() : 60;
    bool isStandard = false;
    for (QAction *a : grpGas->actions()) {
        if (a->text() == QString::number(currentGasStep) + QStringLiteral(" с")) {
            isStandard = true;
            a->setChecked(true);
            break;
        }
    }
    if (!isStandard && m_log) {
        auto *aCustomVal = gasMenu->addAction(QString::number(currentGasStep) + QStringLiteral(" с (польз.)"));
        aCustomVal->setCheckable(true);
        aCustomVal->setChecked(true);
        grpGas->addAction(aCustomVal);
        connect(aCustomVal, &QAction::triggered, this, [this, currentGasStep] { 
            m_log->setGasStepSec(currentGasStep); 
        });
    }

    gasMenu->addSeparator();
    auto *aGasCustom = gasMenu->addAction(QStringLiteral("Задать…"));
    connect(aGasCustom, &QAction::triggered, this, [this, grpGas] {
        bool ok = false;
        const int v = QInputDialog::getInt(this, QStringLiteral("Шаг ступеньки"),
                                           QStringLiteral("Секунды (60-200):"),
                                           m_log->gasStepSec(), 60, 200, 1, &ok);
        if (ok) {
            m_log->setGasStepSec(v);
            for (QAction *a : grpGas->actions()) a->setChecked(false);
        }
    });
    auto *btnGas = qobject_cast<QToolButton*>(ui->toolbar->widgetForAction(actGas));
    if (btnGas) {
        btnGas->setPopupMode(QToolButton::MenuButtonPopup);
        btnGas->setMenu(gasMenu);
    }
    connect(actGas, &QAction::toggled, this, [this](bool on) {
        m_log->setGasToolEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("Газ. карандаш: ведите линию; ступеньки считались от начала движения")
                                    : QStringLiteral("Газ. карандаш выключен"), 4000);
    });
    connect(actPencil, &QAction::toggled, this, [actGas](bool on) { if (on) actGas->setChecked(false); });
    connect(actLine,   &QAction::toggled, this, [actGas](bool on) { if (on) actGas->setChecked(false); });
    connect(actNoise,  &QAction::toggled, this, [actGas](bool on) { if (on) actGas->setChecked(false); });
    connect(actLabel,  &QAction::toggled, this, [actGas](bool on) { if (on) actGas->setChecked(false); });
    connect(actGas,    &QAction::toggled, this, [actPencil, actLine, actNoise, actLabel](bool on) {
        if (on) { actPencil->setChecked(false); actLine->setChecked(false);
                  actNoise->setChecked(false); actLabel->setChecked(false); }
    });

    // === СИНХРОНИЗАЦИЯ МЕНЮ С ТЕКУЩИМИ НАСТРОЙКАМИ LogView ===
    for (QAction *a : grpNoise->actions()) a->setChecked(false);
    for (QAction *a : grpGas->actions()) a->setChecked(false);
    // Обновляем галочки в меню шума
    for (QAction *a : grpNoise->actions()) {
        if (a->text().startsWith(QString::number(m_log->noisePercent()))) {
            a->setChecked(true);
            break;
        }
    }
    // Обновляем галочки в меню газового карандаша
    for (QAction *a : grpGas->actions()) {
        if (a->text().startsWith(QString::number(m_log->gasStepSec()))) {
            a->setChecked(true);
            break;
        }
    }

    auto *actSumCap = new QAction(sumVolumesIcon(), QStringLiteral("Σ емкостей"), this);
    actSumCap->setToolTip(QStringLiteral("Пересчёт суммы емкостей 711-718 в параметр 720 по всему файлу"));
    ui->toolbar->addAction(actSumCap);
    ui->menuEdit->addAction(actSumCap);
    connect(actSumCap, &QAction::triggered, this, [this] {
        if (!m_doc.isOpen()) return;
        SumRecalcDialog dlg(SumRecalcDialog::Capacities, &m_doc, &m_sensors, this);
        if (dlg.exec() != QDialog::Accepted) return;
        if (runSumRecalc(&m_doc, m_undo, dlg.targetGid(), dlg.selectedGids(), this,
                         QStringLiteral("Пересчёт суммарного объёма емкостей")))
            statusBar()->showMessage(QStringLiteral("Сумма емкостей пересчитана по всему файлу"), 5000);
            m_log->invalidateDataCache();
            m_model.refresh();
        m_model.refresh();
        m_log->update();
    });

    auto *actSumGas = new QAction(sigmaSubIcon(QStringLiteral("CH")), QStringLiteral("Σ газ"), this);
    actSumGas->setToolTip(QStringLiteral("Пересчёт суммарного газа хроматографа (1600/1700) по всему файлу"));
    ui->toolbar->addAction(actSumGas);
    ui->menuEdit->addAction(actSumGas);
    connect(actSumGas, &QAction::triggered, this, [this] {
        if (!m_doc.isOpen()) return;
        SumRecalcDialog dlg(SumRecalcDialog::Gas, &m_doc, &m_sensors, this);
        if (dlg.exec() != QDialog::Accepted) return;
        if (runSumRecalc(&m_doc, m_undo, dlg.targetGid(), dlg.selectedGids(), this,
                         QStringLiteral("Пересчёт суммарного газа хроматографа")))
            statusBar()->showMessage(QStringLiteral("Суммарный газ пересчитан по всему файлу"), 5000);
            m_log->invalidateDataCache();
            m_model.refresh();
        m_model.refresh();
        m_log->update();
    });

    auto *actDel = new QAction("Удалить Запись", this);
    auto *actDespike = new QAction(QStringLiteral("Чистка пиков объёма"), this);
    actDespike->setIcon(despikePeaksIcon());
    actDespike->setToolTip(QStringLiteral("Удаление кратковременных пиков по параметрам объёма 711-718"));
    ui->toolbar->addAction(actDespike);
    ui->menuEdit->addAction(actDespike);
    connect(actDespike, &QAction::triggered, this, &MainWindow::cleanVolumeSpikes);
    actDel->setShortcut(QKeySequence::Delete);
    ui->menuEdit->addAction(actDel);
    ui->toolbar->addAction(actDel);

    auto *actSaveAs = new QAction("Сохранить как…", this);
    ui->menuFile->insertAction(ui->actionQuit, actSaveAs);

    auto *actReloadSensors = new QAction("Перечитать Sensors.DB", this);
    ui->menuFile->insertAction(ui->actionQuit, actReloadSensors);
    connect(actReloadSensors, &QAction::triggered, this, [this] {
        loadSensors(true);
        m_model.setSensors(&m_sensors);
    });

    auto *menuCols = ui->menubar->addMenu(QStringLiteral("Колонки"));
    auto *actSaveCfg = menuCols->addAction(QStringLiteral("Сохранить настройки как…"));
    connect(actSaveCfg, &QAction::triggered, this, [this] {
        QString suggest = QStringLiteral("набор_1");
        for (;;) {
            bool ok = false;
            QString name = QInputDialog::getText(this,
                QStringLiteral("Сохранить настройки колонок"),
                QStringLiteral("Имя набора (расширение .ngc добавится само):"),
                QLineEdit::Normal, suggest, &ok);
            if (!ok || name.trimmed().isEmpty()) return;
            name = name.trimmed();
            if (!name.endsWith(".ngc", Qt::CaseInsensitive)) name += QStringLiteral(".ngc");
            const QString p = QCoreApplication::applicationDirPath() + QDir::separator() + name;
            if (QFile::exists(p)) {
                QMessageBox box(this);
                box.setWindowTitle(QStringLiteral("Файл уже существует"));
                box.setText(QStringLiteral("Файл %1 уже есть в папке программы.").arg(name));
                box.setInformativeText(QStringLiteral(
                    "Затереть его текущими настройками или задать другое имя?"));
                QPushButton *bOver   = box.addButton(QStringLiteral("Затереть"), QMessageBox::AcceptRole);
                QPushButton *bRename = box.addButton(QStringLiteral("Поменять имя"), QMessageBox::ActionRole);
                box.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
                box.exec();
                const QAbstractButton *clicked = box.clickedButton();
                if (clicked == bRename) { suggest = name; continue; }
                if (clicked != bOver) return;
            }
            if (m_log->saveConfigAs(p))
                statusBar()->showMessage(QStringLiteral("Настройки колонок сохранены: %1").arg(p), 5000);
            else
                QMessageBox::warning(this, QStringLiteral("Ошибка"),
                    QStringLiteral("Не удалось записать %1").arg(p));
            return;
        }
    });
    auto *actLoadCfg = menuCols->addAction(QStringLiteral("Загрузить настройки…"));
    connect(actLoadCfg, &QAction::triggered, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this,
            QStringLiteral("Загрузить настройки колонок"),
            QCoreApplication::applicationDirPath(),
            QStringLiteral("Наборы колонок (*.ngc)"));
        if (p.isEmpty()) return;
        if (m_log->loadConfigFrom(p)) {
            m_log->saveConfig();   // текущая настройка -> default.ngc
            statusBar()->showMessage(QStringLiteral("Настройки колонок загружены: %1").arg(p), 5000);
        } else {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                QStringLiteral("Не удалось прочитать %1").arg(p));
        }
    });

    auto *menuHelp = ui->menubar->addMenu(QStringLiteral("Справка"));
    auto *actAbout = menuHelp->addAction(QStringLiteral("О программе…"));
    connect(actAbout, &QAction::triggered, this, [this] {
        QMessageBox::about(this, QStringLiteral("О программе NGCorector"),
            QStringLiteral("<h3>NGCorector 0.5.1.</h3>"
                "<p>Редактор и просмотрщик баз Paradox DB. </p>" 
                "<p>https://github.com/geolex-ob/NGCorector </p>"
                "Названия параметров беруться из Sensors.DB.</p>"
                "<p>Сборка: %1.</p>").arg(QStringLiteral(__DATE__)));
    });

    connect(ui->actionOpen, &QAction::triggered, this, &MainWindow::onOpen);
    connect(ui->actionSave, &QAction::triggered, this, &MainWindow::onSave);
    connect(ui->actionQuit, &QAction::triggered, this, &QWidget::close);
    connect(ui->actionAddRecord, &QAction::triggered, this, &MainWindow::onAddRecord);
    connect(actDel, &QAction::triggered, this, [this] {
        auto idx = ui->tableView->currentIndex();
        if (!idx.isValid()) return;
        if (QMessageBox::question(this, "Удаление",
                QString("Удалить запись %1?").arg(idx.row() + 1)) != QMessageBox::Yes) return;
        if (!m_model.removeRecord(idx.row()))
            QMessageBox::warning(this, "Ошибка", m_doc.lastError());
        statusBar()->showMessage(QString("Записей: %1").arg(m_doc.recordCount()), 5000);
    });
    connect(actSaveAs, &QAction::triggered, this, [this] {
        if (!m_doc.isOpen()) return;
        QString p = QFileDialog::getSaveFileName(this, "Сохранить как", m_doc.path(), "DB files (*.db)");
        if (p.isEmpty()) return;
        if (!m_doc.saveAs(p)) QMessageBox::critical(this, "Ошибка", m_doc.lastError());
    });
    const QString last = readLastFile();
    if (!last.isEmpty() && QFile::exists(last)) openPath(last, false);
}

MainWindow::~MainWindow() { delete ui; }

QString MainWindow::sensorsPath() const {
    QDir dir(QCoreApplication::applicationDirPath());
    const auto entries = dir.entryList(QDir::Files);
    for (const QString &f : entries)
        if (f.compare("Sensors.DB", Qt::CaseInsensitive) == 0)
            return dir.absoluteFilePath(f);
    return QString();
}

void MainWindow::loadSensors(bool interactive) {
    const QString p = sensorsPath();
    if (p.isEmpty()) {
        m_sensors.clear();
        if (interactive)
            QMessageBox::information(this, "Словарь параметров",
                QString("Файл Sensors.DB не найден в папке программы:\n%1\n\n"
                        "Колонки будут показаны с исходными именами.")
                    .arg(QCoreApplication::applicationDirPath()));
        return;
    }
    QString err;
    if (!m_sensors.load(p, &err)) {
        m_sensors.clear();
        if (interactive)
            QMessageBox::warning(this, "Sensors.DB",
                QString("Не удалось прочитать %1:\n%2").arg(p, err));
        return;
    }
    statusBar()->showMessage(QString("Sensors.DB: %1 параметров (%2)")
                                 .arg(m_sensors.count()).arg(p), 5000);
}

void MainWindow::onOpen() {
    QString path = QFileDialog::getOpenFileName(this, "Открыть Paradox DB",
                                                QString(), "DB files (*.db *.DB)");
    if (path.isEmpty()) return;
    openPath(path, true);
}

bool MainWindow::openPath(const QString &path, bool interactive) {
    if (!m_doc.open(path)) {
        if (interactive) QMessageBox::critical(this, "Ошибка", m_doc.lastError());
        return false;
    }
    loadSensors(interactive);              // перечитываем при каждом открытии
    m_model.setSensors(&m_sensors);
    m_log->setDocument(&m_doc);
    m_log->setSensors(&m_sensors);
    m_log->setConfigPath(defaultNgcPath());   // текущая настройка колонок
    m_undo->clear();
    setWindowTitle(QString("NGCorector — %1 (%2 записей, %3 полей)%4")
                   .arg(path).arg(m_doc.recordCount()).arg(m_doc.fieldCount())
                   .arg(m_doc.isReadOnly() ? " [read-only]" : ""));
    if (m_doc.hasUnsupportedFields())
        statusBar()->showMessage("Есть BLOB/BCD/Bytes поля — редактирование отключено");
    persistLastFile(path);
    return true;
}


void MainWindow::onSave() {
    if (!m_doc.flushToDisk()) { QMessageBox::critical(this, "Ошибка", m_doc.lastError()); return; }
    m_doc.commitBackup();   // новая точка отката = уже сохранённое состояние
    statusBar()->showMessage("Изменения записаны в файл", 3000);
}

void MainWindow::onAddRecord() {
    if (!m_model.appendRecord()) QMessageBox::warning(this, "Ошибка", m_doc.lastError());
    statusBar()->showMessage(QString("Записей: %1").arg(m_doc.recordCount()), 5000);
}

void MainWindow::onUpdateUndoActions() {
    if (m_actUndo) m_actUndo->setEnabled(m_undo->canUndo());
    if (m_actRedo) m_actRedo->setEnabled(m_undo->canRedo());
}

void MainWindow::closeEvent(QCloseEvent *e) {
    if (m_doc.isOpen() && m_doc.hasUnsavedChanges()) {
        QMessageBox box(this);
        box.setWindowTitle(QStringLiteral("Изменения не сохранены"));
        box.setText(QStringLiteral("В этой сессии в файл были внесены изменения."));
        box.setInformativeText(QStringLiteral(
            "«Сохранить и выйти» — оставить правки в файле и закрыть программу.\n"
            "«Выйти без сохранения» — вернуть файл к исходному состоянию и закрыть программу.\n"
            "«Отмена» — продолжить работу."));
        QPushButton *bSave = box.addButton(QStringLiteral("Сохранить и выйти"), QMessageBox::AcceptRole);
        QPushButton *bNo   = box.addButton(QStringLiteral("Выйти без сохранения"), QMessageBox::DestructiveRole);
        box.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
        box.setDefaultButton(bSave);
        box.exec();
        const QAbstractButton *clicked = box.clickedButton();
        if (clicked == bNo) {
            if (m_doc.restoreFromBackup()) {
                m_model.refresh();
                m_undo->clear();
            }
            // не смогли восстановить — текущий файл не изменяем и просто закрываемся
        } else if (clicked == bSave) {
            if (!m_doc.flushToDisk()) {
                QMessageBox::critical(this, QStringLiteral("Ошибка"), m_doc.lastError());
                e->ignore(); return;   // запись не удалась — окно не закрываем
            }
            m_doc.commitBackup();      // точка отката = сохранённое состояние
        } else {
            e->ignore(); return;      // «Отмена» или окно закрыто крестиком
        }
    }
    if (m_doc.isOpen()) persistLastFile(m_doc.path());
    QMainWindow::closeEvent(e);
}

QString MainWindow::defaultNgcPath() const {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/default.ngc");
}

void MainWindow::persistLastFile(const QString &path) {
    QFile f(QCoreApplication::applicationDirPath() + QStringLiteral("/lastfile.txt"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(path.toUtf8());
        f.close();
    }
}

QString MainWindow::readLastFile() {
    QFile f(QCoreApplication::applicationDirPath() + QStringLiteral("/lastfile.txt"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll().trimmed());
}

int MainWindow::columnForGid(int gid) const {
    const QString want = QString::number(gid);
    const QString swant = QStringLiteral("S") + want;
    int fallback = -1;
    for (int i = 0; ; ++i) {
        const PxDocument::Field f = m_doc.field(i);
        if (f.name.isEmpty()) break;
        const QString nm = f.name.trimmed();
        if (nm.compare(swant, Qt::CaseInsensitive) == 0) return i;
        if (nm.compare(want, Qt::CaseInsensitive) == 0 && fallback < 0) fallback = i;
    }
    return fallback;
}

int MainWindow::despikeColumn(int col) {
    const int n = m_doc.recordCount();
    if (n < 9) return 0;
    QVector<double> v(n), med(n), out(n);
    QVector<char> isOut(n, 0);
    for (int r = 0; r < n; ++r) { v[r] = m_doc.value(r, col).toDouble(); out[r] = v[r]; }
    const int w = 4;          // полуокно: 9 отсчётов
    const double k = 4.0;     // порог в единицах MAD
    int flagged = 0, failed = 0, maxRow = -1; double maxDev = 0;
    QVector<double> win; win.reserve(2*w+1);
    for (int r = 0; r < n; ++r) {
        win.clear();
        const int a = qMax(0, r-w), b = qMin(n-1, r+w);
        for (int j = a; j <= b; ++j) win.append(v[j]);
        std::sort(win.begin(), win.end());
        const double m = win[win.size()/2];
        med[r] = m;
        QVector<double> dev(win.size());
        for (int j = 0; j < win.size(); ++j) dev[j] = qAbs(win[j]-m);
        std::sort(dev.begin(), dev.end());
        const double mad = dev[dev.size()/2] * 1.4826;
        const double tol = qMax(k*mad, 1e-9);
        const double dv = qAbs(v[r]-m);
        if (dv > tol) { isOut[r] = 1; ++flagged; }
        if (dv > maxDev) { maxDev = dv; maxRow = r; }
    }
    int changed = 0;
    int r = 0;
    while (r < n) {
        if (!isOut[r]) { ++r; continue; }
        const int s = r;
        while (r < n && isOut[r]) ++r;
        if (r - s <= 3) {                 // только кратковременные пики
            for (int j = s; j < r; ++j) out[j] = med[j];
        }
    }
    m_undo->beginGroup();
    for (int j = 0; j < n; ++j) {
        if (out[j] != v[j]) {
            // прямая запись через pxlib, минуя setValue
            const QVariant newVal(out[j]);
            if (m_doc.setValue(j, col, newVal, false)) {
                m_undo->pushChange(j, col, v[j], out[j]);
                ++changed;
            } else {
                ++failed;
                if (failed <= 3)
                    m_despikeLog << QStringLiteral("   ошибка на строке %1: %2").arg(j+1).arg(m_doc.lastError());
            }
        }
    }
    m_undo->endGroup();
    if (changed) m_doc.flushToDisk();
    m_despikeLog << QStringLiteral("%1: строк %2, флагов %3, замен %4, ошибок %5, макс.откл %6 (строка %7)")
                        .arg(m_doc.field(col).name).arg(n).arg(flagged).arg(changed).arg(failed)
                        .arg(maxDev, 0, 'g', 6).arg(maxRow + 1);
    if (failed)
        m_despikeLog << QStringLiteral("   ошибок %1, последняя: %2").arg(failed).arg(m_doc.lastError());
    return changed;
}

void MainWindow::cleanVolumeSpikes() {
    if (!m_doc.isOpen()) {
        QMessageBox::information(this, QStringLiteral("Чистка пиков"),
                                 QStringLiteral("Сначала откройте файл .db"));
        return;
    }
    QVector<int> cols;
    for (int gid = 711; gid <= 718; ++gid) {
        const int c = columnForGid(gid);
        if (c >= 0) cols.append(c);
    }
    if (cols.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Чистка пиков"),
            QStringLiteral("Не найдены колонки параметров 711-718 в открытой таблице."));
        return;
    }
    QString list;
    for (int c : cols) list += QStringLiteral("  %1 (колонка %2)\n").arg(m_doc.field(c).name).arg(c);
    if (QMessageBox::question(this, QStringLiteral("Чистка шума объёма"),
            QStringLiteral("Выполнить удаление кратковременных пиков\nпо параметрам объёма 711-718?\n\nНайдены колонки:\n%1").arg(list),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    int total = 0;
    for (int c : cols) total += despikeColumn(c);
    m_model.refresh();
    m_log->invalidateDataCache();
    statusBar()->showMessage(QStringLiteral("Удалено пиков: %1 (суммарный объём мерников не пересчитан)").arg(total), 15000);
    if (total > 0) {
        QMessageBox::information(this, QStringLiteral("Чистка пиков"),
            QStringLiteral("Удалено кратковременных пиков: %1\n\n"
                          "Внимание: суммарный объём мерников не пересчитан. "
                          "Используйте «Σ емкостей» для пересчёта.").arg(total));
    } else {
        QMessageBox::information(this, QStringLiteral("Чистка пиков"),
            QStringLiteral("Пики не найдены."));
    }
}
