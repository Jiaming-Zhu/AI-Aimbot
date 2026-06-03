#include "LogPanel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>

LogPanel::LogPanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *toolbar = new QHBoxLayout;
    m_filterCombo = new QComboBox;
    m_filterCombo->addItems({"全部", "仅发送", "仅接收", "仅错误"});
    toolbar->addWidget(m_filterCombo);

    auto *clearBtn = new QPushButton("清空");
    auto *exportBtn = new QPushButton("导出");
    connect(clearBtn, &QPushButton::clicked, this, &LogPanel::clearLog);
    connect(exportBtn, &QPushButton::clicked, this, &LogPanel::exportLog);
    toolbar->addWidget(clearBtn);
    toolbar->addWidget(exportBtn);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    m_table = new QTableWidget(0, 3);
    m_table->setHorizontalHeaderLabels({"时间", "方向", "内容"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(m_table);
}

void LogPanel::appendMessage(const MakcuMessage &msg)
{
    QString filter = m_filterCombo->currentText();
    if (filter == "仅发送" && !msg.isSend) return;
    if (filter == "仅接收" && msg.isSend) return;

    int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(msg.timestamp.toString("hh:mm:ss.zzz")));
    m_table->setItem(row, 1, new QTableWidgetItem(msg.isSend ? "TX" : "RX"));

    auto *contentItem = new QTableWidgetItem(msg.text);
    contentItem->setForeground(msg.isSend ? QColor(100, 149, 237) : QColor(0, 128, 0));
    m_table->setItem(row, 2, contentItem);

    if (m_autoScroll)
        m_table->scrollToBottom();

    while (m_table->rowCount() > 2000)
        m_table->removeRow(0);
}

void LogPanel::clearLog()
{
    m_table->setRowCount(0);
}

void LogPanel::exportLog()
{
    QString fileName = QFileDialog::getSaveFileName(this, "导出日志", "makcu_log.txt",
                                                     "Text Files (*.txt)");
    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        for (int i = 0; i < m_table->rowCount(); ++i) {
            stream << m_table->item(i, 0)->text() << "\t"
                   << m_table->item(i, 1)->text() << "\t"
                   << m_table->item(i, 2)->text() << "\n";
        }
    }
}
