// 20261029 ZJH 全仓审核 P3a：三个匹配节点（形状匹配 02 / 灰度匹配 33 / 形变匹配 34）输出的 row/col 到底是不是
// 「参考点在当前图上的实际像素位置」——还是 HALCON 原值（位姿口径，带旋转时差 (R−I)·(0.5, 0.5)，180° 约 1.41 px）。
// 真值不借 HALCON 的任何口径：图由本文件的超采样渲染器按连续几何直接画出（像素 (r,c) 覆盖 [r−0.5, r+0.5]×[c−0.5, c+0.5]，
// 与 area_center / 亚像素边缘同一个「像素中心在整数坐标」约定），件的运动用纯数学的点变换（AffineTransPoint2d）给出，
// 参考点被搬到哪就是 move(参考点)。渲染器本身的口径由「亮圆灰度重心 = move(圆心)」自证。
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20261029 ZJH transformBasePoint：下游消费 base 的像素口径
#include "CheckItem.h"       // 20261029 ZJH 审核 P3b1：kFieldOverlay 键名
#include "Overlay.h"         // 20261029 ZJH 审核 P3b1：overlaysFromList 读四角框
#include "PluginHost.h"      // 20261029 ZJH 从插件目录装算子
#include "ResultTable.h"     // 20261029 ZJH 结果表
#include "ToolRegistry.h"    // 20261029 ZJH 按类型名建算子
#include <QCoreApplication>  // 20261029 ZJH applicationDirPath 定位插件目录
#include <QDir>              // 20261029 ZJH 临时目录
#include <QUuid>             // 20261029 ZJH 临时目录名去重
#include <QVariantMap>       // 20261029 ZJH ROI 参数
#include <HalconCpp.h>       // 20261029 ZJH 生成图像、矩阵
#include <algorithm>         // 20261029 ZJH 审核 P3b1：std::max 取四角最大偏差
#include <array>             // 20261029 ZJH 芯片方格灰度表
#include <cmath>             // 20261029 ZJH hypot / lround / cos / sin
#include <string>            // 20261029 ZJH MESSAGE 里的工具名（不流式输出 const char*，见 doctest INFO 坑）
#include <vector>            // 20261029 ZJH 渲染缓冲

using namespace quartz::vision;  // 20261029 ZJH 测试命名空间：注册表 / 插件宿主
using namespace quartz::abi;  // 20261029 ZJH ABI：结果表、ParamSet、BasePoint
using namespace HalconCpp;  // 20261029 ZJH HALCON C++ 绑定

namespace {  // 20261029 ZJH 本文件私有的工具函数
constexpr double kPi = 3.14159265358979323846;   // 20261029 ZJH 圆周率
constexpr Hlong kW = 260;                        // 20261029 ZJH 合成图宽
constexpr Hlong kH = 260;                        // 20261029 ZJH 合成图高
constexpr int kSub = 6;                          // 20261029 ZJH 每像素每轴超采样数（6×6 = 36 个采样点，边缘按覆盖率反走样）

// 20261029 ZJH 两种合成件：Part 给形状 / 灰度匹配与卡尺链路用（干净的台阶边，便于卡尺量一对边）；
// Chip 给形变匹配用（描述符档要几十个角点，Part 的角点不够）
enum class Pattern { Part, Chip };

// 20261029 ZJH 简单件（连续几何，参考图坐标）：暗底 40；亮矩形 rows[100,160] cols[90,170] 灰 200；
// 矩形内暗横条 rows[118,126] cols[105,155] 灰 60、左下暗方块 rows[140,152] cols[98,110] 灰 40；
// 矩形外右上亮圆 (88,158) r 9 灰 230——三处都打破旋转对称，角度在 360° 内唯一
double partAt(double dRow, double dCol) {
    double dGray = 40.0;                                                                     // 20261029 ZJH 底
    // 20261029 ZJH 亮矩形
    if (dRow >= 100.0 && dRow <= 160.0 && dCol >= 90.0 && dCol <= 170.0) dGray = 200.0;
    // 20261029 ZJH 矩形内暗横条
    if (dRow >= 118.0 && dRow <= 126.0 && dCol >= 105.0 && dCol <= 155.0) dGray = 60.0;
    // 20261029 ZJH 矩形内左下暗方块
    if (dRow >= 140.0 && dRow <= 152.0 && dCol >= 98.0 && dCol <= 110.0) dGray = 40.0;
    // 20261029 ZJH 矩形外右上亮圆
    if ((dRow - 88.0) * (dRow - 88.0) + (dCol - 158.0) * (dCol - 158.0) <= 81.0) dGray = 230.0;
    return dGray;                                                                            // 20261029 ZJH 这一点的灰度
}

// 20261029 ZJH 芯片方格的 81 个灰度（与 TestDeformableMatch 的 synthChip 同一个 LCG，30..230）
const std::array<double, 81>& chipGrays() {
    // 20261029 ZJH 只算一次的静态表
    static const std::array<double, 81> s_arrGray = [] {
        std::array<double, 81> arr{};                                                        // 20261029 ZJH 输出
        unsigned int nSeed = 12345u;                                                         // 20261029 ZJH LCG 种子
        // 20261029 ZJH 按行优先逐格取下一个随机数
        for (int i = 0; i < 81; ++i) {
            nSeed = nSeed * 1103515245u + 12345u;                                            // 20261029 ZJH LCG 一步
            arr[static_cast<size_t>(i)] = 30.0 + static_cast<double>((nSeed >> 16) % 201);   // 20261029 ZJH 30..230
        }
        return arr;                                                                          // 20261029 ZJH 交回整表
    }();  // 20261029 ZJH 立即调用，初始化静态表
    return s_arrGray;                                                                        // 20261029 ZJH 静态表的引用
}

// 20261029 ZJH 芯片件（连续几何）：灰 90 底；rows/cols [59.5,149.5) 上 9×9 个 10 px 方格；格子外暗圆 (45,190) r 7.5 灰 20
double chipAt(double dRow, double dCol) {
    double dGray = 90.0;                                                                     // 20261029 ZJH 底
    // 20261029 ZJH 落在方格区内：按格取灰度
    if (dRow >= 59.5 && dRow < 149.5 && dCol >= 59.5 && dCol < 149.5) {
        const int nR = static_cast<int>((dRow - 59.5) / 10.0);                              // 20261029 ZJH 第几行格
        const int nC = static_cast<int>((dCol - 59.5) / 10.0);                              // 20261029 ZJH 第几列格
        dGray = chipGrays()[static_cast<size_t>(nR * 9 + nC)];                              // 20261029 ZJH 这一格的灰度
    }
    // 20261029 ZJH 格子外的暗圆
    if ((dRow - 45.0) * (dRow - 45.0) + (dCol - 190.0) * (dCol - 190.0) <= 56.25) dGray = 20.0;
    return dGray;                                                                            // 20261029 ZJH 这一点的灰度
}

// 20261029 ZJH 件的运动（参考图坐标 → 当前图坐标，纯数学点变换）：绕 (dRotRow, dRotCol) 转 dAngleDeg（HALCON 约定：逆时针为正），再平移
HHomMat2D moveOf(double dAngleDeg, double dRotRow, double dRotCol, double dTr, double dTc) {
    HHomMat2D hoMat;                                                                         // 20261029 ZJH 输出
    hoMat.HomMat2dIdentity();                                                                // 20261029 ZJH 从单位阵起
    hoMat = hoMat.HomMat2dRotate(dAngleDeg * kPi / 180.0, dRotRow, dRotCol);                // 20261029 ZJH 先转
    return hoMat.HomMat2dTranslate(dTr, dTc);                                                // 20261029 ZJH 再平移（Tx 对行）
}

// 20261029 ZJH 按运动渲染当前图：每个像素 kSub×kSub 个采样点，逆变换回参考坐标取连续图案的灰度再平均；最后 3×3 高斯（对称核，不挪位置）
HImage render(Pattern ePat, const HHomMat2D& hoMove) {
    const HTuple htInv = hoMove.HomMat2dInvert().ConvertToTuple();                          // 20261029 ZJH 当前 → 参考 的 6 个系数
    const double dA00 = htInv[0].D(), dA01 = htInv[1].D(), dA02 = htInv[2].D();             // 20261029 ZJH 行 = A00·r + A01·c + A02
    const double dA10 = htInv[3].D(), dA11 = htInv[4].D(), dA12 = htInv[5].D();             // 20261029 ZJH 列 = A10·r + A11·c + A12
    std::vector<unsigned char> vecBuf(static_cast<size_t>(kW * kH));                         // 20261029 ZJH 8 位缓冲
    // 20261029 ZJH 逐行
    for (Hlong nR = 0; nR < kH; ++nR) {
        // 20261029 ZJH 逐列
        for (Hlong nC = 0; nC < kW; ++nC) {
            double dSum = 0.0;                                                               // 20261029 ZJH 采样灰度和
            // 20261029 ZJH 像素内行向采样
            for (int i = 0; i < kSub; ++i) {
                const double dQr = static_cast<double>(nR) - 0.5 + (i + 0.5) / kSub;        // 20261029 ZJH 采样点行
                // 20261029 ZJH 像素内列向采样
                for (int j = 0; j < kSub; ++j) {
                    const double dQc = static_cast<double>(nC) - 0.5 + (j + 0.5) / kSub;    // 20261029 ZJH 采样点列
                    const double dPr = dA00 * dQr + dA01 * dQc + dA02;                      // 20261029 ZJH 回到参考坐标的行
                    const double dPc = dA10 * dQr + dA11 * dQc + dA12;                      // 20261029 ZJH 回到参考坐标的列
                    dSum += (ePat == Pattern::Part) ? partAt(dPr, dPc) : chipAt(dPr, dPc);  // 20261029 ZJH 累加
                }
            }
            vecBuf[static_cast<size_t>(nR * kW + nC)] = static_cast<unsigned char>(std::lround(dSum / (kSub * kSub)));   // 20261029 ZJH 平均
        }
    }
    HImage hoImg;                                                                            // 20261029 ZJH 输出图
    hoImg.GenImage1("byte", kW, kH, vecBuf.data());                                          // 20261029 ZJH 拷贝缓冲进 HALCON
    return hoImg.GaussFilter(3);                                                             // 20261029 ZJH 3×3 二项核，对称、不挪位置
}

// 20261029 ZJH 纯数学点变换（与渲染器同一口径）：参考图上的点被件的运动搬到当前图哪里
BasePoint movePoint(const HHomMat2D& hoMove, double dRow, double dCol) {
    BasePoint pt;                                                                            // 20261029 ZJH 输出
    pt.dRow = hoMove.AffineTransPoint2d(dRow, dCol, &pt.dCol);                               // 20261029 ZJH 返回值是行、出参是列
    return pt;                                                                               // 20261029 ZJH 当前图坐标
}

// 20261029 ZJH 预测的「位姿口径 − 像素位置」：h − R·h，h = (0.5, 0.5)，R 取运动的线性部分
BasePoint poseMinusPixel(const HHomMat2D& hoMove) {
    const BasePoint pt0 = movePoint(hoMove, 0.0, 0.0);                                       // 20261029 ZJH 原点的像
    const BasePoint ptH = movePoint(hoMove, 0.5, 0.5);                                       // 20261029 ZJH h 的像
    BasePoint out;                                                                           // 20261029 ZJH 输出
    out.dRow = 0.5 - (ptH.dRow - pt0.dRow);                                                  // 20261029 ZJH h − R·h 的行分量
    out.dCol = 0.5 - (ptH.dCol - pt0.dCol);                                                  // 20261029 ZJH h − R·h 的列分量
    return out;                                                                              // 20261029 ZJH 交回
}

// 20261029 ZJH 两点距离
double distOf(const BasePoint& a, const BasePoint& b) { return std::hypot(a.dRow - b.dRow, a.dCol - b.dCol); }

// 20261029 ZJH 装插件
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;                                                                         // 20261029 ZJH 插件宿主
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261029 ZJH 装全部算子
}
// 20261029 ZJH 临时目录守卫：析构时整目录删掉
struct DirGuard {
    QString strDir;                                                                          // 20261029 ZJH 要删的目录
    ~DirGuard() { QDir(strDir).removeRecursively(); }                                        // 20261029 ZJH 收尾删除
};
// 20261029 ZJH 新建一个带标签的临时目录
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_mpp_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);  // 20261029 ZJH 系统临时目录下的唯一子目录
    QDir().mkpath(strDir);                                                                   // 20261029 ZJH 建出来
    return strDir;                                                                           // 20261029 ZJH 交回路径
}
// 20261029 ZJH rect1 参数
QVariantMap roi(double dR1, double dC1, double dR2, double dC2) { return {{"r1", dR1}, {"c1", dC1}, {"r2", dR2}, {"c2", dC2}}; }

// 20261029 ZJH 一套跑算子的上下文：表 + 帧 + 上下文，节点名可选
struct Rig {
    ResultTable table;                                                                       // 20261029 ZJH 结果表
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();                               // 20261029 ZJH 帧
    RunContext rc;                                                                           // 20261029 ZJH 运行上下文
    ToolContext ctx;                                                                         // 20261029 ZJH 算子上下文
    QString strNode;                                                                         // 20261029 ZJH 节点名
    Rig(const HImage& img, const QString& strNodeName) : ctx(rc), strNode(strNodeName) {  // 20261029 ZJH 绑定上下文与节点名
        pFrame->hoImage = img;                                                               // 20261029 ZJH 帧图
        table.setImage("图像源", "image", img);                                              // 20261029 ZJH 算子缺省从这里取图
        rc.frame = pFrame; rc.pTable = &table;                                               // 20261029 ZJH 接上表与帧
        ctx.strNode = strNode;                                                               // 20261029 ZJH 节点名
    }
    // 20261029 ZJH 读本节点某字段的第一个值（没有给 NaN）
    double d(const char* szField) const {
        const QVariantList lst = table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField));   // 20261029 ZJH 整列
        return lst.isEmpty() ? std::nan("") : lst[0].toDouble();                            // 20261029 ZJH 第一个值
    }
    // 20261029 ZJH 本节点的 base
    HHomMat2D base() const { return table.frameMat(strNode + QStringLiteral(".base")); }
};

// 20261029 ZJH 一次实测的读数
struct Probe {
    double dDevPoint = 0.0;    // 20261029 ZJH 输出的 row/col 与参考点真值之差（px）
    double dDevPose = 0.0;     // 20261029 ZJH 输出的 row/col 与「真值 + 位姿口径预测偏差」之差（px），≈0 说明输出是位姿口径
    double dDevBase = 0.0;     // 20261029 ZJH base 按像素口径把参考点映到哪、与真值之差（px）
    double dDevBaseFar = 0.0;  // 20261029 ZJH base 把远处另一点（亮圆心 / 暗圆心）映到哪、与真值之差（px）
    double dAngle = 0.0;       // 20261029 ZJH 节点报的角度（°）
    double dDevRaw = 0.0;      // 20261029 ZJH 改前口径：base 按 point_2d 映参考点（= HALCON 报的位姿原值）与真值之差（px）
};

// 20261029 ZJH 在当前图上跑一次已训练的匹配节点，算出 Probe；参考点 (dRefRow, dRefCol)、远点 (dFarRow, dFarCol) 都在参考图坐标
Probe probeOnce(ITool* pTool, const QString& strNode, const HHomMat2D& hoMove, const HImage& hoCur,
                double dRefRow, double dRefCol, double dFarRow, double dFarCol) {  // 20261029 ZJH 参考点与远点（参考图坐标）
    Rig rig(hoCur, strNode);                                                                 // 20261029 ZJH 当前图上下文
    const ToolStatus st = pTool->run(rig.ctx);                                               // 20261029 ZJH 跑一次
    REQUIRE_MESSAGE(st == ToolStatus::Ok, rig.ctx.strError.toStdString());                   // 20261029 ZJH 必须跑通
    REQUIRE_MESSAGE(rig.d("found") > 0.5, rig.ctx.strError.toStdString());                   // 20261029 ZJH 必须找到
    const BasePoint ptTrue = movePoint(hoMove, dRefRow, dRefCol);                            // 20261029 ZJH 参考点真值
    const BasePoint ptOut{rig.d("row"), rig.d("col")};                                       // 20261029 ZJH 节点输出的点
    const BasePoint ptPred = poseMinusPixel(hoMove);                                         // 20261029 ZJH 位姿口径预测偏差
    const BasePoint ptPoseExp{ptTrue.dRow + ptPred.dRow, ptTrue.dCol + ptPred.dCol};         // 20261029 ZJH 若输出是位姿口径，应在这里
    Probe p;                                                                                 // 20261029 ZJH 输出
    p.dDevPoint = distOf(ptOut, ptTrue);                                                     // 20261029 ZJH 点偏差
    p.dDevPose = distOf(ptOut, ptPoseExp);                                                   // 20261029 ZJH 与位姿口径预测之差
    p.dDevBase = distOf(transformBasePoint(rig.base(), dRefRow, dRefCol), ptTrue);           // 20261029 ZJH base 在参考点上的偏差
    p.dDevBaseFar = distOf(transformBasePoint(rig.base(), dFarRow, dFarCol), movePoint(hoMove, dFarRow, dFarCol));   // 20261029 ZJH base 在远点上的偏差
    p.dAngle = rig.d("angle");                                                               // 20261029 ZJH 角度
    BasePoint ptRaw;                                                                         // 20261029 ZJH 改前输出的那个点
    ptRaw.dRow = rig.base().AffineTransPoint2d(dRefRow, dRefCol, &ptRaw.dCol);               // 20261029 ZJH base = 位姿 ∘ 平移(−参考点)，point_2d 映参考点就是位姿原值
    p.dDevRaw = distOf(ptRaw, ptTrue);                                                       // 20261029 ZJH 改前点偏差
    return p;                                                                                // 20261029 ZJH 交回
}
}   // namespace

// 20261029 ZJH 先证渲染器口径：亮圆（Part）的灰度重心必须就在 move(圆心)，180° 与任意角都一样——否则下面所有「真值」都不可信
TEST_CASE("P3a 实测 ⓪ 渲染器口径自证：亮圆灰度重心 = 纯数学 move(圆心)（0° / 37.3° / 180°）") {
    // 20261029 ZJH 三个姿态
    for (const double dAngle : {0.0, 37.3, 180.0}) {
        const HHomMat2D hoMove = moveOf(dAngle, 131.2, 128.6, 5.3, -3.7);                   // 20261029 ZJH 绕 (131.2,128.6) 转再平移
        const HImage hoImg = render(Pattern::Part, hoMove);                                  // 20261029 ZJH 当前图
        const BasePoint ptTrue = movePoint(hoMove, 88.0, 158.0);                             // 20261029 ZJH 圆心真值
        HRegion hoWin;                                                                       // 20261029 ZJH 圆心周围半径 10.5 的窗
        hoWin.GenCircle(ptTrue.dRow, ptTrue.dCol, 10.5);  // 20261029 ZJH 窗心在真值处，半径罩住亮圆与 3×3 高斯的外扩
        double dRow = 0.0, dCol = 0.0;                                                       // 20261029 ZJH 灰度重心
        hoImg.ScaleImage(1.0, -40.0).AreaCenterGray(hoWin, &dRow, &dCol);                    // 20261029 ZJH 减掉底灰 40 再求灰度重心
        const double dDev = std::hypot(dRow - ptTrue.dRow, dCol - ptTrue.dCol);              // 20261029 ZJH 偏差
        MESSAGE("渲染器自证 " << dAngle << "°：重心 (" << dRow << ", " << dCol << ")，真值 (" << ptTrue.dRow << ", " << ptTrue.dCol << ")，偏差 " << dDev << " px");  // 20261029 ZJH 记录实测数字
        CHECK(dDev < 0.05);                                                                  // 20261029 ZJH 口径对齐到百分之几像素
    }
}

// 20261029 ZJH ① 形状匹配 / 灰度匹配：多个角度下输出点与 base 各自对不对
TEST_CASE("P3a 实测 ① 形状匹配 / 灰度匹配：row/col 与参考点实际像素位置之差、base 是否正确（0 / 7.5 / 37.3 / 90 / 180 / −135°）") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    const QString strDir = tempDir("sm");                                                    // 20261029 ZJH 临时目录
    DirGuard guard{strDir};                                                                  // 20261029 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                              // 20261029 ZJH 参考图
    render(Pattern::Part, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261029 ZJH 参考图落盘
    QString strErr;                                                                          // 20261029 ZJH applyParams 拒绝原因
    // 20261029 ZJH 形状匹配：全角度、整数框 → 训练域重心 = (122.5, 130)
    std::unique_ptr<ITool> pShape = registry.create(QStringLiteral("ShapeMatch"));
    REQUIRE(pShape);  // 20261029 ZJH 插件里必须有形状匹配
    {
        ParamSet ps;                                                                         // 20261029 ZJH 训练参数
        ps.set("refImage", strRef);                                                          // 20261029 ZJH 参考图
        ps.set("modelFile", strDir + QStringLiteral("/m.gshm"));                             // 20261029 ZJH 模型文件
        ps.set("modelRoi", roi(70, 75, 175, 185));                                           // 20261029 ZJH 整数框
        ps.set("trainRequest", 1);                                                           // 20261029 ZJH 训练一次
        ps.set("minScore", 0.6);                                                             // 20261029 ZJH 查找下限
        ps.set("angleStart", -180.0); ps.set("angleExtent", 360.0);                          // 20261029 ZJH 全角度
        REQUIRE_MESSAGE(pShape->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 训练必须成功
    }
    // 20261029 ZJH 灰度匹配：同一个框、全角度
    std::unique_ptr<ITool> pNcc = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pNcc);  // 20261029 ZJH 插件里必须有灰度匹配
    {
        ParamSet ps;                                                                         // 20261029 ZJH 训练参数
        ps.set("refImage", strRef);                                                          // 20261029 ZJH 参考图
        ps.set("modelRoi", roi(70, 75, 175, 185));                                           // 20261029 ZJH 整数框
        ps.set("minScore", 0.6);                                                             // 20261029 ZJH 查找下限
        ps.set("angleStart", -180.0); ps.set("angleExtent", 360.0);                          // 20261029 ZJH 全角度
        REQUIRE_MESSAGE(pNcc->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 训练必须成功
    }
    const double dRefRow = 122.5, dRefCol = 130.0;                                           // 20261029 ZJH 训练域重心（rows 70..175、cols 75..185 的中点）
    // 20261029 ZJH 逐个姿态
    for (const double dAngle : {0.0, 7.5, 37.3, 90.0, 180.0, -135.0}) {
        const HHomMat2D hoMove = moveOf(dAngle, 131.2, 128.6, 5.3, -3.7);                   // 20261029 ZJH 运动：转 + 亚像素平移
        const HImage hoCur = render(Pattern::Part, hoMove);                                  // 20261029 ZJH 当前图
        const BasePoint ptPred = poseMinusPixel(hoMove);                                     // 20261029 ZJH 位姿口径预测偏差
        const double dPred = std::hypot(ptPred.dRow, ptPred.dCol);                           // 20261029 ZJH 预测的模
        const Probe pS = probeOnce(pShape.get(), QStringLiteral("形状匹配"), hoMove, hoCur, dRefRow, dRefCol, 88.0, 158.0);   // 20261029 ZJH 形状匹配
        const Probe pN = probeOnce(pNcc.get(), QStringLiteral("灰度匹配"), hoMove, hoCur, dRefRow, dRefCol, 88.0, 158.0);    // 20261029 ZJH 灰度匹配
        MESSAGE("姿态 " << dAngle << "°（位姿口径预测偏差 " << dPred << " px）| 形状匹配 角 " << pS.dAngle << "：改前点偏差 " << pS.dDevRaw << "，点偏差 " << pS.dDevPoint  // 20261029 ZJH 记录本姿态两个算子的实测数字
                        << "，距位姿口径预测 " << pS.dDevPose << "，base 参考点 " << pS.dDevBase << " / 远点 " << pS.dDevBaseFar  // 20261029 ZJH 续：形状匹配
                        << " | 灰度匹配 角 " << pN.dAngle << "：改前点偏差 " << pN.dDevRaw << "，点偏差 " << pN.dDevPoint << "，距位姿口径预测 " << pN.dDevPose  // 20261029 ZJH 续：灰度匹配
                        << "，base 参考点 " << pN.dDevBase << " / 远点 " << pN.dDevBaseFar);  // 20261029 ZJH 续：灰度匹配 base
        CHECK(pS.dDevBase < 0.15);                                                           // 20261029 ZJH base 必须对（P2d1 已核，本次不动）
        CHECK(pN.dDevBase < 0.15);                                                           // 20261029 ZJH 同上
        CHECK(pS.dDevPoint < 0.15);                                                          // 20261029 ZJH 关键判据：输出点 = 参考点实际像素位置（改前 180° 偏 1.39）
        CHECK(pN.dDevPoint < 0.15);                                                          // 20261029 ZJH 同上（改前 180° 偏 1.39）
    }
    // 20261029 ZJH 穴位路（两个算子各有一份 runCavities，单独发 row/col/rows/cols）：180° 姿态，穴示教在参考点的真值处
    const HHomMat2D hoMove180 = moveOf(180.0, 131.2, 128.6, 5.3, -3.7);                     // 20261029 ZJH 180° 运动
    const BasePoint ptTrue180 = movePoint(hoMove180, dRefRow, dRefCol);                      // 20261029 ZJH 参考点真值
    const HImage hoCur180 = render(Pattern::Part, hoMove180);                                // 20261029 ZJH 当前图
    const QString strCav = QStringLiteral(R"js([{"r":%1,"c":%2}])js").arg(ptTrue180.dRow).arg(ptTrue180.dCol);   // 20261029 ZJH 一个穴
    // 20261029 ZJH 两个算子各跑一遍
    for (int k = 0; k < 2; ++k) {
        ITool* pTool = (k == 0) ? pShape.get() : pNcc.get();                                 // 20261029 ZJH 被测算子
        const QString strNode = (k == 0) ? QStringLiteral("形状匹配") : QStringLiteral("灰度匹配");   // 20261029 ZJH 节点名
        ParamSet ps;                                                                         // 20261029 ZJH 只加穴位（查找期参数，不重训）
        ps.set("refImage", strRef);  // 20261029 ZJH 参考图
        ps.set("modelRoi", roi(70, 75, 175, 185));  // 20261029 ZJH 整数框（与上面训练时同一个）
        ps.set("minScore", 0.6);  // 20261029 ZJH 查找下限
        ps.set("angleStart", -180.0); ps.set("angleExtent", 360.0);  // 20261029 ZJH 全角度
        // 20261029 ZJH 形状匹配要带上同一个模型文件与训练计数，否则算「建模输入改了」
        if (k == 0) { ps.set("modelFile", strDir + QStringLiteral("/m.gshm")); ps.set("trainRequest", 1); }
        ps.set("cavities", strCav);                                                          // 20261029 ZJH 示教一个穴
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 只加了穴位，必须接受
        Rig rig(hoCur180, strNode);                                                          // 20261029 ZJH 当前图上下文
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());  // 20261029 ZJH 跑通
        REQUIRE(rig.table.scalar(strNode + QStringLiteral(".cavityFilled")) == QVariantList{true});   // 20261029 ZJH 件归进了这个穴
        const double dDevCav = distOf(BasePoint{rig.d("row"), rig.d("col")}, ptTrue180);    // 20261029 ZJH 穴位路标量点偏差
        const QVariantList lstRows = rig.table.scalar(strNode + QStringLiteral(".rows"));    // 20261029 ZJH 按穴对齐的行
        const QVariantList lstCols = rig.table.scalar(strNode + QStringLiteral(".cols"));    // 20261029 ZJH 按穴对齐的列
        REQUIRE(lstRows.size() == 1); REQUIRE(lstCols.size() == 1);                          // 20261029 ZJH 一个穴
        const double dDevCavList = distOf(BasePoint{lstRows[0].toDouble(), lstCols[0].toDouble()}, ptTrue180);   // 20261029 ZJH 列表点偏差
        const double dDevCavBase = distOf(transformBasePoint(rig.base(), dRefRow, dRefCol), ptTrue180);         // 20261029 ZJH 穴位路 base 偏差
        MESSAGE(strNode.toStdString() << " 穴位路 180°：row/col 偏差 " << dDevCav << "，rows/cols 偏差 " << dDevCavList << "，base " << dDevCavBase << " px");  // 20261029 ZJH 记录穴位路实测数字
        CHECK(dDevCav < 0.15);                                                               // 20261029 ZJH 穴位路标量
        CHECK(dDevCavList < 0.15);                                                           // 20261029 ZJH 穴位路列表
        CHECK(dDevCavBase < 0.15);                                                           // 20261029 ZJH 穴位路 base 不变
    }
}

// 20261029 ZJH ② 形变匹配三档：局部（纯平移 base、无角度）、透视、描述符
TEST_CASE("P3a 实测 ② 形变匹配：局部 / 透视 / 描述符三档的 row/col 与参考点实际像素位置之差") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    const QString strDir = tempDir("dfm");                                                   // 20261029 ZJH 临时目录
    DirGuard guard{strDir};                                                                  // 20261029 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                              // 20261029 ZJH 参考图
    render(Pattern::Chip, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261029 ZJH 参考图落盘
    const double dRefRow = 105.0, dRefCol = 105.0;                                           // 20261029 ZJH 框 (50,50,160,160) 的训练域重心
    QString strErr;                                                                          // 20261029 ZJH 拒绝原因
    // 20261029 ZJH 一档一组姿态：局部档缺省角度窗 ±30°；透视档按姿态开 ±20° 的窗；描述符档本身旋转不变
    struct Case { const char* szMode; double dAngle; };
    const Case arrCases[] = {{"local", 0.0}, {"local", 25.0}, {"planar", 0.0}, {"planar", 25.0}, {"planar", 180.0},  // 20261029 ZJH 情形表：局部 0 / 25°，透视 0 / 25 / 180°，
                             {"descriptor", 0.0}, {"descriptor", 25.0}, {"descriptor", 90.0}, {"descriptor", 180.0}};  // 20261029 ZJH 描述符 0 / 25 / 90 / 180°
    // 20261029 ZJH 逐个情形
    for (const Case& c : arrCases) {
        const std::string strMode = c.szMode;                                                // 20261029 ZJH 模式名（std::string，不流式输出 const char*）
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));   // 20261029 ZJH 每个情形一个新实例（透视档按姿态开角度窗要重训）
        REQUIRE(pTool);  // 20261029 ZJH 插件里必须有形变匹配
        ParamSet ps;                                                                         // 20261029 ZJH 训练参数
        ps.set("mode", QString::fromStdString(strMode));                                     // 20261029 ZJH 模式
        ps.set("refImage", strRef);                                                          // 20261029 ZJH 参考图
        ps.set("modelRoi", roi(50, 50, 160, 160));                                           // 20261029 ZJH 整数框
        ps.set("minScore", strMode == "descriptor" ? 0.2 : 0.4);                             // 20261029 ZJH 与 TestDeformableMatch 同口径
        // 20261029 ZJH 透视档：角度窗罩住这个姿态
        if (strMode == "planar") { ps.set("angleStart", c.dAngle - 20.0); ps.set("angleExtent", 40.0); }
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 训练必须成功
        const HHomMat2D hoMove = moveOf(c.dAngle, 105.7, 104.2, 4.6, -3.3);                  // 20261029 ZJH 运动
        const HImage hoCur = render(Pattern::Chip, hoMove);                                  // 20261029 ZJH 当前图
        const BasePoint ptPred = poseMinusPixel(hoMove);                                     // 20261029 ZJH 位姿口径预测偏差
        const Probe p = probeOnce(pTool.get(), QStringLiteral("形变匹配"), hoMove, hoCur, dRefRow, dRefCol, 45.0, 190.0);   // 20261029 ZJH 实测
        MESSAGE("形变匹配 " << strMode << " " << c.dAngle << "°（位姿口径预测偏差 " << std::hypot(ptPred.dRow, ptPred.dCol) << " px）：角 " << p.dAngle  // 20261029 ZJH 记录本情形的实测数字
                            << "，改前点偏差 " << p.dDevRaw << "，点偏差 " << p.dDevPoint << "，距位姿口径预测 " << p.dDevPose << "，base 参考点 " << p.dDevBase << " / 远点 " << p.dDevBaseFar);  // 20261029 ZJH 续
        // 20261029 ZJH 局部档只记录不判：它只回位置、base 是纯平移（不建模旋转），0° 时位置本身就有约 0.2 px 的精度
        // 20261029 ZJH 审核 P3b1 实测：局部档 row/col = 向量场在模型原点处的值，偏差随亚像素平移与纹理落在 0.05–0.66 px（0° 也到 0.42），
        // 与 (A − I)·h 不相关——是算法精度不是口径问题，不改（适用范围写在 06检测工具 README「34形变匹配」节）
        if (strMode == "local") continue;
        CHECK(p.dDevPoint < 0.3);                                                            // 20261029 ZJH 透视 / 描述符：输出点 = 参考点实际像素位置（改前透视 180° 偏 1.46）
        // 20261029 ZJH 透视档 base 必须对（P3a 不动）；描述符档的 base 带旋转时曾偏 (A − I)·(0.5, 0.5)（90° 1.02、180° 1.30 px：
        // base 由 point_2d 口径的单应逼近、却按像素口径消费），审核 P3b1 已修，两档同一条判据（更细的远点 / bases / 四角框见 ④）
        CHECK(p.dDevBase < 0.15);                                                            // 20261029 ZJH 透视 / 描述符 base 都按像素口径对（改前描述符 90° 1.02、180° 1.30）
    }
}

// 20261029 ZJH 审核 P3b1 ④ 形变匹配透视 / 描述符两档：base（参考点 + 远处暗圆心）、bases[0]、叠加四角框都要落在实际像素位置。
// 改前：描述符档的单应由兴趣点（像素中心口径）对应解出，四角仿射逼近照搬成 base 后、下游却按像素口径（先 +0.5 再套再 −0.5）消费，
// 带旋转偏 (A − I)·(0.5, 0.5)（90° 1.02、180° 1.30 px），跟随它的所有 ROI 一起偏；透视档四角框按位姿口径画（180° 偏约 1.4 px，只影响显示）
TEST_CASE("P3b1 ④ 形变匹配透视 / 描述符：base、bases[0] 与四角框都落在实际像素位置（0 / 90 / 180°）") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    const QString strDir = tempDir("dfm4");                                                  // 20261029 ZJH 临时目录
    DirGuard guard{strDir};                                                                  // 20261029 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                              // 20261029 ZJH 参考图
    render(Pattern::Chip, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261029 ZJH 参考图落盘
    const double dRefRow = 105.0, dRefCol = 105.0;                                           // 20261029 ZJH 框 (50,50,160,160) 的训练域重心
    // 20261029 ZJH 模型框四个端点（参考图坐标），顺序与算子画框一致：左上、右上、右下、左下
    const double arrCornerRow[4] = {50.0, 50.0, 160.0, 160.0};                               // 20261029 ZJH 四角的行
    const double arrCornerCol[4] = {50.0, 160.0, 160.0, 50.0};                               // 20261029 ZJH 四角的列
    const QString strNode = QStringLiteral("形变匹配");                                      // 20261029 ZJH 节点名
    QString strErr;                                                                          // 20261029 ZJH 拒绝原因
    struct Case { const char* szMode; double dAngle; };                                      // 20261029 ZJH 一个情形：模式 + 姿态角
    const Case arrCases[] = {{"planar", 0.0}, {"planar", 90.0}, {"planar", 180.0},           // 20261029 ZJH 透视 0 / 90 / 180°
                             {"descriptor", 0.0}, {"descriptor", 90.0}, {"descriptor", 180.0}};  // 20261029 ZJH 描述符 0 / 90 / 180°
    // 20261029 ZJH 逐个情形
    for (const Case& c : arrCases) {
        const std::string strMode = c.szMode;                                                // 20261029 ZJH 模式名（std::string，不流式输出 const char*）
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));   // 20261029 ZJH 每个情形一个新实例（透视档按姿态开角度窗要重训）
        REQUIRE(pTool);  // 20261029 ZJH 插件里必须有形变匹配
        ParamSet ps;                                                                         // 20261029 ZJH 训练参数（与 ② 同口径）
        ps.set("mode", QString::fromStdString(strMode));                                     // 20261029 ZJH 模式
        ps.set("refImage", strRef);                                                          // 20261029 ZJH 参考图
        ps.set("modelRoi", roi(50, 50, 160, 160));                                           // 20261029 ZJH 整数框
        ps.set("minScore", strMode == "descriptor" ? 0.2 : 0.4);                             // 20261029 ZJH 与 TestDeformableMatch 同口径
        // 20261029 ZJH 透视档：角度窗罩住这个姿态
        if (strMode == "planar") { ps.set("angleStart", c.dAngle - 20.0); ps.set("angleExtent", 40.0); }
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 训练必须成功
        const HHomMat2D hoMove = moveOf(c.dAngle, 105.7, 104.2, 4.6, -3.3);                  // 20261029 ZJH 运动：转 + 亚像素平移
        Rig rig(render(Pattern::Chip, hoMove), strNode);                                     // 20261029 ZJH 当前图上下文
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());   // 20261029 ZJH 必须跑通
        REQUIRE_MESSAGE(rig.d("found") > 0.5, rig.ctx.strError.toStdString());               // 20261029 ZJH 必须找到
        const BasePoint ptTrue = movePoint(hoMove, dRefRow, dRefCol);                        // 20261029 ZJH 参考点真值
        const double dDevBase = distOf(transformBasePoint(rig.base(), dRefRow, dRefCol), ptTrue);   // 20261029 ZJH base（像素口径）在参考点上的偏差
        const double dDevFar = distOf(transformBasePoint(rig.base(), 45.0, 190.0), movePoint(hoMove, 45.0, 190.0));   // 20261029 ZJH base 在远处暗圆心上的偏差
        const QVariantList lstBases = rig.table.scalar(strNode + QStringLiteral(".bases"));  // 20261029 ZJH 逐实例位姿
        REQUIRE(lstBases.size() == 1);                                                       // 20261029 ZJH 只找到一个
        const double dDevBases0 = distOf(transformBasePoint(homFromTuple(lstBases[0].toList()), dRefRow, dRefCol), ptTrue);   // 20261029 ZJH bases[0] 在参考点上的偏差
        // 20261029 ZJH 叠加里的四角框：闭合折线（5 个点，首尾相同），x = 列、y = 行
        const QVector<OverlayItem> vecOv = overlaysFromList(rig.table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldOverlay))));
        REQUIRE(vecOv.size() == 1);                                                          // 20261029 ZJH 只有这一个实例的框（缺省整图找、不画搜索框）
        REQUIRE(vecOv[0].pts.size() == 5);                                                   // 20261029 ZJH 闭合四边形
        double dDevCornerMax = 0.0;                                                          // 20261029 ZJH 四角里最大的偏差
        // 20261029 ZJH 四个角逐个对真值
        for (int k = 0; k < 4; ++k) {
            const BasePoint ptCorner{vecOv[0].pts[k].y(), vecOv[0].pts[k].x()};              // 20261029 ZJH 框角（行、列）
            dDevCornerMax = std::max(dDevCornerMax, distOf(ptCorner, movePoint(hoMove, arrCornerRow[k], arrCornerCol[k])));   // 20261029 ZJH 取最大
        }
        MESSAGE("P3b1 ④ " << strMode << " " << c.dAngle << "°：角 " << rig.d("angle") << "，base 参考点 " << dDevBase << " / 远点 " << dDevFar  // 20261029 ZJH 记录本情形的实测数字
                          << "，bases[0] " << dDevBases0 << "，四角框最大偏差 " << dDevCornerMax << " px");  // 20261029 ZJH 续
        CHECK(dDevBase < 0.15);                                                              // 20261029 ZJH base 在参考点（改前描述符 90° 1.02、180° 1.30）
        CHECK(dDevFar < 0.2);                                                                // 20261029 ZJH base 在远点（改前描述符 180° 1.42）
        CHECK(dDevBases0 < 0.15);                                                            // 20261029 ZJH bases[0] 与 base 同一份（穴位路取的就是它）
        CHECK(dDevCornerMax < 0.3);                                                          // 20261029 ZJH 四角框（改前透视 180° 约 1.4）
    }
}

// 20261029 ZJH ③ 链路：形状匹配 →（直接 base / 经位置修正「点 + 角度」取匹配的 row/col/angle）→ 卡尺 ROI 跟随，量亮矩形宽 80 与第一条边落点
TEST_CASE("P3a 实测 ③ 链路：形状匹配 → 位置修正（点 + 角度取匹配输出）→ 卡尺，0 / 37.3 / 90 / 180° 下边落点与宽度对真值") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    const QString strDir = tempDir("chain");                                                 // 20261029 ZJH 临时目录
    DirGuard guard{strDir};                                                                  // 20261029 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                              // 20261029 ZJH 参考图
    const HImage hoRef = render(Pattern::Part, moveOf(0.0, 0.0, 0.0, 0.0, 0.0));            // 20261029 ZJH 参考图（恒等运动）
    hoRef.WriteImage("png", 0, strRef.toStdString().c_str());                                // 20261029 ZJH 落盘
    QString strErr;                                                                          // 20261029 ZJH 拒绝原因
    std::unique_ptr<ITool> pShape = registry.create(QStringLiteral("ShapeMatch"));           // 20261029 ZJH 形状匹配
    std::unique_ptr<ITool> pFixture = registry.create(QStringLiteral("Fixture"));            // 20261029 ZJH 位置修正
    std::unique_ptr<ITool> pCaliper = registry.create(QStringLiteral("Caliper"));            // 20261029 ZJH 卡尺
    std::unique_ptr<ITool> pFixtureRaw = registry.create(QStringLiteral("Fixture"));         // 20261029 ZJH 改前对照：点取位姿原值的位置修正
    REQUIRE(pShape); REQUIRE(pFixture); REQUIRE(pCaliper); REQUIRE(pFixtureRaw);  // 20261029 ZJH 四个算子都必须建得出
    {
        ParamSet ps;                                                                         // 20261029 ZJH 形状匹配训练参数（同 ①）
        ps.set("refImage", strRef);  // 20261029 ZJH 参考图
        ps.set("modelFile", strDir + QStringLiteral("/m.gshm"));  // 20261029 ZJH 模型文件
        ps.set("modelRoi", roi(70, 75, 175, 185));  // 20261029 ZJH 整数框，训练域重心 (122.5, 130)
        ps.set("trainRequest", 1);  // 20261029 ZJH 训练一次
        ps.set("minScore", 0.6);  // 20261029 ZJH 查找下限
        ps.set("angleStart", -180.0); ps.set("angleExtent", 360.0);  // 20261029 ZJH 全角度
        REQUIRE_MESSAGE(pShape->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 训练必须成功
    }
    {
        ParamSet ps;                                                                         // 20261029 ZJH 卡尺：row 108 处横穿亮矩形（cols 90..170），宽 80
        ps.set("measureRoi", QVariantMap{{"row", 108.0}, {"col", 130.0}, {"phi", 0.0}, {"len1", 55.0}, {"len2", 3.0}});  // 20261029 ZJH 量测矩形：中心 (108,130)、沿列量、半长 55
        ps.set("min", 70.0); ps.set("max", 90.0);                                            // 20261029 ZJH 判定窗
        REQUIRE_MESSAGE(pCaliper->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 参数必须被接受
    }
    // 20261029 ZJH 参考图上：形状匹配给示教位姿、卡尺给第一条边的参考落点
    Rig rigRef(hoRef, QStringLiteral("形状匹配"));                                           // 20261029 ZJH 参考图上下文
    REQUIRE(pShape->run(rigRef.ctx) == ToolStatus::Ok);                                      // 20261029 ZJH 跑形状匹配
    const double dTeachRow = rigRef.d("row"), dTeachCol = rigRef.d("col"), dTeachAngle = rigRef.d("angle");   // 20261029 ZJH 示教值
    ToolContext ctxCalRef(rigRef.rc); ctxCalRef.strNode = QStringLiteral("卡尺");            // 20261029 ZJH 卡尺上下文（无基准）
    REQUIRE(pCaliper->run(ctxCalRef) == ToolStatus::Ok);                                     // 20261029 ZJH 参考图上量
    const double dEdgeRefRow = rigRef.table.scalar(QStringLiteral("卡尺.edge1Row"))[0].toDouble();   // 20261029 ZJH 参考边落点行
    const double dEdgeRefCol = rigRef.table.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble();   // 20261029 ZJH 参考边落点列
    MESSAGE("示教：形状匹配 (" << dTeachRow << ", " << dTeachCol << ", " << dTeachAngle << "°)，卡尺宽 "  // 20261029 ZJH 记录示教值与参考量测
                               << rigRef.table.scalar(QStringLiteral("卡尺.value"))[0].toDouble() << "，边 1 (" << dEdgeRefRow << ", " << dEdgeRefCol << ")");  // 20261029 ZJH 续
    {
        ParamSet ps;                                                                         // 20261029 ZJH 位置修正：点 + 角度都取形状匹配
        ps.set("sourceKind", QStringLiteral("pointAngle"));  // 20261029 ZJH 来源：点 + 角度
        ps.set("nodeA", QStringLiteral("形状匹配"));  // 20261029 ZJH 点取形状匹配的 row/col
        ps.set("nodeB", QStringLiteral("形状匹配"));  // 20261029 ZJH 角度也取形状匹配
        ps.set("angleField", QStringLiteral("angle"));  // 20261029 ZJH 形状匹配的角度字段名是 angle（缺省 phi 是拟合直线的）
        ps.set("refRow", dTeachRow); ps.set("refCol", dTeachCol); ps.set("refAngle", dTeachAngle);  // 20261029 ZJH 示教 = 参考图上的匹配结果
        ps.set("shiftMax", 1e6); ps.set("rotTol", 360.0);                                    // 20261029 ZJH 判定放开，只看基准
        REQUIRE_MESSAGE(pFixture->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 参数必须被接受
        ps.set("nodeA", QStringLiteral("原值"));                                             // 20261029 ZJH 改前对照：点取 HALCON 位姿原值（节点「原值」由下面每帧写入）
        REQUIRE_MESSAGE(pFixtureRaw->applyParams(ps, &strErr), strErr.toStdString());  // 20261029 ZJH 参数必须被接受
    }
    // 20261029 ZJH 逐个姿态
    for (const double dAngle : {0.0, 37.3, 90.0, 180.0}) {
        const HHomMat2D hoMove = moveOf(dAngle, 131.2, 128.6, 5.3, -3.7);                   // 20261029 ZJH 运动
        Rig rig(render(Pattern::Part, hoMove), QStringLiteral("形状匹配"));                   // 20261029 ZJH 当前图上下文
        REQUIRE(pShape->run(rig.ctx) == ToolStatus::Ok);                                     // 20261029 ZJH 形状匹配
        ToolContext ctxFix(rig.rc); ctxFix.strNode = QStringLiteral("位置修正");             // 20261029 ZJH 位置修正上下文
        REQUIRE_MESSAGE(pFixture->run(ctxFix) == ToolStatus::Ok, ctxFix.strError.toStdString());  // 20261029 ZJH 跑通
        // 20261029 ZJH 改前对照：HALCON 位姿原值 = base 按 point_2d 映参考点 (122.5, 130)（base = 位姿 ∘ 平移(−参考点)）
        BasePoint ptRaw;                                                                     // 20261029 ZJH 原值
        ptRaw.dRow = rig.base().AffineTransPoint2d(122.5, 130.0, &ptRaw.dCol);  // 20261029 ZJH point_2d 口径映参考点
        rig.table.setScalar(QStringLiteral("原值"), QStringLiteral("row"), {ptRaw.dRow});    // 20261029 ZJH 当成上游节点「原值」的输出
        rig.table.setScalar(QStringLiteral("原值"), QStringLiteral("col"), {ptRaw.dCol});  // 20261029 ZJH 同上：列
        ToolContext ctxFixRaw(rig.rc); ctxFixRaw.strNode = QStringLiteral("位置修正原值");   // 20261029 ZJH 改前对照的位置修正
        REQUIRE_MESSAGE(pFixtureRaw->run(ctxFixRaw) == ToolStatus::Ok, ctxFixRaw.strError.toStdString());  // 20261029 ZJH 跑通
        const BasePoint ptEdgeTrue = movePoint(hoMove, dEdgeRefRow, dEdgeRefCol);            // 20261029 ZJH 边落点真值
        const BasePoint ptO = movePoint(hoMove, 0.0, 0.0);                                   // 20261029 ZJH 原点的像（取方向用）
        const BasePoint ptAlongEnd = movePoint(hoMove, 1.0, 0.0);                            // 20261029 ZJH 参考图「沿边」单位向量（边是竖的，沿行）的像
        const BasePoint ptPerpEnd = movePoint(hoMove, 0.0, 1.0);                             // 20261029 ZJH 参考图「垂直边」单位向量（量测方向，沿列）的像
        const double dAlR = ptAlongEnd.dRow - ptO.dRow, dAlC = ptAlongEnd.dCol - ptO.dCol;  // 20261029 ZJH 当前图沿边方向
        const double dPeR = ptPerpEnd.dRow - ptO.dRow, dPeC = ptPerpEnd.dCol - ptO.dCol;    // 20261029 ZJH 当前图量测方向
        // 20261029 ZJH 两种基准各量一次：直接接形状匹配的 base / 接位置修正的 base
        double arrPerp[3] = {0.0, 0.0, 0.0}, arrAlong[3] = {0.0, 0.0, 0.0}, arrWidth[3] = {0.0, 0.0, 0.0};   // 20261029 ZJH 垂直边 / 沿边偏差与宽度
        const char* arrSrc[3] = {"形状匹配.base", "位置修正.base", "位置修正原值.base"};    // 20261029 ZJH 三种基准的键（第三种是改前对照）
        // 20261029 ZJH 三种基准逐个量
        for (int k = 0; k < 3; ++k) {
            ToolContext ctxCal(rig.rc); ctxCal.strNode = QStringLiteral("卡尺");             // 20261029 ZJH 卡尺上下文
            ctxCal.hoBase = rig.table.frameMat(QString::fromUtf8(arrSrc[k]));                // 20261029 ZJH 接这一种基准
            REQUIRE(pCaliper->run(ctxCal) == ToolStatus::Ok);                                // 20261029 ZJH 量
            const double dDr = rig.table.scalar(QStringLiteral("卡尺.edge1Row"))[0].toDouble() - ptEdgeTrue.dRow;   // 20261029 ZJH 行偏差
            const double dDc = rig.table.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - ptEdgeTrue.dCol;   // 20261029 ZJH 列偏差
            arrPerp[k] = dDr * dPeR + dDc * dPeC;                                            // 20261029 ZJH 量测方向分量（卡尺真正量的那一维）
            arrAlong[k] = dDr * dAlR + dDc * dAlC;                                           // 20261029 ZJH 沿边分量（ROI 沿边挪了多少，边点就跟着挪多少）
            arrWidth[k] = rig.table.scalar(QStringLiteral("卡尺.value"))[0].toDouble();      // 20261029 ZJH 宽度
        }
        MESSAGE("链路 " << dAngle << "°：直接接形状匹配 base → 宽 " << arrWidth[0] << "、边点垂直 " << arrPerp[0] << " / 沿边 " << arrAlong[0]  // 20261029 ZJH 记录三种基准下的量测
                        << " px | 经位置修正（点取匹配 row/col）→ 宽 " << arrWidth[1] << "、边点垂直 " << arrPerp[1] << " / 沿边 " << arrAlong[1]  // 20261029 ZJH 续：经位置修正
                        << " px | 改前（点取位姿原值）→ 宽 " << arrWidth[2] << "、边点垂直 " << arrPerp[2] << " / 沿边 " << arrAlong[2] << " px");  // 20261029 ZJH 续：改前对照
        CHECK(std::abs(arrWidth[1] - 80.0) < 0.1);                                           // 20261029 ZJH 宽度与 ROI 落点无关（改前改后都对）
        CHECK(std::abs(arrPerp[1]) < 0.1);                                                   // 20261029 ZJH 量测方向的边位置也对
        // 20261029 ZJH 关键判据：经位置修正时 ROI 与直接接 base 落在同一处，边点沿边分量一致（改前 180° 差 1.0 px、37.3° 差 0.80 px；90° 时偏移垂直于边、被找边吃掉）
        CHECK(std::abs(arrAlong[1] - arrAlong[0]) < 0.1);
    }
}
