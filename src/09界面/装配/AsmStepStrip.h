#pragma once
// ============================================================================
// 20261103 ZJH P5 对位工位调机的六步步骤条：拍照位置 › 标定 › 产品 Mark › 闭环试对 › PLC 指令 › 运行，右边一句「下一步：…」。
// 照原型「从零调试主线」的进度条：做完的打勾（绿）、有一项不对的标黄、当前这一步按下；每一步随时能点（不按顺序锁）。
// 本类不判断业务——状态与那句话全由 AsmSteps 的纯函数算，这里只画与发点击（同 SetupNavigator 的分层）
// ============================================================================
#include "AsmSteps.h"   // AsmStep / AsmStepFacts

#include <QVector>
#include <QWidget>

class QPushButton;   // 20261103 ZJH 步骤签（只用指针）

namespace quartz::ui {

class ElidedChip;   // 20261103 ZJH 「下一步」那句（会让路，不撑宽）

// 20261103 ZJH 六步步骤条
class AsmStepStrip : public QWidget {
    Q_OBJECT
public:
    explicit AsmStepStrip(QWidget* pParent = nullptr);   // 20261103 ZJH 建六颗步骤签与「下一步」那句
    // 20261103 ZJH 全量快照：每次给的都是全部事实（没有增量接口，就不会「只更新了一半」）
    void setFacts(const AsmStepFacts& facts);
    const AsmStepFacts& facts() const { return m_facts; }   // 20261103 ZJH 此刻的事实
    // 20261103 ZJH 程序化选中某一步（不回发 stepClicked：界面同步自己与用户点了要分得开）
    void setCurrent(AsmStep eStep);
    AsmStep current() const { return m_eCurrent; }   // 20261103 ZJH 此刻按下的那一步

    // ---- 20261103 ZJH 用例口子（与用户点同一条路）----
    bool pressStep(AsmStep eStep);                  // 点一颗步骤签（越界 = 假）
    AsmStepState chipState(AsmStep eStep) const;    // 那颗签此刻画成什么状态
    QString chipTip(AsmStep eStep) const;           // 那颗签的悬停（这一步的那句话）
    QString nextText() const;                       // 右边「下一步：…」的全文
    QPushButton* chip(AsmStep eStep) const;         // 那颗签本身（越界 = 空）

signals:
    void stepClicked(AsmStep eStep);   // 20261103 ZJH 用户真的点了某一步（程序化 setCurrent 不发）

private:
    void sync();   // 20261103 ZJH 按事实与当前步重画六颗签与那句话

    QVector<QPushButton*> m_vecChip;          // 20261103 ZJH 六颗签，下标 = AsmStep 的数字值
    ElidedChip* m_pNext = nullptr;            // 20261103 ZJH 「下一步：…」
    AsmStepFacts m_facts;                     // 20261103 ZJH 此刻的事实
    AsmStep m_eCurrent = AsmStep::Shots;      // 20261103 ZJH 此刻按下的那一步
};

}  // namespace quartz::ui
