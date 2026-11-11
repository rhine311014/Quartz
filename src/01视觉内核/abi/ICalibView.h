#pragma once
#include <HalconCpp.h>
#include <QCoreApplication>   // 20261021 ZJH Q16c：rectifyMap 缺省实现的原因串（翻译）
#include <QString>   // 20261021 ZJH Q16c：rectifyMap 的原因串
namespace quartz::abi {

// 20261021 ZJH Q16c（设计 R3，取舍 C-e）：「原图 → 校正图」映射（gen_image_to_world_plane_map 的结果）与校正图的几何
struct RectifyMap {
    HalconCpp::HImage hoMap;       // 映射图（map_image 用）
    int    nWidth = 0;             // 校正图宽（px）
    int    nHeight = 0;            // 校正图高（px）
    double dPixelMm = 0.0;         // 校正图一个像素的世界尺寸（mm / px，行列相同）
    double dOriginRow = 0.0;       // 世界原点（标定板坐标系原点）在校正图里的行
    double dOriginCol = 0.0;       // 列（校正图列向 = 世界 X、行向 = 世界 Y，同本接口的坐标口径）
};
// 20260902 ZJH 算子访问标定的只读接口（对位扩展的落点，spec §15）。S5 才有实现；没有标定时 hasScale 为 false
//
// ============================================================================
// 20260913 ZJH M5：尾部追加点级映射。**为什么非加不可**（设计规格 §2.2）——
//
// 原来的三个函数把标定压成一个 `HHomMat2D`，那是 2×3 **仿射**：只能表达比例、旋转、平移、剪切。
// 它**装不下**径向畸变（半径的偶次项）与像面倾斜（Scheimpflug）带来的透视项。半导体测量要的是
// 微米级读数，拿一阶近似去承载标定板标出来的非线性模型，等于先把结果做坏再交给下游。
//
// 所以本次追加五个函数，走的是点级映射（内部由 image_points_to_world_plane / 投影变换实现），
// 并新增 nonlinear() 让调用方**问得出**「那个矩阵到底是不是近似」。
//
// 既有三个函数一个不动，语义只做一处澄清：nonlinear() 为 true 时，worldFromPixel() 是整幅图上的
// **最小二乘一阶近似**，只给「必须拿到一个矩阵」的旧调用方（叠加层预览、粗略换算）用；要读数就用
// pixelToWorldMm / lengthMmAt。
//
// ABI 安全性论证（给架构线看）：追加虚函数改的是 vtable **尾部**，既有三个槽位序号不变；仓库内
// 零个算子调用过本接口，且新槽位老插件根本不知道其存在、无法调用。头文件原注释「新虚函数只准追加
// 在末尾」正是为此写的，故 kAbiVersion 不动。架构线若判定要升版，改一个常量即可，本线无异议。
//
// 坐标口径（**全接口唯一约定，实现与调用方都按这条**）：
//   · 像素侧第一坐标是 row、第二坐标是 col（与仓库其余部分、BaseTransform.h 一致）；
//   · 世界侧 X 轴平行于 col（向右为正）、Y 轴平行于 row（向下为正），单位 **mm**；
//   · 于是 (row, col) → (X, Y) 天然是一次坐标交换，scale 模式的矩阵是 [0 s 0; s 0 0]（行列式为负），
//     这不是写反了，是这条约定的必然结果。CalibTable 的用例把它钉死了。
// ============================================================================
class ICalibView {
public:
    virtual ~ICalibView() = default;  // 20261031 ZJH 虚析构：经接口指针销毁实现类
    virtual bool hasScale() const = 0;  // 20261031 ZJH 有没有可用的标定（没有时下面几个函数的结果不可用）
    virtual double mmPerPixel() const = 0;  // 20261031 ZJH 整幅图的平均比例，mm 每像素
    virtual HalconCpp::HHomMat2D worldFromPixel() const = 0;  // 20261031 ZJH 像素到世界的 2×3 矩阵，非线性标定下只是近似
    // 新虚函数只准追加在末尾

    // 20260913 ZJH M5 追加 ①：worldFromPixel() 是不是只是一阶近似。
    // scale / nPoint(仿射) 模式为 false（矩阵就是模型本身，精确）；nPoint(投影) 与 plate 模式为 true
    virtual bool nonlinear() const = 0;

    // 20260913 ZJH M5 追加 ②：像素点 → 世界坐标（mm）。**这是非线性标定下唯一精确的取数口**。
    // 返回 false = 没有标定或 HALCON 调用失败；此时 *pXMm / *pYMm 写 NaN，调用方不必自己判空
    virtual bool pixelToWorldMm(double dRow, double dCol, double* pXMm, double* pYMm) const = 0;

    // 20260913 ZJH M5 追加 ③：世界坐标（mm）→ 像素点。标定校验、把机械坐标画回图上要用。
    // 返回 false 的含义同上
    virtual bool worldMmToPixel(double dXMm, double dYMm, double* pRow, double* pCol) const = 0;

    // 20260913 ZJH M5 追加 ④：一段像素长度换算成 mm。**必须给锚点与方向**——非线性标定下
    // 「1 px 等于多少 mm」在画面不同位置、不同方向上并不相等，只给一个长度是问不出答案的。
    // dDirRad 的角度约定与拟合直线/位置修正同源：行向下为正，故方向向量取 (−sin, cos) 配 (row, col)。
    // 实现走「把这一段的两个端点各自精确映到世界再求距离」，不是局部雅可比近似——同样的代价，精确的结果。
    // 无标定或失败返回 NaN（不返回 0：0 会被当成「量到了，就是零」，是最难查的一种错值）
    virtual double lengthMmAt(double dRow, double dCol, double dLenPx, double dDirRad) const = 0;

    // 20260913 ZJH M5 追加 ⑤：一块像素面积换算成 mm²。面积没有方向，锚点处的局部雅可比行列式就是
    // 完整答案（面积的一阶量本来就是行列式），故这里确实是局部近似——斑点面积横跨大畸变区时会有偏差，
    // 要精确请改用轮廓逐点映射后算面积（那是节点层的事，不进本接口）。无标定或失败返回 NaN
    virtual double areaMm2At(double dRow, double dCol, double dAreaPx2) const = 0;

    // 20261021 ZJH Q16c 追加 ⑥（设计 R3，取舍 C-e）：按这个标定出「原图 → 校正图」映射（去畸变、去倾斜）。
    // 只有带内参与位姿的标定（标定板模式）做得出；别的返回假并在 pWhy 说原因。nImgW / nImgH = 待校正的图幅。
    // 不是纯虚函数：给个缺省（不支持），用例里的假实现与以后别的实现不必非补不可；只追加在末尾，老插件的虚表不受影响
    virtual bool rectifyMap(int nImgW, int nImgH, RectifyMap* pOut, QString* pWhy) const {
        (void)nImgW;  // 20261031 ZJH 缺省实现用不到参数，显式丢弃以免未用告警
        (void)nImgH;  // 20261031 ZJH 同上
        (void)pOut;   // 20261031 ZJH 同上
        if (pWhy) *pWhy = QCoreApplication::translate("ICalibView", "这个标定不支持出校正图");  // 20261031 ZJH 调用方要原因就写「不支持」
        return false;  // 20261031 ZJH 缺省一律做不出校正图
    }

    // 20261111 ZJH 两层共存追加 ⑦：hasScale() 为假时的人话原因。「根本没有标定」返回空串（调用方自己说「没有标定」）；
    // 「有标定但不能用」才有内容——例如映射是在旧内参去畸变后的像素上做的、内参重做过：「内参变了，映射要重做」。
    // 不是纯虚函数：缺省返回空串，老实现与用例里的假实现不必补
    virtual QString unusableReason() const { return QString(); }

    // 20261111 ZJH 两层共存追加 ⑧：一句给人看的状态说明（没有要说的返回空串）：叠用中 / 映射没和内参叠用（把映射重做一次就能叠用）/ 映射要重做。
    // 工位像素当量那一栏等界面显示用；缺省返回空串
    virtual QString statusNote() const { return QString(); }
};

// 20261111 ZJH P4（用户 11-11：多路检测工位每台相机各自一份标定）：一个节点此刻该用的标定。
// 宿主装配时沿「数值 / 图是从哪张图上来的」把每个节点绑到它的来源相机，再取那台相机的标定；工具经 RunContext::pCalibs 按节点名问。
struct CalibBinding {
    const ICalibView* pCalib = nullptr;   // 本节点那台相机的标定；空 = 没有可用的标定（原因看 strWhy，strWhy 也空 = 单相机工位没标定，工具说自己的老句子）
    QString           strWhy;             // 不能给标定的人话原因：输入来自几台不同相机（先各自换算成毫米再合并）、这一路（相机 X）没有标定、一路经过几何校正一路没有
    QString           strCamera;          // 来源相机名（空 = 主相机 / 单相机工位）：错误文案与界面用
    QString           strRectifyNode;     // 输入链上经过的几何校正（Rectify mode = calib）节点名；空 = 没经过。经过时节点量到的像素坐标是校正图坐标，不能再按原图去畸变
};

// 20261111 ZJH P4：按节点名问标定的来源（StationRunner / 本地试跑各自实现）。RunContext 末尾追加的 pCalibs 指向它，空 = 宿主没给（算子退回 pCalib）
class ICalibSource {
public:
    virtual ~ICalibSource() = default;   // 20261111 ZJH 虚析构
    virtual CalibBinding bindingOf(const QString& strNode) const = 0;   // 20261111 ZJH 这个节点的标定绑定；节点不在流程里按主相机处理
};
}
