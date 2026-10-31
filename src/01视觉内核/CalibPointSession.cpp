#include "CalibPointSession.h"
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {

// 20260913 ZJH 留一法判离群的门槛：拿掉某个点后总残差要改善到这个倍数以上，才敢说「就是它」。
// 取 3 不取 2：好点之间的随机波动本来就能带来 1.5 倍上下的起伏，2 倍会经常冤枉好点，
// 而冤枉一次的代价是操作员白跑一趟去重采一个本来没问题的位置
constexpr double kOutlierGain = 3.0;

// 20260913 ZJH 覆盖度下界。点挤在画面中央不到一成的地方时，拟合在那一小块内很准，一外插就废——
// 而现场恰恰是拿标定去量画面各处
constexpr double kHullRatioLow = 0.10;

// 20260913 ZJH 二维凸包面积（单调链）。**刻意不用 HALCON 的 shape_trans**：
// 那个要先把坐标取整成像素区域，采点的像素坐标是亚像素的，取整会在点很少、靠得很近时
// 把面积算成 0；这里用浮点鞋带公式，精确且不依赖 HALCON
double convexHullArea(QVector<QPointF> pts) {
    const qsizetype n = pts.size();   // 20260929 ZJH 点数；下标与计数一律用 qsizetype，与 QVector 同型不收窄
    if (n < 3) return 0.0;            // 20261031 ZJH 不到 3 个点围不出面积
    // 20261031 ZJH 按 x 再按 y 升序排，单调链要求点有序
    std::sort(pts.begin(), pts.end(), [](const QPointF& a, const QPointF& b) {
        return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y();  // 20261031 ZJH x 不同比 x，x 相同比 y
    });
    // 20261031 ZJH 叉积：b 在 oa 左侧为正，右侧为负，共线为 0
    auto cross = [](const QPointF& o, const QPointF& a, const QPointF& b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());  // 20261031 ZJH 二维叉积
    };
    QVector<QPointF> hull(2 * n);  // 20261031 ZJH 凸壳顶点的栈，最多 2n 个
    qsizetype k = 0;   // 20260929 ZJH 凸壳当前长度（栈顶位置）
    for (qsizetype i = 0; i < n; ++i) {                       // 下凸壳
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k;  // 20261031 ZJH 不是左转就退栈，保证凸
        hull[k++] = pts[i];  // 20261031 ZJH 压入当前点
    }
    for (qsizetype i = n - 2, t = k + 1; i >= 0; --i) {       // 上凸壳
        while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k;  // 20261031 ZJH 同上：不是左转就退栈
        hull[k++] = pts[i];  // 20261031 ZJH 压入当前点
    }
    hull.resize(k > 0 ? k - 1 : 0);                     // 首尾重复，去掉一个
    if (hull.size() < 3) return 0.0;                     // 20261031 ZJH 凸包退化（共线）：面积为 0
    double dArea = 0.0;                                  // 鞋带公式
    for (qsizetype i = 0, m = hull.size(); i < m; ++i) {   // 20260929 ZJH m = 凸壳顶点数
        const QPointF& a = hull[i];                        // 20261031 ZJH 当前顶点
        const QPointF& b = hull[(i + 1) % m];              // 20261031 ZJH 下一个顶点，末尾绕回第 0 个
        dArea += a.x() * b.y() - b.x() * a.y();            // 20261031 ZJH 累加叉积
    }
    return std::fabs(dArea) * 0.5;  // 20261031 ZJH 鞋带公式：取绝对值的一半
}

// 20261031 ZJH 一个点的四个坐标是否全是有限数
bool pointFinite(const CalibSessionPoint& p) {
    return std::isfinite(p.dRow) && std::isfinite(p.dCol) && std::isfinite(p.dXMm) && std::isfinite(p.dYMm);  // 20261031 ZJH 任一坐标是 NaN 或无穷就不合格
}

// 20260913 ZJH 解一组点对并回算 RMS。解不出来（点数不够、共线）返回 false——
// 留一法里这很正常（拿掉一个点就剩 2 个了），不是错误
bool solveRms(const QVector<CalibPointPair>& vec, bool bProjective, double* pRms) {
    CalibTable calib;  // 20261031 ZJH 临时标定表，只用来解一次求残差
    QString strErr;    // 20261031 ZJH 解不出时的原因，这里不用
    if (!calib.setNPoint(vec, bProjective, &strErr)) return false;  // 20261031 ZJH 解不出：点数不够或共线
    *pRms = calib.residual().dRmsMm;  // 20261031 ZJH 带回物理残差的均方根
    return true;                      // 20261031 ZJH 解出来了
}

}   // namespace

// 20261031 ZJH 坐标来源的中文名，界面显示用
QString calibCoordSourceName(CalibCoordSource src) {
    switch (src) {  // 20261031 ZJH 按来源分派
        case CalibCoordSource::Manual:   return QCoreApplication::translate("CalibPointSession", "手输");  // 20261031 ZJH 人手输入
        case CalibCoordSource::Upstream: return QCoreApplication::translate("CalibPointSession", "上游节点");  // 20261031 ZJH 从上游节点读来
        case CalibCoordSource::Comm:     return QCoreApplication::translate("CalibPointSession", "通信读回");  // 20261031 ZJH 从通信读回
    }
    return QCoreApplication::translate("CalibPointSession", "未知");  // 20261031 ZJH 枚举值越界时的兜底
}

// 20261031 ZJH 设图幅，只用于算覆盖度，非正值按没给处理
void CalibPointSession::setImageSize(int nWidth, int nHeight) {
    m_nImageWidth = nWidth > 0 ? nWidth : 0;  // 20261031 ZJH 宽，非正当 0
    m_nImageHeight = nHeight > 0 ? nHeight : 0;  // 20261031 ZJH 高，非正当 0
    m_bDirty = true;  // 20261031 ZJH 诊断置脏，下次重算
}

// 20261031 ZJH 切换仿射与投影，诊断随之重算
void CalibPointSession::setProjective(bool bProjective) {
    if (m_bProjective == bProjective) return;  // 20261031 ZJH 没变化就不置脏
    m_bProjective = bProjective;               // 20261031 ZJH 记下新模式
    m_bDirty = true;  // 20261031 ZJH 诊断置脏
}

// 20261031 ZJH 加一个点，返回它的下标，坐标非有限数时拒收返回 -1
int CalibPointSession::addPoint(const CalibSessionPoint& pt) {
    // 20260913 ZJH 非有限数当场拒收。放进去的话整个拟合会变 NaN，而现场看到的是「所有点残差都是 NaN」，
    // 完全指不出是哪一个点的问题——正是本类要避免的那种失效
    if (!pointFinite(pt)) return -1;
    m_vecPoints.push_back(pt);  // 20261031 ZJH 加到末尾
    m_bDirty = true;            // 20261031 ZJH 诊断置脏
    // 20260929 ZJH 规范审查 P1-1：接口的点序号是 int；现场采点以个位到百位计，显式转换不会越界
    return static_cast<int>(m_vecPoints.size()) - 1;
}

// 20261031 ZJH 改第 nIndex 个点的可编辑字段，下标越界或含非有限数时返回假
bool CalibPointSession::updatePoint(int nIndex, const CalibSessionPoint& pt, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {  // 20261031 ZJH 下标越界
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());  // 20261031 ZJH 报出点号与总数
        return false;  // 20261031 ZJH 拒
    }
    if (!pointFinite(pt)) {  // 20261031 ZJH 新值含 NaN 或无穷
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "第 %1 个点含非有限数").arg(nIndex + 1);  // 20261031 ZJH 报出是第几个点（1 起）
        return false;        // 20261031 ZJH 拒
    }
    // 20260913 ZJH 只改用户能改的那几项，残差与离群标记由 refresh() 说了算，
    // 不让调用方从外面塞进来（那会让界面显示的诊断与实际模型不一致）
    CalibSessionPoint& dst = m_vecPoints[nIndex];
    dst.dRow = pt.dRow; dst.dCol = pt.dCol;  // 20261031 ZJH 像素坐标
    dst.dXMm = pt.dXMm; dst.dYMm = pt.dYMm;  // 20261031 ZJH 机械坐标
    dst.pixelSource = pt.pixelSource;        // 20261031 ZJH 像素坐标来源
    dst.worldSource = pt.worldSource;        // 20261031 ZJH 机械坐标来源
    dst.bEnabled = pt.bEnabled;              // 20261031 ZJH 是否启用
    dst.strNote = pt.strNote;                // 20261031 ZJH 备注
    m_bDirty = true;  // 20261031 ZJH 诊断置脏
    return true;      // 20261031 ZJH 改好了
}

// 20261031 ZJH 删第 nIndex 个点，下标越界时返回假
bool CalibPointSession::removePoint(int nIndex, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {  // 20261031 ZJH 下标越界
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());  // 20261031 ZJH 报出点号与总数
        return false;  // 20261031 ZJH 拒
    }
    m_vecPoints.remove(nIndex);  // 20261031 ZJH 删掉这个点
    m_bDirty = true;             // 20261031 ZJH 诊断置脏
    return true;                 // 20261031 ZJH 删好了
}

// 20261031 ZJH 启用或排除第 nIndex 个点，下标越界时返回假
bool CalibPointSession::setEnabled(int nIndex, bool bEnabled, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {  // 20261031 ZJH 下标越界
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());  // 20261031 ZJH 报出点号与总数
        return false;  // 20261031 ZJH 拒
    }
    m_vecPoints[nIndex].bEnabled = bEnabled;  // 20261031 ZJH 改启用标志
    m_bDirty = true;   // 20261031 ZJH 诊断置脏
    return true;       // 20261031 ZJH 改好了
}

// 20261031 ZJH 清空全部点
void CalibPointSession::clear() {
    m_vecPoints.clear();  // 20261031 ZJH 删掉全部点
    m_bDirty = true;      // 20261031 ZJH 诊断置脏
}

// 20261031 ZJH 全部点，残差与离群标记按需先重算
const QVector<CalibSessionPoint>& CalibPointSession::points() const {
    refresh();  // 20261031 ZJH 脏了就先重算诊断
    return m_vecPoints;  // 20261031 ZJH 返回全部点
}

// 20261031 ZJH 当前诊断，按需先重算
const CalibSessionStatus& CalibPointSession::status() const {
    refresh();  // 20261031 ZJH 脏了就先重算诊断
    return m_status;  // 20261031 ZJH 返回诊断
}

// 20261031 ZJH 收集参与拟合的点对：跳过被排除的点和下标为 nSkipIndex 的点
QVector<CalibPointPair> CalibPointSession::enabledPairs(int nSkipIndex) const {
    QVector<CalibPointPair> vec;  // 20261031 ZJH 结果
    vec.reserve(m_vecPoints.size());  // 20261031 ZJH 预留空间，最多全部点
    for (int i = 0; i < m_vecPoints.size(); ++i) {  // 20261031 ZJH 逐个看点
        if (i == nSkipIndex || !m_vecPoints[i].bEnabled) continue;  // 20261031 ZJH 留一法要跳过的点或已排除的点不收
        const CalibSessionPoint& p = m_vecPoints[i];                // 20261031 ZJH 当前点
        CalibPointPair pair;                        // 20261031 ZJH 转成点对
        pair.dRow = p.dRow; pair.dCol = p.dCol;     // 20261031 ZJH 像素坐标
        pair.dXMm = p.dXMm; pair.dYMm = p.dYMm;     // 20261031 ZJH 机械坐标
        vec.push_back(pair);                        // 20261031 ZJH 加入结果
    }
    return vec;  // 20261031 ZJH 返回参与拟合的点对
}

// 20261031 ZJH 把启用的点解成一份九点标定写进 pOut
bool CalibPointSession::buildCalibration(CalibTable* pOut, QString* pErr) const {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "内部错误：输出为空"); return false; }  // 20261031 ZJH 输出为空：调用方用错了
    return pOut->setNPoint(enabledPairs(), m_bProjective, pErr);  // 20261031 ZJH 交给标定表求解，残差由它自己算
}

// 20261031 ZJH 重算诊断：整体拟合、逐点残差、留一法找离群点、覆盖度
void CalibPointSession::refresh() const {
    if (!m_bDirty) return;  // 20261031 ZJH 没脏就不重算
    m_bDirty = false;       // 20261031 ZJH 先清脏标志
    m_status = CalibSessionStatus();  // 20261031 ZJH 诊断清零重来
    for (CalibSessionPoint& p : const_cast<QVector<CalibSessionPoint>&>(m_vecPoints)) {  // 20261031 ZJH 各点的残差与离群标记清零（函数是 const，故去掉常量性）
        p.dResidualMm = 0.0;          // 20261031 ZJH 残差清零
        p.bOutlier = false;           // 20261031 ZJH 离群标记清零
    }

    const int nMin = m_bProjective ? 4 : 3;  // 20261031 ZJH 投影至少 4 点，仿射至少 3 点
    QVector<int> vecEnabledIdx;              // 20261031 ZJH 启用点的下标
    for (int i = 0; i < m_vecPoints.size(); ++i) {                // 20261031 ZJH 逐个收集启用点
        if (m_vecPoints[i].bEnabled) vecEnabledIdx.push_back(i);  // 20261031 ZJH 启用的才收
    }
    m_status.nEnabled = static_cast<int>(vecEnabledIdx.size());   // 20260929 ZJH 状态字段是 int；点数百级以内
    m_status.nNeeded = std::max(0, nMin - m_status.nEnabled);     // 20261031 ZJH 还差几个点，够了为 0

    if (m_status.nEnabled < nMin) {  // 20261031 ZJH 点数不够：只给提示
        // 20261031 ZJH 提示还差几个点，并说明是投影还是仿射
        m_status.strHint = QCoreApplication::translate("CalibPointSession", "%1点标定还差 %2 个点（已采 %3 个，至少要 %4 个）")
                               .arg(m_bProjective ? QCoreApplication::translate("CalibPointSession", "投影") : QCoreApplication::translate("CalibPointSession", "仿射"))
                               .arg(m_status.nNeeded).arg(m_status.nEnabled).arg(nMin);
        return;  // 20261031 ZJH 点不够，后面的诊断都不做
    }

    // ---- 整体拟合 ----
    CalibTable calib;  // 20261031 ZJH 用全部启用点做一次整体拟合
    QString strErr;    // 20261031 ZJH 拟合失败的原因
    if (!calib.setNPoint(enabledPairs(), m_bProjective, &strErr)) {  // 20261031 ZJH 点够了却解不出
        // 20260913 ZJH 点够了却解不出，几乎只有一个原因：共线或全挤在一点上（雅可比退化）。
        // **这一条必须在采点过程中就说**——等人走完九个点再告诉他「这些点排成了一条线」，
        // 他已经白走了一圈
        m_status.bDegenerate = true;
        m_status.strHint = QCoreApplication::translate("CalibPointSession", "这些点解不出标定：%1").arg(strErr);  // 20261031 ZJH 提示里带上标定表给的原因
        // 20261031 ZJH 建议把点铺开，覆盖画面四角
        m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "点不能排在一条直线上，也不能挤在同一小块——"
                                             "把平台走成一个铺开的「井」字，覆盖画面四角");
        return;  // 20261031 ZJH 退化时不再往下算
    }
    m_status.bSolvable = true;  // 20261031 ZJH 整体拟合成功：可以保存
    m_status.dRmsMm = calib.residual().dRmsMm;  // 20261031 ZJH 总残差均方根
    m_status.dMaxMm = calib.residual().dMaxMm;  // 20261031 ZJH 总残差最大值

    // ---- 逐点残差 ----
    double dWorst = -1.0;                       // 20261031 ZJH 目前见过的最大残差，-1 表示还没有
    for (int i : vecEnabledIdx) {               // 20261031 ZJH 逐个算启用点的残差
        CalibSessionPoint& p = const_cast<CalibSessionPoint&>(m_vecPoints[i]);  // 20261031 ZJH 当前点（函数是 const，故去掉常量性回填残差）
        double dX = 0.0, dY = 0.0;              // 20261031 ZJH 本点的像素换算到的世界坐标
        if (!calib.pixelToWorldMm(p.dRow, p.dCol, &dX, &dY)) continue;          // 20261031 ZJH 换算失败的点跳过
        p.dResidualMm = std::hypot(dX - p.dXMm, dY - p.dYMm);                   // 20261031 ZJH 换算结果与机械坐标的距离就是残差
        if (p.dResidualMm > dWorst) { dWorst = p.dResidualMm; m_status.nWorstIndex = i; }  // 20261031 ZJH 更新最大残差及其下标
    }

    // ---- 留一法找离群点 ----
    // 20260913 ZJH **本类的核心**。逐个拿掉重解一次，看总残差改善多少——真正的坏点被拿掉时
    // 改善是断崖式的（实测 4.7e11 倍），好点几乎没有变化。与 Q2 的留出法同一个思路：
    // 不要用参与拟合的数据去评判拟合本身。
    // 实测老实话：单个粗大错误时它与「取残差最大的那个」结论一致；留一法多给的是
    //「排除它能好 N 倍」这个**可执行的量**，以及「排除后确实回到噪声级」这道确认
    //（详见 TestCalibPointSession.cpp 杠杆点那条用例的头注）
    if (m_status.nEnabled > nMin && m_status.dRmsMm > 0.0) {  // 20261031 ZJH 点数比下限多（拿掉一个还能解）且总残差非零才做留一法
        double dBestGain = 1.0;  // 20261031 ZJH 目前最大的改善倍数
        int nBest = -1;          // 20261031 ZJH 改善最大的那个点，-1 表示没有
        for (int i : vecEnabledIdx) {  // 20261031 ZJH 逐个拿掉一个点
            double dRmsWithout = 0.0;  // 20261031 ZJH 拿掉它之后的残差均方根
            if (!solveRms(enabledPairs(i), m_bProjective, &dRmsWithout)) continue;  // 20261031 ZJH 拿掉后解不出：跳过
            // 20260913 ZJH 分母防零：去掉坏点后残差可能是数值噪声级（合成数据上就是），
            // 直接相除会得到 inf。夹一个下限，让增益变成一个大但有限的数
            const double dGain = m_status.dRmsMm / std::max(dRmsWithout, 1e-12);
            if (dGain > dBestGain) { dBestGain = dGain; nBest = i; }  // 20261031 ZJH 记下改善最大的点
        }
        if (nBest >= 0 && dBestGain >= kOutlierGain) {                // 20261031 ZJH 改善够大才判离群
            m_status.nOutlierIndex = nBest;  // 20261031 ZJH 记下离群点下标
            m_status.dOutlierGain = dBestGain;                        // 20261031 ZJH 记下改善倍数
            const_cast<CalibSessionPoint&>(m_vecPoints[nBest]).bOutlier = true;  // 20261031 ZJH 在点上打离群标记
            const CalibSessionPoint& bad = m_vecPoints[nBest];                   // 20261031 ZJH 离群点本身，取来源写进建议
            // 20261031 ZJH 建议重采这个点：报出点号、残差、改善倍数和坐标来源
            m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "第 %1 个点很可能采错了（残差 %2 mm，把它排除后总残差能好 %3 倍）："
                                                 "像素来自%4、机械坐标来自%5——先核对机械坐标有没有输错位，再重采这一个点")
                                      .arg(nBest + 1)
                                      .arg(bad.dResidualMm, 0, 'g', 4)
                                      .arg(dBestGain, 0, 'g', 3)
                                      .arg(calibCoordSourceName(bad.pixelSource))
                                      .arg(calibCoordSourceName(bad.worldSource));
        }
    }

    // ---- 覆盖度 ----
    if (m_nImageWidth > 0 && m_nImageHeight > 0) {  // 20261031 ZJH 给了图幅才算覆盖度
        QVector<QPointF> vecPx;                     // 20261031 ZJH 启用点的像素坐标（x 为列、y 为行）
        vecPx.reserve(vecEnabledIdx.size());        // 20261031 ZJH 按启用点数预留容量
        for (int i : vecEnabledIdx) vecPx.push_back(QPointF(m_vecPoints[i].dCol, m_vecPoints[i].dRow));  // 20261031 ZJH 收集启用点
        m_status.dHullRatio = convexHullArea(vecPx) / (static_cast<double>(m_nImageWidth) * m_nImageHeight);  // 20261031 ZJH 凸包面积占图面积的比例
        if (m_status.dHullRatio < kHullRatioLow) {  // 20261031 ZJH 覆盖太小：给出把点铺开的建议
            // 20261029 ZJH 全仓审核 A2-16：百分号只写一个——arg / translate 都不处理 %%，原来界面上显示「0.1%%」
            m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "这些点只盖住画面的 %1%：标定在这一小块内准，"
                                                 "一外插到画面别处就废——把平台走开，覆盖到四角")
                                      .arg(m_status.dHullRatio * 100.0, 0, 'f', 1);
        }
    }

    // 20260913 ZJH 结论里带上残差这个数，现场要抄进记录
    m_status.strHint = m_status.lstAdvice.isEmpty()
        ? QCoreApplication::translate("CalibPointSession", "%1 个点，残差 RMS %2 mm、最大 %3 mm，可以保存")
              .arg(m_status.nEnabled).arg(m_status.dRmsMm, 0, 'g', 4).arg(m_status.dMaxMm, 0, 'g', 4)
        : QCoreApplication::translate("CalibPointSession", "%1 个点，残差 RMS %2 mm、最大 %3 mm；有 %4 条建议待处理")
              .arg(m_status.nEnabled).arg(m_status.dRmsMm, 0, 'g', 4).arg(m_status.dMaxMm, 0, 'g', 4)
              .arg(m_status.lstAdvice.size());
}

}   // namespace quartz::vision
