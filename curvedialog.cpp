#include "curvedialog.h"
#include "pxdocument.h"
#include "sensorsdictionary.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QColorDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <QRegularExpression>

CurveDialog::CurveDialog(PxDocument *doc, const CurveConfig &cfg,
                         const SensorsDictionary *sensors, QWidget *parent)
    : QDialog(parent), m_doc(doc), m_sensors(sensors), m_color(cfg.color)
{
    setWindowTitle("Настройка параметра");
    auto *form = new QFormLayout(this);

    m_col = new QComboBox(this);
    for (int i = 0; i < doc->fieldCount(); ++i) {
        const auto f = doc->field(i);
        if (!PxDocument::isEditableType(f.type)) continue;   // только числовые
        QString label = f.name;
        if (m_sensors && m_sensors->isLoaded()) {
            static const QRegularExpression re(QStringLiteral("^([A-Za-z]*)(\\d+)$"));
            auto m = re.match(f.name);
            if (m.hasMatch()) {
                const int gid = m.captured(2).toInt();
                if (m_sensors->contains(gid)) {
                    const auto inf = m_sensors->info(gid);
                    if (!inf.fullName.isEmpty()) {
                        label += QStringLiteral(" — ") + inf.fullName;
                        if (!inf.units.isEmpty()) label += QStringLiteral(", ") + inf.units;
                    }
                }
            }
        }
        m_col->addItem(QString("%1 [%2]").arg(label).arg(PxDocument::typeName(f.type)), i);
    }
    for (int i = 0; i < m_col->count(); ++i)
        if (m_col->itemData(i).toInt() == cfg.column) { m_col->setCurrentIndex(i); break; }
    form->addRow("Колонка:", m_col);

    m_min = new QDoubleSpinBox(this); m_min->setRange(-1e12, 1e12); m_min->setDecimals(6);
    m_max = new QDoubleSpinBox(this); m_max->setRange(-1e12, 1e12); m_max->setDecimals(6);
    m_min->setKeyboardTracking(false);
    m_max->setKeyboardTracking(false);
    m_min->setValue(cfg.min); m_max->setValue(cfg.max);
    form->addRow("Мин:", m_min);
    form->addRow("Макс:", m_max);

    auto *autoBtn = new QPushButton("Авто диапазон (по всем записям)", this);
    form->addRow(autoBtn);

    m_colorBtn = new QPushButton(this);
    m_colorBtn->setStyleSheet(QString("background:%1").arg(m_color.name()));
    form->addRow("Цвет:", m_colorBtn);

    m_width = new QDoubleSpinBox(this); m_width->setRange(0.5, 10); m_width->setSingleStep(0.5);
    m_width->setValue(cfg.width);
    form->addRow("Толщина:", m_width);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(autoBtn, &QPushButton::clicked, this, [this] {
        double mn = 0, mx = 1;
        if (m_doc->columnStats(m_col->currentData().toInt(), &mn, &mx, 5)) {
            if (mn == mx) { mn -= 1; mx += 1; }
            m_min->setValue(mn); m_max->setValue(mx);
        }
    });
    connect(m_colorBtn, &QPushButton::clicked, this, [this] {
        QColor c = QColorDialog::getColor(m_color, this, "Цвет кривой");
        if (c.isValid()) { m_color = c; m_colorBtn->setStyleSheet(QString("background:%1").arg(c.name())); }
    });
}

CurveConfig CurveDialog::config() const {
    CurveConfig c;
    c.column = m_col->currentData().toInt();
    c.min = m_min->value();
    c.max = m_max->value();
    c.color = m_color;
    c.width = m_width->value();
    return c;
}
