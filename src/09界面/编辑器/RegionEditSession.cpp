#include "RegionEditSession.h"

#include "ViewGeometry.h"   // polygonRoiToTuples——本类不重复多边形换算这套逻辑，直接借 Task 6 那份

#include <cmath>

namespace quartz::ui {

void RegionEditSession::begin(Kind kind, const QString& strStation, const QString& strNode,
                               const HalconCpp::HRegion& hoInitial, bool bHasInitial) {
    // 20260907 ZJH begin 之前调用方必须已经把上一个会话 end() 掉（EditorWindow::endRegionSession 保证）；
    // 这里不做"已有会话"的保护性拒绝——纯状态机只管把新的一份状态原样记下来
    m_kind = kind;
    m_strStation = strStation;
    m_strNode = strNode;
    m_hoInitial = hoInitial;
    m_bHasInitial = bHasInitial;
    m_vecStrokes.clear();
}

void RegionEditSession::end() {
    // 20260907 ZJH 回到"没有进行中的会话"：kind 归 None 即是 active() 的唯一判据，其余字段留着不清也不会
    // 被误读——下一次 begin() 会把它们整体覆盖，active()==false 期间没有代码会去读 station()/node()/accumulated()
    m_kind = Kind::None;
    m_strStation.clear();
    m_strNode.clear();
    // 20260908 ZJH 复审订正：上一版注释误称"HObject/HRegion 没有 Clear() 方法"——实际 HObjectBase::Clear()
    // 是公开方法（HObjectBase.h:66），HRegion 继承自 HObjectBase，调得通，那句话是错的，已删除。这里仍然用
    // 默认构造赋值而不是 m_hoInitial.Clear()：效果与 Clear() 等价（都是释放持有的 HALCON 对象、换回未初始化
    // 状态），写法上与 HalconView::endStaticImage 的既有风格保持一致（该函数处理 m_hoStatic/m_hoEditRegion
    // 用的也是 `= HalconCpp::HImage()/HRegion()` 而不是 .Clear()）
    m_hoInitial = HalconCpp::HRegion();
    m_bHasInitial = false;
    m_vecStrokes.clear();
}

void RegionEditSession::add(const HalconCpp::HRegion& hoShape) { addStroke(hoShape, StrokeMode::Add); }
void RegionEditSession::erase(const HalconCpp::HRegion& hoShape) { addStroke(hoShape, StrokeMode::Erase); }

void RegionEditSession::addStroke(const HalconCpp::HRegion& hoShape, StrokeMode mode) {
    Stroke st;
    st.hoShape = hoShape;
    st.mode = mode;
    m_vecStrokes.push_back(st);
}

bool RegionEditSession::undo() {
    if (m_vecStrokes.isEmpty()) return false;
    m_vecStrokes.removeLast();
    return true;
}

void RegionEditSession::clear() {
    m_vecStrokes.clear();
    m_bHasInitial = false;
}

void RegionEditSession::restore() {
    // 20260919 ZJH 只丢各笔，**留着初始区域**——这正是它与 clear() 的全部区别。
    // 盘上原有的那份掩模不是用户这一轮画的，"我这几笔画砸了"不该把它一起牵连掉
    m_vecStrokes.clear();
}

HalconCpp::HRegion RegionEditSession::accumulated() const {
    HalconCpp::HRegion acc;
    acc.GenEmptyRegion();
    if (m_bHasInitial) acc = acc.Union2(m_hoInitial);
    // 20260919 ZJH **按顺序**逐笔折叠，不能先并完加入笔再统一减擦除笔：
    // 加 A、擦 B、再加 C 的正确结果是 ((初始 ∪ A) − B) ∪ C；先并后减会把 C 中与 B 重叠、
    // 本该保留的那块也擦掉，而"擦过之后再补一笔"恰恰是最常见的动作
    for (const Stroke& st : m_vecStrokes) {
        // 20260907 ZJH 每次重算：笔数少（几十以内），换清晰不换缓存
        acc = (st.mode == StrokeMode::Add) ? acc.Union2(st.hoShape) : acc.Difference(st.hoShape);
    }
    return acc;
}

bool RegionEditSession::empty() const {
    double a = 0, b = 0;
    return accumulated().AreaCenter(&a, &b) <= 0;
}

QString RegionEditSession::paramKey(Kind kind) {
    return kind == Kind::Clutter ? QStringLiteral("clutterFile") : QStringLiteral("maskFile");
}

QString RegionEditSession::fileSuffix(Kind kind) {
    return kind == Kind::Clutter ? QStringLiteral(".clutter.hobj") : QStringLiteral(".mask.hobj");
}

QString RegionEditSession::title(Kind kind) {
    return kind == Kind::Clutter ? QStringLiteral("负区域编辑") : QStringLiteral("掩模编辑");
}

QString RegionEditSession::fillColor(Kind kind) {
    // 20260907 ZJH 带 alpha 的 HALCON 颜色串（'#rrggbbaa'，见 HalconView::setEditRegion 注释）：掩模用暖黄，
    // 负区域用警示红——两者语义相反（掩模=参与，负区域=排斥），配色也不该撞在一起
    return kind == Kind::Clutter ? QStringLiteral("#ff3b3080") : QStringLiteral("#ffd60080");
}

bool RegionEditSession::shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr) {
    try {
        if (strShape == QStringLiteral("rect1")) {
            pOut->GenRectangle1(roi.value("r1").toDouble(), roi.value("c1").toDouble(), roi.value("r2").toDouble(), roi.value("c2").toDouble());
            return true;
        }
        if (strShape == QStringLiteral("rect2")) {
            pOut->GenRectangle2(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("phi").toDouble(), roi.value("len1").toDouble(), roi.value("len2").toDouble());
            return true;
        }
        if (strShape == QStringLiteral("circle")) {
            pOut->GenCircle(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("radius").toDouble());
            return true;
        }
        if (strShape == QStringLiteral("polygon")) {
            HalconCpp::HTuple htR, htC;
            if (!polygonRoiToTuples(roi, &htR, &htC, pErr)) return false;
            // 20260908 ZJH HALCON 交互式多边形 drawing object 回传的顶点数组可能是"闭合"的（首顶点在末尾又
            // 重复一次）——GenRegionPolygonFilled 对闭合/不闭合两种输入算出来的区域完全相同（多边形本就首尾
            // 相接），但留着重复点会让"这一笔画了几个顶点"这类计数多算一个。首尾坐标在 1e-9 内视为同一点时
            // 丢掉末尾那个，不影响区域，只是让顶点数说实话
            // 20260908 ZJH HALCON 偏差（HIntDef.h 确认）：Hlong 是该头文件里的全局 typedef（`typedef INT4_8 Hlong;`），
            // 不在 HalconCpp 命名空间下——写 HalconCpp::Hlong 编不过，这里用裸 Hlong（同 ViewGeometry.cpp 既有写法）
            const Hlong nLen = htR.Length();
            if (nLen >= 2) {
                const double dR0 = htR[0].D(), dC0 = htC[0].D();
                const double dRN = htR[nLen - 1].D(), dCN = htC[nLen - 1].D();
                if (std::abs(dR0 - dRN) < 1e-9 && std::abs(dC0 - dCN) < 1e-9) {
                    const HalconCpp::HTuple htLastIdx(nLen - 1);
                    htR = htR.TupleRemove(htLastIdx);
                    htC = htC.TupleRemove(htLastIdx);
                }
            }
            pOut->GenRegionPolygonFilled(htR, htC);
            return true;
        }
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
    if (pErr) *pErr = QStringLiteral("未知图形：%1").arg(strShape);
    return false;
}

}
