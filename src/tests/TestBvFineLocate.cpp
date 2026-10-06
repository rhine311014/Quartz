// 20261007 ZJH 对位 P2-4a：「BV 粗定位」节点的卡尺精定位段（BetterVision 102 / 103 / 104 / 105 / 302 复刻）的用例。
// 规格：docs/reference/bettervision/06-搜索工具.md §1.9–§1.13、§3.1–§3.5、§10 C–E；10-复刻规格与缺陷清单.md S-TL-12 / 15 / 16 / 17。
// 用例名以规格编号开头；过滤只用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestBvFineLocate*"。
//
// 合成图的做法：场景按「物体坐标」描述（矩形 / 圆 / 纹理块，画家算法后者盖前者），每个像素 4×4 超采样、按刚体逆变换回物体坐标取值——
// 边缘的 50% 灰度恰好落在物体坐标的边界上（像素中心在整数坐标，与 BV 口径一致），于是期望值 = 同一刚体变换下的物体点，精确可算。
// 再过一遍 3×3 高斯（对称，不移边）。旋转中心 C = (320, 240)：q = C + R(θ)(p − C) + t。
// 精度验收按 QU-11 建议值：主点 / 辅助点 ≤0.1 px、角度 ≤0.05°（卡尺参数取局外点 0，辅助点的位置才精确可算）
#include <doctest/doctest.h>
#include "BaseTransform.h"     // 20261007 ZJH transformBasePoint
#include "BvRoughModel.h"      // 20261007 ZJH 模板模型（末尾带进 BvFineModel.h、BvCaliper.h）
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
namespace bv = quartz::tools::bv;

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261007 ZJH 圆周率
constexpr double kPosTol = 0.1;                  // 20261007 ZJH QU-11 位置容差（像素）
constexpr double kAngTol = 0.05;                 // 20261007 ZJH QU-11 角度容差（度）
constexpr int kW = 640, kH = 480;                // 20261007 ZJH 场景尺寸
const QPointF kC(320.0, 240.0);                  // 20261007 ZJH 旋转中心

std::string s8(const QString& s) { return s.toStdString(); }   // 20261007 ZJH doctest 打印用

// 20261007 ZJH 插件注册表（进程内只加载一次）
ToolRegistry& reg() {
    static ToolRegistry s_registry;                                                     // 20261007 ZJH 注册表
    static bool s_bLoaded = false;                                                      // 20261007 ZJH 加载过没有
    if (!s_bLoaded) {
        PluginHost host;                                                                // 20261007 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);   // 20261007 ZJH 装
        s_bLoaded = true;                                                               // 20261007 ZJH 记下
    }
    return s_registry;                                                                  // 20261007 ZJH 交回
}

// 20261007 ZJH 临时目录守卫
struct DirGuard {
    QString strDir;                                                                     // 20261007 ZJH 目录
    ~DirGuard() { QDir(strDir).removeRecursively(); }                                   // 20261007 ZJH 析构即删
};
// 20261007 ZJH 新建一个唯一的临时目录
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_bvfine_") + QLatin1String(szTag) + QLatin1Char('_')
                         + QUuid::createUuid().toString(QUuid::WithoutBraces);          // 20261007 ZJH 路径
    QDir().mkpath(strDir);                                                              // 20261007 ZJH 建
    return strDir;                                                                      // 20261007 ZJH 交回
}

// 20261007 ZJH 场景里的一个图形（物体坐标）：0 矩形 [x0,x1)×[y0,y1)、1 圆盘 (x0,y0) 半径 x1、2 纹理矩形（基值 ± 幅度的平滑值噪声）
struct Shape {
    int nKind = 0;          // 20261007 ZJH 种类
    double dX0 = 0.0;       // 20261007 ZJH 参数 1
    double dY0 = 0.0;       // 20261007 ZJH 参数 2
    double dX1 = 0.0;       // 20261007 ZJH 参数 3
    double dY1 = 0.0;       // 20261007 ZJH 参数 4
    double dValue = 0.0;    // 20261007 ZJH 灰度（纹理的基值）
    quint32 nSeed = 0;      // 20261007 ZJH 纹理种子
    double dAmp = 0.0;      // 20261007 ZJH 纹理幅度
};

// 20261007 ZJH 一格纹理的伪随机值 [−1, 1]（整数散列，结果逐次相同）
double hashNoise(int nX, int nY, quint32 nSeed) {
    quint32 h = static_cast<quint32>(nX) * 73856093u ^ static_cast<quint32>(nY) * 19349663u ^ nSeed * 83492791u;   // 20261007 ZJH 混合
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;                                        // 20261007 ZJH 打散
    return static_cast<double>(h & 0xFFFFu) / 32767.5 - 1.0;                            // 20261007 ZJH 归到 [−1, 1]
}

// 20261007 ZJH 平滑纹理（值噪声：6 像素一格的格点伪随机值、smoothstep 双线性插值）——带限，粗定位的 NCC 亚像素才准
//（硬边小方格在旋转后混叠，NCC 实测偏 0.1 px，会把「首末参与点沿线方向的位置」一起带偏）
double smoothNoise(double u, double v, quint32 nSeed) {
    constexpr double kCell = 5.0;                                                       // 20261007 ZJH 格距
    const double gx = u / kCell, gy = v / kCell;                                        // 20261007 ZJH 格坐标
    const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));   // 20261007 ZJH 左上格点
    double tx = gx - ix, ty = gy - iy;                                                  // 20261007 ZJH 格内位置
    tx = tx * tx * (3.0 - 2.0 * tx); ty = ty * ty * (3.0 - 2.0 * ty);                  // 20261007 ZJH smoothstep
    const double a = hashNoise(ix, iy, nSeed), b = hashNoise(ix + 1, iy, nSeed);        // 20261007 ZJH 上两格点
    const double c = hashNoise(ix, iy + 1, nSeed), d = hashNoise(ix + 1, iy + 1, nSeed);   // 20261007 ZJH 下两格点
    return (a * (1.0 - tx) + b * tx) * (1.0 - ty) + (c * (1.0 - tx) + d * tx) * ty;    // 20261007 ZJH 双线性
}

// 20261007 ZJH 物体坐标 (x, y) 处的灰度
double valueAt(const std::vector<Shape>& vec, double dBg, double x, double y) {
    double v = dBg;                                                                     // 20261007 ZJH 背景
    for (const Shape& s : vec) {
        if (s.nKind == 0 && x >= s.dX0 && x < s.dX1 && y >= s.dY0 && y < s.dY1) v = s.dValue;   // 20261007 ZJH 矩形
        if (s.nKind == 1 && (x - s.dX0) * (x - s.dX0) + (y - s.dY0) * (y - s.dY0) < s.dX1 * s.dX1) v = s.dValue;   // 20261007 ZJH 圆盘
        if (s.nKind == 2 && x >= s.dX0 && x < s.dX1 && y >= s.dY0 && y < s.dY1)
            v = s.dValue + s.dAmp * smoothNoise(x - s.dX0, y - s.dY0, s.nSeed);           // 20261007 ZJH 纹理（相对块左上角：块平移纹理跟着走）
    }
    return v;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 物体点 (x, y) 离某个图形的边界不到 d 吗（只有这些像素要超采样）
bool nearBoundary(const std::vector<Shape>& vec, double x, double y, double d) {
    for (const Shape& s : vec) {
        if (s.nKind == 1) {
            if (std::abs(std::hypot(x - s.dX0, y - s.dY0) - s.dX1) < d) return true;   // 20261007 ZJH 圆周附近
        } else {
            const bool bOuter = x > s.dX0 - d && x < s.dX1 + d && y > s.dY0 - d && y < s.dY1 + d;   // 20261007 ZJH 外扩框内
            const bool bInner = x > s.dX0 + d && x < s.dX1 - d && y > s.dY0 + d && y < s.dY1 - d;   // 20261007 ZJH 内缩框内
            if (bOuter && !bInner) return true;                                         // 20261007 ZJH 矩形边附近
        }
    }
    return false;                                                                       // 20261007 ZJH 离边界都远
}

// 20261007 ZJH 渲染：像素 q 的值 = 像素面积上 valueAt(C + R(−θ)(q − C − t)) 的平均——边界附近 16×16 超采样（边缘位置量化 ≤1/32 px；
// 4×4 时每行量化到 1/8 px，单个卡尺点实测偏 0.1 px），离边界远的取中心一点（平滑纹理）；再 3×3 高斯
HalconCpp::HImage render(const std::vector<Shape>& vec, double dBg, double dThetaDeg, double dDx, double dDy) {
    constexpr int kSub = 16;                                                            // 20261007 ZJH 每轴子样本数
    std::vector<unsigned char> buf(static_cast<size_t>(kW) * kH);                       // 20261007 ZJH 缓冲
    const double c = std::cos(dThetaDeg * kPi / 180.0), s = std::sin(dThetaDeg * kPi / 180.0);   // 20261007 ZJH 旋转
    // 20261007 ZJH 图像点 → 物体点（R(−θ) 回物体坐标）
    auto fnObj = [&](double qx0, double qy0) {
        const double qx = qx0 - kC.x() - dDx, qy = qy0 - kC.y() - dDy;                  // 20261007 ZJH q − C − t
        return QPointF(kC.x() + c * qx + s * qy, kC.y() - s * qx + c * qy);             // 20261007 ZJH 物体坐标
    };
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            const QPointF p0 = fnObj(x, y);                                             // 20261007 ZJH 像素中心的物体点
            double dV = 0.0;                                                            // 20261007 ZJH 像素值
            if (!nearBoundary(vec, p0.x(), p0.y(), 0.75)) {
                dV = valueAt(vec, dBg, p0.x(), p0.y());                                 // 20261007 ZJH 远离边界：一点
            } else {
                double dSum = 0.0;                                                      // 20261007 ZJH 子样本和
                for (int sy = 0; sy < kSub; ++sy) {
                    for (int sx = 0; sx < kSub; ++sx) {
                        const QPointF p = fnObj(x + (sx + 0.5) / kSub - 0.5, y + (sy + 0.5) / kSub - 0.5);   // 20261007 ZJH 子样本
                        dSum += valueAt(vec, dBg, p.x(), p.y());                        // 20261007 ZJH 累加
                    }
                }
                dV = dSum / (kSub * kSub);                                              // 20261007 ZJH 面积平均
            }
            buf[static_cast<size_t>(y) * kW + static_cast<size_t>(x)] = static_cast<unsigned char>(std::clamp(std::lround(dV), 0L, 255L));
        }
    }
    HalconCpp::HImage img;                                                              // 20261007 ZJH 图
    img.GenImage1("byte", kW, kH, buf.data());                                          // 20261007 ZJH 拷贝缓冲
    return img.GaussFilter(3);                                                          // 20261007 ZJH 轻微平滑
}

// 20261007 ZJH 同一个刚体变换下物体点的期望位置
QPointF moved(double dThetaDeg, double dDx, double dDy, QPointF p) {
    return bv::followPoint(QPointF(kC.x() + dDx, kC.y() + dDy), dThetaDeg, kC, p);     // 20261007 ZJH C + R(θ)(p − C) + t
}

// 20261007 ZJH 矩形产品场景：背景 40；产品 (200,150)-(440,330) 亮 200；内部纹理块离四边 22 px（卡尺伸进来最多 15+1 px，看不到它；纹理大粗定位角才准）
std::vector<Shape> rectScene(double dShiftX = 0.0, quint32 nSeed = 11) {
    return {Shape{0, 200 + dShiftX, 150, 440 + dShiftX, 330, 200, 0, 0},
            Shape{2, 222 + dShiftX, 172, 418 + dShiftX, 308, 150, nSeed, 90}};
}
// 20261007 ZJH 角圆场景：产品 (200,140)-(440,340)、纹理块 (230,175)-(300,230)、暗孔 (360,270) r45
std::vector<Shape> circleScene() {
    return {Shape{0, 200, 140, 440, 340, 200, 0, 0}, Shape{2, 230, 175, 300, 230, 150, 31, 60}, Shape{1, 360, 270, 45, 0, 40, 0, 0}};
}

// 20261007 ZJH 矩形场景的四条线（BV 105 约定 L0 上、L1 左、L2 下、L3 右；搜索方向 = 线方向转 +90° = 由外向内，暗→亮）
const QLineF kRectLines[4] = {QLineF(220, 150, 420, 150), QLineF(200, 310, 200, 170), QLineF(420, 330, 220, 330), QLineF(440, 170, 440, 310)};

// 20261007 ZJH 一条找线（局外点 0、对比度 20、搜索长 30、投影长 5、暗→亮）
bv::BvLineTool lineOf(const QLineF& l) {
    bv::BvLineTool t;                                                                   // 20261007 ZJH 新建缺省起
    t.dStartX = l.x1(); t.dStartY = l.y1(); t.dEndX = l.x2(); t.dEndY = l.y2();        // 20261007 ZJH 起止
    t.dSearchLen = 30.0; t.dProjectLen = 5.0;                                           // 20261007 ZJH 卡尺
    t.dContrast = 20.0; t.nOutPointNum = 0;                                             // 20261007 ZJH 对比度、局外点
    t.polarity = bv::BvEdgePolarity::DarkToLight;                                       // 20261007 ZJH 由外向内暗→亮
    return t;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 孔的找圆（向心、亮→暗）
bv::BvCircleTool holeCircle() {
    bv::BvCircleTool c;                                                                 // 20261007 ZJH 新建缺省起
    c.dCenterX = 360.0; c.dCenterY = 270.0; c.dRadius = 45.0;                           // 20261007 ZJH 几何
    c.nCaliperNum = 24; c.dSearchLen = 24.0; c.dProjectLen = 8.0;                       // 20261007 ZJH 卡尺
    c.dContrast = 20.0; c.nOutPointNum = 0;                                             // 20261007 ZJH 对比度、局外点
    c.polarity = bv::BvEdgePolarity::LightToDark;                                       // 20261007 ZJH 向心：外亮内暗
    return c;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 写一张图到 PNG
QString writePng(const HalconCpp::HImage& img, const QString& strDir, const char* szName) {
    const QString strPath = strDir + QLatin1Char('/') + QLatin1String(szName);         // 20261007 ZJH 路径
    img.WriteImage("png", 0, strPath.toUtf8().constData());                            // 20261007 ZJH 写盘
    return strPath;                                                                     // 20261007 ZJH 交回
}

// 20261007 ZJH 一套模板参数：区域粗定位（训练框 = 产品外扩 4 像素、参考点 (320,240)、训练角 ±10）+ 工具类型 + 精定位 JSON
ParamSet fineParams(const QString& strRef, int nToolType, const bv::BvFineConfig& f, double dTop = 146.0, double dBottom = 334.0) {
    ParamSet ps;                                                                        // 20261007 ZJH 参数
    ps.set("mode", QStringLiteral("region"));                                           // 20261007 ZJH 区域
    ps.set("refImage", strRef);                                                         // 20261007 ZJH 训练图
    ps.set("modelRoi", QVariantMap{{"r1", dTop}, {"c1", 196.0}, {"r2", dBottom}, {"c2", 444.0}});   // 20261007 ZJH 训练框
    ps.set("geoRoi", QVariantMap{{"row", (dTop + dBottom) * 0.5}, {"col", 320.0}, {"phi", 0.0}, {"len1", 124.0}, {"len2", (dBottom - dTop) * 0.5}});   // 20261007 ZJH 几何框（同范围）
    ps.set("modelPointMode", QStringLiteral("custom"));                                 // 20261007 ZJH 指定参考点
    ps.set("modelPointX", 320.0); ps.set("modelPointY", 240.0);                         // 20261007 ZJH 参考点
    ps.set("trainAngleLow", -10.0); ps.set("trainAngleHigh", 10.0);                     // 20261007 ZJH 训练角
    ps.set("acceptScore", 0.5);                                                         // 20261007 ZJH 相似度
    ps.set("toolType", QString::number(nToolType));                                     // 20261007 ZJH 工具类型
    ps.set("fine", bv::fineToText(f, nToolType));                                       // 20261007 ZJH 精定位
    return ps;                                                                          // 20261007 ZJH 交回
}

// 20261007 ZJH 一次运行的上下文（同 TestBvRoughLocate）
struct Rig {
    ResultTable table;                                                                  // 20261007 ZJH 结果表
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();                          // 20261007 ZJH 帧
    std::atomic_bool bStop{false};                                                      // 20261007 ZJH 急停旗
    RunContext rc;                                                                      // 20261007 ZJH 运行上下文
    ToolContext ctx;                                                                    // 20261007 ZJH 节点上下文
    QString strNode;                                                                    // 20261007 ZJH 节点名
    Rig(const HalconCpp::HImage& img, const char* szNode) : ctx(rc), strNode(QString::fromUtf8(szNode)) {
        pFrame->hoImage = img;                                                          // 20261007 ZJH 帧图
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);         // 20261007 ZJH 输入图键
        rc.frame = pFrame; rc.pTable = &table; rc.pStop = &bStop;                       // 20261007 ZJH 接线
        ctx.strNode = strNode;                                                          // 20261007 ZJH 节点名
    }
    void setImage(const HalconCpp::HImage& img) { table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img); }   // 20261007 ZJH 换图
    QVariantList lst(const char* szField) const { return table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField)); }   // 20261007 ZJH 取字段
    double d(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? std::nan("") : l[0].toDouble(); }   // 20261007 ZJH 浮点
    int n(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? -999 : l[0].toInt(); }   // 20261007 ZJH 整数
    bool b(const char* szField) const { const QVariantList l = lst(szField); return !l.isEmpty() && l[0].toBool(); }   // 20261007 ZJH 布尔
    QString s(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? QString() : l[0].toString(); }   // 20261007 ZJH 文本
    QPointF pt(const char* szX, const char* szY) const { return QPointF(d(szX), d(szY)); }   // 20261007 ZJH 一个点
};

// 20261007 ZJH 两点距离
double distOf(const QPointF& a, const QPointF& b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// 20261007 ZJH 两个角之差按周期折到 [−周期/2, 周期/2] 取绝对值（0° 附近的 359.9999 与 0 算同一个角）
double angDiff(double a, double b, double dPeriod = 360.0) {
    double d = std::fmod(a - b, dPeriod);              // 20261007 ZJH 先取余
    if (d < -dPeriod * 0.5) d += dPeriod;               // 20261007 ZJH 折到上半
    if (d > dPeriod * 0.5) d -= dPeriod;                // 20261007 ZJH 折到下半
    return std::abs(d);                                 // 20261007 ZJH 绝对差
}

// 20261007 ZJH 由首末参与点（S / E 及其中点）推出的点：分两个分量验——首末参与点是「卡尺中心沿搜索方向找到的边点」，
// 卡尺中心由粗定位位姿推出，所以垂直于线的分量反映精定位、沿线分量就是粗定位在该处的误差（BV 同义）。两个都按 QU-11 的 0.1 px，
// 失败时一眼看出是哪一段的问题（线方向取期望位姿下的方向）
void checkRawPoint(const QPointF& ptGot, const QPointF& ptExp, const QPointF& vLineDir, const char* szWhat) {
    const double dLen = std::hypot(vLineDir.x(), vLineDir.y());                         // 20261007 ZJH 方向长度
    const QPointF u(vLineDir.x() / dLen, vLineDir.y() / dLen);                          // 20261007 ZJH 单位方向
    const QPointF e = ptGot - ptExp;                                                    // 20261007 ZJH 误差
    const double dAlong = std::abs(e.x() * u.x() + e.y() * u.y());                      // 20261007 ZJH 沿线分量
    const double dAcross = std::abs(e.x() * u.y() - e.y() * u.x());                     // 20261007 ZJH 垂直分量
    const std::string strWhat = szWhat;                                                 // 20261007 ZJH CAPTURE 要 std::string
    CAPTURE(strWhat);
    CHECK(dAcross <= kPosTol);                                                          // 20261007 ZJH 精定位精度
    CHECK(dAlong <= kPosTol);                                                           // 20261007 ZJH 粗定位精度
}

// 20261007 ZJH 一个测试位姿（θ 度，平移 x / y）
struct Pose { double dTheta, dDx, dDy; };
const Pose kPoses[] = {{0.0, 0.0, 0.0}, {3.5, 12.3, -7.6}, {-6.2, -9.1, 5.4}};

// 20261007 ZJH 夹具目录 tests_data/bv_import/tools（从可执行文件目录往上找）
QString toolsFixtureRoot() {
    QDir dir(QCoreApplication::applicationDirPath());                                   // 20261007 ZJH 起点
    for (int i = 0; i < 8; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/bv_import/tools"));   // 20261007 ZJH 候选
        if (QFileInfo::exists(strTry + QStringLiteral("/103/Model.xml"))) return strTry;   // 20261007 ZJH 找到
        if (!dir.cdUp()) break;                                                         // 20261007 ZJH 到顶
    }
    return QString();                                                                   // 20261007 ZJH 没有
}
// 20261007 ZJH 读夹具文件
QByteArray fixtureXml(int nToolType) {
    QFile f(toolsFixtureRoot() + QStringLiteral("/%1/Model.xml").arg(nToolType));      // 20261007 ZJH 文件
    REQUIRE_MESSAGE(f.open(QIODevice::ReadOnly), s8(f.fileName()));                     // 20261007 ZJH 读得开
    return f.readAll();                                                                 // 20261007 ZJH 内容
}

}   // namespace

// ============================================================================
// 20261007 ZJH 卡尺内核（纯函数）
// ============================================================================

TEST_CASE("S-TL-16 S-TL-15 卡尺内核：辅助点 = 首末参与点中点（[F,T,T,F,T] -> 2.5）、无参与点判失败（QZ-06）、双边缘第二极性取反、"
          "角度规范化端点、台阶边亚像素、剔局外点、圆拟合精确、平行线不相交") {
    // ---- 20261007 ZJH S-TL-16 用例值：参与标志 [F,T,T,F,T]、x = 0..4 → 辅助点 x = (1+4)/2 = 2.5 ----
    std::vector<bv::BvFitPoint> vec;                                                    // 20261007 ZJH 拟合点
    const bool kUsed[5] = {false, true, true, false, true};                             // 20261007 ZJH 参与标志
    for (int i = 0; i < 5; ++i) vec.push_back(bv::BvFitPoint{bv::BvPt{static_cast<double>(i), 10.0}, i, kUsed[i]});
    bv::BvPt m, s, e;                                                                   // 20261007 ZJH 中点、首、末
    REQUIRE(bv::usedMidpoint(vec, &m, &s, &e));
    CHECK(m.dX == doctest::Approx(2.5));
    CHECK(s.dX == doctest::Approx(1.0));                                                // 20261007 ZJH S = 首个参与点（原始点，不是投影）
    CHECK(e.dX == doctest::Approx(4.0));                                                // 20261007 ZJH E = 末个参与点
    for (bv::BvFitPoint& p : vec) p.bUsed = false;                                      // 20261007 ZJH 一个参与点都没有
    CHECK_FALSE(bv::usedMidpoint(vec, &m, &s, &e));                                     // 20261007 ZJH QZ-06：失败（BV 返回 (0,0) 成功）
    CHECK_FALSE(bv::usedMidpoint({}, &m, &s, &e));                                      // 20261007 ZJH 点列空：失败（同 BV）
    // ---- 20261007 ZJH S-TL-15 双边缘第二极性取反，不关心保持 ----
    CHECK(bv::secondPolarityOf(bv::BvEdgePolarity::DarkToLight) == bv::BvEdgePolarity::LightToDark);
    CHECK(bv::secondPolarityOf(bv::BvEdgePolarity::LightToDark) == bv::BvEdgePolarity::DarkToLight);
    CHECK(bv::secondPolarityOf(bv::BvEdgePolarity::DontCare) == bv::BvEdgePolarity::DontCare);
    // ---- 20261007 ZJH 09 §9.15 第 1 条的端点 ----
    CHECK(bv::signedNormDeg(180.0) == doctest::Approx(-180.0));
    CHECK(bv::signedNormDeg(-180.0) == doctest::Approx(-180.0));
    CHECK(bv::signedNormDeg(540.0) == doctest::Approx(-180.0));
    CHECK(bv::signedNormMod180Deg(90.0) == doctest::Approx(-90.0));
    CHECK(bv::signedNormMod180Deg(-90.0) == doctest::Approx(-90.0));
    CHECK(bv::signedNormMod180Deg(135.0) == doctest::Approx(-45.0));
    CHECK(bv::normMod180Deg(180.0) == doctest::Approx(0.0));
    CHECK(bv::normDeg(360.0) == doctest::Approx(0.0));
    CHECK(bv::normDeg(-45.0) == doctest::Approx(315.0));
    // ---- 20261007 ZJH 平滑台阶边：x = 50.3 处竖直边（左暗右亮，高斯 CDF σ=1.5），卡尺向右搜、暗→亮 → 50.3 ----
    std::vector<unsigned char> img(100 * 40);                                           // 20261007 ZJH 100×40
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 100; ++x) {
            const double dCdf = 0.5 * (1.0 + std::erf((x - 50.3) / (1.5 * std::sqrt(2.0))));   // 20261007 ZJH 亮的比例
            img[static_cast<size_t>(y) * 100 + static_cast<size_t>(x)] = static_cast<unsigned char>(std::lround(40 + 160 * dCdf));
        }
    }
    bv::BvGrayView view;                                                                // 20261007 ZJH 视图
    view.pU8 = img.data(); view.nWidth = 100; view.nHeight = 40;
    bv::BvCaliperRect cal;                                                              // 20261007 ZJH 一个卡尺
    cal.ptCenter = bv::BvPt{45.0, 20.0}; cal.vSearch = bv::BvPt{1.0, 0.0}; cal.dSearchLen = 30.0; cal.dProjectLen = 5.0;
    bv::BvEdgeParams ep;                                                                // 20261007 ZJH 取边
    ep.polarity = bv::BvEdgePolarity::DarkToLight;
    bv::BvPt pt;                                                                        // 20261007 ZJH 边点
    REQUIRE(bv::caliperPick(view, cal, ep, &pt));
    CHECK(std::abs(pt.dX - 50.3) <= 0.05);                                              // 20261007 ZJH 亚像素
    ep.polarity = bv::BvEdgePolarity::LightToDark;                                      // 20261007 ZJH 极性反了：找不到
    CHECK_FALSE(bv::caliperPick(view, cal, ep, &pt));
    ep.polarity = bv::BvEdgePolarity::DontCare;                                         // 20261007 ZJH 不关心：找得到
    CHECK(bv::caliperPick(view, cal, ep, &pt));
    // ---- 20261007 ZJH 双边缘：亮条 [40.0, 60.0)，第一极性暗→亮、第二自动取反 → 中点 50（BV 缺省拟合中心线）----
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 100; ++x) img[static_cast<size_t>(y) * 100 + static_cast<size_t>(x)] = (x >= 40 && x < 60) ? 200 : 40;
    }
    cal.ptCenter = bv::BvPt{50.0, 20.0}; cal.dSearchLen = 60.0;                         // 20261007 ZJH 盖住整条
    ep.polarity = bv::BvEdgePolarity::DarkToLight; ep.bDualEdge = true;
    REQUIRE(bv::caliperPick(view, cal, ep, &pt));
    CHECK(std::abs(pt.dX - 49.5) <= 0.05);                                              // 20261007 ZJH 两边在 39.5 / 59.5（像素中心口径）→ 中点 49.5
    // ---- 20261007 ZJH 剔局外点：直线 y = 0.5x + 3 上 10 个点 + 1 个离群点，剔 1 个 → 离群点不参与、拟合精确 ----
    std::vector<bv::BvFitPoint> pts;                                                    // 20261007 ZJH 点
    for (int i = 0; i < 10; ++i) pts.push_back(bv::BvFitPoint{bv::BvPt{10.0 * i, 5.0 * i + 3.0}, i, true});
    pts.insert(pts.begin() + 5, bv::BvFitPoint{bv::BvPt{47.0, 40.0}, 99, true});        // 20261007 ZJH 离群
    bv::BvPt c, u;                                                                      // 20261007 ZJH 重心、方向
    REQUIRE(bv::fitLineTls(pts, &c, &u));
    CHECK(std::abs(u.dY / u.dX - 0.5) > 0.01);                                          // 20261007 ZJH 带着离群点：斜率偏了
    // 20261007 ZJH 剔掉残差最大的那一个再拟合（同 findLine 的剔点步骤）
    int nWorst = 0; double dWorst = -1.0;
    for (int i = 0; i < static_cast<int>(pts.size()); ++i) {
        const double dD = std::abs(bv::distToLine(pts[static_cast<size_t>(i)].pt, c, u));
        if (dD > dWorst) { dWorst = dD; nWorst = i; }
    }
    CHECK(pts[static_cast<size_t>(nWorst)].nCaliper == 99);                             // 20261007 ZJH 剔的是离群点
    pts[static_cast<size_t>(nWorst)].bUsed = false;
    REQUIRE(bv::fitLineTls(pts, &c, &u));
    CHECK(u.dY / u.dX == doctest::Approx(0.5).epsilon(1e-9));                           // 20261007 ZJH 斜率精确
    // ---- 20261007 ZJH 圆拟合：圆心 (12.5, −7.25)、半径 33 上 9 个点 → 精确 ----
    std::vector<bv::BvFitPoint> cps;                                                    // 20261007 ZJH 圆上点
    for (int i = 0; i < 9; ++i) cps.push_back(bv::BvFitPoint{bv::BvPt{12.5 + 33.0 * std::cos(0.6 * i), -7.25 + 33.0 * std::sin(0.6 * i)}, i, true});
    bv::BvPt cc; double dR = 0.0;                                                       // 20261007 ZJH 结果
    REQUIRE(bv::fitCircleLs(cps, &cc, &dR));
    CHECK(cc.dX == doctest::Approx(12.5).epsilon(1e-9));
    CHECK(cc.dY == doctest::Approx(-7.25).epsilon(1e-9));
    CHECK(dR == doctest::Approx(33.0).epsilon(1e-9));
    // ---- 20261007 ZJH 平行线不相交（−35 的来源）----
    CHECK_FALSE(bv::intersectLines(bv::BvPt{0, 0}, bv::BvPt{1, 0}, bv::BvPt{0, 5}, bv::BvPt{-3, 0}, &pt));
    REQUIRE(bv::intersectLines(bv::BvPt{0, 0}, bv::BvPt{1, 0}, bv::BvPt{7, 5}, bv::BvPt{0, -2}, &pt));
    CHECK(pt.dX == doctest::Approx(7.0));
    CHECK(pt.dY == doctest::Approx(0.0));
    // ---- 20261007 ZJH 卡尺沿线等分：端点卡尺落在线段两端（近似，09 §9.16 第 6 条）----
    bv::BvLineSpec ls;                                                                  // 20261007 ZJH 一条线
    ls.ptStart = bv::BvPt{0, 0}; ls.ptEnd = bv::BvPt{0, -190}; ls.nCaliperNum = 20;
    const std::vector<bv::BvCaliperRect> vecCal = bv::lineCalipers(ls);
    REQUIRE(vecCal.size() == 20);
    CHECK(vecCal.front().ptCenter.dY == doctest::Approx(0.0));
    CHECK(vecCal.back().ptCenter.dY == doctest::Approx(-190.0));
    CHECK(vecCal.front().vSearch.dX == doctest::Approx(1.0));                           // 20261007 ZJH 线朝上、搜索方向转 +90°（屏幕顺时针）= 朝右
}

// ============================================================================
// 20261007 ZJH 各工具的运行态（合成图）
// ============================================================================

TEST_CASE("S-TL-17 06-D1 102 线定位：主点 = 首末参与点中点 <=0.1 px（垂直线 / 沿线分开验）、线角；角度类型 0/1/2 的值域与 Aux0/Aux1 交换（水平取 x 小、竖直取上方）；"
          "无粗定位分数 1.0；auxMask = aux0|aux1") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));      // 20261007 ZJH 建节点
    REQUIRE(pTool);
    const QString strDir = tempDir("t102");                                             // 20261007 ZJH 临时目录
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(rectScene(), 40.0, 0.0, 0.0, 0.0);             // 20261007 ZJH 训练图
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "线");                                                                 // 20261007 ZJH 运行上下文
    QString strErr;
    // ---- 20261007 ZJH 上边（水平，起点在左）× 三种角度类型 ----
    for (int nType = 0; nType <= 2; ++nType) {
        bv::BvFineConfig f = bv::defaultFine(102);                                      // 20261007 ZJH 102 缺省
        f.vecLines[0] = lineOf(kRectLines[0]);                                          // 20261007 ZJH 上边
        f.nLineAngleType = nType;                                                       // 20261007 ZJH 角度类型
        REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 102, f), &strErr), s8(strErr));
        for (const Pose& p : kPoses) {
            // 20261007 ZJH 垂直线类型配水平线、θ = 0 正在值域边界上（0 / 180 两可，Aux 顺序随噪声翻），不验
            if (nType == 2 && p.dTheta == 0.0) continue;
            CAPTURE(nType); CAPTURE(p.dTheta); CAPTURE(p.dDx); CAPTURE(p.dDy);
            rig.setImage(render(rectScene(), 40.0, p.dTheta, p.dDx, p.dDy));            // 20261007 ZJH 搜索图
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            REQUIRE(rig.b("found"));
            const QPointF vDir = moved(p.dTheta, 0, 0, QPointF(420, 150)) - moved(p.dTheta, 0, 0, QPointF(220, 150));   // 20261007 ZJH 线方向
            checkRawPoint(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 150)), vDir, "main");   // 20261007 ZJH 主点 = 首末参与点中点
            const double dExpAng = nType == 0 ? bv::normDeg(p.dTheta) : (nType == 1 ? bv::signedNormMod180Deg(p.dTheta) : bv::normMod180Deg(p.dTheta));
            const double dRange = nType == 0 ? 360.0 : 180.0;                           // 20261007 ZJH 值域长度
            CHECK(angDiff(rig.d("angle"), dExpAng, dRange) <= kAngTol);                 // 20261007 ZJH 角度按类型规范化（差值按值域折）
            CHECK(rig.d("angle") >= (nType == 1 ? -90.0 : 0.0));                        // 20261007 ZJH 值域下界
            CHECK(rig.d("angle") < (nType == 1 ? 90.0 : dRange));                       // 20261007 ZJH 值域上界（开区间）
            // 20261007 ZJH Aux0 / Aux1：0 = S/E；1 = 方向角 SignedNorm ∈[−90,90) 时 S/E；2 = Norm ∈[0,180) 时 S/E，否则互换
            const bool bSFirst = nType == 0 || (nType == 1 && bv::signedNormDeg(p.dTheta) >= -90.0 && bv::signedNormDeg(p.dTheta) < 90.0)
                               || (nType == 2 && bv::normDeg(p.dTheta) < 180.0);
            const QPointF ptS = moved(p.dTheta, p.dDx, p.dDy, QPointF(220, 150));       // 20261007 ZJH 首点
            const QPointF ptE = moved(p.dTheta, p.dDx, p.dDy, QPointF(420, 150));       // 20261007 ZJH 末点
            checkRawPoint(rig.pt("aux0x", "aux0y"), bSFirst ? ptS : ptE, vDir, "aux0");
            checkRawPoint(rig.pt("aux1x", "aux1y"), bSFirst ? ptE : ptS, vDir, "aux1");
            CHECK(rig.n("auxMask") == 0x3);
            CHECK(rig.n("toolType") == 102);
            CHECK(rig.d("score") > 0.9);                                                // 20261007 ZJH 粗定位分数
            CHECK(rig.d("aux2x") == 0.0);                                               // 20261007 ZJH 没写的辅助点为 0（同 BV）
            CHECK(rig.n("err") == 0);
        }
    }
    // ---- 20261007 ZJH 左边（竖直，起点在下）+ 垂直线类型：角 = NormMod180(−90+θ)=90+θ；方向朝上 → Aux0 = 末点（图像上方一端）----
    bv::BvFineConfig f = bv::defaultFine(102);
    f.vecLines[0] = lineOf(kRectLines[1]);
    f.nLineAngleType = 2;
    REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 102, f), &strErr), s8(strErr));
    for (const Pose& p : kPoses) {
        CAPTURE(p.dTheta);
        rig.setImage(render(rectScene(), 40.0, p.dTheta, p.dDx, p.dDy));
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        CHECK(std::abs(rig.d("angle") - (90.0 + p.dTheta)) <= kAngTol);
        const QPointF vDir = moved(p.dTheta, 0, 0, QPointF(200, 170)) - moved(p.dTheta, 0, 0, QPointF(200, 310));   // 20261007 ZJH 线方向（朝上）
        checkRawPoint(rig.pt("aux0x", "aux0y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 170)), vDir, "aux0 上方一端");
        checkRawPoint(rig.pt("aux1x", "aux1y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 310)), vDir, "aux1");
        checkRawPoint(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 240)), vDir, "main");
    }
    // ---- 20261007 ZJH 无粗定位（方式 fixed）：卡尺在训练位置，分数 1.0，角 = 线角 ----
    ParamSet ps = fineParams(strRef, 102, f);
    ps.set("mode", QStringLiteral("fixed"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    rig.setImage(ref);
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.d("score") == 1.0);
    CHECK(std::abs(rig.d("angle") - 90.0) <= kAngTol);
    CHECK(distOf(rig.pt("x", "y"), QPointF(200, 240)) <= kPosTol);
}

TEST_CASE("S-TL-17 06-D2 103 角定位：主点 = 两线交点 <=0.1 px、Aux0/Aux1 = 两线首末参与点中点、返回角 0/1/2；夹角判定（范围内过、范围 0 必失败 -38）、"
          "修正线 0 / 线 1 绕辅助点转；灰度检测 NG 不找线（-24）；预处理最大 / 最小值滤波把角点推 h 像素") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("t103");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(rectScene(), 40.0, 0.0, 0.0, 0.0);
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "角");
    QString strErr;
    bv::BvFineConfig f = bv::defaultFine(103);                                          // 20261007 ZJH 103 缺省
    f.vecLines[0] = lineOf(kRectLines[0]);                                              // 20261007 ZJH 线 0 = 上边
    f.vecLines[1] = lineOf(kRectLines[1]);                                              // 20261007 ZJH 线 1 = 左边
    // ---- 20261007 ZJH 返回角 0 / 1 / 2 ----
    for (int nSrc = 0; nSrc <= 2; ++nSrc) {
        f.corner.nSearchAngle = nSrc;                                                   // 20261007 ZJH 来源
        REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 103, f), &strErr), s8(strErr));
        for (const Pose& p : kPoses) {
            CAPTURE(nSrc); CAPTURE(p.dTheta);
            rig.setImage(render(rectScene(), 40.0, p.dTheta, p.dDx, p.dDy));
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 150))) <= kPosTol);      // 20261007 ZJH 角点
            checkRawPoint(rig.pt("aux0x", "aux0y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 150)), moved(p.dTheta, 0, 0, QPointF(1, 0)) - moved(p.dTheta, 0, 0, QPointF(0, 0)), "aux0 线 0 中点");
            checkRawPoint(rig.pt("aux1x", "aux1y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 240)), moved(p.dTheta, 0, 0, QPointF(0, 1)) - moved(p.dTheta, 0, 0, QPointF(0, 0)), "aux1 线 1 中点");
            const double dExp = nSrc == 0 ? p.dTheta : (nSrc == 1 ? bv::signedNormMod180Deg(p.dTheta) : bv::normMod180Deg(p.dTheta - 90.0));
            CHECK(std::abs(rig.d("angle") - dExp) <= kAngTol);                          // 20261007 ZJH 粗定位角 / 线 0 / 线 1
            CHECK(rig.n("auxMask") == 0x3);
        }
    }
    f.corner.nSearchAngle = 0;
    // ---- 20261007 ZJH 夹角判定：真值 90、范围 1 → 过；范围 0 → 必失败 −38（等号也失败）；真值 80、范围 5 → 失败 ----
    f.corner.bAngleCheck = true; f.corner.nAngleMode = 0; f.corner.dAngleReal = 90.0; f.corner.dAngleRange = 1.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    rig.setImage(render(rectScene(), 40.0, 3.5, 12.3, -7.6));
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    f.corner.dAngleRange = 0.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);                                       // 20261007 ZJH 业务失败：状态 Ok
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -38);
    CHECK(rig.s("errText") == QStringLiteral("Err:-38两条线夹角超限"));
    f.corner.dAngleReal = 80.0; f.corner.dAngleRange = 5.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    pTool->run(rig.ctx);
    CHECK(rig.n("err") == -38);
    // ---- 20261007 ZJH 修正线 0（模式 1）：In = −90°、真值 88 → δ = In + 88 = −2°，线 0 绕 A0 (320,150) 转 −2° → 角点 (200, 150 + 120·tan2°) ----
    rig.setImage(ref);                                                                  // 20261007 ZJH 不动的图（期望值好算）
    f.corner.nAngleMode = 1; f.corner.dAngleReal = 88.0; f.corner.dAngleRange = 0.0; f.corner.nSearchAngle = 1;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    REQUIRE(rig.b("found"));                                                            // 20261007 ZJH 修正模式恒成功
    CHECK(std::abs(rig.d("x") - 200.0) <= kPosTol);
    CHECK(std::abs(rig.d("y") - (150.0 + 120.0 * std::sin(2.0 * kPi / 180.0) / std::cos(2.0 * kPi / 180.0))) <= kPosTol);
    CHECK(std::abs(rig.d("angle") - (-2.0)) <= kAngTol);                                // 20261007 ZJH 返回角 1 用修正后的线 0
    CHECK(distOf(rig.pt("aux0x", "aux0y"), QPointF(320, 150)) <= kPosTol);              // 20261007 ZJH 辅助点仍是修正前的
    // ---- 20261007 ZJH 修正线 1（模式 2）：δ = −88 − (−90) = +2°，线 1 绕 A1 (200,240) 转 +2° → 角点 (200 + 90·tan2°, 150) ----
    f.corner.nAngleMode = 2; f.corner.nSearchAngle = 0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(std::abs(rig.d("x") - (200.0 + 90.0 * std::tan(2.0 * kPi / 180.0))) <= kPosTol);
    CHECK(std::abs(rig.d("y") - 150.0) <= kPosTol);
    f.corner = bv::BvCornerOpt();                                                       // 20261007 ZJH 夹角关掉
    // ---- 20261007 ZJH 灰度检测：框在纹理块里（均值约 150）——下限 100 过；下限 180 → −24 且不找线（叠加只有灰度框，没有拟合点）----
    f.gray.bEnable = true;
    f.gray.rect = bv::BvAffineRect{320.0, 240.0, 100.0, 60.0, 0.0, 0.0};
    f.gray.bMeanRange = true; f.gray.dMinMean = 100.0; f.gray.dMaxMean = 255.0; f.gray.bStdRange = false;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    rig.setImage(render(rectScene(), 40.0, 3.5, 12.3, -7.6));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    f.gray.dMinMean = 180.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -24);
    CHECK(rig.s("errText") == QStringLiteral("Err:-24亮度范围超限"));
    CHECK(overlaysFromList(rig.lst("overlay")).size() == 1);                            // 20261007 ZJH 只画了灰度框：没找线（BV 灰度 NG 直接返回）
    f.gray = bv::BvGrayInspect();                                                       // 20261007 ZJH 灰度关掉
    // ---- 20261007 ZJH 预处理：最大值滤波（灰度膨胀）h=1 → 亮区外扩 1 像素 → 角点 (199,149)；最小值 → (201,151) ----
    rig.setImage(ref);
    f.filter.bEnable = true; f.filter.nMode = 0; f.filter.nHalfWidth = 1;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(distOf(rig.pt("x", "y"), QPointF(199, 149)) <= kPosTol);
    f.filter.nMode = 1;
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(distOf(rig.pt("x", "y"), QPointF(201, 151)) <= kPosTol);
    // 20261007 ZJH 预处理只改节点里的工作图：输入图本身没被改（下一次不开预处理照样是 (200,150)）
    f.filter = bv::BvPreFilter();
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(distOf(rig.pt("x", "y"), QPointF(200, 150)) <= kPosTol);
}

TEST_CASE("S-TL-17 06-D3 104 圆定位：模式 0 圆心（分数 1.0、无辅助点）/ 1 水平直径左端 + 右端 / 2 竖直直径上端 + 下端；"
          "圆心偏移（像素 / 半径倍 / 极坐标）；半径检测越界失败且码 0（Err:0 ）") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("t104");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(circleScene(), 40.0, 0.0, 0.0, 0.0);
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "圆");
    QString strErr;
    bv::BvFineConfig f = bv::defaultFine(104);                                          // 20261007 ZJH 104 缺省
    f.circle = holeCircle();                                                            // 20261007 ZJH 孔
    for (int nMode = 0; nMode <= 2; ++nMode) {
        f.circleOpt.nResult = nMode;                                                    // 20261007 ZJH 输出模式
        REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr), s8(strErr));
        for (const Pose& p : kPoses) {
            CAPTURE(nMode); CAPTURE(p.dTheta);
            rig.setImage(render(circleScene(), 40.0, p.dTheta, p.dDx, p.dDy));
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            REQUIRE(rig.b("found"));
            const QPointF ptC = moved(p.dTheta, p.dDx, p.dDy, QPointF(360, 270));      // 20261007 ZJH 圆心期望
            CHECK(std::abs(rig.d("angle") - p.dTheta) <= kAngTol);                      // 20261007 ZJH 粗定位角
            if (nMode == 0) {
                CHECK(distOf(rig.pt("x", "y"), ptC) <= kPosTol);
                CHECK(rig.d("score") == 1.0);                                           // 20261007 ZJH 模式 0 分数恒 1.0
                CHECK(rig.n("auxMask") == 0);
            } else {
                const QPointF ptD = nMode == 1 ? QPointF(45, 0) : QPointF(0, 45);       // 20261007 ZJH 直线固定为图像水平 / 竖直
                CHECK(distOf(rig.pt("x", "y"), ptC - ptD) <= kPosTol);
                CHECK(distOf(rig.pt("aux0x", "aux0y"), ptC + ptD) <= kPosTol);
                if (p.dTheta != 0.0) CHECK(rig.d("score") < 1.0);                       // 20261007 ZJH 粗定位分数（原图那次 NCC 恰为 1，不验）
                CHECK(rig.n("auxMask") == 0x1);
            }
        }
    }
    // ---- 20261007 ZJH 圆心偏移（模式 0、不动的图）----
    rig.setImage(ref);
    f.circleOpt.nResult = 0; f.circleOpt.bOffset = true;
    f.circleOpt.nCoordMode = 0; f.circleOpt.nMoveMode = 0; f.circleOpt.dLengthX = 10.0; f.circleOpt.dLengthY = -5.0;   // 20261007 ZJH 像素偏移
    REQUIRE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(distOf(rig.pt("x", "y"), QPointF(370, 265)) <= kPosTol);
    f.circleOpt.nMoveMode = 1; f.circleOpt.dRadiusX = 0.5; f.circleOpt.dRadiusY = 0.0;   // 20261007 ZJH 半径倍偏移
    REQUIRE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(distOf(rig.pt("x", "y"), QPointF(382.5, 270)) <= kPosTol);
    f.circleOpt.nCoordMode = 1; f.circleOpt.dAngle = 90.0; f.circleOpt.dRadius = 1.0;   // 20261007 ZJH 极坐标：α = 90°（屏幕顺时针 = 向下）
    REQUIRE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(distOf(rig.pt("x", "y"), QPointF(360, 315)) <= kPosTol);
    // ---- 20261007 ZJH 半径检测：[40, 50] 过；[50, 60] 失败且 BV 不置码 ----
    f.circleOpt.bOffset = false; f.circleOpt.bRadiusInspect = true; f.circleOpt.dRadiusMin = 40.0; f.circleOpt.dRadiusMax = 50.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    f.circleOpt.dRadiusMin = 50.0; f.circleOpt.dRadiusMax = 60.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 104, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == 0);
    CHECK(rig.s("errText") == QStringLiteral("Err:0 "));
    CHECK(rig.ctx.strError.contains(QStringLiteral("半径")));
}

TEST_CASE("S-TL-17 06-D5 105 矩形定位：P0=L0∩L1 … P3=L3∩L0；模式 0（P0 + Aux0=P2，区域版辅助角 = 粗定位角）/ 1（主点 = 粗定位点，Aux0..3 = 四角）/ 2 中心 / "
          "7–8 边中点 + 该边线段方向；检查模板：窗口照 BV 实参颠倒（X-70）偏离大时 -51、开关按意图则过") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("t105");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(rectScene(), 40.0, 0.0, 0.0, 0.0);
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "矩形");
    QString strErr;
    bv::BvFineConfig f = bv::defaultFine(105);                                          // 20261007 ZJH 105 缺省
    for (int i = 0; i < 4; ++i) f.vecLines[i] = lineOf(kRectLines[i]);                 // 20261007 ZJH 四条线
    const QPointF kCorners[4] = {QPointF(200, 150), QPointF(200, 330), QPointF(440, 330), QPointF(440, 150)};   // 20261007 ZJH P0 左上、P1 左下、P2 右下、P3 右上
    for (int nMode : {0, 1, 2, 7, 8}) {
        f.nCornerResult = nMode;                                                        // 20261007 ZJH 输出模式
        REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 105, f), &strErr), s8(strErr));
        for (const Pose& p : kPoses) {
            CAPTURE(nMode); CAPTURE(p.dTheta);
            rig.setImage(render(rectScene(), 40.0, p.dTheta, p.dDx, p.dDy));
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            REQUIRE(rig.b("found"));
            auto fnP = [&](int k) { return moved(p.dTheta, p.dDx, p.dDy, kCorners[k]); };   // 20261007 ZJH 第 k 角的期望
            if (nMode == 0) {
                CHECK(distOf(rig.pt("x", "y"), fnP(0)) <= kPosTol);
                CHECK(distOf(rig.pt("aux0x", "aux0y"), fnP(2)) <= kPosTol);
                CHECK(std::abs(rig.d("aux0angle") - p.dTheta) <= kAngTol);              // 20261007 ZJH 区域版写辅助角 = 粗定位角
                CHECK(rig.n("auxMask") == 0x1);
            } else if (nMode == 1) {
                CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 240))) <= kPosTol);   // 20261007 ZJH 粗定位点
                CHECK(distOf(rig.pt("aux0x", "aux0y"), fnP(0)) <= kPosTol);
                CHECK(distOf(rig.pt("aux1x", "aux1y"), fnP(1)) <= kPosTol);
                CHECK(distOf(rig.pt("aux2x", "aux2y"), fnP(2)) <= kPosTol);
                CHECK(distOf(rig.pt("aux3x", "aux3y"), fnP(3)) <= kPosTol);
                CHECK(rig.n("auxMask") == 0xF);
                CHECK(rig.d("aux0angle") == 0.0);                                       // 20261007 ZJH 辅助角全 0
            } else if (nMode == 2) {
                CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 240))) <= kPosTol);   // 20261007 ZJH 四角平均
                CHECK(rig.n("auxMask") == 0);
            } else if (nMode == 7) {
                CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 150))) <= kPosTol);   // 20261007 ZJH 上边中点
                CHECK(std::abs(rig.d("angle") - bv::signedNormDeg(p.dTheta)) <= kAngTol);   // 20261007 ZJH 线 0 方向 SignedNorm
            } else {
                CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 240))) <= kPosTol);   // 20261007 ZJH 左边中点
                CHECK(std::abs(rig.d("angle") - bv::signedNormDeg(p.dTheta - 90.0)) <= kAngTol);   // 20261007 ZJH 线 1 方向（朝上）
            }
            if (nMode != 7 && nMode != 8) CHECK(std::abs(rig.d("angle") - p.dTheta) <= kAngTol);   // 20261007 ZJH 模式 0–6：粗定位角
        }
    }
    // ---- 20261007 ZJH 检查模板：区域、训练框 = 纹理块；产品平移 (80, 0)：BV 实参颠倒的窗口中心 = c₁ − t 偏离 160 px → 找不到 −51 ----
    f.nCornerResult = 0;
    f.check.bEnable = true; f.check.mode = bv::BvRoughMode::Region; f.check.patternRect = bv::BvRect{250.0, 190.0, 140.0, 100.0};
    f.check.nCoarseScale = 3; f.check.dAcceptScore = 0.6; f.check.dModelX = 320.0; f.check.dModelY = 240.0;
    REQUIRE_MESSAGE(pTool->applyParams(fineParams(strRef, 105, f), &strErr), s8(strErr));
    rig.setImage(ref);                                                                  // 20261007 ZJH 原位：窗口就在纹理块上 → 过
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.b("found"));
    rig.setImage(render(rectScene(), 40.0, 0.0, 80.0, 0.0));                           // 20261007 ZJH 平移 80
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -51);
    CHECK(rig.s("errText") == QStringLiteral("Err:-51区域检查定位失败"));
    ParamSet ps = fineParams(strRef, 105, f);
    ps.set("fixCheckWindow", true);                                                     // 20261007 ZJH X-70 修正开关：按意图推窗口
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.b("found"));
    CHECK(distOf(rig.pt("x", "y"), QPointF(280, 150)) <= kPosTol);                     // 20261007 ZJH P0 平移后
    // ---- 20261007 ZJH 检查方式「无」开着：失败、码 0（BV 同）----
    f.check.mode = bv::BvRoughMode::Fixed;
    REQUIRE(pTool->applyParams(fineParams(strRef, 105, f), &strErr));
    rig.setImage(ref);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == 0);
}

TEST_CASE("S-TL-17 06-D4 302 角圆组合：主点 = 两线交点、Aux0/Aux1 = 两线中点、角 = 粗定位角；Aux2 = 圆心只在几何版写（X-72 兼），"
          "区域版不写、修正开关打开都写；找圆失败一律 -41（BV 区域版误报 -31，X-72 码修）") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("t302");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(circleScene(), 40.0, 0.0, 0.0, 0.0);
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "角圆");
    QString strErr;
    bv::BvFineConfig f = bv::defaultFine(302);                                          // 20261007 ZJH 302 缺省
    f.vecLines[0] = lineOf(QLineF(220, 140, 420, 140));                                 // 20261007 ZJH 上边
    f.vecLines[1] = lineOf(QLineF(200, 320, 200, 160));                                 // 20261007 ZJH 左边
    f.circle = holeCircle();                                                            // 20261007 ZJH 孔
    const Pose p{3.5, 12.3, -7.6};                                                      // 20261007 ZJH 一个位姿（几何搜索角 ±5 以内）
    rig.setImage(render(circleScene(), 40.0, p.dTheta, p.dDx, p.dDy));
    for (const char* szMode : {"region", "geometry"}) {
        for (bool bFix : {false, true}) {
            const std::string strMode = szMode;                                         // 20261007 ZJH CAPTURE 要 std::string（const char* 会打成地址）
            CAPTURE(strMode); CAPTURE(bFix);
            ParamSet ps = fineParams(strRef, 302, f, 136.0, 344.0);
            ps.set("mode", QString::fromLatin1(szMode));
            ps.set("fix302Aux2", bFix);
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            REQUIRE(rig.b("found"));
            CHECK(distOf(rig.pt("x", "y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 140))) <= kPosTol);
            checkRawPoint(rig.pt("aux0x", "aux0y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(320, 140)), moved(p.dTheta, 0, 0, QPointF(1, 0)) - moved(p.dTheta, 0, 0, QPointF(0, 0)), "aux0 线 0 中点");
            checkRawPoint(rig.pt("aux1x", "aux1y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(200, 240)), moved(p.dTheta, 0, 0, QPointF(0, 1)) - moved(p.dTheta, 0, 0, QPointF(0, 0)), "aux1 线 1 中点");
            CHECK(std::abs(rig.d("angle") - p.dTheta) <= kAngTol);
            const bool bAux2 = bFix || QLatin1String(szMode) == QLatin1String("geometry");   // 20261007 ZJH 写不写圆心
            CHECK(rig.n("auxMask") == (bAux2 ? 0x7 : 0x3));
            if (bAux2) CHECK(distOf(rig.pt("aux2x", "aux2y"), moved(p.dTheta, p.dDx, p.dDy, QPointF(360, 270))) <= kPosTol);
            else CHECK(rig.pt("aux2x", "aux2y") == QPointF(0, 0));                      // 20261007 ZJH 不写 = 0
        }
    }
    // ---- 20261007 ZJH 找圆失败（半径 80 处没有边）：−41「找圆1失败」——区域版也是 −41 ----
    f.circle.dRadius = 80.0;
    REQUIRE(pTool->applyParams(fineParams(strRef, 302, f, 136.0, 344.0), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -41);
    CHECK(rig.s("errText") == QStringLiteral("Err:-41找圆1失败"));
}

TEST_CASE("S-TL-12 06-E1 06-E2 失败语义：找线 2 失败 Err:-32找线2失败；两线平行 -35；多候选里任一候选精定位失败 -> 整次失败（个数 1 时只看最好的那个、成功）；"
          "无粗定位版未训练 -21（粗定位训练未成功）；参数：工具类型认不出拒绝、精定位 JSON 点名拒绝；101 照旧（auxMask 1、toolType 101）") {
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("tfail");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = render(rectScene(), 40.0, 0.0, 0.0, 0.0);
    const QString strRef = writePng(ref, strDir, "ref.png");
    Rig rig(ref, "角");
    QString strErr;
    bv::BvFineConfig f = bv::defaultFine(103);
    f.vecLines[0] = lineOf(kRectLines[0]);
    f.vecLines[1] = lineOf(QLineF(150, 310, 150, 170));                                 // 20261007 ZJH 线 1 挪到没有边的地方
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -32);
    CHECK(rig.s("errText") == QStringLiteral("Err:-32找线2失败"));
    CHECK(std::isnan(rig.d("x")));                                                      // 20261007 ZJH 失败时输出确定
    CHECK(rig.n("auxMask") == 0);
    // ---- 20261007 ZJH 两线平行（线 1 = 下边）：−35 ----
    f.vecLines[1] = lineOf(kRectLines[2]);
    REQUIRE(pTool->applyParams(fineParams(strRef, 103, f), &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("err") == -35);
    CHECK(rig.s("errText") == QStringLiteral("Err:-35求交点失败"));
    // ---- 20261007 ZJH 多候选：左右两件，右件左边被亮块盖住（找线 2 必失败）；个数 2 → 整次失败 −32；个数 1 → 只处理最好的左件 → 成功 ----
    f.vecLines[1] = lineOf(kRectLines[1]);
    std::vector<Shape> two = rectScene(-170.0);                                         // 20261007 ZJH 左件
    for (const Shape& s : rectScene(170.0)) two.push_back(s);                           // 20261007 ZJH 右件
    two.push_back(Shape{0, 330, 150, 372, 330, 200, 0, 0});                             // 20261007 ZJH 亮块盖住右件的左边
    rig.setImage(render(two, 40.0, 0.0, 0.0, 0.0));
    ParamSet ps = fineParams(strRef, 103, f);
    ps.set("searchNum", 2);
    ps.set("acceptScore", 0.4);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -32);
    ps.set("searchNum", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.b("found"));
    CHECK(distOf(rig.pt("x", "y"), QPointF(30, 150)) <= kPosTol);                       // 20261007 ZJH 左件的角
    // ---- 20261007 ZJH 101 照旧：两件都出（个数 2），auxMask 1、toolType 101 ----
    ps.set("searchNum", 2);
    ps.set("toolType", QStringLiteral("101"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 2);
    CHECK(rig.n("auxMask") == 0x1);
    CHECK(rig.n("toolType") == 101);
    // ---- 20261007 ZJH 无粗定位版：没有训练图 = 未训练 −21「粗定位训练未成功」；有训练图则卡尺在训练位置、分数 1.0、角 0 ----
    ParamSet psFix = fineParams(QString(), 103, f);
    psFix.set("mode", QStringLiteral("fixed"));
    REQUIRE(pTool->applyParams(psFix, &strErr));
    rig.setImage(ref);
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.n("err") == -21);
    CHECK(rig.s("errText") == QStringLiteral("Err:-21粗定位训练未成功"));
    psFix.set("refImage", strRef);
    REQUIRE(pTool->applyParams(psFix, &strErr));
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(distOf(rig.pt("x", "y"), QPointF(200, 150)) <= kPosTol);
    CHECK(rig.d("score") == 1.0);
    CHECK(rig.d("angle") == 0.0);
    // ---- 20261007 ZJH 参数校验：工具类型认不出（301 属 P3）拒绝；线数不对、卡尺数越界点名 ----
    ParamSet bad = fineParams(strRef, 103, f);
    bad.set("toolType", QStringLiteral("301"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    bad = fineParams(strRef, 103, f);
    bad.set("fine", QStringLiteral(R"({"lines":[{"caliperNum":20}]})"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("fine.lines")));
    bad.set("fine", QStringLiteral(R"({"lines":[{"caliperNum":1},{}]})"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("fine.lines[0].caliperNum")));
    bad.set("fine", QStringLiteral(R"({"lines":[{"startX":"x"},{}]})"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("startX")));
    bad.set("fine", QStringLiteral("[1,2]"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    // 20261007 ZJH 空 fine = 该工具类型的 BV 新建缺省（线 i：(200+50i, 300+50i) → (200+50i, 150+50i)）
    bv::BvRoughTemplate t;
    QVariantMap m = bv::templateToParams(t);
    m.insert(QStringLiteral("toolType"), QStringLiteral("103"));
    REQUIRE(bv::templateFromParams(m, &t, &strErr));
    REQUIRE(bv::fineOf(t).vecLines.size() == 2);
    CHECK(bv::fineOf(t).vecLines[1].dStartX == 250.0);
    CHECK(bv::fineOf(t).vecLines[1].dEndY == 200.0);
    CHECK(bv::fineOf(t).vecLines[0].polarity == bv::BvEdgePolarity::LightToDark);       // 20261007 ZJH 新建缺省亮→暗（C-05）
}

// ============================================================================
// 20261007 ZJH Model.xml 读取（手写夹具 tests_data/bv_import/tools/<类型>/Model.xml）与参数往返
// ============================================================================

TEST_CASE("S-TL-03 06-A4 Model.xml：102 / 103 / 104 / 105 / 302 夹具按名读全键（工具类型、找线 / 找圆、各工具段、逐卡尺掩模）；"
          "节点参数往返恒等；缺必需键点名；103 灰度管控缺键按关闭并提示；105 检查模板带掩模拒绝；越界拒绝；301 / 106 仍拒绝") {
    REQUIRE_MESSAGE(!toolsFixtureRoot().isEmpty(), "找不到 tests_data/bv_import/tools");
    std::unique_ptr<ITool> pTool = reg().create(QStringLiteral("BvRoughLocate"));      // 20261007 ZJH 校参数用
    REQUIRE(pTool);
    for (int nType : {102, 103, 104, 105, 302}) {
        CAPTURE(nType);
        bv::BvRoughTemplate t;                                                          // 20261007 ZJH 读出的模板
        bv::BvModelXmlInfo info;                                                        // 20261007 ZJH 附带信息
        QStringList lstNotes;                                                           // 20261007 ZJH 提示
        QString strErr;
        REQUIRE_MESSAGE(bv::parseModelXml(fixtureXml(nType), &t, &info, &lstNotes, &strErr), s8(strErr));
        CHECK(info.nToolType == nType);
        CHECK(t.nToolType == nType);
        CHECK(t.mode == bv::BvRoughMode::Region);
        CHECK(t.dModelX == 320.0);
        CHECK_FALSE(t.bSecondVisible);                                                  // 20261007 ZJH 只有 101 有第二点
        REQUIRE(t.pFine);
        const bv::BvFineConfig& f = *t.pFine;                                           // 20261007 ZJH 精定位段
        CHECK(f.vecLines.size() == bv::fineLineCount(nType));
        CHECK(std::any_of(lstNotes.cbegin(), lstNotes.cend(), [](const QString& s) { return s.contains(QStringLiteral("S-TL-14")); }));   // 20261007 ZJH 近似提示
        // 20261007 ZJH 往返：模板 → 节点参数 → 节点收下 → 再读回模板，精定位文本逐字相同
        bv::BvRoughTemplate tNoImg = t;
        tNoImg.strRefImage.clear();                                                     // 20261007 ZJH 只校参数
        ParamSet ps;
        const QVariantMap m = bv::templateToParams(tNoImg);
        for (auto it = m.cbegin(); it != m.cend(); ++it) ps.set(it.key(), it.value());
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        bv::BvRoughTemplate t2;
        REQUIRE(bv::templateFromParams(m, &t2, &strErr));
        CHECK(t2.strFine == t.strFine);
        CHECK(bv::fineToText(*t2.pFine, nType) == bv::fineToText(f, nType));
        // 20261007 ZJH 各工具的要点
        if (nType == 102) {
            CHECK(f.nLineAngleType == 2);
            CHECK(f.vecLines[0].dStartY == 310.0);
            CHECK(f.vecLines[0].dSearchRotation == doctest::Approx(kPi / 2).epsilon(1e-6));   // 20261007 ZJH %f 存的弧度
            CHECK(f.vecLines[0].polarity == bv::BvEdgePolarity::DarkToLight);
            CHECK(f.vecLines[0].nOutPointNum == 0);
        } else if (nType == 103) {
            CHECK(f.corner.bAngleCheck);
            CHECK(f.corner.dAngleReal == 90.0);
            CHECK(f.corner.dAngleRange == 2.0);
            CHECK(f.gray.bEnable);
            CHECK(f.gray.dMinMean == 100.0);
            CHECK(f.gray.rect.dXLength == 100.0);
            CHECK_FALSE(f.vecLines[1].judge.bEnable);
            CHECK(f.vecLines[1].judge.nHigh == 255);
        } else if (nType == 104) {
            CHECK(f.circle.dCenterX == 360.0);
            CHECK(f.circle.dRadius == 45.0);
            CHECK(f.circle.nCaliperNum == 24);
            CHECK_FALSE(f.circle.bOutward);
            CHECK(f.circle.polarity == bv::BvEdgePolarity::LightToDark);
            CHECK(f.circleOpt.nResult == 1);
            CHECK(f.circleOpt.bRadiusInspect);
            CHECK(f.circleOpt.dRadiusMax == 50.0);
        } else if (nType == 105) {
            CHECK(f.nCornerResult == 1);
            CHECK(f.check.bEnable);
            CHECK(f.check.mode == bv::BvRoughMode::Region);
            CHECK(f.check.nCoarseScale == 3);
            CHECK(f.check.patternRect.dX == 250.0);
            REQUIRE(f.vecLines[1].vecMask.size() == 20);                                // 20261007 ZJH 左边的逐卡尺掩模
            CHECK(f.vecLines[1].vecMask[2]);
            CHECK_FALSE(f.vecLines[1].vecMask[3]);
            CHECK(f.vecLines[0].vecMask.isEmpty());
        } else {
            CHECK(f.circle.nOutPointNum == 0);                                          // 20261007 ZJH 302 的键名是 CircleOutLineNum
            CHECK(f.vecLines[0].dStartY == 140.0);
        }
    }
    QString strErr;
    bv::BvRoughTemplate t;
    // ---- 20261007 ZJH 缺必需键：点名完整路径 ----
    QString strXml = QString::fromUtf8(fixtureXml(103));
    const QString strKey = QStringLiteral("<LineCaliperNum>20</LineCaliperNum>");      // 20261007 ZJH 线 0 的卡尺数（第一次出现）
    REQUIRE(strXml.indexOf(strKey) >= 0);
    strXml.remove(strXml.indexOf(strKey), strKey.size());                               // 20261007 ZJH 只删第一个
    CHECK_FALSE(bv::parseModelXml(strXml.toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("Config/TrainGuiParam/LineTrainGUI_0/LineCaliperNum")));
    // ---- 20261007 ZJH 103 灰度管控 5 键缺失（旧模板）：照导、按关闭、提示一次 ----
    strXml = QString::fromUtf8(fixtureXml(103));
    for (const char* sz : {"m_bEnableJudgeGrayForward", "m_nJudgeGrayForwardLow", "m_nJudgeGrayForwardHigh", "m_nRangeStartForward", "m_nRangeLengthForward"}) {
        // 20261007 ZJH 删掉这个键的全部出现
        const QString strOpen = QStringLiteral("<%1>").arg(QLatin1String(sz));         // 20261007 ZJH 开标签
        const QString strClose = QStringLiteral("</%1>").arg(QLatin1String(sz));       // 20261007 ZJH 闭标签
        for (qsizetype i = strXml.indexOf(strOpen); i >= 0; i = strXml.indexOf(strOpen)) {
            const qsizetype nEnd = strXml.indexOf(strClose, i) + strClose.size();      // 20261007 ZJH 闭标签之后
            strXml.remove(i, nEnd - i);                                                 // 20261007 ZJH 整个元素删掉
        }
    }
    QStringList lstNotes;
    REQUIRE_MESSAGE(bv::parseModelXml(strXml.toUtf8(), &t, nullptr, &lstNotes, &strErr), s8(strErr));
    CHECK_FALSE(bv::fineOf(t).vecLines[0].judge.bEnable);
    CHECK(std::count_if(lstNotes.cbegin(), lstNotes.cend(), [](const QString& s) { return s.contains(QStringLiteral("灰度管控")); }) == 1);
    // ---- 20261007 ZJH 105 检查模板开着且带掩模：拒绝（D-066 同理）----
    strXml = QString::fromUtf8(fixtureXml(105)).replace(QStringLiteral("<MaskEnable1>0</MaskEnable1>"), QStringLiteral("<MaskEnable1>1</MaskEnable1>"));
    CHECK_FALSE(bv::parseModelXml(strXml.toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("MaskEnable1")));
    // ---- 20261007 ZJH 越界：极性 5 → 拒绝并点名 ----
    strXml = QString::fromUtf8(fixtureXml(102)).replace(QStringLiteral("<edgePropertyLine>0</edgePropertyLine>"), QStringLiteral("<edgePropertyLine>5</edgePropertyLine>"));
    CHECK_FALSE(bv::parseModelXml(strXml.toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("polarity")));
    // ---- 20261007 ZJH 301 / 106 仍拒绝（P3 以后）----
    for (const char* sz : {"301", "106", "401"}) {
        strXml = QString::fromUtf8(fixtureXml(103)).replace(QStringLiteral("<ToolType>103</ToolType>"), QStringLiteral("<ToolType>%1</ToolType>").arg(QLatin1String(sz)));
        CHECK_FALSE(bv::parseModelXml(strXml.toUtf8(), &t, nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QLatin1String(sz)));
    }
}

TEST_CASE("P2-4a D-058 辅助点能力（装配期口径）：101 aux0；102 / 103 aux0..1；104 模式 1/2 aux0、模式 0 无；105 模式 0 aux0、模式 1 aux0..3；"
          "302 几何版或开关 + aux2；模板 0 与已配置候补取交集；品种模板里没有这个品种 = 不知道（不拦）") {
    // 20261007 ZJH 一个模板参数对象
    auto fnTpl = [](int nType, const char* szMode, const bv::BvFineConfig& f) {
        QVariantMap m = bv::templateToParams(bv::BvRoughTemplate());                    // 20261007 ZJH 缺省
        m.insert(QStringLiteral("toolType"), QString::number(nType));                   // 20261007 ZJH 类型
        m.insert(QStringLiteral("mode"), QString::fromLatin1(szMode));                  // 20261007 ZJH 方式
        m.insert(QStringLiteral("fine"), bv::isFineToolType(nType) ? bv::fineToText(f, nType) : QString());   // 20261007 ZJH 精定位
        return m;
    };
    int nMask = -1;
    QString strDesc;
    // 20261007 ZJH 顶层（不分品种）
    auto fnCap = [&](const QVariantMap& m) {
        REQUIRE(bv::auxCapabilityOfNodeParams(m, 0, &nMask, &strDesc));
        return nMask;
    };
    CHECK(fnCap(fnTpl(101, "region", {})) == 0x1);
    CHECK(fnCap(fnTpl(102, "region", bv::defaultFine(102))) == 0x3);
    CHECK(fnCap(fnTpl(103, "geometry", bv::defaultFine(103))) == 0x3);
    bv::BvFineConfig f104 = bv::defaultFine(104);
    CHECK(fnCap(fnTpl(104, "region", f104)) == 0x0);
    f104.circleOpt.nResult = 2;
    CHECK(fnCap(fnTpl(104, "region", f104)) == 0x1);
    bv::BvFineConfig f105 = bv::defaultFine(105);
    CHECK(fnCap(fnTpl(105, "region", f105)) == 0x1);
    f105.nCornerResult = 1;
    CHECK(fnCap(fnTpl(105, "region", f105)) == 0xF);
    f105.nCornerResult = 7;
    CHECK(fnCap(fnTpl(105, "region", f105)) == 0x0);
    CHECK(fnCap(fnTpl(302, "region", bv::defaultFine(302))) == 0x3);
    CHECK(fnCap(fnTpl(302, "geometry", bv::defaultFine(302))) == 0x7);
    QVariantMap m302 = fnTpl(302, "region", bv::defaultFine(302));
    m302.insert(QStringLiteral("fix302Aux2"), true);                                    // 20261007 ZJH 节点级修正开关
    CHECK(fnCap(m302) == 0x7);
    CHECK(strDesc.contains(QStringLiteral("302")));
    // 20261007 ZJH 顶层模板 0 是 103、候补 1 是 101：交集 aux0
    QVariantMap mTop = fnTpl(103, "region", bv::defaultFine(103));
    QJsonArray arrCand;
    arrCand.append(QJsonObject::fromVariantMap(fnTpl(101, "region", {})));
    mTop.insert(QStringLiteral("candidates"), QString::fromUtf8(QJsonDocument(arrCand).toJson(QJsonDocument::Compact)));
    CHECK(fnCap(mTop) == 0x1);
    CHECK(strDesc.contains(QStringLiteral("101")));
    // 20261007 ZJH 品种模板：品种 0 = 105 模式 1，品种 1 没有
    QJsonObject oProducts;
    f105.nCornerResult = 1;                                                             // 20261007 ZJH 模式 1：四角
    oProducts.insert(QStringLiteral("0"), QJsonObject::fromVariantMap(fnTpl(105, "region", f105)));
    QVariantMap mNode = fnTpl(101, "region", {});                                       // 20261007 ZJH 顶层是 101
    mNode.insert(QStringLiteral("products"), QString::fromUtf8(QJsonDocument(oProducts).toJson(QJsonDocument::Compact)));
    REQUIRE(bv::auxCapabilityOfNodeParams(mNode, 0, &nMask, &strDesc));
    CHECK(nMask == 0xF);                                                                // 20261007 ZJH 品种 0 用它自己的 105
    CHECK_FALSE(bv::auxCapabilityOfNodeParams(mNode, 1, &nMask, &strDesc));             // 20261007 ZJH 品种 1 没有：不知道
}
