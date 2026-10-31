#pragma once
// 20260916 ZJH M8-T5（缺口存档 U-10「首次运行新手引导」）：三步——选图像来源 → 选目的加工具 → 试跑看结果。
// 不是教程，是"第一次打开时告诉你三个入口在哪"的三页卡片；勾「下次不再显示」就记进 AppSettings。
// 页面内容是纯数据（firstRunPages），用例钉住三页都有标题与正文
#include <QDialog>
#include <QString>
#include <QVector>

class QLabel;  // 20261031 ZJH 前置声明：标签
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QCheckBox;    // 20261031 ZJH 前置声明：勾选框

namespace quartz::ui {

// 20261031 ZJH 引导的一页：标题加正文
struct GuidePage {
    QString strTitle;  // 20261031 ZJH 本页标题，如「① 选图像来源」
    QString strBody;   // 20261031 ZJH 本页正文，可含换行
};

QVector<GuidePage> firstRunPages();   // 三页

// 20261031 ZJH 首次运行引导框：三页卡片，上一步、下一步、跳过，末页「完成」
class FirstRunGuide : public QDialog {
    Q_OBJECT
public:
    explicit FirstRunGuide(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：装上三页内容，停在第一页
    static bool shouldShow();   // AppSettings::firstRunDone 为假时显示

protected:
    void accept() override;     // 「完成」：勾了「下次不再显示」就记下

private:
    void showPage(int nIndex);  // 20261031 ZJH 切到第 nIndex 页（越界会被夹回范围内）并刷新文字与按钮

    QVector<GuidePage> m_vecPages;  // 20261031 ZJH 三页内容，构造时取自「firstRunPages」
    int                m_nPage = 0;  // 20261031 ZJH 当前停在第几页，从 0 起
    QLabel*            m_pTitle = nullptr;  // 20261031 ZJH 本页标题
    QLabel*            m_pBody = nullptr;   // 20261031 ZJH 本页正文
    QLabel*            m_pStep = nullptr;   // 20261031 ZJH 顶上的「第 N / M 步」
    QPushButton*       m_pPrev = nullptr;   // 20261031 ZJH 「上一步」按钮（第一页时禁用）
    QPushButton*       m_pNext = nullptr;   // 20261031 ZJH 「下一步」按钮（末页时字变成「完成」）
    QCheckBox*         m_pDontShow = nullptr;  // 20261031 ZJH 「下次启动不再显示」勾选框
};

}
