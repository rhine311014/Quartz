#pragma once
// 20260907 ZJH SM Task 8：掩模/负区域编辑会话——纯状态机，不碰任何 Qt 部件/Solution/文件 I/O。
// 「累计区域 = 初始区域（若有）∪ 各笔加入的图形」，undo 只撤「各笔」不撤初始区域（初始区域不是一笔，
// 它代表磁盘上已有的那份、用户还没开始画就已经存在），clear 连初始区域一起清（「清空重来」的直觉）。
// EditorWindow 负责：begin 前读现有 .hobj 当初始区域、shapeToRegion 转形状、accumulated 写文件 setParam；
// 本类不认识 Solution/PropertyPanel/HalconView，只管「加/撤/清」这几笔账目 + 四种图形→HRegion 的纯换算。
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

class RegionEditSession {
public:
    // 20260907 ZJH None = 没有进行中的会话；Mask/Clutter 对应形状匹配算子的 maskFile/clutterFile 两个参数键
    enum class Kind { None, Mask, Clutter };

    void begin(Kind kind, const QString& strStation, const QString& strNode, const HalconCpp::HRegion& hoInitial, bool bHasInitial);
    void end();

    bool    active() const { return m_kind != Kind::None; }
    Kind    kind() const { return m_kind; }
    QString station() const { return m_strStation; }
    QString node() const { return m_strNode; }

    void add(const HalconCpp::HRegion& hoShape);
    bool undo();     // 20260907 ZJH 撤的是"各笔"里最后一笔；一笔都没有（含只有初始区域）时返回 false
    void clear();    // 20260907 ZJH 含初始区域一起清——「清空」是清成空白，不是退回到"刚打开时那份"
    int  shapeCount() const { return m_vecShapes.size(); }

    HalconCpp::HRegion accumulated() const;   // 初始 ∪ 各笔；无内容返回 GenEmptyRegion
    bool empty() const;

    static QString paramKey(Kind kind);      // "maskFile" / "clutterFile"
    static QString fileSuffix(Kind kind);    // ".mask.hobj" / ".clutter.hobj"
    static QString title(Kind kind);         // 「掩模编辑」/「负区域编辑」
    static QString fillColor(Kind kind);     // "#ffd60080" / "#ff3b3080"（带 alpha 的 HALCON 颜色串）

    // 20260907 ZJH 四种图形（rect1/rect2/circle/polygon）→ HRegion 的唯一换算口子，EditorWindow::onRoiEdited
    // 的会话分支与本类以外都不重复这套 switch。roi 的键名约定见 ViewGeometry.h 顶部注释（drawingParamsToRoi
    // 产出的就是这套键）；polygon 走 ViewGeometry::polygonRoiToTuples，键 rows/cols
    static bool shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr);

private:
    Kind                       m_kind = Kind::None;
    QString                    m_strStation, m_strNode;
    HalconCpp::HRegion         m_hoInitial;
    bool                       m_bHasInitial = false;
    QVector<HalconCpp::HRegion> m_vecShapes;
};

}
