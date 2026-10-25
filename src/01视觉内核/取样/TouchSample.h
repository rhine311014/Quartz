#pragma once
// ============================================================================
// 20261012 ZJH Q5 easyTouch 式取样与一键调优（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §1）。
// 对标 MVTec MERLIC 的 easyTouch / easyTouch+：鼠标停在工具图像的某条边上，就近找出候选（卡尺的单边 / 边对、找圆的圆、
// 拟合直线的线段），给出 ROI 与参数的建议、图上预览与一句话；单击确认后由界面把建议写进工具参数。
// 一键调优：ROI 不动，按当前图估对比度 → 阈值、极性、边缘完整性。
// 本模块纯 HALCON + Qt Core，不碰界面；参数键照插件写一份——界面层不能包含检测工具的头文件，
// 键名的一致性由合同用例（TestTouchContract、TestTouchObjects、TestTouchReaders：装真插件、把建议喂进去跑）钉住。
// 线程：无状态纯函数，任意线程可调；HALCON 对象都是本次调用的局部量。
// 20261021 ZJH Q16b（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md）：再加斑点、三个匹配、一维码、二维码、OCR 七类——
// 斑点按光标下的件定灰度 / 面积范围（Ctrl 单击放宽本工具），匹配按件定模型框（在模板制作页用），读码 / OCR 定读码 / 识别框与极性等；
// 实现在 TouchObjects.cpp / TouchReaders.cpp（内部件 TouchInternal.h），对外仍只有本头文件
// ============================================================================
#include "Overlay.h"   // abi::OverlayItem：预览图元
#include "Frame.h"     // 20261026 ZJH P2-c1：abi::Frame（touchSourceImageOf 按相机挑帧）

#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::vision::touch {

// 20261012 ZJH 取样的工具类别（Q5 先做前三类，设计 §0；20261021 ZJH Q16b 加后七类）
enum class TouchTool : int {
    None = 0,          // 不支持取样的工具
    Caliper = 1,       // 卡尺（类型 Caliper）：单边找位 / 边对量宽
    Circle = 2,        // 找圆（类型 FindCircle）
    Line = 3,          // 拟合直线（类型 FitLine）
    Blob = 4,          // 20261021 ZJH 斑点（类型 Blob）：按光标下的件定灰度 / 面积范围
    ShapeMatch = 5,    // 20261021 ZJH 形状匹配（类型 ShapeMatch）：按件定模型框
    NccMatch = 6,      // 20261021 ZJH 灰度匹配（类型 NccMatch）
    DeformMatch = 7,   // 20261021 ZJH 形变匹配（类型 DeformableMatch）
    BarCode = 8,       // 20261021 ZJH 一维码（类型 BarCode）：读码框与码制
    DataCode = 9,      // 20261021 ZJH 二维码（类型 DataCode）：读码框、极性、镜像
    Ocr = 10,          // 20261021 ZJH OCR（类型 Ocr）：识别框、极性与分割参数
    ColorClass = 11,   // 20261021 ZJH Q16c 颜色识别（类型 ColorRecognize）：教颜色——按光标处一块颜色写 classes（Ctrl 并进同名类）
};

// 20261012 ZJH 工具类型 id → 取样类别（别的 → None）
TouchTool touchToolOf(const QString& strType);
// 20261012 ZJH Q5 评审 A-5：这类工具的 ROI 参数键（measureRoi / circleRoi / lineRoi / modelRoi / roi；斑点与 None → 空串）
QString touchRoiKey(TouchTool eTool);
// 20261012 ZJH 反查：取样类别 → 工具类型 id（None → 空串）
QString touchToolType(TouchTool eTool);

// 20261021 ZJH Q16b 设计 §1.1：界面要按类别分支的几处收成一张表
struct TouchTraits {
    bool bTunable = false;      // 有一键调优（卡尺、找圆、拟合直线；取舍 B-c）
    bool bCtrlWidens = false;   // Ctrl 单击 = 放宽本工具的范围（斑点，Q16-R2）；假 = 追加一个同类工具（Q5-R2）
    bool bModelBox = false;     // 建议是模型框、归「模板制作」页（三个匹配，取舍 B-b）
    bool bWritesRoi = false;    // 建议含 ROI（斑点只定灰度 / 面积、区域不动，取舍 B-d）
};
TouchTraits touchTraits(TouchTool eTool);

// 20261012 ZJH 取样选项（宿主按视图缩放与工具当前参数给）
struct TouchOptions {
    double  dPickRadiusPx = 6.0;     // 光标找边的半径（图像像素；宿主把屏幕约 8 px 按缩放换算过来）
    double  dSearchHalfPx = 160.0;   // 局部窗口半宽（图像像素；边对找对边、找线 / 找圆的第一遍）
    QString strCaliperMode;          // 卡尺当前模式：pairs（边对，缺省）/ pos（单边）
    double  dSigma = 1.0;            // 工具当前的平滑 σ（量测用；建议里夹到 ≤ 0.5 × 量测半长）
    QString strEdgeSelect;           // 20261012 ZJH Q5 评审 A-6：卡尺单边找位选哪条（first / last / strongest；空 = first）
    QVariantMap mapCur;              // 20261021 ZJH Q16b：工具当前的全部参数（斑点看分割方式、读码看码制 / 档位、OCR 看分割方式与闭运算核）
};

// 20261012 ZJH Q5-T5 按工具当前参数补全取样选项：卡尺模式、σ（没写 / 不合法取缺省）；拾取半径与窗口半宽由宿主按缩放给
TouchOptions touchOptionsFrom(const QVariantMap& curParams, double dPickRadiusPx, double dSearchHalfPx);
// 20261021 ZJH Q16b 评审 B-11：按视图缩放补全（编辑器与模板页共用一份换算）。dLogicalZoom = 逻辑像素 / 图像像素；
// 屏幕上约 8 个逻辑像素以内算「在光标上」（夹 2–40 图像像素）、局部窗口约 160 个逻辑像素（夹 80–400）
TouchOptions touchOptionsAtZoom(const QVariantMap& curParams, double dLogicalZoom);
// 20261012 ZJH Q5-T5 Ctrl 追加同类工具时新工具要照抄的键 = 喂给取样选项的那几个（卡尺的模式与 σ，找圆 / 拟合直线的 σ；
// 20261021 ZJH Q16b：一维码的码制 / 清单 / 模块宽，二维码的类型 / 清单 / 档位，OCR 的分割方式 / 字体 / 闭运算核 / 字宽字高下限）：
// 建议是按它们算的，照抄过去新工具量出来才与预览一致。curParams 里没有的键不出现；斑点不追加（放宽）、匹配在模板页，都是空表
QVariantMap touchCarryParams(TouchTool eTool, const QVariantMap& curParams);

// 20261012 ZJH Q5 评审 A-4：图像源节点从这一帧给工具的那张图（同 ImageSourceTool 的相机来源：帧组按帧序号取第 k 帧、−1 = 整组原样；
// toGray 时多通道转灰度，整组不转）。sourceParams = 图像源节点的参数（没写的按插件缺省：相机、第 0 帧、转灰度）。
// 帧序号越界、单帧却要第 k 帧、来源是文件 / 文件夹（像素不在这一帧里）时返回未初始化的图，pWhy 写原因
HalconCpp::HImage touchSourceImage(const HalconCpp::HImage& hoFrame, int nGroupFrames, const QVariantMap& sourceParams, QString* pWhy);
// 20261026 ZJH P2-c1 评审 I2：先按图像源的「相机」（sourceParams.camera）从画面这一帧里挑那台的帧（同图像源算子：abi::frameOfCamera），再照上面现做。
// pFrame 空（画面是静态图）时用 hoBase；有帧但这一轮里没有那台的：交回空图、说「先试跑一次」（不悄悄拿主相机的像素）
HalconCpp::HImage touchSourceImageOf(const abi::Frame* pFrame, const HalconCpp::HImage& hoBase, const QVariantMap& sourceParams, QString* pWhy);
// 20261012 ZJH Q5 评审 A-5 / B-3：跟随基准的工具，ROI 写在参考系里；hoBase 把参考系变到这一帧（同工具运行时：中心过 transformBasePoint、
// 方向加基准的旋转、尺寸乘长度缩放）。FromBase = 参考系 → 这一帧（调优前摆量测框）；ToBase = 这一帧 → 参考系（取样写进工具前）
QVariantMap touchRoiFromBase(TouchTool eTool, const QVariantMap& roiRef, const HalconCpp::HHomMat2D& hoBase);
QVariantMap touchRoiToBase(TouchTool eTool, const QVariantMap& roiImg, const HalconCpp::HHomMat2D& hoBase);

// 20261012 ZJH 一次取样 / 一键调优的建议。键名照工具参数（roi 是 ROI 参数的值，params 是其余要改的键）
struct TouchProposal {
    bool bOk = false;                       // 找到了 / 算成了
    TouchTool eTool = TouchTool::None;      // 哪类工具
    QString strRoiKey;                      // ROI 参数键："measureRoi" / "circleRoi" / "lineRoi"（一键调优不改 ROI 时为空）
    QVariantMap roi;                        // ROI 的值（rect2：row / col / phi / len1 / len2；circle：row / col / radius）
    QVariantMap params;                     // 其余要改的键（threshold、transition、sigma、measureLength1、minScore …）
    QVector<abi::OverlayItem> vecPreview;   // 预览图元（图像坐标，x = 列、y = 行；颜色由视图按状态定）
    int nPolarity = 0;                      // 1 / −1：选中对象的明暗口径（Ctrl 追加时与上一次比，相反给红色提示）；0 不定
    double dContrast = 0.0;                 // 估计的边缘对比度（量测幅值，灰度 / 像素）
    double dCompleteness = 0.0;             // 找圆 / 找线：有边的量测区占比（0–1）
    QString strSummary;                     // 一句话：「单边 · 暗→亮 · 对比度 56」
    QString strWhy;                         // 没找到 / 算不成的原因
    bool bPoor = false;                     // 20261021 ZJH Q16b：能写但不理想（模型框里边太少、纹理太弱）——预览画红、照样能写（MERLIC 用颜色表示适用度）
};

// 20261012 ZJH 光标处取样。hoImage = 工具读的那张图（多通道取第一通道）；(dRow, dCol) = 光标的图像坐标。
// 返回: bOk 真时 roi / params / vecPreview / strSummary 有效；假时 strWhy 说原因（光标附近没有边、光标那一侧没有对边……）
TouchProposal touchPropose(const HalconCpp::HImage& hoImage, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt);

// 20261012 ZJH 一键调优：ROI 不动（roi 空 = 用 curParams 里的 ROI），按工具当前的量测摆法在 hoImage 上取样，
// 估对比度 → 阈值、极性、找圆 / 找线的最小分数（裁定 Q5-R7：不动 ROI、σ、量测框尺寸）。
// 返回: bOk 真时 params 只含真变了的键（空 = 已是合适的值），strSummary 写「阈值 20 → 34 · …」；
//       假时 strWhy 说原因（框里量不到边、边太弱：对比度不到噪声的 2 倍——这时不改阈值）
TouchProposal touchTune(const HalconCpp::HImage& hoImage, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams);

// 20261012 ZJH 写参数前预检：建议（roi + params）叠在工具当前参数 curParams 上，核跨键约束与取值范围
// （sigma ≤ 0.5 × 量测半长、阈值 [1, 255]、ROI 尺寸为正有限……）。工位 applyParams 整份拒收时只落一条告警、界面看不出来，所以写之前先核。
// 返回: 合法为真；不合法为假，pWhy 写原因
bool touchValidate(TouchTool eTool, const QVariantMap& roi, const QVariantMap& params, const QVariantMap& curParams, QString* pWhy);

// 20261021 ZJH Q16b 斑点放宽（Ctrl 单击，Q16-R2）：新建议叠在工具当前参数上取并集（灰度区间、面积范围取并，掩码取大、偏移取小）；
// 明暗与本工具相反时返回失败（取舍 B-i：并起来就是整幅灰度）。不是斑点的建议原样交回
TouchProposal touchWiden(const TouchProposal& p, const QVariantMap& curParams);

}   // namespace quartz::vision::touch
