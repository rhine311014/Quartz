// 20261010 ZJH Q1-1 装配工位定义：JSON 读写与规则校验（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.1）
#include "AssemblyDef.h"
#include "AsmPlcCodec.h"      // 20261011 ZJH Q2a-T6 plcmap::kSpan：基址上界
#include "AsmMarkChain.h"     // 20261109 ZJH 卡槽名不能撞 Mark 工具链的固定节点名
#include "AsmStageMotion.h"   // 20261012 ZJH Q9a asmStageKindName：点名平台构型
#include "Solution.h"         // 20261010 ZJH 评审 I2：setAssemblyProduct 写回方案（20261102 ZJH 第 2 刀去掉了；setAssemblyMachine 照用）
#include "Station.h"          // vision::StationDef、kAssemblyKey
#include <QCoreApplication>   // QCoreApplication::translate：报错文字过翻译
#include <QJsonArray>         // 品种表、拍照位置表
#include <QHash>              // 20261014 ZJH Q11b 运动设备轴的占用表
#include <QPair>              // 20261018 ZJH Q13e-T4 数字 I/O 握手输出的（信号名, 线号）
#include <QSet>               // 名字唯一性检查
#include <algorithm>          // std::sort / std::unique
#include <cmath>              // std::isfinite：超限值必须有限

namespace quartz::assembly {

namespace {

// 20261010 ZJH 报错：写进 pErr（调用方可能不要原因，传空指针）
bool fail(QString* pErr, const QString& strWhy);

// 20261014 ZJH Q11a 评审 A-M6 / B-m4：映射区占用核对（asmCheckWordRangeClaims 的实现；定义按指针传，validate 自检时不拷整份定义）
bool checkWordClaims(const QVector<QPair<QString, const AssemblyDef*>>& vecDefs, QString* pErr) {
    // 20261014 ZJH 一块映射区：通道、[起, 止)、给人看的用处、是不是周期交换的块（地址用 64 位：没校验过的定义里基址可能接近 INT_MAX）
    struct Claim {
        QString strChannel;          // 20261014 ZJH 通道名（去首尾空白）
        qint64  nBegin = 0;          // 20261014 ZJH 起始地址
        qint64  nEnd = 0;            // 20261014 ZJH 结束地址（不含）
        QString strUse;              // 20261014 ZJH 用处：「装配1 的周期交换输出块」
        bool    bCyclic = false;     // 20261014 ZJH 周期交换的块（至少一边是它才比）
    };
    QVector<Claim> vec;   // 20261014 ZJH 全部映射区
    for (const auto& p : vecDefs) {   // 20261014 ZJH 逐个工位登记映射区
        const AssemblyDef& d = *p.second;                                          // 20261014 ZJH 这个装配工位
        const int nAxes = align::stageAxisCount(d.stage);                          // 20261014 ZJH 实轴根数
        const qint64 nSpan = nAxes == 4 ? plcmap::kSpan4 : plcmap::kSpan;          // 20261014 ZJH PLC 通用映射占的字数
        // 20261014 ZJH 用处的说法：工位名空（定义自检）时不带工位名
        const auto useOf = [&p](const QString& strWhat) {
            // 20261014 ZJH 工位名空：不带工位名
            return p.first.isEmpty() ? strWhat : QCoreApplication::translate("AssemblyDef", "%1 的%2").arg(p.first, strWhat);
        };
        if (d.motion.eKind == AsmMotionKind::Cyclic) {   // 20261014 ZJH 周期交换：输出块、输入块
            const QString strCh = d.motion.strChannel.trimmed();   // 20261014 ZJH 字读写通道
            const qint64 nOut = d.motion.cyclic.nOutBase;          // 20261014 ZJH 输出块基址
            const qint64 nIn = d.motion.cyclic.nInBase;            // 20261014 ZJH 输入块基址
            // 20261014 ZJH 输出块
            vec.append(Claim{strCh, nOut, nOut + cyclicmap::outWords(nAxes), useOf(QCoreApplication::translate("AssemblyDef", "周期交换输出块")), true});
            // 20261014 ZJH 输入块
            vec.append(Claim{strCh, nIn, nIn + cyclicmap::inWords(nAxes), useOf(QCoreApplication::translate("AssemblyDef", "周期交换输入块")), true});
        }
        const bool bPlcMotion = d.motion.eKind == AsmMotionKind::Plc;   // 20261014 ZJH 运动输出走 PLC 通用映射
        const bool bPlcCmd = d.plc.bEnabled;                            // 20261014 ZJH PLC 命令字触发
        const QString strMotionCh = d.motion.strChannel.trimmed();      // 20261014 ZJH 运动输出的通道
        const QString strCmdCh = d.plc.strChannel.trimmed();            // 20261014 ZJH 命令字的通道
        if (bPlcMotion && bPlcCmd && strMotionCh == strCmdCh && d.motion.nBase == d.plc.nBase) {   // 20261014 ZJH 共用一份映射：算一块
            // 20261014 ZJH 一块（用处说两者共用）
            vec.append(Claim{strCmdCh, d.plc.nBase, d.plc.nBase + nSpan,
                             useOf(QCoreApplication::translate("AssemblyDef", "运动输出与命令字触发（共用 PLC 通用映射）")), false});
        } else {                // 20261031 ZJH 不共用：各自登记
            if (bPlcMotion) {   // 20261014 ZJH 运动输出单用一份
                // 20261014 ZJH 登记运动输出的映射
                vec.append(Claim{strMotionCh, d.motion.nBase, d.motion.nBase + nSpan, useOf(QCoreApplication::translate("AssemblyDef", "运动输出（PLC 通用映射）")), false});
            }
            if (bPlcCmd) {      // 20261014 ZJH 命令字单用一份
                // 20261014 ZJH 登记命令字的映射
                vec.append(Claim{strCmdCh, d.plc.nBase, d.plc.nBase + nSpan, useOf(QCoreApplication::translate("AssemblyDef", "命令字触发（PLC 通用映射）")), false});
            }
        }
    }
    for (int i = 0; i < vec.size(); ++i) {   // 20261014 ZJH 两两比
        for (int j = i + 1; j < vec.size(); ++j) {   // 20261014 ZJH 与后面的每一块比
            const Claim& a = vec.at(i);   // 20261014 ZJH 先登记的一块
            const Claim& b = vec.at(j);   // 20261014 ZJH 后登记的一块
            if (!a.bCyclic && !b.bCyclic) continue;                                  // 20261014 ZJH PLC 通用映射之间不比
            if (a.strChannel.isEmpty() || a.strChannel != b.strChannel) continue;    // 20261014 ZJH 不同通道（空名由别的检查管）
            if (a.nEnd <= b.nBegin || b.nEnd <= a.nBegin) continue;                  // 20261014 ZJH 不重叠
            // 20261014 ZJH 叠了：点名通道、两个用处与地址（一次多参数替换：通道名、工位名是用户填的）
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "通道「%1」上「%2」（地址 %3–%4）与「%5」（地址 %6–%7）重叠了：两边会互相改写对方的字，把其中一个的基址改开")
                                  .arg(a.strChannel, a.strUse, QString::number(a.nBegin), QString::number(a.nEnd - 1), b.strUse, QString::number(b.nBegin),
                                       QString::number(b.nEnd - 1)));
        }
    }
    return true;   // 20261014 ZJH 两两不叠
}

// 20261031 ZJH 写出失败原因（调用方可传空指针不要）并返回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261010 ZJH 写出原因
    return false;               // 20261010 ZJH 统一返回失败，调用处一行 return fail(...)
}

// 20261010 ZJH 类型不对的统一说法：「装配定义的「键」应当是 X」
QString wrongType(const QString& strKey, const QString& strType) {
    return QCoreApplication::translate("AssemblyDef", "装配定义的「%1」应当是%2").arg(strKey, strType);   // 20261010 ZJH 点名键与期望类型
}

// 20261010 ZJH 读整数：缺键保持缺省；不是整数（含 1.5 这类小数）报错
bool readInt(const QJsonObject& o, const QString& strKey, const QString& strPath, int* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：保持调用方给的缺省值
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    const double d = v.toDouble();         // 20261010 ZJH 数值（不是数时为 0，下面先判类型）
    // 20261010 ZJH 不是数、或带小数、或超出 int：都算写错
    if (!v.isDouble() || d != std::floor(d) || d < -2147483648.0 || d > 2147483647.0) {
        // 20261031 ZJH 拒：点名路径，期望整数
        return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "整数")));
    }
    *pOut = static_cast<int>(d);   // 20261010 ZJH 写出
    return true;                   // 20261010 ZJH 成功
}

// 20261010 ZJH 读浮点：缺键保持缺省；不是数报错
bool readDouble(const QJsonObject& o, const QString& strKey, const QString& strPath, double* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：保持缺省
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isDouble()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "数")));   // 20261010 ZJH 不是数
    *pOut = v.toDouble();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

// 20261010 ZJH 读布尔：缺键保持缺省；不是布尔报错
bool readBool(const QJsonObject& o, const QString& strKey, const QString& strPath, bool* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：保持缺省
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isBool()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "true / false")));   // 20261010 ZJH 不是布尔
    *pOut = v.toBool();   // 20261010 ZJH 写出
    return true;          // 20261010 ZJH 成功
}

// 20261010 ZJH 读字符串：缺键保持缺省；不是字符串报错
bool readString(const QJsonObject& o, const QString& strKey, const QString& strPath, QString* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：保持缺省
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isString()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "文字")));   // 20261010 ZJH 不是字符串
    *pOut = v.toString();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

// 20261010 ZJH 读子对象：缺键给空对象；不是对象报错
bool readObject(const QJsonObject& o, const QString& strKey, QJsonObject* pOut, QString* pErr) {
    if (!o.contains(strKey)) { *pOut = QJsonObject(); return true; }   // 20261010 ZJH 缺键：空对象（各字段取缺省）
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isObject()) return fail(pErr, wrongType(strKey, QCoreApplication::translate("AssemblyDef", "对象")));   // 20261010 ZJH 不是对象
    *pOut = v.toObject();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

// 20261010 ZJH 用途写法 ↔ 枚举（方案文件里写英文键，界面显示中文）
QString roleKey(AsmRole e) {
    // 20261012 ZJH Q9b-T2 三种用途（枚举 switch 不写 default：漏枚举值由 /w44062 报出来）
    switch (e) {
    case AsmRole::Target: return QStringLiteral("target");  // 20261031 ZJH 目标
    case AsmRole::Object: return QStringLiteral("object");  // 20261031 ZJH 对象
    case AsmRole::Calib: return QStringLiteral("calib");    // 20261031 ZJH 标定点
    case AsmRole::Part: return QStringLiteral("part");   // 20261013 ZJH Q9c-T2 料
    case AsmRole::TargetRef: return QStringLiteral("targetRef");   // 20261026 ZJH P2-g1 目标+对象（老版本读到整份拒：格式往前走）
    }
    return QStringLiteral("target");   // 20261012 ZJH 越界整数（读入只认四种，到不了这里）
}

// 20261010 ZJH 运动方式写法
QString motionKey(AsmMotionKind e) {
    switch (e) {  // 20261031 ZJH 六种运动方式逐个给写法
    case AsmMotionKind::None: return QStringLiteral("none");   // 20261010 ZJH 没有
    case AsmMotionKind::Sim: return QStringLiteral("sim");     // 20261010 ZJH 仿真平台
    case AsmMotionKind::Plc: return QStringLiteral("plc");     // 20261010 ZJH PLC 寄存器
    case AsmMotionKind::Robot: return QStringLiteral("robot");  // 20261012 ZJH Q9a 机械手文本协议
    case AsmMotionKind::Cyclic: return QStringLiteral("cyclic");   // 20261014 ZJH Q11a 周期交换
    case AsmMotionKind::Plugin: return QStringLiteral("plugin");   // 20261014 ZJH Q11b 运动插件
    }
    return QStringLiteral("none");   // 20261010 ZJH 越界值（不会出现）：按没有写
}

// 20261011 ZJH Q4 UVW 构型写法（= BV 构型名）
QString uvwLayoutKey(align::UvwLayout e) {
    switch (e) {  // 20261031 ZJH 三种构型逐个给写法
    case align::UvwLayout::X1X2Y: return QStringLiteral("X1X2Y");         // 20261011 ZJH 两根 X 一根 Y
    case align::UvwLayout::XY1Y2: return QStringLiteral("XY1Y2");         // 20261011 ZJH 一根 X 两根 Y
    case align::UvwLayout::X1X2Y1Y2: return QStringLiteral("X1X2Y1Y2");   // 20261011 ZJH 四轴
    }
    return QStringLiteral("X1X2Y");   // 20261011 ZJH 越界值（validate 会拒）：按缺省写
}

// 20261011 ZJH Q4 UVW 构型写法 → 枚举；认不出返回 false
bool uvwLayoutFromKey(const QString& strKey, align::UvwLayout* pOut) {
    // 20261031 ZJH 逐个构型比写法
    for (align::UvwLayout e : {align::UvwLayout::X1X2Y, align::UvwLayout::XY1Y2, align::UvwLayout::X1X2Y1Y2}) {
        if (strKey == uvwLayoutKey(e)) { *pOut = e; return true; }   // 20261011 ZJH 认得
    }
    return false;   // 20261011 ZJH 认不出
}

// 20261011 ZJH Q4 读 UVW 平台段：缺键取那个构型的 BV 缺省；写法不对点名键
bool readUvwPlatform(const QJsonObject& oPlat, align::UvwParam* pOut, QString* pErr) {
    QString strLayout = QStringLiteral("X1X2Y");   // 20261011 ZJH 缺省构型
    // 20261031 ZJH 读构型写法（缺键 = X1X2Y）
    if (!readString(oPlat, QStringLiteral("layout"), QStringLiteral("platform.layout"), &strLayout, pErr)) return false;
    align::UvwLayout eLayout = align::UvwLayout::X1X2Y;   // 20261011 ZJH 构型
    if (!uvwLayoutFromKey(strLayout, &eLayout)) {         // 20261031 ZJH 认不得的构型
        // 20261031 ZJH 拒：点名写的构型、列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "UVW 构型「%1」不认识（认得 X1X2Y、XY1Y2、X1X2Y1Y2）").arg(strLayout));
    }
    align::UvwParam u = align::uvwDefaultParam(eLayout);   // 20261011 ZJH 先取这个构型的 BV 缺省（连接点、σ、允许转角、四轴门限）
    QString strSlider = QStringLiteral("fixed");           // 20261011 ZJH 缺省固定滑块（BV 缺省）
    // 20261031 ZJH 读滑块写法（缺键 = fixed）
    if (!readString(oPlat, QStringLiteral("slider"), QStringLiteral("platform.slider"), &strSlider, pErr)) return false;
    if (strSlider == QStringLiteral("fixed")) {            // 20261031 ZJH 固定滑块
        u.eSlider = align::UvwSlider::Fixed;    // 20261011 ZJH 固定滑块
    } else if (strSlider == QStringLiteral("moving")) {    // 20261031 ZJH 移动滑块
        u.eSlider = align::UvwSlider::Moving;   // 20261011 ZJH 移动滑块
    } else {  // 20261031 ZJH 认不得的滑块
        // 20261031 ZJH 拒：点名写的滑块、列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "UVW 滑块「%1」不认识（认得 fixed、moving）").arg(strSlider));
    }
    if (oPlat.contains(QStringLiteral("axes"))) {   // 20261011 ZJH 各轴：有就必须是对象数组、个数等于构型的轴数
        const QJsonValue v = oPlat.value(QStringLiteral("axes"));   // 20261011 ZJH 原值
        // 20261031 ZJH 不是数组：拒
        if (!v.isArray()) return fail(pErr, wrongType(QStringLiteral("platform.axes"), QCoreApplication::translate("AssemblyDef", "数组")));
        const QJsonArray arr = v.toArray();   // 20261011 ZJH 各轴
        align::StageParam probe;              // 20261011 ZJH 只为取轴数
        probe.eKind = align::StageKind::Uvw;  // 20261031 ZJH 种类定为 UVW
        probe.uvw = u;                        // 20261031 ZJH 带上已读的构型
        const int nCount = align::stageAxisCount(probe);   // 20261011 ZJH 构型的轴数
        if (arr.size() != nCount) {                        // 20261031 ZJH 项数与构型轴数对不上
            // 20261031 ZJH 拒：报出要的项数、构型与现有项数
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "装配定义的「platform.axes」要有 %1 项（构型 %2 有 %1 根轴，现在 %3 项）")
                                  .arg(nCount).arg(strLayout).arg(arr.size()));
        }
        for (int i = 0; i < nCount; ++i) {  // 20261031 ZJH 逐根轴读
            const QString strPath = QStringLiteral("platform.axes[%1]").arg(i);   // 20261011 ZJH 报错路径
            // 20261031 ZJH 这一项不是对象：拒
            if (!arr.at(i).isObject()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "对象")));
            const QJsonObject oAxis = arr.at(i).toObject();                        // 20261011 ZJH 这根轴
            align::UvwAxis& a = u.arrAxis[static_cast<std::size_t>(i)];            // 20261011 ZJH 缺省值在里面
            // 20261031 ZJH 连接点 X（缺键保持缺省）
            if (!readDouble(oAxis, QStringLiteral("x"), strPath + QStringLiteral(".x"), &a.vLink.dX, pErr)) return false;
            // 20261031 ZJH 连接点 Y（缺键保持缺省）
            if (!readDouble(oAxis, QStringLiteral("y"), strPath + QStringLiteral(".y"), &a.vLink.dY, pErr)) return false;
            // 20261031 ZJH 方向 σ（缺键保持缺省）
            if (!readInt(oAxis, QStringLiteral("sigma"), strPath + QStringLiteral(".sigma"), &a.nSigma, pErr)) return false;
        }
    }
    if (!readDouble(oPlat, QStringLiteral("maxDeg"), QStringLiteral("platform.maxDeg"), &u.dMaxDeg, pErr)) return false;     // 20261011 ZJH 允许转角
    if (!readDouble(oPlat, QStringLiteral("agreeMm"), QStringLiteral("platform.agreeMm"), &u.dAgreeMm, pErr)) return false;  // 20261011 ZJH 四轴门限
    *pOut = u;     // 20261011 ZJH 全部读成才写
    return true;   // 20261031 ZJH 成功
}

// 20261011 ZJH Q4 写 UVW 平台段（全部键都写：连接点是现场量的，不能靠缺省）
QJsonObject writeUvwPlatform(const align::StageParam& stage) {
    const align::UvwParam& u = stage.uvw;   // 20261011 ZJH UVW 参数
    QJsonObject o;  // 20261031 ZJH 平台段
    o.insert(QStringLiteral("type"), QStringLiteral("UVW"));                    // 20261011 ZJH 平台类型
    o.insert(QStringLiteral("layout"), uvwLayoutKey(u.eLayout));                // 20261011 ZJH 构型
    o.insert(QStringLiteral("slider"), u.eSlider == align::UvwSlider::Moving ? QStringLiteral("moving") : QStringLiteral("fixed"));   // 20261011 ZJH 滑块
    QJsonArray arr;   // 20261011 ZJH 各轴（按构型的轴序）
    for (int i = 0; i < align::stageAxisCount(stage); ++i) {                    // 20261031 ZJH 按构型轴数逐根写
        const align::UvwAxis& a = u.arrAxis[static_cast<std::size_t>(i)];       // 20261031 ZJH 这根轴
        // 20261031 ZJH 写连接点与方向
        arr.append(QJsonObject{{QStringLiteral("x"), a.vLink.dX}, {QStringLiteral("y"), a.vLink.dY}, {QStringLiteral("sigma"), a.nSigma}});
    }
    o.insert(QStringLiteral("axes"), arr);             // 20261031 ZJH 各轴挂进平台段
    o.insert(QStringLiteral("maxDeg"), u.dMaxDeg);     // 20261011 ZJH 允许转角
    o.insert(QStringLiteral("agreeMm"), u.dAgreeMm);   // 20261011 ZJH 四轴门限
    return o;  // 20261031 ZJH 交回
}

// 20261011 ZJH Q4 物理平台参数不合法时的一句话（点名到轴）
QString stageIssueText(const align::StageParam& stage, int nBad, align::StageParamIssue eIssue) {
    auto axisName = [&stage](int n) { return QString::fromStdString(align::stageAxisName(stage, n)); };   // 20261011 ZJH 轴名（数据，不翻译）
    int nFirst = -1, nSecond = -1;   // 20261011 ZJH 定转角的那对轴
    align::stageThetaPair(stage, &nFirst, &nSecond);  // 20261031 ZJH 取定转角的那对轴（报错要点名）
    switch (eIssue) {                // 20261031 ZJH 按问题种类给说法
    case align::StageParamIssue::None:                // 20261031 ZJH 没问题
    case align::StageParamIssue::Kind:                // 20261031 ZJH 平台种类不认识
        break;   // 20261011 ZJH 落到最后的笼统说法
    case align::StageParamIssue::Layout:              // 20261031 ZJH 构型不认识
        return QCoreApplication::translate("AssemblyDef", "UVW 构型不认识");  // 20261031 ZJH 拒因：构型
    case align::StageParamIssue::Slider:              // 20261031 ZJH 滑块不认识
        return QCoreApplication::translate("AssemblyDef", "UVW 滑块类型不认识");  // 20261031 ZJH 拒因：滑块
    case align::StageParamIssue::MaxDeg:              // 20261031 ZJH 允许转角越界
        // 20261031 ZJH 拒因：报出写的允许转角
        return QCoreApplication::translate("AssemblyDef", "UVW 允许转角 %1° 不合法（要在 0–45° 之间）").arg(stage.uvw.dMaxDeg);
    case align::StageParamIssue::AgreeMm:             // 20261031 ZJH 四轴门限越界
        // 20261012 ZJH Q4 评审 A-4：下限 0.005 mm（PLC 读数 1 µm 量化本身就有 0.001–0.002 mm 的分歧）
        return QCoreApplication::translate("AssemblyDef", "UVW 四轴读数允许的矛盾 %1 mm 不合法（要在 %2–%3 mm 之间：再小 PLC 读数的量化就会随机报矛盾）")
            .arg(stage.uvw.dAgreeMm).arg(align::kUvwAgreeMmMin).arg(align::kUvwAgreeMmLimit);
    case align::StageParamIssue::LinkNotFinite:         // 20261031 ZJH 连接点不是有限数
        // 20261031 ZJH 拒因：点名轴
        return QCoreApplication::translate("AssemblyDef", "UVW %1 轴的连接点必须是有限数").arg(axisName(nBad));
    case align::StageParamIssue::Sigma:                 // 20261031 ZJH 方向不是 ±1
        if (stage.eKind == align::StageKind::Robot) {   // 20261012 ZJH Q9a 机械手控制器 X / Y / Rz 的方向
            // 20261031 ZJH 机械手三个方向
            const int arrSign[3] = {stage.robot.sign.nX, stage.robot.sign.nY, stage.robot.sign.nD};
            const int nValue = (nBad >= 0 && nBad < 3) ? arrSign[nBad] : 0;   // 20261012 ZJH 问题轴的现值
            // 20261031 ZJH 拒因：点名轴与现值
            return QCoreApplication::translate("AssemblyDef", "机械手 %1 轴的方向只能是 1 或 −1（现在 %2）").arg(axisName(nBad)).arg(nValue);
        }
        if (stage.eKind == align::StageKind::Dxy) {   // 20261011 ZJH θXY 的物理轴向
            // 20261031 ZJH θXY 三个物理方向
            const int arrSign[3] = {stage.dxySign.nX, stage.dxySign.nY, stage.dxySign.nD};
            const int nValue = (nBad >= 0 && nBad < 3) ? arrSign[nBad] : 0;  // 20261031 ZJH 问题轴的现值
            // 20261031 ZJH 拒因：点名轴与现值
            return QCoreApplication::translate("AssemblyDef", "θXY 平台 %1 轴的方向只能是 1 或 −1（现在 %2）").arg(axisName(nBad)).arg(nValue);
        }
        // 20261031 ZJH UVW：拒因点名轴，并报出它的 σ 现值
        return QCoreApplication::translate("AssemblyDef", "UVW %1 轴的方向只能是 1 或 −1（现在 %2）")
            .arg(axisName(nBad)).arg(nBad >= 0 && nBad < align::kStageAxisMax ? stage.uvw.arrAxis[static_cast<std::size_t>(nBad)].nSigma : 0);
    case align::StageParamIssue::PairDegenerate:  // 20261031 ZJH 定转角的两根轴连接点太近
        // 20261012 ZJH Q4 评审 A-9：相距不到 1 mm 也算重合（转角对读数太不敏感）
        return QCoreApplication::translate("AssemblyDef", "UVW %1 轴与 %2 轴的连接点重合或相距不到 %3 mm，定不出转角").arg(axisName(nFirst), axisName(nSecond)).arg(align::kUvwPairMinMm);
    case align::StageParamIssue::NotUnique: {     // 20261031 ZJH 正解可能不唯一
        // 20261012 ZJH Q4 评审 A-9：转折点要超过「允许转角 + max(允许转角, 5°)」——写出转折点与要超过的角度
        const double dNeed = stage.uvw.dMaxDeg + std::max(stage.uvw.dMaxDeg, align::kUvwUniqueMarginDeg);
        // 20261031 ZJH 拒因：点名两根轴、转折点与要超过的角度
        return QCoreApplication::translate("AssemblyDef",
                                           "UVW %1 轴与 %2 轴的连接点几何在 %3° 处有转折点，离允许转角 ±%4° 太近（要超过 %5°），正解可能不唯一："
                                           "平台被推过允许转角时会拿镜像根冒充、转折点附近读数误差被放大——调整连接点或把允许转角收小")
            .arg(axisName(nFirst), axisName(nSecond))
            .arg(QString::number(align::stageTurningPointDeg(stage), 'f', 2))
            .arg(stage.uvw.dMaxDeg)
            .arg(dNeed);
    }
    case align::StageParamIssue::RobotRange:   // 20261012 ZJH Q9a 机械手工作范围
        // 20261031 ZJH 拒因：报出上限与现在的内外半径
        return QCoreApplication::translate("AssemblyDef", "机械手工作范围要满足 0 ≤ 内半径 < 外半径 ≤ %1 mm（现在内半径 %2、外半径 %3）")
            .arg(align::kRobotRangeMaxMm).arg(stage.robot.dRMin).arg(stage.robot.dRMax);
    case align::StageParamIssue::RobotBase:    // 20261012 ZJH Q9a 机械手基座
        // 20261031 ZJH 拒因：报出上限与现在的基座坐标
        return QCoreApplication::translate("AssemblyDef", "机械手基座要是 ±%1 mm 以内的有限数（现在 X %2、Y %3）")
            .arg(align::kRobotBaseMaxMm).arg(stage.robot.vBase.dX).arg(stage.robot.vBase.dY);
    }
    return QCoreApplication::translate("AssemblyDef", "运控平台的参数不合法");   // 20261011 ZJH 笼统说法
}

// 20261010 ZJH 读一个拍照位置
bool readPosition(const QJsonValue& v, int nIndex, AsmPosition* pOut, QString* pErr) {
    const QString strPath = QStringLiteral("positions[%1]").arg(nIndex);   // 20261010 ZJH 报错路径
    if (!v.isObject()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "对象")));   // 20261010 ZJH 不是对象
    const QJsonObject o = v.toObject();   // 20261010 ZJH 这一行
    AsmPosition p;                        // 20261010 ZJH 缺省值起
    // 20261031 ZJH 位置名
    if (!readString(o, QStringLiteral("name"), strPath + QStringLiteral(".name"), &p.strName, pErr)) return false;
    // 20261031 ZJH 相机名
    if (!readString(o, QStringLiteral("camera"), strPath + QStringLiteral(".camera"), &p.strCamera, pErr)) return false;
    QString strRole = roleKey(p.eRole);   // 20261010 ZJH 用途写法（缺省 target）
    // 20261031 ZJH 用途写法
    if (!readString(o, QStringLiteral("role"), strPath + QStringLiteral(".role"), &strRole, pErr)) return false;
    // 20261010 ZJH 用途只认 target / object：写错不猜，点名原文；20261012 ZJH Q9b-T2 加 calib（标定点）
    if (strRole == QStringLiteral("target")) p.eRole = AsmRole::Target;
    else if (strRole == QStringLiteral("object")) p.eRole = AsmRole::Object;         // 20261031 ZJH 对象
    else if (strRole == QStringLiteral("calib")) p.eRole = AsmRole::Calib;           // 20261031 ZJH 标定点
    else if (strRole == QStringLiteral("part")) p.eRole = AsmRole::Part;   // 20261013 ZJH Q9c-T2 料（点号缺省 1 = 第一个料 Mark）
    else if (strRole == QStringLiteral("targetRef")) p.eRole = AsmRole::TargetRef;   // 20261026 ZJH P2-g1 目标+对象
    // 20261031 ZJH 认不得的用途：拒，点名原文并列出认得的
    else return fail(pErr, QCoreApplication::translate("AssemblyDef", "%1 的用途「%2」不认识（target / object / calib / part / targetRef）").arg(strPath, strRole));
    if (p.eRole == AsmRole::Calib) p.nPoint = 0;   // 20261012 ZJH Q9b-T2 标定点不配对：没写点号按 0
    // 20261031 ZJH 点号（缺键保持缺省）
    if (!readInt(o, QStringLiteral("point"), strPath + QStringLiteral(".point"), &p.nPoint, pErr)) return false;
    QString strMount = asmMountKey(p.eMount);   // 20261010 ZJH 安装写法（缺省 fixed）
    // 20261031 ZJH 安装写法
    if (!readString(o, QStringLiteral("mount"), strPath + QStringLiteral(".mount"), &strMount, pErr)) return false;
    // 20261010 ZJH 安装只认 fixed / follow（随动能读进来，由 validate 拒并说明 Q10）
    // 20261014 ZJH Q10b-T3 再认 followRot（眼在手上）；随动解封（validate 只管一台相机一种安装、随动要 D 直驱）
    if (!asmMountFromKey(strMount, &p.eMount)) {
        // 20261031 ZJH 拒：点名原文并列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "%1 的安装方式「%2」不认识（fixed / follow / followRot）").arg(strPath, strMount));
    }
    // 20261031 ZJH 位置工位名
    if (!readString(o, QStringLiteral("station"), strPath + QStringLiteral(".station"), &p.strStation, pErr)) return false;
    // 20261031 ZJH 定位节点名
    if (!readString(o, QStringLiteral("markNode"), strPath + QStringLiteral(".markNode"), &p.strMarkNode, pErr)) return false;
    // 20261012 ZJH Q9b-T2 标定基准位：有这个键就算设了（x / y / d，缺的取 0）
    if (o.contains(QStringLiteral("calibBase"))) {
        const QString strBase = strPath + QStringLiteral(".calibBase");   // 20261012 ZJH 报错路径
        const QJsonValue vBase = o.value(QStringLiteral("calibBase"));    // 20261012 ZJH 原值
        if (!vBase.isObject()) return fail(pErr, wrongType(strBase, QCoreApplication::translate("AssemblyDef", "对象")));   // 20261012 ZJH 不是对象
        const QJsonObject oBase = vBase.toObject();                       // 20261031 ZJH calibBase 子段
        // 20261031 ZJH 标定基准 X
        if (!readDouble(oBase, QStringLiteral("x"), strBase + QStringLiteral(".x"), &p.axisCalibBase.dX, pErr)) return false;
        // 20261031 ZJH 标定基准 Y
        if (!readDouble(oBase, QStringLiteral("y"), strBase + QStringLiteral(".y"), &p.axisCalibBase.dY, pErr)) return false;
        // 20261031 ZJH 标定基准 D
        if (!readDouble(oBase, QStringLiteral("d"), strBase + QStringLiteral(".d"), &p.axisCalibBase.dD, pErr)) return false;
        p.bCalibBase = true;  // 20261031 ZJH 设了标定基准位
    }
    if (!readString(o, QStringLiteral("lookAt"), strPath + QStringLiteral(".lookAt"), &p.strLookAt, pErr)) return false;   // 20261026 ZJH P2-g3 看哪个 Mark（缺 = 按相机）
    // 20261027 ZJH A2-a2b 定位方式：mark（= 缺省，读成空）/ corner；写错不猜
    if (!readString(o, QStringLiteral("locator"), strPath + QStringLiteral(".locator"), &p.strLocator, pErr)) return false;
    if (p.strLocator == QStringLiteral("mark")) p.strLocator.clear();  // 20261031 ZJH mark 是缺省：读成空
    if (!asmLocatorKnown(p.strLocator)) {  // 20261031 ZJH 认不得（20261105 ZJH P6-1 七种）
        // 20261031 ZJH 拒：点名原文并列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "%1 的定位方式「%2」不认识（mark / ncc / deform / circle / rect / corner / blob）").arg(strPath, p.strLocator));
    }
    // 20261026 ZJH P2-g2 目标从哪来：once（缺省）/ every；写错不猜
    if (o.contains(QStringLiteral("targetFrom"))) {
        QString strFrom;  // 20261031 ZJH 目标从哪来的写法
        // 20261031 ZJH 读写法，不是文字时拒
        if (!readString(o, QStringLiteral("targetFrom"), strPath + QStringLiteral(".targetFrom"), &strFrom, pErr)) return false;
        if (strFrom == QStringLiteral("every")) p.bTargetEvery = true;  // 20261031 ZJH 每次都拍目标
        else if (strFrom != QStringLiteral("once")) {                   // 20261031 ZJH 既不是 every 也不是 once
            // 20261031 ZJH 拒：点名原文并列出认得的
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "%1 的「目标从哪来」「%2」不认识（once / every）").arg(strPath, strFrom));
        }
    }
    *pOut = p;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH 写一个拍照位置（键全写：存一次之后逐字稳定）
QJsonObject writePosition(const AsmPosition& p) {
    QJsonObject o;                                              // 20261010 ZJH 这一行
    o.insert(QStringLiteral("name"), p.strName);                // 20261010 ZJH 位置名
    o.insert(QStringLiteral("camera"), p.strCamera);            // 20261010 ZJH 相机
    o.insert(QStringLiteral("role"), roleKey(p.eRole));         // 20261010 ZJH 用途
    o.insert(QStringLiteral("point"), p.nPoint);                // 20261010 ZJH 点号
    o.insert(QStringLiteral("mount"), asmMountKey(p.eMount));   // 20261010 ZJH 安装
    o.insert(QStringLiteral("station"), p.strStation);          // 20261010 ZJH 位置工位
    o.insert(QStringLiteral("markNode"), p.strMarkNode);        // 20261010 ZJH 定位节点
    // 20261012 ZJH Q9b-T2 标定基准位只在设了时写（没设的老方案往返逐字节）
    if (p.bCalibBase) {
        QJsonObject oBase;  // 20261031 ZJH calibBase 子段
        oBase.insert(QStringLiteral("x"), p.axisCalibBase.dX);  // 20261031 ZJH 标定基准 X
        oBase.insert(QStringLiteral("y"), p.axisCalibBase.dY);  // 20261031 ZJH 标定基准 Y
        oBase.insert(QStringLiteral("d"), p.axisCalibBase.dD);  // 20261031 ZJH 标定基准 D
        o.insert(QStringLiteral("calibBase"), oBase);           // 20261031 ZJH 挂进这一行
    }
    if (p.bTargetEvery) o.insert(QStringLiteral("targetFrom"), QStringLiteral("every"));   // 20261026 ZJH P2-g2 只在每次拍时写
    if (!p.strLookAt.isEmpty()) o.insert(QStringLiteral("lookAt"), p.strLookAt);            // 20261026 ZJH P2-g3 看哪个 Mark：只在设了时写
    if (!p.strLocator.isEmpty()) o.insert(QStringLiteral("locator"), p.strLocator);         // 20261027 ZJH A2-a2b 定位方式：只在找顶点时写
    return o;                                                   // 20261010 ZJH 返回
}

// 20261011 ZJH Q2a-T9 挂法写法 ↔ 枚举（方案文件里写英文键）
QString slotModeKey(AsmSlotMode e) { return e == AsmSlotMode::Affect ? QStringLiteral("affect") : QStringLiteral("record"); }

// 20261011 ZJH Q2a-T9 读一个卡槽
bool readSlot(const QJsonValue& v, int nIndex, AsmSlot* pOut, QString* pErr) {
    const QString strPath = QStringLiteral("slots[%1]").arg(nIndex);   // 20261011 ZJH 报错路径
    if (!v.isObject()) return fail(pErr, wrongType(strPath, QCoreApplication::translate("AssemblyDef", "对象")));   // 20261011 ZJH 不是对象
    const QJsonObject o = v.toObject();   // 20261011 ZJH 这一项
    AsmSlot s;                            // 20261011 ZJH 缺省值起（阶段 1、只记录）
    // 20261031 ZJH 卡槽名
    if (!readString(o, QStringLiteral("name"), strPath + QStringLiteral(".name"), &s.strName, pErr)) return false;
    // 20261031 ZJH 阶段
    if (!readInt(o, QStringLiteral("stage"), strPath + QStringLiteral(".stage"), &s.nStage, pErr)) return false;
    // 20261031 ZJH 挂在哪个拍照位置
    if (!readString(o, QStringLiteral("position"), strPath + QStringLiteral(".position"), &s.strPosition, pErr)) return false;
    // 20261031 ZJH 工具类型
    if (!readString(o, QStringLiteral("toolType"), strPath + QStringLiteral(".toolType"), &s.strToolType, pErr)) return false;
    QString strMode = slotModeKey(s.eMode);   // 20261011 ZJH 挂法写法（缺省 record）
    // 20261031 ZJH 挂法写法
    if (!readString(o, QStringLiteral("mode"), strPath + QStringLiteral(".mode"), &strMode, pErr)) return false;
    // 20261011 ZJH 挂法只认 affect / record：写错不猜，点名原文
    if (strMode == QStringLiteral("affect")) s.eMode = AsmSlotMode::Affect;
    else if (strMode == QStringLiteral("record")) s.eMode = AsmSlotMode::Record;  // 20261031 ZJH 只记录
    // 20261031 ZJH 认不得的挂法：拒，点名原文并列出认得的
    else return fail(pErr, QCoreApplication::translate("AssemblyDef", "%1 的挂法「%2」不认识（affect / record）").arg(strPath, strMode));
    *pOut = s;     // 20261011 ZJH 写出
    return true;   // 20261011 ZJH 成功
}

// 20261011 ZJH Q2a-T9 写一个卡槽（键全写：存一次之后逐字稳定）
QJsonObject writeSlot(const AsmSlot& s) {
    QJsonObject o;                                              // 20261011 ZJH 这一项
    o.insert(QStringLiteral("name"), s.strName);                // 20261011 ZJH 卡槽名
    o.insert(QStringLiteral("stage"), s.nStage);                // 20261011 ZJH 阶段
    o.insert(QStringLiteral("position"), s.strPosition);        // 20261011 ZJH 位置
    o.insert(QStringLiteral("toolType"), s.strToolType);        // 20261011 ZJH 工具类型
    o.insert(QStringLiteral("mode"), slotModeKey(s.eMode));     // 20261011 ZJH 挂法
    return o;                                                   // 20261011 ZJH 返回
}

// 20261012 ZJH Q8 读机台设置（键 machine：{dxf: {file, source, follow, x, y, deg}, robot: {on, x, y, rMin, rMax}}）。
// 缺键取缺省；类型不对点名完整路径（machine.dxf.x 这样）；范围不在这里核（validate 管，见 AsmMachineDef 头注）
bool readMachine(const QJsonObject& o, AsmMachineDef* pOut, QString* pErr) {
    if (!o.contains(QStringLiteral("machine"))) return true;   // 20261012 ZJH 缺：缺省
    const QJsonValue v = o.value(QStringLiteral("machine"));   // 20261012 ZJH 原值
    const QString strObj = QCoreApplication::translate("AssemblyDef", "对象");   // 20261012 ZJH 期望类型的说法
    if (!v.isObject()) return fail(pErr, wrongType(QStringLiteral("machine"), strObj));  // 20261031 ZJH machine 不是对象：拒，点名路径
    const QJsonObject oM = v.toObject();   // 20261012 ZJH 机台段
    AsmMachineDef m;                       // 20261012 ZJH 缺省起
    // 20261012 ZJH 工件外形段
    if (oM.contains(QStringLiteral("dxf"))) {
        const QJsonValue vD = oM.value(QStringLiteral("dxf"));  // 20261031 ZJH 原值
        if (!vD.isObject()) return fail(pErr, wrongType(QStringLiteral("machine.dxf"), strObj));  // 20261031 ZJH dxf 不是对象：拒，点名路径
        const QJsonObject oD = vD.toObject();  // 20261031 ZJH 工件外形段
        // 20261031 ZJH 外形文件名（只许裸文件名，validate 再核）
        if (!readString(oD, QStringLiteral("file"), QStringLiteral("machine.dxf.file"), &m.strDxfFile, pErr)) return false;
        // 20261031 ZJH 导入时的原文件名（只显示）
        if (!readString(oD, QStringLiteral("source"), QStringLiteral("machine.dxf.source"), &m.strDxfSource, pErr)) return false;
        // 20261031 ZJH 摆放是否跟随目标 Mark 质心（假则用下面的 X、Y）
        if (!readBool(oD, QStringLiteral("follow"), QStringLiteral("machine.dxf.follow"), &m.bDxfFollow, pErr)) return false;
        // 20261031 ZJH 外形摆放 X（mm）
        if (!readDouble(oD, QStringLiteral("x"), QStringLiteral("machine.dxf.x"), &m.dDxfX, pErr)) return false;
        // 20261031 ZJH 外形摆放 Y（mm）
        if (!readDouble(oD, QStringLiteral("y"), QStringLiteral("machine.dxf.y"), &m.dDxfY, pErr)) return false;
        // 20261031 ZJH 外形转角（度）
        if (!readDouble(oD, QStringLiteral("deg"), QStringLiteral("machine.dxf.deg"), &m.dDxfDeg, pErr)) return false;
    }
    // 20261012 ZJH 机械手范围段
    if (oM.contains(QStringLiteral("robot"))) {
        const QJsonValue vR = oM.value(QStringLiteral("robot"));  // 20261031 ZJH 原值
        if (!vR.isObject()) return fail(pErr, wrongType(QStringLiteral("machine.robot"), strObj));  // 20261031 ZJH robot 不是对象：拒，点名路径
        const QJsonObject oR = vR.toObject();                     // 20261031 ZJH 机械手范围段
        // 20261031 ZJH 是否显示机械手范围
        if (!readBool(oR, QStringLiteral("on"), QStringLiteral("machine.robot.on"), &m.bRobot, pErr)) return false;
        // 20261031 ZJH 基座 X（mm）
        if (!readDouble(oR, QStringLiteral("x"), QStringLiteral("machine.robot.x"), &m.dRobotX, pErr)) return false;
        // 20261031 ZJH 基座 Y（mm）
        if (!readDouble(oR, QStringLiteral("y"), QStringLiteral("machine.robot.y"), &m.dRobotY, pErr)) return false;
        // 20261031 ZJH 内半径（mm）
        if (!readDouble(oR, QStringLiteral("rMin"), QStringLiteral("machine.robot.rMin"), &m.dRobotRMin, pErr)) return false;
        // 20261031 ZJH 外半径（mm）
        if (!readDouble(oR, QStringLiteral("rMax"), QStringLiteral("machine.robot.rMax"), &m.dRobotRMax, pErr)) return false;
    }
    *pOut = m;     // 20261012 ZJH 全部读成才写出
    return true;   // 20261012 ZJH 成功
}

// 20261012 ZJH Q8 写机台设置：只写不是缺省的那一段；两段都是缺省给空对象（调用方据此不写 machine 键）
QJsonObject writeMachine(const AsmMachineDef& m) {
    const AsmMachineDef d0;   // 20261012 ZJH 缺省
    QJsonObject o;            // 20261012 ZJH 结果
    // 20261031 ZJH 工件外形段每个字段都等于缺省，才算缺省
    const bool bDxfDefault = m.strDxfFile == d0.strDxfFile && m.strDxfSource == d0.strDxfSource && m.bDxfFollow == d0.bDxfFollow
                             && m.dDxfX == d0.dDxfX && m.dDxfY == d0.dDxfY && m.dDxfDeg == d0.dDxfDeg;   // 20261012 ZJH 工件外形段是缺省
    if (!bDxfDefault) {       // 20261031 ZJH 工件外形段不是缺省才写
        QJsonObject oD;       // 20261031 ZJH dxf 子段
        oD.insert(QStringLiteral("file"), m.strDxfFile);  // 20261031 ZJH 文件名
        oD.insert(QStringLiteral("source"), m.strDxfSource);  // 20261031 ZJH 导入时的原文件名
        oD.insert(QStringLiteral("follow"), m.bDxfFollow);    // 20261031 ZJH 摆放是否跟随目标 Mark 质心
        oD.insert(QStringLiteral("x"), m.dDxfX);              // 20261031 ZJH 摆放 X
        oD.insert(QStringLiteral("y"), m.dDxfY);              // 20261031 ZJH 摆放 Y
        oD.insert(QStringLiteral("deg"), m.dDxfDeg);          // 20261031 ZJH 转角
        o.insert(QStringLiteral("dxf"), oD);                  // 20261031 ZJH 挂进机台段
    }
    // 20261031 ZJH 机械手段每个字段都等于缺省，才算缺省
    const bool bRobotDefault = m.bRobot == d0.bRobot && m.dRobotX == d0.dRobotX && m.dRobotY == d0.dRobotY
                               && m.dRobotRMin == d0.dRobotRMin && m.dRobotRMax == d0.dRobotRMax;   // 20261012 ZJH 机械手段是缺省
    if (!bRobotDefault) {  // 20261031 ZJH 机械手段不是缺省才写
        QJsonObject oR;    // 20261031 ZJH robot 子段
        oR.insert(QStringLiteral("on"), m.bRobot);  // 20261031 ZJH 是否显示
        oR.insert(QStringLiteral("x"), m.dRobotX);  // 20261031 ZJH 基座 X
        oR.insert(QStringLiteral("y"), m.dRobotY);  // 20261031 ZJH 基座 Y
        oR.insert(QStringLiteral("rMin"), m.dRobotRMin);  // 20261031 ZJH 内半径
        oR.insert(QStringLiteral("rMax"), m.dRobotRMax);  // 20261031 ZJH 外半径
        o.insert(QStringLiteral("robot"), oR);            // 20261031 ZJH 挂进机台段
    }
    return o;   // 20261012 ZJH 交回
}

// 20261010 ZJH 读运动输出段（含仿真平台）
bool readMotion(const QJsonObject& o, AsmMotionDef* pOut, QString* pErr) {
    AsmMotionDef m;   // 20261010 ZJH 缺省值起
    QString strKind = motionKey(m.eKind);   // 20261010 ZJH 种类写法（缺省 none）
    // 20261031 ZJH 读种类写法（缺键保持 none）
    if (!readString(o, QStringLiteral("kind"), QStringLiteral("motion.kind"), &strKind, pErr)) return false;
    // 20261010 ZJH 种类只认 none / sim / plc；20261012 ZJH Q9a 加 robot
    if (strKind == QStringLiteral("none")) m.eKind = AsmMotionKind::None;
    else if (strKind == QStringLiteral("sim")) m.eKind = AsmMotionKind::Sim;         // 20261031 ZJH 仿真平台
    else if (strKind == QStringLiteral("plc")) m.eKind = AsmMotionKind::Plc;         // 20261031 ZJH PLC 寄存器
    else if (strKind == QStringLiteral("robot")) m.eKind = AsmMotionKind::Robot;     // 20261031 ZJH 机械手文本协议
    else if (strKind == QStringLiteral("cyclic")) m.eKind = AsmMotionKind::Cyclic;   // 20261014 ZJH Q11a 周期交换
    else if (strKind == QStringLiteral("plugin")) m.eKind = AsmMotionKind::Plugin;   // 20261014 ZJH Q11b 运动插件
    // 20261014 ZJH 认不得：点名、列出认得的六种
    else return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出方式「%1」不认识（none / sim / plc / robot / cyclic / plugin）").arg(strKind));
    // 20261031 ZJH 字读写或文本通道名
    if (!readString(o, QStringLiteral("channel"), QStringLiteral("motion.channel"), &m.strChannel, pErr)) return false;
    // 20261031 ZJH 寄存器基址
    if (!readInt(o, QStringLiteral("base"), QStringLiteral("motion.base"), &m.nBase, pErr)) return false;
    // 20261031 ZJH 等到位超时（毫秒）
    if (!readInt(o, QStringLiteral("timeoutMs"), QStringLiteral("motion.timeoutMs"), &m.nTimeoutMs, pErr)) return false;
    if (!readInt(o, QStringLiteral("pollMs"), QStringLiteral("motion.pollMs"), &m.nPollMs, pErr)) return false;   // 20261014 ZJH Q11a-T2 轮询周期（缺键 = 10）
    QJsonObject oSim;   // 20261010 ZJH 仿真平台子段
    if (!readObject(o, QStringLiteral("sim"), &oSim, pErr)) return false;  // 20261031 ZJH sim 子段（缺 = 空对象，各字段取缺省）
    // 20261031 ZJH 走到率
    if (!readDouble(oSim, QStringLiteral("gain"), QStringLiteral("motion.sim.gain"), &m.sim.dGain, pErr)) return false;
    // 20261031 ZJH 每次运动耗时（毫秒）
    if (!readInt(oSim, QStringLiteral("delayMs"), QStringLiteral("motion.sim.delayMs"), &m.sim.nDelayMs, pErr)) return false;
    QJsonObject oStart;   // 20261010 ZJH 起始轴位
    if (!readObject(oSim, QStringLiteral("start"), &oStart, pErr)) return false;  // 20261031 ZJH start 子段
    // 20261031 ZJH 仿真起始 X
    if (!readDouble(oStart, QStringLiteral("x"), QStringLiteral("motion.sim.start.x"), &m.sim.axisStart.dX, pErr)) return false;
    // 20261031 ZJH 仿真起始 Y
    if (!readDouble(oStart, QStringLiteral("y"), QStringLiteral("motion.sim.start.y"), &m.sim.axisStart.dY, pErr)) return false;
    // 20261031 ZJH 仿真起始 D
    if (!readDouble(oStart, QStringLiteral("d"), QStringLiteral("motion.sim.start.d"), &m.sim.axisStart.dD, pErr)) return false;
    if (!readObject(oSim, QStringLiteral("scene"), &m.sim.scene, pErr)) return false;   // 20261010 ZJH 虚拟场景原样存（由渲染器解析）
    // 20261012 ZJH Q9a 机械手文本协议子段（有就读；缺键取缺省口径）
    QJsonObject oRobot;   // 20261012 ZJH robot 子段
    if (!readObject(o, QStringLiteral("robot"), &oRobot, pErr)) return false;           // 20261031 ZJH robot 子段（缺 = 空对象）
    AsmRobotMotionDef& r = m.robot;   // 20261012 ZJH 协议
    // 20261031 ZJH 移动命令模板
    if (!readString(oRobot, QStringLiteral("move"), QStringLiteral("motion.robot.move"), &r.strMove, pErr)) return false;
    // 20261031 ZJH 应答关键字
    if (!readString(oRobot, QStringLiteral("ack"), QStringLiteral("motion.robot.ack"), &r.strAck, pErr)) return false;
    // 20261031 ZJH 出错关键字
    if (!readString(oRobot, QStringLiteral("error"), QStringLiteral("motion.robot.error"), &r.strError, pErr)) return false;
    // 20261031 ZJH 到位关键字
    if (!readString(oRobot, QStringLiteral("done"), QStringLiteral("motion.robot.done"), &r.strDone, pErr)) return false;
    // 20261031 ZJH 读位置命令
    if (!readString(oRobot, QStringLiteral("getPos"), QStringLiteral("motion.robot.getPos"), &r.strGetPos, pErr)) return false;
    // 20261031 ZJH 位置回复关键字
    if (!readString(oRobot, QStringLiteral("pos"), QStringLiteral("motion.robot.pos"), &r.strPos, pErr)) return false;
    // 20261031 ZJH 位置回复的字段次序
    if (!readString(oRobot, QStringLiteral("posFields"), QStringLiteral("motion.robot.posFields"), &r.strPosFields, pErr)) return false;
    // 20261031 ZJH 是否等到位行
    if (!readBool(oRobot, QStringLiteral("waitDone"), QStringLiteral("motion.robot.waitDone"), &r.bWaitDone, pErr)) return false;
    // 20261031 ZJH 下发的 Z 值
    if (!readDouble(oRobot, QStringLiteral("z"), QStringLiteral("motion.robot.z"), &r.dZ, pErr)) return false;
    // 20261031 ZJH 下发的 Rx 值
    if (!readDouble(oRobot, QStringLiteral("rx"), QStringLiteral("motion.robot.rx"), &r.dRx, pErr)) return false;
    // 20261031 ZJH 下发的 Ry 值
    if (!readDouble(oRobot, QStringLiteral("ry"), QStringLiteral("motion.robot.ry"), &r.dRy, pErr)) return false;
    // 20261031 ZJH 坐标小数位数
    if (!readInt(oRobot, QStringLiteral("decimals"), QStringLiteral("motion.robot.decimals"), &r.nDecimals, pErr)) return false;
    // 20261031 ZJH 到位判定的平移容差（mm）
    if (!readDouble(oRobot, QStringLiteral("inPosMm"), QStringLiteral("motion.robot.inPosMm"), &r.dInPosMm, pErr)) return false;
    // 20261031 ZJH 到位判定的转角容差（度）
    if (!readDouble(oRobot, QStringLiteral("inPosDeg"), QStringLiteral("motion.robot.inPosDeg"), &r.dInPosDeg, pErr)) return false;
    // 20261031 ZJH 等应答的时限（毫秒）
    if (!readInt(oRobot, QStringLiteral("ackTimeoutMs"), QStringLiteral("motion.robot.ackTimeoutMs"), &r.nAckTimeoutMs, pErr)) return false;
    // 20261031 ZJH 读位置的轮询周期（毫秒）
    if (!readInt(oRobot, QStringLiteral("pollMs"), QStringLiteral("motion.robot.pollMs"), &r.nPollMs, pErr)) return false;
    // 20261014 ZJH Q11a 周期交换子段（有就读；缺键取缺省：输出 200、输入 220、32 位浮点、低字在前）
    QJsonObject oCyclic;   // 20261014 ZJH cyclic 子段
    if (!readObject(o, QStringLiteral("cyclic"), &oCyclic, pErr)) return false;   // 20261014 ZJH 读 cyclic 子段（没有 = 缺省映射）
    // 20261014 ZJH 输出块基址（缺省 200）
    if (!readInt(oCyclic, QStringLiteral("out"), QStringLiteral("motion.cyclic.out"), &m.cyclic.nOutBase, pErr)) return false;
    // 20261014 ZJH 输入块基址（缺省 220）
    if (!readInt(oCyclic, QStringLiteral("in"), QStringLiteral("motion.cyclic.in"), &m.cyclic.nInBase, pErr)) return false;
    QString strFormat = asmWordFormatKey(m.cyclic.eFormat);   // 20261014 ZJH 数值格式写法（缺省 f32）
    // 20261014 ZJH 数值格式（缺省 f32）
    if (!readString(oCyclic, QStringLiteral("format"), QStringLiteral("motion.cyclic.format"), &strFormat, pErr)) return false;
    if (!asmWordFormatOf(strFormat, &m.cyclic.eFormat)) {   // 20261014 ZJH 认不得：点名、列出认得的
        // 20261014 ZJH 认不得：点名、列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "motion.cyclic.format「%1」不认识（i32k / f32）").arg(strFormat));
    }
    QString strOrder = asmWordOrderKey(m.cyclic.eOrder);      // 20261014 ZJH 字序写法（缺省 lowFirst）
    // 20261014 ZJH 字序（缺省 lowFirst）
    if (!readString(oCyclic, QStringLiteral("wordOrder"), QStringLiteral("motion.cyclic.wordOrder"), &strOrder, pErr)) return false;
    if (!asmWordOrderOf(strOrder, &m.cyclic.eOrder)) {      // 20261014 ZJH 认不得
        // 20261014 ZJH 认不得：点名、列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "motion.cyclic.wordOrder「%1」不认识（lowFirst / highFirst）").arg(strOrder));
    }
    // 20261014 ZJH Q11b 运动插件：设备名（字符串）、轴映射（整数数组；缺键 = 空 = 0..n−1）
    if (!readString(o, QStringLiteral("device"), QStringLiteral("motion.device"), &m.strDevice, pErr)) return false;
    if (o.contains(QStringLiteral("axisMap"))) {   // 20261014 ZJH 给了轴映射
        const QJsonValue vMap = o.value(QStringLiteral("axisMap"));   // 20261014 ZJH 原值
        // 20261031 ZJH 不是数组：拒
        if (!vMap.isArray()) return fail(pErr, wrongType(QStringLiteral("motion.axisMap"), QCoreApplication::translate("AssemblyDef", "整数数组")));
        for (const QJsonValue& v : vMap.toArray()) {   // 20261014 ZJH 逐项：整数（不许小数、超出 int）
            const double d = v.toDouble();             // 20261014 ZJH 数值
            if (!v.isDouble() || d != std::floor(d) || d < -2147483648.0 || d > 2147483647.0) {  // 20261031 ZJH 不是数、带小数或超出 int：拒
                // 20261031 ZJH 拒：点名路径与期望类型
                return fail(pErr, wrongType(QStringLiteral("motion.axisMap"), QCoreApplication::translate("AssemblyDef", "整数数组")));
            }
            m.vecAxisMap << static_cast<int>(d);       // 20261014 ZJH 收下
        }
    }
    *pOut = m;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

}   // namespace

// 20261031 ZJH 从 JSON 读装配段：认识的键逐个读，其余原样进 extra，全部读成才写出
bool AssemblyDef::fromJson(const QJsonObject& o, AssemblyDef* pOut, QString* pErr) {
    AssemblyDef d;   // 20261010 ZJH 缺省值起：缺键一律取缺省
    // 20261010 ZJH 顶层认识的键；其余原样放进 extra（往返不丢）
    // 20261011 ZJH Q2a-T9 加 slots（卡槽表）；Q2e 加 sections（可选工段）
    static const QStringList s_lstKnown = {QStringLiteral("version"), QStringLiteral("template"), QStringLiteral("products"),
                                           QStringLiteral("product"), QStringLiteral("positions"), QStringLiteral("platform"),
                                           QStringLiteral("limits"), QStringLiteral("motion"), QStringLiteral("plc"),
                                           QStringLiteral("slots"), QStringLiteral("sections"), QStringLiteral("machine"),
                                           QStringLiteral("robotReq"), QStringLiteral("sync"),   // 20261012 ZJH Q9a-T4 机器人请求；20261013 ZJH Q10a-T4 相机同步
                                           QStringLiteral("acqSequences"),    // 20261014 ZJH Q10c-T3 按拍照阶段选采集序列
                                           QStringLiteral("io"),              // 20261018 ZJH Q13e-T4 数字 I/O 触发
                                           QStringLiteral("calibMethod"),     // 20261026 ZJH P2-f2b 标定方式
                                           QStringLiteral("objectOnce")};     // 20261026 ZJH P2-g2 对象每次对位后作废
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {                      // 20261031 ZJH 逐个顶层键
        if (!s_lstKnown.contains(it.key())) d.extra.insert(it.key(), it.value());   // 20261010 ZJH 不认识的键：留着
    }
    // 20261031 ZJH 版本号
    if (!readInt(o, QStringLiteral("version"), QStringLiteral("version"), &d.nVersion, pErr)) return false;
    // 20261031 ZJH 工艺模板
    if (!readString(o, QStringLiteral("template"), QStringLiteral("template"), &d.strTemplate, pErr)) return false;
    // 20261010 ZJH 品种表：有就必须是文字数组
    if (o.contains(QStringLiteral("products"))) {
        const QJsonValue v = o.value(QStringLiteral("products"));   // 20261010 ZJH 原值
        // 20261031 ZJH 不是数组：拒
        if (!v.isArray()) return fail(pErr, wrongType(QStringLiteral("products"), QCoreApplication::translate("AssemblyDef", "文字数组")));
        d.lstProducts.clear();   // 20261010 ZJH 换成文件里的
        for (const QJsonValue& e : v.toArray()) {                   // 20261031 ZJH 逐个品种名
            // 20261031 ZJH 有一项不是文字：拒
            if (!e.isString()) return fail(pErr, wrongType(QStringLiteral("products"), QCoreApplication::translate("AssemblyDef", "文字数组")));
            d.lstProducts << e.toString();   // 20261010 ZJH 收下品种名
        }
    }
    // 20261031 ZJH 当前品种下标
    if (!readInt(o, QStringLiteral("product"), QStringLiteral("product"), &d.nProduct, pErr)) return false;
    // 20261026 ZJH P2-f2b 标定方式：这个版本只认模板（别的方式要 P6——读到就拒，不能当模板标错了还不声不响）
    if (!readString(o, QStringLiteral("calibMethod"), QStringLiteral("calibMethod"), &d.strCalibMethod, pErr)) return false;
    if (!readBool(o, QStringLiteral("objectOnce"), QStringLiteral("objectOnce"), &d.bObjectOnce, pErr)) return false;   // 20261026 ZJH P2-g2（缺 = 假：老方案照旧复用）
    if (d.strCalibMethod != QLatin1String("template")) {  // 20261031 ZJH 不是模板：拒
        // 20261031 ZJH 拒：点名写的标定方式
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "标定方式「%1」这个版本还不支持（只有模板；二维码 / 棋盘格要 P6）").arg(d.strCalibMethod));
    }
    // 20261010 ZJH 拍照位置表：有就必须是对象数组
    if (o.contains(QStringLiteral("positions"))) {
        const QJsonValue v = o.value(QStringLiteral("positions"));   // 20261010 ZJH 原值
        // 20261031 ZJH 不是数组：拒
        if (!v.isArray()) return fail(pErr, wrongType(QStringLiteral("positions"), QCoreApplication::translate("AssemblyDef", "数组")));
        const QJsonArray arr = v.toArray();   // 20261010 ZJH 各行
        for (int i = 0; i < arr.size(); ++i) {                       // 20261031 ZJH 逐行读
            AsmPosition p;   // 20261010 ZJH 这一行
            if (!readPosition(arr.at(i), i, &p, pErr)) return false;  // 20261031 ZJH 这一行读不成：拒（原因已写）
            d.vecPositions.push_back(p);   // 20261010 ZJH 收下
        }
    }
    // 20261010 ZJH 平台：轴向是否 ±1 交给 validate。
    // 20261011 ZJH Q4：type = XYD（XYθ）/ UVW / DXY（θXY）。逻辑平台恒为 XYD（求解、补偿、标定都在虚拟 XYD 里做）；
    // UVW / θXY 的逻辑轴向固定 +1，物理方向读进 stage（设计 §2.1，裁定 Q4-R1 / R2）。缺轴 / 分体平台不认（Q4-R6）
    QJsonObject oPlat;   // 20261010 ZJH 平台段
    if (!readObject(o, QStringLiteral("platform"), &oPlat, pErr)) return false;  // 20261031 ZJH 平台段（缺 = 空对象）
    QString strType = QStringLiteral("XYD");   // 20261010 ZJH 缺省 XYD
    // 20261031 ZJH 平台类型写法（缺键 = XYD）
    if (!readString(oPlat, QStringLiteral("type"), QStringLiteral("platform.type"), &strType, pErr)) return false;
    d.platform.eType = align::PlatformType::XYD;   // 20261010 ZJH 逻辑平台 XYD
    if (strType == QStringLiteral("XYD")) {         // 20261031 ZJH XYθ 平台
        d.stage.eKind = align::StageKind::Xyd;      // 20261011 ZJH XYθ：实轴 = 虚拟轴，轴向在逻辑平台里
        // 20261031 ZJH X 轴向
        if (!readInt(oPlat, QStringLiteral("signX"), QStringLiteral("platform.signX"), &d.platform.sign.nX, pErr)) return false;
        // 20261031 ZJH Y 轴向
        if (!readInt(oPlat, QStringLiteral("signY"), QStringLiteral("platform.signY"), &d.platform.sign.nY, pErr)) return false;
        // 20261031 ZJH D 轴向
        if (!readInt(oPlat, QStringLiteral("signD"), QStringLiteral("platform.signD"), &d.platform.sign.nD, pErr)) return false;
    } else if (strType == QStringLiteral("UVW")) {  // 20261031 ZJH UVW 平台
        d.stage.eKind = align::StageKind::Uvw;      // 20261011 ZJH UVW
        if (!readUvwPlatform(oPlat, &d.stage.uvw, pErr)) return false;  // 20261031 ZJH 读 UVW 构型与各轴
        d.platform.sign = align::AxisSign{1, 1, 1};   // 20261011 ZJH 逻辑轴向 +1（物理方向在 σ）
    } else if (strType == QStringLiteral("DXY")) {  // 20261031 ZJH θXY 平台
        d.stage.eKind = align::StageKind::Dxy;      // 20261011 ZJH θXY：signX/Y/D 是物理轴向
        // 20261031 ZJH 物理 X 方向
        if (!readInt(oPlat, QStringLiteral("signX"), QStringLiteral("platform.signX"), &d.stage.dxySign.nX, pErr)) return false;
        // 20261031 ZJH 物理 Y 方向
        if (!readInt(oPlat, QStringLiteral("signY"), QStringLiteral("platform.signY"), &d.stage.dxySign.nY, pErr)) return false;
        // 20261031 ZJH 物理 D 方向
        if (!readInt(oPlat, QStringLiteral("signD"), QStringLiteral("platform.signD"), &d.stage.dxySign.nD, pErr)) return false;
        d.platform.sign = align::AxisSign{1, 1, 1};   // 20261011 ZJH 逻辑轴向 +1
    } else if (strType == QStringLiteral("ROBOT")) {  // 20261031 ZJH 机械手
        // 20261012 ZJH Q9a 机械手：signX/Y/D 是控制器 X / Y / Rz 的方向（物理方向），基座在控制器坐标里，工作范围是 TCP 到基座的平面距离
        d.stage.eKind = align::StageKind::Robot;      // 20261031 ZJH 运控平台种类：机械手
        align::RobotParam& r = d.stage.robot;   // 20261012 ZJH 机械手参数（缺省见 RobotParam）
        // 20261031 ZJH 控制器 X 方向
        if (!readInt(oPlat, QStringLiteral("signX"), QStringLiteral("platform.signX"), &r.sign.nX, pErr)) return false;
        // 20261031 ZJH 控制器 Y 方向
        if (!readInt(oPlat, QStringLiteral("signY"), QStringLiteral("platform.signY"), &r.sign.nY, pErr)) return false;
        // 20261031 ZJH 控制器 Rz 方向
        if (!readInt(oPlat, QStringLiteral("signD"), QStringLiteral("platform.signD"), &r.sign.nD, pErr)) return false;
        // 20261031 ZJH 基座 X（控制器坐标）
        if (!readDouble(oPlat, QStringLiteral("baseX"), QStringLiteral("platform.baseX"), &r.vBase.dX, pErr)) return false;
        // 20261031 ZJH 基座 Y（控制器坐标）
        if (!readDouble(oPlat, QStringLiteral("baseY"), QStringLiteral("platform.baseY"), &r.vBase.dY, pErr)) return false;
        // 20261031 ZJH 工作范围内半径
        if (!readDouble(oPlat, QStringLiteral("rMin"), QStringLiteral("platform.rMin"), &r.dRMin, pErr)) return false;
        // 20261031 ZJH 工作范围外半径
        if (!readDouble(oPlat, QStringLiteral("rMax"), QStringLiteral("platform.rMax"), &r.dRMax, pErr)) return false;
        d.platform.sign = align::AxisSign{1, 1, 1};   // 20261012 ZJH 逻辑轴向 +1（物理方向在机械手参数里，裁定 Q4-R2 / Q9a-R1）
    } else {  // 20261031 ZJH 认不得的平台类型
        // 20261031 ZJH 拒：点名写的类型、列出认得的
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "平台类型「%1」不认识（认得 XYD、UVW、DXY、ROBOT）").arg(strType));
    }
    // 20261010 ZJH 超限
    QJsonObject oLim;   // 20261010 ZJH 超限段
    if (!readObject(o, QStringLiteral("limits"), &oLim, pErr)) return false;  // 20261031 ZJH 超限段（缺 = 空对象）
    // 20261031 ZJH X 上限
    if (!readDouble(oLim, QStringLiteral("maxX"), QStringLiteral("limits.maxX"), &d.limits.dMaxX, pErr)) return false;
    // 20261031 ZJH Y 上限
    if (!readDouble(oLim, QStringLiteral("maxY"), QStringLiteral("limits.maxY"), &d.limits.dMaxY, pErr)) return false;
    // 20261031 ZJH D 上限
    if (!readDouble(oLim, QStringLiteral("maxD"), QStringLiteral("limits.maxD"), &d.limits.dMaxD, pErr)) return false;
    // 20261031 ZJH X 下限
    if (!readDouble(oLim, QStringLiteral("minX"), QStringLiteral("limits.minX"), &d.limits.dMinX, pErr)) return false;
    // 20261031 ZJH Y 下限
    if (!readDouble(oLim, QStringLiteral("minY"), QStringLiteral("limits.minY"), &d.limits.dMinY, pErr)) return false;
    // 20261031 ZJH D 下限
    if (!readDouble(oLim, QStringLiteral("minD"), QStringLiteral("limits.minD"), &d.limits.dMinD, pErr)) return false;
    // 20261010 ZJH 运动输出
    QJsonObject oMotion;   // 20261010 ZJH 运动段
    if (!readObject(o, QStringLiteral("motion"), &oMotion, pErr)) return false;  // 20261031 ZJH 运动段（缺 = 空对象）
    if (!readMotion(oMotion, &d.motion, pErr)) return false;                     // 20261031 ZJH 读运动输出（含仿真、机械手、周期交换、插件）
    // 20261010 ZJH PLC 命令字触发
    QJsonObject oPlc;   // 20261010 ZJH PLC 段
    if (!readObject(o, QStringLiteral("plc"), &oPlc, pErr)) return false;        // 20261031 ZJH PLC 段（缺 = 空对象）
    // 20261031 ZJH 是否启用 PLC 命令字触发
    if (!readBool(oPlc, QStringLiteral("enabled"), QStringLiteral("plc.enabled"), &d.plc.bEnabled, pErr)) return false;
    // 20261031 ZJH 字读写通道名
    if (!readString(oPlc, QStringLiteral("channel"), QStringLiteral("plc.channel"), &d.plc.strChannel, pErr)) return false;
    // 20261031 ZJH 命令字映射基址
    if (!readInt(oPlc, QStringLiteral("base"), QStringLiteral("plc.base"), &d.plc.nBase, pErr)) return false;
    // 20261031 ZJH 轮询周期（毫秒）
    if (!readInt(oPlc, QStringLiteral("pollMs"), QStringLiteral("plc.pollMs"), &d.plc.nPollMs, pErr)) return false;
    // 20261106 ZJH 现场简化 P4：整数倍率指数（缺键 = 3；范围由校验核）
    if (!readInt(oPlc, QStringLiteral("intExp"), QStringLiteral("plc.intExp"), &d.plc.nIntExp, pErr)) return false;
    // 20261012 ZJH Q9a-T4 机器人请求：有就必须是对象（缺键 = 关、其余取缺省口径）
    QJsonObject oReq;   // 20261012 ZJH robotReq 段
    if (!readObject(o, QStringLiteral("robotReq"), &oReq, pErr)) return false;  // 20261031 ZJH robotReq 段（缺 = 空对象）
    // 20261031 ZJH 是否启用机器人请求
    if (!readBool(oReq, QStringLiteral("enabled"), QStringLiteral("robotReq.enabled"), &d.robotReq.bEnabled, pErr)) return false;
    // 20261031 ZJH 文本通道名
    if (!readString(oReq, QStringLiteral("channel"), QStringLiteral("robotReq.channel"), &d.robotReq.strChannel, pErr)) return false;
    // 20261031 ZJH 请求关键字
    if (!readString(oReq, QStringLiteral("request"), QStringLiteral("robotReq.request"), &d.robotReq.strRequest, pErr)) return false;
    // 20261031 ZJH OK 回复模板
    if (!readString(oReq, QStringLiteral("ok"), QStringLiteral("robotReq.ok"), &d.robotReq.strOk, pErr)) return false;
    // 20261031 ZJH NG 回复模板
    if (!readString(oReq, QStringLiteral("ng"), QStringLiteral("robotReq.ng"), &d.robotReq.strNg, pErr)) return false;
    // 20261031 ZJH 回复里坐标的小数位数
    if (!readInt(oReq, QStringLiteral("decimals"), QStringLiteral("robotReq.decimals"), &d.robotReq.nDecimals, pErr)) return false;
    // 20261018 ZJH Q13e-T4 数字 I/O 触发：有就必须是对象（缺键 = 关、其余取缺省口径）；动作表每项是 {action, line}
    QJsonObject oIo;   // 20261018 ZJH io 段
    if (!readObject(o, QStringLiteral("io"), &oIo, pErr)) return false;   // 20261018 ZJH 取 io 段（缺 = 空对象，各字段取缺省）；不是对象返回假
    if (!readBool(oIo, QStringLiteral("enabled"), QStringLiteral("io.enabled"), &d.io.bEnabled, pErr)) return false;   // 20261018 ZJH 开关（缺 = 关）
    if (!readString(oIo, QStringLiteral("device"), QStringLiteral("io.device"), &d.io.strDevice, pErr)) return false;   // 20261018 ZJH 设备名
    if (!readInt(oIo, QStringLiteral("pollMs"), QStringLiteral("io.pollMs"), &d.io.nPollMs, pErr)) return false;   // 20261018 ZJH 轮询周期（范围由校验核）
    if (oIo.contains(QStringLiteral("actions"))) {   // 20261018 ZJH 写了动作表才读（没写 = 空，开着时校验拒）
        const QJsonValue vActs = oIo.value(QStringLiteral("actions"));   // 20261018 ZJH 原值
        // 20261018 ZJH 不是数组：拒
        if (!vActs.isArray()) return fail(pErr, wrongType(QStringLiteral("io.actions"), QCoreApplication::translate("AssemblyDef", "对象数组")));
        const QJsonArray arrActs = vActs.toArray();   // 20261018 ZJH 动作表
        for (int i = 0; i < arrActs.size(); ++i) {   // 20261018 ZJH 逐项读
            const QString strAt = QStringLiteral("io.actions[%1]").arg(i);   // 20261018 ZJH 报错时点名这一项
            // 20261018 ZJH 这一项不是对象：拒
            if (!arrActs.at(i).isObject()) return fail(pErr, wrongType(strAt, QCoreApplication::translate("AssemblyDef", "对象")));
            const QJsonObject oAct = arrActs.at(i).toObject();   // 20261018 ZJH 这一项
            AsmIoAction act;   // 20261018 ZJH 缺键取缺省（校验再核）
            if (!readInt(oAct, QStringLiteral("action"), strAt + QStringLiteral(".action"), &act.nAction, pErr)) return false;   // 20261018 ZJH 动作码
            if (!readInt(oAct, QStringLiteral("line"), strAt + QStringLiteral(".line"), &act.nLine, pErr)) return false;   // 20261018 ZJH 输入线号
            d.io.vecActions.append(act);   // 20261018 ZJH 收下（合不合法由校验核）
        }
    }
    QJsonObject oIoOut;   // 20261018 ZJH io.outputs 段
    if (!readObject(oIo, QStringLiteral("outputs"), &oIoOut, pErr)) return false;   // 20261018 ZJH 缺 = 空对象（各线取缺省 -1 = 不接）
    if (!readInt(oIoOut, QStringLiteral("busy"), QStringLiteral("io.outputs.busy"), &d.io.nBusy, pErr)) return false;   // 20261018 ZJH 忙
    if (!readInt(oIoOut, QStringLiteral("done"), QStringLiteral("io.outputs.done"), &d.io.nDone, pErr)) return false;   // 20261018 ZJH 完成
    if (!readInt(oIoOut, QStringLiteral("ok"), QStringLiteral("io.outputs.ok"), &d.io.nOk, pErr)) return false;   // 20261018 ZJH OK
    if (!readInt(oIoOut, QStringLiteral("ng"), QStringLiteral("io.outputs.ng"), &d.io.nNg, pErr)) return false;   // 20261018 ZJH NG
    if (!readInt(oIoOut, QStringLiteral("error"), QStringLiteral("io.outputs.error"), &d.io.nError, pErr)) return false;   // 20261018 ZJH 出错
    // 20261013 ZJH Q10a-T4 相机同步：有就必须是对象，mode 只认 io（缺键 = 软触发并行）
    // 20261014 ZJH Q10a 评审 A-M6：mode 也认 soft（= 并行软触发，同不写；写盘只在 io 时写）——原来显式写 soft 反而被拒；有段没 mode 照旧拒
    QJsonObject oSync;   // 20261013 ZJH sync 段
    if (!readObject(o, QStringLiteral("sync"), &oSync, pErr)) return false;  // 20261031 ZJH sync 段（缺 = 空对象）
    if (!oSync.isEmpty()) {  // 20261031 ZJH 写了 sync 段才看模式
        QString strMode;     // 20261031 ZJH 同步模式写法
        // 20261031 ZJH 读模式（有段就必须写）
        if (!readString(oSync, QStringLiteral("mode"), QStringLiteral("sync.mode"), &strMode, pErr)) return false;
        if (strMode == QStringLiteral("io")) {  // 20261031 ZJH 硬触发同步
            d.sync.bIo = true;                  // 20261031 ZJH 置硬触发同步
            // 20261031 ZJH IO 设备名
            if (!readString(oSync, QStringLiteral("device"), QStringLiteral("sync.device"), &d.sync.strDevice, pErr)) return false;
            // 20261031 ZJH 输出线号
            if (!readInt(oSync, QStringLiteral("line"), QStringLiteral("sync.line"), &d.sync.nLine, pErr)) return false;
            // 20261031 ZJH 脉宽（毫秒）
            if (!readInt(oSync, QStringLiteral("pulseMs"), QStringLiteral("sync.pulseMs"), &d.sync.nPulseMs, pErr)) return false;
        } else if (strMode != QStringLiteral("soft")) {  // 20261031 ZJH 既不是 io 也不是 soft
            // 20261031 ZJH 拒：点名写的模式
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "sync.mode 只认 io（硬触发同步）或 soft（并行软触发）：「%1」").arg(strMode));
        }
    }
    // 20261014 ZJH Q10c-T3 按拍照阶段选采集序列：有就必须是对象，键只认五个拍照阶段，值是文字（空串 = 没设）
    QJsonObject oSeq;   // 20261014 ZJH acqSequences 段
    if (!readObject(o, QStringLiteral("acqSequences"), &oSeq, pErr)) return false;  // 20261031 ZJH acqSequences 段（缺 = 空对象）
    for (auto it = oSeq.constBegin(); it != oSeq.constEnd(); ++it) {   // 20261014 ZJH 逐个阶段
        const int nShot = asmShotOfKey(it.key());                       // 20261014 ZJH 写法 → 拍照阶段
        if (nShot < 0) {                                                // 20261014 ZJH 认不得的阶段
            // 20261031 ZJH 拒：点名认不得的键
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "acqSequences 的键只认 target / object / recheck / calib / pick：「%1」").arg(it.key()));
        }
        QString strName;                                                // 20261014 ZJH 序列名
        // 20261031 ZJH 读序列名，值不是文字时拒
        if (!readString(oSeq, it.key(), QStringLiteral("acqSequences.%1").arg(it.key()), &strName, pErr)) return false;
        if (!strName.isEmpty()) d.mapAcqSequences.insert(nShot, strName);   // 20261014 ZJH 空串 = 没设
    }
    // 20261011 ZJH Q2a-T9 卡槽表：有就必须是对象数组
    if (o.contains(QStringLiteral("slots"))) {
        const QJsonValue v = o.value(QStringLiteral("slots"));   // 20261011 ZJH 原值
        // 20261031 ZJH 不是数组：拒
        if (!v.isArray()) return fail(pErr, wrongType(QStringLiteral("slots"), QCoreApplication::translate("AssemblyDef", "数组")));
        const QJsonArray arr = v.toArray();   // 20261011 ZJH 各项
        for (int i = 0; i < arr.size(); ++i) {                   // 20261031 ZJH 逐项读
            AsmSlot s;   // 20261011 ZJH 这一项
            if (!readSlot(arr.at(i), i, &s, pErr)) return false;  // 20261031 ZJH 这一项读不成：拒（原因已写）
            d.vecSlots.push_back(s);   // 20261011 ZJH 收下
        }
    }
    // 20261011 ZJH Q2e 可选工段：有就必须是对象，loop / recheck 是布尔（缺键 = 生成）
    QJsonObject oSec;   // 20261011 ZJH 可选工段段
    if (!readObject(o, QStringLiteral("sections"), &oSec, pErr)) return false;  // 20261031 ZJH sections 段（缺 = 空对象）
    // 20261031 ZJH 闭环段生成不生成
    if (!readBool(oSec, QStringLiteral("loop"), QStringLiteral("sections.loop"), &d.sections.bLoop, pErr)) return false;
    // 20261031 ZJH 复检段生成不生成
    if (!readBool(oSec, QStringLiteral("recheck"), QStringLiteral("sections.recheck"), &d.sections.bRecheck, pErr)) return false;
    if (!readBool(oSec, QStringLiteral("pick"), QStringLiteral("sections.pick"), &d.sections.bPick, pErr)) return false;   // 20261013 ZJH Q9c-T2 拾取段（缺键 = 不生成）
    // 20261012 ZJH Q8 机台设置（缺 = 缺省；类型不对点名完整路径）
    // 20261012 ZJH Q8 评审 A-I3：machine 段读坏只丢这一段（只管显示，不能让工位装不上，ADR 0015）——取缺省、原值留进 extra 原样往返、
    // 原因记在 strMachineErr 交给示意说明；用户在机台页改一次设置时 setAssemblyMachine 用新值覆盖
    QString strMachineErr;   // 20261012 ZJH 读坏的原因
    if (!readMachine(o, &d.machine, &strMachineErr)) {  // 20261031 ZJH machine 段读坏
        d.machine = AsmMachineDef();                    // 20261031 ZJH 取缺省
        d.strMachineErr = strMachineErr;                // 20261031 ZJH 原因留给机台示意说明
        d.extra.insert(QStringLiteral("machine"), o.value(QStringLiteral("machine")));  // 20261031 ZJH 原值留进 extra 原样往返
    }
    *pOut = d;     // 20261010 ZJH 全部读成才写出（失败不改输出）
    return true;   // 20261010 ZJH 成功
}

// 20261031 ZJH 把装配定义写成 JSON：从 extra 起，认识的键覆盖
QJsonObject AssemblyDef::toJson() const {
    QJsonObject o = extra;   // 20261010 ZJH 从不认识的键起，认识的键覆盖
    o.insert(QStringLiteral("version"), nVersion);                         // 20261010 ZJH 版本
    o.insert(QStringLiteral("template"), strTemplate);                     // 20261010 ZJH 工艺模板
    o.insert(QStringLiteral("products"), QJsonArray::fromStringList(lstProducts));   // 20261010 ZJH 品种表
    o.insert(QStringLiteral("product"), nProduct);                         // 20261010 ZJH 当前品种
    QJsonArray arrPos;   // 20261010 ZJH 拍照位置表
    for (const AsmPosition& p : vecPositions) arrPos.append(writePosition(p));   // 20261010 ZJH 逐行写
    o.insert(QStringLiteral("positions"), arrPos);  // 20261031 ZJH 挂进装配段
    QJsonObject oPlat;   // 20261010 ZJH 平台
    switch (stage.eKind) {   // 20261011 ZJH Q4 按物理平台写（XYθ 照旧四个键：老文件存一次逐字节不变）
    case align::StageKind::Xyd:                     // 20261031 ZJH XYθ 平台
        oPlat.insert(QStringLiteral("type"), QStringLiteral("XYD"));           // 20261010 ZJH XYθ
        oPlat.insert(QStringLiteral("signX"), platform.sign.nX);               // 20261010 ZJH 轴向
        oPlat.insert(QStringLiteral("signY"), platform.sign.nY);               // 20261031 ZJH Y 轴向
        oPlat.insert(QStringLiteral("signD"), platform.sign.nD);               // 20261031 ZJH D 轴向
        break;
    case align::StageKind::Uvw:  // 20261031 ZJH UVW 平台
        oPlat = writeUvwPlatform(stage);                                       // 20261011 ZJH UVW：构型、滑块、各轴、允许转角、四轴门限
        break;
    case align::StageKind::Dxy:  // 20261031 ZJH θXY 平台
        oPlat.insert(QStringLiteral("type"), QStringLiteral("DXY"));           // 20261011 ZJH θXY
        oPlat.insert(QStringLiteral("signX"), stage.dxySign.nX);               // 20261011 ZJH 物理轴向
        oPlat.insert(QStringLiteral("signY"), stage.dxySign.nY);               // 20261031 ZJH 物理 Y 方向
        oPlat.insert(QStringLiteral("signD"), stage.dxySign.nD);               // 20261031 ZJH 物理 D 方向
        break;
    case align::StageKind::Robot:  // 20261031 ZJH 机械手
        oPlat.insert(QStringLiteral("type"), QStringLiteral("ROBOT"));         // 20261012 ZJH Q9a 机械手
        oPlat.insert(QStringLiteral("signX"), stage.robot.sign.nX);            // 20261012 ZJH 控制器 X / Y / Rz 的方向
        oPlat.insert(QStringLiteral("signY"), stage.robot.sign.nY);            // 20261031 ZJH 控制器 Y 方向
        oPlat.insert(QStringLiteral("signD"), stage.robot.sign.nD);            // 20261031 ZJH 控制器 Rz 方向
        oPlat.insert(QStringLiteral("baseX"), stage.robot.vBase.dX);           // 20261012 ZJH 基座（控制器坐标）
        oPlat.insert(QStringLiteral("baseY"), stage.robot.vBase.dY);           // 20261031 ZJH 基座 Y
        oPlat.insert(QStringLiteral("rMin"), stage.robot.dRMin);               // 20261012 ZJH 工作范围
        oPlat.insert(QStringLiteral("rMax"), stage.robot.dRMax);               // 20261031 ZJH 外半径
        break;
    }
    o.insert(QStringLiteral("platform"), oPlat);  // 20261031 ZJH 平台段挂进装配段
    QJsonObject oLim;   // 20261010 ZJH 超限
    oLim.insert(QStringLiteral("maxX"), limits.dMaxX);  // 20261031 ZJH X 上限
    oLim.insert(QStringLiteral("maxY"), limits.dMaxY);  // 20261031 ZJH Y 上限
    oLim.insert(QStringLiteral("maxD"), limits.dMaxD);  // 20261031 ZJH D 上限
    oLim.insert(QStringLiteral("minX"), limits.dMinX);  // 20261031 ZJH X 下限
    oLim.insert(QStringLiteral("minY"), limits.dMinY);  // 20261031 ZJH Y 下限
    oLim.insert(QStringLiteral("minD"), limits.dMinD);  // 20261031 ZJH D 下限
    o.insert(QStringLiteral("limits"), oLim);           // 20261031 ZJH 挂进装配段
    QJsonObject oStart;   // 20261010 ZJH 仿真起始轴位
    oStart.insert(QStringLiteral("x"), motion.sim.axisStart.dX);  // 20261031 ZJH 起始 X
    oStart.insert(QStringLiteral("y"), motion.sim.axisStart.dY);  // 20261031 ZJH 起始 Y
    oStart.insert(QStringLiteral("d"), motion.sim.axisStart.dD);  // 20261031 ZJH 起始 D
    QJsonObject oSim;   // 20261010 ZJH 仿真平台
    oSim.insert(QStringLiteral("gain"), motion.sim.dGain);        // 20261031 ZJH 走到率
    oSim.insert(QStringLiteral("delayMs"), motion.sim.nDelayMs);  // 20261031 ZJH 运动耗时（毫秒）
    oSim.insert(QStringLiteral("start"), oStart);                 // 20261031 ZJH 起始轴位
    oSim.insert(QStringLiteral("scene"), motion.sim.scene);       // 20261031 ZJH 虚拟场景原样写回
    QJsonObject oMotion;   // 20261010 ZJH 运动输出
    oMotion.insert(QStringLiteral("kind"), motionKey(motion.eKind));                      // 20261031 ZJH 运动输出方式
    oMotion.insert(QStringLiteral("channel"), motion.strChannel);  // 20261031 ZJH 通道名
    oMotion.insert(QStringLiteral("base"), motion.nBase);  // 20261031 ZJH 运动输出的寄存器基址
    oMotion.insert(QStringLiteral("timeoutMs"), motion.nTimeoutMs);                       // 20261031 ZJH 等到位超时（毫秒）
    if (motion.nPollMs != 10) oMotion.insert(QStringLiteral("pollMs"), motion.nPollMs);   // 20261014 ZJH Q11a-T2 只在改过时写（老方案存一次逐字节不变）
    // 20261012 ZJH Q9a 机械手文本协议：只在种类是 robot 时写（别的种类的老方案存一次逐字节不变）
    if (motion.eKind == AsmMotionKind::Robot) {
        const AsmRobotMotionDef& r = motion.robot;   // 20261012 ZJH 协议
        QJsonObject oRobot;                          // 20261012 ZJH robot 子段（全写，现场照着改）
        oRobot.insert(QStringLiteral("move"), r.strMove);  // 20261031 ZJH 移动命令模板
        oRobot.insert(QStringLiteral("ack"), r.strAck);    // 20261031 ZJH 应答关键字
        oRobot.insert(QStringLiteral("error"), r.strError);  // 20261031 ZJH 出错关键字
        oRobot.insert(QStringLiteral("done"), r.strDone);    // 20261031 ZJH 到位关键字
        oRobot.insert(QStringLiteral("getPos"), r.strGetPos);  // 20261031 ZJH 读位置命令
        oRobot.insert(QStringLiteral("pos"), r.strPos);        // 20261031 ZJH 位置回复关键字
        oRobot.insert(QStringLiteral("posFields"), r.strPosFields);  // 20261031 ZJH 位置回复的字段次序
        oRobot.insert(QStringLiteral("waitDone"), r.bWaitDone);      // 20261031 ZJH 是否等到位行
        oRobot.insert(QStringLiteral("z"), r.dZ);                    // 20261031 ZJH 下发的 Z 值
        oRobot.insert(QStringLiteral("rx"), r.dRx);                  // 20261031 ZJH 下发的 Rx 值
        oRobot.insert(QStringLiteral("ry"), r.dRy);                  // 20261031 ZJH 下发的 Ry 值
        oRobot.insert(QStringLiteral("decimals"), r.nDecimals);      // 20261031 ZJH 坐标小数位数
        oRobot.insert(QStringLiteral("inPosMm"), r.dInPosMm);        // 20261031 ZJH 到位判定的平移容差（mm）
        oRobot.insert(QStringLiteral("inPosDeg"), r.dInPosDeg);      // 20261031 ZJH 到位判定的转角容差（度）
        oRobot.insert(QStringLiteral("ackTimeoutMs"), r.nAckTimeoutMs);  // 20261031 ZJH 等应答的时限（毫秒）
        oRobot.insert(QStringLiteral("pollMs"), r.nPollMs);              // 20261031 ZJH 读位置的轮询周期（毫秒）
        oMotion.insert(QStringLiteral("robot"), oRobot);                 // 20261031 ZJH 挂进运动段
    }
    // 20261014 ZJH Q11a 周期交换：只在种类是 cyclic 时写（别的种类的老方案存一次逐字节不变）
    if (motion.eKind == AsmMotionKind::Cyclic) {
        QJsonObject oCyclic;   // 20261014 ZJH cyclic 子段（全写，现场照着对 PLC / 网关的映射）
        oCyclic.insert(QStringLiteral("out"), motion.cyclic.nOutBase);   // 20261014 ZJH 输出块基址
        oCyclic.insert(QStringLiteral("in"), motion.cyclic.nInBase);   // 20261014 ZJH 输入块基址
        oCyclic.insert(QStringLiteral("format"), asmWordFormatKey(motion.cyclic.eFormat));   // 20261014 ZJH 数值格式
        oCyclic.insert(QStringLiteral("wordOrder"), asmWordOrderKey(motion.cyclic.eOrder));   // 20261014 ZJH 字序
        oMotion.insert(QStringLiteral("cyclic"), oCyclic);   // 20261014 ZJH 挂进运动段
    }
    // 20261014 ZJH Q11b 评审 A-S3：设备名与轴映射非空就写（不看种类）——向导里切到别的运动输出、停手生效、再切回来，方案里的轴映射不丢
    //（原来只在 plugin 时写，切一下就静默回到 0..n−1、改动错的轴）。读本来就不分种类，校验只在 plugin 时核；老方案没有这两个键，存盘不变
    {
        if (!motion.strDevice.isEmpty()) oMotion.insert(QStringLiteral("device"), motion.strDevice);   // 20261014 ZJH 运动设备名
        if (!motion.vecAxisMap.isEmpty()) {                          // 20261014 ZJH 给了轴映射才写
            QJsonArray arrMap;                                       // 20261014 ZJH 轴映射
            for (const int n : motion.vecAxisMap) arrMap.append(n);  // 20261014 ZJH 逐项
            oMotion.insert(QStringLiteral("axisMap"), arrMap);       // 20261031 ZJH 挂进运动段
        }
    }
    oMotion.insert(QStringLiteral("sim"), oSim);                     // 20261031 ZJH 仿真平台子段
    o.insert(QStringLiteral("motion"), oMotion);                     // 20261031 ZJH 运动段挂进装配定义
    QJsonObject oPlc;   // 20261010 ZJH PLC 命令字触发
    oPlc.insert(QStringLiteral("enabled"), plc.bEnabled);            // 20261031 ZJH 是否启用 PLC 命令字触发
    oPlc.insert(QStringLiteral("channel"), plc.strChannel);          // 20261031 ZJH 字读写通道名
    oPlc.insert(QStringLiteral("base"), plc.nBase);                  // 20261031 ZJH 命令字映射基址
    oPlc.insert(QStringLiteral("pollMs"), plc.nPollMs);              // 20261031 ZJH 轮询周期（毫秒）
    if (plc.nIntExp != 3) oPlc.insert(QStringLiteral("intExp"), plc.nIntExp);   // 20261106 ZJH 现场简化 P4：整数倍率指数，只在改过时写
    o.insert(QStringLiteral("plc"), oPlc);  // 20261031 ZJH 挂进装配定义
    // 20261012 ZJH Q9a-T4 机器人请求：只在开着时写（没开的老方案存一次不多一个键）；开着就全写（现场照着改机器人程序）
    if (robotReq.bEnabled) {
        QJsonObject oReq;                   // 20261031 ZJH robotReq 段
        oReq.insert(QStringLiteral("enabled"), true);  // 20261031 ZJH 开关（只在开着时写，所以恒为真）
        oReq.insert(QStringLiteral("channel"), robotReq.strChannel);  // 20261031 ZJH 文本通道名
        oReq.insert(QStringLiteral("request"), robotReq.strRequest);  // 20261031 ZJH 请求关键字
        oReq.insert(QStringLiteral("ok"), robotReq.strOk);            // 20261031 ZJH OK 回复模板
        oReq.insert(QStringLiteral("ng"), robotReq.strNg);            // 20261031 ZJH NG 回复模板
        oReq.insert(QStringLiteral("decimals"), robotReq.nDecimals);  // 20261031 ZJH 回复里坐标的小数位数
        o.insert(QStringLiteral("robotReq"), oReq);                   // 20261031 ZJH 挂进装配定义
    }
    // 20261018 ZJH Q13e-T4 数字 I/O 触发：只在开着时写（没开的老方案存一次不多一个键）；开着就全写（现场照着接线）
    if (io.bEnabled) {
        QJsonObject oIo;   // 20261018 ZJH io 段
        oIo.insert(QStringLiteral("enabled"), true);           // 20261018 ZJH 开关（只在开着时写，所以恒为真）
        oIo.insert(QStringLiteral("device"), io.strDevice);    // 20261018 ZJH 设备名
        oIo.insert(QStringLiteral("pollMs"), io.nPollMs);      // 20261018 ZJH 轮询周期
        QJsonArray arrActs;   // 20261018 ZJH 动作 → 输入线
        // 20261018 ZJH 每条动作线写成 {action, line}
        for (const AsmIoAction& a : io.vecActions) arrActs.append(QJsonObject{{QStringLiteral("action"), a.nAction}, {QStringLiteral("line"), a.nLine}});
        oIo.insert(QStringLiteral("actions"), arrActs);   // 20261018 ZJH 动作表
        // 20261018 ZJH 五根握手输出全写（-1 = 不接也写出来，现场一眼看到哪根没接）
        oIo.insert(QStringLiteral("outputs"), QJsonObject{{QStringLiteral("busy"), io.nBusy}, {QStringLiteral("done"), io.nDone}, {QStringLiteral("ok"), io.nOk},
                                                        {QStringLiteral("ng"), io.nNg}, {QStringLiteral("error"), io.nError}});
        o.insert(QStringLiteral("io"), oIo);   // 20261018 ZJH 挂进装配定义
    }
    // 20261013 ZJH Q10a-T4 相机同步：只在硬触发同步时写（软触发并行的老方案存一次不多一个键）
    if (sync.bIo) {
        QJsonObject oSync;  // 20261031 ZJH sync 段
        oSync.insert(QStringLiteral("mode"), QStringLiteral("io"));  // 20261031 ZJH 硬触发同步模式
        oSync.insert(QStringLiteral("device"), sync.strDevice);      // 20261031 ZJH IO 设备名
        oSync.insert(QStringLiteral("line"), sync.nLine);            // 20261031 ZJH 输出线号
        oSync.insert(QStringLiteral("pulseMs"), sync.nPulseMs);      // 20261031 ZJH 脉宽（毫秒）
        o.insert(QStringLiteral("sync"), oSync);                     // 20261031 ZJH 挂进装配定义
    }
    // 20261014 ZJH Q10c-T3 按拍照阶段选采集序列：只写设了的（全没设的老方案存一次不多一个键）
    QJsonObject oSeq;
    // 20261031 ZJH 逐个拍照阶段，只写设了序列的
    for (auto it = mapAcqSequences.constBegin(); it != mapAcqSequences.constEnd(); ++it) {
        if (!it.value().isEmpty()) oSeq.insert(asmShotKey(static_cast<AsmShot>(it.key())), it.value());  // 20261031 ZJH 键用拍照阶段名
    }
    if (!oSeq.isEmpty()) o.insert(QStringLiteral("acqSequences"), oSeq);  // 20261031 ZJH 有设了的才挂进去
    // 20261011 ZJH Q2a-T9 卡槽表：有才写（没挂卡槽的老方案存一次不多一个键）；extra 里不会有 slots（认识的键不进 extra）
    if (!vecSlots.isEmpty()) {
        QJsonArray arrSlots;   // 20261011 ZJH 各项
        for (const AsmSlot& s : vecSlots) arrSlots.append(writeSlot(s));   // 20261011 ZJH 逐项写
        o.insert(QStringLiteral("slots"), arrSlots);                       // 20261031 ZJH 挂进装配定义
    }
    // 20261011 ZJH Q2e 可选工段：只写关掉的键（两段都生成的老方案存一次不多一个键）
    QJsonObject oSec;
    if (!sections.bLoop) oSec.insert(QStringLiteral("loop"), false);  // 20261031 ZJH 关了闭环才写
    if (!sections.bRecheck) oSec.insert(QStringLiteral("recheck"), false);  // 20261031 ZJH 关了复检才写
    if (sections.bPick) oSec.insert(QStringLiteral("pick"), true);   // 20261013 ZJH Q9c-T2 拾取段缺省不生成：只在开着时写
    if (!oSec.isEmpty()) o.insert(QStringLiteral("sections"), oSec);        // 20261031 ZJH 有关掉或开着的才挂进去
    // 20261012 ZJH Q8 机台设置：只写不是缺省的段（没设过的老方案存一次不多一个键）
    const QJsonObject oMachine = writeMachine(machine);
    if (!oMachine.isEmpty()) o.insert(QStringLiteral("machine"), oMachine);  // 20261031 ZJH 不是缺省才挂进去
    if (strCalibMethod != QLatin1String("template")) o.insert(QStringLiteral("calibMethod"), strCalibMethod);   // 20261026 ZJH P2-f2b：只在不是模板时写
    if (bObjectOnce) o.insert(QStringLiteral("objectOnce"), true);   // 20261026 ZJH P2-g2：只在真时写（老方案存一次逐字节不变）
    return o;   // 20261010 ZJH 返回
}

// 20261031 ZJH 核装配定义：同步、模板、品种、位置、配对、平台、超限、运动输出、触发与卡槽
bool AssemblyDef::validate(QString* pErr) const {
    // 20261013 ZJH Q10a-T4 相机同步：设备名非空、线号 ≥ 0、脉宽 1–1000 ms（设备在不在方案 io.devices 里由装配时核）
    if (sync.bIo) {
        // 20261031 ZJH 没选 IO 设备：拒
        if (sync.strDevice.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "硬触发同步要选 IO 设备"));
        // 20261031 ZJH 线号为负：拒
        if (sync.nLine < 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "硬触发同步的输出线号不得为负（当前 %1）").arg(sync.nLine));
        // 20261031 ZJH 脉宽出了 1–1000 ms：拒
        if (sync.nPulseMs < 1 || sync.nPulseMs > 1000) return fail(pErr, QCoreApplication::translate("AssemblyDef", "硬触发同步的脉宽要在 1–1000 ms（当前 %1）").arg(sync.nPulseMs));
        // 20261014 ZJH Q10c-T3（裁定 Q10c-R7）：采集序列只用于并行软触发——硬触发同步一个脉冲让线上全部相机曝光，与通道里逐张戳、改参数相冲
        const QMap<int, QString> mapLive = liveAcqSequences();   // 20261014 ZJH Q10c 评审 B-I2：关掉的工段留下的那一项不挡
        for (auto it = mapLive.constBegin(); it != mapLive.constEnd(); ++it) {   // 20261014 ZJH 逐个现有阶段的序列
            if (!it.value().isEmpty()) {  // 20261031 ZJH 这个阶段设了序列
                // 20261031 ZJH 拒：点名阶段与序列名
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "硬触发同步下不能用采集序列（%1 用了「%2」）：要用序列先把相机同步改回并行软触发")
                                      .arg(shotText(static_cast<AsmShot>(it.key())), it.value()));
            }
        }
    }
    // 20261010 ZJH ① 工艺模板：20261013 ZJH Q9c-T2 三种（引导对位 / 贴装 / 只拾取）
    if (strTemplate != kAsmTemplateGuide && strTemplate != kAsmTemplatePlace && strTemplate != kAsmTemplatePick) {
        // 20261031 ZJH 拒：点名写的模板名
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "工艺模板「%1」不认识（guidePlace 引导对位 / place 贴装 / pick 只拾取）").arg(strTemplate));
    }
    // 20261010 ZJH ② 品种表：非空、名字非空且唯一、当前下标在范围内
    if (lstProducts.isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "品种表不能为空"));
    QSet<QString> setProducts;   // 20261010 ZJH 已见过的品种名
    // 20261031 ZJH 逐个核品种名
    for (int i = 0; i < lstProducts.size(); ++i) {
        const QString& strP = lstProducts.at(i);   // 20261010 ZJH 第 i 个品种名
        // 20261031 ZJH 名字为空：拒，报第几个
        if (strP.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "第 %1 个品种名为空").arg(i + 1));
        // 20261031 ZJH 名字重复：拒
        if (setProducts.contains(strP)) return fail(pErr, QCoreApplication::translate("AssemblyDef", "品种名「%1」重复").arg(strP));
        setProducts.insert(strP);   // 20261010 ZJH 记下
    }
    if (nProduct < 0 || nProduct >= lstProducts.size()) {  // 20261031 ZJH 当前品种下标越界
        // 20261031 ZJH 拒：报出下标与品种数
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "当前品种下标 %1 越界（共 %2 个品种）").arg(nProduct).arg(lstProducts.size()));
    }
    // 20261010 ZJH ③ 拍照位置个数 1–16（先报个数：17 个时逐行规则往往也会违反，但个数才是根因）
    if (vecPositions.isEmpty() || vecPositions.size() > kAsmMaxPositions) {
        // 20261031 ZJH 拒：报出现有个数
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置要有 1–16 个（现在 %1 个）").arg(vecPositions.size()));
    }
    // 20261010 ZJH ④ 逐行：名字、相机、点号、安装、位置工位、定位节点
    QSet<QString> setNames;      // 20261010 ZJH 已见过的位置名
    QSet<QString> setStations;   // 20261010 ZJH 已见过的位置工位名
    // 20261031 ZJH 逐行核拍照位置
    for (int i = 0; i < vecPositions.size(); ++i) {
        const AsmPosition& p = vecPositions.at(i);   // 20261010 ZJH 第 i 行
        // 20261031 ZJH 名字为空：拒，报第几个
        if (p.strName.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "第 %1 个拍照位置没有名字").arg(i + 1));
        // 20261031 ZJH 名字重复：拒
        if (setNames.contains(p.strName)) return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置名「%1」重复").arg(p.strName));
        setNames.insert(p.strName);   // 20261010 ZJH 记下
        // 20261031 ZJH 没选相机：拒
        if (p.strCamera.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」没有选相机").arg(p.strName));
        // 20261012 ZJH Q9b-T2 标定点不配对：点号必须 0；目标 / 对象照旧 1–8
        if (p.eRole == AsmRole::Calib) {
            if (p.nPoint != 0) {  // 20261031 ZJH 标定点的点号不是 0
                // 20261031 ZJH 拒：报出写的点号
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是标定点：点号要填 0（标定点不配对，现在是 %2）").arg(p.strName).arg(p.nPoint));
            }
        } else if (p.eRole == AsmRole::Part) {  // 20261031 ZJH 料：点号是 Mark 序号
            // 20261013 ZJH Q9c-T2 料：点号是料 Mark 的序号（与目标 / 对象的点号互不相干，裁定 Q9c-R13）
            if (p.nPoint < 1 || p.nPoint > kAsmMaxPartMarks) {
                // 20261031 ZJH 拒：报出写的序号
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是料：点号是料 Mark 的序号，只能 1 或 2（现在 %2）").arg(p.strName).arg(p.nPoint));
            }
        } else if (p.nPoint < 1 || p.nPoint > kAsmMaxPoints) {  // 20261031 ZJH 目标、对象或目标+对象：点号越界
            // 20261031 ZJH 拒：报出写的点号
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」的点号 %2 越界（1–8）").arg(p.strName).arg(p.nPoint));
        }
        // 20261012 ZJH Q9b-T2 标定基准位要是有限数（没设时不看）
        if (p.bCalibBase && (!std::isfinite(p.axisCalibBase.dX) || !std::isfinite(p.axisCalibBase.dY) || !std::isfinite(p.axisCalibBase.dD))) {
            // 20261031 ZJH 拒：点名位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」的标定基准位不是有限数").arg(p.strName));
        }
        // 20261014 ZJH Q10b-T3 随动解封（Q1 起一律拒）：一台相机一种安装、随动要 D 直驱，在下面 ④a 查
        if (p.strStation.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」没有位置工位名").arg(p.strName));
        if (setStations.contains(p.strStation)) {  // 20261031 ZJH 位置工位名已被别的位置用过
            // 20261031 ZJH 拒：点名位置工位
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "位置工位「%1」被两个拍照位置共用").arg(p.strStation));
        }
        setStations.insert(p.strStation);   // 20261010 ZJH 记下
        // 20261031 ZJH 没有定位节点名：拒
        if (p.strMarkNode.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」没有定位节点名").arg(p.strName));
    }
    // 20261014 ZJH Q10b-T3 ④a 安装方式（裁定 Q10b-R7）：一台相机只能一种安装方式——标定按「相机/用途」存，一份标定只对得上一种换算；
    // 随动要 D 轴直接驱动——眼在手上的相机转角、随动标定 D± 的转角都直接取 D 读数（直线驱动的读数是行程）
    for (qsizetype i = 0; i < vecPositions.size(); ++i) {
        const AsmPosition& p = vecPositions.at(i);   // 20261014 ZJH 这一行
        // 20261014 ZJH 同一台相机前面的行：安装方式要一样（按位置表顺序报第一处，两个位置都点名）
        for (qsizetype j = 0; j < i; ++j) {
            const AsmPosition& q = vecPositions.at(j);   // 20261014 ZJH 前面的一行
            if (q.strCamera == p.strCamera && q.eMount != p.eMount) {  // 20261031 ZJH 同一台相机两行安装方式不同
                // 20261031 ZJH 拒：点名相机与两个位置的安装方式
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "相机「%1」的拍照位置安装方式不一致（「%2」是%3、「%4」是%5）：一台相机只能一种安装方式")
                                      .arg(p.strCamera, q.strName, mountText(q.eMount), p.strName, mountText(p.eMount)));
            }
        }
        // 20261026 ZJH P2-g2：「每次拍」只给目标行（对象本来每件都拍；目标+对象的目标是基准）
        if (p.bTargetEvery && p.eRole != AsmRole::Target) {
            // 20261031 ZJH 拒：点名位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」不是目标：「目标从哪来」只给目标行").arg(p.strName));
        }
        // 20261026 ZJH P2-g1（裁定 P2g-2）：目标+对象只许固定安装——基准是图像位置，相机随轴走时同一个像素不是同一处
        if (p.eRole == AsmRole::TargetRef && p.eMount != AsmMount::Fixed) {
            // 20261031 ZJH 拒：点名位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是目标+对象：只能固定安装（基准是图像位置，相机跟着轴走时同一个像素不是同一处）").arg(p.strName));
        }
        // 20261027 ZJH A2 评审次要 12：标定点不许找顶点——标定走位时件在图里挪几毫米，位置工位里的两个框不跟着走（没有上游基准），必丢角
        // 20261105 ZJH P6-1：找圆 / 找矩形 / Blob 同理（搜索区固定在图上）——标定点只许三种匹配
        if (p.eRole == AsmRole::Calib && !asmLocatorCalibOk(p.strLocator)) {
            // 20261031 ZJH 拒：点名位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是标定点：定位方式只能用形状 / 灰度 / 形变匹配（标定走位时件在图里挪动，找圆、找矩形、找顶点、Blob 的搜索区不跟着走）").arg(p.strName));
        }
        // 20261014 ZJH 随动 / 眼在手上：D 轴要直接驱动（20261014 ZJH Q10b 评审 B-M4：点名相机、说去哪里改）
        if (p.eMount != AsmMount::Fixed && platform.eDDrive != align::DDriveType::Direct) {
            // 20261031 ZJH 拒：点名位置、相机与安装方式，并说去哪里改
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」（相机「%2」）是%3安装：要 D 轴直接驱动（直线驱动的 D 读数是行程，换不成相机的转角）——"
                                                                         "把这台相机的安装改回固定，或在方案的 platform 段把 D 轴改成直接驱动")
                                  .arg(p.strName, p.strCamera, mountText(p.eMount)));
        }
        // 20261014 ZJH Q10b 评审 A-I3：UVW / θXY / 机械手平台上没有「只平移不转」的部件——装在运动部件上的相机都跟着转，随动（只随 XY）在几何上不成立；
        // 选错时标定不报错、换算静默差 |B|·Δθ。直角坐标机械手（相机在 Z 滑台、Rz 在它下面）要放行时再改
        if (p.eMount == AsmMount::Follow && stage.eKind != align::StageKind::Xyd) {
            // 20261031 ZJH 拒：点名位置与运控平台种类
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是随动安装（只随 XY 平移、不随转角）：运控平台是%2，装在运动部件上的相机都会跟着转——请选眼在手上")
                                  .arg(p.strName, asmStageKindName(stage)));
        }
        // 20261014 ZJH Q10b 评审 B-I5：随动（只随 XY）的相机标 D± 要一个随平台走的对象位置——没有就永远标不了（标定点对随动相机是世界里固定的 Mark，帮不上）
        if (p.eMount == AsmMount::Follow
            && std::none_of(vecPositions.cbegin(), vecPositions.cend(), [&p](const AsmPosition& q) { return q.strCamera == p.strCamera && q.eRole == AsmRole::Object; })) {
            // 20261031 ZJH 拒：点名相机并说怎么改
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "相机「%1」是随动安装（只随 XY 平移）：标 D± 要一个随平台走的对象位置——给这台相机一个对象位置，或改成眼在手上 / 固定"
                                                                         "（只拾取的工位没有对象位置：随动相机请选眼在手上）")
                                  .arg(p.strCamera));
        }
    }
    // 20261012 ZJH Q9b-T2 ④b 标定点：一台相机至多一个；只有标定点、没有目标 / 对象位置的相机拒（标了也没人用）
    {
        QStringList lstCams;   // 20261012 ZJH 相机（位置表顺序、去重）
        for (const AsmPosition& p : vecPositions) {  // 20261031 ZJH 逐行收集相机
            if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 没收过才收
        }
        for (const QString& strCam : lstCams) {      // 20261031 ZJH 逐台相机核
            int nCalib = 0;        // 20261012 ZJH 这台相机的标定点数
            bool bProd = false;    // 20261012 ZJH 这台相机有目标 / 对象位置
            for (const AsmPosition& p : vecPositions) {  // 20261031 ZJH 数这台相机的标定点，并看它有没有别的用途的位置
                if (p.strCamera != strCam) continue;     // 20261031 ZJH 别的相机：跳过
                if (p.eRole == AsmRole::Calib) ++nCalib;  // 20261031 ZJH 标定点：计数
                else bProd = true;                        // 20261031 ZJH 标定点以外的用途（目标、对象、料、目标+对象）都算生产位置
            }
            if (nCalib > 1) {  // 20261031 ZJH 标定点多于一个
                // 20261031 ZJH 拒：点名相机与个数
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "相机「%1」有 %2 个标定点（一台相机至多一个）").arg(strCam).arg(nCalib));
            }
            if (nCalib > 0 && !bProd) {  // 20261031 ZJH 只有标定点
                // 20261031 ZJH 拒：点名相机并说怎么办
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "相机「%1」只有标定点、没有目标 / 对象位置：标定了也没人用（删掉这个标定点，或给这台相机加目标 / 对象位置）").arg(strCam));
            }
        }
    }
    // 20261013 ZJH Q9c-T2 ④c 料与模板（裁定 Q9c-R1 / R2 / R13）：只拾取不拍目标 / 对象；引导对位 / 贴装要有目标与对象；
    // 有拾取段就要有料、没有就不许有料；料至多 2 个、Mark 序号从 1 起不重
    {
        QVector<const AsmPosition*> vecParts;          // 20261013 ZJH 料位置（位置表顺序）
        const AsmPosition* pCore = nullptr;            // 20261013 ZJH 第一个目标 / 对象位置
        for (const AsmPosition& p : vecPositions) {    // 20261031 ZJH 逐行分出料位置与第一个目标或对象
            if (p.eRole == AsmRole::Part) vecParts << &p;  // 20261031 ZJH 料：收集
            else if ((p.eRole == AsmRole::Target || asmObjectSide(p.eRole)) && !pCore) pCore = &p;   // 20261026 ZJH P2-g1 目标+对象也是对位的点
        }
        if (!hasCore() && pCore) {  // 20261031 ZJH 只拾取却有目标或对象位置
            // 20261031 ZJH 拒：点名那个位置并说怎么改
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "只拾取的工位不拍目标 / 对象：拍照位置「%1」改成料，或在向导第 1 步选引导对位 / 贴装").arg(pCore->strName));
        }
        if (hasCore() && !pCore) {  // 20261031 ZJH 要对位却没有目标或对象位置
            // 20261031 ZJH 拒：说明要有的位置与改法
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "引导对位 / 贴装要有目标与对象位置（至少一个点）；只做拾取请在向导第 1 步只按「拾取」"));
        }
        if (hasPick() && vecParts.isEmpty()) {  // 20261031 ZJH 有拾取段却没有料位置
            // 20261031 ZJH 拒：说明怎么设料位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拾取段要有料位置（料盘里待抓零件的 Mark）：在位置表里把一行的用途选成「料」"));
        }
        if (!hasPick() && !vecParts.isEmpty()) {  // 20261031 ZJH 有料位置却没有拾取段
            // 20261031 ZJH 拒：点名第一个料位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拍照位置「%1」是料，但这个工位没有拾取段：在向导第 1 步按下「拾取」，或把它改成别的用途").arg(vecParts.first()->strName));
        }
        if (vecParts.size() > kAsmMaxPartMarks) {  // 20261031 ZJH 料位置多于 2 个
            // 20261031 ZJH 拒：报出个数
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "料位置有 %1 个：料至多 2 个 Mark（一个带角度，或两个连线定朝向）").arg(vecParts.size()));
        }
        if (vecParts.size() == 2 && vecParts.at(0)->nPoint == vecParts.at(1)->nPoint) {  // 20261031 ZJH 两个料位置序号相同
            // 20261031 ZJH 拒：点名两个位置与重复的序号
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "料位置「%1」与「%2」的 Mark 序号都是 %3（两个料 Mark 要分别是 1 与 2）")
                                  .arg(vecParts.at(0)->strName, vecParts.at(1)->strName).arg(vecParts.at(0)->nPoint));
        }
        // 20261013 ZJH Q9c-T3 拾取的转角换不成直线驱动的 D 行程：拾取段只收 D 轴直接驱动（机械手、XYθ 直驱、UVW / θXY 本来就直驱）
        if (hasPick() && platform.eDDrive != align::DDriveType::Direct) {
            // 20261031 ZJH 拒：说明拾取段只收直接驱动
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "拾取段要 D 轴直接驱动：直线驱动的 D 读数是行程，拾取求出的转角换不过去"));
        }
        if (vecParts.size() == 1 && vecParts.at(0)->nPoint != 1) {  // 20261031 ZJH 只有一个料位置时序号必须是 1
            // 20261031 ZJH 拒：点名位置与写的序号
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "料只有一个位置「%1」时 Mark 序号要是 1（现在 %2）").arg(vecParts.at(0)->strName).arg(vecParts.at(0)->nPoint));
        }
    }
    // 20261010 ZJH ⑤ 点号配对：每个用到的点恰好一个目标位置、一个对象位置（按点号升序报，报出来的点号可复现）
    for (int nPoint : points()) {
        int nTargets = 0;   // 20261010 ZJH 这一点的目标位置数
        int nObjects = 0;   // 20261010 ZJH 这一点的对象位置数
        int nRefs = 0;                        // 20261026 ZJH P2-g1 这一点的目标+对象位置数
        const AsmPosition* pRef = nullptr;    // 20261026 ZJH 第一个（点名用）
        for (const AsmPosition& p : vecPositions) {  // 20261031 ZJH 逐行数这一点的各种位置
            if (p.nPoint != nPoint) continue;   // 20261010 ZJH 别的点
            if (p.eRole == AsmRole::TargetRef) {   // 20261026 ZJH 目标+对象：自己成一个点
                if (!pRef) pRef = &p;              // 20261031 ZJH 记下第一个（点名用）
                ++nRefs;                        // 20261031 ZJH 这一点的目标+对象位置多一个
                continue;
            }
            if (p.eRole != AsmRole::Target && p.eRole != AsmRole::Object) continue;   // 20261013 ZJH Q9c-T2 料的点号是 Mark 序号、不配对（标定点点号 0 本来就到不了）
            if (p.eRole == AsmRole::Target) ++nTargets;   // 20261010 ZJH 目标
            else ++nObjects;                              // 20261010 ZJH 对象（20261012 ZJH Q9b-T2 标定点点号恒 0，points() 不含 0，到不了这里）
        }
        // 20261026 ZJH P2-g1（裁定 P2g-1）：目标+对象自己成一个点——这个点不能再有别的目标 / 对象 / 目标+对象位置
        if (nRefs > 0) {
            if (nRefs > 1 || nTargets > 0 || nObjects > 0) {  // 20261031 ZJH 这个点还有别的位置
                // 20261031 ZJH 拒：点名点号与目标加对象位置
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "点 %1 是目标+对象位置「%2」自己成的点：这个点不能再有别的目标 / 对象 / 目标+对象位置（换一个点号）")
                                      .arg(nPoint).arg(pRef->strName));
            }
            continue;
        }
        // 20261010 ZJH 多了：点名用途与个数
        if (nTargets > 1 || nObjects > 1) {
            const AsmRole eMany = nTargets > 1 ? AsmRole::Target : AsmRole::Object;   // 20261010 ZJH 多出来的是哪种
            // 20261031 ZJH 拒：报出点号、个数与多出的用途
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "点 %1 有 %2 个%3位置（每个点要恰好一个目标位置、一个对象位置）")
                                  .arg(nPoint).arg(qMax(nTargets, nObjects)).arg(roleText(eMany)));
        }
        // 20261010 ZJH 缺了：点名缺的是目标还是对象
        if (nTargets == 0 || nObjects == 0) {
            const AsmRole eMissing = nTargets == 0 ? AsmRole::Target : AsmRole::Object;   // 20261010 ZJH 缺的那种
            // 20261031 ZJH 拒：报出点号与缺的用途
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "点 %1 缺%2位置（每个点要恰好一个目标位置、一个对象位置）")
                                  .arg(nPoint).arg(roleText(eMissing)));
        }
    }
    // 20261010 ZJH ⑥ 平台轴向只能 ±1
    auto unitSign = [](int n) { return n == 1 || n == -1; };   // 20261010 ZJH ±1 判定
    if (!unitSign(platform.sign.nX) || !unitSign(platform.sign.nY) || !unitSign(platform.sign.nD)) {  // 20261031 ZJH 有一个轴向不是 ±1
        // 20261031 ZJH 拒：报出三个轴向
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "平台轴向只能是 1 或 −1（现在 X=%1、Y=%2、D=%3）")
                              .arg(platform.sign.nX).arg(platform.sign.nY).arg(platform.sign.nD));
    }
    // 20261011 ZJH Q4 ⑥b 物理平台（UVW / θXY）：逻辑轴向全 +1、直接驱动（物理方向在 stage 里，两层符号叠错是最难查的错，裁定 Q4-R2）；
    // 物理参数按数学库校验并点名到轴
    if (stage.eKind != align::StageKind::Xyd) {
        // 20261011 ZJH 构型名（UVW / θXY 不译）；20261012 ZJH Q9a 机械手要译
        const QString strKind = stage.eKind == align::StageKind::Uvw    ? QStringLiteral("UVW")
                                : stage.eKind == align::StageKind::Robot ? QCoreApplication::translate("AssemblyDef", "机械手")
                                                                         : QStringLiteral("θXY");
        if (platform.sign.nX != 1 || platform.sign.nY != 1 || platform.sign.nD != 1) {  // 20261031 ZJH 物理平台的逻辑轴向不全是 +1
            // 20261031 ZJH 拒：报出平台种类与三个轴向
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "运控平台（%1）的逻辑轴向必须全是 +1（物理方向在每根实轴的方向里；现在 X=%2、Y=%3、D=%4）")
                                  .arg(strKind).arg(platform.sign.nX).arg(platform.sign.nY).arg(platform.sign.nD));
        }
        if (platform.eDDrive != align::DDriveType::Direct) {             // 20261031 ZJH 物理平台用了直线驱动
            // 20261031 ZJH 拒：点名平台种类
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "直线驱动只对 XYθ 平台有意义，运控平台（%1）要用直接驱动").arg(strKind));
        }
        int nBad = -1;                                                   // 20261011 ZJH 问题轴
        align::StageParamIssue eIssue = align::StageParamIssue::None;   // 20261011 ZJH 问题种类
        // 20261031 ZJH 物理参数不合法：拒，原因点名到轴
        if (align::validateStageParam(stage, &nBad, &eIssue) != align::AlignStatus::Ok) return fail(pErr, stageIssueText(stage, nBad, eIssue));
        // 20261012 ZJH Q4 评审 A-10：要有运动输出（仿真或 PLC）——没有运动输出时拍照轴位按 0 算，非线性平台的实轴目标 IK(A) 只在虚拟零位拍照时才对，
        // PLC 若照 XYθ 的习惯拿回复当增量用就成了「对偏差直接逆解」
        if (motion.eKind == AsmMotionKind::None) {
            // 20261014 ZJH Q11a 物理平台要有运动输出（周期交换也算）
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "运控平台（%1）要有运动输出（仿真、PLC、机械手、周期交换或运动插件）：没有运动输出时拍照轴位按 0 算，实轴目标只在虚拟零位拍照时才对").arg(strKind));
        }
    }
    // 20261010 ZJH ⑦ 超限：有限、下限不大于上限
    const double arrLim[6] = {limits.dMaxX, limits.dMaxY, limits.dMaxD, limits.dMinX, limits.dMinY, limits.dMinD};   // 20261010 ZJH 六个值
    for (double dV : arrLim) {  // 20261031 ZJH 逐个核有限数
        // 20261031 ZJH NaN 或无穷：拒
        if (!std::isfinite(dV)) return fail(pErr, QCoreApplication::translate("AssemblyDef", "超限值必须是有限数"));
    }
    // 20261010 ZJH 三个轴逐个比（轴名给界面，X / Y / D 不译）
    const struct { const char* szAxis; double dMin; double dMax; } arrAxis[3] = {
        // 20261031 ZJH X、Y、D 三轴各自的下限与上限
        {"X", limits.dMinX, limits.dMaxX}, {"Y", limits.dMinY, limits.dMaxY}, {"D", limits.dMinD, limits.dMaxD}};
    for (const auto& a : arrAxis) {  // 20261031 ZJH 逐轴比
        if (a.dMin > a.dMax) {       // 20261031 ZJH 下限大于上限
            // 20261031 ZJH 拒：报出轴名与上下限
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "超限的 %1 下限 %2 大于上限 %3").arg(QLatin1String(a.szAxis)).arg(a.dMin).arg(a.dMax));
        }
    }
    // 20261010 ZJH ⑧ 运动输出
    if (motion.eKind == AsmMotionKind::Plc && motion.strChannel.trimmed().isEmpty()) {
        // 20261031 ZJH 拒：走 PLC 却没填通道名
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走 PLC 时要填通道名"));
    }
    // 20261012 ZJH Q9a 机械手文本协议：要文本通道名、协议合法、平台是机械手（别的平台没有「控制器 X / Y / Rz」可发）
    if (motion.eKind == AsmMotionKind::Robot) {
        // 20261031 ZJH 没填文本通道名：拒
        if (motion.strChannel.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走机械手时要填文本通道名"));
        if (stage.eKind != align::StageKind::Robot) {  // 20261031 ZJH 运控平台不是机械手
            // 20261031 ZJH 拒：报出现在的平台种类
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走机械手（文本协议）时运控平台要是机械手（现在是 %1）").arg(asmStageKindName(stage)));
        }
        QString strRobotErr;   // 20261012 ZJH 协议哪里不对
        // 20261031 ZJH 协议不合法：拒，原因原样交回
        if (!motion.robot.validate(&strRobotErr)) return fail(pErr, strRobotErr);
    }
    // 20261014 ZJH Q11a 周期交换：要字读写通道名、两块映射合法（基址放得下、不重叠）
    if (motion.eKind == AsmMotionKind::Cyclic) {
        // 20261014 ZJH 周期交换要字读写通道名
        if (motion.strChannel.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走周期交换时要填通道名"));
        QString strCyclicErr;   // 20261014 ZJH 映射哪里不对
        // 20261014 ZJH 映射：基址放得下、两块不重叠
        if (!motion.cyclic.validate(align::stageAxisCount(stage), &strCyclicErr)) return fail(pErr, strCyclicErr);
    }
    // 20261014 ZJH Q11b 运动插件：要运动设备名；轴映射要么空（0..n−1）、要么长度 = 平台实轴根数、轴号 ≥ 0 且不重复（设备的轴数由组合根核）
    if (motion.eKind == AsmMotionKind::Plugin) {
        // 20261031 ZJH 没选运动设备：拒
        if (motion.strDevice.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走运动插件时要选运动设备"));
        const int nAxes = align::stageAxisCount(stage);   // 20261014 ZJH 平台实轴根数
        if (!motion.vecAxisMap.isEmpty() && motion.vecAxisMap.size() != nAxes) {   // 20261014 ZJH 项数不对
            // 20261031 ZJH 拒：报出项数、平台种类与实轴根数
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动插件的轴映射有 %1 项，%2 平台有 %3 根实轴（motion.axisMap 要一根实轴一项）")
                                  .arg(QString::number(motion.vecAxisMap.size()), asmStageKindName(stage), QString::number(nAxes)));
        }
        QSet<int> setSeen;   // 20261014 ZJH 已出现的轴号
        for (int k = 0; k < motion.vecAxisMap.size(); ++k) {   // 20261014 ZJH 逐项
            const int n = motion.vecAxisMap.at(k);   // 20261014 ZJH 第 k 根实轴用的设备轴
            if (n < 0) {   // 20261014 ZJH 轴号从 0 起
                // 20261031 ZJH 拒：报出第几项与写的轴号
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动插件的轴映射第 %1 项是 %2：设备轴号从 0 起").arg(QString::number(k + 1), QString::number(n)));
            }
            if (setSeen.contains(n)) {   // 20261014 ZJH 一根设备轴不能给两根实轴
                // 20261031 ZJH 拒：点名重复的设备轴号
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动插件的轴映射里设备轴 %1 用了两次").arg(n));
            }
            setSeen.insert(n);           // 20261031 ZJH 记下已用的设备轴
        }
    }
    // 20261031 ZJH 运动输出基址为负：拒
    if (motion.nBase < 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出的基址 %1 不合法").arg(motion.nBase));
    // 20261011 ZJH Q2a-T6（Q1 M11）：通用映射占 48 个字，最后一个字（基址 + 47）不能超过 65535——超了写寄存器时地址回绕或被 PLC 拒，现场只看到「写失败」。
    // 20261011 ZJH Q4-T3：四轴 UVW 多占扩展字（共 54 个字），上界按 54 算
    const int nSpan = align::stageAxisCount(stage) == 4 ? plcmap::kSpan4 : plcmap::kSpan;   // 20261011 ZJH 映射占的字数
    const int nMaxBase = 65535 - (nSpan - 1);                                                // 20261011 ZJH 基址上界
    if (motion.nBase > nMaxBase) {  // 20261031 ZJH 基址超上界：映射尾部会越过 65535
        // 20261031 ZJH 拒：报出基址、映射字数与基址上界
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出的基址 %1 太大：映射占 %2 个字，最后一个字超过 65535（基址最大 %3）")
                              .arg(motion.nBase).arg(nSpan).arg(nMaxBase));
    }
    // 20261031 ZJH 等到位超时不是正数：拒
    if (motion.nTimeoutMs <= 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "等到位超时 %1 ms 不合法").arg(motion.nTimeoutMs));
    // 20261014 ZJH Q11a-T2 轮询周期 1–1000 ms：0 会让等到位空转占满一个核，太长到位了也要等很久才知道
    if (motion.nPollMs < 1 || motion.nPollMs > 1000) {
        // 20261014 ZJH 1–1000 之外：点名
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出的轮询周期 %1 ms 不合法（1–1000）").arg(motion.nPollMs));
    }
    // 20261012 ZJH Q9a 评审 A-M8：走机械手时等到位的总时限要比等应答长（应答之后还要走）；短了 MOVE 发出去却几乎必报超时
    if (motion.eKind == AsmMotionKind::Robot && motion.nTimeoutMs < motion.robot.nAckTimeoutMs + kAsmRobotMinMoveMs) {
        // 20261031 ZJH 拒：报出超时、应答时限与至少要多出的毫秒数
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动输出走机械手时等到位超时 %1 ms 太短：要比等应答的时限 %2 ms 至少多 %3 ms（应答之后机械手还要走）")
                              .arg(motion.nTimeoutMs).arg(motion.robot.nAckTimeoutMs).arg(kAsmRobotMinMoveMs));
    }
    // 20261010 ZJH 走到率 (0, 1.5]：0 永远到不了、太大会来回震荡
    if (!(motion.sim.dGain > 0.0 && motion.sim.dGain <= 1.5)) {
        // 20261031 ZJH 拒：报出写的走到率
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "仿真平台走到率 %1 不合法（0–1.5）").arg(motion.sim.dGain));
    }
    // 20261031 ZJH 仿真运动耗时为负：拒
    if (motion.sim.nDelayMs < 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "仿真平台运动耗时 %1 ms 不合法").arg(motion.sim.nDelayMs));
    // 20261010 ZJH ⑨ PLC 命令字触发
    if (plc.bEnabled && plc.strChannel.trimmed().isEmpty()) {
        // 20261031 ZJH 拒：开着却没有通道就收不到命令字
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字触发开着却没填通道名"));
    }
    // 20261031 ZJH 命令字基址为负：拒
    if (plc.nBase < 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字触发的基址 %1 不合法").arg(plc.nBase));
    if (plc.nBase > nMaxBase) {   // 20261011 ZJH Q2a-T6（Q1 M11）：同上；Q4-T3 四轴时「计算 / 全流程」回复还写第 4 根（B+50..51）
        // 20261031 ZJH 拒：报出基址、映射字数与基址上界
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字触发的基址 %1 太大：映射占 %2 个字，最后一个字超过 65535（基址最大 %3）")
                              .arg(plc.nBase).arg(nSpan).arg(nMaxBase));
    }
    if (plc.nPollMs < 1 || plc.nPollMs > 1000) {  // 20261031 ZJH 轮询周期出了 1–1000 ms
        // 20261031 ZJH 拒：报出写的值
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字触发的轮询周期 %1 ms 不合法（1–1000）").arg(plc.nPollMs));
    }
    if (plc.nIntExp < 1 || plc.nIntExp > 4) {   // 20261106 ZJH 现场简化 P4：整数倍率指数只收 1–4
        // 20261106 ZJH 拒：报出写的值、说清口径
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 整数倍率 ×10^%1 不合法：只能填 1–4（3 = 寄存器里的 1 是 0.001 mm）").arg(plc.nIntExp));
    }
    // 20261014 ZJH ⑨a Q11a 评审 B-m4：周期交换的两块不压同一条通道上 PLC 命令字的映射区（本工位；跨工位由组合根核）
    if (!checkWordClaims({qMakePair(QString(), this)}, pErr)) return false;
    // 20261012 ZJH ⑨b Q9a-T4 机器人请求：要文本通道、不与机械手运动输出同一条（裁定 Q9a-R5）、关键字与回复模板合法
    if (robotReq.bEnabled) {
        // 20261031 ZJH 没选文本通道：拒
        if (robotReq.strChannel.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "机器人请求开着却没选文本通道"));
        // 20261012 ZJH Q9a 评审 B-M2：外部触发来源一个工位一个（向导里本就单选）——两个都开时向导只显示 PLC，动一下 PLC 通道就把机器人请求静默关掉
        if (plc.bEnabled) {
            // 20261031 ZJH 拒：两个外部触发同时开
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字触发与机器人请求不能同时开：一个装配工位只认一个外部触发来源（界面上的按钮不算）"));
        }
        // 20261012 ZJH Q9a 评审 B-M7：说清真实的机理与改法
        if (motion.eKind == AsmMotionKind::Robot && robotReq.strChannel.trimmed() == motion.strChannel.trimmed()) {
            // 20261031 ZJH 拒：点名同用的那条通道，并说明后果与改法
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "机器人请求与机械手运动输出不能用同一条文本通道「%1」"
                                                         "（到位行会被请求监听取走、机械手的请求会在下发前被丢掉或被当成运动的应答）："
                                                         "在方案通信段再配一条文本通道，机器人程序开两个 socket")
                                  .arg(robotReq.strChannel));
        }
        QString strReqErr;   // 20261012 ZJH 关键字或模板哪里不对
        // 20261031 ZJH 关键字或回复模板不合法：拒，原因原样交回
        if (!robotReq.validate(&strReqErr)) return fail(pErr, strReqErr);
    }
    // 20261018 ZJH ⑨c Q13e-T4 数字 I/O 触发（设计 R8–R10）：三种外部触发只能开一种；设备、周期；动作码 1–8、输入线不重；
    // 握手输出不小于 -1、忙与完成至少一根、不重。设备在不在方案 io.devices、线号超没超路数由装配时核
    if (io.bEnabled) {
        if (plc.bEnabled || robotReq.bEnabled) {   // 20261018 ZJH 另两种外部触发也开着
            // 20261018 ZJH 拒：一个装配工位只认一种外部触发（设计 R10）
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "PLC 命令字、机器人请求、数字 I/O 三种外部触发只能开一种：一个装配工位只认一个外部触发来源（界面上的按钮不算）"));
        }
        // 20261018 ZJH 没选设备：拒
        if (io.strDevice.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发开着却没选 IO 设备"));
        if (io.nPollMs < 1 || io.nPollMs > 1000) {   // 20261018 ZJH 轮询周期出了 [1, 1000] ms
            // 20261018 ZJH 拒：报出写的值
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的轮询周期 %1 ms 不合法（1–1000）").arg(io.nPollMs));
        }
        // 20261018 ZJH 一根动作线都没有：开着也触发不了，拒
        if (io.vecActions.isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发开着却一个动作都没接"));
        QSet<int> setInLines;   // 20261018 ZJH 已用的输入线
        for (int i = 0; i < io.vecActions.size(); ++i) {   // 20261018 ZJH 逐条核动作线
            const AsmIoAction& a = io.vecActions.at(i);   // 20261018 ZJH 第 i 条
            if (!actionFromInt(a.nAction, nullptr)) {   // 20261018 ZJH 0 = 无、9 = 记抓取位（不是主干动作）、越界
                // 20261018 ZJH 拒：报出第几条、写的动作码与可用范围
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的第 %1 个动作码 %2 不认（1–%3）").arg(i + 1).arg(a.nAction).arg(kAsmMaxAction));
            }
            // 20261018 ZJH 输入线为负：拒
            if (a.nLine < 0) return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的第 %1 个动作的输入线 %2 不合法").arg(i + 1).arg(a.nLine));
            if (setInLines.contains(a.nLine)) {   // 20261018 ZJH 这根输入线前面已经用过
                // 20261018 ZJH 拒：一根输入线只能要一个动作
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的输入线 %1 接了两个动作").arg(a.nLine));
            }
            setInLines.insert(a.nLine);   // 20261018 ZJH 记下占用
        }
        const QVector<QPair<QString, int>> vecOuts = {   // 20261018 ZJH 握手输出（名字只用于报错）
            // 20261031 ZJH 握手输出：忙、完成、OK、NG、出错 五根线
            {QCoreApplication::translate("AssemblyDef", "忙"), io.nBusy}, {QCoreApplication::translate("AssemblyDef", "完成"), io.nDone},
            {QStringLiteral("OK"), io.nOk}, {QStringLiteral("NG"), io.nNg}, {QCoreApplication::translate("AssemblyDef", "出错"), io.nError}};
        QHash<int, QString> hashOut;   // 20261018 ZJH 已用的输出线 → 信号
        for (const auto& pr : vecOuts) {   // 20261018 ZJH 逐根核握手输出
            if (pr.second < -1) {   // 20261018 ZJH 小于 -1：不合法
                // 20261018 ZJH 拒：点名信号与写的值
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的「%1」输出线 %2 不合法（-1 = 不接）").arg(pr.first).arg(pr.second));
            }
            if (pr.second < 0) continue;   // 20261018 ZJH 不接
            if (hashOut.contains(pr.second)) {   // 20261018 ZJH 这根已分给前面的信号
                // 20261018 ZJH 拒：点名线号与两个信号
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的输出线 %1 同时分给了「%2」和「%3」").arg(pr.second).arg(hashOut.value(pr.second), pr.first));
            }
            hashOut.insert(pr.second, pr.first);   // 20261018 ZJH 记下占用
        }
        // 20261018 ZJH Q13e 评审 A-M4：同一台设备上，相机同步线不能也是数字 I/O 的握手线（两个写者互相覆盖；跨工位的由装配期的占用核对管）
        if (sync.bIo && sync.strDevice == io.strDevice && hashOut.contains(sync.nLine)) {
            // 20261018 ZJH 拒：点名线号、设备
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的输出线 %1 也是相机同步线（同一台设备「%2」）：一根输出线只能有一个写者")
                                  .arg(QString::number(sync.nLine), io.strDevice));
        }
        if (io.nBusy < 0 && io.nDone < 0) {   // 20261018 ZJH 忙与完成都没接
            // 20261018 ZJH 拒：PLC 没法知道这一单做完了
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "数字 I/O 触发的「忙」与「完成」至少要接一根：PLC 靠它们知道这一单做完了"));
        }
    }
    // 20261011 ZJH ⑩ Q2a-T9 卡槽：名字非空且唯一、不与挂载处的固定节点重名、阶段 1 / 4、位置在表里、选了工具
    QSet<QString> setSlots;   // 20261011 ZJH 已见过的卡槽名
    // 20261031 ZJH 逐个核卡槽
    for (int i = 0; i < vecSlots.size(); ++i) {
        const AsmSlot& s = vecSlots.at(i);   // 20261011 ZJH 第 i 个卡槽
        // 20261031 ZJH 名字为空：拒，报第几个
        if (s.strName.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "第 %1 个卡槽没有名字").arg(i + 1));
        // 20261031 ZJH 名字重复：拒
        if (setSlots.contains(s.strName)) return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽名「%1」重复").arg(s.strName));
        setSlots.insert(s.strName);   // 20261011 ZJH 记下
        // 20261011 ZJH 阶段 2 / 3 是主干的核心装配引导与机构动作，卡槽只挂在来料预检（1）与贴后质检（4）
        if (s.nStage != 1 && s.nStage != 4) {
            // 20261031 ZJH 拒：报出卡槽名与写的阶段
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」的阶段 %2 不对：只能挂在阶段 1（来料预检）或阶段 4（贴后质检）")
                                  .arg(s.strName).arg(s.nStage));
        }
        const AsmPosition* pPos = positionNamed(s.strPosition);   // 20261011 ZJH 挂在哪个位置
        if (!pPos) {  // 20261031 ZJH 挂载的位置不在位置表里
            // 20261031 ZJH 拒：点名卡槽与位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」挂的拍照位置「%2」不在位置表里").arg(s.strName, s.strPosition));
        }
        // 20261011 ZJH Q2a 评审 I5：贴后质检（阶段 4）只在复检时跑，复检只拍对象位置——挂在目标位置上永远不跑，直接拒并说清
        // 20261011 ZJH Q2e 评审 I1：贴后质检卡槽只在复检时跑——没生成复检段它就永远不跑、也不报错（以为在做质检，其实没做）。
        // 向导关复检、阶段板往阶段 4 挂卡槽都过这里：当场拒、点名卡槽、说怎么办
        if (s.nStage == 4 && !hasRecheck()) {   // 20261013 ZJH Q9c-T2 按模板问（只拾取没有复检段）
            // 20261031 ZJH 拒：点名卡槽并说怎么办
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」挂在贴后质检（阶段 4）：这个工位没生成复检段，它永远跑不了——在向导第 1 步勾回「复检」，或先摘掉它")
                                  .arg(s.strName));
        }
        // 20261012 ZJH Q9b-T2 标定点只在标定走位时拍（阶段门关着），挂在它上面的卡槽永远跑不了
        if (pPos->eRole == AsmRole::Calib) {
            // 20261031 ZJH 拒：点名卡槽与标定点
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」挂在标定点「%2」上：标定点只在标定走位时拍，卡槽永远跑不了（挂到目标 / 对象位置上）")
                                  .arg(s.strName, s.strPosition));
        }
        // 20261013 ZJH Q9c-T2 料只在拾取时拍（拍照阶段 Pick 只开来料预检门），贴后质检跑不到
        if (s.nStage == 4 && pPos->eRole == AsmRole::Part) {
            // 20261031 ZJH 拒：点名卡槽与料位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」挂在料位置「%2」的贴后质检上：料只在拾取时拍，贴后质检跑不到（挂到阶段 1 来料预检）")
                                  .arg(s.strName, s.strPosition));
        }
        if (s.nStage == 4 && pPos->eRole == AsmRole::Target) {  // 20261031 ZJH 贴后质检挂在目标位置上：复检不拍目标
            // 20261031 ZJH 拒：点名卡槽与目标位置
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」挂在目标位置「%2」上：贴后质检只在复检时跑，复检只拍对象位置（挂到对象位置上）")
                                  .arg(s.strName, s.strPosition));
        }
        // 20261031 ZJH 没选工具：拒
        if (s.strToolType.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽「%1」没有选工具").arg(s.strName));
        // 20261011 ZJH 卡槽名就是挂载处的节点名：与图像源、定位节点、拍照阶段、两个阶段门重名会顶掉它们
        const QStringList lstFixed = {slotnode::kImage, pPos->strMarkNode, slotnode::kShotPhase, slotnode::kGateIncoming, slotnode::kGateRecheck,
                                         kMarkPickNode};   // 20261109 ZJH 评审次要 12：Mark 工具链的取数节点也是固定名
        if (lstFixed.contains(s.strName)) {  // 20261031 ZJH 与固定节点重名
            // 20261031 ZJH 拒：点名卡槽并列出不能用的名字
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "卡槽名「%1」与位置工位里的固定节点重名（%2 不能用作卡槽名）")
                                  .arg(s.strName, lstFixed.join(QCoreApplication::translate("AssemblyDef", "、"))));
        }
    }
    return true;   // 20261010 ZJH 全部规则通过
}

bool AssemblyDef::hasCore() const { return strTemplate != kAsmTemplatePick; }   // 20261013 ZJH Q9c-T2 只拾取没有核心段
bool AssemblyDef::hasLoop() const { return strTemplate == kAsmTemplateGuide && sections.bLoop; }   // 20261013 ZJH Q9c-T2 贴装开环、只拾取没有
bool AssemblyDef::hasRecheck() const { return hasCore() && sections.bRecheck; }                    // 20261013 ZJH Q9c-T2 复检跟着核心段
bool AssemblyDef::hasPick() const { return strTemplate == kAsmTemplatePick || sections.bPick; }     // 20261013 ZJH Q9c-T2 只拾取恒有

// 20261014 ZJH 这个拍照阶段在现在的模板 / 工段下有没有（见头文件）
bool AssemblyDef::hasShot(AsmShot eShot) const {
    switch (eShot) {   // 20261014 ZJH 按阶段问对应的工段
    case AsmShot::Target:                    // 20261014 ZJH 拍目标 / 拍对象：核心段
    case AsmShot::Object: return hasCore();   // 20261014 ZJH 只拾取没有核心段
    case AsmShot::Recheck: return hasRecheck();   // 20261014 ZJH 复检段
    case AsmShot::Pick: return hasPick();         // 20261014 ZJH 拾取段
    case AsmShot::Calib: return true;             // 20261014 ZJH 标定走位恒有
    }
    return false;                                 // 20261014 ZJH 越界整数：没有
}

// 20261014 ZJH 现有拍照阶段用的序列（见头文件）：关掉的工段 / 换模板留下的不算
QMap<int, QString> AssemblyDef::liveAcqSequences() const {
    QMap<int, QString> map;                       // 20261014 ZJH 现有阶段里设了的
    for (auto it = mapAcqSequences.cbegin(); it != mapAcqSequences.cend(); ++it) {   // 20261014 ZJH 逐个设了的阶段
        if (!it.value().isEmpty() && hasShot(static_cast<AsmShot>(it.key()))) map.insert(it.key(), it.value());   // 20261014 ZJH 阶段还在
    }
    return map;                                   // 20261014 ZJH 交回
}

// 20261031 ZJH 所有配对点的点号（升序、去重），标定点与料不算
QVector<int> AssemblyDef::points() const {
    QVector<int> vec;   // 20261010 ZJH 点号
    for (const AsmPosition& p : vecPositions) {    // 20261031 ZJH 逐行看位置表
        if (p.eRole == AsmRole::Calib) continue;   // 20261012 ZJH Q9b-T2 标定点不配对（点号 0）
        if (p.eRole == AsmRole::Part) continue;    // 20261013 ZJH Q9c-T2 料的点号是 Mark 序号、不配对（裁定 Q9c-R13）
        vec.push_back(p.nPoint);                   // 20261010 ZJH 收集
    }
    std::sort(vec.begin(), vec.end());                                   // 20261010 ZJH 升序
    vec.erase(std::unique(vec.begin(), vec.end()), vec.end());           // 20261010 ZJH 去重
    return vec;   // 20261010 ZJH 返回
}

// 20261031 ZJH 按角色与点号找位置，找不到对象时退而找目标加对象
const AsmPosition* AssemblyDef::position(AsmRole eRole, int nPoint) const {
    // 20261010 ZJH 线性找第一行（最多 16 行）
    for (const AsmPosition& p : vecPositions) {
        if (p.eRole == eRole && p.nPoint == nPoint) return &p;   // 20261010 ZJH 找到
    }
    if (eRole == AsmRole::Object) {   // 20261026 ZJH P2-g1：这个点是目标+对象自己成的点——它就是对象
        for (const AsmPosition& p : vecPositions) {              // 20261031 ZJH 再找一遍目标加对象那种
            if (p.eRole == AsmRole::TargetRef && p.nPoint == nPoint) return &p;  // 20261031 ZJH 找到：当对象用
        }
    }
    return nullptr;   // 20261010 ZJH 没有
}

// 20261031 ZJH 当前品种名，品种号越界时给空串
QString AssemblyDef::productName() const {
    return lstProducts.value(nProduct);   // 20261010 ZJH 越界时 QStringList::value 给空串
}

// 20261031 ZJH 按名字找位置，没有返回空
const AsmPosition* AssemblyDef::positionNamed(const QString& strName) const {
    // 20261011 ZJH 线性找（最多 16 行）
    for (const AsmPosition& p : vecPositions) {
        if (p.strName == strName) return &p;   // 20261011 ZJH 找到
    }
    return nullptr;   // 20261011 ZJH 没有
}

// 20261031 ZJH 从工位定义里读出装配段，不是装配工位时报错
bool assemblyDefOf(const vision::StationDef& def, AssemblyDef* pOut, QString* pErr) {
    const QJsonValue v = def.extra.value(QLatin1String(vision::kAssemblyKey));   // 20261010 ZJH 工位 extra 里的装配段
    // 20261010 ZJH 没有段（或不是对象）：不是装配工位
    if (!v.isObject()) {
        // 20261031 ZJH 拒：点名工位
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "工位「%1」不是装配工位").arg(def.strName));
    }
    return AssemblyDef::fromJson(v.toObject(), pOut, pErr);   // 20261010 ZJH 读段
}

// 20261031 ZJH 把装配定义写回工位的 extra
void storeAssemblyDef(vision::StationDef* pDef, const AssemblyDef& def) {
    if (!pDef) return;   // 20261010 ZJH 防御：空指针什么都不做
    pDef->extra.insert(QLatin1String(vision::kAssemblyKey), def.toJson());   // 20261010 ZJH 写进 extra（工位因此成为装配工位）
}

// 20261031 ZJH 机台设置是否逐字段都等于缺省
bool AsmMachineDef::isDefault() const {
    return *this == AsmMachineDef();   // 20261012 ZJH 逐字段等于缺省
}

// 20261031 ZJH 核机台设置：有限数、摆放与基座范围、机械手半径、文件名
bool AsmMachineDef::validate(QString* pErr) const {
    constexpr double kFarMm = 100000.0;       // 20261012 ZJH 摆放与基座离原点的上限（mm）
    constexpr double kRobotMaxMm = 5000.0;    // 20261012 ZJH 机械手外半径上限（mm）
    constexpr double kDegMax = 360.0;         // 20261012 ZJH 转角上限（度）
    // 20261012 ZJH ① 有限数（逐项点名）
    const std::pair<const char*, double> arrNum[] = {{"machine.dxf.x", dDxfX},          {"machine.dxf.y", dDxfY},
                                                     {"machine.dxf.deg", dDxfDeg},      {"machine.robot.x", dRobotX},
                                                     {"machine.robot.y", dRobotY},      {"machine.robot.rMin", dRobotRMin},
                                                     {"machine.robot.rMax", dRobotRMax}};
    for (const auto& kv : arrNum) {  // 20261031 ZJH 逐项核有限数
        if (!std::isfinite(kv.second)) {  // 20261031 ZJH NaN 或无穷：拒
            // 20261031 ZJH 拒：点名哪一项
            return fail(pErr, QCoreApplication::translate("AssemblyDef", "机台设置「%1」不是有限数").arg(QString::fromLatin1(kv.first)));
        }
    }
    // 20261012 ZJH ② 工件外形的摆放
    if (std::fabs(dDxfX) > kFarMm || std::fabs(dDxfY) > kFarMm) {
        // 20261031 ZJH 拒：报出摆放坐标
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "工件外形的摆放 (%1, %2) 超出 ±100000 mm").arg(dDxfX).arg(dDxfY));
    }
    if (std::fabs(dDxfDeg) > kDegMax) {  // 20261031 ZJH 转角超出 ±360°
        // 20261031 ZJH 拒：报出写的转角
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "工件外形的转角 %1° 超出 ±360°").arg(dDxfDeg));
    }
    // 20261012 ZJH ③ 机械手范围（关着也核：数存在方案里，打开时就要能用）
    if (std::fabs(dRobotX) > kFarMm || std::fabs(dRobotY) > kFarMm) {
        // 20261031 ZJH 拒：报出基座坐标
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "机械手基座 (%1, %2) 超出 ±100000 mm").arg(dRobotX).arg(dRobotY));
    }
    if (!(dRobotRMin >= 0.0 && dRobotRMin < dRobotRMax && dRobotRMax <= kRobotMaxMm)) {  // 20261031 ZJH 内半径非负、小于外半径、外半径不超上限
        // 20261031 ZJH 拒：报出内外半径
        return fail(pErr, QCoreApplication::translate("AssemblyDef", "机械手范围要满足 0 ≤ 内半径 < 外半径 ≤ 5000 mm（现在内半径 %1、外半径 %2）")
                              .arg(dRobotRMin).arg(dRobotRMax));
    }
    // 20261012 ZJH ④ 文件名：只许裸文件名（文件拷在工位数据目录里，带路径就可能指到别处）
    if (!strDxfFile.isEmpty()) {
        // 20261031 ZJH 文件名带路径分隔、盘符或是当前与上级目录，都算坏
        const bool bBad = strDxfFile.contains(QLatin1Char('/')) || strDxfFile.contains(QLatin1Char('\\')) || strDxfFile.contains(QLatin1Char(':'))
                          || strDxfFile == QStringLiteral(".") || strDxfFile == QStringLiteral("..");   // 20261012 ZJH 路径分隔、盘符、上级目录
        // 20261031 ZJH 拒：点名文件名
        if (bBad) return fail(pErr, QCoreApplication::translate("AssemblyDef", "工件外形文件名「%1」只能是文件名（不能带路径）").arg(strDxfFile));
    }
    return true;   // 20261012 ZJH 合法
}

// 20261031 ZJH 改装配工位的机台设置：核过合法再写回，并置方案脏
bool setAssemblyMachine(vision::Solution* pSol, const QString& strStation, const AsmMachineDef& machine, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(strStation) : nullptr;   // 20261012 ZJH 工位
    if (!pSt) {         // 20261031 ZJH 工位不在方案里
        // 20261031 ZJH 拒因：点名工位
        if (pErr) *pErr = QCoreApplication::translate("AssemblyDef", "工位「%1」不在方案里").arg(strStation);
        return false;   // 20261012 ZJH 不在：方案不动
    }
    if (!vision::isAssemblyStation(*pSt)) {  // 20261031 ZJH 不是装配工位
        // 20261031 ZJH 拒因：点名工位
        if (pErr) *pErr = QCoreApplication::translate("AssemblyDef", "工位「%1」不是装配工位").arg(strStation);
        return false;   // 20261012 ZJH 普通工位：方案不动
    }
    if (!machine.validate(pErr)) return false;   // 20261012 ZJH 设置不合法：方案不动（不钳位，裁定 Q8-R7）
    AssemblyDef def;   // 20261012 ZJH 现行定义
    if (!assemblyDefOf(*pSt, &def, pErr)) return false;   // 20261012 ZJH 读不出：方案不动
    const bool bHadRaw = def.extra.contains(QStringLiteral("machine"));   // 20261012 ZJH Q8 评审 A-I3：读坏时留着的原值
    if (def.machine == machine && !bHadRaw) return true;  // 20261012 ZJH 本来就是：不置脏
    def.extra.remove(QStringLiteral("machine"));         // 20261012 ZJH 读坏留着的原值作废（用户给了新设置）
    def.strMachineErr.clear();  // 20261031 ZJH 读坏时的原因一并清掉
    def.machine = machine;                               // 20261012 ZJH 换上
    storeAssemblyDef(pSt, def);                          // 20261012 ZJH 写回工位 extra
    pSol->markDirty();                                   // 20261012 ZJH 置脏（关程序时提示保存）
    return true;   // 20261012 ZJH 成功
}

// 20261014 ZJH Q11b-T3 运动插件实际用的轴映射：方案给了就用它，没给按平台实轴根数取 0..n−1（组合根、独占核对、看板、点动借中枢共用这一个口径）
QVector<int> asmPluginAxisMap(const AssemblyDef& def) {
    if (!def.motion.vecAxisMap.isEmpty()) return def.motion.vecAxisMap;   // 20261014 ZJH Q11b 给了就用它
    QVector<int> vec;                                                    // 20261014 ZJH 缺省：0..n−1
    for (int k = 0; k < align::stageAxisCount(def.stage); ++k) vec << k;  // 20261014 ZJH 一根实轴一项
    return vec;  // 20261031 ZJH 交回轴映射
}

// 20261014 ZJH Q11b-T3（裁定 Q11b-R6）跨装配工位按「设备名（去首尾空白）+ 设备轴号」独占：同一根轴给了两个工位就点名设备、轴与两个工位；不同的轴照过
bool asmCheckMotionAxisClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr) {
    QHash<QString, QString> mapOwner;   // 20261014 ZJH Q11b「设备\n轴号」→ 已经占着它的工位
    for (const auto& p : vecDefs) {    // 20261014 ZJH 逐个装配工位
        const AssemblyDef& d = p.second;                               // 20261014 ZJH 这个工位
        if (d.motion.eKind != AsmMotionKind::Plugin) continue;          // 20261014 ZJH 只管走运动插件的
        const QString strDev = d.motion.strDevice.trimmed();           // 20261014 ZJH 运动设备（去首尾空白）
        if (strDev.isEmpty()) continue;                                // 20261014 ZJH 空名由定义校验管
        for (const int nAxis : asmPluginAxisMap(d)) {                  // 20261014 ZJH 它用的每根设备轴
            const QString strKey = strDev + QLatin1Char('\n') + QString::number(nAxis);   // 20261014 ZJH 设备 + 轴
            const auto it = mapOwner.constFind(strKey);                 // 20261014 ZJH 有人占了没有
            if (it != mapOwner.cend() && it.value() != p.first) {       // 20261014 ZJH 别的工位占着：点名
                // 20261031 ZJH 拒：点名设备、轴与两个工位
                return fail(pErr, QCoreApplication::translate("AssemblyDef", "运动设备「%1」的轴 %2 被「%3」与「%4」同时用：一根轴只给一个装配工位（不同的轴可以分给不同的工位）")
                                      .arg(strDev, QString::number(nAxis), it.value(), p.first));
            }
            mapOwner.insert(strKey, p.first);                           // 20261014 ZJH 登记
        }
    }
    return true;   // 20261014 ZJH 两两不同
}

// 20261014 ZJH Q11a 评审 A-M6 / B-m4 映射区占用核对（实现在 checkWordClaims）
namespace {
// 20261106 ZJH 现场简化 P5 一个工位的 PLC 通用映射区：通道、[起, 止)、用处（地址用 64 位：没校验过的定义里基址可能接近 INT_MAX）
struct PlcRange {
    QString strChannel;   // 20261106 ZJH 通道名（去首尾空白）
    qint64  nBegin = 0;   // 20261106 ZJH 起始地址
    qint64  nEnd = 0;     // 20261106 ZJH 结束地址（不含）
    QString strUse;       // 20261106 ZJH 「命令字触发」「运动输出」
};
// 20261106 ZJH bAll 真：不论开没开都算（挑基址用）；假：只算开着的命令字、走 PLC 的运动输出（核重叠用）。同通道同基址的两者算一块
QVector<PlcRange> plcRangesOf(const AssemblyDef& d, bool bAll) {
    QVector<PlcRange> vec;   // 20261106 ZJH 交回
    const qint64 nSpan = align::stageAxisCount(d.stage) == 4 ? plcmap::kSpan4 : plcmap::kSpan;   // 20261106 ZJH 映射占的字数
    const bool bCmd = bAll || d.plc.bEnabled;                         // 20261106 ZJH 命令字算不算
    const bool bMot = bAll || d.motion.eKind == AsmMotionKind::Plc;   // 20261106 ZJH 运动输出算不算
    if (bCmd) vec.append(PlcRange{d.plc.strChannel.trimmed(), d.plc.nBase, d.plc.nBase + nSpan, QCoreApplication::translate("AssemblyDef", "命令字触发")});
    const bool bShared = bCmd && d.motion.strChannel.trimmed() == d.plc.strChannel.trimmed() && d.motion.nBase == d.plc.nBase;   // 20261106 ZJH 两者共用一份
    if (bMot && !bShared) {
        vec.append(PlcRange{d.motion.strChannel.trimmed(), d.motion.nBase, d.motion.nBase + nSpan, QCoreApplication::translate("AssemblyDef", "运动输出")});
    }
    return vec;
}
}   // namespace

// 20261106 ZJH 现场简化 P5 PLC 通用映射跨工位重叠（见头文件）
QStringList asmPlcMapClashes(const AssemblyDef& self, const QVector<QPair<QString, AssemblyDef>>& vecOthers) {
    QStringList lst;   // 20261106 ZJH 交回
    const QVector<PlcRange> vecSelf = plcRangesOf(self, false);   // 20261106 ZJH 自己开着的映射
    for (const auto& o : vecOthers) {                             // 20261106 ZJH 逐个别的工位
        for (const PlcRange& b : plcRangesOf(o.second, false)) {
            for (const PlcRange& a : vecSelf) {
                if (a.strChannel.isEmpty() || a.strChannel != b.strChannel) continue;   // 20261106 ZJH 不同通道（空名由别的检查管）
                if (a.nEnd <= b.nBegin || b.nEnd <= a.nBegin) continue;                 // 20261106 ZJH 不重叠
                // 20261106 ZJH 叠了：点名自己的用处与地址、对方工位与用处、地址（一次多参数替换：通道名、工位名是用户填的）
                lst << QCoreApplication::translate("AssemblyDef", "%1（通道「%2」地址 %3–%4）与「%5」的%6（地址 %7–%8）重叠：两边会互相改写对方的字，把基址改开")
                           .arg(a.strUse, a.strChannel, QString::number(a.nBegin), QString::number(a.nEnd - 1), o.first, b.strUse, QString::number(b.nBegin),
                                QString::number(b.nEnd - 1));
            }
        }
    }
    return lst;
}

// 20261106 ZJH 现场简化 P5 给新建工位挑基址（见头文件）
int asmFreePlcBase(const AssemblyDef& self, const QVector<AssemblyDef>& vecOthers) {
    const qint64 nSpan = align::stageAxisCount(self.stage) == 4 ? plcmap::kSpan4 : plcmap::kSpan;   // 20261106 ZJH 自己要占的字数
    QVector<PlcRange> vecTaken;                                          // 20261106 ZJH 别的工位占着的（不论开没开）
    for (const AssemblyDef& d : vecOthers) vecTaken += plcRangesOf(d, true);
    for (qint64 nBase = 100; nBase + nSpan <= 65536; nBase += 100) {     // 20261106 ZJH 100、200、300…（最后一个字不超过 65535）
        const bool bFree = std::none_of(vecTaken.cbegin(), vecTaken.cend(),
                                        [nBase, nSpan](const PlcRange& r) { return nBase < r.nEnd && r.nBegin < nBase + nSpan; });   // 20261106 ZJH 跟谁都不交叠
        if (bFree) return static_cast<int>(nBase);
    }
    return 100;   // 20261106 ZJH 挑不到（不会：要六百多个工位才占满）
}

bool asmCheckWordRangeClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr) {
    QVector<QPair<QString, const AssemblyDef*>> vecPtr;   // 20261014 ZJH 转成指针版（不拷）
    vecPtr.reserve(vecDefs.size());   // 20261014 ZJH 一次分配
    for (const auto& p : vecDefs) vecPtr.append(qMakePair(p.first, &p.second));   // 20261014 ZJH 工位名 + 定义的地址
    return checkWordClaims(vecPtr, pErr);   // 20261014 ZJH 核对
}

// 20261031 ZJH 装配用的控制器轴向：机械手平台取它的轴向，别的平台全为正
align::AxisSign asmControllerSign(const AssemblyDef& def) {
    // 20261012 ZJH Q9a 评审 A-I4：机械手平台 = 控制器轴向（控制器 X / Y / Rz = 轴向 ⊙ 平台）；别的平台照平台坐标
    return def.stage.eKind == align::StageKind::Robot ? def.stage.robot.sign : align::AxisSign{1, 1, 1};
}

// 20261031 ZJH 相机安装方式换算成对位库的相机平台类型
align::CamPlatformType asmCamTypeOf(AsmMount eMount) {
    // 20261014 ZJH Q10b-T3 枚举 switch 不写 default（漏枚举值由 /w44062 报出来）
    switch (eMount) {
    case AsmMount::Fixed: return align::CamPlatformType::SepFix;        // 20261014 ZJH 固定
    case AsmMount::Follow: return align::CamPlatformType::ShareXY;      // 20261014 ZJH 只随 XY：不减拍照平移
    case AsmMount::FollowRot: return align::CamPlatformType::ShareXYD;  // 20261014 ZJH 眼在手上：再乘相机转角
    }
    return align::CamPlatformType::Unknown;   // 20261014 ZJH 越界整数：换算报不支持（不当固定算）
}

// 20261031 ZJH 某个位置用的平台参数：工位平台换上这个位置的相机安装方式
align::PlatformParam asmPlatformFor(const AssemblyDef& def, const AsmPosition& pos) {
    align::PlatformParam plat = def.platform;   // 20261014 ZJH 工位平台（轴向、驱动方式）
    plat.eCam = asmCamTypeOf(pos.eMount);       // 20261014 ZJH 相机安装换成这个位置的
    return plat;                                // 20261014 ZJH 交回
}

// 20261031 ZJH 某台相机的安装方式：取位置表里它的第一个位置
AsmMount asmCameraMount(const AssemblyDef& def, const QString& strCamera) {
    // 20261014 ZJH 位置表里这台相机的第一个位置（validate 保证同一台相机的位置安装方式一样）
    for (const AsmPosition& p : def.vecPositions) {
        if (p.strCamera == strCamera) return p.eMount;   // 20261014 ZJH 找到：它的安装方式
    }
    return AsmMount::Fixed;   // 20261014 ZJH 表里没有这台相机：按固定
}

// 20261105 ZJH P6-1 见头文件
bool asmLocatorKnown(const QString& strLocator) {
    return strLocator.isEmpty() || strLocator == QLatin1String(kAsmLocatorNcc) || strLocator == QLatin1String(kAsmLocatorDeform)
           || strLocator == QLatin1String(kAsmLocatorCircle) || strLocator == QLatin1String(kAsmLocatorRect) || strLocator == QLatin1String(kAsmLocatorCorner)
           || strLocator == QLatin1String(kAsmLocatorBlob);
}
bool asmLocatorTrained(const QString& strLocator) {
    return strLocator.isEmpty() || strLocator == QLatin1String(kAsmLocatorNcc) || strLocator == QLatin1String(kAsmLocatorDeform);   // 20261105 ZJH 三种匹配
}
bool asmLocatorCalibOk(const QString& strLocator) {
    return asmLocatorTrained(strLocator);   // 20261105 ZJH 只匹配类（见头文件）
}

}   // namespace quartz::assembly
