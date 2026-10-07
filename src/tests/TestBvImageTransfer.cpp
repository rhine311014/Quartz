// 20261007 ZJH 对位 P2-4b：BetterVision 位置级取图变换（旋转 / 镜像 / Bayer / 形态学预处理）的用例。
// 规格：docs/reference/bettervision/04 §3.3、10 章 S-RT-03（P2-4b 订正）、09 §9.10 J 类；差异登记表「P2-4b 取图变换」节（R-117 起）。
// 期望值一律由**独立实现**的 BV 公式算（不调被测函数）：
//   · 旋转按 BV 手写版逐像素（vsDisplayModule.cpp:477-489 / 581-594）：90° 时 dst(X, Y) = src(W−1−Y, X)，即逆时针；
//     镜像按 RGB 手写版（:621-660）在旋转后的图幅上；点的映射是同一个置换（像素中心口径）；
//   · 形态学按定义逐像素暴算：结构元偏移表（1×3 横 / 竖、「/」45°、「\」135°、十字菱形、3×3、W×H 原点 ⌊(W−1)/2⌋）、
//     图外按镜像（反射不含边：−1 → 1、W → W−2），腐蚀 = 最小、膨胀 = 最大，开 / 闭 / 顶帽 / 梯度由它们组合，中值 3×3；
//   · BV 规则：自定义核只对腐蚀 / 膨胀、其余类型退横线；中值忽略结构元；只对 8 位单通道。
// 端到端：虚拟 XYD 平台 + 渲染相机原图 + 真「BV 粗定位」节点（位置 1 旋转 90° + 水平镜像、位置 2 旋转 270°）当位置端口，
// FCLB 标定两个位置 → FTGT → FOBJ / FACO 迭代收敛（真值残差）；位置 1 的 H 行列式为负（镜像进了标定）。
// 过滤只用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestBvImageTransfer*"
#include <doctest/doctest.h>
#include "AlignCalib.h"
#include "AlignEngineSimSupport.h"   // VirtualXydPlatform / AlignEngineRig（端到端）
#include "BvImageTransfer.h"         // 被测（06检测工具/00公共）
#include "HalconEngine.h"            // 20261007 ZJH HALCON 初始化
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
namespace bv = quartz::tools::bv;

namespace {

constexpr double kPosTol = 0.1;   // 20261007 ZJH QU-11 位置容差（像素）

std::string s8(const QString& s) { return s.toStdString(); }   // 20261007 ZJH doctest 打印用

// 20261007 ZJH 独立实现的 BV 公式：原图 (x, y)（W×H）→ 旋转码 nRot（0..3，逆时针）→ 在旋转后的图幅上镜像 nMirror（0 无、1 水平、2 垂直、3 双向）。
// *pSize（可空）写变换后的图幅。不调被测的 transferPoint
QPointF bvMap(int nRot, int nMirror, int nW, int nH, QPointF p, QSize* pSize = nullptr) {
    double dX = p.x();   // 20261007 ZJH x
    double dY = p.y();   // 20261007 ZJH y
    int nW2 = nW;        // 20261007 ZJH 旋转后的宽
    int nH2 = nH;        // 20261007 ZJH 旋转后的高
    switch (nRot) {
    case 1: {   // 20261007 ZJH 90°：dst(X=i, Y=j) = src(W−1−j, i) ⇒ (x, y) → (y, W−1−x)
        const double dNx = dY, dNy = nW - 1 - dX;
        dX = dNx; dY = dNy; nW2 = nH; nH2 = nW;
        break;
    }
    case 2:     // 20261007 ZJH 180°：dst(i, j) = src(W−1−i, H−1−j)
        dX = nW - 1 - dX; dY = nH - 1 - dY;
        break;
    case 3: {   // 20261007 ZJH 270°：dst(i, j) = src(j, H−1−i) ⇒ (x, y) → (H−1−y, x)
        const double dNx = nH - 1 - dY, dNy = dX;
        dX = dNx; dY = dNy; nW2 = nH; nH2 = nW;
        break;
    }
    default: break;   // 20261007 ZJH 0°
    }
    if (nMirror == 1 || nMirror == 3) dX = nW2 - 1 - dX;   // 20261007 ZJH 水平镜像：dst(i, j) = tmp(W′−1−i, j)
    if (nMirror == 2 || nMirror == 3) dY = nH2 - 1 - dY;   // 20261007 ZJH 垂直镜像：dst(i, j) = tmp(i, H′−1−j)
    if (pSize) *pSize = QSize(nW2, nH2);
    return QPointF(dX, dY);
}

// 20261007 ZJH 评审 Minor 2 / 4：独立实现的逆映射——bvMap 是仿射的（q = A·p + b，A 的元素只有 0 / ±1、正交），
// 由 bvMap 量出 b 与 A 的两列，逆 = Aᵀ·(q − b)。不调被测的 untransferPoint
QPointF bvUnmap(int nRot, int nMirror, int nW, int nH, QPointF q) {
    const QPointF b = bvMap(nRot, nMirror, nW, nH, QPointF(0, 0));          // 20261007 ZJH 平移部分
    const QPointF ax = bvMap(nRot, nMirror, nW, nH, QPointF(1, 0)) - b;     // 20261007 ZJH A 的第一列（x 轴的像）
    const QPointF ay = bvMap(nRot, nMirror, nW, nH, QPointF(0, 1)) - b;     // 20261007 ZJH A 的第二列（y 轴的像）
    const QPointF d = q - b;                                                // 20261007 ZJH q − b
    return QPointF(ax.x() * d.x() + ax.y() * d.y(), ay.x() * d.x() + ay.y() * d.y());   // 20261007 ZJH Aᵀ·(q − b)
}

// 20261007 ZJH 一张 8 位图的像素（行主序拷出来）
std::vector<int> pixelsOf(const HalconCpp::HImage& img, int* pnW = nullptr, int* pnH = nullptr) {
    HalconCpp::HString hsType;   // 20261007 ZJH 类型
    Hlong nW = 0, nH = 0;        // 20261007 ZJH 图幅
    const unsigned char* p = static_cast<const unsigned char*>(img.GetImagePointer1(&hsType, &nW, &nH));
    if (pnW) *pnW = static_cast<int>(nW);
    if (pnH) *pnH = static_cast<int>(nH);
    return std::vector<int>(p, p + static_cast<size_t>(nW) * static_cast<size_t>(nH));
}

// 20261007 ZJH 由行主序像素造一张 8 位图
HalconCpp::HImage byteImage(int nW, int nH, const std::vector<int>& vec) {
    std::vector<unsigned char> buf(vec.size());   // 20261007 ZJH 字节缓冲
    for (size_t i = 0; i < vec.size(); ++i) buf[i] = static_cast<unsigned char>(vec[i]);
    HalconCpp::HImage img;                        // 20261007 ZJH 图
    img.GenImage1("byte", nW, nH, buf.data());    // 20261007 ZJH 拷贝缓冲
    return img;
}

// 20261007 ZJH 评审 Minor 2：独立实现的 BV 旋转镜像（逐像素按 bvMap 搬到变换后的位置，不调被测的 applyRotateMirror）
HalconCpp::HImage bvTransformImage(const HalconCpp::HImage& src, int nRot, int nMirror) {
    int nW = 0, nH = 0;                                            // 20261007 ZJH 原图图幅
    const std::vector<int> vecSrc = pixelsOf(src, &nW, &nH);       // 20261007 ZJH 原图像素
    QSize sz;                                                      // 20261007 ZJH 变换后的图幅
    bvMap(nRot, nMirror, nW, nH, QPointF(), &sz);                  // 20261007 ZJH 只要图幅
    std::vector<int> vecDst(static_cast<size_t>(sz.width()) * static_cast<size_t>(sz.height()), 0);   // 20261007 ZJH 输出
    // 20261007 ZJH 逐个原像素：放到独立公式算出的位置
    for (int y = 0; y < nH; ++y) {
        for (int x = 0; x < nW; ++x) {
            const QPointF q = bvMap(nRot, nMirror, nW, nH, QPointF(x, y));   // 20261007 ZJH 变换后的位置（整数）
            const size_t nAt = static_cast<size_t>(std::lround(q.y())) * static_cast<size_t>(sz.width()) + static_cast<size_t>(std::lround(q.x()));
            vecDst[nAt] = vecSrc[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)];   // 20261007 ZJH 搬过去
        }
    }
    return byteImage(sz.width(), sz.height(), vecDst);             // 20261007 ZJH 交回
}

// 20261007 ZJH 固定种子的线性同余发生器（结果逐次相同）
struct Lcg {
    quint32 nState;
    quint32 next() { nState = nState * 1664525u + 1013904223u; return nState; }
    int noise(int nAmp) { return static_cast<int>((next() >> 8) % static_cast<quint32>(2 * nAmp + 1)) - nAmp; }
};

// 20261007 ZJH 背景 90 上铺一块伪随机纹理（行、列、高、宽、种子），再两遍高斯平滑（同 TestBvRoughLocate 的做法）
struct Block { int nRow, nCol, nH, nW; quint32 nSeed; };
HalconCpp::HImage textureScene(int nW, int nH, const std::vector<Block>& vecBlocks) {
    std::vector<unsigned char> vec(static_cast<size_t>(nW) * static_cast<size_t>(nH), 90);   // 20261007 ZJH 背景 90
    for (const Block& b : vecBlocks) {
        Lcg g{b.nSeed};   // 20261007 ZJH 每块自己的种子
        for (int r = b.nRow; r < b.nRow + b.nH; ++r) {
            for (int c = b.nCol; c < b.nCol + b.nW; ++c) {
                vec[static_cast<size_t>(r) * static_cast<size_t>(nW) + static_cast<size_t>(c)] = static_cast<unsigned char>(std::clamp(128 + g.noise(120), 0, 255));
            }
        }
    }
    HalconCpp::HImage img;
    img.GenImage1("byte", nW, nH, vec.data());
    return img.GaussFilter(7).GaussFilter(5);
}

// 20261007 ZJH 绕 C 屏幕顺时针转 θ（BV 正向）再平移 t（像素口径：建矩阵时坐标 +0.5，于是点 p → R(θ)(p−C)+C+t 精确成立）
HalconCpp::HImage moved(const HalconCpp::HImage& src, QPointF ptC, double dThetaDeg, double dDx, double dDy) {
    HalconCpp::HHomMat2D h;
    h.VectorAngleToRigid(ptC.y() + 0.5, ptC.x() + 0.5, 0.0, ptC.y() + dDy + 0.5, ptC.x() + dDx + 0.5, -dThetaDeg * bv::kBvPi / 180.0);
    return src.AffineTransImage(h, "bicubic", "false");
}

// 20261007 ZJH 临时目录守卫
struct DirGuard {
    QString strDir;
    DirGuard() : strDir(QDir::tempPath() + QStringLiteral("/quartz_bvtransfer_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) { QDir().mkpath(strDir); }
    ~DirGuard() { QDir(strDir).removeRecursively(); }
};

// 20261007 ZJH 插件注册表（进程内只加载一次）
ToolRegistry& registry() {
    static ToolRegistry s_registry;   // 20261007 ZJH 注册表
    static bool s_bLoaded = false;    // 20261007 ZJH 装过没有
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261007 ZJH 一次节点运行的上下文
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    std::atomic_bool bStop{false};
    RunContext rc;
    ToolContext ctx;
    QString strNode;
    explicit Rig(const char* szNode) : ctx(rc), strNode(QString::fromUtf8(szNode)) {
        rc.frame = pFrame; rc.pTable = &table; rc.pStop = &bStop;
        ctx.strNode = strNode;
    }
    void setImage(const HalconCpp::HImage& img) {
        pFrame->hoImage = img;
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    }
    QVariantList lst(const char* szField) const { return table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField)); }
    double d(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? std::nan("") : l[0].toDouble(); }
    int n(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? -999 : l[0].toInt(); }
    bool b(const char* szField) const { const QVariantList l = lst(szField); return !l.isEmpty() && l[0].toBool(); }
};

// 20261007 ZJH 旋转码 → 节点参数文字；镜像码 → 节点参数文字
const char* rotationText(int nRot) { static const char* s_a[] = {"0", "90", "180", "270"}; return s_a[nRot]; }
const char* mirrorText(int nMirror) { static const char* s_a[] = {"none", "h", "v", "hv"}; return s_a[nMirror]; }

// ---------------------------------------------------------------------------
// 20261007 ZJH 形态学的暴算参考（独立实现）
// ---------------------------------------------------------------------------

// 20261007 ZJH 图外按镜像（反射不含边）：−1 → 1、n → n−2
int reflect101(int i, int n) {
    if (n == 1) return 0;   // 20261007 ZJH 单像素宽：只有自己
    while (i < 0 || i >= n) {
        if (i < 0) i = -i;              // 20261007 ZJH 左 / 上越界
        if (i >= n) i = 2 * n - 2 - i;  // 20261007 ZJH 右 / 下越界
    }
    return i;
}

// 20261007 ZJH 结构元的偏移表（dr, dc）。nStruct：0 横线、1 竖线、2 「/」、3 「\」、4 十字菱形、5 3×3、6 自定义 W×H（原点 ⌊(W−1)/2⌋、⌊(H−1)/2⌋）
std::vector<std::pair<int, int>> seOffsets(int nStruct, int nCoreW, int nCoreH) {
    switch (nStruct) {
    case 0: return {{0, -1}, {0, 0}, {0, 1}};
    case 1: return {{-1, 0}, {0, 0}, {1, 0}};
    case 2: return {{-1, 1}, {0, 0}, {1, -1}};
    case 3: return {{-1, -1}, {0, 0}, {1, 1}};
    case 4: return {{-1, 0}, {0, -1}, {0, 0}, {0, 1}, {1, 0}};
    case 5: { std::vector<std::pair<int, int>> v; for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) v.push_back({dr, dc}); return v; }
    default: break;
    }
    std::vector<std::pair<int, int>> v;   // 20261007 ZJH 自定义
    const int nOx = (nCoreW - 1) / 2, nOy = (nCoreH - 1) / 2;
    for (int r = 0; r < nCoreH; ++r) for (int c = 0; c < nCoreW; ++c) v.push_back({r - nOy, c - nOx});
    return v;
}

// 20261007 ZJH 最小 / 最大滤波（同一组偏移）
std::vector<int> minMax(const std::vector<int>& img, int nW, int nH, const std::vector<std::pair<int, int>>& se, bool bMax) {
    std::vector<int> out(img.size());
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            int v = bMax ? -1 : 256;
            for (const auto& o : se) {
                const int p = img[static_cast<size_t>(reflect101(r + o.first, nH)) * nW + static_cast<size_t>(reflect101(c + o.second, nW))];
                v = bMax ? std::max(v, p) : std::min(v, p);
            }
            out[static_cast<size_t>(r) * nW + static_cast<size_t>(c)] = v;
        }
    }
    return out;
}

// 20261007 ZJH 3×3 中值（图外镜像）
std::vector<int> median3(const std::vector<int>& img, int nW, int nH) {
    std::vector<int> out(img.size());
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            std::array<int, 9> a{};
            int k = 0;
            for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) a[static_cast<size_t>(k++)] = img[static_cast<size_t>(reflect101(r + dr, nH)) * nW + static_cast<size_t>(reflect101(c + dc, nW))];
            std::nth_element(a.begin(), a.begin() + 4, a.end());
            out[static_cast<size_t>(r) * nW + static_cast<size_t>(c)] = a[4];
        }
    }
    return out;
}

// 20261007 ZJH BV 预处理的暴算参考：nType 0..7、nStruct 0..6（BV 规则：自定义只对 0 / 1，其余退横线；中值忽略结构元）
std::vector<int> morphReference(const std::vector<int>& img, int nW, int nH, int nType, int nStruct, int nCoreW, int nCoreH) {
    if (nType == 7) return median3(img, nW, nH);                      // 20261007 ZJH 中值
    const int nEff = (nStruct == 6 && nType >= 2) ? 0 : nStruct;      // 20261007 ZJH 自定义只对腐蚀 / 膨胀
    const auto se = seOffsets(nEff, nCoreW, nCoreH);
    const std::vector<int> ero = minMax(img, nW, nH, se, false);
    const std::vector<int> dil = minMax(img, nW, nH, se, true);
    std::vector<int> out(img.size());
    switch (nType) {
    case 0: return ero;
    case 1: return dil;
    case 2: return minMax(ero, nW, nH, se, true);                     // 20261007 ZJH 开 = 腐蚀后膨胀
    case 3: return minMax(dil, nW, nH, se, false);                    // 20261007 ZJH 闭 = 膨胀后腐蚀
    case 4: { const std::vector<int> op = minMax(ero, nW, nH, se, true); for (size_t i = 0; i < out.size(); ++i) out[i] = std::max(0, img[i] - op[i]); return out; }   // 20261007 ZJH 8 位截断（图边对角线的开不保证 ≤ 原图）
    case 5: { const std::vector<int> cl = minMax(dil, nW, nH, se, false); for (size_t i = 0; i < out.size(); ++i) out[i] = std::max(0, cl[i] - img[i]); return out; }   // 20261007 ZJH 同上
    default: for (size_t i = 0; i < out.size(); ++i) out[i] = dil[i] - ero[i]; return out;   // 20261007 ZJH 6 梯度
    }
}

}   // namespace

// ============================================================================
// 20261007 ZJH 一、几何：点映射、图幅、像素置换（4 旋转 × 4 镜像）
// ============================================================================

TEST_CASE("S-RT-03 P2-4b 旋转 x 镜像 16 种组合：点映射与图幅 = BV 公式（90 度逆时针、镜像在旋转后的图幅上），逆映射回到原点；R 越界按 0 度、MH/MV 组合") {
    const int nW = 7, nH = 4;   // 20261007 ZJH 非方图（宽高不等才看得出互换）
    const QPointF aPts[] = {QPointF(0, 0), QPointF(6, 3), QPointF(2.3, 1.7), QPointF(5.0, 0.25), QPointF(-1.5, 4.5)};   // 20261007 ZJH 含小数与图外点
    for (int nRot = 0; nRot < 4; ++nRot) {
        for (int nMirror = 0; nMirror < 4; ++nMirror) {
            CAPTURE(nRot); CAPTURE(nMirror);
            bv::BvImageTransfer t;
            t.rotation = static_cast<bv::BvRotation>(nRot);
            t.mirror = static_cast<bv::BvMirror>(nMirror);
            QSize szWant;
            bvMap(nRot, nMirror, nW, nH, QPointF(), &szWant);
            CHECK(bv::transferredSize(t, nW, nH) == szWant);   // 20261007 ZJH 90 / 270 宽高互换
            for (const QPointF& p : aPts) {
                const QPointF want = bvMap(nRot, nMirror, nW, nH, p);       // 20261007 ZJH 独立公式
                const QPointF got = bv::transferPoint(t, nW, nH, p);        // 20261007 ZJH 被测
                CHECK(got.x() == doctest::Approx(want.x()));
                CHECK(got.y() == doctest::Approx(want.y()));
                const QPointF back = bv::untransferPoint(t, nW, nH, got);   // 20261007 ZJH 逆映射
                CHECK(back.x() == doctest::Approx(p.x()));
                CHECK(back.y() == doctest::Approx(p.y()));
            }
        }
    }
    // 20261007 ZJH 90° 的具体样子：(1, 0) → (0, W−1−1) = (0, 5)；再水平镜像（旋转后宽 4）→ (3, 5)
    bv::BvImageTransfer t90h;
    t90h.rotation = bv::BvRotation::R90;
    t90h.mirror = bv::BvMirror::H;
    CHECK(bv::transferPoint(t90h, nW, nH, QPointF(1, 0)) == QPointF(3, 5));
    // 20261007 ZJH BV CamDisp：R 只认 0..3，其它（−1、4、7）按 0°；MH / MV 两个布尔组合出 4 种镜像
    CHECK(bv::rotationFromBv(1) == bv::BvRotation::R90);
    CHECK(bv::rotationFromBv(3) == bv::BvRotation::R270);
    CHECK(bv::rotationFromBv(-1) == bv::BvRotation::R0);
    CHECK(bv::rotationFromBv(4) == bv::BvRotation::R0);
    CHECK(bv::rotationFromBv(7) == bv::BvRotation::R0);
    CHECK(bv::mirrorFromBv(false, false) == bv::BvMirror::None);
    CHECK(bv::mirrorFromBv(true, false) == bv::BvMirror::H);
    CHECK(bv::mirrorFromBv(false, true) == bv::BvMirror::V);
    CHECK(bv::mirrorFromBv(true, true) == bv::BvMirror::HV);
}

TEST_CASE("S-RT-03 P2-4b 旋转 x 镜像 16 种组合：图像是纯像素置换（灰度逐字节不变），每个原像素落在 BV 公式算出的位置；三通道逐通道同样置换") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nW = 7, nH = 4;   // 20261007 ZJH 非方图
    std::vector<int> vec(static_cast<size_t>(nW * nH));
    for (int y = 0; y < nH; ++y) for (int x = 0; x < nW; ++x) vec[static_cast<size_t>(y * nW + x)] = 1 + x + 10 * y;   // 20261007 ZJH 每个像素值唯一
    const HalconCpp::HImage src = byteImage(nW, nH, vec);
    for (int nRot = 0; nRot < 4; ++nRot) {
        for (int nMirror = 0; nMirror < 4; ++nMirror) {
            CAPTURE(nRot); CAPTURE(nMirror);
            HalconCpp::HImage dst;
            QString strErr;
            REQUIRE(bv::applyRotateMirror(src, static_cast<bv::BvRotation>(nRot), static_cast<bv::BvMirror>(nMirror), &dst, &strErr));
            int nW2 = 0, nH2 = 0;
            const std::vector<int> out = pixelsOf(dst, &nW2, &nH2);
            QSize szWant;
            bvMap(nRot, nMirror, nW, nH, QPointF(), &szWant);
            REQUIRE(nW2 == szWant.width());
            REQUIRE(nH2 == szWant.height());
            // 20261007 ZJH 逐个原像素：它在变换图里的位置由独立公式给
            for (int y = 0; y < nH; ++y) {
                for (int x = 0; x < nW; ++x) {
                    const QPointF q = bvMap(nRot, nMirror, nW, nH, QPointF(x, y));
                    const int nX = static_cast<int>(std::lround(q.x())), nY = static_cast<int>(std::lround(q.y()));
                    REQUIRE(nX >= 0); REQUIRE(nX < nW2); REQUIRE(nY >= 0); REQUIRE(nY < nH2);
                    CHECK(out[static_cast<size_t>(nY * nW2 + nX)] == vec[static_cast<size_t>(y * nW + x)]);
                }
            }
        }
    }
    // 20261007 ZJH 三通道：90° + 垂直镜像，三个通道各自同样置换
    const HalconCpp::HImage rgb = src.Compose3(src.ScaleImage(2.0, 0.0), src.ScaleImage(1.0, 100.0));
    HalconCpp::HImage dst3;
    QString strErr;
    REQUIRE(bv::applyRotateMirror(rgb, bv::BvRotation::R90, bv::BvMirror::V, &dst3, &strErr));
    REQUIRE(dst3.CountChannels()[0].L() == 3);
    HalconCpp::HImage dstG;
    REQUIRE(bv::applyRotateMirror(src.ScaleImage(2.0, 0.0), bv::BvRotation::R90, bv::BvMirror::V, &dstG, &strErr));
    CHECK(pixelsOf(dst3.AccessChannel(2)) == pixelsOf(dstG));   // 20261007 ZJH 第 2 通道 = 单独变换的那一张
}

// ============================================================================
// 20261007 ZJH 二、Bayer：相位照 BV 排列名（首行前两个像素），在旋转之前做
// ============================================================================

TEST_CASE("S-RT-03 P2-4b Bayer：四种排列（RG / GB / GR / BG = 首行前两个像素）解出常量色；已是彩色原样；16 位单通道失败；管线里先解 Bayer 再旋转（相位不随旋转错）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nW = 8, nH = 6;                 // 20261007 ZJH 偶数图幅
    const int nR = 200, nG = 100, nB = 20;    // 20261007 ZJH 常量色
    // 20261007 ZJH 按排列铺原始图：排列名的两个字母 = (0,0)、(0,1) 的颜色；第二行是另两种
    const auto fnRaw = [&](bv::BvBayer b) {
        std::array<int, 4> a{};   // 20261007 ZJH (0,0) (0,1) (1,0) (1,1)
        switch (b) {
        case bv::BvBayer::RG: a = {nR, nG, nG, nB}; break;
        case bv::BvBayer::GB: a = {nG, nB, nR, nG}; break;
        case bv::BvBayer::GR: a = {nG, nR, nB, nG}; break;
        case bv::BvBayer::BG: a = {nB, nG, nG, nR}; break;
        case bv::BvBayer::None: break;
        }
        std::vector<int> v(static_cast<size_t>(nW * nH));
        for (int y = 0; y < nH; ++y) for (int x = 0; x < nW; ++x) v[static_cast<size_t>(y * nW + x)] = a[static_cast<size_t>((y % 2) * 2 + (x % 2))];
        return byteImage(nW, nH, v);
    };
    // 20261007 ZJH 中间像素（离边 ≥2）三个通道
    const auto fnCheckColor = [&](const HalconCpp::HImage& img) {
        REQUIRE(img.CountChannels()[0].L() == 3);
        int nW2 = 0, nH2 = 0;
        const std::vector<int> r = pixelsOf(img.AccessChannel(1), &nW2, &nH2);
        const std::vector<int> g = pixelsOf(img.AccessChannel(2));
        const std::vector<int> b = pixelsOf(img.AccessChannel(3));
        for (int y = 2; y < nH2 - 2; ++y) {
            for (int x = 2; x < nW2 - 2; ++x) {
                CAPTURE(x); CAPTURE(y);
                CHECK(r[static_cast<size_t>(y * nW2 + x)] == nR);
                CHECK(g[static_cast<size_t>(y * nW2 + x)] == nG);
                CHECK(b[static_cast<size_t>(y * nW2 + x)] == nB);
            }
        }
    };
    for (bv::BvBayer b : {bv::BvBayer::RG, bv::BvBayer::GB, bv::BvBayer::GR, bv::BvBayer::BG}) {
        CAPTURE(static_cast<int>(b));
        HalconCpp::HImage rgb;
        bool bApplied = false;
        QString strErr;
        REQUIRE(bv::applyBayer(fnRaw(b), b, &rgb, &bApplied, &strErr));
        CHECK(bApplied);
        fnCheckColor(rgb);
        // 20261007 ZJH 管线：Bayer → 旋转 90° + 水平镜像，颜色仍对（先旋转再解则相位错、颜色串）
        bv::BvImageTransfer t;
        t.bayer = b;
        t.rotation = bv::BvRotation::R90;
        t.mirror = bv::BvMirror::H;
        HalconCpp::HImage out;
        REQUIRE(bv::applyImageTransfer(fnRaw(b), t, 1.0, &out, nullptr, &strErr));
        fnCheckColor(out);
        // 20261007 ZJH 反证：先旋转 90° 再按同一排列解，颜色不对（90° 改变相位；90° + 水平镜像对 GB / GR 恰好不改相位，所以反证只用 90°）
        HalconCpp::HImage rot, wrong;
        REQUIRE(bv::applyRotateMirror(fnRaw(b), bv::BvRotation::R90, bv::BvMirror::None, &rot, &strErr));
        REQUIRE(bv::applyBayer(rot, b, &wrong, nullptr, &strErr));
        const size_t nAt = static_cast<size_t>(2 * nH + 2);   // 20261007 ZJH 转后图（宽 = 原高 nH）的 (2, 2)
        const bool bSameColor = pixelsOf(wrong.AccessChannel(1))[nAt] == nR && pixelsOf(wrong.AccessChannel(2))[nAt] == nG
                                && pixelsOf(wrong.AccessChannel(3))[nAt] == nB;
        CHECK_FALSE(bSameColor);
    }
    // 20261007 ZJH 已是彩色（相机层解过）：原样、不报错
    const HalconCpp::HImage gray = fnRaw(bv::BvBayer::RG);
    const HalconCpp::HImage color = gray.Compose3(gray, gray);
    HalconCpp::HImage same;
    bool bApplied = true;
    QString strErr;
    REQUIRE(bv::applyBayer(color, bv::BvBayer::RG, &same, &bApplied, &strErr));
    CHECK_FALSE(bApplied);
    CHECK(same.CountChannels()[0].L() == 3);
    // 20261007 ZJH 16 位单通道：失败并说明
    HalconCpp::HImage u2 = gray.ConvertImageType("uint2");
    HalconCpp::HImage bad;
    CHECK_FALSE(bv::applyBayer(u2, bv::BvBayer::RG, &bad, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("8 位")));
    // 20261007 ZJH 不解：原样
    REQUIRE(bv::applyBayer(gray, bv::BvBayer::None, &same, &bApplied, &strErr));
    CHECK_FALSE(bApplied);
    CHECK(same.CountChannels()[0].L() == 1);
}

// ============================================================================
// 20261007 ZJH 三、形态学：8 种类型 × 7 种结构元，与暴算逐像素相同；BV 边界规则；跳过规则
// ============================================================================

TEST_CASE("S-RT-03 P2-4b 形态学 8 类型 x 7 结构元与暴算逐像素相同（含图边）：自定义核只对腐蚀 / 膨胀、其余退横线；中值忽略结构元；45 度 = 「/」、135 度 = 「\\」") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nW = 9, nH = 7;                 // 20261007 ZJH 小图（含大量边界像素）
    std::vector<int> vec(static_cast<size_t>(nW * nH));
    Lcg g{20261007u};
    for (int& v : vec) v = static_cast<int>((g.next() >> 8) % 256u);   // 20261007 ZJH 伪随机灰度
    const HalconCpp::HImage img = byteImage(nW, nH, vec);
    const int nCoreW = 4, nCoreH = 3;         // 20261007 ZJH 自定义核：偶数宽（原点偏左上）
    for (int nType = 0; nType < 8; ++nType) {
        for (int nStruct = 0; nStruct < 7; ++nStruct) {
            CAPTURE(nType); CAPTURE(nStruct);
            bv::BvImageTransfer t;
            t.bPreProcess = true;
            t.morphType = static_cast<bv::BvMorphType>(nType);
            t.morphStruct = static_cast<bv::BvMorphStruct>(nStruct);
            t.nCoreWidth = nCoreW;
            t.nCoreHeight = nCoreH;
            HalconCpp::HImage out;
            bool bApplied = false;
            QString strErr;
            REQUIRE_MESSAGE(bv::applyMorph(img, t, &out, &bApplied, &strErr), s8(strErr));
            CHECK(bApplied);
            int nW2 = 0, nH2 = 0;
            const std::vector<int> got = pixelsOf(out, &nW2, &nH2);
            REQUIRE(nW2 == nW);
            REQUIRE(nH2 == nH);
            const std::vector<int> want = morphReference(vec, nW, nH, nType, nStruct, nCoreW, nCoreH);
            for (size_t i = 0; i < got.size(); ++i) {
                CAPTURE(i);
                CHECK(got[i] == want[i]);
            }
        }
    }
    // 20261007 ZJH 评审 Minor 5：自定义核（满矩形）的各种宽高——奇 / 偶 / 1 / 方 / 扁，腐蚀与膨胀都与暴算逐像素相同（含图边、偶数核的原点）。
    // 20261007 ZJH 这是满矩形核走快速算子（3..101 的奇数用 gray_erosion_rect / gray_dilation_rect）之后的守门：哪一种宽高换错了原点或图边口径都会红
    for (const std::pair<int, int>& wh : std::vector<std::pair<int, int>>{{3, 3}, {5, 3}, {3, 5}, {5, 5}, {7, 3}, {1, 3}, {3, 1}, {1, 1}, {4, 5}, {2, 2}, {6, 3}}) {
        for (int nType = 0; nType < 2; ++nType) {
            CAPTURE(wh.first); CAPTURE(wh.second); CAPTURE(nType);
            bv::BvImageTransfer t;                                 // 20261007 ZJH 自定义核的腐蚀 / 膨胀
            t.bPreProcess = true;
            t.morphType = static_cast<bv::BvMorphType>(nType);
            t.morphStruct = bv::BvMorphStruct::Custom;
            t.nCoreWidth = wh.first;
            t.nCoreHeight = wh.second;
            HalconCpp::HImage out;
            QString strErr;
            REQUIRE_MESSAGE(bv::applyMorph(img, t, &out, nullptr, &strErr), s8(strErr));
            const std::vector<int> got = pixelsOf(out);
            const std::vector<int> want = morphReference(vec, nW, nH, nType, 6, wh.first, wh.second);
            REQUIRE(got.size() == want.size());
            for (size_t i = 0; i < got.size(); ++i) {
                CAPTURE(i);
                CHECK(got[i] == want[i]);
            }
        }
    }
    // 20261007 ZJH BV 规则单看：开运算 + 自定义核 = 开运算 + 横线；中值 + 正方形 = 中值 + 横线
    const auto fnRun = [&](int nType, int nStruct) {
        bv::BvImageTransfer t;
        t.bPreProcess = true;
        t.morphType = static_cast<bv::BvMorphType>(nType);
        t.morphStruct = static_cast<bv::BvMorphStruct>(nStruct);
        t.nCoreWidth = 5;
        t.nCoreHeight = 5;
        HalconCpp::HImage out;
        QString strErr;
        REQUIRE(bv::applyMorph(img, t, &out, nullptr, &strErr));
        return pixelsOf(out);
    };
    CHECK(fnRun(2, 6) == fnRun(2, 0));
    CHECK(fnRun(7, 5) == fnRun(7, 0));
    CHECK(fnRun(0, 6) != fnRun(0, 0));   // 20261007 ZJH 腐蚀 + 自定义 5×5 确实用了自定义核
    CHECK(bv::effectiveMorphStruct(bv::BvMorphType::Dilate, bv::BvMorphStruct::Custom) == bv::BvMorphStruct::Custom);
    CHECK(bv::effectiveMorphStruct(bv::BvMorphType::Close, bv::BvMorphStruct::Custom) == bv::BvMorphStruct::HLine);
}

TEST_CASE("S-RT-03 P2-4b 形态学跳过规则：没开原样；彩色（含 Bayer 解出的）与 16 位跳过、不报错；管线里 Gamma 在形态学之前（顶帽不可交换）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const HalconCpp::HImage gray = textureScene(40, 30, {{5, 5, 20, 30, 3}});
    bv::BvImageTransfer t;
    t.bPreProcess = true;
    t.morphType = bv::BvMorphType::WhiteTophat;
    t.morphStruct = bv::BvMorphStruct::Square;
    HalconCpp::HImage out;
    bool bApplied = true;
    QString strErr;
    // 20261007 ZJH 彩色：跳过
    REQUIRE(bv::applyMorph(gray.Compose3(gray, gray), t, &out, &bApplied, &strErr));
    CHECK_FALSE(bApplied);
    CHECK(out.CountChannels()[0].L() == 3);
    // 20261007 ZJH 16 位：跳过
    REQUIRE(bv::applyMorph(gray.ConvertImageType("uint2"), t, &out, &bApplied, &strErr));
    CHECK_FALSE(bApplied);
    CHECK(QString::fromUtf8(out.GetImageType()[0].S().Text()) == QStringLiteral("uint2"));
    // 20261007 ZJH 没开：原样
    bv::BvImageTransfer off = t;
    off.bPreProcess = false;
    REQUIRE(bv::applyMorph(gray, off, &out, &bApplied, &strErr));
    CHECK_FALSE(bApplied);
    CHECK(pixelsOf(out) == pixelsOf(gray));
    // 20261007 ZJH Bayer 解出彩色后预处理跳过（BV PixelSize()!=1 直接 return），整条管线不报错
    bv::BvImageTransfer tb = t;
    tb.bayer = bv::BvBayer::RG;
    REQUIRE(bv::applyImageTransfer(gray, tb, 1.0, &out, nullptr, &strErr));
    CHECK(out.CountChannels()[0].L() == 3);
    // 20261007 ZJH 顺序：管线 = 顶帽(Gamma(I))，不是 Gamma(顶帽(I))
    HalconCpp::HImage pipe, gam, want, wrong, wrong0;
    REQUIRE(bv::applyImageTransfer(gray, t, 0.5, &pipe, nullptr, &strErr));
    REQUIRE(bv::applySoftGamma(gray, 0.5, &gam, &strErr));
    REQUIRE(bv::applyMorph(gam, t, &want, nullptr, &strErr));
    CHECK(pixelsOf(pipe) == pixelsOf(want));
    REQUIRE(bv::applyMorph(gray, t, &wrong0, nullptr, &strErr));
    REQUIRE(bv::applySoftGamma(wrong0, 0.5, &wrong, &strErr));
    CHECK(pixelsOf(pipe) != pixelsOf(wrong));
    // 20261007 ZJH 读不出图幅的图：失败
    CHECK_FALSE(bv::applyImageTransfer(HalconCpp::HImage(), t, 1.0, &out, nullptr, &strErr));
}

// ============================================================================
// 20261007 ZJH 四、节点：BV 粗定位节点按位置参数做取图变换，结果坐标在变换后的图上，叠加回映到原图
// ============================================================================

TEST_CASE("S-RT-03 P2-4b 节点 16 种组合：训练图是变换后的图（BV Model.bmp 口径），平移后的相机原图经节点变换再找，主点 = BV 公式算的变换后坐标（<=0.1 px）；"
          "图幅输出是变换后的；叠加回映到相机原图坐标") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    std::unique_ptr<ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    DirGuard dir;
    const int nW = 360, nH = 280;                         // 20261007 ZJH 相机原图图幅（非方）
    const Block blkRef{100, 60, 70, 90, 7};               // 20261007 ZJH 训练时纹理块的位置
    const QPointF ptRefRaw(104.0, 134.0);                 // 20261007 ZJH 原图上的参考点（块内）
    const int nShiftCol = 13, nShiftRow = -7;             // 20261007 ZJH 搜索图里纹理的整像素平移（期望值精确）
    const HalconCpp::HImage rawRef = textureScene(nW, nH, {blkRef});
    const HalconCpp::HImage rawLive = textureScene(nW, nH, {{blkRef.nRow + nShiftRow, blkRef.nCol + nShiftCol, blkRef.nH, blkRef.nW, blkRef.nSeed}});
    const QPointF ptLiveRaw(ptRefRaw.x() + nShiftCol, ptRefRaw.y() + nShiftRow);   // 20261007 ZJH 原图上的期望位置
    for (int nRot = 0; nRot < 4; ++nRot) {
        for (int nMirror = 0; nMirror < 4; ++nMirror) {
            CAPTURE(nRot); CAPTURE(nMirror);
            bv::BvImageTransfer t;
            t.rotation = static_cast<bv::BvRotation>(nRot);
            t.mirror = static_cast<bv::BvMirror>(nMirror);
            HalconCpp::HImage ref;
            QString strErr;
            REQUIRE(bv::applyRotateMirror(rawRef, t.rotation, t.mirror, &ref, &strErr));   // 20261007 ZJH 训练图 = 变换后的图
            const QString strRef = dir.strDir + QStringLiteral("/ref_%1_%2.png").arg(nRot).arg(nMirror);
            ref.WriteImage("png", 0, strRef.toUtf8().constData());
            // 20261007 ZJH 训练框：块四角经独立公式变换后的外接框，外扩 2
            double dR1 = 1e9, dC1 = 1e9, dR2 = -1e9, dC2 = -1e9;
            for (const QPointF& c : {QPointF(blkRef.nCol, blkRef.nRow), QPointF(blkRef.nCol + blkRef.nW - 1, blkRef.nRow),
                                     QPointF(blkRef.nCol, blkRef.nRow + blkRef.nH - 1), QPointF(blkRef.nCol + blkRef.nW - 1, blkRef.nRow + blkRef.nH - 1)}) {
                const QPointF q = bvMap(nRot, nMirror, nW, nH, c);
                dR1 = std::min(dR1, q.y()); dC1 = std::min(dC1, q.x()); dR2 = std::max(dR2, q.y()); dC2 = std::max(dC2, q.x());
            }
            const QPointF ptModel = bvMap(nRot, nMirror, nW, nH, ptRefRaw);   // 20261007 ZJH 训练图上的参考点
            ParamSet ps;
            ps.set("mode", QStringLiteral("region"));
            ps.set("refImage", strRef);
            ps.set("modelRoi", QVariantMap{{"r1", dR1 - 2}, {"c1", dC1 - 2}, {"r2", dR2 + 3}, {"c2", dC2 + 3}});
            ps.set("modelPointMode", QStringLiteral("custom"));
            ps.set("modelPointX", ptModel.x());
            ps.set("modelPointY", ptModel.y());
            ps.set("acceptScore", 0.6);
            ps.set("rotation", QString::fromLatin1(rotationText(nRot)));
            ps.set("mirror", QString::fromLatin1(mirrorText(nMirror)));
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
            Rig rig("BV粗定位");
            rig.setImage(rawLive);                                            // 20261007 ZJH 相机原图（未变换）
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
            REQUIRE(rig.b("found"));
            QSize szWant;
            const QPointF want = bvMap(nRot, nMirror, nW, nH, ptLiveRaw, &szWant);   // 20261007 ZJH 变换后图上的期望
            CHECK(std::abs(rig.d("x") - want.x()) <= kPosTol);
            CHECK(std::abs(rig.d("y") - want.y()) <= kPosTol);
            CHECK(std::abs(rig.d("angle")) <= 0.05);
            CHECK(rig.n("imageWidth") == szWant.width());                     // 20261007 ZJH 变换后的图幅（对位库的图像尺寸）
            CHECK(rig.n("imageHeight") == szWant.height());
            // 20261007 ZJH 叠加：主点十字画在相机原图的那一点上（两段两点折线，中点 = 原图坐标）
            const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
            const bool bCrossAtRaw = std::any_of(ov.cbegin(), ov.cend(), [&](const OverlayItem& it) {
                return it.kind == OverlayKind::Polyline && it.pts.size() == 2 && std::abs((it.pts[0].x() + it.pts[1].x()) / 2 - ptLiveRaw.x()) < kPosTol
                       && std::abs((it.pts[0].y() + it.pts[1].y()) / 2 - ptLiveRaw.y()) < kPosTol;
            });
            CHECK(bCrossAtRaw);
        }
    }
}

TEST_CASE("S-RT-03 P2-4b 节点参数：缺省不变换（0 / none / none / 关 / 腐蚀 / 横线 / 1x1）；枚举越表拒绝；预处理开着时节点在变换后的图上做形态学（训练图同口径则精确找到）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    std::unique_ptr<ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(ParamSet(), &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("rotation").toString() == QStringLiteral("0"));
    CHECK(o.value("mirror").toString() == QStringLiteral("none"));
    CHECK(o.value("bayer").toString() == QStringLiteral("none"));
    CHECK_FALSE(o.value("preProcess").toBool());
    CHECK(o.value("morphType").toString() == QStringLiteral("erode"));
    CHECK(o.value("morphStruct").toString() == QStringLiteral("hline"));
    CHECK(o.value("customCoreWidth").toInt() == 1);
    CHECK(o.value("customCoreHeight").toInt() == 1);
    ParamSet bad;
    bad.set("rotation", QStringLiteral("45"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));   // 20261007 ZJH 45° 不是 BV 的取值
    ParamSet bad2;
    bad2.set("mirror", QStringLiteral("x"));
    CHECK_FALSE(pTool->applyParams(bad2, &strErr));
    // 20261007 ZJH 预处理：形态梯度 + 菱形，旋转 180°；训练图 = 整条管线处理过的参考图（评审 Minor 1：原来用闭运算，平滑纹理上闭运算几乎不改图，
    // 关掉预处理分数照样 0.99999，判别不出；梯度把纹理换成边缘强度，不做形态学就对不上）
    DirGuard dir;
    const int nW = 320, nH = 240;
    const Block blk{80, 90, 60, 80, 11};
    const HalconCpp::HImage rawRef = textureScene(nW, nH, {blk});
    bv::BvImageTransfer t;
    t.rotation = bv::BvRotation::R180;
    t.bPreProcess = true;
    t.morphType = bv::BvMorphType::Gradient;
    t.morphStruct = bv::BvMorphStruct::Diamond;
    HalconCpp::HImage ref;
    REQUIRE(bv::applyImageTransfer(rawRef, t, 1.0, &ref, nullptr, &strErr));
    const QString strRef = dir.strDir + QStringLiteral("/ref.png");
    ref.WriteImage("png", 0, strRef.toUtf8().constData());
    const QPointF ptRaw(120.0, 110.0);
    const QPointF ptModel = bvMap(2, 0, nW, nH, ptRaw);
    ParamSet ps;
    ps.set("mode", QStringLiteral("region"));
    ps.set("refImage", strRef);
    ps.set("modelRoi", QVariantMap{{"r1", nH - 1 - (blk.nRow + blk.nH - 1) - 2.0}, {"c1", nW - 1 - (blk.nCol + blk.nW - 1) - 2.0},
                                   {"r2", nH - 1 - blk.nRow + 3.0}, {"c2", nW - 1 - blk.nCol + 3.0}});
    ps.set("modelPointMode", QStringLiteral("custom"));
    ps.set("modelPointX", ptModel.x());
    ps.set("modelPointY", ptModel.y());
    ps.set("acceptScore", 0.6);
    ps.set("rotation", QStringLiteral("180"));
    ps.set("preProcess", true);
    ps.set("morphType", QStringLiteral("gradient"));
    ps.set("morphStruct", QStringLiteral("diamond"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    const HalconCpp::HImage live = textureScene(nW, nH, {{blk.nRow + 5, blk.nCol - 9, blk.nH, blk.nW, blk.nSeed}});   // 20261007 ZJH 平移 (−9, +5)
    Rig rig("BV粗定位");
    rig.setImage(live);
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    REQUIRE(rig.b("found"));
    const QPointF want = bvMap(2, 0, nW, nH, QPointF(ptRaw.x() - 9, ptRaw.y() + 5));
    CHECK(std::abs(rig.d("x") - want.x()) <= kPosTol);
    CHECK(std::abs(rig.d("y") - want.y()) <= kPosTol);
    // 20261007 ZJH 评审 Minor 1：判别力——训练图与运行时同一条管线，纹理块内部逐像素相同，分数几乎是 1（原来 >0.95 关掉预处理也过）
    const double dScoreOn = rig.d("score");                               // 20261007 ZJH 预处理开着的分数
    CHECK(dScoreOn > 0.999);
    // 20261007 ZJH 反证：同一张训练图（做过形态梯度的），节点关掉预处理——运行时的图没做梯度，分数明显降（或找不到）
    {
        ParamSet psOff = ps;                                              // 20261007 ZJH 只改预处理开关
        psOff.set("preProcess", false);
        std::unique_ptr<ITool> pOff = registry().create(QStringLiteral("BvRoughLocate"));
        REQUIRE(pOff);
        REQUIRE_MESSAGE(pOff->applyParams(psOff, &strErr), s8(strErr));
        Rig rigOff("BV粗定位");
        rigOff.setImage(live);
        REQUIRE_MESSAGE(pOff->run(rigOff.ctx) == ToolStatus::Ok, s8(rigOff.ctx.strError));
        const double dScoreOff = rigOff.b("found") ? rigOff.d("score") : 0.0;   // 20261007 ZJH 找不到按 0
        MESSAGE("P2-4b 形态学节点判别力：预处理开 score=" << dScoreOn << "，关 score=" << dScoreOff);
        CHECK(dScoreOff < dScoreOn - 0.01);
    }
    // 20261007 ZJH 参数读回：变换参数在存档里、load(save()) 恒等
    QJsonObject o1;
    pTool->save(o1);
    CHECK(o1.value("rotation").toString() == QStringLiteral("180"));
    CHECK(o1.value("morphStruct").toString() == QStringLiteral("diamond"));
    std::unique_ptr<ITool> pOther = registry().create(QStringLiteral("BvRoughLocate"));
    pOther->load(o1);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o1);
}

TEST_CASE("P2-4b 评审 M1 节点在取图变换之前收场（候补区间没有可试的模板 / 已急停）：有输入图就按变换后的图幅报 imageWidth / imageHeight"
          "（BV 采集回调里交给对位库的图幅一律是变换后的，与工具有效与否无关）；没有输入图仍为 0") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nW = 64, nH = 48;                                           // 20261007 ZJH 非方图（看得出互换）
    const HalconCpp::HImage raw = textureScene(nW, nH, {});               // 20261007 ZJH 相机原图（内容无所谓）
    QString strErr;
    // 20261007 ZJH 转 90°、候补区间 [2, 3] 而只有模板 0 启用：一个可试的模板都没有，在变换之前就收场
    std::unique_ptr<ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rotation", QStringLiteral("90"));
    ps.set("candStart", 2);
    ps.set("candEnd", 3);
    ps.set("candMask", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    {
        Rig rig("BV粗定位");
        rig.setImage(raw);
        CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);                     // 20261007 ZJH 业务失败
        CHECK_FALSE(rig.b("found"));
        CHECK(rig.n("imageWidth") == nH);                                 // 20261007 ZJH 转 90°：宽高互换
        CHECK(rig.n("imageHeight") == nW);
    }
    // 20261007 ZJH 已急停：同样在变换之前收场
    {
        Rig rig("BV粗定位");
        rig.setImage(raw);
        rig.bStop = true;
        CHECK(pTool->run(rig.ctx) == ToolStatus::Aborted);
        CHECK(rig.n("imageWidth") == nH);
        CHECK(rig.n("imageHeight") == nW);
    }
    // 20261007 ZJH 不转（0° + 水平镜像）：原样
    ParamSet ps0 = ps;
    ps0.set("rotation", QStringLiteral("0"));
    ps0.set("mirror", QStringLiteral("h"));
    REQUIRE_MESSAGE(pTool->applyParams(ps0, &strErr), s8(strErr));
    {
        Rig rig("BV粗定位");
        rig.setImage(raw);
        CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.n("imageWidth") == nW);
        CHECK(rig.n("imageHeight") == nH);
    }
    // 20261007 ZJH 没有输入图：0（没取到图）
    std::unique_ptr<ITool> pPlain = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pPlain);
    ParamSet psPlain;
    psPlain.set("rotation", QStringLiteral("270"));
    REQUIRE_MESSAGE(pPlain->applyParams(psPlain, &strErr), s8(strErr));
    {
        Rig rig("BV粗定位");                                              // 20261007 ZJH 不放图
        CHECK(pPlain->run(rig.ctx) == ToolStatus::BadInput);
        CHECK(rig.n("imageWidth") == 0);
        CHECK(rig.n("imageHeight") == 0);
    }
}

TEST_CASE("P2-4b 评审 Minor 4 叠加回映：圆的圆心按逆变换、半径不变；几何恒等不动；节点找不到时的搜索框（失败路径）同样回映到相机原图坐标") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    // ---- 20261007 ZJH 圆：90° + 水平镜像，7×4 原图；变换后图上的 (2, 3) 回到原图的哪一点由独立逆映射给 ----
    {
        const int nW = 7, nH = 4;
        bv::BvImageTransfer t;
        t.rotation = bv::BvRotation::R90;
        t.mirror = bv::BvMirror::H;
        QVector<OverlayItem> vec;
        OverlayItem c;                                                    // 20261007 ZJH 圆（变换后图像坐标）
        c.kind = OverlayKind::Circle;
        c.dCol = 2.0;
        c.dRow = 3.0;
        c.dRadius = 1.5;
        vec.push_back(c);
        bv::untransferOverlays(&vec, t, nW, nH);
        const QPointF want = bvUnmap(1, 1, nW, nH, QPointF(2.0, 3.0));    // 20261007 ZJH 原图坐标
        CHECK(vec[0].dCol == doctest::Approx(want.x()));
        CHECK(vec[0].dRow == doctest::Approx(want.y()));
        CHECK(vec[0].dRadius == doctest::Approx(1.5));                    // 20261007 ZJH D4 保距：半径不变
        CHECK(vec[0].pts.isEmpty());
        CHECK(bvMap(1, 1, nW, nH, QPointF(vec[0].dCol, vec[0].dRow)) == QPointF(2.0, 3.0));   // 20261007 ZJH 正向再映射回来
        // 20261007 ZJH 几何恒等（只开预处理）：不动
        bv::BvImageTransfer tId;
        tId.bPreProcess = true;
        QVector<OverlayItem> vecId{c};
        bv::untransferOverlays(&vecId, tId, nW, nH);
        CHECK(vecId[0].dCol == doctest::Approx(2.0));
        CHECK(vecId[0].dRow == doctest::Approx(3.0));
    }
    // ---- 20261007 ZJH 节点失败路径：转 90°，只在搜索框里找、图里没有纹理 → 找不到；画出来的搜索框四角正向映射回去 = 变换后图上的那个框 ----
    std::unique_ptr<ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    DirGuard dir;
    const int nW = 200, nH = 150;                                         // 20261007 ZJH 原图（转后 150×200）
    const Block blk{40, 60, 50, 60, 5};
    HalconCpp::HImage ref;
    QString strErr;
    REQUIRE(bv::applyRotateMirror(textureScene(nW, nH, {blk}), bv::BvRotation::R90, bv::BvMirror::None, &ref, &strErr));
    const QString strRef = dir.strDir + QStringLiteral("/ref.png");
    ref.WriteImage("png", 0, strRef.toUtf8().constData());
    ParamSet ps;
    ps.set("mode", QStringLiteral("region"));
    ps.set("refImage", strRef);
    ps.set("modelRoi", QVariantMap{{"r1", 5.0}, {"c1", 5.0}, {"r2", 140.0}, {"c2", 140.0}});
    ps.set("searchMode", QStringLiteral("roi"));
    const double dR1 = 20.0, dC1 = 30.0, dR2 = 170.0, dC2 = 120.0;        // 20261007 ZJH 变换后图上的搜索框
    ps.set("searchRoi", QVariantMap{{"r1", dR1}, {"c1", dC1}, {"r2", dR2}, {"c2", dC2}});
    ps.set("acceptScore", 0.9);
    ps.set("rotation", QStringLiteral("90"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig("BV粗定位");
    rig.setImage(textureScene(nW, nH, {}));                               // 20261007 ZJH 没有纹理：找不到
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE_FALSE(rig.b("found"));
    const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
    const auto it = std::find_if(ov.cbegin(), ov.cend(), [](const OverlayItem& o) { return o.kind == OverlayKind::Rect; });
    REQUIRE(it != ov.cend());                                             // 20261007 ZJH 搜索框画了
    REQUIRE(it->pts.size() == 4);
    double dMinX = 1e9, dMinY = 1e9, dMaxX = -1e9, dMaxY = -1e9;          // 20261007 ZJH 四角正向映射回变换后的图
    for (const QPointF& p : it->pts) {
        CHECK(p.x() >= -1.0);                                             // 20261007 ZJH 原图坐标：落在原图里
        CHECK(p.x() <= nW);
        CHECK(p.y() >= -1.0);
        CHECK(p.y() <= nH);
        const QPointF q = bvMap(1, 0, nW, nH, p);                         // 20261007 ZJH 独立公式正向
        dMinX = std::min(dMinX, q.x()); dMaxX = std::max(dMaxX, q.x());
        dMinY = std::min(dMinY, q.y()); dMaxY = std::max(dMaxY, q.y());
    }
    CHECK(std::abs(dMinX - dC1) <= 1.0);                                  // 20261007 ZJH 像素化取整差在 1 px 内
    CHECK(std::abs(dMaxX - dC2) <= 1.0);
    CHECK(std::abs(dMinY - dR1) <= 1.0);
    CHECK(std::abs(dMaxY - dR2) <= 1.0);
}

// ============================================================================
// 20261007 ZJH 五、端到端：真节点做取图变换的位置端口 + 对位引擎（FCLB → FTGT → FOBJ / FACO 收敛）
// ============================================================================

namespace {

// 20261007 ZJH 一个位置的「相机 + BV 粗定位节点」：相机按虚拟平台的真值渲染原图（未变换），节点按位置参数变换后定位
struct PosCam {
    std::unique_ptr<ITool> pTool;        // 20261007 ZJH 定位节点（引擎线程上用；端口锁里串行）
    HalconCpp::HImage hoBase;            // 20261007 ZJH 参考姿态的原图（纹理块中心在 ptBase）
    QPointF ptBase;                      // 20261007 ZJH 原图上纹理的参考点
    bv::BvImageTransfer t;               // 20261007 ZJH 这个位置的取图变换
};

}   // namespace

TEST_CASE("S-RT-03 S-CAL-02 S-CMD-01 P2-4b 端到端：位置 1 相机旋转 90 度 + 水平镜像、位置 2 旋转 270 度，真节点出变换后坐标；"
          "FCLB 标定两个位置（位置 1 的 H 行列式为负 = 镜像进了标定）→ FTGT → FOBJ / FACO 3 次内收敛到真值残差 <0.002 mm / 0.002 度") {
    using namespace quartz::align;
    using quartz::test::AlignEngineRig;
    using quartz::test::VirtualXydPlatform;
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    DirGuard dir;
    VirtualXydPlatform sim;
    sim.setupDefault(0.4, -0.3, 0.8, 0.0);                 // 20261007 ZJH 初始错位小（相机视野有限：标定走位 + 错位都要在图里）
    const int nRawW = 1000, nRawH = 800;                   // 20261007 ZJH 相机原图图幅（非方：看得出 90° 宽高互换）
    for (auto& c : sim.vecCam) { c.nWidth = nRawW; c.nHeight = nRawH; }
    std::array<PosCam, 2> cams;
    cams[0].t.rotation = bv::BvRotation::R90;              // 20261007 ZJH 位置 1：90° 逆时针 + 水平镜像（含反射）
    cams[0].t.mirror = bv::BvMirror::H;
    cams[1].t.rotation = bv::BvRotation::R270;             // 20261007 ZJH 位置 2：270°（纯旋转）
    for (int k = 0; k < 2; ++k) {
        PosCam& pc = cams[static_cast<size_t>(k)];
        const Block blk{nRawH / 2 - 45, nRawW / 2 - 45, 90, 90, static_cast<quint32>(31 + k)};   // 20261007 ZJH 纹理块在原图中心
        pc.hoBase = textureScene(nRawW, nRawH, {blk});
        pc.ptBase = QPointF(nRawW / 2.0, nRawH / 2.0);      // 20261007 ZJH 参考点 = 原图中心
        // 20261007 ZJH 训练图 = 变换后的参考图（BV Model.bmp 口径），参考点与训练框按 BV 公式换到变换后的图上
        HalconCpp::HImage ref;
        QString strErr;
        REQUIRE(bv::applyRotateMirror(pc.hoBase, pc.t.rotation, pc.t.mirror, &ref, &strErr));
        const QString strRef = dir.strDir + QStringLiteral("/ref%1.png").arg(k);
        ref.WriteImage("png", 0, strRef.toUtf8().constData());
        const QPointF ptModel = bvMap(static_cast<int>(pc.t.rotation), static_cast<int>(pc.t.mirror), nRawW, nRawH, pc.ptBase);
        pc.pTool = registry().create(QStringLiteral("BvRoughLocate"));
        REQUIRE(pc.pTool);
        ParamSet ps;
        ps.set("mode", QStringLiteral("region"));
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", ptModel.y() - 47}, {"c1", ptModel.x() - 47}, {"r2", ptModel.y() + 48}, {"c2", ptModel.x() + 48}});
        ps.set("modelPointMode", QStringLiteral("custom"));
        ps.set("modelPointX", ptModel.x());
        ps.set("modelPointY", ptModel.y());
        ps.set("trainAngleLow", -6.0);
        ps.set("trainAngleHigh", 6.0);
        ps.set("acceptScore", 0.6);
        ps.set("rotation", QString::fromLatin1(rotationText(static_cast<int>(pc.t.rotation))));
        ps.set("mirror", QString::fromLatin1(mirrorText(static_cast<int>(pc.t.mirror))));
        REQUIRE_MESSAGE(pc.pTool->applyParams(ps, &strErr), s8(strErr));
    }
    std::mutex mutexRun;                                    // 20261007 ZJH 节点运行串行（端口锁之外再兜一层；声明在台架之前：引擎线程先停）
    std::atomic<int> nNodeRuns{0};                          // 20261007 ZJH 节点跑了几次
    std::atomic<int> nSizeMismatch{0};                      // 20261007 ZJH 图幅输出不是变换后的次数
    AlignEngineRig rig;
    // 20261007 ZJH 标定参数：步长 1 mm / 1°、求精 1° × 2 次、搜索延时 0
    REQUIRE(rig.prepareStore());
    {
        AlignCalibRecord rec = *rig.store->calib(0);
        for (AlignCalibPosition& p : rec.vecPositions) {
            p.param.poseStep = Pose{1.0, 1.0, 1.0};
            p.param.dRefineMoveDeg = 1.0;
            p.param.nRefineTimes = 2;
            p.param.nSearchDelayMs = 0;
        }
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    rig.opts.nCalibMoveSettleMs = 0;
    rig.opts.nCalibRefineSettleMs = 0;
    rig.opts.nSnapTimeoutMs = 5000;
    sim.attach(rig.io, rig.port);                          // 20261007 ZJH 脚本 PLC（端口计算函数下面换成真节点）
    rig.port.setComputeFn([&](const PosRequest& req) {
        std::lock_guard<std::mutex> l(mutexRun);
        PosResult r;
        r.nPosition = req.nPosition;
        r.eSnap = PosSnapStatus::Ok;
        r.nCandidate = req.nCandStart;
        const int k = req.nPosition;
        PosCam& pc = cams[static_cast<size_t>(k)];
        const Axis3 a = sim.axes();                        // 20261007 ZJH 当前轴位
        const bool bTarget = req.strMarkNode == QStringLiteral("T");
        const Vec2 w = bTarget ? sim.vecTarget[static_cast<size_t>(k)] : sim.objectWorld(k, a);   // 20261007 ZJH Mark 的世界坐标
        const Vec2 u = sim.worldToPixel(k, w);              // 20261007 ZJH 相机原图上的像素
        const double dAng = (bTarget ? 0.0 : sim.sign.nD * a.dD) - sim.vecCam[static_cast<size_t>(k)].dRotDeg;   // 20261007 ZJH 原图上的转角（屏幕顺时针）
        Rig run("M");
        run.setImage(moved(pc.hoBase, pc.ptBase, dAng, u.dX - pc.ptBase.x(), u.dY - pc.ptBase.y()));   // 20261007 ZJH 渲染原图
        const ToolStatus st = pc.pTool->run(run.ctx);       // 20261007 ZJH 真节点：变换 + 定位
        ++nNodeRuns;
        r.nImageWidth = run.n("imageWidth");                // 20261007 ZJH 图幅取节点输出（同生产端口）
        r.nImageHeight = run.n("imageHeight");
        const QSize szWant = bv::transferredSize(pc.t, nRawW, nRawH);
        if (r.nImageWidth != szWant.width() || r.nImageHeight != szWant.height()) ++nSizeMismatch;
        r.bOk = st == ToolStatus::Ok && run.b("found");
        if (r.bOk) {
            r.dX = run.d("x");
            r.dY = run.d("y");
            r.dAngleDeg = run.d("angle");
            r.dScore = run.d("score");
        }
        return r;
    });
    sim.publishAxes(rig.io);
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), s8(strErr));
    // 20261007 ZJH FCLB 两个位置
    for (int k = 0; k < 2; ++k) {
        const quartz::test::PlcReply r = rig.runCommand(10, {1, k + 1}, {}, 60000);
        REQUIRE(r.bDone);
        INFO("FCLB k=", k, " ", s8(rig.status().strLastError));
        REQUIRE(r.nR == 0);
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
    REQUIRE(pRec);
    REQUIRE(pRec->vecSlots.size() >= 2);
    const auto fnDet = [&](int k) { const auto& h = pRec->vecSlots[static_cast<size_t>(k)].info.h.arrH; return h[0] * h[4] - h[1] * h[3]; };
    CHECK(fnDet(0) < 0.0);   // 20261007 ZJH 位置 1：旋转 + 镜像 = 反射，H 的线性部分行列式为负
    CHECK(fnDet(1) > 0.0);   // 20261007 ZJH 位置 2：纯旋转
    CHECK(pRec->vecSlots[0].info.bValid);
    CHECK(pRec->vecSlots[1].info.bValid);
    // 20261007 ZJH FTGT（BenchTarget=1：目标一直复用）→ FOBJ / FACO 迭代
    REQUIRE(rig.runCommand(20, {5}, {}, 20000).nR == 0);
    bool bConverged = false;
    int nIter = 0;
    for (nIter = 1; nIter <= 3 && !bConverged; ++nIter) {
        REQUIRE(rig.runCommand(25, {5}, {}, 20000).nR == 0);
        const quartz::test::PlcReply r = rig.runCommand(30, {1}, {}, 20000);
        REQUIRE(r.bDone);
        INFO("iter ", nIter, " ", s8(rig.status().strLastError));
        REQUIRE(r.nR == 0);
        REQUIRE(r.vecMovePos.size() == 3);
        sim.moveRelative(rig.io, Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0});   // 20261007 ZJH PLC 按 O 走
        const Pose res = sim.trueResidual();
        MESSAGE("P2-4b e2e iter ", nIter, " residual ", res.dX, " ", res.dY, " ", res.dDeg);
        bConverged = std::fabs(res.dX) < 0.002 && std::fabs(res.dY) < 0.002 && std::fabs(res.dDeg) < 0.002;
    }
    CHECK(bConverged);
    CHECK(nNodeRuns.load() > 20);          // 20261007 ZJH 真节点确实跑了（标定 + 拍照）
    CHECK(nSizeMismatch.load() == 0);      // 20261007 ZJH 图幅一直是变换后的
    rig.engine->stop(true);
}

TEST_CASE("S-RT-03 S-CMD-01 P2-4b 评审 Minor 2 端到端方向判别：不跑 FCLB，预置按 BV 公式（独立实现）把真值标定换到变换后图像坐标系的 H 与基准像点，"
          "训练图也由独立公式变换；FTGT → FOBJ / FACO 3 次内收敛到真值残差 <0.002 mm / 0.002 度（节点的旋转方向或镜像次序错一点就找不到或算偏）") {
    using namespace quartz::align;
    using quartz::test::AlignEngineRig;
    using quartz::test::VirtualXydPlatform;
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    DirGuard dir;
    VirtualXydPlatform sim;
    sim.setupDefault(0.4, -0.3, 0.8, 0.0);                 // 20261007 ZJH 初始错位小（相机视野有限）
    const int nRawW = 1000, nRawH = 800;                   // 20261007 ZJH 相机原图图幅（非方）
    for (auto& c : sim.vecCam) { c.nWidth = nRawW; c.nHeight = nRawH; }
    std::array<PosCam, 2> cams;
    cams[0].t.rotation = bv::BvRotation::R90;              // 20261007 ZJH 位置 1：90° 逆时针 + 水平镜像（含反射）
    cams[0].t.mirror = bv::BvMirror::H;
    cams[1].t.rotation = bv::BvRotation::R270;             // 20261007 ZJH 位置 2：270°（纯旋转）
    for (int k = 0; k < 2; ++k) {
        PosCam& pc = cams[static_cast<size_t>(k)];
        const int nRot = static_cast<int>(pc.t.rotation);  // 20261007 ZJH 旋转码
        const int nMir = static_cast<int>(pc.t.mirror);    // 20261007 ZJH 镜像码
        const Block blk{nRawH / 2 - 45, nRawW / 2 - 45, 90, 90, static_cast<quint32>(41 + k)};   // 20261007 ZJH 纹理块在原图中心
        pc.hoBase = textureScene(nRawW, nRawH, {blk});
        pc.ptBase = QPointF(nRawW / 2.0, nRawH / 2.0);      // 20261007 ZJH 参考点 = 原图中心
        // 20261007 ZJH 训练图 = 独立公式逐像素变换的参考图（不经被测的 applyRotateMirror）
        const HalconCpp::HImage ref = bvTransformImage(pc.hoBase, nRot, nMir);
        const QString strRef = dir.strDir + QStringLiteral("/ref%1.png").arg(k);
        ref.WriteImage("png", 0, strRef.toUtf8().constData());
        const QPointF ptModel = bvMap(nRot, nMir, nRawW, nRawH, pc.ptBase);   // 20261007 ZJH 训练图上的参考点
        pc.pTool = registry().create(QStringLiteral("BvRoughLocate"));
        REQUIRE(pc.pTool);
        ParamSet ps;
        ps.set("mode", QStringLiteral("region"));
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", ptModel.y() - 47}, {"c1", ptModel.x() - 47}, {"r2", ptModel.y() + 48}, {"c2", ptModel.x() + 48}});
        ps.set("modelPointMode", QStringLiteral("custom"));
        ps.set("modelPointX", ptModel.x());
        ps.set("modelPointY", ptModel.y());
        ps.set("trainAngleLow", -6.0);
        ps.set("trainAngleHigh", 6.0);
        ps.set("acceptScore", 0.6);
        ps.set("rotation", QString::fromLatin1(rotationText(nRot)));
        ps.set("mirror", QString::fromLatin1(mirrorText(nMir)));
        QString strErr;
        REQUIRE_MESSAGE(pc.pTool->applyParams(ps, &strErr), s8(strErr));
    }
    std::mutex mutexRun;                                    // 20261007 ZJH 节点运行串行（声明在台架之前：引擎线程先停）
    std::atomic<int> nNodeRuns{0};                          // 20261007 ZJH 节点跑了几次
    AlignEngineRig rig;
    // 20261007 ZJH 预置标定：真值标定（相机原图像素 → 平台）按 BV 公式换到变换后的图像坐标系——u′ = A·u + b ⇒ H′ = H·A⁻¹、m′ = A·m + b
    REQUIRE(rig.prepareStore());
    {
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
        for (int k = 0; k < 2; ++k) {
            const PosCam& pc = cams[static_cast<size_t>(k)];
            const int nRot = static_cast<int>(pc.t.rotation);
            const int nMir = static_cast<int>(pc.t.mirror);
            CalibInfo info = sim.trueCalib(k, Axis3());     // 20261007 ZJH 原图坐标系里的真值
            const QPointF b = bvMap(nRot, nMir, nRawW, nRawH, QPointF(0, 0));          // 20261007 ZJH 平移
            const QPointF ax = bvMap(nRot, nMir, nRawW, nRawH, QPointF(1, 0)) - b;     // 20261007 ZJH A 第一列
            const QPointF ay = bvMap(nRot, nMir, nRawW, nRawH, QPointF(0, 1)) - b;     // 20261007 ZJH A 第二列
            // 20261007 ZJH A⁻¹ = Aᵀ（正交）：Aᵀ 的行 = A 的列
            const std::array<double, 9> h = info.h.arrH;    // 20261007 ZJH 原 H（行主序 3×3，线性部分在 [0][1] / [3][4]）
            info.h.arrH = {h[0] * ax.x() + h[1] * ay.x(), h[0] * ax.y() + h[1] * ay.y(), 0.0,
                           h[3] * ax.x() + h[4] * ay.x(), h[3] * ax.y() + h[4] * ay.y(), 0.0, 0.0, 0.0, 1.0};   // 20261007 ZJH H′ = H·Aᵀ
            const QPointF m2 = bvMap(nRot, nMir, nRawW, nRawH, QPointF(info.vBenchImage.dX, info.vBenchImage.dY));   // 20261007 ZJH m′
            info.vBenchImage = Vec2{m2.x(), m2.y()};
            rec.vecSlots[k].info = info;                    // 20261007 ZJH 基础槽 k
        }
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    sim.attach(rig.io, rig.port);                          // 20261007 ZJH 脚本 PLC（端口计算函数下面换成真节点）
    rig.port.setComputeFn([&](const PosRequest& req) {
        std::lock_guard<std::mutex> l(mutexRun);
        PosResult r;
        r.nPosition = req.nPosition;
        r.eSnap = PosSnapStatus::Ok;
        r.nCandidate = req.nCandStart;
        const int k = req.nPosition;
        PosCam& pc = cams[static_cast<size_t>(k)];
        const Axis3 a = sim.axes();                        // 20261007 ZJH 当前轴位
        const bool bTarget = req.strMarkNode == QStringLiteral("T");
        const Vec2 w = bTarget ? sim.vecTarget[static_cast<size_t>(k)] : sim.objectWorld(k, a);   // 20261007 ZJH Mark 的世界坐标
        const Vec2 u = sim.worldToPixel(k, w);              // 20261007 ZJH 相机原图上的像素
        const double dAng = (bTarget ? 0.0 : sim.sign.nD * a.dD) - sim.vecCam[static_cast<size_t>(k)].dRotDeg;   // 20261007 ZJH 原图上的转角
        Rig run("M");
        run.setImage(moved(pc.hoBase, pc.ptBase, dAng, u.dX - pc.ptBase.x(), u.dY - pc.ptBase.y()));   // 20261007 ZJH 渲染原图
        const ToolStatus st = pc.pTool->run(run.ctx);       // 20261007 ZJH 真节点：变换 + 定位
        ++nNodeRuns;
        r.nImageWidth = run.n("imageWidth");
        r.nImageHeight = run.n("imageHeight");
        r.bOk = st == ToolStatus::Ok && run.b("found");
        if (r.bOk) {
            r.dX = run.d("x");
            r.dY = run.d("y");
            r.dAngleDeg = run.d("angle");
            r.dScore = run.d("score");
        }
        return r;
    });
    sim.publishAxes(rig.io);
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), s8(strErr));
    // 20261007 ZJH FTGT（BenchTarget=1：目标一直复用）→ FOBJ / FACO 迭代；不跑 FCLB
    {
        const quartz::test::PlcReply r = rig.runCommand(20, {5}, {}, 20000);
        INFO("FTGT ", s8(rig.status().strLastError));
        REQUIRE(r.nR == 0);
    }
    bool bConverged = false;
    for (int nIter = 1; nIter <= 3 && !bConverged; ++nIter) {
        const quartz::test::PlcReply rObj = rig.runCommand(25, {5}, {}, 20000);
        INFO("FOBJ iter ", nIter, " ", s8(rig.status().strLastError));
        REQUIRE(rObj.nR == 0);
        const quartz::test::PlcReply r = rig.runCommand(30, {1}, {}, 20000);
        REQUIRE(r.bDone);
        INFO("FACO iter ", nIter, " ", s8(rig.status().strLastError));
        REQUIRE(r.nR == 0);
        REQUIRE(r.vecMovePos.size() == 3);
        sim.moveRelative(rig.io, Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0});   // 20261007 ZJH PLC 按 O 走
        const Pose res = sim.trueResidual();
        MESSAGE("P2-4b 预置 H iter ", nIter, " residual ", res.dX, " ", res.dY, " ", res.dDeg);
        bConverged = std::fabs(res.dX) < 0.002 && std::fabs(res.dY) < 0.002 && std::fabs(res.dDeg) < 0.002;
    }
    CHECK(bConverged);
    CHECK(nNodeRuns.load() >= 4);                           // 20261007 ZJH 真节点确实跑了
    rig.engine->stop(true);
}

