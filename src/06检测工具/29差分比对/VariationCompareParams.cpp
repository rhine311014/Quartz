#include "VariationCompareParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>     // 20260928 ZJH 段 9：检测区参数是 rect1 的 r1/c1/r2/c2 映射
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& VariationCompareParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec mf = spec("modelFile", "模型文件", T::Field, "模型", P::File, QString());
        mf.strFileFilter = QStringLiteral("差分模型 (*.vam);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」，不必手敲路径
        mf.strTip = QStringLiteral("训练完落盘的路径（如 变化模型.vam），相对路径按配方目录解。"
                                   "**留空就只在内存里训练**——换配方或重启就没了，适合试参数；"
                                   "正式配方一定要填，否则每次开机都得重新示教");
        v.push_back(mf);
        abi::ParamSpec tf = spec("trainFolder", "训练文件夹", T::Field, "模型", P::Folder, QString());
        tf.strTip = QStringLiteral("批量训练用：目录里的图会被一次读完训练。"
                                   "**点「从文件夹训练」会先清空当前累加的训练态**——"
                                   "不允许两种来源混进同一个模型，否则模型里到底有什么就说不清了");
        v.push_back(tf);
        // 20260913 ZJH 四个**递增计数器**（不是 Button）：界面点一次加一，算子靠「与上次不同」检测点击。
        // 与形状匹配的 trainRequest 同一套机制。Expert 档——它们是示教链路的接口，不是日常要调的参数
        auto counter = [](const char* szKey, const char* szLabel, const char* szTip) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Expert, "模型", abi::ParamType::Int, 0);
            s.varMin = 0; s.varMax = 1000000000;
            s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        v.push_back(counter("trainRequest", "训练计数", "递增一次 = 把下一帧并进模型。界面的「训练」按钮改的就是它"));
        v.push_back(counter("finishRequest", "完成训练计数", "递增一次 = 收尾（prepare 并落盘），之后才能比对"));
        v.push_back(counter("clearRequest", "清空训练计数", "递增一次 = 丢掉当前训练态，从头开始"));
        v.push_back(counter("folderTrainRequest", "文件夹训练计数", "递增一次 = 把「训练文件夹」里的图一次训完（会先清空当前训练态）"));

        abi::ParamSpec at = spec("absThreshold", "绝对阈值", T::Field, "比对", P::Double, 20.0);
        at.varMin = 0.0; at.varMax = 255.0; at.nDecimals = 1;
        at.strTip = QStringLiteral("灰度差的下限。它是**噪声地板**：再稳的地方也要差这么多才算缺陷，"
                                   "防止方差极小的区域（比如一片纯色）把一点点噪声报成缺陷");
        v.push_back(at);
        abi::ParamSpec vt = spec("varThreshold", "方差倍数", T::Field, "比对", P::Double, 2.0);
        vt.varMin = 0.1; vt.varMax = 20.0; vt.nDecimals = 2;
        vt.strTip = QStringLiteral("阈值 = max(绝对阈值, 方差倍数 × 该像素的标准差)。"
                                   "**这一项才是方差模型的意义**：训练时波动大的地方（边缘、纹理）自动放宽，"
                                   "稳定的地方自动收紧。调大 = 更宽容。改了即时生效，不必重训");
        v.push_back(vt);
        // ---- 20260928 ZJH HALCON 优化段 8：亮暗分开设阈值（「机器视觉世界」《Halcon 差异模型全解析》）----
        // prepare_variation_model 的 AbsThreshold / VarThreshold 都可传两值：[0] 管过亮、[1] 管过暗（26.05 文档已核；
        // 会话基准 B6：同一块暗缺陷，单值 20/2 检出 448 px，两值 [20,60]/[2,6] 检出 0）。印刷检测常用「亮宽暗严」——
        // 油墨反光、局部高光别报，漏印、脏污的小暗点要抓；也有反过来的现场。缺省关 = 过暗跟随上面两个值，老配方逐位不变
        abi::ParamSpec sd = spec("splitDark", "亮暗分开", T::Field, "比对", P::Bool, false);
        sd.strTip = QStringLiteral("打开后，比标准件**暗**的差异用下面两个「过暗」值单独判，上面两个只管比标准件**亮**的。"
                                   "典型用法：误报多是反光 / 高光，就把过亮放宽、过暗保持严");
        v.push_back(sd);
        abi::ParamSpec atd = spec("absThresholdDark", "过暗绝对阈值", T::Field, "比对", P::Double, 20.0);
        atd.varMin = 0.0; atd.varMax = 255.0; atd.nDecimals = 1;
        atd.strDependKey = QStringLiteral("splitDark"); atd.lstShowWhen = {QStringLiteral("true")};   // 只在「亮暗分开」时显示
        atd.strTip = QStringLiteral("含义同「绝对阈值」（噪声地板），只管比标准件暗的方向");
        v.push_back(atd);
        abi::ParamSpec vtd = spec("varThresholdDark", "过暗方差倍数", T::Field, "比对", P::Double, 2.0);
        vtd.varMin = 0.1; vtd.varMax = 20.0; vtd.nDecimals = 2;
        vtd.strDependKey = QStringLiteral("splitDark"); vtd.lstShowWhen = {QStringLiteral("true")};
        vtd.strTip = QStringLiteral("含义同「方差倍数」，只管比标准件暗的方向。调大 = 对暗缺陷更宽容");
        v.push_back(vtd);
        abi::ParamSpec ab = spec("alignByBase", "按基准摆正", T::Field, "比对", P::Bool, true);
        ab.strTip = QStringLiteral("差分比对是**逐像素**比，来料偏一点就满屏差异，所以缺省按基准把图摆正再比。"
                                   "**上游已经串了几何校正（摆正）时必须关掉它**，否则会校正两次——"
                                   "那是本节点最容易配错的地方，而且配错的表现（整幅偏移导致的假差异）"
                                   "看上去很像「零件真的不一样」。训练与比对必须用同一个设置");
        v.push_back(ab);
        // ---- 20260928 ZJH HALCON 优化段 9：可选检测区（「机器视觉世界」《为什么你的差异模型总误报》的后处理思路：
        // 每件都会变的区域——标签、喷码日期、夹具、边框——不该参与逐像素比对，比完再筛不如一开始就不比）。
        // 速度不是主因：20 MP 上 compare_variation_model 整幅约 1.0 ms、1/16 区域约 0.15 ms（会话基准 B5）。
        // 框画在**标准件坐标**里：按基准摆正时比对在摆正后的图上做，框自动跟着零件走，不再过基准系（那样会转两次）。
        // 只作用于比对、不作用于训练：训练照样学整幅，之后改框不必重训。缺省 full = 老行为逐位不变 ----
        abi::ParamSpec im = spec("inspectMode", "检测范围", T::Field, "比对", P::Enum, QStringLiteral("full"));
        im.lstEnumText = {QStringLiteral("整幅图"), QStringLiteral("指定区域")};
        im.lstEnumValue = {QStringLiteral("full"), QStringLiteral("roi")};
        im.strTip = QStringLiteral("指定区域时只比框内：标签、喷码日期、夹具这类每件都会变的地方框出去，误报随之消失。改框不必重训");
        v.push_back(im);
        abi::ParamSpec ir = spec("inspectRoi", "检测区域", T::Field, "比对", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        ir.lstEnumText = {QStringLiteral("rect1")};
        ir.strDependKey = QStringLiteral("inspectMode");
        ir.lstShowWhen = {QStringLiteral("roi")};
        ir.strTip = QStringLiteral("画在**标准件**图上。开着「按基准摆正」时比对在摆正后的图上做，框自动跟着零件走。"
                                   "框整个在图外判配置错误——不会悄悄全判合格");
        v.push_back(ir);

        abi::ParamSpec orad = spec("openRadius", "开运算半径", T::Field, "后处理", P::Double, 1.0);
        orad.varMin = 0.0; orad.varMax = 20.0; orad.nDecimals = 1;
        orad.strTip = QStringLiteral("清掉零星像素，0 = 不做。**在连通域之前**做——先删碎点再数个数，才不会把噪点数进来");
        v.push_back(orad);
        abi::ParamSpec amin = spec("areaMin", "差异面积下限", T::Field, "后处理", P::Double, 20.0);
        amin.varMin = 1.0; amin.varMax = 1e9; amin.nDecimals = 1; v.push_back(amin);
        abi::ParamSpec amax = spec("areaMax", "差异面积上限", T::Field, "后处理", P::Double, 1e9);
        amax.varMin = 1.0; amax.varMax = 1e9; amax.nDecimals = 1; v.push_back(amax);

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);
        mo.varMin = 0; mo.varMax = 500; v.push_back(mo);

        auto judge = [](const char* szKey, const char* szLabel, const char* szUnit, const char* szTip) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, 1e9);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szUnit);   // 20260930 ZJH P6g 前置修复：按 UTF-8 转
            s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        v.push_back(judge("countMax", "差异个数上限", "个", "分散的小差异多半是对位没调好或训练张数不够"));
        v.push_back(judge("areaMaxLimit", "最大差异面积上限", "px2", "「有没有哪一处特别大」。与总面积是两回事——一百个小点和一个大坑的总面积可以相同"));
        v.push_back(judge("areaSumMax", "差异总面积上限", "px2", ""));
        v.push_back(judge("areaRatioMax", "差异占比上限", "", "差异总面积 ÷ 图幅面积"));
        return v;
    }();
    return s_vecSpecs;
}

bool VariationCompareParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "VariationCompare")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（拒绝 = 一个字都没改）。
    // **不要**在这里写「单键越出自己 varMin/varMax 就拒绝」——validate 对越界是静默钳位不是拒绝，
    // 那类检查永远不可达（本切片犯过两次，规律写在 ContourDefectParams.cpp 的同一处注释里）
    const double dAreaMin = c.value(QStringLiteral("areaMin")).toDouble();
    const double dAreaMax = c.value(QStringLiteral("areaMax")).toDouble();
    if (dAreaMin > dAreaMax) {
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareParams", "差异面积下限 %1 大于上限 %2：这样筛不出任何东西")
                              .arg(dAreaMin, 0, 'f', 1).arg(dAreaMax, 0, 'f', 1);
        return false;
    }
    // 要落盘却没给路径、或要文件夹训练却没给目录，都是「点了按钮但没配齐」，
    // 在参数层说清比让 run() 报一个含糊的 ConfigError 好
    const bool bWantFolder = c.value(QStringLiteral("folderTrainRequest")).toInt() > 0;
    if (bWantFolder && c.value(QStringLiteral("trainFolder")).toString().trimmed().isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareParams", "要从文件夹训练，但「训练文件夹」是空的");
        return false;
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();
    m_strTrainFolder = c.value(QStringLiteral("trainFolder")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    m_nFinishRequest = c.value(QStringLiteral("finishRequest")).toInt();
    m_nClearRequest = c.value(QStringLiteral("clearRequest")).toInt();
    m_nFolderTrainRequest = c.value(QStringLiteral("folderTrainRequest")).toInt();
    m_dAbsThreshold = c.value(QStringLiteral("absThreshold")).toDouble();
    m_dVarThreshold = c.value(QStringLiteral("varThreshold")).toDouble();
    // 20260928 ZJH 段 8：亮暗分开（缺键由 validateParams 按规格填缺省：关 / 20 / 2）
    m_bSplitDark = c.value(QStringLiteral("splitDark")).toBool();
    m_dAbsThresholdDark = c.value(QStringLiteral("absThresholdDark")).toDouble();
    m_dVarThresholdDark = c.value(QStringLiteral("varThresholdDark")).toDouble();
    // 20260928 ZJH 段 9：检测区（缺键填缺省 full）。框在图外是运行期情形，由 run() 报 ConfigError，这里不拒
    m_strInspectMode = c.value(QStringLiteral("inspectMode")).toString();
    const QVariantMap ir = c.value(QStringLiteral("inspectRoi")).toMap();
    m_inspectRoi.dR1 = ir.value(QStringLiteral("r1")).toDouble(); m_inspectRoi.dC1 = ir.value(QStringLiteral("c1")).toDouble();
    m_inspectRoi.dR2 = ir.value(QStringLiteral("r2")).toDouble(); m_inspectRoi.dC2 = ir.value(QStringLiteral("c2")).toDouble();
    m_bAlignByBase = c.value(QStringLiteral("alignByBase")).toBool();
    m_dOpenRadius = c.value(QStringLiteral("openRadius")).toDouble();
    m_dAreaMin = dAreaMin;
    m_dAreaMax = dAreaMax;
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dAreaMaxLimit = c.value(QStringLiteral("areaMaxLimit")).toDouble();
    m_dAreaSumMax = c.value(QStringLiteral("areaSumMax")).toDouble();
    m_dAreaRatioMax = c.value(QStringLiteral("areaRatioMax")).toDouble();
    return true;
}

void VariationCompareParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("trainFolder"), m_strTrainFolder);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("finishRequest"), m_nFinishRequest);
    o.insert(QStringLiteral("clearRequest"), m_nClearRequest);
    o.insert(QStringLiteral("folderTrainRequest"), m_nFolderTrainRequest);
    o.insert(QStringLiteral("absThreshold"), m_dAbsThreshold);
    o.insert(QStringLiteral("varThreshold"), m_dVarThreshold);
    o.insert(QStringLiteral("splitDark"), m_bSplitDark);                 // 20260928 ZJH 段 8
    o.insert(QStringLiteral("absThresholdDark"), m_dAbsThresholdDark);
    o.insert(QStringLiteral("varThresholdDark"), m_dVarThresholdDark);
    o.insert(QStringLiteral("inspectMode"), m_strInspectMode);           // 20260928 ZJH 段 9
    o.insert(QStringLiteral("inspectRoi"), QJsonObject{{"r1", m_inspectRoi.dR1}, {"c1", m_inspectRoi.dC1}, {"r2", m_inspectRoi.dR2}, {"c2", m_inspectRoi.dC2}});
    o.insert(QStringLiteral("alignByBase"), m_bAlignByBase);
    o.insert(QStringLiteral("openRadius"), m_dOpenRadius);
    o.insert(QStringLiteral("areaMin"), m_dAreaMin);
    o.insert(QStringLiteral("areaMax"), m_dAreaMax);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("countMax"), m_dCountMax);
    o.insert(QStringLiteral("areaMaxLimit"), m_dAreaMaxLimit);
    o.insert(QStringLiteral("areaSumMax"), m_dAreaSumMax);
    o.insert(QStringLiteral("areaRatioMax"), m_dAreaRatioMax);
}

void VariationCompareParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
