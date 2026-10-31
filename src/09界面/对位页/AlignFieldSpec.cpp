// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位界面的字段表与 JSON 路径读写（说明见 AlignFieldSpec.h）
#include "AlignFieldSpec.h"

#include <QCoreApplication>   // QCoreApplication::translate：字段显示名与说明的翻译
#include <QJsonArray>         // 路径上的数组
#include <QJsonDocument>      // 对象 / 数组的紧凑文本
#include <QRegularExpression>  // 路径段解析
#include <QStringList>        // 路径段

namespace quartz::ui {

namespace {

// 20261005 ZJH 一个路径段：键名 + 跟在后面的下标（如 offsets[3][1] → 键 offsets、下标 {3, 1}）
struct PathSeg {
    QString strKey;        // 20261005 ZJH 对象键（第一段必有；纯下标段不允许）
    QVector<int> vecIdx;   // 20261005 ZJH 依次进入的数组下标
};

// 20261005 ZJH 把路径拆成段。语法：段之间「.」，段 = 键名 + 零个或多个 [非负整数]。写错返回假
bool parsePath(const QString& strPath, QVector<PathSeg>* pOut) {
    static const QRegularExpression s_reSeg(QStringLiteral(R"re(^([A-Za-z_][A-Za-z0-9_]*)((?:\[\d+\])*)$)re"));   // 20261005 ZJH 一段的形状
    static const QRegularExpression s_reIdx(QStringLiteral(R"re(\[(\d+)\])re"));                                  // 20261005 ZJH 一个下标
    pOut->clear();                                                        // 20261005 ZJH 清空输出
    if (strPath.isEmpty()) {                                              // 20261005 ZJH 空路径：没有目标
        return false;                                                     // 20261005 ZJH 写错
    }
    const QStringList lstParts = strPath.split(QLatin1Char('.'));         // 20261005 ZJH 按点拆段
    for (const QString& strPart : lstParts) {                             // 20261005 ZJH 逐段解析，边界 = 段数
        const QRegularExpressionMatch m = s_reSeg.match(strPart);         // 20261005 ZJH 匹配一段
        if (!m.hasMatch()) {                                              // 20261005 ZJH 形状不对（空段、带空格、下标非数字）
            return false;                                                 // 20261005 ZJH 写错
        }
        PathSeg seg;                                                      // 20261005 ZJH 这一段
        seg.strKey = m.captured(1);                                       // 20261005 ZJH 键名
        for (auto it = s_reIdx.globalMatch(m.captured(2)); it.hasNext();) {   // 20261005 ZJH 逐个下标
            seg.vecIdx.push_back(it.next().captured(1).toInt());          // 20261005 ZJH 收下标（\d+ 已保证非负）
        }
        pOut->push_back(seg);                                             // 20261005 ZJH 收段
    }
    return true;   // 20261005 ZJH 解析成功
}

// 20261005 ZJH 按「段 nSeg 的第 nIdx 个下标」把路径展开成一串步骤：每步要么是对象键、要么是数组下标
struct PathStep {
    bool bIsKey = true;   // 20261005 ZJH 真 = 对象键；假 = 数组下标
    QString strKey;       // 20261005 ZJH 对象键
    int nIndex = 0;       // 20261005 ZJH 数组下标
};

// 20261005 ZJH 段 → 步骤序列
QVector<PathStep> stepsOf(const QVector<PathSeg>& vecSegs) {
    QVector<PathStep> vecSteps;                      // 20261005 ZJH 结果
    for (const PathSeg& seg : vecSegs) {             // 20261005 ZJH 逐段
        PathStep stepKey;                            // 20261005 ZJH 键步骤
        stepKey.bIsKey = true;                       // 20261005 ZJH 是对象键
        stepKey.strKey = seg.strKey;                 // 20261005 ZJH 键名
        vecSteps.push_back(stepKey);                 // 20261005 ZJH 收下
        for (const int nIdx : seg.vecIdx) {          // 20261005 ZJH 逐个下标
            PathStep stepIdx;                        // 20261005 ZJH 下标步骤
            stepIdx.bIsKey = false;                  // 20261005 ZJH 是数组下标
            stepIdx.nIndex = nIdx;                   // 20261005 ZJH 下标
            vecSteps.push_back(stepIdx);             // 20261005 ZJH 收下
        }
    }
    return vecSteps;   // 20261005 ZJH 返回步骤序列
}

// 20261005 ZJH 递归写：在 *pCur 上按 vecSteps[nAt..] 写 value。对象键不在会新建（中间层建空对象 / 空数组按下一步种类），数组不自动加长
bool setAt(QJsonValue* pCur, const QVector<PathStep>& vecSteps, int nAt, const QJsonValue& value, QString* pErr) {
    if (nAt >= vecSteps.size()) {   // 20261005 ZJH 走到头：这里就是目标
        *pCur = value;              // 20261005 ZJH 写值
        return true;                // 20261005 ZJH 成功
    }
    const PathStep& step = vecSteps.at(nAt);   // 20261005 ZJH 这一步
    if (step.bIsKey) {                         // 20261005 ZJH 对象键
        if (!pCur->isObject() && !pCur->isUndefined() && !pCur->isNull()) {   // 20261005 ZJH 已有值却不是对象：路径与数据形状对不上
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "路径上的「%1」不是对象").arg(step.strKey);   // 20261005 ZJH 调用方要原因才写
            return false;                                                     // 20261005 ZJH 失败
        }
        QJsonObject o = pCur->toObject();                    // 20261005 ZJH 取对象（不在 = 空对象）
        QJsonValue vChild = o.value(step.strKey);            // 20261005 ZJH 子值（不在 = Undefined）
        if (!setAt(&vChild, vecSteps, nAt + 1, value, pErr)) {   // 20261005 ZJH 往下写
            return false;                                    // 20261005 ZJH 下层失败
        }
        o.insert(step.strKey, vChild);                       // 20261005 ZJH 写回子值
        *pCur = o;                                           // 20261005 ZJH 写回对象
        return true;                                         // 20261005 ZJH 成功
    }
    if (!pCur->isArray()) {   // 20261005 ZJH 要进数组却不是数组：数组不凭空建（不知道该多长）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "路径上的第 %1 项不是数组").arg(step.nIndex);   // 20261005 ZJH 调用方要原因才写
        return false;         // 20261005 ZJH 失败
    }
    QJsonArray arr = pCur->toArray();                        // 20261005 ZJH 取数组
    if (step.nIndex < 0 || step.nIndex >= arr.size()) {      // 20261005 ZJH 下标越界：不自动加长（25 组补偿表加长就是坏数据）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "下标 %1 越界（数组长 %2）").arg(step.nIndex).arg(arr.size());   // 20261005 ZJH 调用方要原因才写
        return false;                                        // 20261005 ZJH 失败
    }
    QJsonValue vChild = arr.at(step.nIndex);                 // 20261005 ZJH 子值
    if (!setAt(&vChild, vecSteps, nAt + 1, value, pErr)) {   // 20261005 ZJH 往下写
        return false;                                        // 20261005 ZJH 下层失败
    }
    arr.replace(step.nIndex, vChild);                        // 20261005 ZJH 写回子值
    *pCur = arr;                                             // 20261005 ZJH 写回数组
    return true;                                             // 20261005 ZJH 成功
}

// 20261005 ZJH 造一个字段描述（数值类）
AlignFieldSpec numField(const char* szPath, const QString& strGroup, const QString& strLabel, AlignFieldKind eKind,
                        double dMin, double dMax, int nDecimals, const QString& strUnit, const QString& strHint) {
    AlignFieldSpec s;                         // 20261005 ZJH 结果
    s.strPath = QString::fromLatin1(szPath);  // 20261005 ZJH 路径（ASCII）
    s.strGroup = strGroup;                    // 20261005 ZJH 分组
    s.strLabel = strLabel;                    // 20261005 ZJH 显示名
    s.eKind = eKind;                          // 20261005 ZJH 编辑器种类
    s.dMin = dMin;                            // 20261005 ZJH 下限
    s.dMax = dMax;                            // 20261005 ZJH 上限
    s.nDecimals = nDecimals;                  // 20261005 ZJH 小数位
    s.strUnit = strUnit;                      // 20261005 ZJH 单位
    s.strHint = strHint;                      // 20261005 ZJH 说明
    return s;                                 // 20261005 ZJH 返回
}

// 20261005 ZJH 造一个字段描述（布尔 / 文本 / 只读 / 通道这类不带范围的）
AlignFieldSpec plainField(const char* szPath, const QString& strGroup, const QString& strLabel, AlignFieldKind eKind, const QString& strHint) {
    return numField(szPath, strGroup, strLabel, eKind, 0.0, 0.0, 0, QString(), strHint);   // 20261005 ZJH 范围不用
}

// 20261005 ZJH 造一个枚举字段
AlignFieldSpec enumField(const char* szPath, const QString& strGroup, const QString& strLabel, const QVector<QPair<int, QString>>& vecItems,
                         const QString& strHint) {
    AlignFieldSpec s = plainField(szPath, strGroup, strLabel, AlignFieldKind::Enum, strHint);   // 20261005 ZJH 基本项
    s.vecEnum = vecItems;                                                                       // 20261005 ZJH 枚举项
    return s;                                                                                   // 20261005 ZJH 返回
}

// 20261005 ZJH 平台轴方向的两个取值（平台轴只认 ±1，07 §5.3）
QVector<QPair<int, QString>> dirItems() {
    // 20261031 ZJH 两项：正一为与平台坐标同向，负一为反向
    return {{1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "+1（与平台坐标同向）")},
            {-1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "−1（与平台坐标反向）")}};   // 20261005 ZJH 返回两项
}

// 20261005 ZJH 平台类型 0..14（BV PlatformType 原值；P1 只实现 0 = XYD）
QVector<QPair<int, QString>> platformTypeItems() {
    // 20261031 ZJH 平台类型 0 到 14 的显示名，序号照 BV 原值
    return {{0, QStringLiteral("XYD")}, {1, QStringLiteral("X1X2Y (UVW)")}, {2, QStringLiteral("XY1Y2 (UVW)")}, {3, QStringLiteral("XY")},
            {4, QStringLiteral("YX1X2PD")}, {5, QStringLiteral("YDPX1X2")}, {6, QStringLiteral("DXY")}, {7, QStringLiteral("XD")},
            {8, QStringLiteral("YD")}, {9, QStringLiteral("XDPY")}, {10, QStringLiteral("XDPY1")}, {11, QStringLiteral("XYPD")},
            {12, QStringLiteral("X")}, {13, QStringLiteral("Y")}, {14, QStringLiteral("X1X2Y1Y2 (UVW)")}};   // 20261005 ZJH 返回 15 项
}

// 20261005 ZJH D 轴驱动方式
QVector<QPair<int, QString>> dDriveItems() {
    // 20261031 ZJH 两项：直接驱动与直线驱动
    return {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "直接驱动（读数即角度）")},
            {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "直线驱动（读数是推杆行程 mm）")}};   // 20261005 ZJH 返回两项
}

// 20261005 ZJH 直线驱动形式
QVector<QPair<int, QString>> dLineItems() {
    // 20261031 ZJH 两项：固定型与滑动型
    return {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "固定型（tan）")},
            {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "滑动型（sin）")}};   // 20261005 ZJH 返回两项
}

// 20261005 ZJH 往字段表里追加一组平台字段（平台本体与中间平台同一套键；bWithCam 只有平台本体带相机安装）
void appendPlatformFields(QVector<AlignFieldSpec>* pVec, const char* szPrefix, const QString& strGroup, bool bWithCam) {
    const QString strPrefix = QString::fromLatin1(szPrefix);   // 20261005 ZJH platform 或 midPlatform
    // 20261005 ZJH 路径要是 const char*：先拼成 Latin1 字节再交给造字段的函数（字段路径全是 ASCII）
    const auto fnPath = [&strPrefix](const char* szKey) { return (strPrefix + QLatin1Char('.') + QString::fromLatin1(szKey)).toLatin1(); };
    pVec->push_back(enumField(fnPath("type").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.type
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "平台类型"), platformTypeItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "PlatformType。Quartz 现只支持 0 = XYD，其余类型引擎拒绝装配")));
    pVec->push_back(enumField(fnPath("dirX").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.dirX
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "X 轴方向"), dirItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "XCType：PLC 轴正向与平台坐标正向相同取 +1，相反取 −1")));
    pVec->push_back(enumField(fnPath("dirY").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.dirY
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "Y 轴方向"), dirItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "YCType：平台坐标 Y 向下；缺省 −1")));
    pVec->push_back(enumField(fnPath("dirD").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.dirD
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "D 轴方向"), dirItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "DCType：平台坐标 D 顺时针为正；缺省 −1")));
    pVec->push_back(enumField(fnPath("dDrive").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.dDrive
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "D 驱动"), dDriveItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "DDType")));
    pVec->push_back(enumField(fnPath("dLine").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.dLine
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "直线驱动形式"), dLineItems(),
                              QCoreApplication::translate("quartz::ui::AlignFieldSpec", "DDLineType：只在直线驱动时起作用")));
    pVec->push_back(numField(fnPath("rLength").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.rLength
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "直线驱动臂长"), AlignFieldKind::Double, 0.0, 1.0e6, 6,
                             QStringLiteral("mm"),
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "RLength：直线驱动换算角度用；缺省 100")));
    if (bWithCam) {   // 20261005 ZJH 只有平台本体带相机安装方式
        pVec->push_back(enumField(fnPath("camPlatformType").constData(), strGroup,   // 20261005 ZJH 字段 <平台>.camPlatformType
                                  QCoreApplication::translate("quartz::ui::AlignFieldSpec", "相机安装"),
                                  {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "独立固定")},
                                   {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "独立 X 轴")},
                                   {2, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "独立 XY 轴")},
                                   {3, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "共享平台 X 轴")}},
                                  QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CamPlatformType。Quartz 现只支持独立固定")));
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 字段表
// ---------------------------------------------------------------------------

QVector<AlignFieldSpec> alignSystemFieldSpecs() {
    const QString strGroup = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "系统（全部对位工位共用）");   // 20261005 ZJH 分组
    QVector<AlignFieldSpec> vec;   // 20261005 ZJH 结果
    vec.push_back(numField("commXYUnitExp", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "XY 整数化指数"),   // 20261005 ZJH 字段 commXYUnitExp
                           AlignFieldKind::Int, -9, 9, 0, QString(),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommXYUnitExp：发 PLC 的整数 = 值 × 10^指数（工位没开「用工位自己的指数」时用它）")));
    vec.push_back(numField("commDUnitExp", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "D 整数化指数"),   // 20261005 ZJH 字段 commDUnitExp
                           AlignFieldKind::Int, -9, 9, 0, QString(),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommDUnitExp：角度的整数化指数")));
    vec.push_back(numField("commDelayMs", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "发送延时"),   // 20261005 ZJH 字段 commDelayMs
                           AlignFieldKind::Int, 0, 600000, 0, QStringLiteral("ms"),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommDelay。暂不执行发送延时（导入报告里列为不支持）")));
    vec.push_back(numField("maxFaJobNums", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "品种数（大品种数）"),   // 20261005 ZJH 字段 maxFaJobNums
                           AlignFieldKind::Int, 0, 9999, 0, QString(),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "nMaxFAJobNums。品种只补不删：调大会在下次装配时补缺省品种，调小不删")));
    vec.push_back(numField("maxChildJobNums", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "每个大品种的小品种数"),   // 20261005 ZJH 字段 maxChildJobNums
                           AlignFieldKind::Int, 0, 9999, 0, QString(),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "MaxChildJobNums：只在工位开了「大小品种」时生效")));
    vec.push_back(plainField("checkModeOnly", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "只用检查模式"),   // 20261005 ZJH 字段 checkModeOnly
                             AlignFieldKind::Bool,
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CheckModeOnly：装载品种时强制检查模式（BV 读写都强制为真）")));
    // 20261007 ZJH P2-5b μm 显示（BV Change2um，S-CFG-19 / UI-17）
    vec.push_back(plainField("change2um", strGroup, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度与补偿按 μm 显示"),   // 20261007 ZJH 字段 change2um
                             AlignFieldKind::Bool,
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "Change2um：品种页的精度、基础补偿、补偿 1..25 的 X / Y 以 μm 显示（2 位小数），θ 仍为度；"
                                                         "存储始终是 mm，补偿上限按 mm 判（修正 BV 拿 μm 比 mm 的缺陷）")));
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 一个对位工位的结构字段：工位、平台与中间平台、位置与相机、PLC 通信、兼容修正开关、平台选项
QVector<AlignFieldSpec> alignWorkstationFieldSpecs() {
    QVector<AlignFieldSpec> vec;   // 20261005 ZJH 结果
    // 20261005 ZJH ---- 工位 ----
    const QString strGrpWs = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "工位");   // 20261005 ZJH 分组
    vec.push_back(plainField("name", strGrpWs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "工位标识"), AlignFieldKind::ReadOnly,   // 20261005 ZJH 字段 name
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "也是运行数据目录名 recipes/align/<工位>/，改名会让数据对不上，这里不让改")));
    vec.push_back(plainField("bvIndex", strGrpWs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "BV 序号"), AlignFieldKind::ReadOnly,   // 20261005 ZJH 字段 bvIndex
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "BV 的 WS<g>（导入时定下）")));
    vec.push_back(plainField("displayName", strGrpWs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "显示名"), AlignFieldKind::Text,   // 20261005 ZJH 字段 displayName
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "BV 的 PlatformCustomName，如「预对位」")));
    // 20261005 ZJH ---- 平台本体与中间平台 ----
    appendPlatformFields(&vec, "platform", QCoreApplication::translate("quartz::ui::AlignFieldSpec", "平台"), true);
    appendPlatformFields(&vec, "midPlatform", QCoreApplication::translate("quartz::ui::AlignFieldSpec", "中间平台（通信换算用）"), false);  // 20261031 ZJH 中间平台同一套键，不带相机安装
    // 20261005 ZJH ---- 位置与相机 ----
    const QString strGrpPos = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "位置与相机");   // 20261005 ZJH 分组
    vec.push_back(numField("posNum", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "位置数"), AlignFieldKind::Int, 1, 16, 0, QString(),   // 20261005 ZJH 字段 posNum
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "PosNum。不分离 ≤ 8；分离时只能是 4、6…16。P1 只做每侧 1 或 2 个点。调小会删掉多出的位置映射")));
    vec.push_back(numField("camNum", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "相机数"), AlignFieldKind::Int, 1, 10, 0, QString(),   // 20261005 ZJH 字段 camNum
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CamNum：不能多于位置数；分离时至少 2")));
    vec.push_back(plainField("targetObjectSeparate", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标 / 对象分离"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 targetObjectSeparate
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "TargetObjectCamSeparate：分离时位置 [0, N/2) 是对象、[N/2, N) 是目标")));
    vec.push_back(enumField("targetMoveType", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标随平台移动"),   // 20261005 ZJH 字段 targetMoveType
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "不随平台")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "随平台")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlignerTargetMoveType：决定目标轴修正用哪个对象轴位")));
    vec.push_back(plainField("shareCamSystem", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "共享相机系统"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 shareCamSystem
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "ShareCamSystem")));
    vec.push_back(plainField("productFaChd", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "大小品种"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 productFaChd
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "EnableProductFaChd：品种数 = 大品种数 × 小品种数")));
    vec.push_back(numField("calibExtensionNum", strGrpPos, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "多标定扩展数"), AlignFieldKind::Int, 0, 3, 0, QString(),   // 20261005 ZJH 字段 calibExtensionNum
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "0 = 不启用；1..3 = 每个位置另有几组多标定扩展槽（P2 起执行）")));
    // 20261005 ZJH ---- PLC 通信 ----
    const QString strGrpComm = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "PLC 通信");   // 20261005 ZJH 分组
    vec.push_back(plainField("comm.channel", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "PLC 通道"), AlignFieldKind::Channel,   // 20261005 ZJH 字段 comm.channel
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "方案 comm 段里的通道名（传输与帧在那里配；同一台 PLC 不配两份）")));
    vec.push_back(enumField("comm.protocol", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "协议号"),   // 20261005 ZJH 字段 comm.protocol
                            {{65, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "65 基恩士上位链路（网口）")},
                             {62, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "62 基恩士上位链路（串口）")},
                             {34, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "34 三菱 MC 3E 二进制（网口）")},
                             {36, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "36 三菱 MC 3E 二进制（UDP）")},
                             {64, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "64 基恩士走 MC 3E")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "BV ProtocolType（记录来源）。Quartz 现只支持这五种")));
    vec.push_back(enumField("comm.regType", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "寄存器形态"),   // 20261005 ZJH 字段 comm.regType
                            {{1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "双字")},
                             {0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "单字")}},   // 20261006 ZJH P2-2c：单字已执行，去掉「P1 末段」
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "RegiterType（原拼写）")));
    vec.push_back(plainField("comm.combined", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "合帧（读写轴位随指令）"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 comm.combined
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "ReadWriteAxisPosWithCmd：关 = 分体")));
    vec.push_back(plainField("comm.orderYxd", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "参数槽 YXD 顺序"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 comm.orderYxd
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CmdParamOrderType = 1")));
    vec.push_back(numField("comm.regAddress", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "基址 B"), AlignFieldKind::Int, 0, 9999999, 0, QString(),   // 20261005 ZJH 字段 comm.regAddress
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "RegAddress：本工位寄存器块的起始字地址（块长 88 字）")));
    vec.push_back(numField("comm.tempRegAddress", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "临时区 T"), AlignFieldKind::Int, 0, 9999999, 0, QString(),   // 20261005 ZJH 字段 comm.tempRegAddress
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "TempRegAddress：绝对地址（不加 B）")));
    vec.push_back(plainField("comm.usePlatformComm", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "用工位自己的整数化指数"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 comm.usePlatformComm
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "UsePlatformComm：开 = 用下面三个工位指数；关 = 用系统的 XY / D 指数")));
    vec.push_back(numField("comm.unitExpX", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "工位 X 指数"), AlignFieldKind::Int, -9, 9, 0, QString(),   // 20261005 ZJH 字段 comm.unitExpX
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommXUnitExp（缺省 4）")));
    vec.push_back(numField("comm.unitExpY", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "工位 Y 指数"), AlignFieldKind::Int, -9, 9, 0, QString(),   // 20261005 ZJH 字段 comm.unitExpY
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommYUnitExp（缺省 4）")));
    vec.push_back(numField("comm.unitExpD", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "工位 D 指数"), AlignFieldKind::Int, -9, 9, 0, QString(),   // 20261005 ZJH 字段 comm.unitExpD
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "CommDUnitExp（缺省 5）")));
    vec.push_back(enumField("comm.rePlcSymbol", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度未达回码"),   // 20261005 ZJH 字段 comm.rePlcSymbol
                            {{2, QStringLiteral("2")}, {3, QStringLiteral("3")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "RePlcSymbol：对位精度未达时回给 PLC 的码（缺键 2）")));
    vec.push_back(enumField("comm.rePlcSymbolFtoc", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "FTOC 成功回码"),   // 20261005 ZJH 字段 comm.rePlcSymbolFtoc
                            {{0, QStringLiteral("0")}, {1, QStringLiteral("1")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "RePlcSymbolFTOC（缺键 0）")));
    vec.push_back(plainField("comm.visionOnlineStatus", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "写视觉在线状态"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 comm.visionOnlineStatus
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "VisionOnLineStatus：运行 1 / 停止 2 / 退出 3 写到 B+48")));
    vec.push_back(plainField("comm.useSpecialComm", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "FCHK 特殊握手"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 comm.useSpecialComm
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "UseSpecialComm")));
    vec.push_back(numField("comm.maxReadRegs", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "单次读上限"), AlignFieldKind::Int, 1, 9999, 0,   // 20261005 ZJH 字段 comm.maxReadRegs
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "字"),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "MaxReadRegAddrNum（缺省 200）")));
    vec.push_back(numField("comm.maxWriteRegs", strGrpComm, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "单次写上限"), AlignFieldKind::Int, 1, 9999, 0,   // 20261005 ZJH 字段 comm.maxWriteRegs
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "字"),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "MaxWriteRegAddrNum（缺省 200；长块分包）")));
    // 20261005 ZJH ---- 兼容 / 修正开关（缺省一律照抄 BV，见差异登记表）----
    const QString strGrpCompat = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "兼容 / 修正开关（缺省照抄 BV）");   // 20261005 ZJH 分组
    vec.push_back(plainField("comm.fixFobjAfterSearchBlock", strGrpCompat, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "X-28 修正：FOBJ 拍完即对位块"),   // 20261005 ZJH 字段 comm.fixFobjAfterSearchBlock
                             AlignFieldKind::Bool, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "开 = 按意图修正；关 = 照抄 BV")));
    vec.push_back(plainField("comm.compatSingleFgtcDwordCode", strGrpCompat, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "X-39 兼容：单字 FGTC 收双字码"),   // 20261005 ZJH 字段 comm.compatSingleFgtcDwordCode
                             AlignFieldKind::Bool, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "关 = 单字 FGTC 收 69（照抄 BV）")));
    vec.push_back(plainField("comm.openLinkOnAnyRead", strGrpCompat, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "E1 开链路扩到所有读"),   // 20261005 ZJH 字段 comm.openLinkOnAnyRead
                             AlignFieldKind::Bool, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "关 = 照 BV 只在轮询读指令块时开链路")));
    vec.push_back(plainField("comm.replyFailInsteadOfSilence", strGrpCompat, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "X-55 修正：不回复改回失败"),   // 20261005 ZJH 字段 comm.replyFailInsteadOfSilence
                             AlignFieldKind::Bool, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "开 = 设计内的不回复改为回失败（PLC 会收到 BV 从不发的失败码）")));
    // 20261005 ZJH ---- 平台选项（P1 用到的子集）----
    const QString strGrpOpt = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "平台选项");   // 20261005 ZJH 分组
    vec.push_back(numField("options.offsetMaxX", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿上限 X"), AlignFieldKind::Double, 0.0, 1.0e6, 6,   // 20261005 ZJH 字段 options.offsetMaxX
                           QStringLiteral("mm"), QCoreApplication::translate("quartz::ui::AlignFieldSpec", "OffsetMaxX：品种补偿与 FOFS 的上限（|值| 超过即拒）")));
    vec.push_back(numField("options.offsetMaxY", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿上限 Y"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.offsetMaxY
                           QStringLiteral("mm"), QCoreApplication::translate("quartz::ui::AlignFieldSpec", "OffsetMaxY（BV 允许负数，负数让一切补偿都被拒）")));
    vec.push_back(numField("options.offsetMaxD", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿上限 θ"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.offsetMaxD
                           QStringLiteral("°"), QCoreApplication::translate("quartz::ui::AlignFieldSpec", "OffsetMaxD")));
    vec.push_back(numField("options.axisMoveMaxX", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞上限 X"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMaxX
                           QStringLiteral("mm"), QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AxisMoveMaxX：超限回 7002、不发 MMVA；上限必须大于下限")));
    vec.push_back(numField("options.axisMoveMinX", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞下限 X"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMinX
                           QStringLiteral("mm"), QString()));
    vec.push_back(numField("options.axisMoveMaxY", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞上限 Y"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMaxY
                           QStringLiteral("mm"), QString()));
    vec.push_back(numField("options.axisMoveMinY", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞下限 Y"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMinY
                           QStringLiteral("mm"), QString()));
    vec.push_back(numField("options.axisMoveMaxD", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞上限 θ"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMaxD
                           QStringLiteral("°"), QString()));
    vec.push_back(numField("options.axisMoveMinD", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞下限 θ"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 options.axisMoveMinD
                           QStringLiteral("°"), QString()));
    vec.push_back(enumField("options.moveLimitJudgeMode", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "防撞判定方式"),   // 20261005 ZJH 字段 options.moveLimitJudgeMode
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "上下限")}, {1, QStringLiteral("UVWR")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "MoveLimitJudgeMode（UVWR 管控永不超限，照抄 BV）")));
    vec.push_back(plainField("options.alignOneTime", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "一次对位"), AlignFieldKind::Bool, QStringLiteral("AlignOneTime")));   // 20261005 ZJH 字段 options.alignOneTime
    vec.push_back(plainField("options.alignAfterSearch", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "拍完即对位"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.alignAfterSearch
                             QStringLiteral("EnableAlignAfterSearch")));
    vec.push_back(plainField("options.oneAlignPrecision", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "FACO 一次对位精度判定"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.oneAlignPrecision
                             QStringLiteral("OneAlignPrecision")));
    vec.push_back(plainField("options.autoCopyCalibData", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定结果自动复制"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.autoCopyCalibData
                             QStringLiteral("AutoCopyCalibData")));
    vec.push_back(plainField("options.calibSendRelativePos", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定走位发相对量"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.calibSendRelativePos
                             QStringLiteral("CalibSendRelativePos")));
    vec.push_back(plainField("options.calibChangeX", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定走位 X 取反"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.calibChangeX
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "只翻走位，不翻拟合与运行输出（K-08）")));
    vec.push_back(plainField("options.calibChangeY", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定走位 Y 取反"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 options.calibChangeY
    vec.push_back(plainField("options.calibChangeD", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定走位 θ 取反"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 options.calibChangeD
    vec.push_back(enumField("options.targetAutoCalibAlignMode", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标自标定对位模式"),   // 20261005 ZJH 字段 options.targetAutoCalibAlignMode
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "缺省（靠关联）")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象端对准后移到目标端")},
                             {2, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标端（同 1）")}},
                            QStringLiteral("TargetAutoCalibAlignMode")));
    vec.push_back(plainField("options.askStagePosEachMove", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "每次移动前先读轴位"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.askStagePosEachMove
                             QStringLiteral("AskStagePosEachMove")));
    vec.push_back(plainField("options.targetPosSame", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标拍照平台位置一致"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.targetPosSame
                             QStringLiteral("TargetPosSame")));
    vec.push_back(plainField("options.objectPosSame", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象拍照平台位置一致"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.objectPosSame
                             QStringLiteral("ObjectPosSame")));
    vec.push_back(plainField("options.searchShutter", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "按模板切换曝光"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.searchShutter
                             QStringLiteral("EnableSearchShutter")));
    vec.push_back(plainField("options.searchRetry", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "定位失败重拍"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.searchRetry
                             QStringLiteral("EnableSearchTimes")));
    vec.push_back(numField("options.searchTimes", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "重拍次数"), AlignFieldKind::Int, 1, 10, 0, QString(),   // 20261005 ZJH 字段 options.searchTimes
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "SearchTimes：1..10")));
    vec.push_back(plainField("options.saveAlignPos", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "落盘 SearchData"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.saveAlignPos
                             QStringLiteral("SaveAlignPos")));
    vec.push_back(plainField("options.searchCandidate", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "启用候补定位"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.searchCandidate
                             QStringLiteral("EnableSearchCindidate")));
    vec.push_back(plainField("options.exeObjectCheckWhenAlign", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象检查只在对位过程执行"),   // 20261005 ZJH 字段 options.exeObjectCheckWhenAlign
                             AlignFieldKind::Bool, QStringLiteral("ExeObjectCheckModeWhenAlign")));
    vec.push_back(plainField("options.exeTargetCheckWhenAlign", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标检查只在对位过程执行"),   // 20261005 ZJH 字段 options.exeTargetCheckWhenAlign
                             AlignFieldKind::Bool, QStringLiteral("ExeTargetCheckModeWhenAlign")));
    vec.push_back(plainField("options.benchTarget", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对位后保留目标结果"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.benchTarget
                             QStringLiteral("BenchTarget")));
    vec.push_back(plainField("options.benchObject", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对位后保留对象结果"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 options.benchObject
                             QStringLiteral("BenchObject")));
    // 20261007 ZJH P2-5b 手动选点（S-HSK-12、04 §4.6、QU-10）：定位重拍之后仍失败时在运行画面该位置的图上就地点选
    vec.push_back(plainField("options.manualAfTarSearchFail", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标定位失败手动选点"),   // 20261007 ZJH 字段
                             AlignFieldKind::Bool,
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "ManualAfTarSearchFail：目标重拍之后仍找不到时，运行画面在该位置的图上提示人点 Mark（不弹窗）")));
    vec.push_back(plainField("options.manualAfObjSearchFail", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象定位失败手动选点"),   // 20261007 ZJH 字段
                             AlignFieldKind::Bool, QStringLiteral("ManualAfObjSearchFail")));
    vec.push_back(plainField("options.setVisionManualSearchToPlc", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "手动选点通知 PLC"),   // 20261007 ZJH 字段
                             AlignFieldKind::Bool,
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "SetVisionManualSearchToPLC：等人点之前写 B+56 = 1（单字 B+23），结束写 0")));
    vec.push_back(numField("options.manualPickTimeoutMs", strGrpOpt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "手动选点等多久"), AlignFieldKind::Int,   // 20261007 ZJH 字段
                           1000, 600000, 0, QStringLiteral("ms"),
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "Quartz 加的上限（QU-10；BV 没有超时、不点就一直挂着）：到点按「没选」失败回复 PLC。缺省 60000 ms")));
    // 20261007 ZJH P2-5b D-149 修正开关（专家级，缺省假 = 照 BV）
    AlignFieldSpec specNow = plainField("options.applyVirtualParamsNow", strGrpOpt,   // 20261007 ZJH 字段
                                        QCoreApplication::translate("quartz::ui::AlignFieldSpec", "FVAS / FVPC 改了立刻生效（修正）"), AlignFieldKind::Bool,
                                        QCoreApplication::translate("quartz::ui::AlignFieldSpec", "D-149 修正开关（BV 没有）：PLC 的 FVAS 改的虚拟对象使能、FVPC 读入的产品尺寸，"
                                                                    "下一条指令就进对位计算。不勾 = 照 BV：要到切品种 / 重启 / 界面改品种参数才生效"));
    specNow.bExpert = true;   // 20261007 ZJH 专家级：勾「显示专家项」才摆
    vec.push_back(specNow);   // 20261031 ZJH 收进字段表
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 一个品种的即时字段：品种名、精度与次数、拍照延时、求解方式、补偿方式、目标补偿、候补模板
QVector<AlignFieldSpec> alignProductFieldSpecs() {
    QVector<AlignFieldSpec> vec;   // 20261005 ZJH 结果
    // 20261005 ZJH ---- 品种 ----
    const QString strGrpProd = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "品种");   // 20261005 ZJH 分组
    vec.push_back(plainField("name", strGrpProd, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "品种名"), AlignFieldKind::Text,   // 20261005 ZJH 字段 name
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "BV 新建品种叫 ------")));
    // 20261005 ZJH ---- 精度与次数 ----
    const QString strGrpPrec = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度与次数");   // 20261005 ZJH 分组
    vec.push_back(numField("precision[0]", strGrpPrec, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度 X"), AlignFieldKind::Double, 0.0, 1.0e6, 6,   // 20261005 ZJH 字段 precision[0]
                           QStringLiteral("mm"), QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlignPrecisionX：|偏差| ≤ 精度算到位（含等号）；只收非负")));
    vec.push_back(numField("precision[1]", strGrpPrec, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度 Y"), AlignFieldKind::Double, 0.0, 1.0e6, 6,   // 20261005 ZJH 字段 precision[1]
                           QStringLiteral("mm"), QString()));
    vec.push_back(numField("precision[2]", strGrpPrec, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "精度 θ"), AlignFieldKind::Double, 0.0, 1.0e6, 6,   // 20261005 ZJH 字段 precision[2]
                           QStringLiteral("°"), QString()));
    vec.push_back(numField("maxTimes", strGrpPrec, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "最多对位次数"), AlignFieldKind::Int, 0, 50, 0, QString(),   // 20261005 ZJH 字段 maxTimes
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlignMaxTime：界面只收 1..50。显示 0 的是导入的 BV 数据（只对一次、不验精度，照抄 X-49）")));
    vec.push_back(enumField("precisionType", strGrpPrec, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "一次对位精度口径"),   // 20261005 ZJH 字段 precisionType
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "比产品偏差")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "比平台偏差")}},
                            QStringLiteral("AlignerPrecisionType")));
    // 20261005 ZJH ---- 延时 ----
    const QString strGrpDelay = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "拍照延时");   // 20261005 ZJH 分组
    vec.push_back(numField("targetDelayMs", strGrpDelay, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标拍照前延时"), AlignFieldKind::Int, 0, 600000, 0,   // 20261005 ZJH 字段 targetDelayMs
                           QStringLiteral("ms"), QStringLiteral("SearchDelayTime")));
    vec.push_back(numField("objectDelayMs", strGrpDelay, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象拍照前延时"), AlignFieldKind::Int, 0, 600000, 0,   // 20261005 ZJH 字段 objectDelayMs
                           QStringLiteral("ms"), QStringLiteral("ObjectSearchDelayTime")));
    vec.push_back(plainField("objectDelay2Enable", strGrpDelay, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象第二次延时"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 objectDelay2Enable
                             QStringLiteral("EnableObjectSearchDelayTime2")));
    vec.push_back(numField("objectDelay2Ms", strGrpDelay, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象第二次延时"), AlignFieldKind::Int, 0, 600000, 0,   // 20261005 ZJH 字段 objectDelay2Ms
                           QStringLiteral("ms"), QStringLiteral("ObjectSearchDelayTime2")));
    // 20261005 ZJH ---- 求解 ----
    const QString strGrpSolve = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "求解方式");   // 20261005 ZJH 分组
    vec.push_back(enumField("mode2v2", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "2v2 对位方式"),   // 20261005 ZJH 字段 mode2v2
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "定位点中心对位")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "定位点基准 1")},
                             {2, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "定位点基准 2")},
                             {3, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "定位点 1 + 辅助点边 2")},
                             {4, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "辅助点边 1 + 定位点 2")},
                             {5, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "辅助点边对边（基准边 1）")},
                             {6, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "辅助点边对边（基准边 2）")},
                             {7, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "辅助点中心对位")},
                             {8, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "辅助点垂直中心对位")}},
                            QStringLiteral("Aligner2Vs2Type")));
    vec.push_back(enumField("moveType", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "移动类型"),   // 20261005 ZJH 字段 moveType
                            {{0, QStringLiteral("XYD")}, {1, QStringLiteral("XY")}, {2, QStringLiteral("XD")}, {3, QStringLiteral("YD")},
                             {4, QStringLiteral("X")}, {5, QStringLiteral("Y")}, {6, QStringLiteral("D")}},
                            QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlignerMoveType：求解只特判 XY（K-06）")));
    vec.push_back(numField("weight", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "权重"), AlignFieldKind::Double, 0.0, 1.0, 3, QString(),   // 20261005 ZJH 字段 weight
                           QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlignerWeight：0..1，只在带权重的方式里用")));
    vec.push_back(plainField("angleVertical", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "角度垂直"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 angleVertical
                             QStringLiteral("AlignAngleVertical")));
    vec.push_back(enumField("verticalMode", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "垂直模式"),   // 20261005 ZJH 字段 verticalMode
                            {{0, QStringLiteral("−90°")}, {1, QStringLiteral("+90°")},
                             {2, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "不变")}},
                            QStringLiteral("AlignAngleVecticalMode")));
    vec.push_back(enumField("rigidMethod", strGrpSolve, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "刚体最小二乘"),   // 20261005 ZJH 字段 rigidMethod
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "最小距离")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "平均距离")}},
                            QStringLiteral("AlignMethod")));
    // 20261005 ZJH ---- 补偿方式 ----
    const QString strGrpOfs = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿方式");   // 20261005 ZJH 分组
    vec.push_back(enumField("offsetCoord", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿坐标系"),   // 20261005 ZJH 字段 offsetCoord
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "Mark 坐标系")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "平台坐标系")},
                             {2, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "混合（角度按 Mark、XY 按平台）")},
                             {3, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对角 Mark 坐标系（P2）")},
                             {4, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对角 Mark 坐标系 2（P2）")}},
                            QStringLiteral("AlignOffsetCoordType")));
    vec.push_back(plainField("offsetReverseX", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿 X 取反"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 offsetReverseX
    vec.push_back(plainField("offsetReverseY", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿 Y 取反"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 offsetReverseY
    vec.push_back(plainField("offsetReverseD", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿 θ 取反"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 offsetReverseD
    vec.push_back(plainField("offsetSwapXY", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿 X / Y 对调"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 offsetSwapXY
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "先逐轴取反、后对调")));
    vec.push_back(plainField("outputReverseX", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "输出 X 反向"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 outputReverseX
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "AlnOffsetReverseX：只作用于运动量 O 与绝对位 A")));
    vec.push_back(plainField("outputReverseY", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "输出 Y 反向"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 outputReverseY
    vec.push_back(plainField("outputReverseD", strGrpOfs, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "输出 θ 反向"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 outputReverseD
    // 20261005 ZJH ---- 目标补偿 ----
    const QString strGrpTgt = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标补偿");   // 20261005 ZJH 分组
    vec.push_back(plainField("targetOffsetEnable", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "使用目标补偿多次对位"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 targetOffsetEnable
                             QStringLiteral("EnableAlnTargetOffset")));
    vec.push_back(numField("targetOffset[0]", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标补偿 X"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 targetOffset[0]
                           QStringLiteral("mm"), QStringLiteral("AlnTargetOffsetX")));
    vec.push_back(numField("targetOffset[1]", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标补偿 Y"), AlignFieldKind::Double, -1.0e6, 1.0e6, 6,   // 20261005 ZJH 字段 targetOffset[1]
                           QStringLiteral("mm"), QStringLiteral("AlnTargetOffsetY")));
    vec.push_back(plainField("targetOffsetToPlc", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "补偿后的绝对位作备用轴位发 PLC"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 targetOffsetToPlc
                             QStringLiteral("EnableAlnSendTargetOffsetToPLC")));
    vec.push_back(plainField("targetFixOffsetEnable", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标固定补偿"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 targetFixOffsetEnable
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "EnableAlnTargetFixOffset（分离平台，P2 求取）")));
    vec.push_back(enumField("targetFixOffsetType", strGrpTgt, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "固定补偿依据"),   // 20261005 ZJH 字段 targetFixOffsetType
                            {{0, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "按产品")},
                             {1, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "按二维码")}},
                            QStringLiteral("TargetFixOffsetType")));
    // 20261005 ZJH ---- 候补 ----
    const QString strGrpCand = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "候补模板");   // 20261005 ZJH 分组
    vec.push_back(plainField("target.candidateEnable", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补搜索"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 target.candidateEnable
                             QStringLiteral("TargetCandidateEnable")));
    vec.push_back(plainField("target.candidateSync", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标成对搜索"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 target.candidateSync
                             QCoreApplication::translate("quartz::ui::AlignFieldSpec", "TargetCandidateSync：所有位置同用一个候补号")));
    vec.push_back(plainField("target.candidateValid[1]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补 1 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 target.candidateValid[1]
    vec.push_back(plainField("target.candidateValid[2]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补 2 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 target.candidateValid[2]
    vec.push_back(plainField("target.candidateValid[3]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补 3 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 target.candidateValid[3]
    vec.push_back(plainField("target.candidateValid[4]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补 4 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 target.candidateValid[4]
    vec.push_back(plainField("object.candidateEnable", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补搜索"), AlignFieldKind::Bool,   // 20261005 ZJH 字段 object.candidateEnable
                             QStringLiteral("ObjectCandidateEnable")));
    vec.push_back(plainField("object.candidateSync", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象成对搜索"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 object.candidateSync
    vec.push_back(plainField("object.candidateValid[1]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补 1 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 object.candidateValid[1]
    vec.push_back(plainField("object.candidateValid[2]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补 2 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 object.candidateValid[2]
    vec.push_back(plainField("object.candidateValid[3]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补 3 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 object.candidateValid[3]
    vec.push_back(plainField("object.candidateValid[4]", strGrpCand, QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补 4 有效"), AlignFieldKind::Bool, QString()));   // 20261005 ZJH 字段 object.candidateValid[4]
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 位置映射表某一列在位置对象里的路径，不是一列返回空串
QString alignPositionColumnPath(AlignPosCol eCol) {
    switch (eCol) {   // 20261005 ZJH 列 → 位置对象里的路径
        case AlignPosCol::Station: return QStringLiteral("station");             // 20261005 ZJH Quartz 工位名
        case AlignPosCol::CamIndex: return QStringLiteral("camIndex");           // 20261005 ZJH 相机号
        case AlignPosCol::Enabled: return QStringLiteral("enabled");             // 20261005 ZJH 使能
        case AlignPosCol::TargetNode: return QStringLiteral("target.node");      // 20261005 ZJH 目标节点
        case AlignPosCol::TargetCand: return QStringLiteral("target.candidates");   // 20261005 ZJH 目标候补数
        case AlignPosCol::ObjectNode: return QStringLiteral("object.node");      // 20261005 ZJH 对象节点
        case AlignPosCol::ObjectCand: return QStringLiteral("object.candidates");   // 20261005 ZJH 对象候补数
        case AlignPosCol::CalibNode: return QStringLiteral("calib.node");        // 20261005 ZJH 标定节点
        case AlignPosCol::CalibCand: return QStringLiteral("calib.candidates");  // 20261005 ZJH 标定候补数
        case AlignPosCol::Count: break;                                          // 20261005 ZJH 不是一列
    }
    return QString();   // 20261005 ZJH 不是一列：空路径
}

// 20261031 ZJH 位置映射表某一列的表头，已翻译
QString alignPositionColumnTitle(AlignPosCol eCol) {
    switch (eCol) {   // 20261005 ZJH 列 → 表头
        case AlignPosCol::Station: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "Quartz 工位");     // 20261005 ZJH 工位
        case AlignPosCol::CamIndex: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "相机号");        // 20261005 ZJH 相机号
        case AlignPosCol::Enabled: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "使能");           // 20261005 ZJH 使能
        case AlignPosCol::TargetNode: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标 Mark 节点");   // 20261005 ZJH 目标节点
        case AlignPosCol::TargetCand: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "目标候补数");     // 20261005 ZJH 目标候补数
        case AlignPosCol::ObjectNode: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象 Mark 节点");   // 20261005 ZJH 对象节点
        case AlignPosCol::ObjectCand: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "对象候补数");     // 20261005 ZJH 对象候补数
        case AlignPosCol::CalibNode: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定 Mark 节点");   // 20261005 ZJH 标定节点
        case AlignPosCol::CalibCand: return QCoreApplication::translate("quartz::ui::AlignFieldSpec", "标定候补数");      // 20261005 ZJH 标定候补数
        case AlignPosCol::Count: break;                                                                                  // 20261005 ZJH 不是一列
    }
    return QString();   // 20261005 ZJH 不是一列：空表头
}

// 20261031 ZJH 补偿表一格的路径：表的键名加组号与轴号
QString alignOffsetPath(AlignOffsetTable eTable, int nGroup, int nAxis) {
    QString strKey;   // 20261005 ZJH 表的键名
    switch (eTable) {  // 20261005 ZJH 三张表各自的键
        case AlignOffsetTable::Offset: strKey = QStringLiteral("offsets"); break;              // 20261005 ZJH 补偿值 1..25
        case AlignOffsetTable::Bench: strKey = QStringLiteral("benchOffsets"); break;          // 20261005 ZJH 下料补偿
        case AlignOffsetTable::TargetFix: strKey = QStringLiteral("targetFixOffsets"); break;  // 20261005 ZJH 目标固定补偿
    }
    return QStringLiteral("%1[%2][%3]").arg(strKey).arg(nGroup).arg(nAxis);   // 20261005 ZJH 返回 键[组][轴]
}

// 20261031 ZJH 基础补偿一格的路径
QString alignBaseOffsetPath(int nAxis) {
    return QStringLiteral("baseOffset[%1]").arg(nAxis);   // 20261005 ZJH 返回 baseOffset[轴]
}

// 20261031 ZJH 路径是不是受补偿上限约束的补偿值，是则给出轴号
bool alignIsLimitedOffsetPath(const QString& strPath, int* pnAxis) {
    static const QRegularExpression s_reOffset(QStringLiteral(R"re(^offsets\[\d+\]\[(\d)\]$)re"));   // 20261005 ZJH 补偿值 1..25 的一格
    static const QRegularExpression s_reBase(QStringLiteral(R"re(^baseOffset\[(\d)\]$)re"));          // 20261005 ZJH 基础补偿的一格
    QRegularExpressionMatch m = s_reOffset.match(strPath);   // 20261005 ZJH 先试补偿表
    if (!m.hasMatch()) {                                     // 20261005 ZJH 不是补偿表
        m = s_reBase.match(strPath);                         // 20261005 ZJH 再试基础补偿
    }
    if (!m.hasMatch()) {   // 20261005 ZJH 都不是：不受补偿上限约束
        return false;      // 20261005 ZJH 返回假
    }
    const int nAxis = m.captured(1).toInt();   // 20261005 ZJH 轴号
    if (nAxis > 2) {                           // 20261005 ZJH 只有 X / Y / D 三轴
        return false;                          // 20261005 ZJH 返回假
    }
    if (pnAxis) *pnAxis = nAxis;   // 20261005 ZJH 调用方要轴号才给
    return true;                   // 20261005 ZJH 是受约束的补偿值
}

// ---------------------------------------------------------------------------
// 20261007 ZJH P2-5b μm 显示
// ---------------------------------------------------------------------------

bool alignUmScaledPath(const QString& strPath) {
    // 20261007 ZJH 精度 X / Y（BV 对位参数页精度框；θ 不换）
    if (strPath == QStringLiteral("precision[0]") || strPath == QStringLiteral("precision[1]")) {
        return true;  // 20261031 ZJH 精度的 X 与 Y 要换算
    }
    int nAxis = -1;   // 20261007 ZJH 补偿的轴号
    // 20261007 ZJH 基础补偿与补偿 1..25（受补偿上限约束的那几张）的 X / Y；下料 / 目标固定补偿不换（07 §8.4）
    return alignIsLimitedOffsetPath(strPath, &nAxis) && nAxis <= 1;
}

// 20261031 ZJH 路径是不是品种级相机表的曝光
bool alignShutterPath(const QString& strPath) {
    static const QRegularExpression s_re(QStringLiteral(R"re(^cameras\[\d+\]\.shutter$)re"));   // 20261026 ZJH 品种级相机表的曝光
    return s_re.match(strPath).hasMatch();   // 20261026 ZJH 整串匹配
}

// 20261031 ZJH 存储值换成显示值：曝光一律毫秒换微秒，μm 模式下要换算的乘 1000
double alignToDisplay(const QString& strPath, double dStore, bool bUm) {
    if (alignShutterPath(strPath)) return dStore * 1000.0;   // 20261026 ZJH P2-c4：曝光 ms → µs（与设备窗口、图像源页同一个单位；不看 μm 开关）
    return (bUm && alignUmScaledPath(strPath)) ? dStore * 1000.0 : dStore;   // 20261007 ZJH mm → μm（PRECISIONXYUNIT = 1000）
}

// 20261031 ZJH 显示值换回存储值：与上面互逆
double alignFromDisplay(const QString& strPath, double dDisplay, bool bUm) {
    if (alignShutterPath(strPath)) return dDisplay / 1000.0;   // 20261026 ZJH P2-c4：µs → ms（存盘照 BV 的 ms）
    return (bUm && alignUmScaledPath(strPath)) ? dDisplay / 1000.0 : dDisplay;   // 20261007 ZJH μm → mm
}

// 20261031 ZJH 某路径显示几位小数
int alignDisplayDecimals(const QString& strPath, bool bUm, int nDefault) {
    if (alignShutterPath(strPath)) return 1;      // 20261026 ZJH P2-c4：曝光 µs 一位小数（BV 曝光分辨率 0.01 ms = 10 µs，一位足够）
    if (!bUm) return nDefault;                    // 20261007 ZJH mm 模式：照原来的
    if (alignUmScaledPath(strPath)) return 2;     // 20261007 ZJH μm：%.2f（BV PRECISIONXYUNIT 显示）
    int nAxis = -1;                               // 20261007 ZJH 补偿的轴号
    // 20261007 ZJH 精度 θ 与补偿 θ：μm 模式下 BV 按 %.4f 显示（07 §8.4）
    if (strPath == QStringLiteral("precision[2]") || (alignIsLimitedOffsetPath(strPath, &nAxis) && nAxis == 2)) return 4;
    return nDefault;                              // 20261007 ZJH 其余（下料 / 目标固定补偿…）不变
}

// 20261031 ZJH 把字段规格换成当前单位下显示用的一份：上下限、小数位与单位
AlignFieldSpec alignFieldForDisplay(const AlignFieldSpec& spec, bool bUm) {
    AlignFieldSpec s = spec;                                       // 20261007 ZJH 拷一份改
    if (!bUm) return s;                                            // 20261007 ZJH mm 模式：原样
    if (alignUmScaledPath(s.strPath)) {                            // 20261007 ZJH 要换算的
        s.dMin = alignToDisplay(s.strPath, s.dMin, true);          // 20261007 ZJH 下限 × 1000
        s.dMax = alignToDisplay(s.strPath, s.dMax, true);          // 20261007 ZJH 上限 × 1000
        s.nDecimals = 2;                                           // 20261007 ZJH 2 位
        s.strUnit = QStringLiteral("μm");                          // 20261007 ZJH 单位
        return s;                                                  // 20261007 ZJH 交回
    }
    s.nDecimals = alignDisplayDecimals(s.strPath, true, s.nDecimals);   // 20261007 ZJH θ 4 位，其余不变
    return s;                                                      // 20261007 ZJH 交回
}

// ---------------------------------------------------------------------------
// 20261005 ZJH JSON 路径读写
// ---------------------------------------------------------------------------

QJsonValue alignJsonGet(const QJsonObject& root, const QString& strPath) {
    QVector<PathSeg> vecSegs;                     // 20261005 ZJH 路径段
    if (!parsePath(strPath, &vecSegs)) {          // 20261005 ZJH 路径写错
        return QJsonValue(QJsonValue::Undefined);  // 20261005 ZJH 不通
    }
    QJsonValue cur(root);                         // 20261005 ZJH 从根出发
    for (const PathStep& step : stepsOf(vecSegs)) {   // 20261005 ZJH 逐步走
        if (step.bIsKey) {                        // 20261005 ZJH 对象键
            if (!cur.isObject()) {                // 20261005 ZJH 当前不是对象：不通
                return QJsonValue(QJsonValue::Undefined);   // 20261005 ZJH 返回不存在
            }
            cur = cur.toObject().value(step.strKey);        // 20261005 ZJH 进子值（不在 = Undefined）
            continue;                                       // 20261005 ZJH 下一步
        }
        const QJsonArray arr = cur.toArray();     // 20261005 ZJH 数组（不是数组时为空数组）
        if (!cur.isArray() || step.nIndex >= arr.size()) {  // 20261005 ZJH 不是数组或越界：不通
            return QJsonValue(QJsonValue::Undefined);       // 20261005 ZJH 返回不存在
        }
        cur = arr.at(step.nIndex);                // 20261005 ZJH 进元素
    }
    return cur;   // 20261005 ZJH 返回走到的值
}

// 20261031 ZJH 按路径往 JSON 对象里写一个值，在副本上写，成功才整体换掉
bool alignJsonSet(QJsonObject* pRoot, const QString& strPath, const QJsonValue& value, QString* pErr) {
    if (pRoot == nullptr) {   // 20261005 ZJH 防御：调用方写错
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "没有要改的对象");   // 20261005 ZJH 调用方要原因才写
        return false;         // 20261005 ZJH 失败
    }
    QVector<PathSeg> vecSegs;                 // 20261005 ZJH 路径段
    if (!parsePath(strPath, &vecSegs)) {      // 20261005 ZJH 路径写错
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "路径「%1」写错了").arg(strPath);   // 20261005 ZJH 调用方要原因才写
        return false;                         // 20261005 ZJH 失败
    }
    QJsonValue root(*pRoot);                  // 20261005 ZJH 在副本上写：失败时 *pRoot 不动
    QString strErr;                           // 20261005 ZJH 下层原因
    if (!setAt(&root, stepsOf(vecSegs), 0, value, &strErr)) {   // 20261005 ZJH 写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlignFieldSpec", "写不进「%1」：%2").arg(strPath, strErr);   // 20261005 ZJH 调用方要原因才写
        return false;                         // 20261005 ZJH 失败
    }
    *pRoot = root.toObject();   // 20261005 ZJH 成功才整体换掉
    return true;                // 20261005 ZJH 成功
}

// 20261031 ZJH JSON 值的审计与比对文本
QString alignJsonValueText(const QJsonValue& value) {
    switch (value.type()) {   // 20261005 ZJH 按类型出文本
        case QJsonValue::Undefined: return QStringLiteral("（未设）");   // 20261005 ZJH 不存在（审计原文，不翻译） i18n: skip
        case QJsonValue::Null: return QStringLiteral("null");            // 20261005 ZJH null（非有限数写盘时的样子）
        case QJsonValue::Bool: return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");   // 20261005 ZJH 布尔
        case QJsonValue::Double: return QString::number(value.toDouble(), 'g', 10);   // 20261005 ZJH 数字：10 位有效（整数照原样）
        case QJsonValue::String: return value.toString();                // 20261005 ZJH 串原样
        case QJsonValue::Array:                                          // 20261005 ZJH 数组：紧凑 JSON
            return QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));  // 20261031 ZJH 数组转紧凑 JSON 文本
        case QJsonValue::Object:                                         // 20261005 ZJH 对象：紧凑 JSON
            return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));  // 20261031 ZJH 对象转紧凑 JSON 文本
    }
    return QString();   // 20261005 ZJH 不会到这里
}

// 20261031 ZJH 两个 JSON 值逐叶比较，列出不同的叶子路径
QVector<QString> alignJsonDiffPaths(const QJsonValue& a, const QJsonValue& b, const QString& strBase) {
    QVector<QString> vecOut;   // 20261005 ZJH 不同的叶子路径
    if (a == b) {              // 20261005 ZJH 整个相等：没有不同
        return vecOut;         // 20261005 ZJH 返回空
    }
    if (a.isObject() && b.isObject()) {   // 20261005 ZJH 两边都是对象：按键逐个比
        const QJsonObject oa = a.toObject();   // 20261005 ZJH 左
        const QJsonObject ob = b.toObject();   // 20261005 ZJH 右
        QStringList lstKeys = oa.keys();       // 20261005 ZJH 左边的键
        for (const QString& strKey : ob.keys()) {   // 20261005 ZJH 补上右边独有的键
            if (!oa.contains(strKey)) lstKeys << strKey;   // 20261005 ZJH 左边没有才补
        }
        lstKeys.sort();                        // 20261005 ZJH 排序：审计顺序稳定
        for (const QString& strKey : lstKeys) {   // 20261005 ZJH 逐个键比，边界 = 键数
            const QString strChild = strBase.isEmpty() ? strKey : strBase + QLatin1Char('.') + strKey;   // 20261005 ZJH 子路径
            vecOut += alignJsonDiffPaths(oa.value(strKey), ob.value(strKey), strChild);                  // 20261005 ZJH 递归
        }
        return vecOut;   // 20261005 ZJH 返回
    }
    if (a.isArray() && b.isArray() && a.toArray().size() == b.toArray().size()) {   // 20261005 ZJH 两边是等长数组：按下标逐个比
        const QJsonArray arrA = a.toArray();   // 20261005 ZJH 左
        const QJsonArray arrB = b.toArray();   // 20261005 ZJH 右
        for (int i = 0; i < arrA.size(); ++i) {   // 20261005 ZJH 逐个元素，边界 = 长度
            vecOut += alignJsonDiffPaths(arrA.at(i), arrB.at(i), QStringLiteral("%1[%2]").arg(strBase).arg(i));   // 20261005 ZJH 递归
        }
        return vecOut;   // 20261005 ZJH 返回
    }
    vecOut.push_back(strBase);   // 20261005 ZJH 类型不同、标量不同、数组长度不同：这一处整段算一处不同
    return vecOut;               // 20261005 ZJH 返回
}

}  // namespace quartz::ui
