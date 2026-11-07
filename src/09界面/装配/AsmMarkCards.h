#pragma once
// ============================================================================
// 20261104 ZJH P5-2（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §5；原型「从零调试主线」产品 Mark / 标定那两页）：
// 一排 Mark 卡——每个拍照位置（③ 产品 Mark）或每个标定来源（② 标定）一张：位置名 + 相机、用途 / 看哪个 Mark、最近一帧的小图、
// 定位方式（产品 Mark：Mark 模板 / 找顶点）、训没训。「训练」= 在中间就地做这一条的模板（宿主把模板页摆在卡片下面，参数在模板图右边）；
// 开着的那张框出来、按钮换成「收起」（再点一下收起下面的模板页）。卡片多了横着滚，不撑宽窗口。
// 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」）：每张卡加「拍」（同原型每个位置一张图、底下「拍」）——取这个位置一帧、钉成它的调机图；
// ① 拍照位置那排卡不能训（bTrainable 假）：只露图、「拍」与「拍到了 / 没拍」
// 本类不判断业务：卡片内容由页面按方案里那份定义算好递进来，这里只画与发点击
// ============================================================================
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>

class QHBoxLayout;   // 20261104 ZJH 卡片横排

namespace quartz::ui {

class AsmMarkCardFrame;   // 20261104 ZJH 一张卡（cpp 里定义）

// 20261104 ZJH 一张 Mark 卡要显示的全部
struct AsmMarkCardRow {
    QString strPosition;            // 位置名（卡的身份）
    QString strStation;             // 位置工位名（小图、模板页按它找）
    QString strNode;                // Mark 节点名（模板页对准它）
    QString strCamera;              // 相机
    QString strSub;                 // 用途 · 看哪个 Mark（一行）
    QString strLocator;             // 定位方式键（assembly::kAsmLocator*：空 = 形状匹配；20261105 ZJH P6-1 七种）
    bool bLocatorEditable = false;  // 这张卡能不能换定位方式（20261105 ZJH P6-1 产品 Mark 卡七种、标定卡三种匹配都能换）
    bool bCalibLocator = false;     // 20261105 ZJH P6-1 标定卡：下拉只给三种匹配（此刻是找圆等照实显示，状态写「标定会丢」）
    int nTrained = -1;              // 1 训过 / 0 没训 / -1 看不到（钩子没接上）
    bool bTrainable = true;         // 20261104 ZJH P5-4 能不能训（① 拍照位置的卡不能：不露定位方式与「训练」，状态写拍没拍到）
    // 20261104 ZJH P5-5（用户 11-04「没办法像检测一样选自己的文件」）：① 的卡上选这个位置从哪取图（同检测图像源的「图像来源」）
    QString strSource;              // camera / folder / file
    QString strSourcePath;          // 读盘来源的路径（悬停看全文）
    bool bSourceEditable = false;   // 露不露来源下拉与「选…」（① 的卡、宿主接上了改来源才露）
    // 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：① 的组卡——同一拍的几个位置合成一张（一张图、一颗「拍」）；
    // 卡的身份仍是 strPosition（组里第一个），小图按 strStation（第一个的位置工位：拍过之后全组钉的是同一帧）
    QString strTitle;               // 顶行写的名字（空 = 位置名；组卡写「对象1 + 对象2」）
    QStringList lstMembers;         // 这张卡上的位置（组卡 ≥2 个；空 = 只有 strPosition）
    QString strMembers;             // 组卡上逐个位置一行「名字 · 用途 · 训没训」（空 = 不露）
    QString strNote;                // 组卡上一行说明（同一张图里找几个 Mark 怎么做；空 = 不露）
};

// 20261104 ZJH 一排 Mark 卡
class AsmMarkCards : public QWidget {
    Q_OBJECT
public:
    explicit AsmMarkCards(QWidget* pParent = nullptr);   // 20261104 ZJH 建滚动区与横排
    ~AsmMarkCards() override;                            // 20261104 ZJH 卡片挂在本部件下
    // 20261104 ZJH 最近一帧小图的取法（宿主给：按位置工位名取，没有交回空图）；空 = 不画小图
    void setThumbFn(std::function<QImage(const QString& strStation)> fn) { m_fnThumb = std::move(fn); }
    // 20261104 ZJH 全量刷：卡片的位置与顺序没变就只改内容（不删不建：展开着的下拉、焦点不丢）
    void setCards(const QVector<AsmMarkCardRow>& vecCards);
    void refreshThumbs();                                // 20261104 ZJH 只重取小图（拍了新的一帧）
    void setOpen(const QString& strPosition);            // 20261104 ZJH 程序化标出模板开着的那张（不回发；空 = 谁都没开）
    QString openPosition() const { return m_strOpen; }   // 20261104 ZJH 模板开着的那张的位置名（空 = 没有）
    void setBusy(bool bBusy, const QString& strWhy);     // 20261104 ZJH 忙（标定 / 试跑在跑）：「训练」灰、悬停说原因（20261104 ZJH P5-4「拍」一起灰）
    void setGrabAvailable(bool bOn);                     // 20261104 ZJH P5-4 「拍」露不露（宿主没接上取帧 = 不露）

    // ---- 20261104 ZJH 用例口子（与用户点同一条路）----
    QStringList positions() const;                       // 各卡的位置名（按显示顺序）
    QString cardStatus(const QString& strPosition) const;   // 那张卡的训练状态那一行
    QString trainText(const QString& strPosition) const;    // 那张卡按钮上的字（训练 / 收起）
    bool trainEnabled(const QString& strPosition) const;    // 那张卡的按钮能不能点（没有这张 = 假）
    bool pressTrain(const QString& strPosition);          // 点那张卡的「训练」/「收起」（没有 / 灰着 = 假）
    bool pickLocator(const QString& strPosition, const QString& strLocator);   // 那张卡的定位方式下拉选一项（没有 / 不能换 = 假）
    QStringList locatorChoices(const QString& strPosition) const;   // 20261105 ZJH P6-1 那张卡定位方式下拉里的各项（数据键，按顺序；不能换 / 没有这张 = 空）
    bool hasThumb(const QString& strPosition) const;      // 那张卡画上小图没有
    bool grabEnabled(const QString& strPosition) const;   // 20261104 ZJH P5-4 那张卡的「拍」露着且能点（没有这张 = 假）
    bool pressGrab(const QString& strPosition);           // 20261104 ZJH P5-4 点那张卡的「拍」（没有 / 藏着 / 灰着 = 假）
    bool trainVisible(const QString& strPosition) const;  // 20261104 ZJH P5-4 那张卡露不露「训练」（① 的卡不露）
    QString stationOf(const QString& strPosition) const;     // 20261104 ZJH P5-5 那张卡的位置工位（没有这张 = 空；页面按位置名找工位）
    QString sourceShown(const QString& strPosition) const;   // 20261104 ZJH P5-5 那张卡来源下拉此刻选的（camera / folder / file；没露 / 没有这张 = 空）
    bool pickSource(const QString& strPosition, const QString& strSource);   // 20261104 ZJH P5-5 那张卡的来源下拉选一项（没有 / 没露 / 灰着 = 假）
    bool pressBrowse(const QString& strPosition);         // 20261104 ZJH P5-5 点那张卡的「选…」（没有 / 藏着 / 灰着 = 假）
    // ---- 20261107 ZJH S2 组卡的用例口子 ----
    QString cardOf(const QString& strPosition) const;     // 哪张卡上有这个位置（组卡按成员认；交回那张卡的位置名，没有 = 空）
    QStringList members(const QString& strCard) const;    // 那张卡上的位置（没有这张 = 空）
    QString cardTitle(const QString& strCard) const;      // 那张卡顶行写的名字（没有这张 = 空）
    QString cardSub(const QString& strCard) const;        // 那张卡用途一行的字（没有这张 = 空）
    QString memberText(const QString& strCard) const;     // 那张卡逐个位置那几行（没露 / 没有这张 = 空）
    QString cardNote(const QString& strCard) const;       // 那张卡说明一行（没露 / 没有这张 = 空）

signals:
    // 20261104 ZJH 开没开只由宿主 setOpen 说了算（它可能拒：正在画掩模；或者走整页兜底）——这两个只是请求
    void trainRequested(const QString& strPosition);                               // 20261104 ZJH 点了「训练」：请在下面开它
    void closeRequested();                                                         // 20261104 ZJH 开着的那张点了「收起」：请收起
    void locatorPicked(const QString& strPosition, const QString& strLocator);     // 20261104 ZJH 换了定位方式
    void grabRequested(const QString& strPosition);                                // 20261104 ZJH P5-4 点了「拍」：请取这个位置一帧
    // 20261104 ZJH P5-5 来源下拉选了一项（用户选的才发；下拉不先当真——宿主写成了再按方案刷回来，没成照旧）
    void sourcePicked(const QString& strPosition, const QString& strSource);
    void browseRequested(const QString& strPosition);                              // 20261104 ZJH P5-5 点了「选…」：请重选这个位置读的文件夹 / 图片

private:
    void onTrain(int nIndex);       // 20261104 ZJH 第 nIndex 张卡点了按钮
    void syncOpen();                // 20261104 ZJH 框与按钮字跟 m_strOpen
    void syncMinHeight();           // 20261104 ZJH 评审 6：最小高 = 一张卡 + 横向滚动条（三行高的格子里不被压扁、按钮不被滚动条盖住；20261107 ZJH S2 组卡高一些：取最高的那张）
    int indexOf(const QString& strPosition) const;   // 20261104 ZJH 这张卡在第几（没有 = -1）

    std::function<QImage(const QString&)> m_fnThumb;   // 20261104 ZJH 小图取法
    QHBoxLayout* m_pLay = nullptr;                      // 20261104 ZJH 卡片横排
    QVector<AsmMarkCardFrame*> m_vecFrames;             // 20261104 ZJH 卡片，顺序同 m_vecRows
    QVector<AsmMarkCardRow> m_vecRows;                  // 20261104 ZJH 此刻的内容
    QString m_strOpen;                                  // 20261104 ZJH 模板开着的那张的位置名
    bool m_bBusy = false;                               // 20261104 ZJH 忙
    QString m_strBusyWhy;                               // 20261104 ZJH 忙的原因
    bool m_bGrab = false;                               // 20261104 ZJH P5-4 「拍」露不露
};

}  // namespace quartz::ui
