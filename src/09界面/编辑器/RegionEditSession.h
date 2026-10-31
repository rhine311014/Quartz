#pragma once
// 20260907 ZJH SM Task 8：掩模/负区域编辑会话——纯状态机，不碰任何 Qt 部件/Solution/文件 I/O。
// 「累计区域 = 初始区域（若有）∪ 各笔加入的图形」，undo 只撤「各笔」不撤初始区域（初始区域不是一笔，
// 它代表磁盘上已有的那份、用户还没开始画就已经存在），clear 连初始区域一起清（「清空重来」的直觉）。
//
// 20260919 ZJH 用户 09-19「训练模型还是很麻烦」+ 点名看创科：创科 CKVisionBuilder 的屏蔽编辑是
// 「无 / 屏蔽 / **恢复**」三档笔刷，奥普特 Smart3 的模板编辑页同样有「屏蔽 / **擦除屏蔽**」与
// 「**还原**模板图像为开始进来时的样子」。我们此前只能往上叠形状，画错一笔就只剩「清空重来」这一条路。
// 本次把账目从「一串要并起来的形状」改成「**一串带模式的笔**」：
//     累计区域 = 初始区域，然后按**顺序**逐笔折叠——加入笔取并集、擦除笔取差集。
// 顺序不能省：加 A、擦 B、再加 C 的结果是 ((初始 ∪ A) − B) ∪ C，先并完所有加入笔再统一减去擦除笔
// 会把 C 里本该保留、却与 B 重叠的那部分也擦掉，而那正是用户"擦过之后再补一笔"的常见动作。
// 另加 restore()：只丢掉各笔、保留初始区域——与 clear()（连初始一起清）是两件事，两者都要有。
// FlowEditController 负责：begin 前读现有 .hobj 当初始区域、shapeToRegion 转形状、accumulated 写文件 setParam；
// 本类不认识 Solution/PropertyPanel/HalconView，只管「加/撤/清」这几笔账目 + 四种图形→HRegion 的纯换算。
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 掩模与负区域的编辑账目：初始区域加上一串带模式的笔
class RegionEditSession {
public:
    // 20260907 ZJH None = 没有进行中的会话；Mask/Clutter 对应形状匹配算子的 maskFile/clutterFile 两个参数键
    enum class Kind { None, Mask, Clutter };
    // 20260919 ZJH 一笔的模式：加入（并集）/ 擦除（差集）。按下笔时就定死，之后不再变——
    // 允许事后改一笔的模式会让"这一笔当时到底加了什么"变成一道要重算全部后续笔的题
    enum class StrokeMode { Add, Erase };

    void begin(Kind kind, const QString& strStation, const QString& strNode, const HalconCpp::HRegion& hoInitial, bool bHasInitial);  // 20261031 ZJH 开一场会话：记下种类、目标工位与节点、盘上原有的初始区域
    void end();  // 20261031 ZJH 结束会话：回到没有进行中的会话

    bool    active() const { return m_kind != Kind::None; }  // 20261031 ZJH 有没有进行中的会话
    Kind    kind() const { return m_kind; }                  // 20261031 ZJH 当前会话编辑的是掩模还是负区域
    QString station() const { return m_strStation; }         // 20261031 ZJH 目标工位名
    QString node() const { return m_strNode; }               // 20261031 ZJH 目标节点名

    void add(const HalconCpp::HRegion& hoShape);      // 加入一笔（并集）
    // 20260919 ZJH 擦除一笔（差集）。与 add 同一套节拍：先「新图形」画一个，再点「擦除」而不是「加入」。
    // 不做成"按住某个键画就是擦"——那种隐藏手势现场没人发现得了，而这一栏本来就有按钮的位置
    void erase(const HalconCpp::HRegion& hoShape);
    void addStroke(const HalconCpp::HRegion& hoShape, StrokeMode mode);   // 上面两个的共同实现
    bool undo();     // 20260907 ZJH 撤的是"各笔"里最后一笔；一笔都没有（含只有初始区域）时返回 false
    void clear();    // 20260907 ZJH 含初始区域一起清——「清空」是清成空白，不是退回到"刚打开时那份"
    // 20260919 ZJH 还原：丢掉**各笔**、保留初始区域 = 回到"刚打开这个会话时"的样子（创科的「恢复」、
    // 奥普特的「还原成刚进来的样子」）。与 clear() 的区别就在初始区域留不留，两者都要有：
    // 「我这几笔画砸了」用还原，「盘上那份掩模本身就不对，重来」用清空
    void restore();
    int  shapeCount() const { return static_cast<int>(m_vecStrokes.size()); }   // 20260929 ZJH 笔数（手画，远在 int 范围内）

    HalconCpp::HRegion accumulated() const;   // 初始区域按顺序折叠各笔；无内容返回 GenEmptyRegion
    // 20260929 ZJH 规范审查 P0-5：accumulated 的不抛版本，给界面槽用。accumulated 里的 Union2 / Difference 会抛 HException
    // （某一笔是未初始化区域、HALCON 授权在运行中到期时全部算子都抛）；界面槽里漏出的异常穿过 Qt 事件循环是未定义行为，
    // 与产线同一进程的界面会直接 terminate。失败时返回 false、*pErr 给出原因，*pOut 不动
    bool tryAccumulated(HalconCpp::HRegion* pOut, QString* pErr) const noexcept;
    bool empty() const;                      // 20261031 ZJH 累计区域面积为零即为空

    static QString paramKey(Kind kind);      // "maskFile" / "clutterFile"
    static QString fileSuffix(Kind kind);    // ".mask.hobj" / ".clutter.hobj"
    static QString title(Kind kind);         // 「掩模编辑」/「负区域编辑」
    static QString fillColor(Kind kind);     // 掩模 / 负区域的带 alpha HALCON 颜色串（20261028 ZJH P3-e：叠加令牌琥珀 / 红 + alpha 0x80）

    // 20260907 ZJH 四种图形（rect1/rect2/circle/polygon）→ HRegion 的唯一换算口子，FlowEditController::onRoiEdited
    // 的会话分支与本类以外都不重复这套 switch。roi 的键名约定见 ViewGeometry.h 顶部注释（drawingParamsToRoi
    // 产出的就是这套键）；polygon 走 ViewGeometry::polygonRoiToTuples，键 rows/cols
    static bool shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr);

private:
    // 20261031 ZJH 一笔：图形加上它的模式
    struct Stroke {
        HalconCpp::HRegion hoShape;  // 20261031 ZJH 这一笔的图形区域
        StrokeMode         mode = StrokeMode::Add;  // 20261031 ZJH 加入还是擦除，按下笔时定死
    };

    Kind               m_kind = Kind::None;         // 20261031 ZJH 会话种类，None 表示没有会话
    QString            m_strStation, m_strNode;     // 20261031 ZJH 目标工位与目标节点
    HalconCpp::HRegion m_hoInitial;                 // 20261031 ZJH 盘上原有的那份区域
    bool               m_bHasInitial = false;       // 20261031 ZJH 有没有初始区域
    QVector<Stroke>    m_vecStrokes;                // 20261031 ZJH 按先后排列的各笔
};

}
