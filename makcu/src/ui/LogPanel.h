#pragma once
#include <QWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QPushButton>
#include "Common.h"

class LogPanel : public QWidget {
    Q_OBJECT
public:
    explicit LogPanel(QWidget *parent = nullptr);

public slots:
    void appendMessage(const MakcuMessage &msg);

private:
    void clearLog();
    void exportLog();

    QTableWidget *m_table;
    QComboBox *m_filterCombo;
    bool m_autoScroll = true;
};
