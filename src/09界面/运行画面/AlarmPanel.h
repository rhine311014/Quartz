#pragma once
// 20260915 ZJH M3-T5（报警 O-08 / 面板 U-12）：报警面板——AlarmCenter 台账的表 + 确认。上面一行「未确认 N」与
// 「全部确认」；下面每行：时间 / 级别 / 来源 / 内容 / 「确认」。未确认的行按级别着色（错误红、警告强调色），
// 确认过的变次要色留在表里（现场要知道它发生过）。只摆与转发：台账与规则都在 AlarmCenter
#include "AlarmCenter.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QShowEvent;
class QTableWidget;
class QTimer;

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

class AlarmPanel : public QWidget {
    Q_OBJECT
public:
    explicit AlarmPanel(QWidget* pParent = nullptr);
    void setCenter(AlarmCenter* pCenter);   // 不拥有；订阅它的 changed 整表重摆

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20260915 ZJH 隐藏期间攒下的变化，露面时补摆一次

private:
    // 20260915 ZJH 真机 12 工位复现：每条 changed 都整表重摆会把主线程吃死。改成合并——200 ms 内多少条 changed 都只重摆一次；
    // 面板没上屏（布局里缺省隐藏）时只记脏不摆
    void scheduleRebuild();
    void rebuild();

    AlarmCenter*  m_pCenter = nullptr;
    QLabel*       m_pCount = nullptr;
    QPushButton*  m_pAckAll = nullptr;
    QTableWidget* m_pTable = nullptr;
    EmptyState*   m_pEmpty = nullptr;          // 20261028 ZJH P3-g：没有报警时代替表格
    QTimer*       m_pRebuildTimer = nullptr;   // 20260915 ZJH 合并重摆
    bool          m_bDirty = false;
};

}
