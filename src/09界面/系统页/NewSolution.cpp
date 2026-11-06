// 20261023 ZJH P2-a2 新建方案（见头文件）
#include "NewSolution.h"

#include "AsmCreate.h"   // assembly::createAssemblyStation / defaultAssemblyDef：对位行
#include "AsmWizardModel.h"   // 20261103 ZJH P5 对位行按工艺模板 / 运控平台换（借向导模型的换法）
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

// 20261024 ZJH 评审 A-3：方案名就是流程文件名，当不了文件名就拒（flowNameProblem）——20261029 ZJH 全仓审核 A2-7：下沉到内核 RecipeDoc.h
//（另存为配方、saveSolutionFile 也要调），这里改调 vision::flowNameProblem，不留两份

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

// 20261031 ZJH 相机名清洗：去首尾空白，丢掉空名与重复的，保持原顺序
QStringList cleanCameraNames(const QStringList& lstCameras) {
    QStringList lstOut;                         // 20261024 ZJH 结果
    for (const QString& strRaw : lstCameras) {  // 20261024 ZJH 逐个
        const QString strCam = strRaw.trimmed();                               // 20261024 ZJH 去首尾空白
        if (!strCam.isEmpty() && !lstOut.contains(strCam)) lstOut << strCam;   // 20261024 ZJH 空名、重复的不收
    }
    return lstOut;   // 20261024 ZJH 交回
}

// 20261031 ZJH 把一格里填的相机名切成多台：整格正好是目录里的名字就不切
QStringList splitCameraNames(const QString& strText, const QStringList& lstKnown) {
    const QString strWhole = strText.trimmed();                          // 20261026 ZJH 整格
    if (!strWhole.isEmpty() && lstKnown.contains(strWhole)) return {strWhole};   // 20261026 ZJH 评审 I4：正好是目录里的一个名字：不切
    static const QRegularExpression s_reSep(QStringLiteral("[、,，;；]"));   // 20261026 ZJH 分隔符（本程序起的相机名里没有）   // i18n: skip（分隔符）
    return cleanCameraNames(strText.split(s_reSep));                     // 20261026 ZJH 切开再清
}

// 20261031 ZJH 一行工位的问题：名字不合法、没相机、对位的拍照位置数不对，各给一句原因，没问题交回空串
QString newStationRowProblem(const NewStationRow& row) {
    // 20261024 ZJH P2-a3 评审 A-2：配方参数键是「工位/节点」，工位名带「/」就分不清哪段是工位（清孤儿参数、合成都按它切）
    // 20261024 ZJH P2-a5（设计 §2 P2a-13）：与内核同一口径（Solution::stationNameProblem：「/」之外文件名非法字符也拒）；空名照旧由 addStation 报
    const QString strName = row.strName.trimmed();   // 20261024 ZJH 去首尾空白再看
    if (!strName.isEmpty()) {                        // 20261031 ZJH 空名不在这里查，交给后面的加工位去报
        if (const QString strWhy = vision::Solution::stationNameProblem(strName); !strWhy.isEmpty()) return strWhy;  // 20261031 ZJH 名字有问题（如带斜杠或文件名非法字符）：交回内核给的原因
    }
    // 20261024 ZJH 评审 A-5：检测行也要相机——没有相机的连续采集工位运行时一帧不出、也不报错
    if (cleanCameraNames(row.lstCameras).isEmpty()) return QCoreApplication::translate("NewSolution", "工位至少要一台相机");
    // 20261024 ZJH 评审 A-1：一个点要目标 + 对象两个位置，奇数个位置最后一个点缺对象（装配定义校验拒）——只收 2–16 的偶数。
    // 20261026 ZJH P2-g4：1 个 = 上料定位（一行目标+对象：固定相机一次拍，目标是设好的基准）
    if (row.bAlign && row.nPositions != 1 && (row.nPositions < 2 || row.nPositions > 16 || row.nPositions % 2 != 0)) {
        // 20261031 ZJH 位置数不对：交回原因，带上现在填的数
        return QCoreApplication::translate("NewSolution", "拍照位置数要是 1（上料定位）或 2–16 的偶数（一个点 = 目标 + 对象两个位置；现在 %1）").arg(row.nPositions);
    }
    return QString();   // 20261024 ZJH 没问题（名字由 addStation / createAssemblyStation 查）
}

// 20261104 ZJH P5-5 新检测工位的图像源带上来源与路径（原样从 buildNewSolution 检测那一支抽出来，见头文件）
void applyImageSource(vision::StationDef* pStation, const QString& strSource, const QString& strFile) {
    const QString strSrc = strSource.trimmed();                              // 20261102 ZJH 来源
    if (!pStation || strSrc.isEmpty() || strSrc == QLatin1String("camera")) return;   // 20261104 ZJH 相机（或没选）：不写
    for (vision::FlowNode& n : pStation->flow.nodes) {                       // 20261102 ZJH 逐个节点（新工位只有图像源）
        if (n.strType != QLatin1String("ImageSource")) continue;             // 20261102 ZJH 防御：只改图像源
        n.params.set(QStringLiteral("source"), strSrc);                      // 20261102 ZJH 来源
        n.params.set(QStringLiteral("imageFile"), strFile);                  // 20261102 ZJH 路径（没选 = 空，图像源会说去哪儿填）
    }
}

// 20261031 ZJH 新对位工位的装配定义：缺省定义换上这一行的拍照位置表，再按工艺模板 / 运控平台换（20261103 ZJH P5），最后补齐标定点
assembly::AssemblyDef newAlignDef(int nPositions, const QStringList& lstCameras, const QString& strTemplate, const QString& strPlatform) {
    // 20261024 ZJH 评审 A-6：运动输出一律模拟——新方案 / 新工位没有现成的通道可指，传通道名会写出指着不存在通道的 PLC 输出（装配期才报）
    assembly::AssemblyDef def = assembly::defaultAssemblyDef(lstCameras, QStringList());
    def.vecPositions = newAlignPositions(nPositions, lstCameras);   // 20261023 ZJH 换成这一行的拍照位置表
    // 20261106 ZJH 现场简化 P5（AlignSim 实测：加工位选「拾取」、1 个位置建出来的是上料定位）：只拾取不论几个位置都照拾取建（目标 / 对象行收起、加料行）
    const bool bPick = strTemplate == QLatin1String("pick");
    if (nPositions == 1 && !bPick) {   // 20261026 ZJH P2-g4 上料定位：开环、不复检（同向导「上料定位」芯片）
        def.sections.bLoop = false;          // 20261031 ZJH 上料定位只拍一次，不走闭环
        def.sections.bRecheck = false;       // 20261031 ZJH 也不做复检
    }
    // 20261103 ZJH P5：模板 / 平台不是缺省的，照向导模型那一套换（行按模板调：只拾取收起目标 / 对象、加料行；平台换构型、轴向回那种平台的口径）。
    // 上料定位（1 个位置）只认引导对位：模板不动
    const bool bTpl = !strTemplate.isEmpty() && strTemplate != QLatin1String("guide") && (nPositions != 1 || bPick);   // 20261103 ZJH 要换模板（20261106 ZJH 拾取 1 个位置也换）
    const bool bPlat = !strPlatform.isEmpty() && strPlatform != QLatin1String("xyd");                     // 20261103 ZJH 要换平台
    if (bTpl || bPlat) {
        ui::AsmWizardModel m;                       // 20261103 ZJH 借向导模型的换法（与六步页改模板 / 平台同一套规则）
        m.reset(QStringList(), lstCameras, QStringList());   // 20261103 ZJH 只要相机名（料行挑相机用）
        m.setDef(def);                              // 20261103 ZJH 从上面这份起
        if (bTpl) m.setTemplate(strTemplate, nullptr);   // 20261103 ZJH 换不成（认不出）就照缺省
        if (bPlat) m.setPlatform(strPlatform, nullptr);  // 20261103 ZJH 同上
        def = m.def();                              // 20261103 ZJH 换好的那份
    }
    assembly::addMissingCalibPoints(&def);   // 20261026 ZJH P2-f2a（裁定 P2f2-1）：每台相机一个标定点（标定不借产品 Mark）
    return def;   // 20261024 ZJH 交回
}

// 20261031 ZJH 按位置数生成拍照位置表：1 个是上料定位，否则两个位置一个点、相机按点轮流
QVector<assembly::AsmPosition> newAlignPositions(int nPositions, const QStringList& lstCameras) {
    QVector<assembly::AsmPosition> vec;    // 20261023 ZJH 结果
    if (lstCameras.isEmpty()) return vec;  // 20261023 ZJH 没相机：没法分，交回空（buildNewSolution 先拦了）
    if (nPositions == 1) {   // 20261026 ZJH P2-g4 上料定位：一行目标+对象（第一台相机、点 1）
        assembly::AsmPosition p;             // 20261031 ZJH 唯一的一行
        p.strName = QStringLiteral("上料1");   // i18n: skip（位置名是数据）
        p.strCamera = lstCameras.first();    // 20261031 ZJH 用第一台相机
        p.eRole = assembly::AsmRole::TargetRef;  // 20261031 ZJH 用途：目标是设好的基准
        p.nPoint = 1;                        // 20261031 ZJH 点号 1
        vec << p;  // 20261031 ZJH 收下这一行
        return vec;  // 20261031 ZJH 上料定位只有这一行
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

// 20261031 ZJH 按新建框的一张表搭出新方案（只在内存里）：先收相机，再逐行加工位，最后整表查冲突
bool buildNewSolution(const NewSolutionSpec& spec, const QJsonObject& oCameraCatalog, vision::Solution* pOut, QString* pErr) {
    foundation::ScopedAuditMute mute;   // 20261024 ZJH 评审 A-2：试搭不记审计（拒了不留假记录；落盘成功由 writeNewSolution 记一条「新建方案」）
    const QString strSol = spec.strSolution.trimmed();   // 20261023 ZJH 方案名（= 流程名）
    if (const QString strWhy = vision::flowNameProblem(strSol); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH 空或当不了文件名：拒（20261029 ZJH 全仓审核 A2-7：改调内核那一份）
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
        // 20261104 ZJH P5-5：这一行的图像来源——行上自己给了用它（加工位框），否则用框里整表那一项（新建方案框）
        const bool bRowSource = !row.strImageSource.trimmed().isEmpty();                       // 20261104 ZJH 行上给了
        const QString strSource = bRowSource ? row.strImageSource.trimmed() : spec.strImageSource.trimmed();   // 20261102 ZJH 来源
        const QString strImageFile = bRowSource ? row.strImageFile : spec.strImageFile;        // 20261104 ZJH 路径
        if (row.bAlign) {   // 20261023 ZJH 对位行：装配工位（位置工位、主干、卡槽一起生成）
            // 20261024 ZJH 缺省定义 + 这一行的拍照位置表（运动输出模拟）；20261104 ZJH 评审：工艺模板 / 平台照这一行选的（同「加工位」框那一路）
            assembly::AssemblyDef def = newAlignDef(row.nPositions, lstCams, row.strTemplate, row.strPlatform);
            // 20261106 ZJH 现场简化 P5：基址错开前面几行建的装配工位（同加工位框那一路）
            QVector<assembly::AssemblyDef> vecOthers;   // 20261106 ZJH 这份新方案里已经建好的装配工位
            for (const vision::StationDef& st : sol.stations) {
                assembly::AssemblyDef d;
                if (vision::isAssemblyStation(st) && assembly::assemblyDefOf(st, &d, nullptr)) vecOthers << d;
            }
            const int nBase = assembly::asmFreePlcBase(def, vecOthers);   // 20261106 ZJH 第一个空着的
            def.plc.nBase = nBase;
            def.motion.nBase = nBase;
            if (!assembly::createAssemblyStation(&sol, row.strName, def, nullptr, &strErr)) return fail(pErr, rowWhy(i + 1, strErr));   // 20261023 ZJH 拒了：点名第几行
            // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件」）：选了图片文件夹 / 单张图片——名下每个位置工位都读它（原来对位行不受影响，一律相机）
            if (!assembly::setPositionImageSources(&sol, row.strName.trimmed(), strSource, strImageFile, &strErr)) return fail(pErr, rowWhy(i + 1, strErr));
        } else {   // 20261023 ZJH 检测行
            vision::StationDef st = vision::Solution::makeInspectionStation(row.strName, lstCams);   // 20261102 ZJH 先搭好（P4-2 要改它的图像源）
            // 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条）：框里选了图片文件夹 / 单张图片——每个图像源直接带上来源与路径（不用再进图像源里改）；
            // 相机来源（或没选）不写这两个键 = 算子缺省相机采集，与原来一样
            applyImageSource(&st, strSource, strImageFile);   // 20261104 ZJH P5-5 抽成函数（加工位框那一路共用）
            if (!sol.addStation(st, -1, &strErr)) return fail(pErr, rowWhy(i + 1, strErr));   // 20261023 ZJH 拒了：点名第几行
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

// 20261031 ZJH 把新方案写成流程文件加第一个配方文件，配方用自己的原子写
bool writeNewSolution(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, QString* pRecipePath, QString* pErr) {
    // 20261024 ZJH 配方用自己的原子写（带 .bak，同另存为）
    const RecipeSaveFn fnSave = [](const vision::RecipeDoc& doc, const QString& strPath, QString* pSaveErr) { return doc.save(strPath, pSaveErr); };
    return writeNewSolutionWith(sol, strRecipeDir, strRecipe, fnSave, pRecipePath, pErr);   // 20261024 ZJH 交给共用的落盘
}

// 20261031 ZJH 落盘的共用实现：先查目录与重名，再写流程、写配方，配方写不成就删掉流程，不留半套
bool writeNewSolutionWith(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, const RecipeSaveFn& fnSaveRecipe,
                          QString* pRecipePath, QString* pErr) {
    const QString strRecipeName = strRecipe.trimmed();   // 20261023 ZJH 配方名
    if (strRecipeName.isEmpty()) return fail(pErr, QCoreApplication::translate("NewSolution", "第一个配方名不能为空"));   // 20261023 ZJH 没配方名：拒
    // 20261024 ZJH 评审 A-4：配方目录要给、要已经在——空串会拼成「/flows」，把两份文件写到当前盘根（空路径的 QFileInfo 不是目录，一并拦下）
    if (!QFileInfo(strRecipeDir).isDir()) {
        // 20261031 ZJH 拒：配方目录不存在
        return fail(pErr, QCoreApplication::translate("NewSolution", "配方目录不在：「%1」").arg(strRecipeDir));
    }
    const QString strFlowName = vision::flowNameOf(sol);   // 20261023 ZJH 流程名（新方案 = 方案名）
    if (const QString strWhy = vision::flowNameProblem(strFlowName); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH 评审 A-3：当不了文件名：拒（别处搭的方案也过这一道；20261029 ZJH 全仓审核 A2-7：改调内核那一份）
    const QString strFlowDir = vision::flowDirOf(strRecipeDir);   // 20261023 ZJH <配方目录>/flows
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + vision::RecipeDoc::flowFileName(strFlowName);   // 20261023 ZJH 流程文件
    const QString strStem = vision::safeRecipeFileStem(strRecipeName);   // 20261023 ZJH 配方文件名（同另存为的口径）
    const QString strRecipePath = strRecipeDir + QLatin1Char('/') + strStem + QStringLiteral(".recipe.json");   // 20261023 ZJH 配方文件
    // 20261023 ZJH 两份都先查过再写：已有的绝不覆盖（覆盖流程 = 改了所有用它的配方）
    if (QFileInfo::exists(strFlowPath)) {   // 20261023 ZJH 同名流程已在：拒
        // 20261031 ZJH 拒：同名流程已有
        return fail(pErr, QCoreApplication::translate("NewSolution", "已经有方案（流程）「%1」了：换个方案名").arg(strFlowName));
    }
    if (QFileInfo::exists(strRecipePath)) {   // 20261023 ZJH 同名配方文件已在：拒
        // 20261031 ZJH 拒：同名配方已有，说明撞的是哪个文件
        return fail(pErr, QCoreApplication::translate("NewSolution", "已经有一份叫「%1」的配方了（%2）：换个配方名").arg(strRecipeName, QFileInfo(strRecipePath).fileName()));
    }
    QString strDirErr;   // 20261023 ZJH 建目录的原因
    if (!foundation::Paths::ensureDir(strFlowDir, &strDirErr)) {   // 20261023 ZJH 流程目录建不了：拒
        // 20261031 ZJH 拒：流程目录建不出来
        return fail(pErr, QCoreApplication::translate("NewSolution", "建不了流程目录 %1：%2").arg(strFlowDir, strDirErr));
    }
    vision::Solution flow = vision::flowDocOf(sol, strFlowName);   // 20261023 ZJH 流程文件那一份（20261024 ZJH P2-a5：写流程文件同一出口）
    QString strSaveErr;                                   // 20261023 ZJH 存盘原因
    if (!flow.save(strFlowPath, &strSaveErr)) {           // 20261023 ZJH ① 流程写不成：拒（还没写配方，没有半套）
        // 20261031 ZJH 拒：流程文件写不成
        return fail(pErr, QCoreApplication::translate("NewSolution", "流程存不下来（%1）：%2").arg(strFlowPath, strSaveErr));
    }
    vision::RecipeDoc doc = vision::extractRecipe(sol, strFlowName, strRecipeName);   // 20261023 ZJH ② 全量参数
    doc.strAssetDir = QStringLiteral("assets/") + strStem;                             // 20261023 ZJH 资产目录（同另存为）
    if (!fnSaveRecipe(doc, strRecipePath, &strSaveErr)) {   // 20261023 ZJH 配方写不成：删掉刚写的流程，不留半套
        QFile::remove(strFlowPath);                         // 20261023 ZJH 删流程文件（原子写留下的 .bak 不在：新文件没有上一版）
        // 20261031 ZJH 拒：配方文件写不成
        return fail(pErr, QCoreApplication::translate("NewSolution", "配方存不下来（%1）：%2").arg(strRecipePath, strSaveErr));
    }
    // 20261024 ZJH 评审 A-2：两份都落了盘才记一条（试搭时暂停了审计）
    foundation::Audit::record(QStringLiteral("新建方案/%1").arg(strFlowName), QStringLiteral("无"), newSolutionAuditText(sol, strRecipeName));   // i18n: skip（审计照旧中文）
    if (pRecipePath) *pRecipePath = strRecipePath;   // 20261023 ZJH 交回配方文件路径（运行窗口 rescan + openPath）
    return true;                                     // 20261023 ZJH 成功
}

// 20261031 ZJH 在前缀后面接 1、2、3……找第一个没被占的名字（不分大小写比）
QString nextFreeName(const QString& strPrefix, const QStringList& lstTaken) {
    for (int n = 1;; ++n) {   // 20261024 ZJH 从 1 起往上找（lstTaken 有限，总能找到）
        const QString strName = strPrefix + QString::number(n);   // 20261024 ZJH 候选
        // 20261024 ZJH 评审次要：不分大小写（Windows 文件名不分：已有 recipe1.recipe.json 时英文界面的「Recipe1」会撞）
        if (!lstTaken.contains(strName, Qt::CaseInsensitive)) return strName;   // 20261024 ZJH 没被占：就它
    }
}

// 20261031 ZJH 给对位工位每个点分一台相机：先挑目录里没被占的，不够再起新名字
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

// 20261103 ZJH 检测行按台数凑相机：格里填的打头，不够的按对位分相机那一套补
QStringList inspectionCamerasOf(const QString& strText, int nCount, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix) {
    QStringList lstOut = splitCameraNames(strText, lstKnown);              // 20261103 ZJH 格里填的（切开、去空白、去重）
    const int nMore = nCount - static_cast<int>(lstOut.size());            // 20261103 ZJH 还差几台（格里的多于台数时为负：不补）
    if (nMore > 0) lstOut << autoAlignCameras(nMore, lstKnown, lstTaken + lstOut, strPrefix);   // 20261103 ZJH 补齐：避开别的行占的与格里已有的
    return lstOut;   // 20261103 ZJH 交回（第一台是主帧）
}

// 20261104 ZJH P4：小签 → 相机（见头文件）——写了名字的原样，空着的按先后起新名字
QStringList slotCamerasOf(const QStringList& lstSlots, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix) {
    QStringList lstAvoid = lstKnown + lstTaken;   // 20261104 ZJH 新名字要避开的：相机目录 + 别的行占的
    for (const QString& strSlot : lstSlots) {     // 20261104 ZJH 本行明写的也避开（写在后面的也不抢）
        const QString strName = strSlot.trimmed();   // 20261104 ZJH 去首尾空白
        if (!strName.isEmpty()) lstAvoid << strName; // 20261104 ZJH 收下
    }
    QStringList lstOut;                           // 20261104 ZJH 与小签一一对应
    for (const QString& strSlot : lstSlots) {     // 20261104 ZJH 按小签先后
        const QString strName = strSlot.trimmed();   // 20261104 ZJH 写了的名字
        if (!strName.isEmpty()) {                 // 20261104 ZJH 写了名字：原样
            lstOut << strName;
            continue;
        }
        const QString strNew = nextFreeName(strPrefix, lstAvoid);   // 20261104 ZJH 空着：第一个没被占的「相机N」（不分大小写比）
        lstOut << strNew;                         // 20261104 ZJH 交给这个小签
        lstAvoid << strNew;                       // 20261104 ZJH 后面的空着避开它
    }
    return lstOut;   // 20261104 ZJH 交回（空表 = 一个小签都没有）
}

}  // namespace quartz::ui
