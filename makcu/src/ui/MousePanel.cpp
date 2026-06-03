#include "MousePanel.h"
#include <QVBoxLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QLabel>

MousePanel::MousePanel(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);

    auto *stepGroup = new QGroupBox("移动设置");
    auto *stepLayout = new QGridLayout(stepGroup);
    stepLayout->addWidget(new QLabel("步长:"), 0, 0);
    m_stepCombo = new QComboBox;
    m_stepCombo->addItems({"1", "5", "10", "20", "50", "100"});
    m_stepCombo->setCurrentIndex(2);
    stepLayout->addWidget(m_stepCombo, 0, 1);
    layout->addWidget(stepGroup);

    auto *keyGroup = new QGroupBox("快捷键");
    auto *keyLayout = new QGridLayout(keyGroup);
    keyLayout->addWidget(new QLabel("\u2191\u2193\u2190\u2192"), 0, 0);
    keyLayout->addWidget(new QLabel("移动鼠标 (\u00B1步长)"), 0, 1);
    keyLayout->addWidget(new QLabel("F1 ~ F5"), 1, 0);
    keyLayout->addWidget(new QLabel("左/右/中/侧1/侧2 按下/释放"), 1, 1);
    keyLayout->addWidget(new QLabel("Shift+F1~F5"), 2, 0);
    keyLayout->addWidget(new QLabel("左/右/中/侧1/侧2 点击"), 2, 1);
    keyLayout->addWidget(new QLabel("Ctrl+\u2191/\u2193"), 3, 0);
    keyLayout->addWidget(new QLabel("滚轮上/下"), 3, 1);
    keyLayout->addWidget(new QLabel("Ctrl+G"), 4, 0);
    keyLayout->addWidget(new QLabel("获取当前位置"), 4, 1);
    layout->addWidget(keyGroup);

    layout->addStretch();
}

int MousePanel::stepSize() const { return m_stepCombo->currentText().toInt(); }
