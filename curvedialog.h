#pragma once
#include <QDialog>
#include "logconfig.h"
class QComboBox; class QDoubleSpinBox; class QPushButton;
class PxDocument;

class SensorsDictionary;

class CurveDialog : public QDialog {
    Q_OBJECT
public:
    CurveDialog(PxDocument *doc, const CurveConfig &cfg,
                const SensorsDictionary *sensors = nullptr, QWidget *parent = nullptr);
    CurveConfig config() const;
private:
    PxDocument *m_doc;
    const SensorsDictionary *m_sensors;
    QComboBox *m_col;
    QDoubleSpinBox *m_min, *m_max, *m_width;
    QPushButton *m_colorBtn;
    QColor m_color;
};
