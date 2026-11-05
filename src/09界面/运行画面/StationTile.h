#pragma once
#include "VerdictBlock.h"   // 20260907 ZJH 只借用 VerdictBlock::Verdict 这一个枚举类型做迷你判定块的入参，不持有 VerdictBlock 实例
#include "ImageViewPort.h"  // 20260913 ZJH H1 P3：格内视图改由窄接口持有，两个引擎都能装
#include "ElidedChip.h"     // 20260929 ZJH 工位格读数：状态条上会让路的读数胶囊（QPointer 成员要完整类型）
#include <QPointer>
#include <QString>
#include <QWidget>
#include <memory>

class QContextMenuEvent;   // 20260915 ZJH M8-T3 第二刀：右键菜单
class QLabel;              // 20261031 ZJH 前向声明：件号与迷你判定块的标签

class QToolButton;   // 20261011 ZJH Q3-T6「改模板」

namespace quartz::ui {

// 20260907 ZJH U1-c Task 2（简报 §Produces，设计 §2.1/§6.1）：多工位网格里的一格——顶部 22px 状态条
// （工位名·触发模式 / 件号 / 迷你判定块）+ 内嵌 HalconView。HalconView 是 WA_NativeWindow 的原生子窗口
// （见 HalconView.h 类注释），Qt 子部件叠在它上面画不出来、它也会吃掉自己矩形范围内的鼠标事件，本类的
// 两个应对：① 状态条与选中外框只占用 HalconView 之外的区域（构造函数 setContentsMargins(2,0,2,2) 内缩
// 出这圈空间，paintEvent 画的外框永远落在这圈空间里，不会被原生窗口盖住）；② 在 HalconView 上装
// eventFilter 补一份点击/双击转发（HalconView 自己的 mousePressEvent 不会把事件转发给父部件）
// 20260929 ZJH 工位格读数：状态条件号左边多一块读数胶囊（鼠标停在图上才显示），内容由视图经 ImageViewPort::setReadoutSink 送来
class StationTile : public QWidget {
    Q_OBJECT
public:
    explicit StationTile(const QString& strStation, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建状态条与格内视图，一格终生对应这个工位名

    QString station() const { return m_strStation; }  // 20261031 ZJH 这一格对应的工位名
    // 20260913 ZJH H1 P3：返回窄接口而不是具体类型。格内装哪个引擎由 AppSettings 的 view/engine 决定
    // （缺省 halcon），调用方只用得到接口上那七件事，不需要也不应该知道背后是谁
    ImageViewPort* view() { return m_pPort.get(); }
    void setHeader(const QString& strTriggerText);      // 顶部条「工位名 · 触发模式」
    // 20261026 ZJH P2-e2b：标题条整句（装配按相机合格的格子：「装配 · 相机 · 位置（目标 1 · Mark）· 触发」随来的那一帧换）
    void setTitle(const QString& strTitle);
    QString title() const;                               // 20261026 ZJH 标题条此刻的全文（用例看）
    void setPartNo(quint64 nPartNo);                    // 0 显示「—」（与 VerdictBlock 件号 0 的既有约定一致）
    QString partNoText() const;                         // 20261019 ZJH 件号那一格此刻的字（用例核喂没喂到，评审 A-M12）
    void setVerdict(VerdictBlock::Verdict verdict);      // 迷你判定块：Ok 绿 / Ng 红 / None「--」灰（colorTextDim 底）
    void setSelected(bool bSelected);                    // 2 px colorSelected 外框，否则 1 px colorBorder
    // 20261011 ZJH Q3-T6 现场改模板：标题条右侧一颗「改模板」（QToolButton，没有 80 px 下限）；这个工位有模板条目时宿主让它露
    void setTemplateButtonVisible(bool bVisible);
    bool templateButtonVisible() const;                  // 20261031 ZJH 「改模板」此刻露没露面
    QToolButton* templateButton() const { return m_pBtnTpl; }  // 20261031 ZJH 用例入口：「改模板」按钮

signals:
    void clicked(const QString& strStation);           // 20261031 ZJH 单击这一格时发，带工位名
    void doubleClicked(const QString& strStation);     // 20261031 ZJH 双击这一格时发，带工位名（外层据此放大 / 还原）
    void popOutRequested(const QString& strStation);   // 20260915 ZJH M8-T3 第二刀（U-15）：右键菜单「弹出到独立窗口」
    void templateEditRequested(const QString& strStation);   // 20261011 ZJH Q3-T6 点了「改模板」

protected:
    void paintEvent(QPaintEvent* pEvent) override;                 // 自绘整格底色 + 外框
    void mousePressEvent(QMouseEvent* pEvent) override;            // 顶部条/留边区域的点击（HalconView 区域走 eventFilter）
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;    // 20261031 ZJH 顶部条 / 留边区域的双击（视图区域走事件过滤）
    void contextMenuEvent(QContextMenuEvent* pEvent) override;   // 20260915 ZJH 顶部条/留边的右键（原生视图区域吃掉自己的右键，不经这里）
    bool eventFilter(QObject* pObj, QEvent* pEvent) override;      // 捕获 m_pView 的 MouseButtonPress/DblClick

private:
    void refreshHeaderColors();   // Theme::changed 时重设顶部条文字色 + 迷你判定块配色
    void refreshVerdictStyle();   // 迷你判定块底色/文字：随 m_verdict 与当前令牌变化，setVerdict 与主题切换都要调

    QString  m_strStation;                    // 20260907 ZJH 构造后不再改变：一格终生对应同一个工位名，随信号一起吐给外层
    std::unique_ptr<ImageViewPort> m_pPort;   // 20260913 ZJH H1 P3：格内视图（适配器持部件裸指针，部件归 Qt 父子树）
    QWidget*    m_pView       = nullptr;       // = m_pPort->widget()，事件过滤与布局用，不持所有权
    // 20260907 ZJH 评审修复轮 1 I2：存成员而不是构造函数局部变量——refreshHeaderColors() 要在主题切换时
    // 反复拿它设 styleSheet（见该方法实现处注释：精确 QWidget 实例会被全局 QSS 自动画不透明底，必须显式
    // 用局部 styleSheet 的 colorPanel 盖掉，不能指望它是透明的）
    QWidget*    m_pHeader     = nullptr;
    ElidedChip* m_pLblTitle   = nullptr;       // 「工位名 · 触发模式」（20261026 ZJH P2-e2b：会让路的标签——合格格的标题更长，窄格里省略、不撑宽）
    QLabel*     m_pLblPartNo  = nullptr;       // 件号，0 显示「—」
    QLabel*     m_pLblVerdict = nullptr;       // 迷你判定块 40×22，圆角 3
    // 20260929 ZJH 工位格读数：鼠标停在图上时显示「底图 W×H · x 列 y 行 · 灰度 v」，离开就收起。用 QPointer：
    // 状态条（连同它）按创建先后比视图先销毁，视图析构途中若还发一次读数，回调与事件过滤都不能碰一个已经没了的胶囊
    QPointer<ElidedChip> m_pChipReadout;
    VerdictBlock::Verdict m_verdict = VerdictBlock::Verdict::None;   // 20260907 ZJH 缺省 None：构造完、第一条记录到达前是"有格但没判定"的状态，同 VerdictBlock 缺省语义
    bool        m_bSelected  = false;         // 20261031 ZJH 此刻是否选中（决定外框的粗细与颜色）
    QToolButton* m_pBtnTpl   = nullptr;       // 20261011 ZJH Q3-T6「改模板」（缺省藏着）
};

}
