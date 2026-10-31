#pragma once
#include "FooterText.h"   // 20260925 ZJH B3：CommChip
#include "ElidedChip.h"   // 20260925 ZJH P1 复查 R5：底栏提示会让路
#include "PersistFooter.h"   // 20260927 ZJH ① 结果落库：PersistChip
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>   // 20261025 ZJH P2-b2：提示后面那颗按钮按下去做的事

class QLabel;           // 20261031 ZJH 前向声明：计数与提示的文字标签
class QPushButton;      // 20261031 ZJH 前向声明：提示后面那颗按钮
class QTimer;           // 20261031 ZJH 前向声明：提示与判异格到点自清用的定时器

namespace quartz::ui {

// 20260907 ZJH 底栏（U1 设计 §6.1 五区布局之一，Task 4 里固定高 32）：四个计数 chip + 一条会自己清空的提示。
// 迁自 S1-b 那版运行画面窗口类状态栏那一套「记录 N | 丢帧 D | 上轮 M ms」+ showStickyHint，拆成独立控件后
// 语义不变，只是从"一整条状态栏字符串"变成"各自独立的 chip"——外层不用再自己拼格式，喂标量进来就好
class StatusFooter : public QWidget {
    Q_OBJECT
public:
    explicit StatusFooter(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建计数 chip 与提示区
    void setCounters(quint64 nPartNo, quint64 nOk, quint64 nNg, qint64 nCycleUs, quint64 nDropped);  // 20261031 ZJH 一次刷新全部计数：件号、OK、NG、节拍、丢帧
    // 20260907 ZJH T5 终审 D4：冻结期间只有跨帧累计（OK/NG/丢帧）继续走，件号与节拍属于"这一帧"必须随图像
    // 一起冻住——RunWindow::onFlushed 的冻结分支改调这个只碰 OkNg/丢帧两个 chip 的窄接口，不再连带调
    // setCounters()（那会把件号/节拍两个 chip 也刷成新数据，与仍然冻结着的图像不同源）
    void setCumulative(quint64 nOk, quint64 nNg, quint64 nDropped);
    // 20260907 ZJH sticky 提示自清（从旧版 showStickyHint 迁入）：nMs 后自动清空；未到期前再次调用
    // 直接重新计时（QTimer::start() 对已在跑的定时器会先停后启，等价于把倒计时从头算起），不会叠出多个
    // 先后到期的回调互相打架
    // 20260925 ZJH P3 复查 R9：nMs <= 0 = 常驻，直到下一句提示替掉它（原先 0 交给单发定时器，下一轮事件就清空，
    // 「常驻」的几处——件号错位、闲置降权的原因——实际一闪而过）
    void showHint(const QString& strText, int nMs);
    // 20261025 ZJH P2-b2（设计 P2b-7）：提示后面带一颗按钮（「撤销这一步」）。按一次就藏起；提示被换掉、到点清空、clearHintIf 清掉时一起藏
    void showHintAction(const QString& strText, int nMs, const QString& strAction, std::function<void()> fnAction);
    QPushButton* hintActionButton() const { return m_pHintAction; }   // 20261025 ZJH 用例：那颗按钮（露没露、字、点）
    QString hintText() const;   // 20261011 ZJH Q2c 评审 F18：此刻的提示（用例看）
    // 20260925 ZJH P3 复查 R9：当前那句以 strPrefix 开头才清掉（收尾自己那句常驻提示，不误擦别人后写的）
    void clearHintIf(const QString& strPrefix);
    // 20260925 ZJH A8：右端三格健康读数（已运行 / 内存 / 时钟），由宿主每秒喂一次。
    // strMemTip = 内存那一格的悬停提示（峰值、本机可用），宿主拼好传进来——本控件不碰系统调用
    void setHealth(qint64 nUptimeSecs, quint64 nPrivateBytes, const QString& strMemTip, const QString& strClock);
    // 20260925 ZJH A8（规格 #14 挪来）：「停用 N」。lstNames 空 = 藏起来；悬停提示列出全部「工位 · 节点」
    void setDisabledNodes(const QStringList& lstNames);
    // 20260925 ZJH B3：通信那一格（CommChip 由纯函数 commChipOf 拼好传进来）
    void setCommChip(const CommChip& chip);
    // 20260927 ZJH ① 结果落库与按条件存图（修订 v2 R25）：「存图」那一格（PersistChip 由纯函数 persistChipOf 拼好传进来）；
    // 点它发 persistChipClicked（宿主开存储设置，过权限门）
    void setPersistChip(const PersistChip& chip);
    // 20261028 ZJH P3-c（设计 §3）：相机来源 / 链路（「文件回放（不开相机）」「相机 B 离线」）从顶栏挪到底栏最左。
    // 不 ok 时红字；没收到过任何相机事件时显示「相机 —」（同原来顶栏那颗的约定）
    void setCameraLink(const QString& strText, bool bOk);
    QString cameraText() const;   // 20261028 ZJH 用例：此刻的相机格文字
    // 20261028 ZJH P3-c：SPC 判异提示（原来在顶栏停 8 秒）——走底栏的提示格，同样 8 秒自己消失、不弹框不打断
    void showSpcHint(const QString& strText);
    QString spcText() const;   // 20261028 ZJH 评审：用例看 SPC 格此刻的文字（藏着交回空）

signals:
    void persistChipClicked();   // 20260927 ZJH ① 点了底栏「存图」格

protected:
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;   // 20260927 ZJH ① 「存图」格的点击（ElidedChip 自己不发 clicked）

private:
    QLabel* m_pPartChip    = nullptr;   // 件号 N
    QLabel* m_pOkNgChip    = nullptr;   // 本班 OK a / NG b
    QLabel* m_pCycleChip   = nullptr;   // 节拍 M ms
    QLabel* m_pDroppedChip = nullptr;   // 丢帧 D
    QLabel* m_pDisabledChip = nullptr;  // 20260925 ZJH A8：停用 N（没有停用的时候藏起来）
    // 20260925 ZJH B3：通信 2/2 或「PLC1 断开 03:12」（方案里没通道时藏起来）。
    // 20260925 ZJH P3 复查 R9：会让路的标签——里面带用户起的通道名，长度不可控，普通 QLabel 会把主窗口撑出屏幕
    ElidedChip* m_pCommChip = nullptr;
    // 20260927 ZJH ① 结果落库：存图 只存 NG · 余 612 GB /「存图被拒 37」/「存图已停：配额满」。会让路（数据根原因可能很长）
    ElidedChip* m_pPersistChip = nullptr;
    ElidedChip* m_pCameraChip = nullptr;   // 20261028 ZJH P3-c：相机来源 / 链路（底栏最左，左边挂胶片图标）
    bool m_bCameraOk = true;               // 20261028 ZJH 评审 P3-bcd 重要 2：记下好坏，切主题时按新令牌重设红字
    void refreshCameraChip();              // 20261028 ZJH 按 m_bCameraOk 与当前令牌摆相机格
    // 20261028 ZJH 评审 P3-bcd 重要 4：SPC 判异单独一格（原来挤占提示格：按件触发会顶掉相机重连 / 看门狗告警、丢掉「撤销这一步」按钮）
    ElidedChip* m_pSpcChip = nullptr;
    QTimer* m_pSpcTimer = nullptr;         // 20261028 ZJH 8 秒后藏起（成员定时器：连来两条时最后一条停满 8 秒）
    QLabel* m_pUptimeChip  = nullptr;   // 20260925 ZJH A8：已运行 3天04时
    QLabel* m_pMemChip     = nullptr;   // 20260925 ZJH A8：内存 1.24 GB（私有提交，判泄漏看它）
    QLabel* m_pClockChip   = nullptr;   // 20260925 ZJH A8：时钟 HH:mm:ss（全屏盖住了任务栏；每秒走一格也证明界面没卡死）
    // 20260925 ZJH P1 复查 R5：由 QLabel 换成 ElidedChip。QLabel 的最小宽度就是整段文字的宽度，
    // 一条长提示（停用名单、缺省参数名单、相机插件的原始报文）会把全屏窗口撑出屏幕；
    // ElidedChip 窄了就省略，全文留在 tooltip
    ElidedChip* m_pHint    = nullptr;   // 临时提示：告警/超时这类一次性文案
    QTimer* m_pHintTimer   = nullptr;   // 单次定时器：到点清空 m_pHint，随 this 一起构造/销毁
    QPushButton* m_pHintAction = nullptr;   // 20261025 ZJH P2-b2：提示后面的动作按钮（缺省藏）
    std::function<void()> m_fnHintAction;   // 20261025 ZJH P2-b2：按下去做的事
    void dropHintAction();                  // 20261025 ZJH P2-b2：藏起按钮、丢掉动作
};

}
