// 20261010 ZJH Q1-11 虚拟场景（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §7）
#include "AsmSceneRenderer.h"
#include "AsmTypes.h"   // 20261013 ZJH Q9c-T5 kAsmMaxPartMarks
#include "AlignAngle.h"       // align::rotateDeg
#include <HalconCpp.h>        // HImage：写 PNG
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutexLocker>
#include <QThread>
#include <algorithm>
#include <cmath>

namespace quartz::assembly {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261010 ZJH 圆周率
constexpr unsigned char kBackground = 40;         // 20261010 ZJH 背景灰度
constexpr int kEdgeSamples = 8;                   // 20261010 ZJH 边上的像素按 8 × 8 子采样（边的亚像素位置靠它）

// 20261010 ZJH 报错
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
    return false;              // 20261031 ZJH 统一返回失败
}

// 20261010 ZJH 平滑纹理（6 px 网格的值噪声，[−1, 1]）：按 Mark 自己的局部坐标取值，Mark 转它跟着转（与对位合成图用例同一个函数）
double smoothTexture(double u, double v, quint32 nSeed) {
    // 20261031 ZJH 格点坐标哈希成一个伪随机值
    const auto fnHash = [nSeed](int nX, int nY) {
        quint32 h = static_cast<quint32>(nX) * 73856093u ^ static_cast<quint32>(nY) * 19349663u ^ nSeed * 83492791u;   // 20261010 ZJH 混合
        h ^= h >> 13;   // 20261031 ZJH 右移异或，打散高位
        h *= 0x5bd1e995u;  // 20261031 ZJH 乘一个大奇数再打散
        h ^= h >> 15;   // 20261010 ZJH 打散
        return static_cast<double>(h & 0xFFFFu) / 32767.5 - 1.0;   // 20261010 ZJH 归一
    };
    const double gx = u / 6.0, gy = v / 6.0;                                                    // 20261010 ZJH 格坐标
    const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));     // 20261010 ZJH 左上格点
    double tx = gx - ix, ty = gy - iy;                                                          // 20261010 ZJH 格内位置
    // 20261031 ZJH x 方向做 smoothstep，让格子之间过渡平滑
    tx = tx * tx * (3.0 - 2.0 * tx);
    ty = ty * ty * (3.0 - 2.0 * ty);   // 20261010 ZJH smoothstep
    // 20261031 ZJH 四个格点的值按格内位置双线性插值
    return (fnHash(ix, iy) * (1.0 - tx) + fnHash(ix + 1, iy) * tx) * (1.0 - ty) + (fnHash(ix, iy + 1) * (1.0 - tx) + fnHash(ix + 1, iy + 1) * tx) * ty;
}

// 20261010 ZJH 一个 Mark 的形状与明暗（局部坐标，像素）
struct MarkShape {
    bool    bFrame = false;   // 方框（目标）/ 方块（对象）
    double  dOuter = 0.0;     // 外边长
    double  dInner = 0.0;     // 方框内孔边长
    quint32 nSeed = 1;        // 纹理种子
    // 20261031 ZJH 局部点在不在 Mark 的形状里（方块看外框，方框还要挖掉内孔）
    bool inside(double lx, double ly) const {
        const double h = dOuter / 2.0;   // 20261010 ZJH 半边长
        if (std::fabs(lx) > h || std::fabs(ly) > h) return false;   // 20261010 ZJH 外框以外
        if (!bFrame) return true;                                    // 20261010 ZJH 方块：外框以内都是
        const double hi = dInner / 2.0;                              // 20261010 ZJH 内孔半边长
        return !(std::fabs(lx) < hi && std::fabs(ly) < hi);          // 20261010 ZJH 方框：挖掉内孔
    }
    // 20261031 ZJH 局部点的灰度：方框亮底加纹理，方块外圈纯亮、里面纹理
    double shade(double lx, double ly) const {
        if (bFrame) return 200.0 + 45.0 * smoothTexture(lx + 500.0, ly + 500.0, nSeed);   // 20261010 ZJH 方框：亮底 + 纹理
        const double h = dOuter / 2.0 - 8.0;   // 20261010 ZJH 方块：外圈 8 px 纯亮、里面纹理
        if (std::fabs(lx) > h || std::fabs(ly) > h) return 205.0;  // 20261031 ZJH 方块外圈 8 px 以内：纯亮
        return 150.0 + 80.0 * smoothTexture(lx + 500.0, ly + 500.0, nSeed);               // 20261031 ZJH 方块里面：中灰加纹理
    }
};

// 20261010 ZJH 把一个 Mark 画进图：中心 vC（像素，连续坐标）、转角 dDeg；边上的像素子采样求覆盖率
void drawMark(QVector<unsigned char>* pBuf, int nW, int nH, const align::Vec2& vC, double dDeg, const MarkShape& shape) {
    const double r = -dDeg * kPi / 180.0;          // 20261010 ZJH 像素 → 局部：转 −dDeg
    const double c = std::cos(r), s = std::sin(r);                 // 20261031 ZJH 余弦与正弦一次算好
    const double dR = shape.dOuter / 2.0 * std::sqrt(2.0) + 2.0;   // 20261010 ZJH 外接圆半径（包围盒）
    const int x0 = std::max(0, static_cast<int>(std::floor(vC.dX - dR)));  // 20261031 ZJH 包围盒左边（钳到图内）
    const int x1 = std::min(nW - 1, static_cast<int>(std::ceil(vC.dX + dR)));  // 20261031 ZJH 包围盒右边（钳到图内）
    const int y0 = std::max(0, static_cast<int>(std::floor(vC.dY - dR)));      // 20261031 ZJH 包围盒上边（钳到图内）
    const int y1 = std::min(nH - 1, static_cast<int>(std::ceil(vC.dY + dR)));  // 20261031 ZJH 包围盒下边（钳到图内）
    // 20261010 ZJH 像素点 (x, y) → 局部坐标
    auto local = [&](double x, double y, double* pLx, double* pLy) {
        const double dx = x - vC.dX, dy = y - vC.dY;  // 20261031 ZJH 相对 Mark 中心的偏移
        *pLx = c * dx - s * dy;                       // 20261031 ZJH 转 −dDeg 后的局部 x
        *pLy = s * dx + c * dy;                       // 20261031 ZJH 转 −dDeg 后的局部 y
    };
    for (int y = y0; y <= y1; ++y) {                  // 20261031 ZJH 逐行扫包围盒
        for (int x = x0; x <= x1; ++x) {              // 20261031 ZJH 逐列扫包围盒
            // 20261010 ZJH 四个角同在里面或同在外面：整像素一样（Mark 的笔画都在 30 px 以上，像素里不会夹着边）
            int nIn = 0;   // 20261010 ZJH 在里面的角数
            for (int k = 0; k < 4; ++k) {             // 20261031 ZJH 看像素的四个角
                double lx = 0.0, ly = 0.0;            // 20261031 ZJH 这个角的局部坐标
                // 20261031 ZJH 第 k 个角：bit0 管左右、bit1 管上下
                local(x + ((k & 1) ? 0.5 : -0.5), y + ((k & 2) ? 0.5 : -0.5), &lx, &ly);
                if (shape.inside(lx, ly)) ++nIn;      // 20261031 ZJH 在形状里就计数
            }
            unsigned char& px = (*pBuf)[static_cast<qsizetype>(y) * nW + x];   // 20261010 ZJH 这个像素
            if (nIn == 0) continue;   // 20261010 ZJH 全在外面：不动
            if (nIn == 4) {           // 20261031 ZJH 四个角都在里面
                double lx = 0.0, ly = 0.0;    // 20261031 ZJH 像素中心的局部坐标
                local(x, y, &lx, &ly);        // 20261031 ZJH 换到局部坐标
                if (shape.inside(lx, ly)) {   // 20261010 ZJH 中心也在里面：整像素着色
                    // 20261031 ZJH 按局部坐标取灰度，钳到 0–255
                    px = static_cast<unsigned char>(std::clamp(std::lround(shape.shade(lx, ly)), 0L, 255L));
                    continue;
                }
            }
            // 20261010 ZJH 边上：8 × 8 子采样，按覆盖率混合背景与 Mark
            double dSum = 0.0;   // 20261010 ZJH Mark 部分的明暗和
            int nCover = 0;      // 20261010 ZJH 落在 Mark 里的子样本数
            for (int j = 0; j < kEdgeSamples; ++j) {  // 20261031 ZJH 子样本逐行
                for (int i = 0; i < kEdgeSamples; ++i) {  // 20261031 ZJH 子样本逐列
                    double lx = 0.0, ly = 0.0;            // 20261031 ZJH 子样本的局部坐标
                    // 20261031 ZJH 子样本在像素里均匀铺开
                    local(x - 0.5 + (i + 0.5) / kEdgeSamples, y - 0.5 + (j + 0.5) / kEdgeSamples, &lx, &ly);
                    if (!shape.inside(lx, ly)) continue;  // 20261031 ZJH 不在 Mark 里的子样本跳过
                    dSum += shape.shade(lx, ly);          // 20261031 ZJH 累加 Mark 的灰度
                    ++nCover;  // 20261031 ZJH 落在 Mark 里的子样本数加一（算覆盖率用）
                }
            }
            const double dCover = static_cast<double>(nCover) / (kEdgeSamples * kEdgeSamples);   // 20261010 ZJH 覆盖率
            const double dMark = nCover > 0 ? dSum / nCover : 0.0;                                // 20261010 ZJH Mark 平均明暗
            const double dV = (1.0 - dCover) * px + dCover * dMark;                               // 20261010 ZJH 混合
            px = static_cast<unsigned char>(std::clamp(std::lround(dV), 0L, 255L));               // 20261031 ZJH 混合后钳到 0–255 写回
        }
    }
}

// 20261010 ZJH 读一个数（缺键给缺省）
double num(const QJsonObject& o, const char* szKey, double dDef) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 取这个键
    return v.isDouble() ? v.toDouble() : dDef;           // 20261031 ZJH 是数就用，否则给缺省
}

// 20261010 ZJH 相对配方根的路径 → 绝对
QString absOf(const QString& strRoot, const QString& strPath) {
    if (strPath.isEmpty() || !QDir::isRelativePath(strPath)) return strPath;   // 20261010 ZJH 已是绝对
    return QDir::cleanPath(strRoot + QLatin1Char('/') + strPath);              // 20261031 ZJH 相对路径接在配方根后面
}

}   // namespace

// 20261031 ZJH 拷贝构造：互斥锁不能拷，走拷贝赋值逐项拷
AsmSceneRenderer::AsmSceneRenderer(const AsmSceneRenderer& o) {
    *this = o;   // 20261010 ZJH 走赋值（锁住对方再拷）
}

// 20261031 ZJH 拷贝赋值：互斥锁保护的几项在对方锁里取、在自己锁里写，其余直接拷
AsmSceneRenderer& AsmSceneRenderer::operator=(const AsmSceneRenderer& o) {
    if (this == &o) return *this;  // 20261031 ZJH 自己给自己赋值：不动
    align::Pose err;   // 20261010 ZJH 对方的放偏量（锁里取）
    { QMutexLocker lock(&o.m_mutex); err = o.m_partError; }  // 20261031 ZJH 对方锁里取放偏量
    m_vecCam = o.m_vecCam;         // 20261031 ZJH 相机
    m_vecPoint = o.m_vecPoint;     // 20261031 ZJH 点
    m_vRc0 = o.m_vRc0;             // 20261031 ZJH 轴位 0 时的旋转中心
    m_sign = o.m_sign;             // 20261031 ZJH 平台轴向
    m_strRefDir = o.m_strRefDir;   // 20261031 ZJH 参考图目录（绝对）
    m_strRefDirRel = o.m_strRefDirRel;  // 20261031 ZJH 参考图目录（相对配方根）
    m_dTargetOuterPx = o.m_dTargetOuterPx;  // 20261031 ZJH 目标方框外边长
    m_dTargetInnerPx = o.m_dTargetInnerPx;  // 20261031 ZJH 目标方框内孔边长
    m_dObjectPx = o.m_dObjectPx;            // 20261031 ZJH 对象方块边长
    m_bHasTray = o.m_bHasTray;   // 20261013 ZJH Q9c-T5 料盘几何
    m_tray = o.m_tray;      // 20261031 ZJH 料盘几何
    align::Pose trayPose;   // 20261013 ZJH 对方料的此刻位姿与抓走没有（锁里取）
    bool bHeld = false;     // 20261031 ZJH 抓走没有
    {
        QMutexLocker lockO(&o.m_mutex);  // 20261031 ZJH 锁住对方再读
        trayPose = o.m_trayPose;         // 20261031 ZJH 料此刻的位姿
        bHeld = o.m_bTrayHeld;           // 20261031 ZJH 料被抓走没有
    }
    QMutexLocker lock(&m_mutex);         // 20261031 ZJH 锁住自己再写
    m_partError = err;                   // 20261031 ZJH 放偏量
    m_trayPose = trayPose;               // 20261031 ZJH 料位姿
    m_bTrayHeld = bHeld;                 // 20261031 ZJH 抓走没有
    return *this;                        // 20261031 ZJH 交回自己
}

// 20261031 ZJH 从方案的场景段读出虚拟场景：相机、点、料盘、旋转中心、放偏量、参考图目录与 Mark 尺寸
bool AsmSceneRenderer::fromJson(const QJsonObject& scene, const QString& strRecipesRoot, const align::AxisSign& sign, AsmSceneRenderer* pOut, QString* pErr) {
    AsmSceneRenderer r;   // 20261010 ZJH 结果
    r.m_sign = sign;      // 20261031 ZJH 平台轴向取工位平台的
    for (const QJsonValue& v : scene.value(QStringLiteral("cameras")).toArray()) {  // 20261031 ZJH 逐台读相机
        const QJsonObject o = v.toObject();   // 20261010 ZJH 一台相机
        AsmSceneCamera c;                     // 20261031 ZJH 这台相机
        c.strName = o.value(QStringLiteral("name")).toString();                     // 20261031 ZJH 相机名
        c.strFolder = absOf(strRecipesRoot, o.value(QStringLiteral("folder")).toString());  // 20261031 ZJH 回放文件夹（转成绝对路径）
        c.nWidth = static_cast<int>(num(o, "width", 640));  // 20261031 ZJH 图宽，缺省 640
        c.nHeight = static_cast<int>(num(o, "height", 480));                        // 20261031 ZJH 图高，缺省 480
        c.dScale = num(o, "scale", 0.02);                   // 20261031 ZJH 像素当量，缺省 0.02 mm/px
        c.dRotDeg = num(o, "rotDeg", 0.0);                  // 20261031 ZJH 相机转角，缺省 0
        c.vCenter = align::Vec2{num(o, "centerX", 0.0), num(o, "centerY", 0.0)};    // 20261031 ZJH 视野中心
        // 20261014 ZJH Q10b-T5 安装方式不读场景（缺省固定）：组合根按装配定义 setCameraMount
        if (c.strName.isEmpty() || c.strFolder.isEmpty() || c.nWidth < 64 || c.nHeight < 64 || c.dScale <= 0.0) {
            return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景的相机「%1」定义不全（名字、文件夹、图幅、像素当量）").arg(c.strName));  // 20261031 ZJH 原因：点名哪台相机
        }
        r.m_vecCam.push_back(c);              // 20261031 ZJH 收下这台相机
    }
    for (const QJsonValue& v : scene.value(QStringLiteral("points")).toArray()) {  // 20261031 ZJH 逐个读点
        const QJsonObject o = v.toObject();   // 20261010 ZJH 一个点
        AsmScenePoint p;                      // 20261031 ZJH 这个点
        p.nPoint = static_cast<int>(num(o, "point", 0));  // 20261031 ZJH 点号
        p.strCamera = o.value(QStringLiteral("camera")).toString();  // 20261031 ZJH 看它的相机
        p.vTarget = align::Vec2{num(o, "x", 0.0), num(o, "y", 0.0)};  // 20261031 ZJH 目标 Mark 中心
        if (!r.camera(p.strCamera)) {                     // 20261031 ZJH 相机不在场景里
            // 20261031 ZJH 原因：点名点号与相机
            return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景的点 %1 用的相机「%2」不在场景里").arg(p.nPoint).arg(p.strCamera));
        }
        r.m_vecPoint.push_back(p);                        // 20261031 ZJH 收下这个点
    }
    // 20261013 ZJH Q9c-T5 料盘（可选）：相机、位姿、顶面 Mark 1–2 个
    if (scene.contains(QStringLiteral("trayParts"))) {
        const QJsonObject oTray = scene.value(QStringLiteral("trayParts")).toObject();  // 20261031 ZJH 料盘段
        AsmSceneTray t;  // 20261031 ZJH 料盘
        t.strCamera = oTray.value(QStringLiteral("camera")).toString();                 // 20261031 ZJH 料盘相机
        t.dMarkPx = num(oTray, "markPx", 60.0);   // 20261031 ZJH Mark 画多大，缺省 60 px
        // 20261031 ZJH 起始位姿，缺省原点、0 度
        t.poseStart = align::Pose{num(oTray, "x", 0.0), num(oTray, "y", 0.0), num(oTray, "deg", 0.0)};
        for (const QJsonValue& v : oTray.value(QStringLiteral("marks")).toArray()) {    // 20261031 ZJH 逐个读顶面 Mark
            const QJsonObject o = v.toObject();   // 20261013 ZJH 一个顶面 Mark（料坐标）
            t.vecMarks.push_back(align::Vec2{num(o, "x", 0.0), num(o, "y", 0.0)});      // 20261031 ZJH 收下这个 Mark 的料坐标
        }
        if (!r.camera(t.strCamera)) {             // 20261031 ZJH 料盘相机不在场景里
            // 20261031 ZJH 原因：点名料盘用的相机
            return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景的料盘用的相机「%1」不在场景里").arg(t.strCamera));
        }
        if (t.vecMarks.isEmpty() || t.vecMarks.size() > kAsmMaxPartMarks || t.dMarkPx < 8.0) {  // 20261031 ZJH Mark 个数或尺寸不合格
            // 20261031 ZJH 原因：要 1–2 个、至少 8 像素
            return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景的料盘要 1–2 个顶面 Mark、Mark 至少 8 像素"));
        }
        r.m_bHasTray = true;  // 20261031 ZJH 有料盘
        r.m_tray = t;         // 20261031 ZJH 料盘几何
        r.m_trayPose = t.poseStart;  // 20261031 ZJH 料的此刻位姿取起始位姿
    }
    // 20261013 ZJH Q9c-T5 只拾取的工位没有目标 / 对象点：点与料盘有一样就行
    if (r.m_vecCam.isEmpty() || (r.m_vecPoint.isEmpty() && !r.m_bHasTray)) {
        // 20261031 ZJH 原因：相机与点（或料盘）都要有
        return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景至少要一台相机、一个点（或一个料盘）"));
    }
    const QJsonObject oRc = scene.value(QStringLiteral("rotCenter")).toObject();  // 20261031 ZJH 旋转中心段
    r.m_vRc0 = align::Vec2{num(oRc, "x", 0.0), num(oRc, "y", 0.0)};               // 20261031 ZJH 轴位 0 时的旋转中心
    const QJsonObject oErr = scene.value(QStringLiteral("partError")).toObject();  // 20261031 ZJH 放偏量段
    r.m_partError = align::Pose{num(oErr, "x", 0.0), num(oErr, "y", 0.0), num(oErr, "d", 0.0)};  // 20261031 ZJH 这一件放偏的量
    // 20261031 ZJH 参考图目录（相对配方根），缺省 assembly/scene
    r.m_strRefDirRel = scene.value(QStringLiteral("refDir")).toString(QStringLiteral("assembly/scene"));
    r.m_strRefDir = absOf(strRecipesRoot, r.m_strRefDirRel);                       // 20261031 ZJH 参考图目录（绝对）
    r.m_dTargetOuterPx = num(scene, "targetOuterPx", 240.0);                       // 20261031 ZJH 目标方框外边长，缺省 240 px
    r.m_dTargetInnerPx = num(scene, "targetInnerPx", 180.0);                       // 20261031 ZJH 目标方框内孔边长，缺省 180 px
    r.m_dObjectPx = num(scene, "objectPx", 60.0);  // 20261031 ZJH 对象方块边长，缺省 60 px
    if (pOut) *pOut = r;  // 20261031 ZJH 写出
    return true;          // 20261031 ZJH 成功
}

// 20261031 ZJH 按名字找相机，没有返回空
const AsmSceneCamera* AsmSceneRenderer::camera(const QString& strName) const {
    for (const AsmSceneCamera& c : m_vecCam) {  // 20261031 ZJH 逐台比名字
        if (c.strName == strName) return &c;    // 20261031 ZJH 找到
    }
    return nullptr;  // 20261031 ZJH 没有
}

// 20261031 ZJH 按点号找点，没有返回空
const AsmScenePoint* AsmSceneRenderer::point(int nPoint) const {
    for (const AsmScenePoint& p : m_vecPoint) {  // 20261031 ZJH 逐个比点号
        if (p.nPoint == nPoint) return &p;       // 20261031 ZJH 找到
    }
    return nullptr;  // 20261031 ZJH 没有
}

// 20261031 ZJH 换一件：设这一件放偏的量
void AsmSceneRenderer::setPartError(const align::Pose& err) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_partError = err;             // 20261010 ZJH 换一件
}

// 20261031 ZJH 读这一件放偏的量
align::Pose AsmSceneRenderer::partError() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_partError;            // 20261031 ZJH 交回
}

// 20261031 ZJH 料坐标 p 在料位姿 w 时的世界位置：绕顶面 Mark 中心转、中心落在 (x, y)
align::Vec2 AsmSceneRenderer::trayWorld(const align::Pose& w, const align::Vec2& p) const {
    align::Vec2 c;   // 20261013 ZJH 顶面 Mark 的中心（料坐标）
    for (const align::Vec2& m : m_tray.vecMarks) c = c + m;             // 20261031 ZJH 累加各 Mark
    if (!m_tray.vecMarks.isEmpty()) c = c * (1.0 / m_tray.vecMarks.size());  // 20261031 ZJH 除以个数得中心
    return align::rotateDeg(p - c, w.dDeg) + align::Vec2{w.dX, w.dY};   // 20261013 ZJH 绕 c 转、c 落在 (x, y)
}

// 20261031 ZJH 料此刻的位姿
align::Pose AsmSceneRenderer::trayPose() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁
    return m_trayPose;            // 20261031 ZJH 交回
}

// 20261031 ZJH 料被抓走没有
bool AsmSceneRenderer::trayHeld() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁
    return m_bTrayHeld;           // 20261031 ZJH 交回
}

// 20261031 ZJH 换一颗料：放回料盘、设新位姿
void AsmSceneRenderer::setTrayPose(const align::Pose& w) {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁
    m_trayPose = w;          // 20261013 ZJH 新位姿
    m_bTrayHeld = false;     // 20261013 ZJH 放回料盘
}

// 20261031 ZJH 平台在轴位 a 抓走料：放偏量换成抓到手里的偏差，料从料盘上消失
bool AsmSceneRenderer::graspTray(const align::Axis3& a, QString* pErr) {
    if (!m_bHasTray) return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景没有料盘"));  // 20261031 ZJH 没有料盘：抓不了
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁
    if (m_bTrayHeld) return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "料已经被抓走了：先换一颗料"));  // 20261031 ZJH 已经抓走：抓不了
    // 20261013 ZJH H0 = F(a)⁻¹ ∘ W：料坐标 → 轴位 0 时平台上的位置。F(a)(x0) = rc(a) + R(s_D·a_d)(x0 − rc0)，rc(a) = rc0 + s⊙a
    const double dTurn = m_sign.nD * a.dD;                                                  // 20261013 ZJH 平台转的角
    const align::Vec2 vRc = m_vRc0 + align::Vec2{m_sign.nX * a.dX, m_sign.nY * a.dY};       // 20261013 ZJH 此刻旋转中心
    const align::Vec2 vH0 = align::rotateDeg(trayWorld(m_trayPose, m_vRc0) - vRc, -dTurn) + m_vRc0;   // 20261013 ZJH H0(rc0)
    m_partError = align::Pose{vH0.dX - m_vRc0.dX, vH0.dY - m_vRc0.dY, m_trayPose.dDeg - dTurn};     // 20261013 ZJH e.xy = H0(rc0) − rc0，e.d = 料角 − s_D·a_d
    m_bTrayHeld = true;   // 20261013 ZJH 料从料盘上消失
    return true;          // 20261031 ZJH 抓成
}

// 20261031 ZJH 料第 nMark 个顶面 Mark 此刻的世界位置
align::Vec2 AsmSceneRenderer::trayMarkWorld(int nMark) const {
    if (nMark < 1 || nMark > m_tray.vecMarks.size()) return align::Vec2{};  // 20261031 ZJH 序号越界：给原点
    return trayWorld(trayPose(), m_tray.vecMarks.at(nMark - 1));            // 20261031 ZJH 按此刻位姿换到世界
}

// 20261031 ZJH 料此刻的角度
double AsmSceneRenderer::trayMarkDeg() const { return trayPose().dDeg; }

// 20261031 ZJH 料 Mark 参考图里的外接框（含 4 px 余量）
QRectF AsmSceneRenderer::trayMarkRect(int nMark) const {
    const AsmSceneCamera* c = camera(m_tray.strCamera);                    // 20261031 ZJH 料盘相机
    if (!c || nMark < 1 || nMark > m_tray.vecMarks.size()) return QRectF();  // 20261031 ZJH 没有相机或序号越界：空框
    const align::Vec2 vC = trayMarkCenterPx(nMark);                        // 20261031 ZJH 参考图里 Mark 的中心
    const double r = (m_tray.poseStart.dDeg - c->dRotDeg) * kPi / 180.0;   // 20261013 ZJH 参考图里 Mark 转的角
    const double h = m_tray.dMarkPx / 2.0 * (std::fabs(std::cos(r)) + std::fabs(std::sin(r))) + 4.0;   // 20261013 ZJH 半宽 + 4 px 余量
    return QRectF(vC.dX - h, vC.dY - h, 2.0 * h, 2.0 * h);                 // 20261031 ZJH 以中心为心的正方形
}

// 20261031 ZJH 料 Mark 参考图里的中心（按起始位姿）
align::Vec2 AsmSceneRenderer::trayMarkCenterPx(int nMark) const {
    const AsmSceneCamera* c = camera(m_tray.strCamera);  // 20261031 ZJH 料盘相机
    if (!c || nMark < 1 || nMark > m_tray.vecMarks.size()) return align::Vec2{};           // 20261031 ZJH 没有相机或序号越界：给原点
    return worldToPixel(*c, trayWorld(m_tray.poseStart, m_tray.vecMarks.at(nMark - 1)));   // 20261013 ZJH 起始位姿
}

// 20261031 ZJH 料 Mark 参考图相对配方根的路径
QString AsmSceneRenderer::trayRefImageRel(int nMark) const { return m_strRefDirRel + QStringLiteral("/ref_tray_%1.png").arg(nMark); }

// 20261031 ZJH 料 Mark 参考图的绝对路径
QString AsmSceneRenderer::trayRefImagePath(int nMark) const { return m_strRefDir + QStringLiteral("/ref_tray_%1.png").arg(nMark); }

// 20261031 ZJH 对象 Mark 在轴位 a 时的世界位置
align::Vec2 AsmSceneRenderer::objectWorld(int nPoint, const align::Axis3& a) const {
    const AsmScenePoint* p = point(nPoint);   // 20261010 ZJH 这个点
    if (!p) return align::Vec2{};             // 20261031 ZJH 没有这个点：给原点
    const align::Pose e = partError();        // 20261010 ZJH 这一件放偏的量
    const align::Vec2 o0 = align::rotateDeg(p->vTarget - m_vRc0, e.dDeg) + m_vRc0 + align::Vec2{e.dX, e.dY};   // 20261010 ZJH 轴位 0 时的对象
    const align::Vec2 rc = m_vRc0 + align::Vec2{m_sign.nX * a.dX, m_sign.nY * a.dY};                         // 20261010 ZJH 当前旋转中心
    return rc + align::rotateDeg(o0 - m_vRc0, m_sign.nD * a.dD);  // 20261031 ZJH 绕当前旋转中心转平台的角
}

// 20261031 ZJH 对象 Mark 在轴位 a 时的世界角度
double AsmSceneRenderer::objectDeg(int nPoint, const align::Axis3& a) const {
    Q_UNUSED(nPoint);  // 20261031 ZJH 每个点同一个角，点号用不到
    return partError().dDeg + m_sign.nD * a.dD;   // 20261010 ZJH 放偏的角 + 平台转的角
}

// 20261031 ZJH 轴位 0 时世界点在相机里的像素
align::Vec2 AsmSceneRenderer::worldToPixel(const AsmSceneCamera& cam, const align::Vec2& w) const {
    return worldToPixelAt(cam, w, align::Axis3{});   // 20261014 ZJH Q10b-T5 轴位 0（固定相机与轴位无关）
}

// 20261031 ZJH 相机此刻跟着轴转了多少度
double AsmSceneRenderer::camTurnDeg(const AsmSceneCamera& cam, const align::Axis3& a) const {
    return cam.eMount == AsmMount::FollowRot ? m_sign.nD * a.dD : 0.0;   // 20261014 ZJH 眼在手上跟着 D 转，其余不转
}

// 20261031 ZJH 轴位 a 时世界点在相机里的像素（随动相机的视野跟着轴走）
align::Vec2 AsmSceneRenderer::worldToPixelAt(const AsmSceneCamera& cam, const align::Vec2& w, const align::Axis3& a) const {
    align::Vec2 vCenter = cam.vCenter;   // 20261014 ZJH Q10b-T5 此刻的视野中心（固定：不动）
    if (cam.eMount != AsmMount::Fixed) {  // 20261031 ZJH 随动相机
        // 20261014 ZJH 随动：随旋转中心平移，眼在手上再绕它转
        const align::Vec2 vRc = m_vRc0 + align::Vec2{m_sign.nX * a.dX, m_sign.nY * a.dY};   // 20261014 ZJH 此刻的旋转中心
        vCenter = vRc + align::rotateDeg(cam.vCenter - m_vRc0, camTurnDeg(cam, a));         // 20261031 ZJH 视野中心随旋转中心平移，眼在手上再绕它转
    }
    const align::Vec2 d = align::rotateDeg(w - vCenter, -(cam.dRotDeg + camTurnDeg(cam, a)));   // 20261010 ZJH 世界偏移转进相机
    // 20261031 ZJH 相机坐标除以像素当量，加图心
    return align::Vec2{cam.nWidth / 2.0 + d.dX / cam.dScale, cam.nHeight / 2.0 + d.dY / cam.dScale};
}

// 20261031 ZJH 设一台相机的安装方式
bool AsmSceneRenderer::setCameraMount(const QString& strCamera, AsmMount eMount) {
    for (AsmSceneCamera& c : m_vecCam) {        // 20261031 ZJH 逐台找
        if (c.strName != strCamera) continue;   // 20261014 ZJH 别的相机
        c.eMount = eMount;                      // 20261014 ZJH 设上
        return true;                            // 20261014 ZJH 找到
    }
    return false;   // 20261014 ZJH 不在场景里
}

// 20261031 ZJH 各点对象与目标的最大偏差（mm），可带出最大角度
double AsmSceneRenderer::residualMm(const align::Axis3& a, double* pMaxDeg) const {
    double dMm = 0.0, dDeg = 0.0;   // 20261010 ZJH 各点里最大的
    for (const AsmScenePoint& p : m_vecPoint) {  // 20261031 ZJH 逐个点算
        const align::Vec2 d = objectWorld(p.nPoint, a) - p.vTarget;  // 20261031 ZJH 对象减目标
        dMm = std::max(dMm, std::hypot(d.dX, d.dY));                 // 20261031 ZJH 取最大的距离
        dDeg = std::max(dDeg, std::fabs(objectDeg(p.nPoint, a)));    // 20261031 ZJH 取最大的角度
    }
    if (pMaxDeg) *pMaxDeg = dDeg;  // 20261031 ZJH 调用方要角度才写
    return dMm;                    // 20261031 ZJH 交回最大距离
}

// 20261031 ZJH 场景的真标定：按相机模型算 H、m、B、Q、φ
bool AsmSceneRenderer::trueCalib(const QString& strCamera, const align::Axis3& q, align::CalibInfo* pOut) const {
    const AsmSceneCamera* c = camera(strCamera);   // 20261010 ZJH 相机
    if (!c) return false;  // 20261031 ZJH 不在场景里
    const double dTurnQ = camTurnDeg(*c, q);      // 20261014 ZJH Q10b-T5 眼在手上：标定那一刻相机已转的角（其余 0）
    const double r = (c->dRotDeg + dTurnQ) * kPi / 180.0;     // 20261010 ZJH 相机转角（弧度）
    align::CalibInfo info;                        // 20261031 ZJH 标定信息
    // 20261031 ZJH H = 像素当量乘转角旋转
    info.h.arrH = {c->dScale * std::cos(r), -c->dScale * std::sin(r), 0.0, c->dScale * std::sin(r), c->dScale * std::cos(r), 0.0, 0.0, 0.0, 1.0};
    info.vBenchImage = align::Vec2{c->nWidth / 2.0, c->nHeight / 2.0};                             // 20261010 ZJH m = 图心
    // 20261010 ZJH B = 视野中心 − 旋转中心；20261014 ZJH Q10b-T5 随动 = 轴位 0 的偏置（眼在手上再转到标定那一刻）
    info.vBenchPlatform = c->eMount == AsmMount::Fixed ? c->vCenter - (m_vRc0 + align::Vec2{m_sign.nX * q.dX, m_sign.nY * q.dY})
                                                       : align::rotateDeg(c->vCenter - m_vRc0, dTurnQ);
    info.axisBench = q;                                                                              // 20261010 ZJH Q
    info.dImageToPlatformDeg = c->dRotDeg + dTurnQ;                                                  // 20261010 ZJH φ
    info.bValid = true;  // 20261031 ZJH 有效
    if (pOut) *pOut = info;  // 20261031 ZJH 写出
    return true;             // 20261031 ZJH 成功
}

// 20261031 ZJH 参考图里 Mark 的外接框（含 4 px 余量）
QRectF AsmSceneRenderer::markRect(int nPoint, bool bTarget) const {
    const AsmScenePoint* p = point(nPoint);                // 20261031 ZJH 这个点
    const AsmSceneCamera* c = p ? camera(p->strCamera) : nullptr;  // 20261031 ZJH 看它的相机
    if (!c) return QRectF();  // 20261031 ZJH 没有：空框
    const align::Vec2 vC = worldToPixel(*c, p->vTarget);   // 20261010 ZJH 对好时的中心
    const double r = c->dRotDeg * kPi / 180.0;              // 20261010 ZJH 图里 Mark 转了 −rot：外接框按转后的算
    const double dSize = bTarget ? m_dTargetOuterPx : m_dObjectPx;  // 20261031 ZJH 方框按外边长，方块按方块边长
    const double h = dSize / 2.0 * (std::fabs(std::cos(r)) + std::fabs(std::sin(r))) + 4.0;   // 20261010 ZJH 半宽 + 4 px 余量
    return QRectF(vC.dX - h, vC.dY - h, 2.0 * h, 2.0 * h);          // 20261031 ZJH 以中心为心的正方形
}

// 20261031 ZJH 参考图里 Mark 的中心（对好时目标与对象同心）
align::Vec2 AsmSceneRenderer::markCenterPx(int nPoint, bool bTarget) const {
    Q_UNUSED(bTarget);   // 20261010 ZJH 对好时目标与对象同心
    const AsmScenePoint* p = point(nPoint);  // 20261031 ZJH 这个点
    const AsmSceneCamera* c = p ? camera(p->strCamera) : nullptr;  // 20261031 ZJH 看它的相机
    return c ? worldToPixel(*c, p->vTarget) : align::Vec2{};       // 20261031 ZJH 没有：给原点
}

// 20261031 ZJH 参考图相对配方根的路径（目标、对象各一张）
QString AsmSceneRenderer::refImageRel(int nPoint, bool bTarget) const {
    return m_strRefDirRel + (bTarget ? QStringLiteral("/ref_target_%1.png") : QStringLiteral("/ref_object_%1.png")).arg(nPoint);  // 20261031 ZJH 拼出相对路径
}

// 20261031 ZJH 参考图的绝对路径
QString AsmSceneRenderer::refImagePath(int nPoint, bool bTarget) const {
    return m_strRefDir + (bTarget ? QStringLiteral("/ref_target_%1.png") : QStringLiteral("/ref_object_%1.png")).arg(nPoint);  // 20261031 ZJH 拼出绝对路径
}

// 20261031 ZJH 把灰度缓冲写成 PNG：先写临时文件再改名换上
bool AsmSceneRenderer::writePng(const QVector<unsigned char>& buf, int nW, int nH, const QString& strPath, QString* pErr) const {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261010 ZJH 目录
    // 20261010 ZJH 临时文件放在上一级目录：相机文件夹在打开时扫一遍文件，夹里多出临时文件会被当成一帧
    const QFileInfo fi(strPath);   // 20261010 ZJH 目标文件
    // 20261031 ZJH 临时文件名：上一级目录里，带相机文件夹名
    const QString strTmp = QDir::cleanPath(fi.absolutePath() + QStringLiteral("/../.") + QFileInfo(fi.absolutePath()).fileName() + QLatin1Char('_')
                                           + fi.fileName() + QStringLiteral(".tmp.png"));   // 20261010 ZJH 名字带相机文件夹名：几台相机的临时文件不撞
    try {  // 20261031 ZJH HALCON 出错会抛异常，下面接
        HalconCpp::HImage img;  // 20261031 ZJH 单通道 8 位图
        img.GenImage1("byte", nW, nH, const_cast<unsigned char*>(buf.constData()));   // 20261010 ZJH 拷贝一份进 HALCON
        img.WriteImage("png", 0, QDir::toNativeSeparators(strTmp).toUtf8().constData());  // 20261031 ZJH 写成 PNG
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH 写图失败
        // 20261031 ZJH 原因：带 HALCON 原文
        return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景写图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    // 20261010 ZJH 换上：先删旧的再改名（模拟相机只在触发时读，拍照总在平台到位之后，不会撞上）；删不掉重试几次
    for (int k = 0; k < 20; ++k) {
        if (QFile::exists(strPath)) QFile::remove(strPath);  // 20261031 ZJH 旧的还在就先删
        if (QFile::rename(strTmp, strPath)) return true;     // 20261031 ZJH 改名成功：换上了
        QThread::msleep(5);  // 20261031 ZJH 删不掉或改名失败：等一下再试
    }
    QFile::remove(strTmp);   // 20261031 ZJH 试满还没换上：删掉临时文件
    // 20261031 ZJH 原因：换图失败
    return fail(pErr, QCoreApplication::translate("AsmSceneRenderer", "虚拟场景换图失败：%1").arg(strPath));
}

// 20261031 ZJH 写参考图：每个点目标、对象各一张，料盘每个顶面 Mark 一张
bool AsmSceneRenderer::writeReferences(QString* pErr) const {
    for (const AsmScenePoint& p : m_vecPoint) {          // 20261031 ZJH 逐个点
        const AsmSceneCamera* c = camera(p.strCamera);   // 20261010 ZJH 相机
        const align::Vec2 vC = worldToPixel(*c, p.vTarget);   // 20261010 ZJH 对好时的中心
        for (bool bTarget : {true, false}) {                  // 20261031 ZJH 目标、对象各画一张
            QVector<unsigned char> buf(c->nWidth * c->nHeight, kBackground);   // 20261010 ZJH 只画一个 Mark
            MarkShape s;  // 20261031 ZJH 这一张的 Mark
            s.bFrame = bTarget;  // 20261031 ZJH 目标画方框，对象画方块
            s.dOuter = bTarget ? m_dTargetOuterPx : m_dObjectPx;         // 20261031 ZJH 外边长
            s.dInner = m_dTargetInnerPx;  // 20261031 ZJH 方框内孔边长
            // 20261031 ZJH 纹理种子：目标与对象各一段，按点号区分
            s.nSeed = static_cast<quint32>((bTarget ? 1000 : 2000) + p.nPoint);
            drawMark(&buf, c->nWidth, c->nHeight, vC, -c->dRotDeg, s);   // 20261010 ZJH 对好时两者都转 −rot（世界角 0）
            if (!writePng(buf, c->nWidth, c->nHeight, refImagePath(p.nPoint, bTarget), pErr)) return false;  // 20261031 ZJH 写成参考图，失败就停
        }
    }
    // 20261013 ZJH Q9c-T5 料盘：每个顶面 Mark 一张（起始位姿）
    if (m_bHasTray) {
        const AsmSceneCamera* c = camera(m_tray.strCamera);  // 20261031 ZJH 料盘相机
        for (int k = 1; k <= m_tray.vecMarks.size(); ++k) {  // 20261031 ZJH 逐个顶面 Mark
            QVector<unsigned char> buf(c->nWidth * c->nHeight, kBackground);  // 20261031 ZJH 只画这一个 Mark
            MarkShape s;  // 20261031 ZJH 这颗料的 Mark
            s.dOuter = m_tray.dMarkPx;                       // 20261031 ZJH Mark 边长
            s.nSeed = static_cast<quint32>(3000 + k);        // 20261031 ZJH 纹理种子：料盘一段，按序号区分
            // 20261031 ZJH 按起始位姿画在参考图里
            drawMark(&buf, c->nWidth, c->nHeight, trayMarkCenterPx(k), m_tray.poseStart.dDeg - c->dRotDeg, s);
            if (!writePng(buf, c->nWidth, c->nHeight, trayRefImagePath(k), pErr)) return false;  // 20261031 ZJH 写成参考图，失败就停
        }
    }
    return true;  // 20261031 ZJH 全部写成
}

// 20261031 ZJH 按平台轴位给每台相机画一帧：目标方框、对象方块、料盘里的料
bool AsmSceneRenderer::renderAt(const align::Axis3& axis, QString* pErr) const {
    for (const AsmSceneCamera& c : m_vecCam) {        // 20261031 ZJH 逐台相机
        QVector<unsigned char> buf(c.nWidth * c.nHeight, kBackground);   // 20261010 ZJH 这台相机的图
        for (const AsmScenePoint& p : m_vecPoint) {   // 20261031 ZJH 逐个点
            if (p.strCamera != c.strName) continue;   // 20261010 ZJH 别的相机看的点
            MarkShape frame;   // 20261010 ZJH 目标方框：固定在世界
            frame.bFrame = true;                      // 20261031 ZJH 方框
            frame.dOuter = m_dTargetOuterPx;          // 20261031 ZJH 外边长
            frame.dInner = m_dTargetInnerPx;          // 20261031 ZJH 内孔边长
            frame.nSeed = static_cast<quint32>(1000 + p.nPoint);  // 20261031 ZJH 纹理种子同参考图
            // 20261014 ZJH Q10b-T5 随动相机按此刻轴位看（眼在手上图里再多转 −θc）
            drawMark(&buf, c.nWidth, c.nHeight, worldToPixelAt(c, p.vTarget, axis), -c.dRotDeg - camTurnDeg(c, axis), frame);
            MarkShape dot;     // 20261010 ZJH 对象方块：随平台
            dot.dOuter = m_dObjectPx;  // 20261031 ZJH 方块边长
            dot.nSeed = static_cast<quint32>(2000 + p.nPoint);  // 20261031 ZJH 纹理种子同参考图
            // 20261031 ZJH 对象方块：按轴位换到像素，角度扣掉相机转角
            drawMark(&buf, c.nWidth, c.nHeight, worldToPixelAt(c, objectWorld(p.nPoint, axis), axis), objectDeg(p.nPoint, axis) - c.dRotDeg - camTurnDeg(c, axis), dot);
        }
        // 20261013 ZJH Q9c-T5 料盘相机：料还在料盘里就画顶面 Mark（固定在世界里，与平台无关）
        if (m_bHasTray && m_tray.strCamera == c.strName && !trayHeld()) {
            const align::Pose w = trayPose();  // 20261031 ZJH 料此刻的位姿
            for (int k = 1; k <= m_tray.vecMarks.size(); ++k) {  // 20261031 ZJH 逐个顶面 Mark
                MarkShape s;                   // 20261031 ZJH 这颗料的 Mark
                s.dOuter = m_tray.dMarkPx;     // 20261031 ZJH Mark 边长
                s.nSeed = static_cast<quint32>(3000 + k);        // 20261031 ZJH 纹理种子同参考图
                // 20261031 ZJH 按料此刻的位姿画
                drawMark(&buf, c.nWidth, c.nHeight, worldToPixelAt(c, trayWorld(w, m_tray.vecMarks.at(k - 1)), axis), w.dDeg - c.dRotDeg - camTurnDeg(c, axis), s);
            }
        }
        // 20261031 ZJH 写成这台相机的 frame.png，失败就停
        if (!writePng(buf, c.nWidth, c.nHeight, c.strFolder + QStringLiteral("/frame.png"), pErr)) return false;
    }
    return true;  // 20261031 ZJH 全部画完
}

}   // namespace quartz::assembly
