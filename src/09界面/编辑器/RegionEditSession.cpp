#include "RegionEditSession.h"

#include "Theme.h"   // 20261028 ZJH P3-e：掩模 / 负区域的半透明填充色取叠加令牌
#include "ViewGeometry.h"

#include <algorithm>   // 20260921 ZJH 画笔半径取 max   // polygonRoiToTuples——本类不重复多边形换算这套逻辑，直接借 Task 6 那份

#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 开一场会话，原样记下新的一份状态
void RegionEditSession::begin(Kind kind, const QString& strStation, const QString& strNode,
                               const HalconCpp::HRegion& hoInitial, bool bHasInitial) {
    // 20260907 ZJH begin 之前调用方必须已经把上一个会话 end() 掉（FlowEditController::endRegionSession 保证）；
    // 这里不做"已有会话"的保护性拒绝——纯状态机只管把新的一份状态原样记下来
    m_kind = kind;
    m_strStation = strStation;  // 20261031 ZJH 目标工位
    m_strNode = strNode;        // 20261031 ZJH 目标节点
    m_hoInitial = hoInitial;    // 20261031 ZJH 盘上原有的区域
    m_bHasInitial = bHasInitial;  // 20261031 ZJH 有没有初始区域
    m_vecStrokes.clear();         // 20261031 ZJH 新会话从零笔开始
}

// 20261031 ZJH 结束会话，把状态归零
void RegionEditSession::end() {
    // 20260907 ZJH 回到"没有进行中的会话"：kind 归 None 即是 active() 的唯一判据，其余字段留着不清也不会
    // 被误读——下一次 begin() 会把它们整体覆盖，active()==false 期间没有代码会去读 station()/node()/accumulated()
    m_kind = Kind::None;
    m_strStation.clear();  // 20261031 ZJH 清掉目标工位名
    m_strNode.clear();     // 20261031 ZJH 清掉目标节点名
    // 20260908 ZJH 复审订正：上一版注释误称"HObject/HRegion 没有 Clear() 方法"——实际 HObjectBase::Clear()
    // 是公开方法（HObjectBase.h:66），HRegion 继承自 HObjectBase，调得通，那句话是错的，已删除。这里仍然用
    // 默认构造赋值而不是 m_hoInitial.Clear()：效果与 Clear() 等价（都是释放持有的 HALCON 对象、换回未初始化
    // 状态），写法上与 HalconView::endStaticImage 的既有风格保持一致（该函数处理 m_hoStatic/m_hoEditRegion
    // 用的也是 `= HalconCpp::HImage()/HRegion()` 而不是 .Clear()）
    m_hoInitial = HalconCpp::HRegion();
    m_bHasInitial = false;  // 20261031 ZJH 没有初始区域了
    m_vecStrokes.clear();   // 20261031 ZJH 丢掉全部笔
}

void RegionEditSession::add(const HalconCpp::HRegion& hoShape) { addStroke(hoShape, StrokeMode::Add); }  // 20261031 ZJH 加入一笔：并集
void RegionEditSession::erase(const HalconCpp::HRegion& hoShape) { addStroke(hoShape, StrokeMode::Erase); }  // 20261031 ZJH 擦除一笔：差集

// 20261031 ZJH 按给定模式追加一笔
void RegionEditSession::addStroke(const HalconCpp::HRegion& hoShape, StrokeMode mode) {
    Stroke st;  // 20261031 ZJH 新的一笔
    st.hoShape = hoShape;  // 20261031 ZJH 这一笔的图形
    st.mode = mode;        // 20261031 ZJH 这一笔的模式
    m_vecStrokes.push_back(st);  // 20261031 ZJH 追加到末尾，折叠时按这个顺序
}

// 20261031 ZJH 撤掉最后一笔，没有笔可撤时返回假
bool RegionEditSession::undo() {
    if (m_vecStrokes.isEmpty()) return false;  // 20261031 ZJH 一笔都没有：初始区域不算笔，不撤
    m_vecStrokes.removeLast();                 // 20261031 ZJH 丢掉最后一笔
    return true;  // 20261031 ZJH 撤成功
}

// 20261031 ZJH 清空：各笔连同初始区域一起丢
void RegionEditSession::clear() {
    m_vecStrokes.clear();  // 20261031 ZJH 丢掉全部笔
    m_bHasInitial = false;  // 20261031 ZJH 初始区域也不要了
}

// 20261031 ZJH 还原：只丢各笔，保留初始区域
void RegionEditSession::restore() {
    // 20260919 ZJH 只丢各笔，**留着初始区域**——这正是它与 clear() 的全部区别。
    // 盘上原有的那份掩模不是用户这一轮画的，"我这几笔画砸了"不该把它一起牵连掉
    m_vecStrokes.clear();
}

// 20261031 ZJH 累计区域：从初始区域起按顺序逐笔折叠
HalconCpp::HRegion RegionEditSession::accumulated() const {
    HalconCpp::HRegion acc;  // 20261031 ZJH 累计结果
    acc.GenEmptyRegion();    // 20261031 ZJH 先置成空区域
    if (m_bHasInitial) acc = acc.Union2(m_hoInitial);  // 20261031 ZJH 有初始区域就先并进来
    // 20260919 ZJH **按顺序**逐笔折叠，不能先并完加入笔再统一减擦除笔：
    // 加 A、擦 B、再加 C 的正确结果是 ((初始 ∪ A) − B) ∪ C；先并后减会把 C 中与 B 重叠、
    // 本该保留的那块也擦掉，而"擦过之后再补一笔"恰恰是最常见的动作
    for (const Stroke& st : m_vecStrokes) {
        // 20260907 ZJH 每次重算：笔数少（几十以内），换清晰不换缓存
        acc = (st.mode == StrokeMode::Add) ? acc.Union2(st.hoShape) : acc.Difference(st.hoShape);
    }
    return acc;  // 20261031 ZJH 返回累计好的区域
}

// 20261031 ZJH 累计区域的不抛异常版本，失败时给出原因
bool RegionEditSession::tryAccumulated(HalconCpp::HRegion* pOut, QString* pErr) const noexcept {
    // 20260929 ZJH 规范审查 P0-5：外层 try 兜住拼错误文本时的二次异常——本函数声明了 noexcept，漏出去就是 terminate
    try {
        try {  // 20261031 ZJH 内层：分开接住 HALCON 异常与标准异常
            const HalconCpp::HRegion hoAcc = accumulated();   // 可能抛 HException 的那一步
            if (pOut) *pOut = hoAcc;  // 20261031 ZJH 调用方要结果才交出去
            return true;              // 20261031 ZJH 算成功
        } catch (const HalconCpp::HException& e) {            // 20261031 ZJH HALCON 算子报错
            // 20260929 ZJH HALCON：原文自带 #错误码，再点出是哪个算子（Union2 / Difference / GenEmptyRegion）
            if (pErr) {
                // 20261031 ZJH 原文加算子名
                *pErr = QCoreApplication::translate("quartz::ui::RegionEditSession", "%1（算子 %2）").arg(QString::fromUtf8(e.ErrorMessage().Text()),
                                                           QString::fromUtf8(e.ProcName().Text()));
            }
            return false;  // 20261031 ZJH 算失败
        } catch (const std::exception& e) {                  // 20261031 ZJH 其它标准异常
            if (pErr) *pErr = QString::fromUtf8(e.what());   // 标准异常（如内存不够）
            return false;          // 20261031 ZJH 算失败
        }
    } catch (...) {                // 20261031 ZJH 兜底：连原因都拼不出来时
        if (pErr) pErr->clear();   // 连错误文本都拼不出来：交空原因，调用方有兜底措辞
        return false;              // 20261031 ZJH 算失败
    }
}

// 20261031 ZJH 累计区域是否为空
bool RegionEditSession::empty() const {
    double a = 0, b = 0;  // 20261031 ZJH 面积之外的重心行列，这里用不到
    return accumulated().AreaCenter(&a, &b) <= 0;  // 20261031 ZJH 面积不大于零即为空
}

// 20261031 ZJH 这种区域对应的算子参数键
QString RegionEditSession::paramKey(Kind kind) {
    return kind == Kind::Clutter ? QStringLiteral("clutterFile") : QStringLiteral("maskFile");  // 20261031 ZJH 负区域写 clutterFile，掩模写 maskFile
}

// 20261031 ZJH 存盘文件的后缀
QString RegionEditSession::fileSuffix(Kind kind) {
    return kind == Kind::Clutter ? QStringLiteral(".clutter.hobj") : QStringLiteral(".mask.hobj");  // 20261031 ZJH 负区域与掩模各用一个后缀，同目录下不撞名
}

// 20261031 ZJH 编辑条上显示的标题
QString RegionEditSession::title(Kind kind) {
    return kind == Kind::Clutter ? QCoreApplication::translate("quartz::ui::RegionEditSession", "负区域编辑") : QCoreApplication::translate("quartz::ui::RegionEditSession", "掩模编辑");  // 20261031 ZJH 负区域编辑或掩模编辑
}

// 20261031 ZJH 叠加显示用的半透明填充色串
QString RegionEditSession::fillColor(Kind kind) {
    // 20260907 ZJH 带 alpha 的 HALCON 颜色串（'#rrggbbaa'，见 HalconView::setEditRegion 注释）：掩模用暖黄，
    // 负区域用警示红——两者语义相反（掩模=参与，负区域=排斥），配色也不该撞在一起
    // 20261028 ZJH P3-e（审核 V8）：颜色改取图像叠加令牌（负区域 colorOverlayNg、掩模 colorOverlayWarn，两套主题同值），不再写死；
    // 透明度照旧 0x80（半透明，底下的零件看得见）
    const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH 叠加令牌
    const QColor color = kind == Kind::Clutter ? t.colorOverlayNg : t.colorOverlayWarn;   // 20261028 ZJH 负区域红、掩模琥珀
    return color.name() + QStringLiteral("80");   // 20261028 ZJH '#rrggbb' + alpha 0x80
}

// 20261031 ZJH 把编辑器给的图形描述换成区域，失败时给出原因
bool RegionEditSession::shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr) {
    try {  // 20261031 ZJH HALCON 算子可能抛异常，统一接住
        // 20261031 ZJH 轴平行矩形：左上与右下两个角
        if (strShape == QStringLiteral("rect1")) {
            // 20261031 ZJH 按两角坐标生成矩形区域
            pOut->GenRectangle1(roi.value("r1").toDouble(), roi.value("c1").toDouble(), roi.value("r2").toDouble(), roi.value("c2").toDouble());
            return true;  // 20261031 ZJH 换算成功
        }
        // 20261031 ZJH 带角度矩形：中心、角度与两个半轴长
        if (strShape == QStringLiteral("rect2")) {
            // 20261031 ZJH 按中心、角度、半轴生成旋转矩形
            pOut->GenRectangle2(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("phi").toDouble(), roi.value("len1").toDouble(), roi.value("len2").toDouble());
            return true;  // 20261031 ZJH 换算成功
        }
        // 20261031 ZJH 圆：圆心与半径
        if (strShape == QStringLiteral("circle")) {
            pOut->GenCircle(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("radius").toDouble());  // 20261031 ZJH 按圆心与半径生成圆区域
            return true;  // 20261031 ZJH 换算成功
        }
        // 20261104 ZJH P5-6 椭圆（模板掩模涂抹的「椭圆」画法）：中心、长半轴方向角、长短半轴（同 ViewGeometry 的 ellipse 键）
        if (strShape == QStringLiteral("ellipse")) {
            // 20261104 ZJH P5-6 评审 6：Radius1 是长半轴——给反了（手写 / 老数据）就对调并把角度转 90°
            double dRa = std::max(0.5, roi.value("ra").toDouble()), dRb = std::max(0.5, roi.value("rb").toDouble());   // 20261104 ZJH 半轴至少半个像素
            double dPhi = roi.value("phi").toDouble();
            if (dRb > dRa) {
                std::swap(dRa, dRb);
                dPhi += 1.5707963267948966;
            }
            pOut->GenEllipse(roi.value("row").toDouble(), roi.value("col").toDouble(), dPhi, dRa, dRb);
            return true;  // 20261104 ZJH 换算成功
        }
        // 20260921 ZJH 全图填充：不需要任何交互，区域就是整幅图（用户 09-21）。
        // 图幅由调用方按当前工作图填进 roi 的四个角（见 HalconView::beginRoiEdit 的 fullimage 分支）——
        // 本函数不认识"当前是哪张图"，也不该认识：它只做「形状描述 → 区域」这一件纯换算
        if (strShape == QStringLiteral("fullimage")) {
            // 20261031 ZJH 整幅图：调用方填好的四个角
            pOut->GenRectangle1(roi.value("r1").toDouble(), roi.value("c1").toDouble(),
                                roi.value("r2").toDouble(), roi.value("c2").toDouble());
            return true;  // 20261031 ZJH 换算成功
        }
        // 20260921 ZJH 自由路径 = **画笔笔迹**，不是闭合多边形（用户 09-21：「这个自由路径不对，
        // 是像画笔一样直接画，可以调整画笔大小，默认 30PX」）。
        //
        // 第一版我把它并进了多边形那条路 —— 那会把起点与终点连起来再填充，用户沿弧边拖一圈的结果是
        // 一整块扇形被涂掉（他截图里那个大三角就是）。画笔要的是「沿轨迹刷出一条有宽度的带子」：
        //   轨迹折线 → 细线区域 → 按画笔半径做圆形膨胀。
        // 用膨胀而不是"沿途每点画一个圆再求并"：后者在 20 MP 图上一笔几百个点、几百次 Union2，
        // 而膨胀是一次形态学运算，形状上两者等价（圆形结构元扫过折线 = 所有圆的并集）
        if (strShape == QStringLiteral("freehand")) {
            HalconCpp::HTuple htR, htC;  // 20261031 ZJH 轨迹点的行坐标与列坐标
            // 20261104 ZJH P5-6 评审 1：画笔不是多边形——一个点（单击）、两个点（短短一划）也是一笔，不走「至少 3 个顶点」
            const QVariantList lstR = roi.value(QStringLiteral("rows")).toList(), lstC = roi.value(QStringLiteral("cols")).toList();
            if (lstR.isEmpty() || lstR.size() != lstC.size()) {
                if (pErr) *pErr = QCoreApplication::translate("quartz::ui::RegionEditSession", "画笔没有轨迹点");
                return false;
            }
            // 20261104 ZJH P5-6b 评审 6：gen_region_polygon 收整数坐标——四舍五入再传（不靠引擎隐式截断，笔迹不往左上偏）
            for (int i = 0; i < lstR.size(); ++i) {
                htR.Append(static_cast<Hlong>(std::lround(lstR[i].toDouble())));
                htC.Append(static_cast<Hlong>(std::lround(lstC[i].toDouble())));
            }
            // 画笔直径由调用方随 roi 一起传进来；缺了就按 30（与界面缺省一致，不静默退化成 1 px 的发丝线）
            const double dBrush = roi.contains(QStringLiteral("brush")) ? roi.value(QStringLiteral("brush")).toDouble() : 30.0;
            const double dRadius = std::max(0.5, dBrush / 2.0);            // 20261031 ZJH 画笔半径，至少半个像素
            if (lstR.size() == 1) {      // 20261104 ZJH 一个点：笔宽那么大的一个圆
                pOut->GenCircle(lstR[0].toDouble(), lstC[0].toDouble(), dRadius);
                return true;
            }
            // 20261104 ZJH P5-6（用户 11-04「画弧线他自动把起点和终点连起来」）：原来是 轮廓 → gen_region_contour_xld('margin')，
            // 开口的轮廓会被自动闭合，起点到终点多出一条连线（弧线涂成了月牙）。改成 gen_region_polygon：只按相邻两点连成的折线
            // 生成细线区域，不闭合，首尾点不相连
            HalconCpp::HRegion regLine;   // 20261104 ZJH 轨迹折线的细线区域（笔迹骨架）
            regLine.GenRegionPolygon(htR, htC);
            *pOut = regLine.DilationCircle(dRadius);  // 20261031 ZJH 按画笔半径做圆形膨胀，得到有宽度的笔迹
            return true;  // 20261031 ZJH 换算成功
        }
        // 20261031 ZJH 多边形：顶点按顺序围成闭合区域
        if (strShape == QStringLiteral("polygon")) {
            HalconCpp::HTuple htR, htC;  // 20261031 ZJH 顶点的行坐标与列坐标
            if (!polygonRoiToTuples(roi, &htR, &htC, pErr)) return false;  // 20261031 ZJH 拆不出顶点：原因已写进 pErr
            // 20260908 ZJH HALCON 交互式多边形 drawing object 回传的顶点数组可能是"闭合"的（首顶点在末尾又
            // 重复一次）——GenRegionPolygonFilled 对闭合/不闭合两种输入算出来的区域完全相同（多边形本就首尾
            // 相接），但留着重复点会让"这一笔画了几个顶点"这类计数多算一个。首尾坐标在 1e-9 内视为同一点时
            // 丢掉末尾那个，不影响区域，只是让顶点数说实话
            // 20260908 ZJH HALCON 偏差（HIntDef.h 确认）：Hlong 是该头文件里的全局 typedef（`typedef INT4_8 Hlong;`），
            // 不在 HalconCpp 命名空间下——写 HalconCpp::Hlong 编不过，这里用裸 Hlong（同 ViewGeometry.cpp 既有写法）
            const Hlong nLen = htR.Length();
            // 20261031 ZJH 至少两个点才谈得上首尾是否重合
            if (nLen >= 2) {
                const double dR0 = htR[0].D(), dC0 = htC[0].D();  // 20261031 ZJH 首顶点坐标
                const double dRN = htR[nLen - 1].D(), dCN = htC[nLen - 1].D();  // 20261031 ZJH 末顶点坐标
                // 20261031 ZJH 首尾在极小误差内重合：视为闭合重复点
                if (std::abs(dR0 - dRN) < 1e-9 && std::abs(dC0 - dCN) < 1e-9) {
                    const HalconCpp::HTuple htLastIdx(nLen - 1);                // 20261031 ZJH 末顶点的下标
                    htR = htR.TupleRemove(htLastIdx);  // 20261031 ZJH 去掉末顶点的行坐标
                    htC = htC.TupleRemove(htLastIdx);  // 20261031 ZJH 去掉末顶点的列坐标
                }
            }
            pOut->GenRegionPolygonFilled(htR, htC);    // 20261031 ZJH 按顶点生成填充的多边形区域
            return true;  // 20261031 ZJH 换算成功
        }
    } catch (HalconCpp::HException& e) {               // 20261031 ZJH HALCON 算子报错
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 把原文交给调用方
        return false;  // 20261031 ZJH 换算失败
    }
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::RegionEditSession", "未知图形：%1").arg(strShape);  // 20261031 ZJH 前面都没认出这个图形名
    return false;      // 20261031 ZJH 未知图形：换算失败
}

}
