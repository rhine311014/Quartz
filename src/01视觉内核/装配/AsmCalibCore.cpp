// 20261011 ZJH Q2a-T5 装配标定的纯函数（见头文件；设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4）
#include "AsmCalibCore.h"
#include "AlignHomography.h"   // align::homographyMaxError：逐点残差
#include <QCoreApplication>    // QCoreApplication::translate
#include <QCryptographicHash>  // 20261026 ZJH P2-f2b：标定指纹
#include <QJsonDocument>       // 20261026 ZJH P2-f2b：平台段写成文字
#include <QJsonObject>
#include <QStringList>
#include <algorithm>           // std::min
#include <cmath>               // std::atan2 / std::isfinite / std::hypot

namespace quartz::assembly {

// 20261031 ZJH 某台相机的标定指纹：相机名、安装方式、平台段与标定方式拼起来取 MD5，改了任一项旧标定就作废
QString asmCalibFingerprint(const AssemblyDef& def, const QString& strCamera) {
    // 20261026 ZJH 平台段（与存盘同一份写法）。评审重要 1：去掉只做范围 / 一致性检查、不进 H 与旋转中心的门限（UVW 允许转角 / 四轴门限、
    // 机械手工作范围）——调这些门限不作废标定
    QJsonObject oPlat = def.toJson().value(QStringLiteral("platform")).toObject();
    for (const char* szKey : {"maxDeg", "agreeMm", "rMin", "rMax"}) oPlat.remove(QLatin1String(szKey));  // 20261031 ZJH 去掉这几个只管门限的键
    // 20261031 ZJH 依次拼相机名、安装方式、平台段文字与标定方式，中间用竖线隔开
    const QByteArray ba = (strCamera + QLatin1Char('|') + asmMountKey(asmCameraMount(def, strCamera)) + QLatin1Char('|')
                           + QString::fromUtf8(QJsonDocument(oPlat).toJson(QJsonDocument::Compact)) + QLatin1Char('|') + def.strCalibMethod)
                              .toUtf8();   // 20261026 ZJH 拼起来
    return QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Md5).toHex().left(16));   // 20261026 ZJH 前 16 位够认
}

// 20261031 ZJH 方案里每台相机各自的标定指纹，键为相机名
QHash<QString, QString> asmCalibFingerprints(const AssemblyDef& def) {
    QHash<QString, QString> map;   // 20261026 ZJH 交回
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 逐个拍照位置
        if (!map.contains(p.strCamera)) map.insert(p.strCamera, asmCalibFingerprint(def, p.strCamera));   // 20261026 ZJH 每台相机一次
    }
    return map;  // 20261031 ZJH 返回相机名到指纹的表
}

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261011 ZJH π
// 20261011 ZJH 九宫格 9 个点的步长符号：与对位库 calibrateNinePoint 的拟合点对同序（基、(+,+)、(+,0)、(+,−)、(0,−)、(−,−)、(−,0)、(−,+)、(0,+)）
constexpr int kGrid[align::kCalibFitPointCount][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};

// 20261011 ZJH 报错：写原因、返回错误码
AsmErr fail(QString* pWhy, AsmErr eErr, const QString& strWhy) {
    if (pWhy) *pWhy = strWhy;   // 20261011 ZJH 写出原因
    return eErr;                // 20261011 ZJH 交回错误码
}

// 20261014 ZJH Q10b-T4 一台相机标定来源在位置表里的下标（-1 = 没有；裁定 Q10b-R4）：
//   固定：标定点 > 点号最小的对象位置（Mark 随平台走、相机不动）；
//   随动 / 眼在手上：标定点 > 点号最小的目标位置 > 点号最小的料位置（世界里固定的 Mark，相机被带着看它）
int calibSourceIndex(const AssemblyDef& def, const QString& strCam) {
    int nCalib = -1;   // 20261014 ZJH 标定点（至多一个，validate 保证；多了取表里第一个）
    int nObj = -1;     // 20261014 ZJH 点号最小的对象位置
    int nTar = -1;     // 20261014 ZJH 点号最小的目标位置
    int nPart = -1;    // 20261014 ZJH 点号最小的料位置
    // 20261014 ZJH 记一种用途里点号最小的那个
    auto keepMin = [&def](int* pnBest, int i) {
        if (*pnBest < 0 || def.vecPositions.at(i).nPoint < def.vecPositions.at(*pnBest).nPoint) *pnBest = i;  // 20261031 ZJH i 的点号更小就换成 i
    };
    for (int i = 0; i < def.vecPositions.size(); ++i) {  // 20261031 ZJH 逐个拍照位置，边界为位置数
        const AsmPosition& p = def.vecPositions.at(i);   // 20261014 ZJH 这一行
        if (p.strCamera != strCam) continue;             // 20261014 ZJH 别的相机
        // 20261014 ZJH 按用途分（枚举 switch 不写 default）
        switch (p.eRole) {
        case AsmRole::Calib:  // 20261031 ZJH 标定点
            if (nCalib < 0) nCalib = i;                      // 20261031 ZJH 只取表里第一个
            break;
        case AsmRole::Object: keepMin(&nObj, i); break;      // 20261031 ZJH 对象位置
        case AsmRole::TargetRef: keepMin(&nObj, i); break;   // 20261026 ZJH P2-g1 目标+对象（只许固定）：拍的就是对象 Mark
        case AsmRole::Target: keepMin(&nTar, i); break;      // 20261031 ZJH 目标位置
        case AsmRole::Part: keepMin(&nPart, i); break;       // 20261031 ZJH 料位置
        }
    }
    if (nCalib >= 0) return nCalib;   // 20261014 ZJH 有标定点用标定点（用户专门加的，意图明确）
    if (asmCameraMount(def, strCam) == AsmMount::Fixed) return nObj;   // 20261014 ZJH 固定：对象位置
    return nTar >= 0 ? nTar : nPart;  // 20261014 ZJH 随动：世界里固定的——目标，其次料
}

// 20261014 ZJH Q10b-T4 随 XY 的相机 D± 的来源：点号最小的对象位置（随平台走的 Mark；-1 = 没有）
int calibSourceDIndex(const AssemblyDef& def, const QString& strCam) {
    int nObj = -1;   // 20261014 ZJH 结果
    for (int i = 0; i < def.vecPositions.size(); ++i) {  // 20261031 ZJH 逐个拍照位置
        const AsmPosition& p = def.vecPositions.at(i);   // 20261014 ZJH 这一行
        if (p.strCamera != strCam || p.eRole != AsmRole::Object) continue;   // 20261014 ZJH 只看这台相机的对象位置
        if (nObj < 0 || p.nPoint < def.vecPositions.at(nObj).nPoint) nObj = i;  // 20261031 ZJH 点号更小就换成它
    }
    return nObj;   // 20261014 ZJH 交回
}

// 20261011 ZJH 对位库状态 → 一句话（标定口径）
QString statusWord(align::AlignStatus e) {
    // 20261011 ZJH 枚举 switch 不写 default（漏枚举值由 /w44062 报出来）
    switch (e) {
    case align::AlignStatus::Ok: return QCoreApplication::translate("AsmCalibCore", "成功");  // 20261031 ZJH 成功
    case align::AlignStatus::NotSupported: return QCoreApplication::translate("AsmCalibCore", "平台或相机安装方式不支持");  // 20261031 ZJH 平台或安装方式不支持
    case align::AlignStatus::InvalidArgument: return QCoreApplication::translate("AsmCalibCore", "参数不合法");      // 20261031 ZJH 参数不合法
    case align::AlignStatus::NotEnoughPoints: return QCoreApplication::translate("AsmCalibCore", "像点不够");       // 20261031 ZJH 像点不够
    case align::AlignStatus::Singular: return QCoreApplication::translate("AsmCalibCore", "求不出（像点重合或平台没动？）");   // 20261031 ZJH 求不出
    case align::AlignStatus::CalibInvalid: return QCoreApplication::translate("AsmCalibCore", "标定无效");          // 20261031 ZJH 标定无效
    case align::AlignStatus::NonFinite: return QCoreApplication::translate("AsmCalibCore", "出现非有限数");           // 20261031 ZJH 出现非有限数
    case align::AlignStatus::OutOfRange: return QCoreApplication::translate("AsmCalibCore", "数值越界");                  // 20261031 ZJH 数值越界
    case align::AlignStatus::NoSolution: return QCoreApplication::translate("AsmCalibCore", "平台正解无解（轴读数与机构参数对不上）");   // 20261011 ZJH Q4
    case align::AlignStatus::Inconsistent: return QCoreApplication::translate("AsmCalibCore", "四轴读数互相矛盾");                   // 20261011 ZJH Q4
    }
    return QString::number(static_cast<int>(e));   // 20261011 ZJH 越界整数：原样给数字
}

// 20261011 ZJH H 左上 2×2 的行列式
double det2(const align::Homography& h) {
    return h.arrH[0] * h.arrH[4] - h.arrH[1] * h.arrH[3];   // 20261011 ZJH a·d − b·c
}

// 20261012 ZJH Q9b-T1 读回的平台平移 s⊙(a − a0)（XY，mm）
align::Vec2 platDelta(const align::AxisSign& sign, const align::Axis3& a, const align::Axis3& a0) {
    return align::Vec2{sign.nX * (a.dX - a0.dX), sign.nY * (a.dY - a0.dY)};   // 20261012 ZJH 乘轴向
}

// 20261012 ZJH Q9b-T1 读回的平台转角 s_D·(a.D − a0.D)（度；只对 D 轴直接驱动成立）
double platDeg(const align::AxisSign& sign, const align::Axis3& a, const align::Axis3& a0) {
    return sign.nD * (a.dD - a0.dD);   // 20261012 ZJH 乘轴向
}

// 20261012 ZJH Q9b-T1 读回口径的一次求精（裁定 Q9b-R9）：±θr 两步各用读回的转角与平移残量直接解 B（相对第 0 步的基准轴位、基准像 m0），
// 取平均；求精增量记新旧 B 之差。命令口径的增量公式假设平台走到了，读回已知真实转角与平移，一步就是解
AsmErr refineMeasured(const AsmCalibCamWalk& walk, int k, const align::AxisSign& sign, align::CalibInfo* pInfo, QString* pWhy) {
    const QString& strCam = walk.strCamera;          // 20261012 ZJH 相机名（报错点名）
    const std::size_t nK = static_cast<std::size_t>(k);   // 20261012 ZJH 第几次求精（0 起）
    // 20261012 ZJH 这一次要有 ±θr 两步的像点与读回轴位
    if (nK >= walk.vecRefine.size() || nK >= walk.vecRefineAxes.size() || walk.vecRefine.at(nK).size() < 2 || walk.vecRefineAxes.at(nK).size() < 2) {
        // 20261031 ZJH 报出相机名与第几次求精
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」第 %2 次求精没有读回轴位（读回口径要每一步的轴位）").arg(strCam).arg(k + 1));
    }
    const align::Axis3& a0 = walk.vecAxes.at(0);   // 20261012 ZJH 第 0 步读回（基准）
    align::Vec2 arrB[2];                            // 20261012 ZJH +θr、−θr 各解出的 B
    for (int i = 0; i < 2; ++i) {                   // 20261012 ZJH 第 3 步回基准不用
        const align::Axis3& a = walk.vecRefineAxes.at(nK).at(static_cast<std::size_t>(i));   // 20261012 ZJH 这一步读回的轴位
        const align::AlignStatus e = align::calcBenchMarkPlatformPosShifted(pInfo->vBenchImage, walk.vecRefine.at(nK).at(static_cast<std::size_t>(i)),  // 20261031 ZJH 用读回的转角与平移解出这一步的 B
                                                                           platDeg(sign, a, a0), platDelta(sign, a, a0), pInfo->h, pInfo->vBenchImage, &arrB[i]);
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 这一步解不出
            // 20261031 ZJH 报出相机名、第几次求精与失败原因
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」第 %2 次求精失败（%3）").arg(strCam).arg(k + 1).arg(statusWord(e)));
        }
    }
    const align::Vec2 vNew = (arrB[0] + arrB[1]) * 0.5;   // 20261012 ZJH 两解的平均
    pInfo->vRefineOffset = vNew - pInfo->vBenchPlatform;  // 20261012 ZJH 求精增量 = 新旧 B 之差
    pInfo->vBenchPlatform = vNew;                         // 20261012 ZJH 换上新 B
    return AsmErr::None;                                  // 20261012 ZJH 成功
}

}   // namespace

// 20261031 ZJH 由单应矩阵左上 2×2 求图像到平台的夹角与是否带镜像，退化时返回假
bool asmPhiFromH(const align::Homography& h, AsmPhi* pOut) {
    const double a = h.arrH[0], b = h.arrH[1], c = h.arrH[3], d = h.arrH[4];   // 20261011 ZJH 左上 2×2
    // 20261011 ZJH 非有限：报不出
    if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c) || !std::isfinite(d)) return false;
    const double dNorm2 = a * a + b * b + c * c + d * d;   // 20261011 ZJH 尺度（判退化用相对阈值）
    const double dDet = a * d - b * c;                     // 20261011 ZJH 行列式
    // 20261011 ZJH 全零或秩 1：没有旋转可言
    if (!(dNorm2 > 0.0) || std::fabs(dDet) <= 1e-12 * dNorm2) return false;
    AsmPhi phi;                        // 20261011 ZJH 结果
    phi.bMirror = dDet < 0.0;          // 20261011 ZJH 行列式为负 = 带镜像
    // 20261011 ZJH 极分解 A = R·S（S 对称正定）：不镜像时 R 是旋转，角 = atan2(c − b, a + d)；镜像时 R 是反射，反射角 = atan2(b + c, a − d)
    const double dRad = phi.bMirror ? std::atan2(b + c, a - d) : std::atan2(c - b, a + d);
    phi.dDeg = dRad * 180.0 / kPi;     // 20261011 ZJH 弧度 → 度
    if (pOut) *pOut = phi;             // 20261011 ZJH 写出
    return true;                       // 20261011 ZJH 成功
}

// 20261031 ZJH 这份标定是否带镜像
bool asmCalibMirrored(const align::CalibInfo& info) {
    return det2(info.h) < 0.0;   // 20261011 ZJH 行列式为负 = 带镜像
}

// 20261031 ZJH 把装配的走位设置换成对位库的标定参数
align::CalibParam asmCalibParamOf(const AsmCalibWalkSettings& s) {
    align::CalibParam p;                                         // 20261011 ZJH 其余字段取对位库缺省（模板标定、不做畸变）
    p.poseStep = align::Pose{s.dStepX, s.dStepY, s.dStepD};     // 20261011 ZJH 步长
    p.dRefineMoveDeg = s.dRefineDeg;                             // 20261011 ZJH 求精角
    p.nRefineTimes = s.nRefineTimes;                             // 20261011 ZJH 求精次数
    p.nSearchDelayMs = s.nSettleMs;                              // 20261011 ZJH 到位后等多久
    return p;                                                    // 20261011 ZJH 返回
}

// 20261031 ZJH 定下标定拟合用命令步长还是读回轴位：自动时机械手用读回、其余用命令
AsmCalibFit asmCalibFitResolve(int nParam, const align::StageParam& stage) {
    // 20261012 ZJH 明确选了命令 / 读回：照选的
    if (nParam == static_cast<int>(AsmCalibFit::Command)) return AsmCalibFit::Command;
    if (nParam == static_cast<int>(AsmCalibFit::Measured)) return AsmCalibFit::Measured;  // 20261031 ZJH 明确选了读回
    // 20261012 ZJH 自动（含越界值）：机械手平台用读回（重复性混进命令步长，裁定 Q9b-R6）；模组读回就是命令，换口径只会带进读数量化误差
    return stage.eKind == align::StageKind::Robot ? AsmCalibFit::Measured : AsmCalibFit::Command;
}

// 20261031 ZJH 拟合口径给界面看的文字
QString asmCalibFitText(AsmCalibFit eFit) {
    // 20261012 ZJH 枚举 switch 不写 default（漏枚举值由 /w44062 报出来）
    switch (eFit) {
    case AsmCalibFit::Auto: return QCoreApplication::translate("AsmCalibCore", "自动");  // 20261031 ZJH 自动
    case AsmCalibFit::Command: return QCoreApplication::translate("AsmCalibCore", "命令步长");  // 20261031 ZJH 命令步长
    case AsmCalibFit::Measured: return QCoreApplication::translate("AsmCalibCore", "读回轴位");  // 20261031 ZJH 读回轴位
    }
    return QString::number(static_cast<int>(eFit));   // 20261012 ZJH 越界整数：原样给数字
}

// 20261031 ZJH 列出每台相机的标定来源位置，随 XY 的相机另带 D± 来源，标不了时报出是哪台
AsmErr asmCalibTargets(const AssemblyDef& def, QVector<AsmCalibTarget>* pOut, QString* pWhy) {
    // 20261031 ZJH 位置表为空：没有相机可标
    if (def.vecPositions.isEmpty()) return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "拍照位置表是空的，没有相机可标"));
    QStringList lstCams;   // 20261011 ZJH 相机（按在表里第一次出现的顺序）
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 逐个拍照位置
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 第一次见到这台相机才记
    }
    QVector<AsmCalibTarget> vec;   // 20261011 ZJH 结果
    for (const QString& strCam : lstCams) {                    // 20261031 ZJH 逐台相机
        // 20261012 ZJH Q9b-T2 有标定点用标定点（用户专门加的，意图明确），其次对象位置；20261014 ZJH Q10b-T4 随动相机其次目标、料
        const int nSrc = calibSourceIndex(def, strCam);
        const AsmMount eMount = asmCameraMount(def, strCam);   // 20261014 ZJH Q10b-T4 这台相机的安装方式
        if (nSrc < 0) {  // 20261031 ZJH 这台相机找不到标定来源
            // 20261011 ZJH 只看目标的相机：平台带着走的是对象 Mark，它的视野里没有会动的东西（裁定 Q2a-4）；20261012 ZJH Q9b-T2 说加标定点
            if (eMount == AsmMount::Fixed) {
                // 20261031 ZJH 固定相机：报出相机名，提示加标定点
                return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "相机「%1」没有对象位置、也没有标定点，平台走位标不了它（加一个标定点：平台 / 机械手带一个 Mark 进这台相机的视野）").arg(strCam));
            }
            // 20261014 ZJH Q10b-T4 随动相机看的是世界里固定的 Mark：只有对象位置（随平台走、在图里不动）标不了
            return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "相机「%1」是%2安装：要一个世界里固定的 Mark 来标（加一个标定点：桌面上固定的 Mark，或给它一个目标 / 料位置）")
                                                  .arg(strCam, mountText(eMount)));
        }
        AsmCalibTarget t{strCam, def.vecPositions.at(nSrc)};   // 20261014 ZJH 这台相机的来源
        // 20261014 ZJH Q10b-T4 随 XY：D± 另要一个随平台走的 Mark（相机不随转角，世界里固定的 Mark 转 D 时在图里不动，求不出旋转中心）
        if (eMount == AsmMount::Follow) {
            const int nD = calibSourceDIndex(def, strCam);     // 20261031 ZJH D± 来源的下标
            if (nD < 0) {  // 20261031 ZJH 没有随平台走的对象位置
                // 20261031 ZJH 报出相机名，提示给它一个对象位置
                return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "相机「%1」是随动安装（只随 XY 平移）：标 D± 要一个随平台走的 Mark——给它一个对象位置（这种相机不随转角，世界里固定的 Mark 转 D 时在图里不动）").arg(strCam));
            }
            t.bHasD = true;  // 20261031 ZJH 记下带 D± 来源
            t.posD = def.vecPositions.at(nD);  // 20261031 ZJH D± 来源位置
        }
        vec.push_back(t);    // 20261031 ZJH 收下这台相机
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

// 20261031 ZJH 按标定基准位把各相机分组：没设单独基准位的共用一组，基准位相同的并成一组
AsmErr asmCalibGroups(const AssemblyDef& def, QVector<AsmCalibGroup>* pOut, QString* pWhy) {
    QVector<AsmCalibTarget> vecTargets;   // 20261012 ZJH 每台相机一项（标定来源）
    const AsmErr e = asmCalibTargets(def, &vecTargets, pWhy);  // 20261031 ZJH 先列出每台相机的标定来源
    if (e != AsmErr::None) return e;      // 20261012 ZJH 标不了：原样报
    // 20261012 ZJH 两个基准位算不算同一个（XY 差 < 1 µm、θ 差 < 0.001°）
    auto sameBase = [](const align::Axis3& a, const align::Axis3& b) {
        // 20261031 ZJH 三个分量都差得足够小才算同一个基准位
        return std::fabs(a.dX - b.dX) < 1e-3 && std::fabs(a.dY - b.dY) < 1e-3 && std::fabs(a.dD - b.dD) < 1e-3;
    };
    AsmCalibGroup shared;              // 20261012 ZJH 共用走位前的当前位姿
    QVector<AsmCalibGroup> vecOwn;     // 20261012 ZJH 设了单独基准位的（按位置表顺序）
    for (const AsmCalibTarget& t : vecTargets) {  // 20261031 ZJH 逐台相机
        if (!t.pos.bCalibBase) {                  // 20261031 ZJH 没设单独基准位
            shared.vecTargets.push_back(t);       // 20261031 ZJH 进共用组
            continue;
        }
        bool bJoined = false;   // 20261012 ZJH 并进了已有的组
        for (AsmCalibGroup& g : vecOwn) {  // 20261031 ZJH 在已有的组里找基准位相同的
            if (!sameBase(g.axisBase, t.pos.axisCalibBase)) continue;  // 20261031 ZJH 基准位不同
            g.vecTargets.push_back(t);     // 20261031 ZJH 并进这一组
            bJoined = true;                // 20261031 ZJH 记下已并入
            break;
        }
        if (!bJoined) {        // 20261031 ZJH 没有相同基准位的组
            AsmCalibGroup g;   // 20261012 ZJH 新的一组
            g.bOwnBase = true;  // 20261031 ZJH 这一组有单独基准位
            g.axisBase = t.pos.axisCalibBase;  // 20261031 ZJH 记下基准位
            g.vecTargets.push_back(t);         // 20261031 ZJH 收下这台相机
            vecOwn.push_back(g);               // 20261031 ZJH 收下这一组
        }
    }
    QVector<AsmCalibGroup> vec;   // 20261012 ZJH 共用组在前（原地走，不先挪）
    if (!shared.vecTargets.isEmpty()) vec.push_back(shared);  // 20261031 ZJH 共用组非空才放进去
    vec << vecOwn;           // 20261031 ZJH 单独基准位的组接在后面
    if (pOut) *pOut = vec;   // 20261012 ZJH 写出
    return AsmErr::None;     // 20261012 ZJH 成功
}

// 20261031 ZJH 逐台相机把挂在非来源位置上的标定基准位搬到它的标定来源位置，其余位置清掉
void asmCalibBaseFollowSource(AssemblyDef* pDef) {
    if (!pDef) return;     // 20261031 ZJH 没给定义
    QStringList lstCams;   // 20261013 ZJH 相机（位置表顺序、去重）
    for (const AsmPosition& p : pDef->vecPositions) {  // 20261031 ZJH 逐个拍照位置
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 第一次见到这台相机才记
    }
    for (const QString& strCam : lstCams) {            // 20261031 ZJH 逐台相机
        // 20261013 ZJH 标定来源的下标（标定点优先，其次点号最小的对象位置）；20261014 ZJH Q10b-T4 与 asmCalibTargets 同一规则（随动其次目标、料）
        const int nSrc = calibSourceIndex(*pDef, strCam);
        if (nSrc < 0) continue;   // 20261013 ZJH 标不了：不动
        for (int i = 0; i < pDef->vecPositions.size(); ++i) {                    // 20261031 ZJH 逐个拍照位置
            AsmPosition& q = pDef->vecPositions[i];  // 20261031 ZJH 这一个位置
            if (i == nSrc || q.strCamera != strCam || !q.bCalibBase) continue;   // 20261013 ZJH 来源自己 / 别的相机 / 没挂
            AsmPosition& src = pDef->vecPositions[nSrc];  // 20261031 ZJH 标定来源位置
            if (!src.bCalibBase) {   // 20261013 ZJH 来源没挂：搬过去（第一个找到的）
                src.bCalibBase = true;                    // 20261031 ZJH 来源挂上基准位
                src.axisCalibBase = q.axisCalibBase;      // 20261031 ZJH 拷过去基准轴位
            }
            q.bCalibBase = false;   // 20261013 ZJH 别处清掉
            q.axisCalibBase = align::Axis3{};             // 20261031 ZJH 清掉基准轴位
        }
    }
}

int asmCalibSourceIndex(const AssemblyDef& def, const QString& strCamera) { return calibSourceIndex(def, strCamera); }   // 20261014 ZJH Q10b-T6 对外

int asmCalibSourceDIndex(const AssemblyDef& def, const QString& strCamera) { return calibSourceDIndex(def, strCamera); }   // 20261014 ZJH Q10b-T6 对外

// 20261031 ZJH 列出标定要拍、但还没训练过模板的来源位置，fnTrained 回答某位置训没训过
QVector<AsmPosition> asmCalibUntrainedSources(const AssemblyDef& def, const std::function<bool(const AsmPosition&)>& fnTrained) {
    QVector<AsmPosition> vec;      // 20261023 ZJH P2-f1 结果：没训过的来源位置
    if (!fnTrained) return vec;    // 20261023 ZJH 没接上「训没训」的问法：不核（同原来的门），交回空
    QStringList lstCams;           // 20261023 ZJH 相机（按在表里第一次出现的顺序，同 asmCalibTargets）
    for (const AsmPosition& p : def.vecPositions) {                  // 20261023 ZJH 扫一遍位置表收相机
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261023 ZJH 第一次见到这台相机才记
    }
    // 20261023 ZJH 问一个来源：没有（-1）跳过；没训过就记下。同一台相机的标定来源与 D± 来源用途不同（标定点 / 目标 / 料 vs 对象），不会是同一个位置
    auto ask = [&](int nIdx) {
        if (nIdx < 0) return;                                                    // 20261023 ZJH 没有这个来源
        if (!fnTrained(def.vecPositions.at(nIdx))) vec << def.vecPositions.at(nIdx);   // 20261023 ZJH 问组合根；没训过就列上
    };
    for (const QString& strCam : lstCams) {               // 20261023 ZJH 逐台相机
        const int nSrc = calibSourceIndex(def, strCam);   // 20261023 ZJH 标定走位拍的那个位置（固定 标定点 > 对象；随动 标定点 > 目标 > 料）
        if (nSrc < 0) continue;                           // 20261023 ZJH 标不了的相机：asmCalibTargets 另报，这里不重复
        ask(nSrc);                                        // 20261023 ZJH 标定来源
        // 20261023 ZJH 随 XY：D± 另拍随平台走的 Mark（点号最小的对象位置），也得训过
        if (asmCameraMount(def, strCam) == AsmMount::Follow) ask(calibSourceDIndex(def, strCam));
    }
    return vec;   // 20261023 ZJH 交回（空 = 都训过）
}

// 20261031 ZJH 某拍照位置取标定时用哪个用途的那份：标定点与料按这台相机有没有对象位置定
AsmRole asmCalibRoleOf(const AssemblyDef& def, const AsmPosition& pos) {
    // 20261012 ZJH 目标 / 对象：原样；20261013 ZJH Q9c-T2 料与标定点同一规则（料在世界里固定，换算式与目标同一个，裁定 Q9c-R19）
    if (pos.eRole == AsmRole::TargetRef) return AsmRole::Object;   // 20261026 ZJH P2-g1 目标+对象：对象那份
    if (pos.eRole != AsmRole::Calib && pos.eRole != AsmRole::Part) return pos.eRole;          // 20261031 ZJH 目标与对象原样
    // 20261012 ZJH 标定点 / 料：这台相机有对象位置用对象那份，否则（只拍目标 / 料）目标那份
    for (const AsmPosition& p : def.vecPositions) {
        if (p.strCamera == pos.strCamera && asmObjectSide(p.eRole)) return AsmRole::Object;   // 20261026 ZJH P2-g1 含目标+对象
    }
    return AsmRole::Target;   // 20261012 ZJH 只拍目标的相机
}

// 20261031 ZJH 标定完要写进库的用途表，bTargetFollowsObject 决定同管两种时目标是否沿用对象那份
QVector<AsmRole> asmCalibSaveRoles(const AssemblyDef& def, const QString& strCamera, bool bTargetFollowsObject) {
    // 20261014 ZJH Q10b 评审 A-M3：随动 / 眼在手上的相机标的是世界里固定的那一侧（标定点 / 目标 / 料）——有目标位置就总写目标那份，
    // 「目标沿用对象」只对固定相机有意义（它标的是对象 Mark）
    if (asmCameraMount(def, strCamera) != AsmMount::Fixed) bTargetFollowsObject = true;
    bool bObj = false;   // 20261012 ZJH 这台相机管对象位置
    bool bTar = false;   // 20261012 ZJH 这台相机管目标位置
    bool bPart = false;  // 20261013 ZJH Q9c-T2 这台相机管料位置
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 逐个拍照位置
        if (p.strCamera != strCamera) continue;   // 20261012 ZJH 别的相机
        if (asmObjectSide(p.eRole)) bObj = true;   // 20261026 ZJH P2-g1 目标+对象标的也是对象 Mark
        else if (p.eRole == AsmRole::Target) bTar = true;  // 20261031 ZJH 目标位置
        else if (p.eRole == AsmRole::Part) bPart = true;   // 20261031 ZJH 料位置
    }
    QVector<AsmRole> vec;                              // 20261012 ZJH 先对象后目标
    if (bObj) vec << AsmRole::Object;                  // 20261012 ZJH 对象：标的就是它
    // 20261013 ZJH Q9c-T2 料算目标侧只在这台相机没有对象位置时（有对象时料经 asmCalibRoleOf 读对象那份，不用多存一份目标）
    const bool bTarSide = bTar || (bPart && !bObj);
    if (bTarSide && (!bObj || bTargetFollowsObject)) vec << AsmRole::Target;   // 20261012 ZJH 只拍目标的直接写；同管两种时按「目标沿用对象」
    return vec;                                        // 20261012 ZJH 交回
}

// 20261031 ZJH 生成九点标定的 12 个走位轴位，步长不为正时走之前就拒
AsmErr asmCalibWalkPlan(const align::Axis3& axisBase, const AsmCalibWalkSettings& s, const align::PlatformParam& plat,
                        std::vector<align::Axis3>* pOut, QString* pWhy) {
    // 20261011 ZJH 步长为 0 时九点拟合与求旋转中心都求不出：走之前就拦
    if (!(s.dStepX > 0.0) || !(s.dStepY > 0.0) || !(s.dStepD > 0.0)) {
        // 20261031 ZJH 报出三个步长
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "标定步长要大于 0（X %1 mm、Y %2 mm、D %3°）").arg(s.dStepX).arg(s.dStepY).arg(s.dStepD));
    }
    std::vector<align::Axis3> vec;   // 20261011 ZJH 12 个走位
    // 20261031 ZJH 由基准轴位、步长与平台参数生成走位
    const align::AlignStatus e = align::generateCalibMovePositions(axisBase, asmCalibParamOf(s), plat, align::CalibMoveOption(), &vec);
    if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 生成失败
        // 20261031 ZJH 报出失败原因
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "生成标定走位失败（%1）").arg(statusWord(e)));
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

// 20261031 ZJH 生成求精的 3 个走位轴位，求精角不能用时走之前就拒
AsmErr asmCalibRefinePlan(const align::Axis3& axisBase, const align::Vec2& vBench, const AsmCalibWalkSettings& s,
                          const align::PlatformParam& plat, std::vector<align::Axis3>* pOut, QString* pWhy) {
    std::vector<align::Axis3> vec;   // 20261011 ZJH 3 个求精轴位
    // 20261031 ZJH 由基准轴位、基准平台点与求精角生成求精走位
    const align::AlignStatus e = align::generateRefineMovePositions(axisBase, vBench, s.dRefineDeg, plat, align::CalibMoveOption(), &vec);
    // 20261011 ZJH 求精角 0 / ≥ 180° / 贴近 180° 的整数倍：分母 |sin| 为零，平台白走三步也求不出——走之前就拦
    if (e == align::AlignStatus::InvalidArgument) {  // 20261031 ZJH 求精角不合法
        // 20261031 ZJH 报出求精角
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "求精角 %1° 不能用（要在 0–180° 之间，且别贴近两端）").arg(s.dRefineDeg));
    }
    if (e != align::AlignStatus::Ok) {               // 20261031 ZJH 其余失败
        // 20261031 ZJH 报出失败原因
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "生成求精走位失败（%1）").arg(statusWord(e)));
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

// 20261031 ZJH 由一台相机的走位像点求标定：九点拟合、夹角、求精、评价与逐点残差，结果写进 pOut
AsmErr asmSolveCalibCam(const AsmCalibCamWalk& walk, const AsmCalibWalkSettings& s, align::HomographyDof eDof, qint64 nTsMs,
                        AsmCalibCamResult* pOut, QString* pWhy, int nRefineUsed, const AsmCalibFitOpt& fit) {
    const QString& strCam = walk.strCamera;   // 20261011 ZJH 相机名（报错点名）
    if (walk.vecImg.size() < static_cast<std::size_t>(align::kCalibMovePointCount)) {  // 20261031 ZJH 像点不足 12 个
        // 20261031 ZJH 报出相机名、实有与应有个数
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的走位像点只有 %2 个（要 %3 个）")
                                                   .arg(strCam).arg(walk.vecImg.size()).arg(align::kCalibMovePointCount));
    }
    // 20261012 ZJH Q9b-T1 读回口径：D 轴要直接驱动（直线驱动的 D 读数是行程，不是角度）、要 12 个读回轴位
    // 20261014 ZJH Q10b-T4 随动相机一律读回口径（裁定 Q10b-R5：等效走位要每一步实际的平台运动）
    const bool bFollow = walk.eMount != AsmMount::Fixed;          // 20261014 ZJH 随动 / 眼在手上
    const bool bMeasured = bFollow || fit.eFit == AsmCalibFit::Measured;   // 20261012 ZJH 读回口径
    if (bMeasured) {  // 20261031 ZJH 读回口径要多核两项
        if (fit.plat.eDDrive != align::DDriveType::Direct) {               // 20261031 ZJH D 轴不是直接驱动
            // 20261031 ZJH 报出相机名，提示改成命令步长
            return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "相机「%1」：读回轴位拟合只支持 D 轴直接驱动（直线驱动的 D 读数是行程、不是角度）——「标定求解」的拟合口径改成命令步长").arg(strCam));
        }
        if (walk.vecAxes.size() < static_cast<std::size_t>(align::kCalibMovePointCount)) {  // 20261031 ZJH 读回轴位不足 12 个
            // 20261031 ZJH 报出相机名、实有与应有个数
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的走位读回轴位只有 %2 个（要 %3 个）")
                                                       .arg(strCam).arg(walk.vecAxes.size()).arg(align::kCalibMovePointCount));
        }
    }
    const align::CalibParam param = asmCalibParamOf(s);   // 20261011 ZJH 步长与求精角
    // 20261011 ZJH ① 九点：H、B、m、Q（对位库，BV 口径）；20261012 ZJH Q9b-T1 读回口径用读回的位移、转角与平移残量，Q = 第 0 步读回
    align::CalibInfo info;
    std::vector<align::Vec2> vecDst;   // 20261012 ZJH 九宫格上 H 该映到的平台位移（命令：步长；读回：读回位移含绕中心那一截）——逐点残差按它算
    align::AlignStatus e = align::AlignStatus::Ok;     // 20261031 ZJH 对位库状态
    if (bMeasured) {                   // 20261031 ZJH 读回口径
        const align::Axis3& a0 = walk.vecAxes.at(0);   // 20261012 ZJH 第 0 步读回（基准）
        align::MeasuredNinePoint mw;                    // 20261012 ZJH 读回的走位
        for (int k = 0; k < align::kCalibFitPointCount; ++k) {                      // 20261031 ZJH 九宫格 9 个点
            const align::Axis3& a = walk.vecAxes.at(static_cast<std::size_t>(k));   // 20261012 ZJH 九宫格第 k 点读回
            mw.vecGrid.push_back(platDelta(fit.plat.sign, a, a0));                  // 20261031 ZJH 这一点相对基准的平台位移
            mw.vecGridDeg.push_back(platDeg(fit.plat.sign, a, a0));                 // 20261031 ZJH 这一点相对基准的平台转角
        }
        const align::Axis3& aPlus = walk.vecAxes.at(9);     // 20261012 ZJH D+ 一步读回
        const align::Axis3& aMinus = walk.vecAxes.at(10);   // 20261012 ZJH D− 一步读回
        mw.vShiftPlus = platDelta(fit.plat.sign, aPlus, a0);  // 20261031 ZJH D+ 一步的平台位移
        mw.dDegPlus = platDeg(fit.plat.sign, aPlus, a0);      // 20261031 ZJH D+ 一步的平台转角
        mw.vShiftMinus = platDelta(fit.plat.sign, aMinus, a0);  // 20261031 ZJH D− 一步的平台位移
        mw.dDegMinus = platDeg(fit.plat.sign, aMinus, a0);      // 20261031 ZJH D− 一步的平台转角
        bool bNotConverged = false;   // 20261013 ZJH Q9b 评审 A-M5：补转角不收敛
        // 20261014 ZJH Q10b-T4 随动：读回运动换成「固定相机看随平台走的 Mark」的等效走位（固定原样）；随 XY 的 D± 起点是随平台走的那个 Mark 的像
        if (bFollow) mw = align::followEquivalentWalk(mw, asmCamTypeOf(walk.eMount));
        if (walk.eMount == AsmMount::Follow && !walk.bStartD) {  // 20261031 ZJH 随 XY 却没拍到 D± 起点
            // 20261031 ZJH 报出相机名
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」是随动安装（只随 XY 平移）：走位时没拍到随平台走的 Mark 在基准位的像").arg(strCam));
        }
        // 20261014 ZJH Q10b 评审 A-I3：随 XY 的 D± 两步，随平台走的 Mark 在图里几乎不动（< 1 px）——这台相机其实跟着 D 转（装在转台面 / 法兰上），
        // 按随动标会把旋转中心解到那个 Mark 上、不报奇异，运行时静默差 |B|·Δθ：当场拒、说选眼在手上
        if (walk.eMount == AsmMount::Follow && walk.bStartD) {
            const align::Vec2 vPlus = walk.vecImg.at(static_cast<std::size_t>(align::kCalibFitPointCount)) - walk.vStartImgD;       // 20261014 ZJH D+ 那一拍相对起点
            const align::Vec2 vMinus = walk.vecImg.at(static_cast<std::size_t>(align::kCalibFitPointCount) + 1) - walk.vStartImgD;  // 20261014 ZJH D− 那一拍相对起点
            if (std::hypot(vPlus.dX, vPlus.dY) < 1.0 && std::hypot(vMinus.dX, vMinus.dY) < 1.0) {  // 20261031 ZJH 两拍相对起点都不到 1 像素
                // 20261031 ZJH 报出相机名，提示改选眼在手上
                return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」像是跟着 D 转（D± 两步随平台走的 Mark 在图里几乎不动）：安装方式请选眼在手上").arg(strCam));
            }
        }
        // 20261014 ZJH D± 起点（空 = 基准像）；20261014 ZJH Q10b 评审 A-N3：只给随 XY（眼在手上的 D± 看的就是九宫格那个 Mark）
        const align::Vec2* pvStartD = (walk.eMount == AsmMount::Follow && walk.bStartD) ? &walk.vStartImgD : nullptr;
        // 20261031 ZJH 读回口径的九点拟合
        e = align::calibrateNinePointMeasured(walk.vecImg, mw, a0, eDof, &info, &vecDst, &bNotConverged, pvStartD);
        if (e != align::AlignStatus::Ok && bNotConverged) {  // 20261031 ZJH 失败是因为补转角不收敛
            // 20261031 ZJH 报出相机名，提示调大步长或稳住转角
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」：九宫格各点读回的转角相对走位步长太大，补转角求不出（把 X / Y 步长调大，或让平台 / 机械手走平移时 Rz 稳住）").arg(strCam));
        }
    } else {  // 20261031 ZJH 命令口径
        // 20261031 ZJH 按命令步长做九点拟合
        e = align::calibrateNinePoint(walk.vecImg, param, walk.axisBase, eDof, &info);
        for (int k = 0; k < align::kCalibFitPointCount; ++k) vecDst.push_back(align::Vec2{kGrid[k][0] * s.dStepX, kGrid[k][1] * s.dStepY});   // 20261011 ZJH 步长
    }
    if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 九点拟合失败
        // 20261031 ZJH 报出相机名与失败原因
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」九点标定失败（%2）").arg(strCam, statusWord(e)));
    }
    // 20261011 ZJH ② φ：BV 九点标定恒 0，装配的单点求解要它（裁定 Q2a-5）
    AsmPhi phi;
    if (!asmPhiFromH(info.h, &phi)) {  // 20261031 ZJH H 退化求不出夹角
        // 20261031 ZJH 报出相机名
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的 H 退化，求不出图像与平台的夹角").arg(strCam));
    }
    info.dImageToPlatformDeg = phi.dDeg;  // 20261031 ZJH 记下图像到平台的夹角
    // 20261011 ZJH ③ 求精：逐次更新 B（只用前 nRefineUsed 次；-1 = 全部）
    const int nAll = static_cast<int>(walk.vecRefine.size());                      // 20261011 ZJH 走了几次求精
    // 20261011 ZJH 用几次；20261014 ZJH Q10b-T4 随动相机不求精（裁定 Q10b-R6，走位也不给它走求精）
    const int nUse = bFollow ? 0 : (nRefineUsed < 0 ? nAll : std::min(nRefineUsed, nAll));
    for (int k = 0; k < nUse; ++k) {  // 20261031 ZJH 逐次求精
        // 20261012 ZJH Q9b-T1 读回口径：一步一解（裁定 Q9b-R9）
        if (bMeasured) {
            const AsmErr eRefine = refineMeasured(walk, k, fit.plat.sign, &info, pWhy);  // 20261031 ZJH 读回口径的一次求精
            if (eRefine != AsmErr::None) return eRefine;  // 20261031 ZJH 求精失败原样交出
            continue;
        }
        // 20261031 ZJH 命令口径的一次求精
        e = align::executeRefine(walk.vecRefine.at(static_cast<std::size_t>(k)), s.dRefineDeg, &info);
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 求精失败
            // 20261031 ZJH 报出相机名、第几次与失败原因
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」第 %2 次求精失败（%3）").arg(strCam).arg(k + 1).arg(statusWord(e)));
        }
    }
    // 20261011 ZJH ④ 评价表（只提示，不拦；给了图幅才算视野）
    align::CalibEvaluation eval;
    const align::Vec2 vSize{static_cast<double>(walk.nImageW), static_cast<double>(walk.nImageH)};   // 20261011 ZJH 图幅
    // 20261031 ZJH 算评价表，图幅都知道才带上视野
    e = align::evaluateCalibXyd(info, param.poseStep, (walk.nImageW > 0 && walk.nImageH > 0) ? &vSize : nullptr, &eval);
    if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 评价算不出
        // 20261031 ZJH 报出相机名与原因
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的标定评价算不出（%2）").arg(strCam, statusWord(e)));
    }
    // 20261014 ZJH Q10b 评审 A-I1：评价表第 1 行（角度顺逆）、第 5 行（D 走位距离）按「Mark 随平台走、相机不动」写——随动相机另算这两行：
    // 眼在手上看世界里固定的 Mark，D± 时它在图里反着转（P9 / P10 对调）；随 XY 的 D± 拍的是随平台走的 Mark，起点换成它在基准位的像（代 P11）。其余行照旧
    if (bFollow) {
        align::CalibInfo infoEval = info;   // 20261014 ZJH 只为评价改像点的一份
        if (walk.eMount == AsmMount::FollowRot) std::swap(infoEval.arrObjectImg[9], infoEval.arrObjectImg[10]);  // 20261031 ZJH 眼在手上：D± 两拍对调
        else if (walk.bStartD) infoEval.arrObjectImg[11] = walk.vStartImgD;  // 20261031 ZJH 随 XY：D± 起点换成随平台走的 Mark 的像
        align::CalibEvaluation evalD;   // 20261014 ZJH 换过像点的评价
        if (align::evaluateCalibXyd(infoEval, param.poseStep, nullptr, &evalD) == align::AlignStatus::Ok) {      // 20261031 ZJH 换过像点的评价算得出才用
            eval.dRotateCross = evalD.dRotateCross;       // 20261014 ZJH 第 1 行
            eval.bRotateOk = evalD.bRotateOk;             // 20261031 ZJH 第 1 行是否通过
            eval.dDMoveRange = evalD.dDMoveRange;         // 20261014 ZJH 第 5 行
            eval.bDMoveOk = evalD.bDMoveOk;               // 20261031 ZJH 第 5 行是否通过
            eval.bDChordChecked = evalD.bDChordChecked;   // 20261031 ZJH 是否做了弦长检查
            eval.dDChordDeg = evalD.dDChordDeg;           // 20261031 ZJH 弦长对应的角度
        }
    }
    // 20261011 ZJH ⑤ 逐点残差：九宫格 9 个点上 ‖H(Δu_k) − 步长_k‖；20261012 ZJH Q9b-T1 读回口径按读回位移（vecDst 在 ① 里定）
    std::vector<align::Vec2> vecSrc;   // 20261011 ZJH 像素偏移
    for (int k = 0; k < align::kCalibFitPointCount; ++k) {  // 20261031 ZJH 九宫格 9 个点
        vecSrc.push_back(walk.vecImg.at(static_cast<std::size_t>(k)) - walk.vecImg.at(0));  // 20261031 ZJH 第 k 点相对第 0 点的像素偏移
    }
    double dMax = 0.0;                     // 20261011 ZJH 最大残差
    std::vector<align::Vec2> vecOffset;    // 20261011 ZJH 逐点偏差
    // 20261031 ZJH 用 H 映射像素偏移，与目标位移比出逐点偏差与最大残差
    e = align::homographyMaxError(vecSrc, vecDst, info.h, &dMax, &vecOffset);
    if (e != align::AlignStatus::Ok) {     // 20261031 ZJH 残差算不出
        // 20261031 ZJH 报出相机名与原因
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的拟合残差算不出（%2）").arg(strCam, statusWord(e)));
    }
    AsmCalibCamResult r;      // 20261011 ZJH 结果
    r.strCamera = strCam;     // 20261031 ZJH 相机名
    r.info = info;            // 20261031 ZJH 标定结果
    r.eval = eval;            // 20261031 ZJH 评价表
    r.bEvalOk = align::calibEvaluationAllOk(eval);                       // 20261031 ZJH 评价表是否全通过
    r.bMirror = phi.bMirror;  // 20261031 ZJH 是否带镜像
    r.eFit = bMeasured ? AsmCalibFit::Measured : AsmCalibFit::Command;   // 20261012 ZJH Q9b-T1 实际用的口径
    r.extra.vecAxes = QVector<align::Axis3>(walk.vecAxes.begin(), walk.vecAxes.end());   // 20261011 ZJH 走位轴位
    for (const align::Vec2& v : vecOffset) r.extra.vecResidual.push_back(std::hypot(v.dX, v.dY));   // 20261011 ZJH 逐点残差
    r.extra.dMaxResidual = dMax;    // 20261031 ZJH 最大残差
    r.extra.nTsMs = nTsMs;          // 20261031 ZJH 标定时刻
    r.extra.strPosition = walk.strPosition;  // 20261031 ZJH 来源位置名
    r.extra.eMount = walk.eMount;   // 20261014 ZJH Q10b-T4 标定时的安装方式（取标定时对不上 = 没标）
    // 20261012 ZJH Q8 图幅随结果存进附带信息（机台示意画视野四角用）：宽高都知道才记，缺一个当不知道
    if (walk.nImageW > 0 && walk.nImageH > 0) {
        r.extra.nImageW = walk.nImageW;  // 20261031 ZJH 图宽
        r.extra.nImageH = walk.nImageH;  // 20261031 ZJH 图高
    }
    if (pOut) *pOut = r;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

}   // namespace quartz::assembly
