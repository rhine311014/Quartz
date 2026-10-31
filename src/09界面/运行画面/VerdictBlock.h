#pragma once
#include <QPointer>
#include <QWidget>

namespace quartz::ui {

// 20260907 ZJH 判定块（U1 设计 §6.1 右栏顶部）：自绘一块圆角色块，正中大字「OK/NG/--」是操作员离屏幕最远时
// 第一眼要看懂的信息，下面一行小字给件号与耗时这类次要细节。不认识 RecordView，外层（RunWindow）从记录里
// 摘出 bOk/nPartNo/nCycleUs 三个标量喂给 setVerdict——本控件只管怎么画，不管这一条判定从哪来
class VerdictBlock : public QWidget {
    Q_OBJECT
public:
    // 20260907 ZJH None：有记录但这个工位没有判定节点（没有 abi::kFieldOk 的来源），显示上与 Idle 同为灰底「--」，
    // 但小字不同——None 仍然是"跑着但答不出合格与否"，小字照常显示件号/耗时；Idle 是"根本没在跑"，小字是「已停止」
    enum class Verdict { None, Ok, Ng };

    explicit VerdictBlock(QWidget* pParent = nullptr);              // 20261031 ZJH 构造：订阅主题变化，深浅切换时重画
    void setVerdict(Verdict v, quint64 nPartNo, qint64 nCycleUs);   // None 显示「--」灰底（20261028 ZJH P3-g：改成同待机的安静样式——面板底描边、次要字色）
    void setIdle();                                                 // 已停止：灰底「--」，小字「已停止」（20261028 ZJH P3-g：改成面板底描边「待机」+「启动后显示本件判定」）
    QSize sizeHint() const override;                                // 高 160；宽度只是个建议值，外层布局通常会横向撑满
    bool  isIdle() const { return m_bIdle; }                        // 20261015 ZJH 用例：此刻是不是「已停止」
    // ---- 20261021 ZJH Q17-P3（设计 R3）：调机态的判定块挪进编辑器顶栏右侧——一行小块（OK / NG 色块 + 件号 · 耗时）----
    void setCompact(bool bCompact);              // 一行小块（顶栏 44 px 高放得下）
    bool compact() const { return m_bCompact; }  // 20261031 ZJH 此刻是不是一行小块
    void setMirror(VerdictBlock* pMirror);       // 每次 setVerdict / setIdle 原样转给它（与本块同源：喂一处、两处一样）；挂上时先抄一遍此刻的样子
    QString bigText() const;                     // 大字（OK / NG / --；用例看）
    QString smallText() const;                   // 小字（件号 · 耗时 / 已停止；用例看）
    QSize minimumSizeHint() const override;      // 小块 = 放下大字与小字的宽；大块照旧（不设下限）

protected:
    void paintEvent(QPaintEvent*) override;   // 20260907 ZJH 自绘：字号 tokens().nVerdictFontPt，底色跟结果，订阅 Theme::changed 重绘

private:
    Verdict  m_verdict = Verdict::None;   // 20260907 ZJH 缺省 None：构造完、第一条记录到达前就是"有面板但没结果"的状态
    quint64  m_nPartNo = 0;               // 20261031 ZJH 小字里显示的件号
    qint64   m_nCycleUs = 0;    // 20261031 ZJH 小字里显示的耗时（微秒）
    bool     m_bIdle = false;   // 20260907 ZJH true = setIdle() 之后、下一次 setVerdict() 之前；决定小字走"已停止"还是"件号/耗时"这条支路
    bool     m_bCompact = false;               // 20261021 ZJH Q17-P3：一行小块
    QPointer<VerdictBlock> m_pMirror;          // 20261021 ZJH Q17-P3：镜像（顶栏小块；没挂 = 空）
    QSize compactSize() const;                 // 20261021 ZJH 小块要的尺寸（按此刻的字）
    int compactPillWidth() const;              // 20261028 ZJH P3-g：小块左边色块的宽（「NG」黑体与「待机」常规里宽的那个 + 留白）
};

}
