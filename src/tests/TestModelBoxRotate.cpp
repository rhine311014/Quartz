// 20261109 ZJH R1（用户 11-09 截图：对位③产品 Mark 模板页，斜着的字符，「这个矩形不能旋转」）：轮廓匹配 / 灰度匹配 / 形变匹配三种工具的
// 模型框能转（rect2 五键 {row, col, phi, len1, len2}），搜索框照旧轴向；老配方（只有 r1/c1/r2/c2）零影响。
// 判据分四块：
//   ① 口径（abi::ModelBox）：两种存法的读法、原样写回、外接框、训练区域（转了 gen_rectangle2、面积 ≈ 框面积；老框逐像素 = gen_rectangle1）；
//   ② 三个算子：斜放 30° 的图案、旋转框紧框住训练 → 模型只含框里的东西（框外、外接框内的干扰件不进模型）→ 平移 + 旋转后的图上找到，
//      位姿与真值一致（真值由超采样渲染器按连续几何给出，口径同 TestMatchPointPixel）；参考点钉在框中心（摘要 / 模型原点读回核对）；
//   ③ 老配方兼容：老四键配方训出的摘要 / 重心 / 找到结果与改前（基点 dd764458 的构建实测）逐位相同；存盘往返新旧两种都相等；
//   ④ 界面侧纯逻辑：按 rect2 编辑时老四键照样挂得上手柄、填得出数值框；定位点偏移、自动层数、多模板清单、体检、取样预检都认旋转框。
#include <doctest/doctest.h>
#include "BaseTransform.h"     // 20261109 ZJH transformBasePoint：下游消费 base 的像素口径
#include "CheckItem.h"         // 20261109 ZJH kFieldOverlay 键名
#include "ModelBox.h"          // 20261109 ZJH 被测：模型框口径
#include "Overlay.h"           // 20261109 ZJH overlaysFromList：读叠加里的模型框
#include "PluginHost.h"        // 20261109 ZJH 从插件目录装算子
#include "ResultTable.h"       // 20261109 ZJH 结果表
#include "RoiBase.h"           // 20261109 ZJH roiFromBase：跟定位摆柄时 rect2 规格配老四键值
#include "TemplateAuto.h"      // 20261109 ZJH autoPyramidLevels
#include "TemplateCandidate.h" // 20261109 ZJH originOffset
#include "TemplateList.h"      // 20261109 ZJH 多模板清单解析 / 写回
#include "ModelHealth.h"       // 20261109 ZJH 模型区体检
#include "TouchInternal.h"     // 20261109 ZJH 取样预检 validateObjects
#include "ToolRegistry.h"      // 20261109 ZJH 按类型名建算子
#include "ViewGeometry.h"      // 20261109 ZJH roiToDrawingParams / roiFields / roiSummaryText
#include <QCoreApplication>    // 20261109 ZJH applicationDirPath 定位插件目录
#include <QDir>                // 20261109 ZJH 临时目录
#include <QFile>               // 20261109 ZJH 读摘要
#include <QJsonArray>          // 20261109 ZJH 多模板清单
#include <QJsonDocument>       // 20261109 ZJH 读摘要
#include <QJsonObject>         // 20261109 ZJH 读摘要
#include <QUuid>               // 20261109 ZJH 临时目录名去重
#include <QVariantMap>         // 20261109 ZJH ROI 参数
#include <HalconCpp.h>         // 20261109 ZJH 生成图像、区域、矩阵
#include <array>               // 20261109 ZJH 芯片方格灰度表
#include <cmath>               // 20261109 ZJH hypot / cos / sin / lround
#include <cstdio>              // 20261109 ZJH 金样打印（%.17g）
#include <string>              // 20261109 ZJH MESSAGE 里的模式名
#include <vector>              // 20261109 ZJH 渲染缓冲

using namespace quartz::vision;  // 20261109 ZJH 注册表 / 插件宿主 / RoiBase
using namespace quartz::abi;     // 20261109 ZJH ResultTable / ParamSet / ModelBox / BasePoint
using namespace HalconCpp;       // 20261109 ZJH HALCON C++ 绑定

namespace {  // 20261109 ZJH 本文件私有
constexpr double kPi = 3.14159265358979323846;   // 20261109 ZJH 圆周率
constexpr Hlong kW = 300;                        // 20261109 ZJH 合成图宽
constexpr Hlong kH = 300;                        // 20261109 ZJH 合成图高
constexpr int kSub = 6;                          // 20261109 ZJH 每像素每轴超采样数（边缘按覆盖率反走样）
constexpr double kPhi0 = 30.0 * kPi / 180.0;     // 20261109 ZJH 图案在参考图里斜放的角（30°）
constexpr double kCenR = 150.3, kCenC = 150.6;   // 20261109 ZJH 图案中心 = 旋转框中心（小数：训练域重心与它差零点几像素，钉中心才看得出）

// 20261109 ZJH 两种合成件：斜长条（形状 / 灰度匹配：细长、带一个缺口打破对称），斜芯片（形变匹配：描述符档要几十个角点）
// 20261109 ZJH Chip2 = 同一块斜芯片，干扰圆挪到「同尺寸摆正的轴向正方形里、旋转框外」的两个角上——芯片框是正方形，
// 训练若按摆正的范围（不转）取区域，外接框之外的老干扰圆照样不进模型，这两个才照得出来（变异 G5 存活后补）；老配方金样仍用 Chip
enum class Pattern { Bar, Chip, Chip2 };

// 20261109 ZJH 参考图点 (r, c) 在图案自己方向上的坐标：u 沿长轴（列向转 φ0）、v 沿短轴——同 ModelBox / rectOverlay 的几何
void localOf(double dRow, double dCol, double* pU, double* pV) {
    const double dr = dRow - kCenR, dc = dCol - kCenC;       // 20261109 ZJH 相对中心
    *pU = -dr * std::sin(kPhi0) + dc * std::cos(kPhi0);       // 20261109 ZJH 长轴方向 (−sinφ, cosφ)（行, 列）
    *pV = dr * std::cos(kPhi0) + dc * std::sin(kPhi0);        // 20261109 ZJH 短轴方向 (cosφ, sinφ)（行, 列）
}

// 20261109 ZJH 芯片方格的 81 个灰度（同 TestMatchPointPixel 的 LCG，30..230）
const std::array<double, 81>& chipGrays() {
    static const std::array<double, 81> s_arr = [] {          // 20261109 ZJH 只算一次
        std::array<double, 81> arr{};                         // 20261109 ZJH 输出
        unsigned int nSeed = 12345u;                          // 20261109 ZJH LCG 种子
        // 20261109 ZJH 逐格取下一个随机数
        for (int i = 0; i < 81; ++i) {
            nSeed = nSeed * 1103515245u + 12345u;             // 20261109 ZJH LCG 一步
            arr[static_cast<size_t>(i)] = 30.0 + static_cast<double>((nSeed >> 16) % 201);   // 20261109 ZJH 30..230
        }
        return arr;                                           // 20261109 ZJH 交回
    }();
    return s_arr;                                             // 20261109 ZJH 静态表
}

// 20261109 ZJH 会动的件（参考图坐标的连续几何）：斜长条——长 140、宽 18、灰 200，靠 +u 端一个暗缺口；斜芯片——90×90 的 9×9 方格
double partAt(Pattern ePat, double dRow, double dCol) {
    double dU = 0.0, dV = 0.0;                    // 20261109 ZJH 图案自己的坐标
    localOf(dRow, dCol, &dU, &dV);                // 20261109 ZJH 换算
    if (ePat == Pattern::Bar) {                   // 20261109 ZJH 斜长条
        if (std::abs(dU) > 70.0 || std::abs(dV) > 9.0) return -1.0;                  // 20261109 ZJH 不在条上：交给背景
        if (dU >= 40.0 && dU <= 55.0 && std::abs(dV) <= 4.0) return 60.0;            // 20261109 ZJH 缺口（打破 180° 对称）
        return 200.0;                                                                // 20261109 ZJH 条
    }
    if (dU < -45.0 || dU >= 45.0 || dV < -45.0 || dV >= 45.0) return -1.0;           // 20261109 ZJH 不在芯片上
    const int nU = static_cast<int>((dU + 45.0) / 10.0), nV = static_cast<int>((dV + 45.0) / 10.0);   // 20261109 ZJH 第几格
    return chipGrays()[static_cast<size_t>(nV * 9 + nU)];                            // 20261109 ZJH 这一格的灰度
}

// 20261109 ZJH 不动的干扰件：两个圆，在旋转框之外、但在它的外接轴向框之内（框成轴向就会把它们框进模型）
double distractorAt(Pattern ePat, double dRow, double dCol) {
    double dOff = (ePat == Pattern::Bar) ? 40.0 : 60.0;            // 20261109 ZJH 行向偏移（列向见下）
    double dOffC = (ePat == Pattern::Bar) ? 55.0 : 60.0;           // 20261109 ZJH 列向偏移
    double dRad = (ePat == Pattern::Bar) ? 8.0 : 7.0;              // 20261109 ZJH 半径
    if (ePat == Pattern::Chip2) { dOff = 47.0; dOffC = 47.0; dRad = 4.0; }   // 20261109 ZJH 轴向正方形（半边 52）的角里、旋转框（v 方向 ±52）外：v ≈ ±64
    const double dGray = (ePat == Pattern::Bar) ? 230.0 : 20.0;    // 20261109 ZJH 灰度
    // 20261109 ZJH 两个圆：中心 ±(dOff, dOffC)
    for (const double s : {-1.0, 1.0}) {
        const double dr = dRow - (kCenR + s * dOff), dc = dCol - (kCenC + s * dOffC);   // 20261109 ZJH 相对圆心
        if (dr * dr + dc * dc <= dRad * dRad) return dGray;                            // 20261109 ZJH 在圆里
    }
    return -1.0;                                                   // 20261109 ZJH 不在
}

// 20261109 ZJH 件的运动（参考图 → 当前图）：绕 (dRotRow, dRotCol) 转 dAngleDeg（逆时针为正），再平移
HHomMat2D moveOf(double dAngleDeg, double dRotRow, double dRotCol, double dTr, double dTc) {
    HHomMat2D hoMat;                                                                       // 20261109 ZJH 输出
    hoMat.HomMat2dIdentity();                                                              // 20261109 ZJH 单位阵起
    hoMat = hoMat.HomMat2dRotate(dAngleDeg * kPi / 180.0, dRotRow, dRotCol);              // 20261109 ZJH 先转
    return hoMat.HomMat2dTranslate(dTr, dTc);                                              // 20261109 ZJH 再平移（Tx 对行）
}

// 20261109 ZJH 渲染当前图：件按运动走（逆变换回参考坐标取灰度），干扰件钉在原地不动；超采样平均后 3×3 高斯（对称核，不挪位置）
HImage render(Pattern ePat, const HHomMat2D& hoMove) {
    const HTuple htInv = hoMove.HomMat2dInvert().ConvertToTuple();                        // 20261109 ZJH 当前 → 参考 的 6 个系数
    const double dA00 = htInv[0].D(), dA01 = htInv[1].D(), dA02 = htInv[2].D();           // 20261109 ZJH 行系数
    const double dA10 = htInv[3].D(), dA11 = htInv[4].D(), dA12 = htInv[5].D();           // 20261109 ZJH 列系数
    const double dBg = (ePat == Pattern::Bar) ? 40.0 : 90.0;                               // 20261109 ZJH 底灰
    std::vector<unsigned char> vecBuf(static_cast<size_t>(kW * kH));                       // 20261109 ZJH 8 位缓冲
    // 20261109 ZJH 逐像素
    for (Hlong nR = 0; nR < kH; ++nR) {
        for (Hlong nC = 0; nC < kW; ++nC) {
            double dSum = 0.0;                                                             // 20261109 ZJH 采样灰度和
            // 20261109 ZJH 像素内 kSub×kSub 个采样点
            for (int i = 0; i < kSub; ++i) {
                const double dQr = static_cast<double>(nR) - 0.5 + (i + 0.5) / kSub;      // 20261109 ZJH 采样点行
                for (int j = 0; j < kSub; ++j) {
                    const double dQc = static_cast<double>(nC) - 0.5 + (j + 0.5) / kSub;  // 20261109 ZJH 采样点列
                    double dGray = distractorAt(ePat, dQr, dQc);                          // 20261109 ZJH 不动的干扰件优先
                    if (dGray < 0.0) {                                                    // 20261109 ZJH 不是干扰件：看会动的件
                        const double dPr = dA00 * dQr + dA01 * dQc + dA02;                // 20261109 ZJH 回到参考坐标的行
                        const double dPc = dA10 * dQr + dA11 * dQc + dA12;                // 20261109 ZJH 回到参考坐标的列
                        dGray = partAt(ePat, dPr, dPc);                                   // 20261109 ZJH 件的灰度
                    }
                    dSum += dGray < 0.0 ? dBg : dGray;                                    // 20261109 ZJH 都不是：底
                }
            }
            vecBuf[static_cast<size_t>(nR * kW + nC)] = static_cast<unsigned char>(std::lround(dSum / (kSub * kSub)));   // 20261109 ZJH 平均
        }
    }
    HImage hoImg;                                                                          // 20261109 ZJH 输出图
    hoImg.GenImage1("byte", kW, kH, vecBuf.data());                                        // 20261109 ZJH 拷进 HALCON
    return hoImg.GaussFilter(3);                                                           // 20261109 ZJH 3×3 二项核
}

// 20261109 ZJH 纯数学点变换：参考图上的点被运动搬到当前图哪里
BasePoint movePoint(const HHomMat2D& hoMove, double dRow, double dCol) {
    BasePoint pt;                                                                          // 20261109 ZJH 输出
    pt.dRow = hoMove.AffineTransPoint2d(dRow, dCol, &pt.dCol);                             // 20261109 ZJH 返回行、出参列
    return pt;                                                                             // 20261109 ZJH 交回
}
double distOf(const BasePoint& a, const BasePoint& b) { return std::hypot(a.dRow - b.dRow, a.dCol - b.dCol); }   // 20261109 ZJH 两点距离

// 20261109 ZJH 装插件
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;                                                                       // 20261109 ZJH 插件宿主
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261109 ZJH 装全部算子
}
// 20261109 ZJH 临时目录守卫：析构时整目录删掉
struct DirGuard {
    QString strDir;                                                                        // 20261109 ZJH 要删的目录
    ~DirGuard() { QDir(strDir).removeRecursively(); }                                      // 20261109 ZJH 收尾删除
};
// 20261109 ZJH 新建一个带标签的临时目录
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_rotbox_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);                                                                 // 20261109 ZJH 建出来
    return strDir;                                                                         // 20261109 ZJH 交回
}
// 20261109 ZJH 老四键
QVariantMap rect1(double dR1, double dC1, double dR2, double dC2) { return {{"r1", dR1}, {"c1", dC1}, {"r2", dR2}, {"c2", dC2}}; }
// 20261109 ZJH rect2 五键
QVariantMap rect2(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    return {{"row", dRow}, {"col", dCol}, {"phi", dPhi}, {"len1", dLen1}, {"len2", dLen2}};
}
// 20261109 ZJH 读一份 JSON 文件（读不到给空对象）
QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);                                                                      // 20261109 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();                               // 20261109 ZJH 读不到
    return QJsonDocument::fromJson(f.readAll()).object();                                 // 20261109 ZJH 解析
}

// 20261109 ZJH 一套跑算子的上下文
struct Rig {
    ResultTable table;                                                                     // 20261109 ZJH 结果表
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();                             // 20261109 ZJH 帧
    RunContext rc;                                                                         // 20261109 ZJH 运行上下文
    ToolContext ctx;                                                                       // 20261109 ZJH 算子上下文
    QString strNode;                                                                       // 20261109 ZJH 节点名
    Rig(const HImage& img, const QString& strNodeName) : ctx(rc), strNode(strNodeName) {  // 20261109 ZJH 绑定上下文与节点名
        pFrame->hoImage = img;                                                             // 20261109 ZJH 帧图
        table.setImage("图像源", "image", img);                                            // 20261109 ZJH 算子缺省从这里取图
        rc.frame = pFrame; rc.pTable = &table;                                             // 20261109 ZJH 接上表与帧
        ctx.strNode = strNode;                                                             // 20261109 ZJH 节点名
    }
    // 20261109 ZJH 本节点某字段的第一个值（没有给 NaN）
    double d(const char* szField) const {
        const QVariantList lst = table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField));   // 20261109 ZJH 整列
        return lst.isEmpty() ? std::nan("") : lst[0].toDouble();                          // 20261109 ZJH 第一个值
    }
    HHomMat2D base() const { return table.frameMat(strNode + QStringLiteral(".base")); }  // 20261109 ZJH 本节点的 base
};

// 20261109 ZJH 一次查找的读数
struct Hit {
    bool bFound = false;   // 20261109 ZJH 找到没有
    double dRow = 0.0, dCol = 0.0, dAngle = 0.0, dScore = 0.0;   // 20261109 ZJH 节点报的行、列、角（°）、分
    double dDevPoint = 0.0;   // 20261109 ZJH 报的点与「框中心被运动搬到的地方」之差（px）
    double dDevBase = 0.0;    // 20261109 ZJH base 按像素口径把框中心映到哪、与真值之差（px）
};
// 20261109 ZJH 在当前图上跑一次已训练的匹配节点
Hit hitOnce(ITool* pTool, const QString& strNode, const HHomMat2D& hoMove, const HImage& hoCur) {
    Rig rig(hoCur, strNode);                                                               // 20261109 ZJH 当前图上下文
    Hit h;                                                                                 // 20261109 ZJH 输出
    const ToolStatus st = pTool->run(rig.ctx);                                             // 20261109 ZJH 跑一次
    if (st != ToolStatus::Ok) { MESSAGE(rig.ctx.strError.toStdString()); return h; }      // 20261109 ZJH 没跑通：找不到
    h.bFound = rig.d("found") > 0.5;                                                       // 20261109 ZJH 找到没有
    h.dRow = rig.d("row"); h.dCol = rig.d("col"); h.dAngle = rig.d("angle"); h.dScore = rig.d("score");   // 20261109 ZJH 读数
    const BasePoint ptTrue = movePoint(hoMove, kCenR, kCenC);                              // 20261109 ZJH 框中心的真值
    h.dDevPoint = distOf(BasePoint{h.dRow, h.dCol}, ptTrue);                               // 20261109 ZJH 点偏差
    h.dDevBase = distOf(transformBasePoint(rig.base(), kCenR, kCenC), ptTrue);             // 20261109 ZJH base 偏差
    return h;                                                                              // 20261109 ZJH 交回
}

// 20261109 ZJH 本节点叠加里第一个「框」图元（灰度匹配是 Rect、形变匹配透视 / 描述符是闭合四角折线）的四个角，
// 与参考图上旋转框四角被运动搬过去的位置（纯数学真值）之差的最大值（px）；没有这样的图元给 1e9
double boxOverlayCornerDev(const Rig& rig, OverlayKind eKind, const HHomMat2D& hoMove, const QVariantMap& roiRef) {
    const QVector<OverlayItem> vecOv = overlaysFromList(rig.table.scalar(ResultTable::keyOf(rig.strNode, QLatin1String(kFieldOverlay))));   // 20261109 ZJH 叠加
    double dRows[4], dCols[4];                                                             // 20261109 ZJH 参考图上的四角
    modelBoxCorners(modelBoxOf(roiRef), dRows, dCols);                                     // 20261109 ZJH 算
    // 20261109 ZJH 找第一个这种图元（折线要四个点以上：闭合四角框是 5 点）
    for (const OverlayItem& it : vecOv) {
        if (it.kind != eKind || it.pts.size() < 4) continue;                               // 20261109 ZJH 不是框
        double dMax = 0.0;                                                                 // 20261109 ZJH 四角最大偏差
        for (int k = 0; k < 4; ++k) {
            const BasePoint ptTrue = movePoint(hoMove, dRows[k], dCols[k]);                // 20261109 ZJH 这一角的真值
            dMax = std::max(dMax, std::hypot(it.pts[k].y() - ptTrue.dRow, it.pts[k].x() - ptTrue.dCol));   // 20261109 ZJH pts 是 (列, 行)
        }
        return dMax;                                                                       // 20261109 ZJH 交回
    }
    return 1e9;                                                                            // 20261109 ZJH 没找到
}

// 20261109 ZJH 一组轮廓（模型坐标，原点 = 参考点）里落在旋转框（外扩 dPad）之外的点数
int pointsOutsideBox(const HXLDCont& hoCont, double dRefRow, double dRefCol, double dLen1, double dLen2, double dPad, int* pTotal) {
    int nOut = 0, nAll = 0;                                                                // 20261109 ZJH 框外点数、总点数
    const Hlong nCount = hoCont.CountObj();                                                // 20261109 ZJH 轮廓条数
    // 20261109 ZJH 逐条轮廓、逐点
    for (Hlong i = 1; i <= nCount; ++i) {
        HTuple htR, htC;                                                                   // 20261109 ZJH 点
        hoCont.SelectObj(i).GetContourXld(&htR, &htC);                                     // 20261109 ZJH 取点
        for (Hlong k = 0; k < htR.Length(); ++k) {
            double dU = 0.0, dV = 0.0;                                                     // 20261109 ZJH 框自己的坐标
            localOf(htR[k].D() + dRefRow, htC[k].D() + dRefCol, &dU, &dV);                // 20261109 ZJH 搬回参考图再换算
            ++nAll;                                                                        // 20261109 ZJH 计数
            if (std::abs(dU) > dLen1 + dPad || std::abs(dV) > dLen2 + dPad) ++nOut;        // 20261109 ZJH 框外
        }
    }
    if (pTotal) *pTotal = nAll;                                                            // 20261109 ZJH 总点数
    return nOut;                                                                           // 20261109 ZJH 交回框外点数
}
}   // namespace

// ============================================================================ ① 口径

TEST_CASE("R1 模型框口径：老四键原样读写、五键读写、转角 0 的五键按轴向框；外接框与四角") {
    // 20261109 ZJH 老四键：原样（小数角点不换算）、转角 0、中心与半长只给显示用
    bool bComplete = false;                                                                // 20261109 ZJH 键齐没有
    const ModelBox old = modelBoxOf(rect1(70.4, 75.6, 175.5, 185.3), &bComplete);          // 20261109 ZJH 读老框
    CHECK(bComplete);                                                                      // 20261109 ZJH 齐
    CHECK_FALSE(old.bRect2);                                                               // 20261109 ZJH 不是五键
    CHECK_FALSE(old.rotated());                                                            // 20261109 ZJH 没转
    CHECK(old.dR1 == 70.4); CHECK(old.dC1 == 75.6); CHECK(old.dR2 == 175.5); CHECK(old.dC2 == 185.3);   // 20261109 ZJH 四角原样（逐位）
    CHECK(modelBoxMap(old) == rect1(70.4, 75.6, 175.5, 185.3));                            // 20261109 ZJH 写回还是四键、逐位相同
    CHECK(modelBoxAsRect2(rect1(10.0, 20.0, 50.0, 120.0)) == rect2(30.0, 70.0, 0.0, 50.0, 20.0));   // 20261109 ZJH 给 rect2 编辑器：同一个框、转角 0
    // 20261109 ZJH 五键：原样、转了
    const ModelBox rot = modelBoxOf(rect2(150.3, 150.6, kPhi0, 80.0, 16.0), &bComplete);   // 20261109 ZJH 读旋转框
    CHECK(bComplete);                                                                      // 20261109 ZJH 齐
    CHECK(rot.bRect2);                                                                     // 20261109 ZJH 五键
    CHECK(rot.rotated());                                                                  // 20261109 ZJH 转了
    CHECK(modelBoxMap(rot) == rect2(150.3, 150.6, kPhi0, 80.0, 16.0));                     // 20261109 ZJH 写回逐位相同（往返）
    CHECK(rot.dR2 - rot.dR1 == doctest::Approx(32.0));                                     // 20261109 ZJH 摆正后的高 = 2·len2
    CHECK(rot.dC2 - rot.dC1 == doctest::Approx(160.0));                                    // 20261109 ZJH 摆正后的宽 = 2·len1
    double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;                                             // 20261109 ZJH 外接框
    modelBoxBounds(rot, &dR1, &dC1, &dR2, &dC2);                                           // 20261109 ZJH 求
    const double dHalfRows = 80.0 * std::sin(kPhi0) + 16.0 * std::cos(kPhi0);              // 20261109 ZJH 外接框半高（解析）
    const double dHalfCols = 80.0 * std::cos(kPhi0) + 16.0 * std::sin(kPhi0);              // 20261109 ZJH 外接框半宽（解析）
    CHECK(dR1 == doctest::Approx(150.3 - dHalfRows)); CHECK(dR2 == doctest::Approx(150.3 + dHalfRows));   // 20261109 ZJH 行向
    CHECK(dC1 == doctest::Approx(150.6 - dHalfCols)); CHECK(dC2 == doctest::Approx(150.6 + dHalfCols));   // 20261109 ZJH 列向
    // 20261109 ZJH 转角恰为 0 的五键 = 轴向框（走老路）
    const ModelBox flat = modelBoxOf(rect2(30.0, 70.0, 0.0, 50.0, 20.0));                  // 20261109 ZJH 读
    CHECK(flat.bRect2); CHECK_FALSE(flat.rotated());                                       // 20261109 ZJH 五键、没转
    CHECK(flat.dR1 == 10.0); CHECK(flat.dC1 == 20.0); CHECK(flat.dR2 == 50.0); CHECK(flat.dC2 == 120.0);   // 20261109 ZJH 四角 = 中心 ∓ 半长
    // 20261109 ZJH 键不齐：读不出（界面按没框），算子照改前读成 0
    modelBoxOf(QVariantMap{{"r1", 1.0}, {"c1", 2.0}}, &bComplete);                          // 20261109 ZJH 缺两个键
    CHECK_FALSE(bComplete);                                                                // 20261109 ZJH 不齐
    CHECK(modelBoxAsRect2(QVariantMap{{"r1", 1.0}}) == QVariantMap{{"r1", 1.0}});          // 20261109 ZJH 读不出：原样交回
}

TEST_CASE("R1 训练区域：旋转框是斜的（面积 ≈ 框面积、只占外接框约三成、方向 = phi）；老框逐像素就是 gen_rectangle1") {
    // 20261109 ZJH 先在本线程建一张图幅够的图：HALCON 按线程把区域裁到 tsp 尺寸（线程首次碰 HALCON 定格 128×128，见 memory halcon-clip-region-test-order），
    // 单跑本文件时框在 (150, 150) 会被裁成空；只会撑大、不会缩小，全量里先后顺序不影响
    HImage hoBig; hoBig.GenImageConst("byte", kW, kH);
    // 20261109 ZJH 旋转框
    const ModelBox rot = modelBoxOf(rect2(150.3, 150.6, kPhi0, 80.0, 16.0));               // 20261109 ZJH 30° 细长框
    const HRegion hoRot = modelBoxRegion(rot);                                             // 20261109 ZJH 训练区域
    double dCr = 0.0, dCc = 0.0;                                                           // 20261109 ZJH 重心
    const double dArea = static_cast<double>(hoRot.AreaCenter(&dCr, &dCc));                // 20261109 ZJH 面积
    CHECK(dArea == doctest::Approx(161.0 * 33.0).epsilon(0.02));                           // 20261109 ZJH 面积 ≈ 框面积（像素含边：(2·len1+1)·(2·len2+1)，±2%）
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;                                              // 20261109 ZJH 区域的外接轴向框
    hoRot.SmallestRectangle1(&nR1, &nC1, &nR2, &nC2);                                      // 20261109 ZJH 求
    const double dBoxArea = static_cast<double>((nR2 - nR1 + 1) * (nC2 - nC1 + 1));        // 20261109 ZJH 外接框面积
    MESSAGE("旋转框训练区域：面积 " << dArea << "，外接框 " << (nR2 - nR1 + 1) << "×" << (nC2 - nC1 + 1) << "，重心 (" << dCr << ", " << dCc << ")");   // 20261109 ZJH 记录
    CHECK(dArea < 0.4 * dBoxArea);                                                         // 20261109 ZJH 只占外接框三成多：是斜的，不是轴向框
    double dOrient = hoRot.OrientationRegion();                                            // 20261109 ZJH 区域方向（弧度）
    while (dOrient < 0.0) dOrient += kPi;                                                  // 20261109 ZJH 折到 [0, π)
    CHECK(dOrient == doctest::Approx(kPhi0).epsilon(0.01));                                // 20261109 ZJH 方向 = phi
    // 20261109 ZJH 老框（小数角点）：与 gen_rectangle1(原样四个数) 逐像素相同（对称差面积 0）
    double dR = 0.0, dC = 0.0;                                                             // 20261109 ZJH 重心出参（不用）
    // 20261109 ZJH 几组小数角点（含恰为 .5、贴着 .5 的）：gen_rectangle1 与「中心 ± 半长、转角 0 的 gen_rectangle2」取整口径不一定一样，
    // 老框必须是前者（变异 L2 存活后补这几组；MESSAGE 记下 gen_rectangle2 那条路差多少像素，全是 0 说明 HALCON 两条路在这些框上一样）
    const std::array<std::array<double, 4>, 5> arrBoxes = {{{70.4, 75.6, 175.5, 185.3}, {10.5, 20.5, 40.5, 60.5}, {10.2, 20.7, 40.6, 60.4},
                                                             {10.49, 20.51, 40.51, 60.49}, {11.5, 12.25, 30.75, 41.5}}};
    for (const auto& a : arrBoxes) {
        const ModelBox old = modelBoxOf(rect1(a[0], a[1], a[2], a[3]));                    // 20261109 ZJH 老框
        HRegion hoRef;                                                                     // 20261109 ZJH 改前那条路的区域
        hoRef.GenRectangle1(a[0], a[1], a[2], a[3]);                                       // 20261109 ZJH 原样四个数
        HRegion hoAlt;                                                                     // 20261109 ZJH 对照：同一个框按转角 0 的 gen_rectangle2
        hoAlt.GenRectangle2(old.dRow, old.dCol, 0.0, old.dLen1, old.dLen2);
        MESSAGE("老框 (" << a[0] << ", " << a[1] << ", " << a[2] << ", " << a[3] << ")：gen_rectangle2 那条路差 " << hoAlt.SymmDifference(hoRef).AreaCenter(&dR, &dC) << " 像素");   // 20261109 ZJH 记录
        CHECK(modelBoxRegion(old).SymmDifference(hoRef).AreaCenter(&dR, &dC) == 0);       // 20261109 ZJH 逐像素相同
    }
    // 20261109 ZJH 转角 0 的五键：同样走 gen_rectangle1（四角 = 中心 ∓ 半长）
    HRegion hoFlatRef;                                                                     // 20261109 ZJH 对照
    hoFlatRef.GenRectangle1(10.0, 20.0, 50.0, 120.0);                                      // 20261109 ZJH 同一个正框
    CHECK(modelBoxRegion(modelBoxOf(rect2(30.0, 70.0, 0.0, 50.0, 20.0))).SymmDifference(hoFlatRef).AreaCenter(&dR, &dC) == 0);   // 20261109 ZJH 逐像素相同
}

// ============================================================================ ② 三个算子：旋转框训练、找到、参考点在框中心

TEST_CASE("R1 轮廓匹配：30° 旋转框只框住斜条 → 模型轮廓全在框里 → 转 17.3° 平移后找到、位姿对真值；参考点钉在框中心") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("sm");                                                  // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                            // 20261109 ZJH 参考图
    render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261109 ZJH 参考图落盘
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));          // 20261109 ZJH 被测
    REQUIRE(pTool);                                                                        // 20261109 ZJH 插件里要有
    ParamSet ps;                                                                           // 20261109 ZJH 训练参数
    ps.set("refImage", strRef);                                                            // 20261109 ZJH 参考图
    ps.set("modelFile", strDir + QStringLiteral("/sm.gshm"));                              // 20261109 ZJH 模型文件
    ps.set("modelRoi", rect2(kCenR, kCenC, kPhi0, 80.0, 16.0));                            // 20261109 ZJH 旋转框：紧框住斜条（条 140×18，框 160×32）
    ps.set("trainRequest", 1);                                                             // 20261109 ZJH 训练一次
    ps.set("minScore", 0.5);                                                               // 20261109 ZJH 查找下限
    ps.set("angleStart", -30.0); ps.set("angleExtent", 60.0);                              // 20261109 ZJH 角度窗 ±30°
    QString strErr;                                                                        // 20261109 ZJH 拒绝原因
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());                // 20261109 ZJH 训练必须成功
    // 20261109 ZJH 摘要：框是五键原样、参考点 = 框中心（摘要的 domainCentroid 记的是原点基准：转框时 = 框中心）
    const QJsonObject o = readJson(strDir + QStringLiteral("/sm.model.json"));            // 20261109 ZJH 读摘要
    REQUIRE(!o.isEmpty());                                                                 // 20261109 ZJH 有摘要
    CHECK(o.value("roi").toObject().value("phi").toDouble() == kPhi0);                     // 20261109 ZJH 摘要里的框带转角
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();   // 20261109 ZJH 参考点行（同 TemplateArtifacts 的公式）
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();   // 20261109 ZJH 参考点列
    CHECK(dRefRow == kCenR);                                                               // 20261109 ZJH 钉在框中心（逐位）
    CHECK(dRefCol == kCenC);                                                               // 20261109 ZJH 同上
    // 20261109 ZJH 模型只含框里的东西：轮廓搬回参考图后全在框里（外扩 3 px）；外接框里的两个干扰圆不在模型里
    HXLDCont hoCont;                                                                       // 20261109 ZJH 模型轮廓
    hoCont.ReadObject((strDir + QStringLiteral("/sm.contours.hobj")).toStdString().c_str());   // 20261109 ZJH 读
    int nAll = 0;                                                                          // 20261109 ZJH 总点数
    const int nOut = pointsOutsideBox(hoCont, dRefRow, dRefCol, 80.0, 16.0, 3.0, &nAll);   // 20261109 ZJH 框外点数
    MESSAGE("轮廓匹配模型：" << nAll << " 点，框外 " << nOut << " 点");                    // 20261109 ZJH 记录
    CHECK(nAll > 100);                                                                     // 20261109 ZJH 模型有点
    CHECK(nOut == 0);                                                                      // 20261109 ZJH 一点都不在框外
    // 20261109 ZJH 转 17.3° + 亚像素平移（干扰圆不动）：找到、点 / base / 角对真值、分数高（模型里混进干扰圆的话分数掉到 0.8 上下）
    const HHomMat2D hoMove = moveOf(17.3, 151.2, 148.6, 5.3, -3.7);                       // 20261109 ZJH 运动
    const Hit h = hitOnce(pTool.get(), QStringLiteral("形状匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    MESSAGE("轮廓匹配：角 " << h.dAngle << "，分 " << h.dScore << "，点偏差 " << h.dDevPoint << "，base 偏差 " << h.dDevBase);   // 20261109 ZJH 记录
    CHECK(h.bFound);                                                                       // 20261109 ZJH 找到
    CHECK(h.dDevPoint < 0.15);                                                             // 20261109 ZJH 报的点 = 框中心的实际像素位置
    CHECK(h.dDevBase < 0.15);                                                              // 20261109 ZJH base 对
    CHECK(std::abs(h.dAngle - 17.3) < 0.2);                                                // 20261109 ZJH 角度相对训练图（不相对框）
    CHECK(h.dScore > 0.9);                                                                 // 20261109 ZJH 分数高
    // 20261109 ZJH 第二个实例只给模型文件：读盘复用，参考点照旧在框中心（摘要的基准与模型原点一致）
    std::unique_ptr<ITool> pReuse = registry.create(QStringLiteral("ShapeMatch"));         // 20261109 ZJH 新实例
    ParamSet ps2 = ps;                                                                     // 20261109 ZJH 同一套参数
    ps2.set("refImage", QString());                                                        // 20261109 ZJH 不给参考图：只能读盘
    REQUIRE_MESSAGE(pReuse->applyParams(ps2, &strErr), strErr.toStdString());              // 20261109 ZJH 读盘成功
    const Hit h2 = hitOnce(pReuse.get(), QStringLiteral("形状匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    CHECK(h2.bFound);                                                                      // 20261109 ZJH 找到
    CHECK(h2.dDevPoint < 0.15);                                                            // 20261109 ZJH 读盘后的参考点仍在框中心
    CHECK(h2.dDevBase < 0.15);                                                             // 20261109 ZJH base 对
}

TEST_CASE("R1 轮廓匹配多模板：一份旋转框的模板照样训、找到、点在框中心") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("smm");                                                 // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/a.ref.png");                          // 20261109 ZJH 这一份的参考图
    render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261109 ZJH 落盘
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));          // 20261109 ZJH 被测
    REQUIRE(pTool);                                                                        // 20261109 ZJH 插件里要有
    QJsonObject e;                                                                         // 20261109 ZJH 一份模板
    e.insert("name", QStringLiteral("A"));                                                 // 20261109 ZJH 名字
    e.insert("on", true);                                                                  // 20261109 ZJH 启用
    e.insert("refImage", strRef);                                                          // 20261109 ZJH 参考图
    e.insert("modelRoi", QJsonObject::fromVariantMap(rect2(kCenR, kCenC, kPhi0, 80.0, 16.0)));   // 20261109 ZJH 旋转框
    ParamSet ps;                                                                           // 20261109 ZJH 参数
    ps.set("templates", QString::fromUtf8(QJsonDocument(QJsonArray{e}).toJson(QJsonDocument::Compact)));   // 20261109 ZJH 多模板清单
    ps.set("minScore", 0.5);                                                               // 20261109 ZJH 查找下限
    ps.set("angleStart", -30.0); ps.set("angleExtent", 60.0);                              // 20261109 ZJH 角度窗
    QString strErr;                                                                        // 20261109 ZJH 拒绝原因
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());                // 20261109 ZJH 训练
    const HHomMat2D hoMove = moveOf(-12.4, 149.0, 152.0, -4.1, 6.2);                      // 20261109 ZJH 另一个运动
    const Hit h = hitOnce(pTool.get(), QStringLiteral("形状匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    MESSAGE("多模板旋转框：角 " << h.dAngle << "，分 " << h.dScore << "，点偏差 " << h.dDevPoint);   // 20261109 ZJH 记录
    CHECK(h.bFound);                                                                       // 20261109 ZJH 找到
    CHECK(h.dDevPoint < 0.15);                                                             // 20261109 ZJH 点在框中心
    CHECK(std::abs(h.dAngle + 12.4) < 0.2);                                                // 20261109 ZJH 角对
    CHECK(h.dScore > 0.9);                                                                 // 20261109 ZJH 模型里没混进干扰圆
}

TEST_CASE("R1 轮廓匹配：旋转框伸出参考图，参考点仍钉在框中心（HALCON 的缺省参考点按训练域 ∩ 图域算）") {
    // 20261109 ZJH 变异 O4 存活后补：框整个在图内时「训练域重心」与「训练域 ∩ 图域的重心」一样，照不出缺省参考点该按哪个算。
    // 先在本线程建一张大图：区域裁剪（tsp）撑到 1000，框伸出 300×300 参考图的那一截不会先被裁剪裁掉——这时两者差好几个像素
    HImage hoBig; hoBig.GenImageConst("byte", 1000, 1000);
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("smout");                                               // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                            // 20261109 ZJH 参考图
    render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261109 ZJH 落盘
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));          // 20261109 ZJH 被测
    REQUIRE(pTool);                                                                        // 20261109 ZJH 插件里要有
    ParamSet ps;                                                                           // 20261109 ZJH 训练参数
    ps.set("refImage", strRef);                                                            // 20261109 ZJH 参考图
    ps.set("modelFile", strDir + QStringLiteral("/sm.gshm"));                              // 20261109 ZJH 模型文件
    // 20261109 ZJH 沿斜条方向拉长到半长 200：两头伸出参考图（列 −31 / 332），干扰圆仍在框外（v ≈ ±62）
    ps.set("modelRoi", rect2(kCenR, kCenC, kPhi0, 200.0, 16.0));
    ps.set("trainRequest", 1);                                                             // 20261109 ZJH 训练一次
    ps.set("minScore", 0.5);                                                               // 20261109 ZJH 查找下限
    ps.set("angleStart", -30.0); ps.set("angleExtent", 60.0);                              // 20261109 ZJH 角度窗
    QString strErr;                                                                        // 20261109 ZJH 拒绝原因
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());                // 20261109 ZJH 训练
    const HHomMat2D hoMove = moveOf(17.3, 151.2, 148.6, 5.3, -3.7);                       // 20261109 ZJH 运动
    const Hit h = hitOnce(pTool.get(), QStringLiteral("形状匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    MESSAGE("伸出参考图的旋转框：角 " << h.dAngle << "，分 " << h.dScore << "，点偏差 " << h.dDevPoint << "，base 偏差 " << h.dDevBase);   // 20261109 ZJH 记录
    CHECK(h.bFound);                                                                       // 20261109 ZJH 找到
    CHECK(h.dDevPoint < 0.15);                                                             // 20261109 ZJH 报的点仍是框中心
    CHECK(h.dDevBase < 0.15);                                                              // 20261109 ZJH base 对
}

TEST_CASE("R1 灰度匹配：30° 旋转框 → 模型区域是斜的 → 转 17.3° 平移后找到、位姿对真值；模型原点钉在框中心") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("ncc");                                                 // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                            // 20261109 ZJH 参考图
    const HImage hoRefImg = render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0));         // 20261109 ZJH 参考图
    hoRefImg.WriteImage("png", 0, strRef.toStdString().c_str());                           // 20261109 ZJH 落盘
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));            // 20261109 ZJH 被测
    REQUIRE(pTool);                                                                        // 20261109 ZJH 插件里要有
    ParamSet ps;                                                                           // 20261109 ZJH 训练参数
    ps.set("refImage", strRef);                                                            // 20261109 ZJH 参考图
    ps.set("modelFile", strDir + QStringLiteral("/ncc.ncm"));                              // 20261109 ZJH 模型文件
    ps.set("modelRoi", rect2(kCenR, kCenC, kPhi0, 80.0, 16.0));                            // 20261109 ZJH 旋转框
    ps.set("minScore", 0.5);                                                               // 20261109 ZJH 查找下限
    QString strErr;                                                                        // 20261109 ZJH 拒绝原因
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());                // 20261109 ZJH 训练
    // 20261109 ZJH 模型区域（HALCON 读回）：斜的——面积 ≈ 框面积、方向 = phi
    HNCCModel hoModel;                                                                     // 20261109 ZJH 盘上的模型
    hoModel.ReadNccModel((strDir + QStringLiteral("/ncc.ncm")).toStdString().c_str());     // 20261109 ZJH 读
    const HRegion hoModelReg = hoModel.GetNccModelRegion();                                // 20261109 ZJH 模型区域
    double dR = 0.0, dC = 0.0;                                                             // 20261109 ZJH 重心出参
    const double dArea = static_cast<double>(hoModelReg.AreaCenter(&dR, &dC));             // 20261109 ZJH 面积
    double dOrient = hoModelReg.OrientationRegion();                                       // 20261109 ZJH 方向
    while (dOrient < 0.0) dOrient += kPi;                                                  // 20261109 ZJH 折到 [0, π)
    MESSAGE("灰度匹配模型区域：面积 " << dArea << "，方向 " << dOrient * 180.0 / kPi << "°");   // 20261109 ZJH 记录
    CHECK(dArea == doctest::Approx(161.0 * 33.0).epsilon(0.02));                           // 20261109 ZJH 面积 ≈ 框面积（像素含边，±2%）
    CHECK(dOrient == doctest::Approx(kPhi0).epsilon(0.01));                                // 20261109 ZJH 方向 = phi
    // 20261109 ZJH 模型原点 = 框中心 − 训练域重心（HALCON 的原点相对训练域重心），摘要的参考点 = 框中心
    double dCogR = 0.0, dCogC = 0.0;                                                       // 20261109 ZJH 训练域重心
    HRegion hoFull; hoFull.GenRectangle1(0.0, 0.0, static_cast<double>(kH - 1), static_cast<double>(kW - 1));   // 20261109 ZJH 整幅图
    modelBoxRegion(modelBoxOf(rect2(kCenR, kCenC, kPhi0, 80.0, 16.0))).Intersection(hoFull).AreaCenter(&dCogR, &dCogC);   // 20261109 ZJH 同算子：框 ∩ 图域的重心
    double dOrgR = 0.0, dOrgC = 0.0;                                                       // 20261109 ZJH 模型原点
    hoModel.GetNccModelOrigin(&dOrgR, &dOrgC);                                             // 20261109 ZJH 读
    CHECK(dOrgR == doctest::Approx(kCenR - dCogR).epsilon(1e-9));                          // 20261109 ZJH 原点钉在框中心：行
    CHECK(dOrgC == doctest::Approx(kCenC - dCogC).epsilon(1e-9));                          // 20261109 ZJH 列
    const QJsonObject o = readJson(strDir + QStringLiteral("/ncc.model.json"));           // 20261109 ZJH 摘要
    CHECK(o.value("cogRow").toDouble() == kCenR);                                          // 20261109 ZJH 参考点 = 框中心（逐位）
    CHECK(o.value("cogCol").toDouble() == kCenC);                                          // 20261109 ZJH 同上
    CHECK(o.value("refPhi").toDouble() == kPhi0);                                          // 20261109 ZJH 框的转角进摘要（模板窗格画斜框用）
    // 20261109 ZJH 转 17.3° + 平移：找到、点 / base / 角对真值；模型里没混进干扰圆（分数高）
    const HHomMat2D hoMove = moveOf(17.3, 151.2, 148.6, 5.3, -3.7);                       // 20261109 ZJH 运动
    const Hit h = hitOnce(pTool.get(), QStringLiteral("灰度匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    MESSAGE("灰度匹配：角 " << h.dAngle << "，分 " << h.dScore << "，点偏差 " << h.dDevPoint << "，base 偏差 " << h.dDevBase);   // 20261109 ZJH 记录
    CHECK(h.bFound);                                                                       // 20261109 ZJH 找到
    CHECK(h.dDevPoint < 0.15);                                                             // 20261109 ZJH 点 = 框中心的实际像素位置
    CHECK(h.dDevBase < 0.15);                                                              // 20261109 ZJH base 对
    CHECK(std::abs(h.dAngle - 17.3) < 0.3);                                                // 20261109 ZJH 角对
    CHECK(h.dScore > 0.93);                                                                // 20261109 ZJH 分数高
    {
        // 20261109 ZJH 叠加：模型框按「找到的角 + 框自己的转角」画——四个角落在被运动搬过去的框角上
        Rig rig(render(Pattern::Bar, hoMove), QStringLiteral("灰度匹配"));                // 20261109 ZJH 当前图上下文
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);                                    // 20261109 ZJH 跑
        const double dDevCorner = boxOverlayCornerDev(rig, OverlayKind::Rect, hoMove, rect2(kCenR, kCenC, kPhi0, 80.0, 16.0));   // 20261109 ZJH 四角偏差
        MESSAGE("灰度匹配叠加框四角最大偏差 " << dDevCorner);                              // 20261109 ZJH 记录
        CHECK(dDevCorner < 0.2);                                                           // 20261109 ZJH 斜框画在件上
    }
    // 20261109 ZJH 读盘复用：新实例只给模型文件，参考点照旧在框中心
    std::unique_ptr<ITool> pReuse = registry.create(QStringLiteral("NccMatch"));           // 20261109 ZJH 新实例
    ParamSet ps2 = ps;                                                                     // 20261109 ZJH 同一套参数
    ps2.set("refImage", QString());                                                        // 20261109 ZJH 只读盘
    REQUIRE_MESSAGE(pReuse->applyParams(ps2, &strErr), strErr.toStdString());              // 20261109 ZJH 装载
    const Hit h2 = hitOnce(pReuse.get(), QStringLiteral("灰度匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    CHECK(h2.bFound);                                                                      // 20261109 ZJH 找到
    CHECK(h2.dDevPoint < 0.15);                                                            // 20261109 ZJH 读盘后点仍在框中心
    {
        // 20261109 ZJH 读盘后叠加框照样转（转角从摘要 refPhi 读回；变异 V3 存活后补）
        Rig rig(render(Pattern::Bar, hoMove), QStringLiteral("灰度匹配"));                // 20261109 ZJH 当前图上下文
        REQUIRE(pReuse->run(rig.ctx) == ToolStatus::Ok);                                   // 20261109 ZJH 跑
        CHECK(boxOverlayCornerDev(rig, OverlayKind::Rect, hoMove, rect2(kCenR, kCenC, kPhi0, 80.0, 16.0)) < 0.2);   // 20261109 ZJH 斜框画在件上
    }
}

TEST_CASE("R1 形变匹配（透视 / 描述符 / 局部）：30° 旋转框训练 → 模型原点钉在框中心 → 转 17.3° 平移后找到") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("dfm");                                                 // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strRef = strDir + QStringLiteral("/ref.png");                            // 20261109 ZJH 参考图
    // 20261109 ZJH Chip2：干扰圆在同尺寸轴向正方形的角里、旋转框外（见 Pattern 的注）
    render(Pattern::Chip2, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strRef.toStdString().c_str());   // 20261109 ZJH 落盘
    const QVariantMap roiRot = rect2(kCenR, kCenC, kPhi0, 52.0, 52.0);                     // 20261109 ZJH 旋转框：紧框住斜芯片（90×90，框 104×104）
    double dCogR = 0.0, dCogC = 0.0;                                                       // 20261109 ZJH 训练域重心（同算子：框 ∩ 图域）
    HRegion hoFull; hoFull.GenRectangle1(0.0, 0.0, static_cast<double>(kH - 1), static_cast<double>(kW - 1));   // 20261109 ZJH 整幅图
    modelBoxRegion(modelBoxOf(roiRot)).Intersection(hoFull).AreaCenter(&dCogR, &dCogC);    // 20261109 ZJH 求
    const HHomMat2D hoMove = moveOf(17.3, 151.2, 148.6, 5.3, -3.7);                       // 20261109 ZJH 运动
    const HImage hoCur = render(Pattern::Chip2, hoMove);                                   // 20261109 ZJH 当前图（干扰圆不动）
    // 20261109 ZJH 三档逐个
    for (const char* szMode : {"planar", "descriptor", "local"}) {
        const std::string strMode = szMode;                                                // 20261109 ZJH 模式名（不流式输出 const char*）
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch")); // 20261109 ZJH 每档一个实例
        REQUIRE(pTool);                                                                    // 20261109 ZJH 插件里要有
        const QString strModel = strDir + QStringLiteral("/def_") + QString::fromStdString(strMode) + (strMode == "descriptor" ? QStringLiteral(".dsm") : QStringLiteral(".dfm"));   // 20261109 ZJH 模型文件
        ParamSet ps;                                                                       // 20261109 ZJH 训练参数
        ps.set("mode", QString::fromStdString(strMode));                                   // 20261109 ZJH 模式
        ps.set("refImage", strRef);                                                        // 20261109 ZJH 参考图
        ps.set("modelFile", strModel);                                                     // 20261109 ZJH 模型文件
        ps.set("modelRoi", roiRot);                                                        // 20261109 ZJH 旋转框
        ps.set("minScore", strMode == "descriptor" ? 0.2 : 0.4);                           // 20261109 ZJH 同 TestDeformableMatch 口径
        if (strMode == "planar") { ps.set("angleStart", -3.0); ps.set("angleExtent", 40.0); }   // 20261109 ZJH 透视档：角度窗罩住 17.3°
        QString strErr;                                                                    // 20261109 ZJH 拒绝原因
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());            // 20261109 ZJH 训练
        // 20261109 ZJH 模型原点 = 框中心 − 训练域重心；摘要参考点 = 框中心、带转角
        double dOrgR = 0.0, dOrgC = 0.0;                                                   // 20261109 ZJH 模型原点
        if (strMode == "descriptor") {                                                     // 20261109 ZJH 描述符模型
            HDescriptorModel hoM; hoM.ReadDescriptorModel(strModel.toStdString().c_str()); // 20261109 ZJH 读
            hoM.GetDescriptorModelOrigin(&dOrgR, &dOrgC);                                  // 20261109 ZJH 原点
        } else {                                                                           // 20261109 ZJH 形变模型
            HDeformableModel hoM; hoM.ReadDeformableModel(strModel.toStdString().c_str()); // 20261109 ZJH 读
            hoM.GetDeformableModelOrigin(&dOrgR, &dOrgC);                                  // 20261109 ZJH 原点
            // 20261109 ZJH 模型只含框里的东西：首层模型轮廓搬回参考图（相对模型原点 = 框中心）后全在旋转框里（外扩 3 px）——
            // 旋转框外、轴向正方形角里的两个干扰圆不在模型里（训练按摆正的范围取区域时它们会进来）
            int nAll = 0;                                                                  // 20261109 ZJH 总点数
            const int nOut = pointsOutsideBox(hoM.GetDeformableModelContours(1), kCenR, kCenC, 52.0, 52.0, 3.0, &nAll);   // 20261109 ZJH 框外点数
            MESSAGE("形变匹配 " << strMode << " 模型：" << nAll << " 点，框外 " << nOut << " 点");   // 20261109 ZJH 记录
            CHECK(nAll > 100);                                                             // 20261109 ZJH 模型有点
            CHECK(nOut == 0);                                                              // 20261109 ZJH 一点都不在框外
        }
        CHECK(dOrgR == doctest::Approx(kCenR - dCogR).epsilon(1e-9));                      // 20261109 ZJH 原点钉在框中心：行
        CHECK(dOrgC == doctest::Approx(kCenC - dCogC).epsilon(1e-9));                      // 20261109 ZJH 列
        const QJsonObject o = readJson(strDir + QStringLiteral("/def_") + QString::fromStdString(strMode) + QStringLiteral(".model.json"));   // 20261109 ZJH 摘要
        CHECK(o.value("cogRow").toDouble() == kCenR);                                      // 20261109 ZJH 参考点 = 框中心
        CHECK(o.value("cogCol").toDouble() == kCenC);                                      // 20261109 ZJH 同上
        CHECK(o.value("refPhi").toDouble() == kPhi0);                                      // 20261109 ZJH 转角进摘要
        const Hit h = hitOnce(pTool.get(), QStringLiteral("形变匹配"), hoMove, hoCur);     // 20261109 ZJH 找
        MESSAGE("形变匹配 " << strMode << "：角 " << h.dAngle << "，分 " << h.dScore << "，点偏差 " << h.dDevPoint << "，base 偏差 " << h.dDevBase);   // 20261109 ZJH 记录
        CHECK(h.bFound);                                                                   // 20261109 ZJH 找到
        if (strMode == "local") {                                                          // 20261109 ZJH 局部档只回位置（精度 0.05–0.66 px，见 TestMatchPointPixel ②）
            const double dDevCog = distOf(BasePoint{h.dRow, h.dCol}, movePoint(hoMove, dCogR, dCogC));   // 20261109 ZJH 与「训练域重心被搬到的地方」之差（对照：原点没钉住时它小）
            MESSAGE("形变匹配 local：距框中心真值 " << h.dDevPoint << "，距训练域重心真值 " << dDevCog);   // 20261109 ZJH 记录
            CHECK(h.dDevPoint < 1.0);                                                      // 20261109 ZJH 位置在框中心附近
            continue;                                                                      // 20261109 ZJH 不判角与 base
        }
        CHECK(h.dDevPoint < 0.3);                                                          // 20261109 ZJH 透视 / 描述符：点 = 框中心的实际像素位置
        CHECK(h.dDevBase < 0.3);                                                           // 20261109 ZJH base 对
        CHECK(std::abs(h.dAngle - 17.3) < 0.5);                                            // 20261109 ZJH 角对（相对训练图）
        Rig rig(hoCur, QStringLiteral("形变匹配"));                                        // 20261109 ZJH 再跑一次读叠加
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);                                    // 20261109 ZJH 跑
        const double dDevCorner = boxOverlayCornerDev(rig, OverlayKind::Polyline, hoMove, roiRot);   // 20261109 ZJH 四角框（闭合折线）的偏差
        MESSAGE("形变匹配 " << strMode << " 叠加四角框最大偏差 " << dDevCorner);           // 20261109 ZJH 记录
        CHECK(dDevCorner < 0.5);                                                           // 20261109 ZJH 四角框跟着框转、画在件上
    }
}

// ============================================================================ ③ 老配方零影响、存盘往返

namespace {
// 20261109 ZJH 改前金样（基点 dd764458 的全目标构建上实测：下面「老配方零影响」用例打印的 RotboxGolden 行）：老四键配方训出的摘要 / 原点 / 找到结果
struct LegacyGolden {
    const char* szSmDigest;                  // 20261109 ZJH 轮廓匹配摘要指纹
    double dSmCentRow, dSmCentCol;           // 20261109 ZJH 轮廓匹配训练域重心
    double dSmRow, dSmCol, dSmAngle, dSmScore;   // 20261109 ZJH 轮廓匹配找到结果
    double dNccCogRow, dNccCogCol, dNccArea; // 20261109 ZJH 灰度匹配训练域重心、模型区域面积
    double dNccRow, dNccCol, dNccAngle, dNccScore;   // 20261109 ZJH 灰度匹配找到结果
    double dDefCogRow, dDefCogCol;           // 20261109 ZJH 形变匹配（透视）训练域重心
    double dDefRow, dDefCol, dDefAngle, dDefScore;   // 20261109 ZJH 形变匹配找到结果
};
// 20261109 ZJH 基点 dd764458 的全目标构建上单跑本文件（-sf=*TestModelBoxRotate*）打出的 RotboxGolden 行，原样抄进来。
// 轮廓 / 灰度匹配的分数不高（0.78 / 0.83）是对的：老框是斜条的外接框，把两个不动的干扰圆也框进了模型——这正是要旋转框的理由
const LegacyGolden kGolden = {"22421332411bb9c7921134db2ce6c99e", 150.5, 150.5, 153.42703031109068, 147.70039026160302, 11.701167606502761, 0.779095445993363,
                              150.5, 150.5, 17920, 154.72406626970064, 146.70780864715346, 11.382723536854083, 0.8276682629647516,
                              150.5, 150.5, 153.24947846870575, 147.92993929953559, 11.693522249778395, 0.91153538227081299};
const QVariantMap kLegacySm = rect1(95.4, 70.6, 205.5, 230.3);     // 20261109 ZJH 轮廓 / 灰度匹配的老框（小数角点、轴向，框住斜条的外接框）
const QVariantMap kLegacyDef = rect1(78.6, 79.2, 222.4, 221.7);    // 20261109 ZJH 形变匹配的老框（框住斜芯片的外接框）
}   // namespace

TEST_CASE("R1 老配方零影响：老四键配方训出的摘要 / 重心 / 模型区域 / 找到结果与改前逐位相同") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("legacy");                                              // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strBarRef = strDir + QStringLiteral("/bar.png");                         // 20261109 ZJH 斜条参考图
    const QString strChipRef = strDir + QStringLiteral("/chip.png");                       // 20261109 ZJH 斜芯片参考图
    render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strBarRef.toStdString().c_str());    // 20261109 ZJH 落盘
    render(Pattern::Chip, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strChipRef.toStdString().c_str());  // 20261109 ZJH 落盘
    const HHomMat2D hoMove = moveOf(11.7, 151.2, 148.6, 3.1, -2.4);                       // 20261109 ZJH 运动
    QString strErr;                                                                        // 20261109 ZJH 拒绝原因
    // 20261109 ZJH 轮廓匹配
    std::unique_ptr<ITool> pSm = registry.create(QStringLiteral("ShapeMatch"));
    REQUIRE(pSm);                                                                          // 20261109 ZJH 插件里要有
    {
        ParamSet ps;                                                                       // 20261109 ZJH 老配方
        ps.set("refImage", strBarRef); ps.set("modelFile", strDir + QStringLiteral("/sm.gshm"));   // 20261109 ZJH 参考图、模型文件
        ps.set("modelRoi", kLegacySm); ps.set("trainRequest", 1); ps.set("minScore", 0.5);         // 20261109 ZJH 老框、训练、下限
        ps.set("angleStart", -30.0); ps.set("angleExtent", 60.0);                                  // 20261109 ZJH 角度窗
        REQUIRE_MESSAGE(pSm->applyParams(ps, &strErr), strErr.toStdString());             // 20261109 ZJH 训练
    }
    const QJsonObject oSm = readJson(strDir + QStringLiteral("/sm.model.json"));          // 20261109 ZJH 摘要
    const Hit hSm = hitOnce(pSm.get(), QStringLiteral("形状匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    // 20261109 ZJH 灰度匹配
    std::unique_ptr<ITool> pNcc = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pNcc);                                                                         // 20261109 ZJH 插件里要有
    {
        ParamSet ps;                                                                       // 20261109 ZJH 老配方
        ps.set("refImage", strBarRef); ps.set("modelFile", strDir + QStringLiteral("/ncc.ncm"));   // 20261109 ZJH 参考图、模型文件
        ps.set("modelRoi", kLegacySm); ps.set("minScore", 0.5);                                     // 20261109 ZJH 老框、下限
        REQUIRE_MESSAGE(pNcc->applyParams(ps, &strErr), strErr.toStdString());            // 20261109 ZJH 训练
    }
    const QJsonObject oNcc = readJson(strDir + QStringLiteral("/ncc.model.json"));        // 20261109 ZJH 摘要
    HNCCModel hoNcc; hoNcc.ReadNccModel((strDir + QStringLiteral("/ncc.ncm")).toStdString().c_str());   // 20261109 ZJH 盘上模型
    double dR = 0.0, dC = 0.0;                                                             // 20261109 ZJH 重心出参（不用）
    const double dNccArea = static_cast<double>(hoNcc.GetNccModelRegion().AreaCenter(&dR, &dC));   // 20261109 ZJH 模型区域面积
    const Hit hNcc = hitOnce(pNcc.get(), QStringLiteral("灰度匹配"), hoMove, render(Pattern::Bar, hoMove));   // 20261109 ZJH 找
    // 20261109 ZJH 形变匹配（透视）
    std::unique_ptr<ITool> pDef = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pDef);                                                                         // 20261109 ZJH 插件里要有
    {
        ParamSet ps;                                                                       // 20261109 ZJH 老配方
        ps.set("mode", QStringLiteral("planar")); ps.set("refImage", strChipRef);          // 20261109 ZJH 透视档、参考图
        ps.set("modelFile", strDir + QStringLiteral("/def.dfm")); ps.set("modelRoi", kLegacyDef);   // 20261109 ZJH 模型文件、老框
        ps.set("minScore", 0.4); ps.set("angleStart", -8.0); ps.set("angleExtent", 40.0);           // 20261109 ZJH 下限、角度窗
        REQUIRE_MESSAGE(pDef->applyParams(ps, &strErr), strErr.toStdString());            // 20261109 ZJH 训练
    }
    const QJsonObject oDef = readJson(strDir + QStringLiteral("/def.model.json"));        // 20261109 ZJH 摘要
    const Hit hDef = hitOnce(pDef.get(), QStringLiteral("形变匹配"), hoMove, render(Pattern::Chip, hoMove));   // 20261109 ZJH 找
    // 20261109 ZJH 打出全部读数（17 位有效数字）：基点构建上跑一遍就是金样
    std::printf("RotboxGolden {\"%s\", %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g, %.17g}\n",
                qPrintable(oSm.value("paramDigest").toString()), oSm.value("domainCentroidRow").toDouble(), oSm.value("domainCentroidCol").toDouble(),
                hSm.dRow, hSm.dCol, hSm.dAngle, hSm.dScore,
                oNcc.value("cogRow").toDouble(), oNcc.value("cogCol").toDouble(), dNccArea, hNcc.dRow, hNcc.dCol, hNcc.dAngle, hNcc.dScore,
                oDef.value("cogRow").toDouble(), oDef.value("cogCol").toDouble(), hDef.dRow, hDef.dCol, hDef.dAngle, hDef.dScore);
    REQUIRE(hSm.bFound); REQUIRE(hNcc.bFound); REQUIRE(hDef.bFound);                       // 20261109 ZJH 三个都找到
    CHECK(oSm.value("paramDigest").toString() == QString::fromLatin1(kGolden.szSmDigest)); // 20261109 ZJH 摘要指纹不变 = 盘上老模型照旧复用、不重训
    CHECK_FALSE(oSm.contains("tplDefaultRow"));                                            // 20261109 ZJH 老框不写缺省参考点（摘要逐字是老样子）
    CHECK_FALSE(oSm.value("roi").toObject().contains("phi"));                              // 20261109 ZJH 摘要里的框还是四键
    CHECK(oSm.value("domainCentroidRow").toDouble() == kGolden.dSmCentRow);                // 20261109 ZJH 训练域重心逐位相同（区域逐像素相同）
    CHECK(oSm.value("domainCentroidCol").toDouble() == kGolden.dSmCentCol);                // 20261109 ZJH 同上
    CHECK(hSm.dRow == kGolden.dSmRow); CHECK(hSm.dCol == kGolden.dSmCol);                  // 20261109 ZJH 找到结果逐位相同
    CHECK(hSm.dAngle == kGolden.dSmAngle); CHECK(hSm.dScore == kGolden.dSmScore);          // 20261109 ZJH 同上
    CHECK(oNcc.value("cogRow").toDouble() == kGolden.dNccCogRow);                          // 20261109 ZJH 灰度匹配重心
    CHECK(oNcc.value("cogCol").toDouble() == kGolden.dNccCogCol);                          // 20261109 ZJH 同上
    CHECK_FALSE(oNcc.contains("refPhi"));                                                  // 20261109 ZJH 老框不写转角
    CHECK(dNccArea == kGolden.dNccArea);                                                   // 20261109 ZJH 模型区域面积
    CHECK(hNcc.dRow == kGolden.dNccRow); CHECK(hNcc.dCol == kGolden.dNccCol);              // 20261109 ZJH 找到结果
    CHECK(hNcc.dAngle == kGolden.dNccAngle); CHECK(hNcc.dScore == kGolden.dNccScore);      // 20261109 ZJH 同上
    CHECK(oDef.value("cogRow").toDouble() == kGolden.dDefCogRow);                          // 20261109 ZJH 形变匹配重心
    CHECK(oDef.value("cogCol").toDouble() == kGolden.dDefCogCol);                          // 20261109 ZJH 同上
    CHECK_FALSE(oDef.contains("refPhi"));                                                  // 20261109 ZJH 老框不写转角
    CHECK(hDef.dRow == kGolden.dDefRow); CHECK(hDef.dCol == kGolden.dDefCol);              // 20261109 ZJH 找到结果
    CHECK(hDef.dAngle == kGolden.dDefAngle); CHECK(hDef.dScore == kGolden.dDefScore);      // 20261109 ZJH 同上
}

TEST_CASE("R1 存盘往返：三种匹配的旋转框存盘再读回逐位相等、老四键配方存出来还是四键") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    // 20261109 ZJH 三种算子各两种框
    for (const char* szType : {"ShapeMatch", "NccMatch", "DeformableMatch"}) {
        const std::string strType = szType;                                                // 20261109 ZJH 类型名
        for (const QVariantMap& roiIn : {rect2(120.25, 133.5, -0.41, 60.5, 22.75), rect1(50.4, 60.6, 150.5, 170.3)}) {
            std::unique_ptr<ITool> pTool = registry.create(QString::fromStdString(strType));   // 20261109 ZJH 被测
            REQUIRE(pTool);                                                                // 20261109 ZJH 插件里要有
            ParamSet ps;                                                                   // 20261109 ZJH 只给框（没参考图：不训练，参数照收）
            ps.set("modelRoi", roiIn);                                                     // 20261109 ZJH 框
            QString strErr;                                                                // 20261109 ZJH 拒绝原因
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());        // 20261109 ZJH 收
            QJsonObject o; pTool->save(o);                                                 // 20261109 ZJH 存
            CHECK_MESSAGE(o.value("modelRoi").toObject().toVariantMap() == roiIn, strType);   // 20261109 ZJH 存出来就是原样（五键还是五键、四键还是四键、逐位）
            std::unique_ptr<ITool> pBack = registry.create(QString::fromStdString(strType));   // 20261109 ZJH 新实例
            pBack->load(o);                                                                // 20261109 ZJH 读回
            QJsonObject o2; pBack->save(o2);                                               // 20261109 ZJH 再存
            CHECK_MESSAGE(o2 == o, strType);                                               // 20261109 ZJH 往返相等
        }
    }
}

TEST_CASE("R1 只转不挪也是改了建模输入：三种匹配都当场重训（摘要里的转角跟着变）") {
    ToolRegistry registry;                                                                 // 20261109 ZJH 注册表
    loadPlugins(registry);                                                                 // 20261109 ZJH 装插件
    const QString strDir = tempDir("turn");                                                // 20261109 ZJH 临时目录
    DirGuard guard{strDir};                                                                // 20261109 ZJH 收尾删除
    const QString strBar = strDir + QStringLiteral("/bar.png");                            // 20261109 ZJH 斜条参考图
    const QString strChip = strDir + QStringLiteral("/chip.png");                          // 20261109 ZJH 斜芯片参考图
    render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strBar.toStdString().c_str());     // 20261109 ZJH 落盘
    render(Pattern::Chip, moveOf(0.0, 0.0, 0.0, 0.0, 0.0)).WriteImage("png", 0, strChip.toStdString().c_str());   // 20261109 ZJH 落盘
    // 20261109 ZJH 三种算子：类型、参考图、模型文件、摘要里转角的键（轮廓匹配在 roi 里、另两个是 refPhi）
    struct Case { const char* szType; QString strRef; QString strModel; double dLen1; double dLen2; };
    const Case arrCases[] = {{"ShapeMatch", strBar, strDir + QStringLiteral("/t.gshm"), 80.0, 16.0},
                             {"NccMatch", strBar, strDir + QStringLiteral("/t.ncm"), 80.0, 16.0},
                             {"DeformableMatch", strChip, strDir + QStringLiteral("/t.dfm"), 52.0, 52.0}};
    for (const Case& c : arrCases) {
        const std::string strType = c.szType;                                              // 20261109 ZJH 类型名
        std::unique_ptr<ITool> pTool = registry.create(QString::fromStdString(strType));   // 20261109 ZJH 被测
        REQUIRE(pTool);                                                                    // 20261109 ZJH 插件里要有
        ParamSet ps;                                                                       // 20261109 ZJH 参数
        ps.set("refImage", c.strRef);                                                      // 20261109 ZJH 参考图
        ps.set("modelFile", c.strModel);                                                   // 20261109 ZJH 模型文件
        ps.set("modelRoi", rect2(kCenR, kCenC, kPhi0, c.dLen1, c.dLen2));                   // 20261109 ZJH 转 30° 的框
        ps.set("trainRequest", 1);                                                         // 20261109 ZJH 训练
        if (strType == "DeformableMatch") ps.set("mode", QStringLiteral("planar"));        // 20261109 ZJH 形变匹配走透视档
        QString strErr;                                                                    // 20261109 ZJH 拒绝原因
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());            // 20261109 ZJH 训
        // 20261109 ZJH 只转：中心、半长不变，转角 30° → 31°（摆正后的四角一个都不变）
        ps.set("modelRoi", rect2(kCenR, kCenC, kPhi0 + kPi / 180.0, c.dLen1, c.dLen2));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());            // 20261109 ZJH 改框
        const QString strJson = c.strModel.left(c.strModel.lastIndexOf(QLatin1Char('.'))) + QStringLiteral(".model.json");   // 20261109 ZJH 摘要
        const QJsonObject o = readJson(strJson);                                           // 20261109 ZJH 读
        const double dPhiNow = strType == "ShapeMatch" ? o.value("roi").toObject().value("phi").toDouble() : o.value("refPhi").toDouble();   // 20261109 ZJH 摘要里的转角
        CHECK_MESSAGE(dPhiNow == doctest::Approx(kPhi0 + kPi / 180.0), strType);           // 20261109 ZJH 重训过：摘要是新框的转角
    }
}

// ============================================================================ ④ 界面侧纯逻辑

TEST_CASE("R1 界面口径：rect2 规格配老四键值——挂手柄、数值框、摘要、跟定位摆柄都认（同一个框、转角 0）") {
    const QVariantMap old = rect1(10.0, 20.0, 50.0, 120.0);                                // 20261109 ZJH 老配方的框
    QVector<double> vec;                                                                   // 20261109 ZJH drawing object 参数
    QString strErr;                                                                        // 20261109 ZJH 缺键原因
    REQUIRE_MESSAGE(quartz::ui::roiToDrawingParams(QStringLiteral("rect2"), old, &vec, &strErr), strErr.toStdString());   // 20261109 ZJH 挂得上手柄
    CHECK(vec == QVector<double>{30.0, 70.0, 0.0, 50.0, 20.0});                            // 20261109 ZJH 中心、转角 0、半长、半宽
    const QVector<quartz::ui::RoiField> vecF = quartz::ui::roiFields(QStringLiteral("rect2"), old);   // 20261109 ZJH 数值框
    REQUIRE(vecF.size() == 5);                                                             // 20261109 ZJH 五个数
    CHECK(vecF[0].dValue == 70.0); CHECK(vecF[1].dValue == 30.0); CHECK(vecF[2].dValue == 0.0);       // 20261109 ZJH X / Y / 角度
    CHECK(vecF[3].dValue == 100.0); CHECK(vecF[4].dValue == 40.0);                         // 20261109 ZJH 长 / 宽
    CHECK(quartz::ui::roiSummaryText(QStringLiteral("rect2"), old) == QStringLiteral("row,col,phi,len1,len2 = 30,70,0,50,20"));   // 20261109 ZJH 摘要不空
    // 20261109 ZJH 五键原样
    REQUIRE(quartz::ui::roiToDrawingParams(QStringLiteral("rect2"), rect2(1.0, 2.0, 0.5, 3.0, 4.0), &vec, &strErr));   // 20261109 ZJH 五键
    CHECK(vec == QVector<double>{1.0, 2.0, 0.5, 3.0, 4.0});                                // 20261109 ZJH 原样
    // 20261109 ZJH 跟定位摆柄（单位基准）：老四键按 rect2 规格摆出来是同一个框
    HHomMat2D hoId; hoId.HomMat2dIdentity();                                               // 20261109 ZJH 单位基准
    const RoiShown shown = roiFromBase(QStringLiteral("rect2"), old, hoId);                // 20261109 ZJH 摆
    CHECK(shown.strShape == QStringLiteral("rect2"));                                      // 20261109 ZJH 形状
    CHECK(shown.roi.value("row").toDouble() == doctest::Approx(30.0)); CHECK(shown.roi.value("col").toDouble() == doctest::Approx(70.0));   // 20261109 ZJH 中心
    CHECK(shown.roi.value("len1").toDouble() == doctest::Approx(50.0)); CHECK(shown.roi.value("len2").toDouble() == doctest::Approx(20.0)); // 20261109 ZJH 半长、半宽
}

TEST_CASE("R1 界面口径：定位点偏移按框中心（转框）/ 训练域重心（老框）；自动层数、体检、取样预检、多模板清单都认旋转框") {
    HImage hoBig; hoBig.GenImageConst("byte", kW, kH);                                     // 20261109 ZJH 本线程的区域裁剪撑到图幅（同上一条的注）
    // 20261109 ZJH 定位点偏移：转框 = 点 − 框中心（与算子钉参考点同一口径），掩模不挪基准
    double dRo = 0.0, dCo = 0.0;                                                           // 20261109 ZJH 偏移
    REQUIRE(quartz::ui::originOffset(rect2(150.3, 150.6, kPhi0, 80.0, 16.0), nullptr, 160.0, 170.0, &dRo, &dCo));   // 20261109 ZJH 转框
    CHECK(dRo == 160.0 - 150.3); CHECK(dCo == 170.0 - 150.6);                              // 20261109 ZJH 逐位
    HRegion hoMask; hoMask.GenRectangle1(140.0, 100.0, 170.0, 150.0);                     // 20261109 ZJH 一块掩模（压住框的左半）
    REQUIRE(quartz::ui::originOffset(rect2(150.3, 150.6, kPhi0, 80.0, 16.0), &hoMask, 160.0, 170.0, &dRo, &dCo));   // 20261109 ZJH 带掩模
    CHECK(dRo == 160.0 - 150.3); CHECK(dCo == 170.0 - 150.6);                              // 20261109 ZJH 基准还是框中心
    REQUIRE(quartz::ui::originOffset(rect1(0, 0, 99, 199), nullptr, 60.0, 120.0, &dRo, &dCo));   // 20261109 ZJH 老框：照改前（重心）
    CHECK(dRo == doctest::Approx(10.5)); CHECK(dCo == doctest::Approx(20.5));             // 20261109 ZJH 重心 (49.5, 99.5)
    // 20261109 ZJH 自动层数：转框按框自己的短边（与同尺寸的正框一样）
    CHECK(quartz::ui::autoPyramidLevels(rect2(150.3, 150.6, kPhi0, 80.0, 40.0)) == quartz::ui::autoPyramidLevels(rect1(0, 0, 80, 160)));   // 20261109 ZJH 同尺寸
    CHECK(quartz::ui::autoPyramidLevels(rect2(150.3, 150.6, kPhi0, 80.0, 40.0)) > 0);     // 20261109 ZJH 认得
    // 20261109 ZJH 体检：转框量得出（不是「还没框模型区」）
    const HImage hoImg = render(Pattern::Bar, moveOf(0.0, 0.0, 0.0, 0.0, 0.0));           // 20261109 ZJH 斜条图
    const quartz::ui::ModelHealth mh = quartz::ui::checkModelRoi(hoImg, rect2(kCenR, kCenC, kPhi0, 80.0, 16.0));   // 20261109 ZJH 体检
    CHECK_MESSAGE(mh.bValid, mh.strVerdict.toStdString());                                 // 20261109 ZJH 量到了
    // 20261109 ZJH 取样预检：模型框是旋转框也有面积
    QString strWhy;                                                                        // 20261109 ZJH 原因
    CHECK_MESSAGE(touch::detail::validateObjects(touch::TouchTool::ShapeMatch, rect2(100.0, 100.0, 0.3, 40.0, 20.0), QVariantMap(), &strWhy), strWhy.toStdString());   // 20261109 ZJH 过
    CHECK_FALSE(touch::detail::validateObjects(touch::TouchTool::ShapeMatch, rect2(100.0, 100.0, 0.3, 0.0, 20.0), QVariantMap(), &strWhy));   // 20261109 ZJH 没面积不过
    // 20261109 ZJH 多模板清单：转框五键原样往返、老框四键原样往返
    const QString strJson = QStringLiteral(R"js([{"modelRoi":{"col":2.5,"len1":30.25,"len2":10.5,"phi":0.75,"row":1.5},"name":"A","on":true,"refImage":"a.png"},)js"
                                           R"js({"modelRoi":{"c1":2,"c2":40.5,"r1":1,"r2":30.25},"name":"B","on":true,"refImage":"b.png"}])js");   // 20261109 ZJH 两份
    QString strErr;                                                                        // 20261109 ZJH 解析错
    const QVector<quartz::ui::TemplateItem> vec = quartz::ui::parseTemplates(strJson, &strErr);   // 20261109 ZJH 解析
    REQUIRE_MESSAGE(vec.size() == 2, strErr.toStdString());                                // 20261109 ZJH 两份
    CHECK(vec[0].roiModel == rect2(1.5, 2.5, 0.75, 30.25, 10.5));                          // 20261109 ZJH 转框五键原样
    CHECK(vec[1].roiModel == rect1(1.0, 2.0, 30.25, 40.5));                                // 20261109 ZJH 老框四键原样
    CHECK(quartz::ui::serializeTemplates(vec) == strJson);                                 // 20261109 ZJH 写回逐字相同
}
