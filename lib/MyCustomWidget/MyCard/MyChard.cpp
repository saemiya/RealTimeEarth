#include "MyChard.h"
#include <QGridLayout>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>

#pragma execution_character_set("utf-8")

MyChard::MyChard(const QString &title, const QStringList &labels, QWidget *parent)
    : QWidget(parent)
{
    this->setAttribute(Qt::WA_StyledBackground, true);

    QGridLayout *layout = new QGridLayout(this);
    layout->setSpacing(12);
    layout->setContentsMargins(20, 15, 20, 20);
    layout->setColumnStretch(1, 1);

    // ===== 1. 标题居中 =====
    m_title = new QLabel(title);
    m_title->setAlignment(Qt::AlignCenter);
    QFont titleFont("Microsoft YaHei", 16, QFont::Bold);
    m_title->setFont(titleFont);
    m_title->setStyleSheet("color: #2c3e50; margin-bottom: 8px;");
    layout->addWidget(m_title, 0, 0, 1, 2);

    // ===== 2. 计算 Label 宽度 =====
    int maxWidth = 0;
    QFont labelFont("Microsoft YaHei", 12);
    QFontMetrics fm(labelFont);
    for (const QString &text : labels) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 11, 0)
        maxWidth = qMax(maxWidth, fm.horizontalAdvance(text));
#else
        maxWidth = qMax(maxWidth, fm.width(text));
#endif
    }
    maxWidth += 15;

    // ===== 3. 循环生成每一行，设置居中 =====
    for(int i = 0; i < labels.size(); ++i)
    {
        // 标签居中
        QLabel *lab = new QLabel(labels[i]);
        lab->setMinimumWidth(maxWidth);
        lab->setFont(labelFont);
        lab->setAlignment(Qt::AlignCenter); // 修改点：从 AlignRight 改为 AlignCenter
        lab->setStyleSheet("color: #5a6a7a; font-weight: 500;");

        // 输入框文字居中
        QLineEdit *edit = new QLineEdit;
        edit->setReadOnly(true);
        edit->setFixedHeight(32);
        edit->setPlaceholderText("---");
        edit->setAlignment(Qt::AlignCenter); // 修改点：设置输入框内部文字居中

        edit->setStyleSheet(R"(
            QLineEdit {
                border: 1px solid #e0e6ed;
                border-radius: 6px;
                padding: 0 10px;
                background: #ffffff;
                color: #34495e;
                selection-background-color: #409eff;
            }
            QLineEdit:hover {
                border: 1px solid #c0c4cc;
                background: #fbfcfe;
            }
        )");

        layout->addWidget(lab, i + 1, 0);
        layout->addWidget(edit, i + 1, 1);

        m_labels.append(lab);
        m_edits.append(edit);
    }

    // ===== 4. 整体外观 =====
    this->setStyleSheet(R"(
        MyChard {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #f8f9fb);
            border: 1px solid #ebeef5;
            border-radius: 12px;
        }
    )");

    // ===== 5. 阴影效果 =====
    QGraphicsDropShadowEffect *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(15);
    shadow->setColor(QColor(0, 0, 0, 35));
    shadow->setOffset(0, 4);
    this->setGraphicsEffect(shadow);
}

void MyChard::setText(int row, const QString &text)
{
    if(row < 0 || row >= m_edits.size()) return;
    m_edits[row]->setText(text);
}

void MyChard::appendText(int row, const QString &text)
{
    if(row < 0 || row >= m_edits.size()) return;
    QString old = m_edits[row]->text();
    m_edits[row]->setText(old.isEmpty() ? text : old + " | " + text);
}

void MyChard::clear()
{
    for(auto e : m_edits) e->clear();
}

int MyChard::count() const
{
    return m_edits.size();
}
