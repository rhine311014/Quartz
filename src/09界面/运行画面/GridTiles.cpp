#include "GridTiles.h"
#include "AsmDashboardRows.h"     // 20261026 ZJH asmGridShowsStation（装配工位、记录工位不摆格子）
#include "AssemblyDef.h"          // 20261026 ZJH P2-e2b：装配定义（拍照位置表：位置 → 相机、用途、点号、Mark 节点）
#include "AsmTypes.h"             // 20261026 ZJH P2-e2b：roleText（用途文字）
#include "Station.h"              // 20261026 ZJH P2-e2b：isAssemblyStation / kAssemblyKey
#include <QCoreApplication>       // 20261026 ZJH P2-e2b：标题文案翻译
#include "DisplayPack.h"          // 20261026 ZJH 拆图元要拷一份显示包
#include "ImageBinding.h"         // 20261026 ZJH imageCamerasOf（节点 → 读的相机，与工具副标题同一个判法）
#include "NodeImageViews.h"       // 20261111 ZJH baseSourceNode（多图像源工位：节点所属那一路）
#include "Logger.h"               // 20261026 ZJH 评审 m6：格子键撞名记一笔
#include "NodeRefs.h"             // 20261026 ZJH 评审 I4：referencedTargets（不读图的节点跟它引用的节点走）
#include "ToolRegistry.h"         // 20261026 ZJH 同上：槽规格
#include <QSet>
#include <functional>
#include "Solution.h"
#include "StationFrameSource.h"   // 20261026 ZJH stationTriggerCameras（工位一次触发的相机表，与运行时凑组同一个口径）
#include <memory>

namespace quartz::ui {

namespace {

// 20261026 ZJH P2-e2b 合格格里来了这个位置工位的一帧时的标题：「装配工位 · 相机 · 位置（用途 点号 · Mark 节点）· 触发」——这一帧是哪个位置、看哪个 Mark
QString frameTitle(const QString& strAsm, const QString& strCam, const assembly::AsmPosition& pos, const QString& strTrig) {
    QString strWhat;   // 20261026 ZJH 括号里那一段
    // 20261026 ZJH P2-g3（裁定 P2g-8）：设了「看哪个 Mark」就写它，不再拿 Mark 节点名当看哪个（20261027 ZJH 评审次要 5：各用途原来的写法照留）
    const QString strMark = pos.strLookAt.isEmpty() ? pos.strMarkNode : QCoreApplication::translate("GridTiles", "看 %1").arg(pos.strLookAt);
    if (pos.eRole == assembly::AsmRole::Calib) {   // 20261026 ZJH 标定点不配对（没有点号）
        strWhat = QStringLiteral("%1 · %2").arg(assembly::roleText(pos.eRole), strMark);   // i18n: skip（分隔符；用途文字本身已翻）
    } else if (pos.eRole == assembly::AsmRole::Part) {   // 20261026 ZJH 评审 M9：料的点号是第几个料 Mark（同主干「Mark2」的写法）
        strWhat = QStringLiteral("%1 Mark%2 · %3").arg(assembly::roleText(pos.eRole), QString::number(pos.nPoint), strMark);   // i18n: skip（分隔符）
    } else {                                       // 20261026 ZJH 目标 / 对象写点号
        strWhat = QStringLiteral("%1 %2 · %3").arg(assembly::roleText(pos.eRole), QString::number(pos.nPoint), strMark);   // i18n: skip（分隔符）
    }
    QString strTitle = QCoreApplication::translate("GridTiles", "%1 · %2 · %3（%4）").arg(strAsm, strCam, pos.strName, strWhat);   // 20261026 ZJH 一次多参
    if (!strTrig.isEmpty()) strTitle += QStringLiteral(" · ") + strTrig;   // i18n: skip（分隔符）
    return strTitle;   // 20261026 ZJH 交回
}

}   // namespace

// 20261031 ZJH 按方案排运行画面的网格格子：装配位置工位按相机合格，多相机工位每台一格
QVector<GridTile> planGridTiles(const vision::Solution& sol, const std::function<QString(const vision::StationDef&)>& fnTrigger) {
    QVector<GridTile> vecTiles;   // 20261026 ZJH 交出去的格子（方案顺序）
    QSet<QString> setUsed;        // 20261026 ZJH 评审 m6：用掉的格子键（先放进全部工位名：副格键「工位 · 相机」不能撞上别的工位）
    for (const vision::StationDef& st : sol.stations) setUsed.insert(st.strName);  // 20261031 ZJH 先登记全部工位名
    // 20261026 ZJH P2-e2b 第一遍：本机装配工位的位置工位按相机合格
    QHash<QString, QString> mapKeyOf;    // 20261026 ZJH 位置工位 → 它那一格的键
    QHash<QString, GridTile> mapMerged;  // 20261026 ZJH 键 → 那一格
    // 20261031 ZJH 遍历全部工位，找本机的装配工位
    for (const vision::StationDef& st : sol.stations) {
        if (st.strExecutor != QStringLiteral("local") || !vision::isAssemblyStation(st)) continue;   // 20261026 ZJH 只看本机的装配工位
        assembly::AssemblyDef def;   // 20261026 ZJH 它的装配定义
        if (!assembly::AssemblyDef::fromJson(st.extra.value(QLatin1String(vision::kAssemblyKey)).toObject(), &def, nullptr)) continue;   // 20261026 ZJH 读不出：位置工位照旧各占一格
        QStringList lstCamOrder;                                    // 20261026 ZJH 相机先后（位置表顺序）
        QHash<QString, QVector<assembly::AsmPosition>> mapByCam;    // 20261026 ZJH 相机 → 它的几个位置
        // 20261031 ZJH 遍历它的拍照位置，按相机分组
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            const vision::StationDef* pPos = sol.station(pos.strStation);   // 20261026 ZJH 位置工位
            // 20261026 ZJH 没有 / 不在本机 / 不摆 / 已归别处的跳过
            if (!pPos || pPos->strExecutor != QStringLiteral("local") || !asmGridShowsStation(*pPos) || mapKeyOf.contains(pos.strStation)) continue;
            const QString strOwner = vision::assemblyOwnerOf(*pPos);   // 20261026 ZJH 评审 M7：位置工位说它归哪个装配工位
            if (!strOwner.isEmpty() && strOwner != st.strName) continue;   // 20261026 ZJH 归别的装配工位（定义旧了 / 手改过）：不并进来
            if (!mapByCam.contains(pos.strCamera)) lstCamOrder << pos.strCamera;   // 20261026 ZJH 头一回见这台
            mapByCam[pos.strCamera].push_back(pos);                                // 20261026 ZJH 归它
        }
        // 20261026 ZJH 每台相机一格
        for (const QString& strCam : lstCamOrder) {
            const QVector<assembly::AsmPosition> vecPos = mapByCam.value(strCam);   // 20261026 ZJH 这台的几个位置
            qsizetype nKey = 0;   // 20261026 ZJH 键：第一个不是标定点的位置（只有标定点 → 第一个标定点）
            // 20261031 ZJH 找键：第一个不是标定点的位置
            for (qsizetype i = 0; i < vecPos.size(); ++i) {
                if (vecPos.at(i).eRole != assembly::AsmRole::Calib) {               // 20261031 ZJH 不是标定点
                    nKey = i;   // 20261026 ZJH 找到了
                    break;      // 20261026 ZJH 第一个就够
                }
            }
            const assembly::AsmPosition& posKey = vecPos.at(nKey);   // 20261026 ZJH 键那个位置
            GridTile tile;                                        // 20261026 ZJH 这一格
            tile.strKey = posKey.strStation;                      // 20261026 ZJH 键 = 那个位置工位
            tile.strStation = posKey.strStation;                  // 20261026 ZJH 还没来帧时点它选它
            if (fnTrigger) tile.strHeader = fnTrigger(*sol.station(posKey.strStation));   // 20261026 ZJH 位置工位的触发（同一台相机的跟装配同步，一样）
            QStringList lstNames;   // 20261026 ZJH 标题里列的位置：标定点不列（只有标定点时列它）
            // 20261031 ZJH 这台的每个位置：记别名、标题与归属
            for (const assembly::AsmPosition& pos : vecPos) {
                if (pos.strStation != tile.strKey) tile.lstAlias << pos.strStation;   // 20261026 ZJH 别名
                if (pos.eRole != assembly::AsmRole::Calib || posKey.eRole == assembly::AsmRole::Calib) lstNames << pos.strName;   // 20261026 ZJH 列进标题
                tile.mapFrameTitle.insert(pos.strStation, frameTitle(st.strName, strCam, pos, tile.strHeader));   // 20261026 ZJH 来了它那一帧时的标题
                mapKeyOf.insert(pos.strStation, tile.strKey);   // 20261026 ZJH 归这一格
            }
            tile.strTitle = QStringLiteral("%1 · %2 · %3").arg(st.strName, strCam, lstNames.join(QCoreApplication::translate("GridTiles", "、")));   // 20261026 ZJH 还没来帧时的标题   i18n: skip（分隔符）
            if (!tile.strHeader.isEmpty()) tile.strTitle += QStringLiteral(" · ") + tile.strHeader;   // i18n: skip（分隔符）
            mapMerged.insert(tile.strKey, tile);   // 20261026 ZJH 记下
        }
    }
    // 20261026 ZJH 逐个工位：本机执行、有图的才摆
    for (const vision::StationDef& st : sol.stations) {
        if (st.strExecutor != QStringLiteral("local")) continue;   // 20261026 ZJH 从机工位不在本机画
        if (!asmGridShowsStation(st)) continue;                     // 20261026 ZJH 装配工位（节拍帧）、记录工位（同相机的重复图）不占格
        // 20261026 ZJH P2-e2b 合格了的位置工位：键那个摆合格格（在它在方案里的位置），其余不摆
        const auto itKey = mapKeyOf.constFind(st.strName);
        if (itKey != mapKeyOf.constEnd()) {  // 20261031 ZJH 是合过格的位置工位
            if (itKey.value() == st.strName) vecTiles.push_back(mapMerged.value(st.strName));   // 20261026 ZJH 键：合格格
            continue;   // 20261026 ZJH 别名：不单摆
        }
        const QString strTrig = fnTrigger ? fnTrigger(st) : QString();   // 20261026 ZJH 触发方式的文字
        const QStringList lstCams = vision::stationTriggerCameras(st);   // 20261026 ZJH 一次触发的相机表
        // 20261111 ZJH 文件 / 文件夹多图像源工位：每一路一格（第一格键 = 工位名、画主帧，标题写第一路图像源名；其余键「工位 · 节点名」，相机字段放那一路的帧标签）
        const QStringList lstRoutes = vision::imageSourceRoutesOf(st);   // 20261111 ZJH 各路图像源节点名（单源 / 相机来源为空）
        if (!lstRoutes.isEmpty()) {
            vecTiles.push_back(GridTile{st.strName, st.strName, QString(), lstRoutes.first() + QStringLiteral(" · ") + strTrig});   // i18n: skip（分隔符）；20261111 ZJH 第一格
            // 20261111 ZJH 第二路起各一格
            for (qsizetype i = 1; i < lstRoutes.size(); ++i) {
                const QString strKey = st.strName + QStringLiteral(" · ") + lstRoutes.at(i);   // i18n: skip（分隔符）；20261111 ZJH 副格键「工位 · 节点名」
                if (setUsed.contains(strKey)) {   // 20261111 ZJH 撞名（真有工位叫这个）：这一路不单摆格子，记一笔
                    QZ_LOGW("GridTiles", QStringLiteral("格子键「%1」与已有的工位 / 格子重名，图像源 %2 不单摆格子").arg(strKey, lstRoutes.at(i)));   // 20261111 ZJH 记警告：格子键撞名
                    continue;
                }
                setUsed.insert(strKey);   // 20261111 ZJH 用掉
                vecTiles.push_back(GridTile{strKey, st.strName, vision::routeFrameTag(lstRoutes.at(i)), strTrig});   // 20261111 ZJH 键、工位、路标签、标题（位置初始化：同头文件字段顺序）
            }
            continue;   // 20261111 ZJH 这个工位摆完了
        }
        // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的读盘路：相机格后面各追加一格（单相机工位也要摆）；非混合工位为空表，下面各支与从前一字不差
        const QStringList lstDisk = vision::diskRoutesOfCameraStation(st);   // 20261111 ZJH 读盘路节点名（流程顺序）
        // 20261102 ZJH 单相机（或文件来源）工位：一格，键 = 工位名（老方案、老用例、冻结 / 弹窗照旧）
        if (lstCams.size() < 2 && lstDisk.isEmpty()) {
            vecTiles.push_back(GridTile{st.strName, st.strName, QString(), strTrig});  // 20261031 ZJH 一格：键与工位都是工位名、画主帧、标题条后段写触发方式
            continue;
        }
        // 20261026 ZJH 多相机：第一格键仍是工位名、画主帧，标题里写上是哪台
        // 20261111 ZJH 单相机 + 读盘路：第一格标题照单相机那样只写触发方式（不写相机名）
        vecTiles.push_back(GridTile{st.strName, st.strName, QString(), lstCams.size() < 2 ? strTrig : lstCams.first() + QStringLiteral(" · ") + strTrig});   // i18n: skip（分隔符）
        // 20261026 ZJH 第二台起各一格，键「工位 · 相机」
        for (qsizetype i = 1; i < lstCams.size(); ++i) {
            const QString strKey = st.strName + QStringLiteral(" · ") + lstCams.at(i);   // i18n: skip（分隔符）
            if (setUsed.contains(strKey)) {   // 20261026 ZJH 撞名（真有工位叫这个）：这台不单摆格子，记一笔（它的图元照旧不画在第一格）
                QZ_LOGW("GridTiles", QStringLiteral("格子键「%1」与已有的工位 / 格子重名，相机 %2 不单摆格子").arg(strKey, lstCams.at(i)));  // 20261031 ZJH 记警告：格子键撞名
                continue;
            }
            setUsed.insert(strKey);   // 20261026 ZJH 用掉
            vecTiles.push_back(GridTile{strKey, st.strName, lstCams.at(i), strTrig});   // 20261026 ZJH 键、工位、相机、标题（位置初始化：同头文件字段顺序）
        }
        // 20261111 ZJH 读盘路各一格，排在相机格后面：键「工位 · 节点名」，相机字段放路标签（recordViewForTile 按它从同组帧里找读盘外壳）
        for (const QString& strDiskNode : lstDisk) {   // 20261111 ZJH 按流程顺序逐条读盘路
            const QString strKey = st.strName + QStringLiteral(" · ") + strDiskNode;   // i18n: skip（分隔符）；20261111 ZJH 格子键
            if (setUsed.contains(strKey)) {   // 20261111 ZJH 撞名（真有工位 / 相机叫这个）：这一路不单摆格子，记一笔
                QZ_LOGW("GridTiles", QStringLiteral("格子键「%1」与已有的工位 / 格子重名，读盘图像源 %2 不单摆格子").arg(strKey, strDiskNode));   // 20261111 ZJH 记警告：格子键撞名
                continue;
            }
            setUsed.insert(strKey);   // 20261111 ZJH 用掉
            GridTile tileDisk{strKey, st.strName, vision::routeFrameTag(strDiskNode), QCoreApplication::translate("GridTiles", "读盘") + (strTrig.isEmpty() ? QString() : QStringLiteral(" · ") + strTrig)};   // 20261111 ZJH 键、工位、路标签、标题后段（弹窗标题 = 键 · 后段；位置初始化：同头文件字段顺序）  i18n: skip（分隔符）
            // 20261111 ZJH 整句：「工位 · 读盘 · <camera 参数> · 节点名 · 触发」；camera 参数为空退到「工位 · 读盘 · 节点名 · 触发」
            tileDisk.strTitle = st.strName + QStringLiteral(" · ") + diskRouteLabel(st, strDiskNode) + (strTrig.isEmpty() ? QString() : QStringLiteral(" · ") + strTrig);   // i18n: skip（分隔符）
            vecTiles.push_back(tileDisk);   // 20261111 ZJH 摆上
        }
    }
    return vecTiles;   // 20261026 ZJH 交回
}

// 20261031 ZJH 节点到图元该画在哪台相机：读图的看读哪台，不读图的跟它引用的节点走
QHash<QString, QString> overlayCameraOf(const vision::StationDef& st, const vision::ToolRegistry& registry) {
    const QStringList lstCams = vision::stationTriggerCameras(st);   // 20261026 ZJH 一次触发的相机表
    if (lstCams.size() < 2) return {};   // 20261026 ZJH 单相机工位：不拆
    const QHash<QString, QStringList> mapCams = imageCamerasOf(st.flow, registry, lstCams);   // 20261026 ZJH 节点 → 读的几台（按先后）
    QHash<QString, QString> mapNodeCam;   // 20261026 ZJH 节点 → 图元画在哪台
    // 20261026 ZJH 读两台的（两图测量）画在第一台那格：它的坐标按第一张图（imageFrom）算
    for (auto it = mapCams.constBegin(); it != mapCams.constEnd(); ++it) {
        if (!it.value().isEmpty()) mapNodeCam.insert(it.key(), it.value().first());   // 20261026 ZJH 第一台
    }
    // 20261026 ZJH 评审 I4 第二遍：不读图的节点（几何计算、位置修正、像素转物理、拟合点、判定…）跟它引用的节点走——它的图元按取数那台的坐标画；
    // 引用的节点也没有相机就再往上找；都找不到 = 画在第一格。记忆 + 栈上集合判环
    QHash<QString, const vision::FlowNode*> mapNodes;   // 20261026 ZJH 名字 → 节点
    for (const vision::FlowNode& n : st.flow.nodes) mapNodes.insert(n.strName, &n);  // 20261031 ZJH 按名字登记每个节点
    QHash<QString, QString> mapMemo;   // 20261026 ZJH 第二遍算过的
    QSet<QString> setOnStack;          // 20261026 ZJH 正在算的
    // 20261031 ZJH 递归找某节点该跟哪台相机：先查读图表、再查记忆、再沿引用往上找
    std::function<QString(const QString&)> fnInherit = [&](const QString& strNode) -> QString {
        const auto itDirect = mapNodeCam.constFind(strNode);   // 20261026 ZJH 第一遍就有（读图的）
        if (itDirect != mapNodeCam.cend()) return itDirect.value();         // 20261031 ZJH 读图的：直接交回
        const auto itMemo = mapMemo.constFind(strNode);        // 20261026 ZJH 算过
        if (itMemo != mapMemo.cend()) return itMemo.value();                // 20261031 ZJH 算过的：交回记下的
        const vision::FlowNode* pNode = mapNodes.value(strNode, nullptr);   // 20261026 ZJH 这个节点
        if (!pNode || setOnStack.contains(strNode)) return QString();      // 20261026 ZJH 不在流程里 / 成环
        setOnStack.insert(strNode);   // 20261026 ZJH 进栈
        QString strCam;               // 20261026 ZJH 继承来的相机
        // 20261031 ZJH 沿它引用的节点逐个找
        for (const vision::NodeRefHit& hit : vision::referencedTargets(pNode->strType, pNode->params, registry.paramSpecs(pNode->strType))) {
            strCam = fnInherit(hit.target.strNode);   // 20261026 ZJH 按槽位先后：第一个有相机的
            if (!strCam.isEmpty()) break;             // 20261031 ZJH 找到一台就停
        }
        setOnStack.remove(strNode);       // 20261026 ZJH 出栈
        mapMemo.insert(strNode, strCam);  // 20261026 ZJH 记下
        return strCam;                    // 20261026 ZJH 交回
    };
    QHash<QString, QString> mapOut = mapNodeCam;   // 20261026 ZJH 交出去的（第一遍 + 继承来的）
    // 20261031 ZJH 补上不读图的节点
    for (const vision::FlowNode& n : st.flow.nodes) {
        if (mapNodeCam.contains(n.strName)) continue;            // 20261026 ZJH 读图的已经有了
        const QString strCam = fnInherit(n.strName);            // 20261026 ZJH 跟引用的走
        if (!strCam.isEmpty()) mapOut.insert(n.strName, strCam);  // 20261031 ZJH 找到才登记，没有的画在第一格
    }
    return mapOut;   // 20261026 ZJH 交回
}

// 20261111 ZJH 混合工位里读盘路的名字：「读盘 · <图像源 camera 参数> · 节点名」，camera 参数为空时「读盘 · 节点名」（网格格子标题、历史面板角标同一个写法）
QString diskRouteLabel(const vision::StationDef& st, const QString& strNode) {
    const vision::FlowNode* pNode = st.flow.node(strNode);   // 20261111 ZJH 读盘图像源节点（为读它的 camera 参数）
    // 20261111 ZJH 这些盘上的图是哪台相机拍的（与标定同一个字段）：写进名字，免得和那台相机的实时格重名；空就不写
    const QString strCamera = pNode ? pNode->params.value(QStringLiteral("camera")).toString().trimmed() : QString();
    const QString strWord = QCoreApplication::translate("GridTiles", "读盘");   // 20261111 ZJH 「读盘」字样（这一路画的是盘上的图）
    return strWord + (strCamera.isEmpty() ? QString() : QStringLiteral(" · ") + strCamera) + QStringLiteral(" · ") + strNode;   // i18n: skip（分隔符）
}

// 20261111 ZJH 一个工位的几格各画哪个「相机」：相机工位原样（stationTriggerCameras）；文件 / 文件夹多源工位 = 各路的帧标签（流程顺序）；其余空表
QStringList tileRoutesOf(const vision::StationDef& st) {
    QStringList lstCams = vision::stationTriggerCameras(st);   // 20261111 ZJH 一次触发的相机表
    if (!lstCams.isEmpty()) {   // 20261111 ZJH 相机工位
        // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：相机表后面接各读盘路的帧标签（与 planGridTiles 摆格同序）；非混合工位为空表，原样交回（与原来各处直接调 stationTriggerCameras 一字不差）
        for (const QString& strDiskNode : vision::diskRoutesOfCameraStation(st)) lstCams << vision::routeFrameTag(strDiskNode);   // 20261111 ZJH 追加读盘路标签
        return lstCams;   // 20261111 ZJH 交回
    }
    QStringList lstTags;   // 20261111 ZJH 各路的帧标签
    for (const QString& strNode : vision::imageSourceRoutesOf(st)) lstTags << vision::routeFrameTag(strNode);   // 20261111 ZJH 多源工位：每一路一个标签，单源 / 其余为空表
    return lstTags;   // 20261111 ZJH 交回
}

// 20261111 ZJH 节点 → 图元画在哪一格：相机工位原样走 overlayCameraOf；文件 / 文件夹多源工位按节点所属那一路（baseSourceNode 沿连线往上游找图像源）
QHash<QString, QString> overlayRouteOf(const vision::StationDef& st, const vision::ToolRegistry& registry) {
    const QStringList lstRoutes = vision::imageSourceRoutesOf(st);   // 20261111 ZJH 多源工位的各路图像源
    if (lstRoutes.isEmpty()) {   // 20261111 ZJH 不是多源工位：相机表照旧（单源 / 单相机交空表）
        QHash<QString, QString> mapCam = overlayCameraOf(st, registry);   // 20261111 ZJH 相机路的节点 → 相机
        // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：挂在读盘图像源下面的节点（连线上游最近的图像源）改记它的路标签，相机路的节点不动——图元只画在本路那一格
        const QStringList lstDisk = vision::diskRoutesOfCameraStation(st);   // 20261111 ZJH 读盘路（非混合工位为空表：整段不走，行为与从前一致）
        if (lstDisk.isEmpty()) return mapCam;   // 20261111 ZJH 不是混合工位：原样交回
        for (const vision::FlowNode& node : st.flow.nodes) {   // 20261111 ZJH 逐个节点找它挂在哪个图像源下面
            const QString strSrc = baseSourceNode(st.flow, node.strName);   // 20261111 ZJH 这个节点所属那一路的图像源名（没有图像源 = 空）
            if (lstDisk.contains(strSrc)) mapCam.insert(node.strName, vision::routeFrameTag(strSrc));   // 20261111 ZJH 属读盘路：盖过相机表里的记录
        }
        return mapCam;   // 20261111 ZJH 交回
    }
    QHash<QString, QString> mapNodeRoute;   // 20261111 ZJH 节点 → 它所属那一路的帧标签
    for (const vision::FlowNode& node : st.flow.nodes) {   // 20261111 ZJH 逐个节点找它挂在哪个图像源下面
        const QString strSrc = baseSourceNode(st.flow, node.strName);   // 20261111 ZJH 这个节点所属那一路的图像源名（没有图像源 = 空）
        if (lstRoutes.contains(strSrc)) mapNodeRoute.insert(node.strName, vision::routeFrameTag(strSrc));   // 20261111 ZJH 图像源在路里才收（停用的、相机来源的不收 = 画在第一格）
    }
    return mapNodeRoute;   // 20261111 ZJH 交回
}

// 20261031 ZJH 给某一格拆出它要画的那份记录：换成那台相机的帧，图元只留归这一格的
RecordView recordViewForTile(const RecordView& v, const GridTile& tile, const QStringList& lstCameras, const QHash<QString, QString>& mapNodeCam) {
    RecordView r = v;     // 20261026 ZJH 标量、判定、件号、计数原样
    r.vecPeers.clear();   // 20261026 ZJH 一格只画一张：同组的不往下带
    // 20261111 ZJH 多图像源工位（lstCameras 是路的帧标签）：每一格画自己那一路的帧。主帧是哪一路看记录的 strFrameCamera（空 / 不是路标签当第一路）——
    // 第一路这一轮没图时下一路顶替成主帧，所以第一格不一定是主帧；不是主帧的那一路从同组帧里找（显示出口缩过的优先，同相机分支）。找不到 = 没有这一路的图
    const bool bRoute = !lstCameras.isEmpty() && vision::isRouteFrameTag(lstCameras.first());   // 20261111 ZJH 路模式
    if (bRoute) {
        const QString strTarget = tile.strCamera.isEmpty() ? lstCameras.first() : tile.strCamera;   // 20261111 ZJH 这一格画哪一路（主格 = 第一路）
        const QString strMain = vision::isRouteFrameTag(v.strFrameCamera) ? v.strFrameCamera : lstCameras.first();   // 20261111 ZJH 主帧是哪一路
        if (strTarget != strMain) {   // 20261111 ZJH 这一格画的不是主帧那一路：主帧与它的缩图都不是它的
            r.pFrame.reset();      // 20261111 ZJH 主帧不是这一路的：先放掉，下面从同组帧里找
            r.pReduced.reset();    // 20261111 ZJH 主帧的缩图同样不是这一路的
            bool bPeerFound = false;   // 20261111 ZJH 显示出口给过它的那张
            for (const RecordView::PeerImage& peer : v.vecPeers) {   // 20261111 ZJH 显示出口逐路缩过的
                if (peer.strCamera != strTarget) continue;   // 20261111 ZJH 不是这一路：看下一路
                r.pFrame = peer.pFrame;       // 20261111 ZJH 源帧（出口放掉了就是空）
                r.pReduced = peer.pReduced;   // 20261111 ZJH 缩图
                bPeerFound = true;   // 20261111 ZJH 找到了
                break;               // 20261111 ZJH 一路只有一张：不再往后找
            }
            if (!bPeerFound && v.pFrame) {   // 20261111 ZJH 没经过出口：从主帧的同组帧里找
                for (const abi::FramePtr& pPeer : v.pFrame->vecPeers) {
                    if (pPeer && pPeer->strCamera == strTarget) {   // 20261111 ZJH 是这一路的帧
                        r.pFrame = pPeer;   // 20261111 ZJH 这一格画它
                        break;              // 20261111 ZJH 找到就停
                    }
                }
            }
        }
    }
    // 20261026 ZJH 副格：换成那台相机的帧
    if (!bRoute && !tile.strCamera.isEmpty()) {
        r.pFrame.reset();     // 20261026 ZJH 主帧不是它的
        r.pReduced.reset();   // 20261026 ZJH 主帧的缩图也不是
        bool bFound = false;  // 20261026 ZJH 显示出口给过它的那张
        for (const RecordView::PeerImage& peer : v.vecPeers) {   // 20261026 ZJH 显示出口逐台缩过的
            if (peer.strCamera != tile.strCamera) continue;      // 20261031 ZJH 不是这台：看下一台
            r.pFrame = peer.pFrame;       // 20261026 ZJH 源帧（出口放掉了就是空）
            r.pReduced = peer.pReduced;   // 20261026 ZJH 缩图
            bFound = true;                // 20261031 ZJH 找到了
            break;
        }
        // 20261026 ZJH 没经过出口（出口关着、缩失败）：从主帧的同组帧里找
        if (!bFound && v.pFrame) {
            for (const abi::FramePtr& pPeer : v.pFrame->vecPeers) {  // 20261031 ZJH 在主帧的同组帧里找这台
                if (pPeer && pPeer->strCamera == tile.strCamera) {   // 20261031 ZJH 是这台的帧
                    r.pFrame = pPeer;   // 20261026 ZJH 那台的帧
                    break;
                }
            }
        }
    }
    // 20261026 ZJH 不拆图元：没有显示包；或没有节点表的第一格（单相机工位原样）。评审 m2：没有节点表的副格什么都不收（不把第一台坐标的图元叠到这台图上）
    if (!v.pDisplay || (mapNodeCam.isEmpty() && tile.strCamera.isEmpty())) return r;
    const QStringList lstOther = lstCameras.mid(1);      // 20261026 ZJH 画在副格的那几台
    auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 20261026 ZJH 拷一份（检查项、节点摘要原样；图元重挑）
    pPack->overlays.clear();  // 20261031 ZJH 清空图元，下面重挑
    // 20261026 ZJH 逐条图元：归这一格的留下
    for (const abi::OverlayItem& item : v.pDisplay->overlays) {
        const QString strNodeCam = mapNodeCam.value(item.strNode);   // 20261026 ZJH 这个节点的图元画在哪台（空 = 不读图）
        const bool bMine = tile.strCamera.isEmpty() ? !lstOther.contains(strNodeCam) : strNodeCam == tile.strCamera;   // 20261026 ZJH 主格收副格以外的
        if (bMine) pPack->overlays.push_back(item);                  // 20261031 ZJH 归这一格：留下
    }
    r.pDisplay = std::move(pPack);   // 20261026 ZJH 换上这一格的
    return r;   // 20261026 ZJH 交回
}

// 20261106 ZJH 现场简化 P3：位置工位名里的位置名（见头文件）
QString positionNameOf(const QString& strStation) {
    const qsizetype n = strStation.lastIndexOf(QChar(0x00B7));   // 20261106 ZJH 「·」（装配库起位置工位名用的分隔）
    return n >= 0 ? strStation.mid(n + 1) : strStation;
}

namespace {
// 20261106 ZJH 一组图元的外接框左上角（列、行）；没有带坐标的图元交回假
bool overlayTopLeft(const QVector<abi::OverlayItem>& vec, double* pCol, double* pRow) {
    bool bAny = false;   // 20261106 ZJH 见过带坐标的图元没有
    double dC = 0.0, dR = 0.0;
    const auto fnTake = [&](double c, double r) {
        if (!bAny || c < dC) dC = c;
        if (!bAny || r < dR) dR = r;
        bAny = true;
    };
    for (const abi::OverlayItem& it : vec) {
        if (it.kind == abi::OverlayKind::Circle) {   // 20261106 ZJH 圆：圆心减半径
            fnTake(it.dCol - it.dRadius, it.dRow - it.dRadius);
        } else {
            for (const QPointF& pt : it.pts) fnTake(pt.x(), pt.y());   // 20261106 ZJH 折线 / 矩形 / 文字：各点（x = 列、y = 行）
        }
    }
    *pCol = dC;
    *pRow = dR;
    return bAny;
}
// 20261106 ZJH 一个位置的图元连同它前面那行位置名追加进 pOut
void appendShot(QVector<abi::OverlayItem>* pOut, const QString& strStation, const QVector<abi::OverlayItem>& vec) {
    double dC = 0.0, dR = 0.0;   // 20261106 ZJH 位置名摆在哪
    if (overlayTopLeft(vec, &dC, &dR)) {
        abi::OverlayItem txt;    // 20261106 ZJH 位置名
        txt.kind = abi::OverlayKind::Text;
        txt.color = abi::OverlayColor::Info;
        txt.pts = {QPointF(dC, dR)};
        txt.strText = positionNameOf(strStation);
        pOut->push_back(txt);
    }
    *pOut += vec;   // 20261106 ZJH 图元本身
}
}   // namespace

// 20261106 ZJH 现场简化 P3：合成合格格这一帧要画的显示包（见头文件）
std::shared_ptr<const vision::DisplayPack> mergeTileShots(const QString& strStation, const std::shared_ptr<const vision::DisplayPack>& pOwn,
                                                          const QVector<QPair<QString, TileShot>>& vecOthers, qint64 nNowMs, qint64 nWindowMs) {
    if (!pOwn) return pOwn;   // 20261106 ZJH 这一条没带显示包（只更新计数）：照旧
    auto pPack = std::make_shared<vision::DisplayPack>(*pOwn);   // 20261106 ZJH 检查项、简报、判定照这一帧自己的
    pPack->overlays.clear();
    for (const auto& [strOther, shot] : vecOthers) {   // 20261106 ZJH 先画别的位置（新鲜的才画：太旧的件已经挪了）
        if (strOther == strStation || !shot.pDisplay || nNowMs - shot.nMs > nWindowMs) continue;
        appendShot(&pPack->overlays, strOther, shot.pDisplay->overlays);
    }
    appendShot(&pPack->overlays, strStation, pOwn->overlays);   // 20261106 ZJH 这一帧自己的压在最上
    return pPack;
}

}   // namespace quartz::ui
