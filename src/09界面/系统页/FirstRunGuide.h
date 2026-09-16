#pragma once
// 20260916 ZJH M8-T5（缺口存档 U-10「首次运行新手引导」）：三步——选图像来源 → 选目的加工具 → 试跑看结果。
// 不是教程，是"第一次打开时告诉你三个入口在哪"的三页卡片；勾「下次不再显示」就记进 AppSettings。
// 页面内容是纯数据（firstRunPages），用例钉住三页都有标题与正文
#include <QDialog>
#include <QString>
#include <QVector>

class QLabel;
class QPushButton;
class QCheckBox;

namespace quartz::ui {

struct GuidePage {
    QString strTitle;
    QString strBody;
};

QVector<GuidePage> firstRunPages();   // 三页

class FirstRunGuide : public QDialog {
    Q_OBJECT
public:
    explicit FirstRunGuide(QWidget* pParent = nullptr);
    static bool shouldShow();   // AppSettings::firstRunDone 为假时显示

protected:
    void accept() override;     // 「完成」：勾了「下次不再显示」就记下

private:
    void showPage(int nIndex);

    QVector<GuidePage> m_vecPages;
    int                m_nPage = 0;
    QLabel*            m_pTitle = nullptr;
    QLabel*            m_pBody = nullptr;
    QLabel*            m_pStep = nullptr;
    QPushButton*       m_pPrev = nullptr;
    QPushButton*       m_pNext = nullptr;
    QCheckBox*         m_pDontShow = nullptr;
};

}
