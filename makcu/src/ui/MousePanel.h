#pragma once
#include <QWidget>
#include <QComboBox>

class MousePanel : public QWidget {
    Q_OBJECT
public:
    explicit MousePanel(QWidget *parent = nullptr);
    int stepSize() const;

private:
    QComboBox *m_stepCombo;
};
