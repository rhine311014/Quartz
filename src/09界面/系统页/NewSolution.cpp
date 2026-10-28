// 20261023 ZJH P2-a2 新建方案（见头文件）
#include "NewSolution.h"

#include "AsmCreate.h"   // assembly::createAssemblyStation / defaultAssemblyDef：对位行
#include "Audit.h"       // foundation::Audit / ScopedAuditMute：试搭不记，落盘成功记一条
#include "Paths.h"       // foundation::Paths::ensureDir：建流程目录
#include "RecipeDoc.h"   // vision::RecipeDoc / extractRecipe / flowDirOf / safeRecipeFileStem
#include "Station.h"     // vision::isAssemblyStation / assemblyOwnerOf：审计里列顶层工位

#include <QCoreApplication>     // 界面文字翻译
#include <QFile>                // 写不成时删掉刚写的流程文件
#include <QFileInfo>            // 已有文件不覆盖、配方目录要在
#include <QJsonObject>          // 模拟相机那一条
#include <QRegularExpression>   // 设备名（CON、NUL、COM1……）

namespace quartz::ui {

namespace {

// 20261023 ZJH 写原因、交回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261023 ZJH 写出原因
    return false;               // 20261023 ZJH 失败
}

// 20261023 ZJH 第 nRow 行（1 起）出错的说法
QString rowWhy(int nRow, const QString& strWhy) {
    return QCoreApplication::translate("NewSolution", "工位表第 %1 行：%2").arg(nRow).arg(strWhy);   // 20261023 ZJH 点名第几行
}

// 20261024 ZJH 评审 A-3：方案名就是流程文件名（flows/<方案名>.flow.json），也是配方按名找流程的键——只能拒、不能替换
// （替换了文件名与配方里记的流程名就对不上）。不许空、不许含 Windows 文件名里不许有的字符与控制字符（带 / \ 就能写出 flows 目录），
// 不许是设备名（老 Windows 把「CON.xxx」也当设备，所以看第一个点之前）。没问题交回空
QString flowNameProblem(const QString& strName) {
    if (strName.trimmed().isEmpty()) return QCoreApplication::translate("NewSolution", "方案名不能为空");   // 20261024 ZJH 空名：拒
    static const QString s_strBad = QStringLiteral("\\/:*?\"<>|");   // i18n: skip（Windows 文件名里不许有的字符）
    bool bBad = false;                                               // 20261024 ZJH 有没有不许的字符
    for (const QChar ch : strName) {                                 // 20261024 ZJH 逐字看
        if (ch.unicode() < 0x20 || s_strBad.contains(ch)) {          // 20261024 ZJH 控制字符或保留字符
            bBad = true;                                             // 20261024 ZJH 记下
            break;                                                   // 20261024 ZJH 一处就够
        }
    }
    static const QRegularExpression s_reDevice(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"));   // i18n: skip（Windows 设备名）
    const QString strBase = strName.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();                 // 20261024 ZJH 第一个点之前、不分大小写
    if (!bBad && !s_reDevice.match(strBase).hasMatch()) return QString();                                // 20261024 ZJH 都没有：能当文件名
    return QCoreApplication::translate("NewSolution", "方案名「%1」当不了文件名：不能含斜杠、冒号、星号、问号、引号、尖括号、竖线与控制字符，也不能是 CON、NUL、COM1 这类设备名")
        .arg(strName);   // 20261024 ZJH 点名哪个名字
}

// 20261024 ZJH 评审 A-2：审计「新建方案」改后一栏——第一个配方与顶层工位（装配工位生成的位置工位、卡槽不列）
QString newSolutionAuditText(const vision::Solution& sol, const QString& strRecipe) {
    QStringList lstStations;                          // 20261024 ZJH 顶层工位
    for (const vision::StationDef& st : sol.stations) {   // 20261024 ZJH 逐个工位
        if (!vision::assemblyOwnerOf(st).isEmpty()) continue;   // 20261024 ZJH 装配工位生成的：不列
        lstStations << st.strName + (vision::isAssemblyStation(st) ? QStringLiteral("（对位）") : QStringLiteral("（检测）"));   // i18n: skip（审计照旧中文）
    }
    return QStringLiteral("配方「%1」；工位：%2").arg(strRecipe, lstStations.join(QStringLiteral("、")));   // i18n: skip（审计照旧中文）
}

}  // namespace

QStringList cleanCameraNames(const QStringList& lstCameras) {
    QStringList lstOut;                         // 20261024 ZJH 结果
    for (const QString& strRaw : lstCameras) {  // 20261024 ZJH 逐个
        const QString strCam = strRaw.trimmed();                               // 20261024 ZJH 去首尾空白
        if (!strCam.isEmpty() && !lstOut.contains(strCam)) lstOut << strCam;   // 20261024 ZJH 空名、重复的不收
    }
    return lstOut;   // 20261024 ZJH 交回
}

QStringList splitCameraNames(const QString& strText, const QStringList& lstKnown) {
    const QString strWhole = strText.trimmed();                          // 20261026 ZJH 整格
    if (!strWhole.isEmpty() && lstKnown.contains(strWhole)) return {strWhole};   // 20261026 ZJH 评审 I4：正好是目录里的一个名字：不切
    static const QRegularExpression s_reSep(QStringLiteral("[、,，;；]"));   // 20261026 ZJH 分隔符（本程序起的相机名里没有）   // i18n: skip（分隔符）
    return cleanCameraNames(strText.split(s_reSep));                     // 20261026 ZJH 切开再清
}

QString newStationRowProblem(const NewStationRow& row) {
    // 20261024 ZJH P2-a3 评审 A-2：配方参数键是「工位/节点」，工位名带「/」就分不清哪段是工位（清孤儿参数、合成都按它切）
    // 20261024 ZJH P2-a5（设计 §2 P2a-13）：与内核同一口径（Solution::stationNameProblem：「/」之外文件名非法字符也拒）；空名照旧由 addStation 报
    const QString strName = row.strName.trimmed();   // 20261024 ZJH 去首尾空白再看
    if (!strName.isEmpty()) {
        if (const QString strWhy = vision::Solution::stationNameProblem(strName); !strWhy.isEmpty()) return strWhy;
    }
    // 20261024 ZJH 评审 A-5：检测行也要相机——没有相机的连续采集工位运行时一帧不出、也不报错
    if (cleanCameraNames(row.lstCameras).isEmpty()) return QCoreApplication::translate("NewSolution", "工位至少要一台相机");
    // 20261024 ZJH 评审 A-1：一个点要目标 + 对象两个位置，奇数个位置最后一个点缺对象（装配定义校验拒）——只收 2–16 的偶数。
    // 20261026 ZJH P2-g4：1 个 = 上料定位（一行目标+对象：固定相机一次拍，目标是设好的基准）
    if (row.bAlign && row.nPositions != 1 && (row.nPositions < 2 || row.nPositions > 16 || row.nPositions % 2 != 0)) {
        return QCoreApplication::translate("NewSolution", "拍照位置数要是 1（上料定位）或 2–16 的偶数（一个点 = 目标 + 对象两个位置；现在 %1）").arg(row.nPositions);
    }
    return QString();   // 20261024 ZJH 没问题（名字由 addStation / createAssemblyStation 查）
}

assembly::AssemblyDef newAlignDef(int nPositions, const QStringList& lstCameras) {
    // 20261024 ZJH 评审 A-6：运动输出一律模拟——新方案 / 新工位没有现成的通道可指，传通道名会写出指着不存在通道的 PLC 输出（装配期才报）
    assembly::AssemblyDef def = assembly::defaultAssemblyDef(lstCameras, QStringList());
    def.vecPositions = newAlignPositions(nPositions, lstCameras);   // 20261023 ZJH 换成这一行的拍照位置表
    if (nPositions == 1) {   // 20261026 ZJH P2-g4 上料定位：开环、不复检（同向导「上料定位」芯片）
        def.sections.bLoop = false;
        def.sections.bRecheck = false;
    }
    assembly::addMissingCalibPoints(&def);   // 20261026 ZJH P2-f2a（裁定 P2f2-1）：每台相机一个标定点（标定不借产品 Mark）
    return def;   // 20261024 ZJH 交回
}

QVector<assembly::AsmPosition> newAlignPositions(int nPositions, const QStringList& lstCameras) {
    QVector<assembly::AsmPosition> vec;    // 20261023 ZJH 结果
    if (lstCameras.isEmpty()) return vec;  // 20261023 ZJH 没相机：没法分，交回空（buildNewSolution 先拦了）
    if (nPositions == 1) {   // 20261026 ZJH P2-g4 上料定位：一行目标+对象（第一台相机、点 1）
        assembly::AsmPosition p;
        p.strName = QStringLiteral("上料1");   // i18n: skip（位置名是数据）
        p.strCamera = lstCameras.first();
        p.eRole = assembly::AsmRole::TargetRef;
        p.nPoint = 1;
        vec << p;
        return vec;
    }
    for (int k = 0; k < nPositions; ++k) {   // 20261023 ZJH 第 k 个位置（0 起）
        assembly::AsmPosition p;                       // 20261023 ZJH 这一行
        p.nPoint = k / 2 + 1;                          // 20261023 ZJH 两个位置一个点
        const bool bTarget = (k % 2 == 0);             // 20261023 ZJH 偶数目标、奇数对象
        p.eRole = bTarget ? assembly::AsmRole::Target : assembly::AsmRole::Object;   // 20261023 ZJH 用途
        p.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p.nPoint);   // i18n: skip（位置名是数据：位置工位名由它派生，同 defaultAssemblyDef）
        p.strCamera = lstCameras.at((p.nPoint - 1) % lstCameras.size());   // 20261023 ZJH 相机按点轮流
        vec << p;                                      // 20261023 ZJH 收下
    }
    return vec;   // 20261023 ZJH 交回
}

bool buildNewSolution(const NewSolutionSpec& spec, const QJsonObject& oCameraCatalog, vision::Solution* pOut, QString* pErr) {
    foundation::ScopedAuditMute mute;   // 20261024 ZJH 评审 A-2：试搭不记审计（拒了不留假记录；落盘成功由 writeNewSolution 记一条「新建方案」）
    const QString strSol = spec.strSolution.trimmed();   // 20261023 ZJH 方案名（= 流程名）
    if (const QString strWhy = flowNameProblem(strSol); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH 空或当不了文件名：拒
    if (spec.strRecipe.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("NewSolution", "第一个配方名不能为空"));   // 20261023 ZJH 没配方名：拒
    if (spec.vecRows.isEmpty()) return fail(pErr, QCoreApplication::translate("NewSolution", "工位表是空的：至少一个工位"));   // 20261023 ZJH 一个工位都没有：拒
    vision::Solution sol = vision::Solution::makeEmpty(strSol);   // 20261023 ZJH 从空方案搭起
    // 20261023 ZJH 相机先进方案（装配工位要求拍照位置的相机在 cameras 段里）：目录里有的连品牌 / 序列号抄；没有的记成模拟相机（品牌 Sim，同内建示例线，没有现场也能先跑）
    for (const NewStationRow& row : spec.vecRows) {                       // 20261023 ZJH 逐行
        for (const QString& strCam : cleanCameraNames(row.lstCameras)) {  // 20261023 ZJH 这一行的相机（已去空白、去重）
            if (sol.cameras.contains(strCam)) continue;                   // 20261023 ZJH 前面的行收过：跳过
            sol.cameras.insert(strCam, oCameraCatalog.contains(strCam) ? oCameraCatalog.value(strCam)   // 20261023 ZJH 目录里有：抄
                                                                       : QJsonValue(QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}}));   // 20261023 ZJH 没有：模拟相机
        }
    }
    for (int i = 0; i < spec.vecRows.size(); ++i) {   // 20261023 ZJH 逐行
        const NewStationRow& row = spec.vecRows.at(i);              // 20261023 ZJH 第 i 行
        const QStringList lstCams = cleanCameraNames(row.lstCameras);   // 20261024 ZJH 这一行的相机
        QString strErr;                                                 // 20261023 ZJH 这一行的拒绝原因
        if (const QString strWhy = newStationRowProblem(row); !strWhy.isEmpty()) return fail(pErr, rowWhy(i + 1, strWhy));   // 20261024 ZJH 没相机、位置数不对：点名第几行
        if (row.bAlign) {   // 20261023 ZJH 对位行：装配工位（位置工位、主干、卡槽一起生成）
            const assembly::AssemblyDef def = newAlignDef(row.nPositions, lstCams);   // 20261024 ZJH 缺省定义 + 这一行的拍照位置表（运动输出模拟）
            if (!assembly::createAssemblyStation(&sol, row.strName, def, nullptr, &strErr)) return fail(pErr, rowWhy(i + 1, strErr));   // 20261023 ZJH 拒了：点名第几行
        } else {   // 20261023 ZJH 检测行
            if (!sol.addStation(vision::Solution::makeInspectionStation(row.strName, lstCams), -1, &strErr)) return fail(pErr, rowWhy(i + 1, strErr));   // 20261023 ZJH 拒了：点名第几行
        }
    }
    // 20261024 ZJH 评审 A-5：整表终检——检测行排在对位行之前时，createAssemblyStation 不查相机绑定，共用相机的触发冲突要到装配期才报；
    // 新方案从空搭起，有问题就是这张表带进来的（触发工位的问题 addStation / createAssemblyStation 各自按身份键查过，不重查）
    if (const QString strWhy = sol.bindingProblem(); !strWhy.isEmpty()) {
        return fail(pErr, QCoreApplication::translate("NewSolution", "工位表里有冲突：%1").arg(strWhy));   // 20261024 ZJH 共用相机触发方式不同这类
    }
    sol.clearDirty();        // 20261023 ZJH 新搭的：还没有「没存的改动」（落盘由 writeNewSolution）
    if (pOut) *pOut = sol;   // 20261023 ZJH 交回
    return true;             // 20261023 ZJH 成功
}

bool writeNewSolution(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, QString* pRecipePath, QString* pErr) {
    // 20261024 ZJH 配方用自己的原子写（带 .bak，同另存为）
    const RecipeSaveFn fnSave = [](const vision::RecipeDoc& doc, const QString& strPath, QString* pSaveErr) { return doc.save(strPath, pSaveErr); };
    return writeNewSolutionWith(sol, strRecipeDir, strRecipe, fnSave, pRecipePath, pErr);   // 20261024 ZJH 交给共用的落盘
}

bool writeNewSolutionWith(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, const RecipeSaveFn& fnSaveRecipe,
                          QString* pRecipePath, QString* pErr) {
    const QString strRecipeName = strRecipe.trimmed();   // 20261023 ZJH 配方名
    if (strRecipeName.isEmpty()) return fail(pErr, QCoreApplication::translate("NewSolution", "第一个配方名不能为空"));   // 20261023 ZJH 没配方名：拒
    // 20261024 ZJH 评审 A-4：配方目录要给、要已经在——空串会拼成「/flows」，把两份文件写到当前盘根（空路径的 QFileInfo 不是目录，一并拦下）
    if (!QFileInfo(strRecipeDir).isDir()) {
        return fail(pErr, QCoreApplication::translate("NewSolution", "配方目录不在：「%1」").arg(strRecipeDir));
    }
    const QString strFlowName = vision::flowNameOf(sol);   // 20261023 ZJH 流程名（新方案 = 方案名）
    if (const QString strWhy = flowNameProblem(strFlowName); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH 评审 A-3：当不了文件名：拒（别处搭的方案也过这一道）
    const QString strFlowDir = vision::flowDirOf(strRecipeDir);   // 20261023 ZJH <配方目录>/flows
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + vision::RecipeDoc::flowFileName(strFlowName);   // 20261023 ZJH 流程文件
    const QString strStem = vision::safeRecipeFileStem(strRecipeName);   // 20261023 ZJH 配方文件名（同另存为的口径）
    const QString strRecipePath = strRecipeDir + QLatin1Char('/') + strStem + QStringLiteral(".recipe.json");   // 20261023 ZJH 配方文件
    // 20261023 ZJH 两份都先查过再写：已有的绝不覆盖（覆盖流程 = 改了所有用它的配方）
    if (QFileInfo::exists(strFlowPath)) {   // 20261023 ZJH 同名流程已在：拒
        return fail(pErr, QCoreApplication::translate("NewSolution", "已经有方案（流程）「%1」了：换个方案名").arg(strFlowName));
    }
    if (QFileInfo::exists(strRecipePath)) {   // 20261023 ZJH 同名配方文件已在：拒
        return fail(pErr, QCoreApplication::translate("NewSolution", "已经有一份叫「%1」的配方了（%2）：换个配方名").arg(strRecipeName, QFileInfo(strRecipePath).fileName()));
    }
    QString strDirErr;   // 20261023 ZJH 建目录的原因
    if (!foundation::Paths::ensureDir(strFlowDir, &strDirErr)) {   // 20261023 ZJH 流程目录建不了：拒
        return fail(pErr, QCoreApplication::translate("NewSolution", "建不了流程目录 %1：%2").arg(strFlowDir, strDirErr));
    }
    vision::Solution flow = vision::flowDocOf(sol, strFlowName);   // 20261023 ZJH 流程文件那一份（20261024 ZJH P2-a5：写流程文件同一出口）
    QString strSaveErr;                                   // 20261023 ZJH 存盘原因
    if (!flow.save(strFlowPath, &strSaveErr)) {           // 20261023 ZJH ① 流程写不成：拒（还没写配方，没有半套）
        return fail(pErr, QCoreApplication::translate("NewSolution", "流程存不下来（%1）：%2").arg(strFlowPath, strSaveErr));
    }
    vision::RecipeDoc doc = vision::extractRecipe(sol, strFlowName, strRecipeName);   // 20261023 ZJH ② 全量参数
    doc.strAssetDir = QStringLiteral("assets/") + strStem;                             // 20261023 ZJH 资产目录（同另存为）
    if (!fnSaveRecipe(doc, strRecipePath, &strSaveErr)) {   // 20261023 ZJH 配方写不成：删掉刚写的流程，不留半套
        QFile::remove(strFlowPath);                         // 20261023 ZJH 删流程文件（原子写留下的 .bak 不在：新文件没有上一版）
        return fail(pErr, QCoreApplication::translate("NewSolution", "配方存不下来（%1）：%2").arg(strRecipePath, strSaveErr));
    }
    // 20261024 ZJH 评审 A-2：两份都落了盘才记一条（试搭时暂停了审计）
    foundation::Audit::record(QStringLiteral("新建方案/%1").arg(strFlowName), QStringLiteral("无"), newSolutionAuditText(sol, strRecipeName));   // i18n: skip（审计照旧中文）
    if (pRecipePath) *pRecipePath = strRecipePath;   // 20261023 ZJH 交回配方文件路径（运行窗口 rescan + openPath）
    return true;                                     // 20261023 ZJH 成功
}

QString nextFreeName(const QString& strPrefix, const QStringList& lstTaken) {
    for (int n = 1;; ++n) {   // 20261024 ZJH 从 1 起往上找（lstTaken 有限，总能找到）
        const QString strName = strPrefix + QString::number(n);   // 20261024 ZJH 候选
        // 20261024 ZJH 评审次要：不分大小写（Windows 文件名不分：已有 recipe1.recipe.json 时英文界面的「Recipe1」会撞）
        if (!lstTaken.contains(strName, Qt::CaseInsensitive)) return strName;   // 20261024 ZJH 没被占：就它
    }
}

QStringList autoAlignCameras(int nPoints, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix) {
    QStringList lstOut;                 // 20261024 ZJH 每个点一台
    QStringList lstUsed = lstTaken;     // 20261024 ZJH 已占的（别的行 + 本行已起的新名字；目录里的名字下面一律避开，不用记）
    for (const QString& strCam : lstKnown) {   // 20261024 ZJH 先挑目录里空着的（按目录顺序）
        if (lstOut.size() >= nPoints) break;   // 20261024 ZJH 够了
        if (lstTaken.contains(strCam)) continue;   // 20261024 ZJH 被别的行占：跳过
        lstOut << strCam;                          // 20261024 ZJH 分给下一个点
    }
    while (lstOut.size() < nPoints) {   // 20261024 ZJH 不够：起新名字（落成模拟相机）
        const QString strNew = nextFreeName(strPrefix, lstUsed + lstKnown);   // 20261024 ZJH 避开目录与已占
        lstOut << strNew;                                                     // 20261024 ZJH 分给下一个点
        lstUsed << strNew;                                                    // 20261024 ZJH 记占用
    }
    return lstOut;   // 20261024 ZJH 交回（nPoints ≤ 0 时为空）
}

}  // namespace quartz::ui
