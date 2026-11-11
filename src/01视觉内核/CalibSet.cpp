// 20261111 ZJH P4：一个工位全部相机的标定 + 节点 → 来源相机的静态解析（规则见头文件）
#include "CalibSet.h"
#include "Logger.h"
#include "Station.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QVariant>

namespace quartz::vision {
namespace {

// 20261111 ZJH 一个字符串参数里点名了哪些节点：逗号分隔的每一段、以及表达式里 {…} 的内容，各按「节点名.字段」的最后一个点切（没有点就整段当节点名）
QStringList namesInText(const QString& strText) {
    QStringList lstCand;   // 20261111 ZJH 候选片段
    for (const QString& strPiece : strText.split(QLatin1Char(','))) lstCand << strPiece.trimmed();   // 20261111 ZJH 逗号分隔的每一段
    static const QRegularExpression s_reBrace(QStringLiteral("\\{([^{}]+)\\}"));   // 20261111 ZJH 表达式里的 {节点.字段}
    QRegularExpressionMatchIterator it = s_reBrace.globalMatch(strText);
    while (it.hasNext()) lstCand << it.next().captured(1).trimmed();   // 20261111 ZJH 花括号里的内容
    QStringList lstName;   // 20261111 ZJH 切出的节点名
    for (const QString& strCand : lstCand) {
        const qsizetype nDot = strCand.lastIndexOf(QLatin1Char('.'));   // 20261111 ZJH 最后一个点（ResultTable::keyOf 同口径）
        lstName << (nDot > 0 ? strCand.left(nDot) : strCand);     // 20261111 ZJH 点前面是节点名
    }
    return lstName;   // 20261111 ZJH 交回
}

// 20261111 ZJH 一个节点的上游：参数里点名的节点（流程里确有的、不含自己）；一个都没点名时退回连线的上游
QStringList upstreamOf(const Flow& flow, const FlowNode& node) {
    QStringList lstUp;   // 20261111 ZJH 上游节点名（去重保序）
    for (const QString& strKey : node.params.keys()) {   // 20261111 ZJH 逐个参数
        const QVariant var = node.params.value(strKey);  // 20261111 ZJH 参数值
        if (var.metaType().id() != QMetaType::QString) continue;   // 20261111 ZJH 只看文本参数（节点引用都是文本）
        for (const QString& strName : namesInText(var.toString())) {
            if (strName == node.strName || !flow.node(strName) || lstUp.contains(strName)) continue;   // 20261111 ZJH 不是流程里别的节点 / 重复：跳过
            lstUp << strName;   // 20261111 ZJH 收下
        }
    }
    if (lstUp.isEmpty()) lstUp = flow.predecessors(node.strName);   // 20261111 ZJH 参数里没点名：退回连线（先后顺序线）
    return lstUp;   // 20261111 ZJH 交回
}

// 20261111 ZJH 把一条路径并进集合（去重）
void addPath(QVector<CalibOrigin::Path>* pVec, const CalibOrigin::Path& p) {
    if (!pVec->contains(p)) pVec->push_back(p);   // 20261111 ZJH 没有才加
}

// 20261111 ZJH 一个节点自己的「输出来源」：图像源 = 它读的那台相机；几何校正（calib）= 上游各路径都记上「经过了我」；其余 = 上游各路径的并集。
// memo 防重复算，vecVisiting 防环
QVector<CalibOrigin::Path> pathsOfNode(const Flow& flow, const QString& strName, const QString& strPrimary,
                                       QHash<QString, QVector<CalibOrigin::Path>>* pMemo, QSet<QString>* pVisiting) {
    if (pMemo->contains(strName)) return pMemo->value(strName);   // 20261111 ZJH 算过
    const FlowNode* pNode = flow.node(strName);                   // 20261111 ZJH 节点
    if (!pNode || pVisiting->contains(strName)) return {};        // 20261111 ZJH 不在流程里 / 成环：空
    pVisiting->insert(strName);                                   // 20261111 ZJH 进入
    QVector<CalibOrigin::Path> vecOut;                            // 20261111 ZJH 结果
    if (pNode->strType == QLatin1String("ImageSource")) {         // 20261111 ZJH 图像源：它的 camera 就是来源相机
        const QString strSrc = pNode->params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源（缺键 = 相机）
        QString strCam = pNode->params.value(QStringLiteral("camera")).toString().trimmed();   // 20261111 ZJH 读哪台
        if (strSrc == QLatin1String("file") || strSrc == QLatin1String("folder") || strCam == strPrimary) strCam.clear();   // 20261111 ZJH 读盘 / 就是主相机：主相机那一份
        addPath(&vecOut, CalibOrigin::Path{strCam, QString()});   // 20261111 ZJH 一条路径
    } else {
        for (const QString& strUp : upstreamOf(flow, *pNode)) {   // 20261111 ZJH 上游各节点的路径并起来
            for (const CalibOrigin::Path& p : pathsOfNode(flow, strUp, strPrimary, pMemo, pVisiting)) addPath(&vecOut, p);
        }
        // 20261111 ZJH 几何校正（mode = calib）：之后量到的像素是校正图坐标，路径上记「经过了我」（已经经过别的校正节点的保留原来那个）
        if (pNode->strType == QLatin1String("Rectify") && pNode->params.value(QStringLiteral("mode")).toString() == QLatin1String("calib")) {
            for (CalibOrigin::Path& p : vecOut) if (p.strRectify.isEmpty()) p.strRectify = strName;
        }
    }
    pVisiting->remove(strName);       // 20261111 ZJH 离开
    pMemo->insert(strName, vecOut);   // 20261111 ZJH 记下
    return vecOut;                    // 20261111 ZJH 交回
}

}   // namespace

// 20261111 ZJH 涉及的相机键（去重保序）
QStringList CalibOrigin::cameras() const {
    QStringList lst;   // 20261111 ZJH 结果
    for (const Path& p : vecPaths) if (!lst.contains(p.strCamera)) lst << p.strCamera;   // 20261111 ZJH 去重保序
    return lst;
}

// 20261111 ZJH 一个节点的输入来源（不含节点自己的效果）
CalibOrigin calibOriginOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera) {
    CalibOrigin out;   // 20261111 ZJH 结果
    const FlowNode* pNode = flow.node(strNode);   // 20261111 ZJH 节点
    if (!pNode) return out;                       // 20261111 ZJH 不在流程里：没有来源（调用方按主相机）
    QHash<QString, QVector<CalibOrigin::Path>> memo;   // 20261111 ZJH 记忆
    QSet<QString> visiting;                            // 20261111 ZJH 防环
    if (pNode->strType == QLatin1String("ImageSource")) {   // 20261111 ZJH 图像源自己：来源就是它读的相机
        out.vecPaths = pathsOfNode(flow, strNode, strPrimaryCamera, &memo, &visiting);
        return out;
    }
    visiting.insert(strNode);   // 20261111 ZJH 自己先占着：上游里绕回自己算环
    for (const QString& strUp : upstreamOf(flow, *pNode)) {
        for (const CalibOrigin::Path& p : pathsOfNode(flow, strUp, strPrimaryCamera, &memo, &visiting)) addPath(&out.vecPaths, p);
    }
    return out;   // 20261111 ZJH 交回
}

// 20261111 ZJH 这个节点量的是哪台相机
QString calibCameraKeyOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera) {
    const QStringList lstCam = calibOriginOf(flow, strNode, strPrimaryCamera).cameras();   // 20261111 ZJH 涉及的相机
    return lstCam.size() == 1 ? lstCam.first() : QString();   // 20261111 ZJH 一台就给它，其余（没有 / 跨相机）按主相机
}

// 20261111 ZJH 按工位定义装配：装各相机的标定文件、算每个节点的来源
void CalibSet::assemble(const StationDef& def, bool bLog) {
    QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 20261111 ZJH 相机键 → 表
    m_mapLoadErrors.clear();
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
            m_mapLoadErrors.insert(strKey, strErr);
            if (bLog) QZ_LOGW("Station", QStringLiteral("工位 %1 相机「%2」标定加载失败，这一路的物理单位换算将报配置错：%3").arg(def.strName, strCamName, strErr));
        }
    }
    assemble(def.flow, def.lstCameras.value(0), static_cast<int>(def.lstCameras.size()), mapTables);   // 20261111 ZJH 再算每个节点的来源
}

// 20261111 ZJH 底层装配：流程、主相机名、相机总数与已装好的表
void CalibSet::assemble(const Flow& flow, const QString& strPrimaryCamera, int nCameraCount, const QMap<QString, std::shared_ptr<const CalibTable>>& mapTables) {
    m_flow = flow;                      // 20261111 ZJH 流程副本
    m_strPrimary = strPrimaryCamera;    // 20261111 ZJH 主相机名
    m_nCameras = nCameraCount;          // 20261111 ZJH 相机总数
    m_mapTables = mapTables;            // 20261111 ZJH 表
    m_mapOrigins.clear();               // 20261111 ZJH 重算每个节点的来源
    for (const FlowNode& n : m_flow.nodes) m_mapOrigins.insert(n.strName, calibOriginOf(m_flow, n.strName, m_strPrimary));
}

// 20261111 ZJH 这台相机的标定表
const CalibTable* CalibSet::tableOf(const QString& strCameraKey) const {
    const auto it = m_mapTables.constFind(strCameraKey);   // 20261111 ZJH 查
    return it == m_mapTables.constEnd() ? nullptr : it.value().get();   // 20261111 ZJH 没有返回空
}

// 20261111 ZJH 节点的标定绑定
abi::CalibBinding CalibSet::bindingOf(const QString& strNode) const {
    abi::CalibBinding b;   // 20261111 ZJH 结果
    const CalibOrigin origin = m_mapOrigins.value(strNode);   // 20261111 ZJH 来源（节点不在流程里 = 空 = 主相机）
    // 20261111 ZJH 单相机工位（相机总数 < 2，含旧调用方没给相机表）：只有一份标定，所有节点都用它——与 P4 之前的行为逐位相同；图像源 camera 参数写了名字也不当成「另一台」
    const QStringList lstCam = m_nCameras < 2 ? QStringList{QString()} : origin.cameras();   // 20261111 ZJH 涉及的相机键
    auto fnName = [this](const QString& strKey) { return strKey.isEmpty() ? m_strPrimary : strKey; };   // 20261111 ZJH 相机键转显示名
    if (lstCam.size() > 1) {   // 20261111 ZJH 输入来自几台不同相机：不给标定，说明怎么接
        QStringList lstNames;   // 20261111 ZJH 相机名
        for (const QString& strKey : lstCam) lstNames << fnName(strKey);
        b.strWhy = QCoreApplication::translate("CalibSet", "这个节点的输入来自 %1 台不同相机（%2）：先各自换算成毫米再合并，不能把不同相机的像素放进同一个换算")
                       .arg(lstCam.size()).arg(lstNames.join(QCoreApplication::translate("CalibSet", "、")));
        return b;   // 20261111 ZJH 交回
    }
    QStringList lstRect;   // 20261111 ZJH 路径上经过的校正节点（去重，空串 = 没经过）
    for (const CalibOrigin::Path& p : origin.vecPaths) if (!lstRect.contains(p.strRectify)) lstRect << p.strRectify;
    if (lstRect.size() > 1) {   // 20261111 ZJH 一路经过几何校正、一路没有（或经过不同的校正节点）
        b.strWhy = QCoreApplication::translate("CalibSet", "这个节点的输入一路经过几何校正、另一路没有（或经过不同的几何校正节点）：校正图与原图的坐标不是一套，不能放进同一个换算");
        return b;   // 20261111 ZJH 交回
    }
    const QString strKey = lstCam.value(0);   // 20261111 ZJH 相机键（没有来源 = 主相机）
    b.strCamera = fnName(strKey);             // 20261111 ZJH 相机名
    b.strRectifyNode = lstRect.value(0);      // 20261111 ZJH 经过的校正节点（空 = 没经过）
    b.pCalib = tableOf(strKey);               // 20261111 ZJH 这台相机的标定
    if (!b.pCalib && m_nCameras >= 2) {       // 20261111 ZJH 多相机工位里这一路没标定：明确说，不借用别的路
        b.strWhy = QCoreApplication::translate("CalibSet", "这一路（相机 %1）没有标定：请给这台相机做一次标定；不会借用别的相机的标定").arg(b.strCamera);
    }
    return b;   // 20261111 ZJH 交回
}

}   // namespace quartz::vision
