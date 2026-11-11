#pragma once
#include "Overlay.h"
#include "ParamSpec.h"
#include <QByteArray>   // 20261028 ZJH P3-z：overlayHalconBoxColor 的返回类型
#include <QColor>   // 20260913 ZJH H1 P2：overlayQColor 的返回类型
#include <QString>
#include <QVariantMap>
#include <QVector>
// 20260907 ZJH 修复轮 1 Important 3：不在头文件里 #include <HalconCpp.h>——它传递包含 windows.h，其
// <WinDef.h> 会把 16 位近/远指针时代遗留的 far/near 定义成空宏，任何下游翻译单元只要 #include 本头文件、
// 又恰好写了叫 far/near 的局部变量（TestViewGeometry.cpp 的 panRect 用例就有一个）就会被预处理器吞掉变量名。
// 本文件下面三个函数只在参数里用 HalconCpp::HTuple 的指针/引用，不需要完整类型——前置声明就够，把
// "拉整个 HalconCpp.h + windows.h 进来"这件事留给真正需要完整定义的 ViewGeometry.cpp 自己去做，不连累
// 所有 #include 本头文件的下游翻译单元（PropertyModel.cpp 等一堆与 HALCON 无关的文件也会被迫吃这份 include）
namespace HalconCpp { class HTuple; }

namespace quartz::ui {

// 20260904 ZJH HALCON 窗口的可视矩形（set_part 的四个数，图像坐标，含端点）。行在前列在后，与 HALCON 一致；
// 允许越出图像边界——HALCON 会用背景色填，缩小到比图像还大时正是这种情况
struct ViewRect {
    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;  // 20261031 ZJH 左上角行列与右下角行列（图像坐标）
    double height() const { return dRow2 - dRow1; }             // 20261031 ZJH 可视矩形的行跨度
    double width() const { return dCol2 - dCol1; }              // 20261031 ZJH 可视矩形的列跨度
};

// 20260904 ZJH 适配：整幅图完整落进视图且居中，长边贴边、短边留白（保持像素不变形）
ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH);
// 20260908 ZJH 控件尺寸变化时按新宽高比重算可视矩形：保住缩放级别（每屏幕像素对应的图像像素数）与中心，不拉伸也不跳回 fit；
// 旧尺寸非法（<=0，首次 resize 的 oldSize 为 -1）时原样返回，交给调用方走 fitToWindow
ViewRect resizeRect(const ViewRect& part, int nOldW, int nOldH, int nNewW, int nNewH);

// 20260904 ZJH 以图像点 (dAnchorRow, dAnchorCol) 为锚缩放：dFactor < 1 放大（可视矩形变小）。
// 锚点在缩放前后位于矩形内同一相对位置，也就是「鼠标指着的像素不动」。夹在 [1 像素, 8 倍图幅] 之间
ViewRect zoomRect(const ViewRect& part, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH);

// 20260904 ZJH 平移：尺寸不变整体挪；限制到「图像至少一半还在视野里」，免得一甩就丢了图找不回来
ViewRect panRect(const ViewRect& part, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH);

// 20260904 ZJH 控件像素坐标 → 图像坐标：按可视矩形在两个方向各自线性映射（视图被拉伸时两向比例不同）
void widgetToImage(const ViewRect& part, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol);
// 20260913 ZJH H1 P2：上一行的精确逆变换（图像坐标 → 控件像素）。叠加层画图元走这条；两个方向成对写、
// 成对测（TestTileGrid.cpp 有往返用例），免得各推一遍公式推出半像素偏差。出参 double，取整留给画的那一刻
void imageToWidget(const ViewRect& part, int nViewW, int nViewH, double dRow, double dCol, double* pX, double* pY);

// ---------------------------------------------------------------------------
// 20260921 ZJH 整数倍缩放吸附（移植自 claude/zen-kowalevski-feae77 的想法，实现按当前 ViewRect 模型重写）
//
// 要解决的观感问题：最近邻显示下，连续倍率会让每个图像像素变成宽窄不匀的屏幕像素块。
// 640 宽的图放进 1584 宽的窗口是 2.414 倍，于是有的像素占 2 个屏幕像素、有的占 3 个，
// 排成条纹；HDevelop 在整数档位下每个像素是均匀方块，这就是两边观感的差别（两边都不插值）。
//
// **为什么不照搬原分支**：那条分支把视图状态从「可视矩形」整体换成了「倍率 + 中心」（ViewState），
// 而 main 此后两周里 ViewRect 已经被 GlImageView / TileGrid / ImagePyramid / RegionEditSession
// 五处用着，原分支还删掉了 main 后来新增的 imageToWidget（GlImageView 与 TestTileGrid 都在用）——
// 整体替换会直接编译不过。所以这里保留 ViewRect 作为状态，只在**产生矩形的那一刻**把倍率吸到档位、
// 把范围起点对齐到格子；resizeRect 本来就保倍率，于是档位能自己延续下去。
//
// **只有 HalconView 用它**：GlImageView 走金字塔 + GL 采样，有自己的滤波，吸附对它只会平白添留白。

// 20260921 ZJH 从可视矩形读出当前倍率（屏幕像素 / 图像像素）。
// **必须用 width() + 1**：set_part 的四个数是含端点的像素坐标，col1=10、col2=19 覆盖的是 10 个像素而不是 9 个。
// width() 返回的是跨度（dCol2 - dCol1），直接拿它当像素数会让倍率永远差一点点，吸附就再也对不准
double zoomOf(const ViewRect& part, int nViewW);

// 20260921 ZJH 吸附到档位：≥1 向下取整（2.414 → 2）；<1 取 1/n，n = ceil(1/z)（0.108 → 1/10）。
// 夹在 [1/64, 32]。缩小封底取 1/64 而不是原分支的 1/8 —— 本项目的 20 MP 图（5472×3648）放进
// 节点设置窗 592 px 宽的预览里需要 1/10，按 1/8 封底根本放不下。非正数 / NaN 一律回 1:1
double snapZoom(double dZoom);

// 20260921 ZJH 滚轮一格走一档：bIn = 放大（2→3、1/2→1），否则缩小（2→1、1→1/2）。到顶/到底原地不动。
// 先吸附再走档，历史状态里混进来的非档位倍率也能走对
double stepZoom(double dZoom, bool bIn);

// 20260921 ZJH 按给定倍率重建可视矩形：保住 dCenterRow/dCenterCol 这个图像点落在视图中心，
// 并把范围起点对齐到 1/倍率 的格子——像素块边界因此落在整数屏幕像素上，块大小才均匀。
// 出来的矩形满足 (width() + 1) * dZoom == nViewW（精确整数倍），把它交给 set_part，
// HALCON 算出来的倍率就正好是 dZoom
ViewRect rectAtZoom(double dZoom, double dCenterRow, double dCenterCol, int nViewW, int nViewH);

// 20260921 ZJH 把一个现成的矩形规整到档位：中心不动，倍率取 snapZoom(当前倍率)，起点重新对齐。
// 用在「尺寸变化 / 平移之后」——那两处不改倍率，只需要把起点重新贴回格子
ViewRect snapRect(const ViewRect& part, int nViewW, int nViewH);

// 20260930 ZJH 控件尺寸变化后 HalconView 的新可视矩形（原先直接写在 HalconView::resizeEvent 里，抽出来才钉得住）。
// 入参是**逻辑**像素的旧/新尺寸与设备像素比（物理像素 = qRound(逻辑 × dDpr)，同 HalconView::deviceExtent）。
// 要守的事：倍率档位与视野中心不变，只按新尺寸张开 / 收拢视野——窗口宽度来回变多少次，图都不许一档一档变小
// （用户 09-30 实测：一直运行，5472 宽的图从 608 px 缩到 304 px）。
// 旧尺寸非法（首次 resize 的 oldSize 为 -1）时按新尺寸就地吸附一次，交给调用方
ViewRect resizeSnapped(const ViewRect& part, int nOldW, int nOldH, int nNewW, int nNewH, double dDpr);
// ---------------------------------------------------------------------------

// 20260904 ZJH 语义色 → HALCON 颜色名：算子只说「合格/不合格/参考」，配色归界面（设计 §2.3）。
// 20260907 ZJH U1-a Task 4：实现改按 Theme::instance().tokens() 取色（colorOk/colorNg/colorAccent），签名
// 原样保留——返回指针指向函数内部 static 缓冲区，调用方须拿到即用（HalconView::drawOverlays 单条语句内用完），
// 不可缓存到下一次调用之后，实现细节见 ViewGeometry.cpp
const char* overlayColorName(abi::OverlayColor color);
// 20260913 ZJH H1 P2：同一套语义色的 QColor 版，给 QPainter 画叠加用（上面那条只能给 HALCON 的 SetColor）。
// 两者同取 Theme 令牌，不会分叉
QColor overlayQColor(abi::OverlayColor color);
// 20261004 ZJH 评审：GL 视图叠加文字的底衬色（半透明黑）。原来写死在 GlImageView 的 drawLabel 里、alpha 170——
// 浅色主题图像区变浅后，标签落在留白带上底衬混成中灰，判定色字只剩 1.6:1。提到 230 并抽到这里，
// 让 TestThemeContrast 能把它合成到图像区底色上再量（HALCON 引擎写字没有底衬，不走这里）
QColor overlayLabelBacking();
// 20261028 ZJH P3-z（设计 §6「两个引擎同粗同色」）：HALCON disp_text 底框色——由上面同一个底衬拼成 HALCON 认的 '#rrggbbaa'（小写十六进制）。
// HalconView 写叠加字只取它，两个引擎的底框从此只有 overlayLabelBacking 一个来源（原来在 HalconView 里就地拼）
QByteArray overlayHalconBoxColor();
// 20261028 ZJH P3-f 视觉体系（设计 §6，审核 V3）：叠加两遍画——先衬边（黑、线宽 + 2）、再本色；颜色取叠加专用令牌（两套主题同值）。
// 中灰零件上任何单色都不够（亮红压中灰只有 1.12），靠黑衬（黑对中灰 5.3）；暗图上靠亮色本身
QColor overlayHaloColor();                            // 20261028 ZJH 衬边色（黑）
QColor overlayEditColor();                            // 20261028 ZJH 编辑图形（ROI 拖框、画笔、选点）：亮蓝，与判定的绿 / 红分开
double overlayLineWidth(abi::OverlayColor color);     // 20261028 ZJH 本色线宽（逻辑像素）：OK / 参考 2、NG 3（NG 更显眼）
int overlayLinePx(double dLogical, double dDpr);      // 20261028 ZJH 逻辑像素 × 屏幕缩放比 → 物理像素（HALCON 窗口按物理像素画），至少 1
int overlayFontPx(double dDpr);                       // 20261028 ZJH 叠加文字字号（物理像素）= 13 逻辑像素 × 缩放比
QString overlayHalconFont(double dDpr);               // 20261028 ZJH HALCON set_font 串「Microsoft YaHei UI-Normal-<px>」（FONTNAME-STYLE-像素）

// 20260914 ZJH M0-T5（叠加防护）：这个图元的坐标能不能安全地交给绘图 API。
// 只在**这一种图元真正会读到的字段**上判有限性（Polyline/Rect 看 pts，Circle 看 dRow/dCol/dRadius，
// Text 看锚点——pts 非空取 pts[0]，否则取 dRow/dCol），未参与的字段是垃圾也放行：OverlayItem 是几种图元
// 共用的一个结构，一律要求全字段有限会把画得出来的好图元一起挡掉。半径另加「非负」一条（负半径与 NaN 同源，
// 都是拟合失败算出来的垃圾数；零半径保留，那是有意义的退化圆）。
//
// 为什么必须有这道闸：算子把「量不出来」写成 NaN 是本项目既定约定（abi::CheckItem 的缺值就是 NaN）。
// HALCON 的 DispCircle/DispPolygon 收到 NaN 会**抛异常**，异常从 drawOverlays 抛到 redraw() 的 try 里，
// 紧跟其后的 FlushBuffer() 被整段跳过——屏幕冻在上一张好图上，操作员以为还在实时刷新。同一个机理
// DisplayPack.cpp 里分析过一次（那次是未初始化的 HImage）。另外 static_cast<Hlong>(NaN) 是未定义行为。
//
// 本函数**不**判「图元有没有意义」（点数够不够成折线/矩形）：那是各视图自己的早退，判两遍只会让口径分叉
bool overlayDrawable(const abi::OverlayItem& item);

// 20260904 ZJH ROI 形状写在 ParamSpec::lstEnumText[0]（设计 §2.4）；没写按 rect1 兜底
QString roiShapeOf(const abi::ParamSpec& spec);

// 20260904 ZJH ROI JSON ↔ HALCON drawing object 的参数序列
//   rect1  → row1, col1, row2, col2
//   rect2  → row, col, phi, len1, len2
//   circle → row, col, radius
//   ellipse → row, col, phi, ra, rb          （20260914 ZJH M1-T6；长半轴 ra 沿 phi）
//   annulus → row, col, rIn, rOut            （20260914 ZJH M1-T6；rIn ≥ rOut 时 drawingParamsToRoi 返回空表 = 取消）
// 缺键返回 false 并把缺的键名写进 pErr（方案手写坏了要看得见，不能静默补 0）
bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr);
// 20260904 ZJH 反向：参数个数不对返回空表，调用方保留原值
QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params);

// 20260914 ZJH M1-T6：ROI 的一行人读摘要（"row,col,radius = 100,100,40"）。原是 PropertyPanel.cpp 里的文件级函数，
// 「区域」页也要同一份文案，搬到这里成为唯一出处并补上 ellipse / annulus / polygon（多边形只报顶点数）。
// 缺键时 QVariantMap::value 返回无效 QVariant，toString() 是空串——不崩，只是摘要里那一位空着。未知形状返回空串
QString roiSummaryText(const QString& strShape, const QVariantMap& roi);

// 20260930 ZJH 方案 G（用户 09-30：像猫头鹰那样框选——按下 ROI 按钮后**直接在图上拖出新框**）。
// 按下点 (dRow0, dCol0)、松手点 (dRow1, dCol1)（图像坐标）→ 这个形状的 ROI（键名同 roiToDrawingParams 那张表）：
//   rect1   两点围成的轴向矩形
//   rect2   同一个矩形、角度 0（画完再拖手柄转）
//   circle  按下点是圆心、到松手点的距离是半径
//   ellipse 按下点是中心、两个方向的偏移是两个半轴（角度 0）
//   annulus 外径同 circle、内径取外径的一半
// 框太小（矩形任一边、半径、半轴 < 2 像素——多半是手滑点了一下）或形状不支持拖画（polygon 等）返回空表，调用方按「没画成」处理
QVariantMap roiFromDrag(const QString& strShape, double dRow0, double dCol0, double dRow1, double dCol1);

// 20260930 ZJH 方案 G：框的时候旁边显示的**数值框**（猫头鹰右下角那块「Rectangle（矩形） X Y W H」）。
// 把 ROI 换成给人看、给人改的几个数：矩形 X / Y / 宽 / 高，旋转矩形 X / Y / 角度（度）/ 长 / 宽（= 两倍半长），
// 圆 X / Y / 半径，椭圆 X / Y / 角度 / 长半轴 / 短半轴，圆环 X / Y / 内半径 / 外半径。X 是列、Y 是行（与读数一致）。
// 顺序固定，roiFromFields 按同一顺序换回。polygon 等不支持的形状返回空表（数值框整块不出）
struct RoiField {
    QString strLabel;        // 框前的短名（已翻译）
    double  dValue = 0.0;    // 当前值
    int     nDecimals = 1;   // 显示几位小数（角度 2 位，像素 1 位）
};
QVector<RoiField> roiFields(const QString& strShape, const QVariantMap& roi);  // 20261031 ZJH 按形状把 ROI 拆成数值框要显示的几个数
// 逆：按 roiFields 的顺序把几个数换回 ROI。个数不对、宽高 / 半径不为正、内径不小于外径时返回空表（调用方不写）
QVariantMap roiFromFields(const QString& strShape, const QVector<double>& vecValues);

// 20260907 ZJH SM P2 Task 6：多边形 ROI（"polygon" 形状，roi = {"rows":[...],"cols":[...]}）与 HALCON
// xld drawing object 顶点数组（HTuple）互换，供 HalconView::beginRoiEdit/endRoiEdit 与 Task 7/8 的编辑
// 会话复用。roi 是 UI/桥两侧都要过的 JSON 结构，HTuple 是 CreateDrawingObjectXld/GetDrawingObjectParams
// 认的类型，两套表示各管一段，这三个函数是唯一的换算口子
// 至少 3 个顶点才成多边形；rows/cols 数量必须一致——手写/回填的 roi 一旦有一处不对，pErr 里说清楚是哪一种
bool polygonRoiToTuples(const QVariantMap& roi, HalconCpp::HTuple* pRows, HalconCpp::HTuple* pCols, QString* pErr);
// 20260907 ZJH 反向：HTuple 顶点数组 → roi map，用于 endRoiEdit 把 drawing object 编辑完的结果包回 JSON
QVariantMap tuplesToPolygonRoi(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols);
// 20260907 ZJH 生成正 nVertices 边形的 roi（用作多边形 ROI 的默认初值）：顶点 k 的角度从正上方起顺时针
// 分布，row = 圆心行 − 半径·cos(2πk/n)，col = 圆心列 + 半径·sin(2πk/n)（HALCON 行列坐标系：行向下、列向右）
QVariantMap regularPolygonRoi(int nVertices, double dCenterRow, double dCenterCol, double dRadius);

// 20261111 ZJH 按下点相对正在编辑的 ROI 落在哪（用户 11-11「模板页图放大后不能拖动图像」：编辑态空白处左键拖要平移，
// 按在图形 / 手柄上仍交给 HALCON）。三态，调用方只在 Outside 时才自己接这一下：
//   Inside  —— 落在图形外接框外扩 dMargin 之内（图形本身、边、手柄都算这一档）
//   Outside —— 落在外扩之后的外接框以外
//   Unknown —— 说不清：形状不认识、缺键、顶点对不上、数不是有限值、余量非法——一律不抢，交给 HALCON
// 外接框口径（宁大勿小，但不能大到把图形外的大片空白算成里面）：rect1 两角；
// rect2 评审 M1：点转到框自己的方向上，沿 len1 轴的分量 ≤ |len1| + 余量 且 沿 len2 轴的分量 ≤ |len2| + 余量（phi 约定同 HALCON gen_rectangle2：
//   len1 方向 (行, 列) = (−sinφ, cosφ)、len2 方向 = (−cosφ, −sinφ)；缺 phi 说不清）；
// circle 中心 ± 半径；ellipse 评审 M1：转过之后的外接框，半高 = √((ra·sinφ)² + (rb·cosφ)²)、半宽 = √((ra·cosφ)² + (rb·sinφ)²)（缺 phi 说不清）；
// annulus 中心 ± max(内径, 外径)（外圆为准，内圆被拖大也盖住）；polygon 顶点外接框。
// (dRow, dCol) 是图像坐标（不钳到图内），dMargin 是图像像素（调用方按屏幕缩放与倍率把逻辑像素换过来）
enum class RoiHit : int { Inside = 0, Outside = 1, Unknown = 2 };
RoiHit roiHitAt(const QString& strShape, const QVariantMap& roi, double dRow, double dCol, double dMargin);

}
