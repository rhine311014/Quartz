#pragma once
#include "ElidedChip.h"   // 20260925 ZJH P1 复查 R5：底栏提示会让路
#include <QString>
#include <QWidget>

class QLabel;
class QTimer;

namespace quartz::ui {

// 20260907 ZJH 底栏（U1 设计 §6.1 五区布局之一，Task 4 里固定高 32）：四个计数 chip + 一条会自己清空的提示。
// 迁自 S1-b 那版运行画面窗口类状态栏那一套「记录 N | 丢帧 D | 上轮 M ms」+ showStickyHint，拆成独立控件后
// 语义不变，只是从"一整条状态栏字符串"变成"各自独立的 chip"——外层不用再自己拼格式，喂标量进来就好
class StatusFooter : public QWidget {
    Q_OBJECT
public:
    explicit StatusFooter(QWidget* pParent = nullptr);
    void setCounters(quint64 nPartNo, quint64 nOk, quint64 nNg, qint64 nCycleUs, quint64 nDropped);
    // 20260907 ZJH T5 终审 D4：冻结期间只有跨帧累计（OK/NG/丢帧）继续走，件号与节拍属于"这一帧"必须随图像
    // 一起冻住——RunWindow::onFlushed 的冻结分支改调这个只碰 OkNg/丢帧两个 chip 的窄接口，不再连带调
    // setCounters()（那会把件号/节拍两个 chip 也刷成新数据，与仍然冻结着的图像不同源）
    void setCumulative(quint64 nOk, quint64 nNg, quint64 nDropped);
    // 20260907 ZJH sticky 提示自清（从旧版 showStickyHint 迁入）：nMs 后自动清空；未到期前再次调用
    // 直接重新计时（QTimer::start() 对已在跑的定时器会先停后启，等价于把倒计时从头算起），不会叠出多个
    // 先后到期的回调互相打架
    void showHint(const QString& strText, int nMs);

private:
    QLabel* m_pPartChip    = nullptr;   // 件号 N
    QLabel* m_pOkNgChip    = nullptr;   // 本班 OK a / NG b
    QLabel* m_pCycleChip   = nullptr;   // 节拍 M ms
    QLabel* m_pDroppedChip = nullptr;   // 丢帧 D
    // 20260925 ZJH P1 复查 R5：由 QLabel 换成 ElidedChip。QLabel 的最小宽度就是整段文字的宽度，
    // 一条长提示（停用名单、缺省参数名单、相机插件的原始报文）会把全屏窗口撑出屏幕；
    // ElidedChip 窄了就省略，全文留在 tooltip
    ElidedChip* m_pHint    = nullptr;   // 临时提示：告警/超时这类一次性文案
    QTimer* m_pHintTimer   = nullptr;   // 单次定时器：到点清空 m_pHint，随 this 一起构造/销毁
};

}
