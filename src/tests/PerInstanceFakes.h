#pragma once
// 20260928 ZJH ⑤b 逐个检测的假算子（原在 TestPerInstanceEngine.cpp，P4 起执行器用例也要用，挪成共用头）：
//   · PiFakeSource 顶替「NccMatch」（区按类型名认源）：找到 n 个，第 k 个（0 起）在 (100·(k+1), 10·(k+1))，位姿是同量的纯平移；
//   · PiFakeMeasure 顶替「Caliper」（无条件跟随基准、可逐个跑）：看到的基准行平移记 tx，value = tx + 1，出一条检查项、一个矩形、一张灰度 = 第几个的小图；
//   · PiSpy：不认的类型（不进区），记下看到的基准行平移。
// 只给测试进程用；类在头里定义（成员函数隐式 inline），辅助函数写成 inline，多个编译单元包含不违反 ODR
#include "BaseTransform.h"   // homToTuple / nanHomTuple / homFromTuple：假源按真匹配的口径存逐个位姿
#include "CheckItem.h"
#include "FieldDesc.h"
#include "ITool.h"
#include "Overlay.h"         // 假量测画真矩形
#include "ResultTable.h"
#include <QThread>
#include <HalconCpp.h>
#include <atomic>
#include <cmath>
#include <limits>

namespace quartz::tests {

using namespace quartz::abi;      // 假算子按插件的写法用不带前缀的 ABI 名
using namespace quartz::vision;
using namespace HalconCpp;

// 20260928 ZJH 假算子的参数规格（专家档、「测试」组；数值给宽范围，免得校验把测试值钳掉）
inline ParamSpec piSpec(const char* szKey, ParamType type, const QVariant& varDefault) {
    ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = s.strKey;
    s.tier = ParamTier::Expert;
    s.strGroup = QStringLiteral("测试");
    s.type = type;
    s.varDefault = varDefault;
    if (type == ParamType::Int) { s.varMin = -1; s.varMax = 1000; }
    if (type == ParamType::Double) { s.varMin = -1e9; s.varMax = 1e9; }
    return s;
}
// 20260928 ZJH 标量字段声明
inline FieldDesc piField(const char* szName, int nType) {
    FieldDesc f;
    f.strName = QLatin1String(szName);
    f.strDisplay = f.strName;
    f.nType = nType;
    return f;
}
// 20260928 ZJH 列表字段声明（与 ToolHelpers::listField 同口径：nType 列表、bMultiRow 真、声明元素类型与轴）
inline FieldDesc piList(const char* szName, int nElemType, const char* szAxis) {
    FieldDesc f = piField(szName, QMetaType::QVariantList);
    f.bMultiRow = true;
    f.nElemType = nElemType;
    f.strAxis = QLatin1String(szAxis);
    return f;
}

// 20260928 ZJH 假源：顶替「NccMatch」（逐个检测的源认类型名）。找到 n 个：第 k 个（0 起）在 (100·(k+1), 10·(k+1))，
// 位姿是纯平移同一个量——区内节点看到的基准行平移就是 100·(k+1)，一眼认得出是第几个
class PiFakeSource : public ITool {
public:
    QString typeName() const override { return QStringLiteral("NccMatch"); }
    QString displayName() const override { return QStringLiteral("假源"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = {piSpec("perInstance", ParamType::Bool, false), piSpec("n", ParamType::Int, 3),
                                                 piSpec("nanAt", ParamType::Int, -1), piSpec("okWhenEmpty", ParamType::Bool, false),
                                                 piSpec("fail", ParamType::Bool, false),
                                                 piSpec("cavities", ParamType::Int, 0), piSpec("emptyMask", ParamType::Int, 0)};   // 20260928 ZJH ⑤b P5a：穴位数 / 空穴位掩码
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        return {piField("base", QMetaType::UnknownType), piField("row", QMetaType::Double), piField("col", QMetaType::Double),
                piField("angle", QMetaType::Double), piField("score", QMetaType::Double), piField("count", QMetaType::Int),
                piField("found", QMetaType::Bool), piList("rows", QMetaType::Double, "instance"), piList("cols", QMetaType::Double, "instance"),
                piList("angles", QMetaType::Double, "instance"), piList("scores", QMetaType::Double, "instance"),
                piList("bases", QMetaType::QVariantList, "instance"), piField("ok", QMetaType::Bool),
                piList("items", QMetaType::QVariantMap, ""), piList("overlay", QMetaType::QVariantMap, ""),
                piList("cavityFilled", QMetaType::Bool, "instance")};   // 20260928 ZJH ⑤b P5a：固定穴位模式才写
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_nCount = checked.value("n").toInt();
        m_nNanAt = checked.value("nanAt").toInt();
        m_bOkWhenEmpty = checked.value("okWhenEmpty").toBool();
        m_bFail = checked.value("fail").toBool();
        m_nCavities = checked.value("cavities").toInt();
        m_nEmptyMask = checked.value("emptyMask").toInt();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        if (m_bFail) {   // 源自己没跑成：什么都不写
            ctx.strError = QStringLiteral("假源失败");
            return ToolStatus::Failed;
        }
        ResultTable& t = ctx.table();
        if (m_nCavities > 0) return runCavities(ctx, t);   // 20260928 ZJH ⑤b P5a
        const double dNaN = std::numeric_limits<double>::quiet_NaN();
        QVariantList rows, cols, angles, scores, bases;
        for (int k = 0; k < m_nCount; ++k) {
            const double dTx = 100.0 * (k + 1);   // 行平移
            const double dTy = 10.0 * (k + 1);    // 列平移
            HHomMat2D hom;
            hom.HomMat2dIdentity();
            hom = hom.HomMat2dTranslate(dTx, dTy);
            const bool bNan = k == m_nNanAt;      // 这一个的位姿算不出来（形变透视档 w≈0 那种）
            rows << (bNan ? dNaN : dTx);
            cols << (bNan ? dNaN : dTy);
            angles << 0.0;
            scores << 0.9 - 0.1 * k;
            bases.push_back(QVariant(bNan ? nanHomTuple() : homToTuple(hom)));   // push_back 单个元素：<< 一个列表会把六个数摊平
        }
        t.setScalar(ctx.strNode, "rows", rows);
        t.setScalar(ctx.strNode, "cols", cols);
        t.setScalar(ctx.strNode, "angles", angles);
        t.setScalar(ctx.strNode, "scores", scores);
        t.setScalar(ctx.strNode, "bases", bases);
        if (m_nCount > 0) {   // 标量 = 第 1 个（⑤a 约定）
            t.setScalar(ctx.strNode, "row", {rows[0]});
            t.setScalar(ctx.strNode, "col", {cols[0]});
            t.setScalar(ctx.strNode, "angle", {angles[0]});
            t.setScalar(ctx.strNode, "score", {scores[0]});
            if (m_nNanAt != 0) t.setFrameMat(ctx.strNode, "base", homFromTuple(bases[0].toList()));
        }
        t.setScalar(ctx.strNode, "count", {m_nCount});
        t.setScalar(ctx.strNode, "found", {m_nCount > 0});
        t.setScalar(ctx.strNode, "ok", {m_nCount > 0 || m_bOkWhenEmpty});   // 没找到 = 不通过；okWhenEmpty 模拟「个数下限 0」
        t.setScalar(ctx.strNode, "items", {});
        t.setScalar(ctx.strNode, "overlay", {});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
private:
    // 20260928 ZJH ⑤b P5a：固定穴位模式（R9 的契约）——列表按穴对齐、空穴写无效值；另出 cavityFilled；标量与 base 取第一个有料的穴；
    // count = 有料的个数；ok = 穴穴有料。第 k 穴有料时与变长模式第 k 个同一个位姿（行平移 100·(k+1)）
    ToolStatus runCavities(ToolContext& ctx, ResultTable& t) {
        QVariantList rows, cols, angles, scores, bases, filled;
        int nFilled = 0;
        int nK0 = -1;   // 第一个有料的穴
        for (int k = 0; k < m_nCavities; ++k) {
            const bool bEmpty = ((m_nEmptyMask >> k) & 1) != 0;
            filled << !bEmpty;
            if (bEmpty) {
                rows << QVariant(); cols << QVariant(); angles << QVariant(); scores << QVariant(); bases << QVariant();
                continue;
            }
            ++nFilled;
            if (nK0 < 0) nK0 = k;
            HHomMat2D hom;
            hom.HomMat2dIdentity();
            hom = hom.HomMat2dTranslate(100.0 * (k + 1), 10.0 * (k + 1));
            rows << 100.0 * (k + 1);
            cols << 10.0 * (k + 1);
            angles << 0.0;
            scores << 0.9;
            bases.push_back(QVariant(homToTuple(hom)));
        }
        t.setScalar(ctx.strNode, "rows", rows);
        t.setScalar(ctx.strNode, "cols", cols);
        t.setScalar(ctx.strNode, "angles", angles);
        t.setScalar(ctx.strNode, "scores", scores);
        t.setScalar(ctx.strNode, "bases", bases);
        t.setScalar(ctx.strNode, "cavityFilled", filled);
        if (nK0 >= 0) {
            t.setScalar(ctx.strNode, "row", {rows[nK0]});
            t.setScalar(ctx.strNode, "col", {cols[nK0]});
            t.setScalar(ctx.strNode, "angle", {angles[nK0]});
            t.setScalar(ctx.strNode, "score", {scores[nK0]});
            t.setFrameMat(ctx.strNode, "base", homFromTuple(bases[nK0].toList()));
        }
        t.setScalar(ctx.strNode, "count", {nFilled});
        t.setScalar(ctx.strNode, "found", {nFilled > 0});
        t.setScalar(ctx.strNode, "ok", {nFilled == m_nCavities});
        t.setScalar(ctx.strNode, "items", {});
        t.setScalar(ctx.strNode, "overlay", {});
        return ToolStatus::Ok;
    }

    int  m_nCount = 3;
    int  m_nNanAt = -1;
    bool m_bOkWhenEmpty = false;
    bool m_bFail = false;
    int  m_nCavities = 0;    // 20260928 ZJH ⑤b P5a：> 0 = 固定穴位模式
    int  m_nEmptyMask = 0;   // 第 k 位为 1 = 第 k 穴（0 起）空
};

// 20260928 ZJH 假量测：顶替「Caliper」（无条件跟随基准、可逐个跑）。看到的基准行平移记为 tx（第 k 个 = 100·(k+1)），
// value = tx + 1；有轴列表 hits / hitScores（轴 hit，第 k 个出 k+1 个）；无轴载荷 profile；一条检查项「宽度」；按参数在某一个上失败 / 不写 ok / 睡 / 停
class PiFakeMeasure : public ITool {
public:
    static inline std::atomic<int> s_nRuns{0};   // 真跑的次数（单跑用例看区内祖先有没有重跑）
    QString typeName() const override { return QStringLiteral("Caliper"); }
    QString displayName() const override { return QStringLiteral("假量测"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = {
            piSpec("failTx", ParamType::Double, -1.0), piSpec("failTx2", ParamType::Double, -1.0), piSpec("noOkTx", ParamType::Double, -1.0),
            piSpec("stopTx", ParamType::Double, -1.0), piSpec("sleepMs", ParamType::Int, 0), piSpec("srcNode", ParamType::Text, QString()),
            piSpec("emitBase", ParamType::Bool, false), piSpec("maxValue", ParamType::Double, 1e9), piSpec("shortTx", ParamType::Double, -1.0),
            piSpec("notFound", ParamType::Bool, false)};   // 20261112 ZJH 走查修复二复审 N2：真写完检查项后报 NotFound（跑成了、判 NG 的那种状态）
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        return {piField("value", QMetaType::Double), piField("tx", QMetaType::Double), piField("label", QMetaType::QString),
                piField("srcRow", QMetaType::Double), piField("base", QMetaType::UnknownType),
                piList("hits", QMetaType::Double, "hit"), piList("hitScores", QMetaType::Double, "hit"), piList("profile", QMetaType::Double, ""),
                piField("ok", QMetaType::Bool), piList("items", QMetaType::QVariantMap, ""), piList("overlay", QMetaType::QVariantMap, ""),
                piField("img", QMetaType::UnknownType)};   // 20260928 ZJH ⑤b P4：逐个的图（灰度 = 第几个，1 起），不写回主表
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_dFailTx = checked.value("failTx").toDouble();
        m_dFailTx2 = checked.value("failTx2").toDouble();
        m_dNoOkTx = checked.value("noOkTx").toDouble();
        m_dStopTx = checked.value("stopTx").toDouble();
        m_nSleepMs = checked.value("sleepMs").toInt();
        m_strSrc = checked.value("srcNode").toString();
        m_bEmitBase = checked.value("emitBase").toBool();
        m_dMaxValue = checked.value("maxValue").toDouble();
        m_dShortTx = checked.value("shortTx").toDouble();
        m_bNotFound = checked.value("notFound").toBool();   // 20261112 ZJH 走查修复二复审 N2
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        ++s_nRuns;
        ResultTable& t = ctx.table();
        const QString& n = ctx.strNode;
        const double dTx = ctx.hoBase.ConvertToTuple()[2].D();   // 看到的基准的行平移
        if (m_nSleepMs > 0) QThread::msleep(static_cast<unsigned long>(m_nSleepMs));
        if (dTx == m_dStopTx && ctx.pRun->pStop) ctx.pRun->pStop->store(true);   // 模拟这一个跑着时用户按了停止
        if (dTx == m_dFailTx || dTx == m_dFailTx2) {
            ctx.strError = QStringLiteral("量不到边对");
            return ToolStatus::Failed;   // 什么都不写：写回要给这一个占位
        }
        t.setScalar(n, "tx", {dTx});
        t.setScalar(n, "value", {dTx + 1.0});
        t.setScalar(n, "label", {QString::number(dTx)});
        if (!m_strSrc.isEmpty()) t.setScalar(n, "srcRow", t.scalar(ResultTable::keyOf(m_strSrc, QStringLiteral("row"))));
        QVariantList hits, hitScores;
        for (int j = 0; j < static_cast<int>(dTx / 100.0); ++j) {   // 第 k 个出 k+1 个
            hits << dTx + j;
            hitScores << 0.5;
        }
        if (dTx == m_dShortTx && !hitScores.isEmpty()) hitScores.removeLast();   // 同轴两条列表这一个不等长（写回要补齐）
        t.setScalar(n, "hits", hits);
        t.setScalar(n, "hitScores", hitScores);
        t.setScalar(n, "profile", {dTx, dTx});
        if (m_bEmitBase) t.setFrameMat(n, "base", ctx.hoBase.HomMat2dTranslate(1.0, 0.0));   // 区内自己发基准：在收到的基准上再挪 1 行
        if (dTx != m_dNoOkTx) {
            CheckItem item;
            item.strName = QStringLiteral("宽度");
            item.strSource = ResultTable::keyOf(n, QStringLiteral("value"));
            item.dValue = dTx + 1.0;
            item.dMin = 0.0;
            item.dMax = m_dMaxValue;
            item.bOk = CheckItem::inRange(item.dValue, item.dMin, item.dMax);
            t.setScalar(n, "items", checkItemsToList({item}));
            t.setScalar(n, "ok", {item.bOk});
        }
        // 20260928 ZJH ⑤b P4：一张 4×4 的小图，灰度 = 第几个（1 起）——执行器收逐个的图，用例按灰度认是哪一个的
        HImage img;
        img.GenImageConst("byte", 4, 4);
        t.setImage(n, "img", img.ScaleImage(0.0, dTx / 100.0));
        // 20260928 ZJH ⑤b P3a：画一个真矩形（列 20..40、行 tx..tx+10），序号标签放在它的外框左上 (20, tx)
        OverlayItem box;
        box.kind = OverlayKind::Rect;
        box.color = OverlayColor::Ok;
        box.pts = {QPointF(20.0, dTx), QPointF(40.0, dTx), QPointF(40.0, dTx + 10.0), QPointF(20.0, dTx + 10.0)};   // x = 列、y = 行
        t.setScalar(n, "overlay", overlaysToList({box}));
        return m_bNotFound ? ToolStatus::NotFound : ToolStatus::Ok;   // 20261112 ZJH 走查修复二复审 N2：notFound 时检查项照写、状态报 NotFound
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
private:
    double  m_dFailTx = -1.0;
    double  m_dFailTx2 = -1.0;
    double  m_dNoOkTx = -1.0;
    double  m_dStopTx = -1.0;
    int     m_nSleepMs = 0;
    QString m_strSrc;
    bool    m_bEmitBase = false;
    double  m_dMaxValue = 1e9;
    double  m_dShortTx = -1.0;
    bool    m_bNotFound = false;   // 20261112 ZJH 走查修复二复审 N2
};

// 20260928 ZJH 不认的类型（没登记可不可以逐个跑）：不进区、只跑一次；把看到的基准行平移记下来（区后面主表上的基准接力）
class PiSpy : public ITool {
public:
    QString typeName() const override { return QStringLiteral("PiSpy"); }
    QString displayName() const override { return QStringLiteral("侦察"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec;
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override { return {piField("baseTx", QMetaType::Double)}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext& ctx) override {
        ctx.table().setScalar(ctx.strNode, "baseTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

}   // namespace quartz::tests
