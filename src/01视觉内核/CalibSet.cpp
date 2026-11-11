// 20261111 ZJH P4：一个工位全部相机的标定 + 节点 → 来源相机的静态解析（规则见头文件）
#include "CalibSet.h"
#include "Logger.h"
#include "NodeRefs.h"
#include "Station.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QMutexLocker>
#include <QVariant>

namespace quartz::vision {
namespace {

// 20261111 ZJH 一个参数此刻的有效值：节点里写了取写的，没写取规格缺省（与引擎、引用解析同一口径）
QVariant effectiveParam(const FlowNode& node, const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    if (node.params.contains(strKey)) return node.params.value(strKey);   // 20261111 ZJH 节点里写了
    for (const abi::ParamSpec& spec : vecSpecs) {                         // 20261111 ZJH 没写：找规格里的缺省
        if (spec.strKey == strKey) return spec.varDefault;
    }
    return QVariant();   // 20261111 ZJH 规格里也没有
}

// 20261111 ZJH 一个节点的上游：内核引用解析（NodeRefs::referencedNodes：有效值、只算用着的槽，引擎与改名同步共用的唯一口径）里流程中确有的节点（不含自己）。
// 解析出了引用就只认引用（点了一个不存在的节点 = 悬空，交回空——引擎也会在那里报没有输入）；一个引用都没有（纯先后顺序的节点）才退回连线的上游
QStringList upstreamOf(const Flow& flow, const FlowNode& node, const ParamSpecsFn& fnSpecs) {
    const QVector<abi::ParamSpec> vecSpecs = fnSpecs ? fnSpecs(node.strType) : QVector<abi::ParamSpec>();   // 20261111 ZJH 本类型的规格
    const QStringList lstRefs = referencedNodes(node.strType, node.params, vecSpecs);   // 20261111 ZJH 引擎看到的引用
    if (lstRefs.isEmpty()) return flow.predecessors(node.strName);   // 20261111 ZJH 没有引用：退回连线（先后顺序线）
    QStringList lstUp;   // 20261111 ZJH 流程里确有的引用目标（去重保序、不含自己）
    for (const QString& strName : lstRefs) {
        if (strName == node.strName || !flow.node(strName) || lstUp.contains(strName)) continue;   // 20261111 ZJH 自己 / 不在流程里 / 重复：跳过
        lstUp << strName;   // 20261111 ZJH 收下
    }
    return lstUp;   // 20261111 ZJH 交回（可能为空 = 引用全部悬空）
}

// 20261111 ZJH 把一条路径并进集合（去重）
void addPath(QVector<CalibOrigin::Path>* pVec, const CalibOrigin::Path& p) {
    if (!pVec->contains(p)) pVec->push_back(p);   // 20261111 ZJH 没有才加
}

// 20261111 ZJH 一次解析共用的现场：流程、主相机名、规格来源、记忆与防环集合（所有节点共用一份记忆，不为每个节点重算——评审 m13）
struct Walk {
    const Flow&                                    flow;         // 20261111 ZJH 流程
    QString                                        strPrimary;   // 20261111 ZJH 主相机名
    const ParamSpecsFn&                            fnSpecs;      // 20261111 ZJH 规格来源
    QHash<QString, QVector<CalibOrigin::Path>>     memo;         // 20261111 ZJH 节点 → 它的输出来源（算过的不再算）
    QSet<QString>                                  visiting;     // 20261111 ZJH 正在算的节点（防环）
};

// 20261111 ZJH 一个节点自己的「输出来源」：图像源 = 它读的那台相机；几何校正（calib）= 上游各路径都记上「经过了我」；其余 = 上游各路径的并集
QVector<CalibOrigin::Path> pathsOfNode(Walk* pWalk, const QString& strName) {
    if (pWalk->memo.contains(strName)) return pWalk->memo.value(strName);   // 20261111 ZJH 算过
    const FlowNode* pNode = pWalk->flow.node(strName);                      // 20261111 ZJH 节点
    if (!pNode || pWalk->visiting.contains(strName)) return {};             // 20261111 ZJH 不在流程里 / 成环：空
    pWalk->visiting.insert(strName);                                        // 20261111 ZJH 进入
    const QVector<abi::ParamSpec> vecSpecs = pWalk->fnSpecs ? pWalk->fnSpecs(pNode->strType) : QVector<abi::ParamSpec>();   // 20261111 ZJH 规格（取有效值用）
    QVector<CalibOrigin::Path> vecOut;                                      // 20261111 ZJH 结果
    if (pNode->strType == QLatin1String("ImageSource")) {                   // 20261111 ZJH 图像源：它的 camera 就是来源相机
        const QString strSrc = effectiveParam(*pNode, vecSpecs, QStringLiteral("source")).toString();   // 20261111 ZJH 来源（缺键取规格缺省 = 相机）
        QString strCam = effectiveParam(*pNode, vecSpecs, QStringLiteral("camera")).toString().trimmed();   // 20261111 ZJH 读哪台
        const bool bDisk = (strSrc == QLatin1String("file") || strSrc == QLatin1String("folder"));   // 20261111 ZJH 读盘来源
        CalibOrigin::Path path;   // 20261111 ZJH 这个图像源产生的路径
        if (bDisk && strCam.isEmpty()) {
            path.bDiskNoCamera = true;   // 20261111 ZJH 评审 I2：读盘且没指明相机——多相机工位里不能替它猜（不借主相机）
        } else {
            if (strCam == pWalk->strPrimary) strCam.clear();   // 20261111 ZJH 就是主相机：主相机那一份（空键）
            path.strCamera = strCam;   // 20261111 ZJH 相机键
        }
        addPath(&vecOut, path);   // 20261111 ZJH 一条路径
    } else {
        for (const QString& strUp : upstreamOf(pWalk->flow, *pNode, pWalk->fnSpecs)) {   // 20261111 ZJH 上游各节点的路径并起来
            for (const CalibOrigin::Path& p : pathsOfNode(pWalk, strUp)) addPath(&vecOut, p);
        }
        // 20261111 ZJH 几何校正（mode = calib）：之后量到的像素是校正图坐标，路径上记「经过了我」（已经经过别的校正节点的保留原来那个）。mode 取有效值（缺省 align）
        if (pNode->strType == QLatin1String("Rectify") && effectiveParam(*pNode, vecSpecs, QStringLiteral("mode")).toString() == QLatin1String("calib")) {
            for (CalibOrigin::Path& p : vecOut) if (p.strRectify.isEmpty()) p.strRectify = strName;
        }
    }
    pWalk->visiting.remove(strName);   // 20261111 ZJH 离开
    pWalk->memo.insert(strName, vecOut);   // 20261111 ZJH 记下
    return vecOut;                     // 20261111 ZJH 交回
}

// 20261111 ZJH 一个节点的输入来源（不含节点自己的效果），共用一份现场
CalibOrigin originWith(Walk* pWalk, const QString& strNode) {
    CalibOrigin out;   // 20261111 ZJH 结果
    const FlowNode* pNode = pWalk->flow.node(strNode);   // 20261111 ZJH 节点
    if (!pNode) return out;                              // 20261111 ZJH 不在流程里：没有来源
    if (pNode->strType == QLatin1String("ImageSource")) {   // 20261111 ZJH 图像源自己：来源就是它读的相机
        out.vecPaths = pathsOfNode(pWalk, strNode);
        return out;
    }
    pWalk->visiting.insert(strNode);   // 20261111 ZJH 自己先占着：上游里绕回自己算环
    for (const QString& strUp : upstreamOf(pWalk->flow, *pNode, pWalk->fnSpecs)) {
        for (const CalibOrigin::Path& p : pathsOfNode(pWalk, strUp)) addPath(&out.vecPaths, p);
    }
    pWalk->visiting.remove(strNode);   // 20261111 ZJH 离开
    return out;   // 20261111 ZJH 交回
}

}   // namespace

// 20261111 ZJH 从注册表造规格来源
ParamSpecsFn paramSpecsOf(const ToolRegistry& registry) {
    return [&registry](const QString& strType) { return registry.paramSpecs(strType); };
}

// 20261111 ZJH 涉及的相机键（去重保序；读盘没指明相机的不算一台相机）
QStringList CalibOrigin::cameras() const {
    QStringList lst;   // 20261111 ZJH 结果
    for (const Path& p : vecPaths) {
        if (p.bDiskNoCamera) continue;   // 20261111 ZJH 没指明相机的不是一台相机
        if (!lst.contains(p.strCamera)) lst << p.strCamera;   // 20261111 ZJH 去重保序
    }
    return lst;
}

// 20261111 ZJH 有没有「读盘、没指明相机」的路径
bool CalibOrigin::hasDiskNoCamera() const {
    for (const Path& p : vecPaths) if (p.bDiskNoCamera) return true;
    return false;
}

// 20261111 ZJH 一个节点的输入来源（不含节点自己的效果）
CalibOrigin calibOriginOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera, const ParamSpecsFn& fnSpecs) {
    Walk walk{flow, strPrimaryCamera, fnSpecs, {}, {}};   // 20261111 ZJH 一次性的现场
    return originWith(&walk, strNode);
}

// 20261111 ZJH 这个节点量的是哪台相机
QString calibCameraKeyOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera, const ParamSpecsFn& fnSpecs) {
    const QStringList lstCam = calibOriginOf(flow, strNode, strPrimaryCamera, fnSpecs).cameras();   // 20261111 ZJH 涉及的相机
    return lstCam.size() == 1 ? lstCam.first() : QString();   // 20261111 ZJH 一台就给它，其余（没有 / 跨相机）按主相机
}

// 20261111 ZJH 拷贝：表与错误共享（只读），来源快照共享（不可变）
CalibSet::CalibSet(const CalibSet& o)
    : abi::ICalibSource(), m_strPrimary(o.m_strPrimary), m_nCameras(o.m_nCameras), m_mapTables(o.m_mapTables), m_mapLoadErrors(o.m_mapLoadErrors)
    , m_fnSpecs(o.m_fnSpecs), m_pOrigins(o.originsSnapshot()) {}

CalibSet& CalibSet::operator=(const CalibSet& o) {
    if (this == &o) return *this;   // 20261111 ZJH 自赋值
    const std::shared_ptr<const Origins> pSnap = o.originsSnapshot();   // 20261111 ZJH 先取对方的快照（不同时持两把锁）
    m_strPrimary = o.m_strPrimary;
    m_nCameras = o.m_nCameras;
    m_mapTables = o.m_mapTables;
    m_mapLoadErrors = o.m_mapLoadErrors;
    m_fnSpecs = o.m_fnSpecs;
    QMutexLocker locker(&m_mutex);   // 20261111 ZJH 换自己的快照
    m_pOrigins = pSnap;
    return *this;
}

// 20261111 ZJH 取当前快照（短锁）
std::shared_ptr<const CalibSet::Origins> CalibSet::originsSnapshot() const {
    QMutexLocker locker(&m_mutex);
    return m_pOrigins;
}

// 20261111 ZJH 按流程算一份新快照并换上（所有节点共用一份记忆）
void CalibSet::rebuildOrigins(const Flow& flow) {
    auto pNew = std::make_shared<Origins>();   // 20261111 ZJH 新快照
    Walk walk{flow, m_strPrimary, m_fnSpecs, {}, {}};   // 20261111 ZJH 共用现场
    for (const FlowNode& n : flow.nodes) pNew->mapOrigins.insert(n.strName, originWith(&walk, n.strName));
    QMutexLocker locker(&m_mutex);   // 20261111 ZJH 换上
    m_pOrigins = pNew;
}

// 20261111 ZJH 评审 S2：流程引用变了之后重算来源
void CalibSet::refreshOrigins(const Flow& flow) { rebuildOrigins(flow); }

// 20261111 ZJH 按工位定义装配：装各相机的标定文件、算每个节点的来源
void CalibSet::assemble(const StationDef& def, const ParamSpecsFn& fnSpecs, bool bLog) {
    QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 20261111 ZJH 相机键 → 表
    QMap<QString, QString> mapErrors;   // 20261111 ZJH 装不上的原因
    QStringList lstKeys = {QString()};   // 20261111 ZJH 主相机（空键）永远要看
    for (auto it = def.mapCameraCalibrations.constBegin(); it != def.mapCameraCalibrations.constEnd(); ++it) lstKeys << it.key();   // 20261111 ZJH 其余相机
    for (const QString& strKey : lstKeys) {
        const QString strPath = def.calibrationOf(strKey);   // 20261111 ZJH 这台相机的标定文件
        if (strPath.isEmpty()) continue;                     // 20261111 ZJH 没有：这台相机没标定
        const QString strCamName = strKey.isEmpty() ? def.lstCameras.value(0) : strKey;   // 20261111 ZJH 日志里的相机名
        auto pTable = std::make_shared<CalibTable>();   // 20261111 ZJH 标定表，加载成功才收下
        QString strErr;                                  // 20261111 ZJH 加载失败的原因
        if (pTable->load(strPath, &strErr)) {            // 20261111 ZJH 按这台相机引用的标定文件加载
            if (bLog) {
                // 20261111 ZJH 日志：标定名、比例、是否含畸变校正、有哪几层（只进日志，不翻译）
                QString strLayers;   // 20261111 ZJH 层说明
                if (pTable->hasIntrinsics()) strLayers += QStringLiteral("，内参层");    // i18n: skip
                if (pTable->hasMapping()) {
                    strLayers += (pTable->mappingMode() == CalibMode::Scale && pTable->scaleX() != pTable->scaleY())
                                     ? QStringLiteral("，映射层（比例 X %1 / Y %2 mm/px）").arg(pTable->scaleX()).arg(pTable->scaleY())   // i18n: skip
                                     : QStringLiteral("，映射层");   // i18n: skip
                }
                QZ_LOGI("Station", QStringLiteral("工位 %1 相机「%2」标定已加载：%3（%4 mm/px%5%6）")
                                       .arg(def.strName, strCamName, strPath)
                                       .arg(pTable->mmPerPixel())
                                       .arg(pTable->nonlinear() ? QStringLiteral("，含畸变校正") : QString(), strLayers));
                // 20261111 ZJH 有标定但不可用（映射是按旧内参去畸变后做的、内参变了 / 没了）：警告一句
                if (!pTable->unusableReason().isEmpty()) {
                    QZ_LOGW("Station", QStringLiteral("工位 %1 相机「%2」的标定不可用于像素转物理：%3").arg(def.strName, strCamName, pTable->unusableReason()));
                }
            }
            mapTables.insert(strKey, pTable);   // 20261111 ZJH 收下
        } else {   // 20261111 ZJH 加载失败：只警告，不让装配失败；该相机当没标定
            mapErrors.insert(strKey, strErr);
            if (bLog) QZ_LOGW("Station", QStringLiteral("工位 %1 相机「%2」标定加载失败，这一路的物理单位换算将报配置错：%3").arg(def.strName, strCamName, strErr));
        }
    }
    assemble(def.flow, def.lstCameras.value(0), static_cast<int>(def.lstCameras.size()), mapTables, fnSpecs, mapErrors);   // 20261111 ZJH 再算每个节点的来源
}

// 20261111 ZJH 底层装配：流程、主相机名、相机总数与已装好的表
void CalibSet::assemble(const Flow& flow, const QString& strPrimaryCamera, int nCameraCount, const QMap<QString, std::shared_ptr<const CalibTable>>& mapTables,
                        const ParamSpecsFn& fnSpecs, const QMap<QString, QString>& mapLoadErrors) {
    m_strPrimary = strPrimaryCamera;    // 20261111 ZJH 主相机名
    m_nCameras = nCameraCount;          // 20261111 ZJH 相机总数
    m_mapTables = mapTables;            // 20261111 ZJH 表
    m_mapLoadErrors = mapLoadErrors;    // 20261111 ZJH 装不上的原因
    m_fnSpecs = fnSpecs;                // 20261111 ZJH 规格来源
    rebuildOrigins(flow);               // 20261111 ZJH 算每个节点的来源
}

// 20261111 ZJH 这台相机的标定表
const CalibTable* CalibSet::tableOf(const QString& strCameraKey) const {
    const auto it = m_mapTables.constFind(strCameraKey);   // 20261111 ZJH 查
    return it == m_mapTables.constEnd() ? nullptr : it.value().get();   // 20261111 ZJH 没有返回空
}

// 20261111 ZJH 节点的标定绑定
abi::CalibBinding CalibSet::bindingOf(const QString& strNode) const {
    abi::CalibBinding result;   // 20261111 ZJH 结果
    const std::shared_ptr<const Origins> pSnap = originsSnapshot();   // 20261111 ZJH 此刻的来源快照（热改参可能随时换新，拿一份用到底）
    const CalibOrigin origin = pSnap ? pSnap->mapOrigins.value(strNode) : CalibOrigin();   // 20261111 ZJH 来源（节点不在流程里 = 空）
    auto fnName = [this](const QString& strKey) { return strKey.isEmpty() ? m_strPrimary : strKey; };   // 20261111 ZJH 相机键转显示名
    // 20261111 ZJH 单相机工位（相机总数 < 2，含旧调用方没给相机表）：只有一份标定，所有节点都用它——与 P4 之前逐位相同；图像源 camera 参数写了名字也不当成「另一台」
    if (m_nCameras < 2) {
        result.strCamera = m_strPrimary;   // 20261111 ZJH 唯一那台
        result.pCalib = tableOf(QString());   // 20261111 ZJH 唯一那份
        QStringList lstRect;   // 20261111 ZJH 路径上经过的校正节点（去重，空串 = 没经过）
        for (const CalibOrigin::Path& p : origin.vecPaths) if (!lstRect.contains(p.strRectify)) lstRect << p.strRectify;
        if (lstRect.size() > 1) {   // 20261111 ZJH 一路校正、一路没有：与多相机同一条规则
            result.pCalib = nullptr;
            result.strWhy = QCoreApplication::translate("CalibSet", "这个节点的输入一路经过几何校正、另一路没有（或经过不同的几何校正节点）：校正图与原图的坐标不是一套，不能放进同一个换算");
            return result;
        }
        result.strRectifyNode = lstRect.value(0);   // 20261111 ZJH 经过的校正节点（空 = 没经过）
        return result;   // 20261111 ZJH 交回
    }
    // 20261111 ZJH 评审 I2：读盘图像源没有指明相机——多相机工位里不许悄悄用主相机的标定
    if (origin.hasDiskNoCamera()) {
        result.strWhy = QCoreApplication::translate("CalibSet", "这一路是读盘图像、没有指明相机，无法换算毫米：请在图像源里填「相机」（这些图是哪台相机拍的），或换成相机来源");
        return result;   // 20261111 ZJH 交回
    }
    const QStringList lstCam = origin.cameras();   // 20261111 ZJH 涉及的相机键
    if (lstCam.size() > 1) {   // 20261111 ZJH 输入来自几台不同相机：不给标定，说明怎么接
        QStringList lstNames;   // 20261111 ZJH 相机名
        for (const QString& strKey : lstCam) lstNames << fnName(strKey);
        result.strWhy = QCoreApplication::translate("CalibSet", "这个节点的输入来自 %1 台不同相机（%2）：先各自换算成毫米再合并，不能把不同相机的像素放进同一个换算")
                            .arg(lstCam.size()).arg(lstNames.join(QCoreApplication::translate("CalibSet", "、")));
        return result;   // 20261111 ZJH 交回
    }
    if (lstCam.isEmpty()) {   // 20261111 ZJH 评审 m3：追不到任何图像源（悬空引用 / 成环 / 解析不出）——多相机工位里不借主相机
        result.strWhy = QCoreApplication::translate("CalibSet", "找不到这个节点的来源相机（沿输入追不到图像源）：检查它的输入是否接到了某个图像源");
        return result;   // 20261111 ZJH 交回
    }
    QStringList lstRect;   // 20261111 ZJH 路径上经过的校正节点（去重，空串 = 没经过）
    for (const CalibOrigin::Path& p : origin.vecPaths) if (!lstRect.contains(p.strRectify)) lstRect << p.strRectify;
    if (lstRect.size() > 1) {   // 20261111 ZJH 一路经过几何校正、一路没有（或经过不同的校正节点）
        result.strWhy = QCoreApplication::translate("CalibSet", "这个节点的输入一路经过几何校正、另一路没有（或经过不同的几何校正节点）：校正图与原图的坐标不是一套，不能放进同一个换算");
        return result;   // 20261111 ZJH 交回
    }
    const QString strKey = lstCam.value(0);   // 20261111 ZJH 相机键
    result.strCamera = fnName(strKey);        // 20261111 ZJH 相机名
    result.strRectifyNode = lstRect.value(0); // 20261111 ZJH 经过的校正节点（空 = 没经过）
    result.pCalib = tableOf(strKey);          // 20261111 ZJH 这台相机的标定
    if (!result.pCalib) {                     // 20261111 ZJH 多相机工位里这一路没有可用的标定：明确说，不借用别的路
        const auto itErr = m_mapLoadErrors.constFind(strKey);   // 20261111 ZJH 评审 m2：文件装不上和没标过要分开说
        result.strWhy = itErr != m_mapLoadErrors.constEnd()
            ? QCoreApplication::translate("CalibSet", "这一路（相机 %1）的标定文件装不上：%2；不会借用别的相机的标定").arg(result.strCamera, itErr.value())
            : QCoreApplication::translate("CalibSet", "这一路（相机 %1）没有标定：请给这台相机做一次标定；不会借用别的相机的标定").arg(result.strCamera);
    }
    return result;   // 20261111 ZJH 交回
}

}   // namespace quartz::vision
