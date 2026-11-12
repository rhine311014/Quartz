#include "ShapeMatchParams.h"
#include <QSet>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QVariantMap>
#include <QtGlobal>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
abi::ParamSpec integer(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, int nDef, int nMin, int nMax, const char* szTip = "") {
    // 20261031 ZJH 整数参数规格：先填六项，再补量程与提示后交回
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Int, nDef); s.varMin = nMin; s.varMax = nMax; s.strTip = QString::fromUtf8(szTip); return s;
}
// 20260918 ZJH P2：路径型参数的助手——比 spec() 多一个文件框过滤器。缺省值一律空串（路径没有"合理缺省"这回事）
abi::ParamSpec pathSpec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                        abi::ParamType type, const char* szFilter, const char* szTip) {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, type, QString());  // 20261031 ZJH 先填六项，缺省空串
    s.strFileFilter = QString::fromUtf8(szFilter);  // 20261031 ZJH 浏览文件框的过滤器
    s.strTip = QString::fromUtf8(szTip);            // 20261031 ZJH 悬停说明
    return s;  // 20261031 ZJH 交回路径规格
}
// 20261031 ZJH 按钮型参数：现场档、模型组，没有值，只给界面一颗按钮
abi::ParamSpec button(const char* szKey, const char* szLabel, const char* szTip) {
    // 20261031 ZJH 缺省值为空，补上提示后交回
    abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, "模型", abi::ParamType::Button, QVariant()); s.strTip = QString::fromUtf8(szTip); return s;
}
// 20260907 ZJH 缩放范围键只在对应模式下显示（PropertyModel::isVisible 按 lstShowWhen 判）
abi::ParamSpec scaleRange(const char* szKey, const char* szLabel, double dDef, const char* szMode) {
    // 20260917 ZJH 随 scaleMode 整组挪专家档
    // 20260921 ZJH 再整组挪进 Hidden（用户 09-21「减少参数」）。一个"缩放"能力在界面上铺了 7 个框，
    // 比 VisionBOX 整条工具的可见参数还多；而 VisionBOX 干脆把缩放 dupRange **写死成 1**（根本不许缩放），
    // 创科的建模对话框四个框里也没有缩放。工业定焦工位的尺度漂移就是几个百分点，
    // 缺省 0.9/1.1 覆盖得住。键仍在、值仍在、算子照读——真要改仍可改方案文件（见 ParamSpec.h 的 Hidden 头注）。
    // 留下的是「缩放模式」那一个下拉：要不要允许缩放是业务决定，该由人选
    abi::ParamSpec s = dbl(szKey, szLabel, abi::ParamTier::Hidden, "缩放", dDef, 0.1, 10.0); s.strDependKey = QStringLiteral("scaleMode"); s.lstShowWhen = {QString::fromUtf8(szMode)}; return s;
}
}
// 20261031 ZJH 形状匹配的参数规格表，进程内只建一次
const QVector<abi::ParamSpec>& ShapeMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时由下面的 lambda 构造，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 规格表，按界面显示顺序追加
        // ---- 现场 / 模型 ----
        // 20261109 ZJH R1：缺省值仍写老四键（等价转角 0）——新建节点与改前逐字相同、摘要指纹不变；界面按 rect2 编辑时由 ViewGeometry 换成同一个框
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        // 20261109 ZJH R1（用户 11-09「这个矩形不能旋转」）：模型框改成旋转矩形——图上带旋转手柄，斜着的字符 / 件能框紧。
        // 值有两种存法（ModelBox.h）：老四键 r1/c1/r2/c2（老配方，等价转角 0）与 rect2 五键 row/col/phi/len1/len2（转过的框）；搜索区域照旧轴向
        roi.lstEnumText = {QStringLiteral("rect2")};  // 20261031 ZJH ROI 形状（20261109 ZJH R1：rect1 → rect2）
        roi.strTip = QStringLiteral("参考图上的模型区域；在图上画，拖角上的手柄可以转——斜着的件框紧了，框外的东西不进模型");  // 20261031 ZJH 悬停说明（20261109 ZJH R1：说能转）
        v.push_back(roi);  // 20261031 ZJH 收进规格表
        // 20261031 ZJH 「训练」按钮：把当前工作图存成参考图并重新建模
        v.push_back(button("train", "训练", "把当前工作图存成参考图并重新建模。画模型区域时若参考图未设 / 文件不在 / 图幅与工作图不同，会自动先做这一步"));
        // 20260917 ZJH 用户 09-17 对照基恩士「干净简洁」：现场档只留画区域 / 训练 / 检视 / 最低分数 / 起始角 / 角度范围 / 查找个数 /
        // 搜索范围 / 搜索区域九项；掩模、负区域、最大重叠、排序、缩放整组挪到专家档（勾「显示专家参数」才露出）。键名 / 缺省 / 语义一个不改，
        // 老方案逐位不变——改的只是属性表把它们摆在哪一层
        abi::ParamSpec bMask = button("editMask", "编辑掩模", "在参考图上画要忽略的区域（可累加多个图形）"); bMask.tier = T::Expert; v.push_back(bMask);
        // 20261031 ZJH 「编辑负区域」按钮，挪到专家档
        abi::ParamSpec bClutter = button("editClutter", "编辑负区域", "在参考图上画不该出现东西的区域；找到的实例若此处有杂波则按 maxClutter 剔除"); bClutter.tier = T::Expert; v.push_back(bClutter);
        // 20260920 ZJH 「检视」按钮已删（用户 09-20：「取消检视，增加一个测试运行按钮，
        // 每次测试点击检视都要关了才能测试下一张」）。
        // 它的问题不在于信息不对，而在于它是一个**独占视图的会话态**：beginInspect 会 emit sessionStateChanged(true)，
        // 于是设置窗口顶栏的「换图…」「抓当前帧」「试跑一帧」「运行到此」四颗键同时灰掉，
        // 只剩区域条那颗「关闭」——要测下一张图就必须先退出它，与"一张接一张地测"直接冲突。
        // 删它**不丢任何信息**：设置窗口里的「模板浏览窗」读的就是同一份 loadTemplateArtifacts
        // （轮廓 / 训练域 / 掩模 / 负区域 / 原点十字，还多一条金字塔层次滑块），
        // 而且目标或参数一变就自动刷新，不占视图、不用关。检视本来就是同一份信息的一个会阻塞人的旧入口。
        // ---- 现场 / 查找 ----
        v.push_back(dbl("minScore", "最低分数", T::Field, "查找", 0.5, 0.1, 1.0));
        // 20260921 ZJH 以下四个缺省值由用户 09-21 当场定下（「有些参数要固定：起始角度 0、角度范围 5、
        // 最短轮廓 20、对比度 20」）。它们正是他在现场一个个手调出来、跑得对的那组值——
        // 旧缺省（起始角 -180 / 角度范围 360 / 最短轮廓 0 / 对比度 0=auto）是"安全但慢"的选择，
        // 实测角度范围 360° 比 ±5° 慢 34 倍，而现场来料的姿态窗本来就只有几度。
        // 改缺省**不动 ParamSignature**（那里只签 类型名|下界|上界，不签缺省值），主从不受影响；
        // 已有方案里存着显式值，一个字都不会被改——新缺省只作用于**新建的节点**。
        // 20261102 ZJH 第 1 刀 A5（用户 11-02 看原型对照后选「改成对称 ±5°」）：角度两项从 0 / 5 改成 −5 / 10——
        // 0 起、范围 5 只查 0°～5°（angle_end = start + extent），来料往负方向偏一点就找不到；对称 ±5° 仍是「几度」的窄窗，查找慢约一倍。
        // 同样只作用于新建的节点（存着显式值的老方案不变）；最短轮廓 20、对比度 20 照 09-21 不动
        abi::ParamSpec a0 = dbl("angleStart", "起始角", T::Field, "查找", -5.0, -180.0, 180.0); a0.strSuffix = QStringLiteral("°"); a0.nDecimals = 1; v.push_back(a0);
        // 20261031 ZJH 角度范围：0 到 360 度，缺省 10（20261102 ZJH 第 1 刀 A5：与起始角 −5 合成 ±5°），一位小数
        abi::ParamSpec ae = dbl("angleExtent", "角度范围", T::Field, "查找", 10.0, 0.0, 360.0); ae.strSuffix = QStringLiteral("°"); ae.nDecimals = 1; v.push_back(ae);
        v.push_back(dbl("maxOverlap", "最大重叠", T::Hidden, "查找", 0.5, 0.0, 1.0));   // 20260917 ZJH 挪专家档（缺省 0.5 = HALCON 缺省）
        // 20261031 ZJH 查找个数：1 到 100，缺省 1，提示讲清找多个时单值字段与下游的口径
        v.push_back(integer("numMatches", "查找个数", T::Field, "查找", 1, 1, 100, "最多找几个（缺省 1）。找多个时：行 / 列 / 分数这些单值字段只是排第 1 的那个（按「结果顺序」排），全部的在「（全部）」字段里；"
                  "下游跟着本节点位置量的节点也只量第 1 个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N"));
        abi::ParamSpec sb = spec("sortBy", "结果顺序", T::Expert, "查找", P::Enum, QStringLiteral("score"));   // 20260917 ZJH 挪专家档
        // 20261031 ZJH 结果顺序的显示文字与取值：分数、行、列
        sb.lstEnumText = {QStringLiteral("分数"), QStringLiteral("行"), QStringLiteral("列")}; sb.lstEnumValue = {QStringLiteral("score"), QStringLiteral("row"), QStringLiteral("col")}; v.push_back(sb);
        // 20260928 ZJH ⑤b 逐个检测（设计 2026-09-28-quartz-per-instance-inspection-design.md）：引擎读这个键决定下游逐个跑，算子自己不用它。
        // 放专家档（Ruling ⑤b-u）：现场档九项是用户 09-17 精选的；找得到靠「查找个数」的提示与「只量了第 1 个」的体检提醒
        abi::ParamSpec pi = spec("perInstance", "逐个检测", T::Expert, "查找", P::Bool, false);
        // 20261031 ZJH 悬停说明：逐个检测打开后下游怎么跑、要注意什么
        pi.strTip = QStringLiteral("对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号跟「结果顺序」走，要对得上位置请按行或按列排"); v.push_back(pi);
        // 20260928 ZJH ⑤b P5b 固定穴位（R9 / R11）：三个都藏着，由节点设置窗口的「穴位」页写（示教、增删、容差、核对）
        abi::ParamSpec cav = spec("cavities", "穴位", T::Hidden, "穴位", P::Text, QString());
        // 20261031 ZJH 悬停说明：有穴位即固定穴位模式，穴位跟随输入基准
        cav.strTip = QStringLiteral("示教的穴位（参考系坐标）。有穴位 = 固定穴位模式：找到的个按穴归位，结果按穴排、空穴留位，另判有料穴数与穴位外；"
                                    "穴位跟着输入基准走（有上游基准就跟）"); v.push_back(cav);
        abi::ParamSpec ct = spec("cavityTol", "穴位容差", T::Hidden, "穴位", P::Double, 0.0);  // 20261031 ZJH 穴位容差：隐藏档，缺省 0 = 自动
        // 20261031 ZJH 量程 0 到 100000，一位小数，单位像素
        ct.varMin = 0.0; ct.varMax = 100000.0; ct.nDecimals = 1; ct.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 悬停说明：容差的含义与自动规则
        ct.strTip = QStringLiteral("件中心离穴位多远以内算归这一穴（参考系像素）。0 = 自动：相邻穴最小间距的一半；大于半间距时按半间距算"); v.push_back(ct);
        v.push_back(spec("cavityFp", "穴位示教指纹", T::Hidden, "穴位", P::Text, QString()));                      // 20261031 ZJH 穴位示教指纹：隐藏档文本
        // ---- 现场 / 缩放 ----
        abi::ParamSpec sm = spec("scaleMode", "缩放模式", T::Expert, "缩放", P::Enum, QStringLiteral("none"));   // 20260917 ZJH 整组挪专家档
        // 20260921 ZJH **各向异性是一个已证实的性能陷阱，但保留待用户裁定**。
        // 用户 09-21 在现场把缩放模式设成各向异性之后训练卡住不出来。抓工作线程的栈坐实了位置：
        //   HShapeModel::TrainGenericShapeModel → HRLSort2 / HRLSort / HApplyCountTemplates
        // 烧掉 415 秒 CPU 仍未出来。机制：各向异性要求 HALCON 在**行、列两个方向各 0.9~1.1** 的二维网格上、
        // 为每个金字塔层各建一套模型；乘上占了大半张 20 MP 图的模型区、再乘上轮廓模式提出来的海量 XLD，
        // 就是组合爆炸。而这个能力**五家参考软件一个都没有**（VisionBOX / 创科 / 奥普特 / XXVision / BetterVision）。
        //
        // 我一度直接把这一档删掉，随后撤回，两个理由：
        //   ① 删枚举值**救不了老方案**——ParamSet::validate 在 fromSet 之前就按 lstEnumValue 拒值，
        //      写在 fromSet 里的 aniso→iso 映射根本来不及跑，现场用过各向异性的节点会直接打不开；
        //   ② 砍掉一项现有能力是产品决定，不该由我顺手做掉。
        // 要删的话得连同一条迁移一起做（在方案加载那一层改写，并把受影响的节点列清单交人确认）。
        sm.lstEnumText = {QStringLiteral("不缩放"), QStringLiteral("各向同性"), QStringLiteral("各向异性")}; sm.lstEnumValue = {QStringLiteral("none"), QStringLiteral("iso"), QStringLiteral("aniso")}; v.push_back(sm);
        v.push_back(scaleRange("isoScaleMin", "缩放下限", 0.9, "iso"));  // 20261031 ZJH 各向同性缩放下限，缺省 0.9
        v.push_back(scaleRange("isoScaleMax", "缩放上限", 1.1, "iso"));  // 20261031 ZJH 各向同性缩放上限，缺省 1.1
        v.push_back(scaleRange("scaleRowMin", "行缩放下限", 0.9, "aniso"));  // 20261031 ZJH 各向异性行缩放下限，缺省 0.9
        v.push_back(scaleRange("scaleRowMax", "行缩放上限", 1.1, "aniso"));  // 20261031 ZJH 各向异性行缩放上限，缺省 1.1
        v.push_back(scaleRange("scaleColMin", "列缩放下限", 0.9, "aniso"));  // 20261031 ZJH 各向异性列缩放下限，缺省 0.9
        v.push_back(scaleRange("scaleColMax", "列缩放上限", 1.1, "aniso"));  // 20261031 ZJH 各向异性列缩放上限，缺省 1.1
        // ---- 现场 / 搜索区域（20260912 ZJH A3-T1）----
        // 形状匹配此前对**整幅图**做 FindGenericShapeModel（ShapeMatchTool.cpp 的 run 里直接把 img 交进去）。
        // 在半导体这类超高分辨率相机上（29 MP / 150 MP）这是纯浪费：零件只占视野一小块，金字塔顶层
        // 仍要把整幅扫一遍。加一个可选的搜索区域，打开后先 ReduceDomain 再查找。
        // 缺省 full＝不限，老配方（没有这两个键）行为逐位不变
        abi::ParamSpec smode = spec("searchMode", "搜索范围", T::Field, "查找", P::Enum, QStringLiteral("full"));
        smode.lstEnumText = {QStringLiteral("整幅图"), QStringLiteral("指定区域")};  // 20261031 ZJH 界面显示文字
        smode.lstEnumValue = {QStringLiteral("full"), QStringLiteral("roi")};  // 20261031 ZJH 存盘取值
        smode.strTip = QStringLiteral("指定区域时只在框内搜索，大幅面相机上能省掉大量无谓扫描；区域跟随上游基准坐标系");  // 20261031 ZJH 悬停说明
        v.push_back(smode);  // 20261031 ZJH 收进规格表
        // 20261031 ZJH 搜索区域：现场档、查找组的 ROI，缺省 100×100 的框
        abi::ParamSpec sroi = spec("searchRoi", "搜索区域", T::Field, "查找", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        sroi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH ROI 形状：轴对齐矩形
        sroi.strDependKey = QStringLiteral("searchMode");  // 20261031 ZJH 显隐跟着「搜索范围」走
        sroi.lstShowWhen = {QStringLiteral("roi")};        // 20261031 ZJH 只在指定区域时显示
        // 20260912 ZJH 提示点名「实例中心」而不是「实例」：HALCON 只要模型的参考点落在 domain 内就算命中，
        // 轮廓可以探出框外。框画得刚好贴着零件时会漏掉偏位的那些，留够余量
        sroi.strTip = QStringLiteral("只在这个框内搜索。判据是**实例中心**落在框内，轮廓可以探出框外；框要比零件可能出现的范围留余量");
        v.push_back(sroi);  // 20261031 ZJH 收进规格表
        // ---- 判定 ----
        v.push_back(dbl("scoreMin", "相似度", T::Judge, "判定", 0.7, 0.0, 1.0));
        v.push_back(integer("countMin", "个数下限", T::Judge, "判定", 1, 0, 100, "0 = 不判个数"));                 // 20261031 ZJH 判定档：个数下限，缺省 1
        // ---- 专家 ----
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));   // 20260921 ZJH 本条**不**移进 Hidden：用户 09-18「连线即数据」点名把它提到现场档，
        // 而且它现在是下拉框不是文本框（手填打错字那个问题那次就解决了）。PropertyModel::reload 还会把它强制覆盖成现场档，
        // 这里写 Expert 只是让规格本身诚实——真正生效的是那条覆盖。推翻用户已经做过的决定不在本轮范围内
        // 20260918 ZJH P2（用户 09-18 对照 XXVision）：四个路径参数从裸文本框改成 File 型——属性表会给一个
        // 「文本框 + 浏览…」，用户不必再手敲「assets/工位1/形状匹配.ref.png」这种路径（打错一个字的表现是
        // 运行期报"文件不存在"）。值的语义一个字没变，仍是相对 recipes 的路径字符串，算子侧一行不用改
        v.push_back(pathSpec("refImage", "参考图", T::Hidden, "模型", P::File, "图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)",
                             "训练用的参考图。界面的「训练」按钮会自动把当前工作图存到这里，一般不用手填"));
        // 20261031 ZJH 模型文件：隐藏档，训练完落盘的 .gshm
        v.push_back(pathSpec("modelFile", "模型文件", T::Hidden, "模型", P::File, "模型文件 (*.gshm *.ncm *.dfm *.vam);;所有文件 (*)",
                             "训练完落盘的模型（.gshm）。留空则只存在内存里，换方案或重启就没了"));
        // 20261031 ZJH 掩模文件：隐藏档，由「编辑掩模」写
        v.push_back(pathSpec("maskFile", "掩模文件", T::Hidden, "模型", P::File, "HALCON 区域 (*.hobj);;所有文件 (*)",
                             "参考图上要忽略的区域（.hobj）。用「编辑掩模」按钮在图上画，一般不用手填"));
        // 20261031 ZJH 负区域文件：隐藏档，由「编辑负区域」写
        v.push_back(pathSpec("clutterFile", "负区域文件", T::Hidden, "模型", P::File, "HALCON 区域 (*.hobj);;所有文件 (*)",
                             "参考图上不该出现东西的区域（.hobj）。用「编辑负区域」按钮在图上画"));
        v.push_back(integer("trainRequest", "训练计数", T::Hidden, "模型", 0, 0, 1000000000));  // 20261031 ZJH 训练计数：隐藏档，值一变就重训
        // 20260920 ZJH 多模板（用户 09-20）。Text 存 JSON 数组，空串 = 单模板 = 老行为一个字不变。
        // 为什么不给 ParamType 加 List 一档：那要动 abi 的类型枚举、ParamSignature 的类型名表、
        // 属性表的渲染——为一个算子的需求改全局类型系统不划算。界面侧另给一个「模板列表」对话框来编辑它
        // 20260920 ZJH **不能放「模型」组**：TemplateBundle::templateParamGroups() = {模型,建模,负区域,原点}，
        // 导出/导入是按**组整组搬运**的（exportTemplate 把整组键写进包、装包时 readTemplateBundle 整组读出来放进草稿；20261111 ZJH S5：原来写的 importTemplate 已删除）。
        // templates 若在「模型」组里，装一个单模板包就会把目的地节点的**整张模板清单覆盖掉**，
        // 而且覆盖成源节点那套指向别人资产的路径。单独开一个「多模板」组，不进那张表
        abi::ParamSpec tpl = spec("templates", "模板列表", T::Expert, "多模板", P::Text, QString());
        // 20261031 ZJH 悬停说明：每项有哪些字段，名字必须非空且互不相同
        tpl.strTip = QStringLiteral("多模板：JSON 数组，每项 {name, on, refImage, modelRoi, maskFile, clutterFile}。"
                                    "留空 = 只用上面那一套（单模板）。名字必须非空且互不相同——"
                                    "HALCON 靠它把找到的实例归回是哪个模板匹到的");
        v.push_back(tpl);  // 20261031 ZJH 收进规格表
        // 20260920 ZJH 用户 09-20：**建模方式**。HALCON 的 train_generic_shape_model 的 Template
        // 既可以是一张图，也可以是一组 XLD 轮廓（C++ 绑定里 HXLDCont::TrainGenericShapeModel 就是这条路）。
        //   · 从图像（缺省，老行为一个字不改）——HALCON 自己在训练域里提边缘；
        //   · 从轮廓——先 edges_sub_pix('canny') 提亚像素轮廓，按长度筛掉碎段，只把剩下的喂进去。
        // 后者解决的是"训练域里有纹理/噪点，而用户只想要那几条主轮廓"。与「纹理模板」那套自动逻辑的分工：
        // 纹理模板是**软办法**（加大平滑、抬高阈值把碎段压下去），从轮廓是**硬办法**（按长度直接扔掉）。
        // 硬办法的代价是可能连细节轮廓一起扔掉，所以不做缺省，由用户明确选。
        // 20261103 ZJH 上面这条被用户 11-03 顶掉一半：硬办法照旧不做缺省，但新建节点缺省「自动」——只在碎点多时才用硬办法，干净图不受影响
        // 20260920 ZJH 一条要写明的事实：canny 出来的 XLD **自带 edge_direction 属性**，所以
        // metric 照旧可以用 use_polarity（HALCON 文档 create_shape_model_xld 的 Metric 段明写）。
        // 网上常见的"XLD 建模没有极性、只能 ignore_local_polarity"是错的，而 ignore_local_polarity
        // 按同一页文档会让查找**显著变慢**——我们不退到那一档
        // 20261103 ZJH 用户 11-03「轮廓匹配杂点太多还要人工优化」：加「自动」档、挪到常用档（原在专家档，现场根本看不见）。
        // 自动 = 先按图像训一次，碎段（短于 20 点的轮廓）占首层点数一半以上就改走从轮廓那条（判据与实测见 ShapeMatchTool.cpp 的 kAutoShortShare）。
        // **规格缺省仍是 image**：老方案里缺这个键的节点（09-20 之前存的、仓库自带的演示方案）照旧按从图像理解，不因缺省变了而悄悄重训；
        // 新建节点由界面写 auto（ToolCatalog::newNodeParams）。三个值的顺序：自动排第一（下拉里第一项就是推荐的）
        abi::ParamSpec ms = spec("modelSource", "模板提取", T::Field, "建模", P::Enum, QStringLiteral("image"));
        // 20261031 ZJH 界面显示文字（20261103 ZJH 加「自动」）
        ms.lstEnumText = {QStringLiteral("自动（碎点多就改从轮廓）"), QStringLiteral("从图像"), QStringLiteral("从轮廓（先提边缘再筛）")};
        ms.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("image"), QStringLiteral("contour")};   // 20261031 ZJH 存盘取值（20261103 ZJH 加 auto）
        // 20261031 ZJH 悬停说明：三种建模方式各适合什么图
        ms.strTip = QStringLiteral("自动：先按图像训，训出来碎点多（纹理、颗粒）就自动改从轮廓，干净的图照从图像——新建节点的缺省；"
                                   "从图像：HALCON 自己在训练域里提边缘；"
                                   "从轮廓：先用 Canny 提亚像素轮廓、按长度扔掉碎段，只拿剩下的主轮廓建模——"
                                   "要细调「颗粒度」「最短轮廓长度」时选它（自动档用的是这组参数的当前值）");
        v.push_back(ms);  // 20261031 ZJH 收进规格表
        // 20260920 ZJH 下面四个只在「从轮廓」时露出来：摆一堆当前用不上的参数比少几个参数更让人不知所措
        // （与二值化/边缘图/图像变换三个节点的 strDependKey + lstShowWhen 同一套做法）
        auto whenContour = [](abi::ParamSpec sp) {
            sp.strDependKey = QStringLiteral("modelSource");  // 20261031 ZJH 显隐跟着「模板提取」走
            sp.lstShowWhen = {QStringLiteral("contour")};     // 20261031 ZJH 只在从轮廓时显示
            return sp;  // 20261031 ZJH 交回改好的规格
        };
        // 20260921 ZJH **这一组是今天下午被我误藏进 Hidden 的，现在放回来，并单独成组。**
        // 起因：用户把同一张 20 MP 弧边点阵图丢进华睿 VisionPLUS 的 QuickSearchDemo，画个框、缺省参数、
        // 直接训练就干净地提到了弧边；而我们要他画掩模、调对比度、调金字塔才行。查下来是两件事：
        //   ① 我按"难不难跟操作员解释"砍参数，砍掉的恰好是"决定这个工具能不能用"的这一组；
        //   ② 我们的缺省是"几乎不起作用"的值，人家的缺省是替工业图调好的。
        // 实测（用户那张真图，去掉掩模、只动 edgeAlpha，其余不变）：
        //   edgeAlpha 1.5 → 首层 **322626** 点、训练 25.7 s      ← 整片点阵纹理全进了模型
        //   edgeAlpha 3.0 → 首层   33062 点、训练  4.1 s
        //   edgeAlpha 4.0 → 首层   11062 点、训练  4.3 s      ← 29 倍
        //   （对照：alpha 1.5 + 用户手画的掩模 = 首层 20264 点。**调对 alpha 比画掩模还干净**）
        // 华睿同一组参数的缺省（反汇编 CDlgTrain 的成员初始化对死的，不是猜）：
        //   颗粒度 SetGranularity(double)=4.0[1,19] / 颗粒度细 SetGranularityFine=2.0 /
        //   噪声阈值 SetNoiseThre(uchar)=10[1,255] / 幅值和 SetTotalGradMagThre(long)=500 /
        //   轮廓长度 SetLengthThre(long)=64
        // 单独开一个「轮廓提取」组而不是继续混在「建模」里：它们是**一条流水线**
        // （平滑 → 滞后阈值 → 按长度筛 → 按幅值和筛 → 只留最长的几条），摆在一起才看得懂先后。
        // 名字也跟着对齐直觉：edgeAlpha 原名「轮廓平滑」，改叫「颗粒度」——
        // 它管的就是"多细的东西算细节、多粗的算噪声"，这正是操作员心里的那个量。
        v.push_back(whenContour(dbl("edgeAlpha", "颗粒度", T::Field, "轮廓提取", 4.0, 0.2, 10.0,
                                    "Canny 的高斯 sigma：比这个尺度细的东西会被当噪声抹掉。"
                                    "缺省 4 对齐华睿 VisionPLUS 的同名参数——实测把 20 MP 点阵图的模型点数从 322626 压到 11062。"
                                    "件表面有纹理/点阵就往大调，要保细小轮廓才往小调")));
        // 20261031 ZJH 轮廓低阈：专家档，1 到 255，缺省 20
        v.push_back(whenContour(dbl("edgeLow", "轮廓低阈", T::Expert, "轮廓提取", 20.0, 1.0, 255.0,
                                    "滞后阈值下限。低阈与高阈之间的边缘只有连着高阈边才保留——断头的轮廓靠它接起来")));
        // 20261031 ZJH 轮廓高阈：专家档，1 到 255，缺省 40
        v.push_back(whenContour(dbl("edgeHigh", "轮廓高阈", T::Expert, "轮廓提取", 40.0, 1.0, 255.0,
                                    "滞后阈值上限。常取低阈的 2~3 倍；必须 ≥ 低阈")));
        // 20261031 ZJH 最短轮廓长度：现场档，缺省 64，0 为自动
        v.push_back(whenContour(dbl("minContourLen", "最短轮廓长度", T::Field, "轮廓提取", 64.0, 0.0, 100000.0,
                                    "短于这个长度的轮廓段一律扔掉（纹理、噪点就是这些碎段）。"
                                    "缺省 64 对齐华睿同名参数（用户 09-21 早先定的 20 是在颗粒度还等于 1.5 时定的，"
                                    "颗粒度调到 4 之后碎段本来就少，门槛可以抬高）。"
                                    "0 = 自动按模型区域周长的 1/20 定——**别写死像素数**，换个镜头倍率或分辨率就失效")));
        // 20260921 ZJH 「幅值和」：沿一条轮廓把每点的梯度幅值累加起来，低于门槛的整条扔掉。
        // 这是我们此前**没有**的一种筛法，也是华睿训练页五个参数里唯一我们缺的那个
        // （SetTotalGradMagThre(long)，它的缺省 500）。
        // 为什么长度筛不掉的它能筛掉：长度只看"有多长"、低阈只看"单点够不够亮"，
        // 而纹理碎边常常是**又短又弱**——两个弱筛各自放行，乘起来才拦得住。
        // 实现上不花钱：edges_sub_pix 已经给每个边缘点挂好了 'response'（文档原文
        // "Edge amplitude (gradient magnitude)"），get_contour_attrib_xld 取出来求和即可。
        // 缺省见 ShapeMatchTool::selectContours 里的标定说明
        v.push_back(whenContour(dbl("minContourMag", "幅值和下限", T::Field, "轮廓提取", 0.0, 0.0, 1.0e9,
                                    "沿轮廓累加每点的梯度幅值，低于它的整条扔掉——专治「又短又弱」的纹理碎边"
                                    "（长度筛只看长短、低阈只看单点亮度，都放行它）。"
                                    "0 = 自动：按「平均幅值 ≥ 1.5 × 轮廓低阈」卡——低阈管单点底线，"
                                    "真边的平均亮度应当明显高过底线，纹理碎边正是全程贴着底线过来的。"
                                    "自动档**与长度无关**（否则会把「最短轮廓长度」变成哑钮）。"
                                    "填非 0 = 按绝对幅值和理解，不再做长度归一")));
        // 20261031 ZJH 只保留最长的几条：专家档，0 到 200，缺省 0 不限
        v.push_back(whenContour(integer("keepLongest", "只保留最长的几条", T::Expert, "轮廓提取", 0, 0, 200,
                                        "再从筛剩的里只留最长的 N 条。0 = 不限。"
                                        "注意：只留一条外轮廓时，旋转对称的件（圆、正方形）角度会变得不可分，"
                                        "外形相同内部不同的两种件也会分不开——内部特征正是打破对称、区分型号的东西")));
        // 20260921 ZJH 金字塔层数**放回属性表**（用户 09-21：「金字塔要开放出来」）。
        // 它先前被移进 Hidden，理由是实测：现场手填 2 让 20 MP 图上查找 11652 ms/帧，
        // 改成按模型区短边推出的 6 层是 13.7 ms，分数都是 0.9836 —— 850 倍没换到任何精度。
        // 但"因为容易填错就不让人看见"不是本项目的路子（用户 09-21：「不能自动」）：
        // 控制权归人，软件负责把代价说清楚。所以现在是：
        //   · 缺省 0 = **按模型区短边推出**（clamp(floor(log2(短边/16)),3,6)，见 ShapeMatchTool 的 pyramidLevelsFor）——
        //     这是写死的公式、只看用户画的框、不看图像内容，同一个框到哪都是同一个数；
        //   · 填非 0 = 照填的来。
        // 提示里直接写上那两个实测数字，让"填小了很贵"这件事在填的当场就看得见
        v.push_back(integer("numLevels", "金字塔层数", T::Field, "建模", 0, 0, 10,
                            "0 = 按模型区短边自动推出（推荐）。层数越少粗搜越贵："
                            "20 MP 图上实测 2 层 = 11652 ms/帧，6 层 = 13.7 ms，分数相同"));
        // 20261031 ZJH 对比度（高阈）：专家档，0 到 255，缺省 20
        v.push_back(integer("contrast", "对比度", T::Expert, "建模", 20, 0, 255,
                            "0 = 由软件按参考图估；滞后阈值的高阈。缺省 20 是用户 09-21 在现场定下的值"));
        // 20261031 ZJH 对比度低阈：隐藏档，缺省 0 自动
        v.push_back(integer("contrastLow", "对比度（低阈）", T::Hidden, "建模", 0, 0, 255, "0 = auto；必须 ≤ 高阈"));
        // 20261031 ZJH 最小对比度：隐藏档，缺省 0 自动
        v.push_back(integer("minContrast", "最小对比度", T::Hidden, "建模", 0, 0, 255, "0 = auto；查找时边缘至少要有的对比度，抗噪用；必须 ≤ 低阈（低阈为 0 时 ≤ 高阈）"));
        // 20260917 ZJH 纹理模板（用户 09-17：20 MP 红外同轴光图上训出 549243 点 / 89610 条轮廓，全是点阵纹理）。HALCON 的自动对比度是
        // 「把模型和噪声分开」，分不开纹理：那批图纹理梯度 p90 = 77、轮廓平均 68，在梯度轴上重叠。缺省 auto：自动训完若首层点数超过
        // 模型区域周长的 10 倍（纹理特征），改成「平滑逐级加大 → 高阈 = 平滑后梯度 p99.5、低阈 0.7×高阈 → 最小段长 = 周长/200」重训，
        // 直到点数落到周长 3 倍以内；干净的件一个数都不变（实测 brake_disk / 合成件不触发）。真图：830 点 / 30 条轮廓、8 层，
        // ±180° 0.011 s，参考图 0.993、另一件 0.912。手填的对比度 / 平滑 / 最小段长优先于自动
        abi::ParamSpec tm = spec("textureMode", "纹理模板", T::Hidden, "建模", P::Enum, QStringLiteral("auto"));
        tm.lstEnumText = {QStringLiteral("自动"), QStringLiteral("关")};  // 20261031 ZJH 界面显示文字
        tm.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("off")};  // 20261031 ZJH 存盘取值
        // 20261031 ZJH 悬停说明：自动档何时触发、做些什么
        tm.strTip = QStringLiteral("自动：模型点数远超区域周长（件表面有纹理/点阵）时，自动平滑参考图、按梯度分位数定阈值并滤掉碎段重训，只留轮廓；"
                                   "关 = 纯 HALCON 行为");
        v.push_back(tm);  // 20261031 ZJH 收进规格表
        // 20261031 ZJH 模板平滑：专家档，0 到 11，缺省 0 自动
        v.push_back(integer("templateSmooth", "模板平滑", T::Expert, "建模", 0, 0, 11, "高斯尺寸，0 或 ≥3 的奇数；0 = 自动（纹理模板时逐级 3→9 试）。训练与查找两侧同做"));
        // 20261031 ZJH 最小段长：专家档，0 到 1000，缺省 0 自动
        v.push_back(integer("minSize", "最小段长", T::Expert, "建模", 0, 0, 1000, "短于它的轮廓碎段不进模型（HALCON min_size）；0 = 自动"));
        // 20261031 ZJH 明暗极性：专家档，三选一，缺省使用极性
        abi::ParamSpec po = spec("polarity", "明暗", T::Expert, "建模", P::Enum, QStringLiteral("use_polarity"));
        // 20261031 ZJH 界面显示文字
        po.lstEnumText = {QStringLiteral("使用极性"), QStringLiteral("忽略全局极性"), QStringLiteral("忽略局部极性")};
        // 20261031 ZJH 存盘取值，对应 HALCON 的 metric
        po.lstEnumValue = {QStringLiteral("use_polarity"), QStringLiteral("ignore_global_polarity"), QStringLiteral("ignore_local_polarity")}; v.push_back(po);
        // 20261031 ZJH 最大形变：隐藏档，0 到 32 像素，缺省 0 不允许
        v.push_back(integer("maxDeformation", "最大形变", T::Hidden, "建模", 0, 0, 32, "像素；0 = 不允许形变"));
        v.push_back(dbl("greediness", "贪婪度", T::Hidden, "查找", 0.9, 0.0, 1.0));  // 20261031 ZJH 贪婪度：隐藏档，缺省 0.9
        // 20261031 ZJH 亚像素：隐藏档，缺省最小二乘（高）
        abi::ParamSpec sp = spec("subpixel", "亚像素", T::Hidden, "查找", P::Enum, QStringLiteral("least_squares_high"));
        // 20261031 ZJH 五档的界面显示文字
        sp.lstEnumText = {QStringLiteral("无"), QStringLiteral("插值"), QStringLiteral("最小二乘"), QStringLiteral("最小二乘（高）"), QStringLiteral("最小二乘（极高）")};
        // 20261031 ZJH 五档的存盘取值，对应 HALCON 的 subpixel
        sp.lstEnumValue = {QStringLiteral("none"), QStringLiteral("interpolation"), QStringLiteral("least_squares"), QStringLiteral("least_squares_high"), QStringLiteral("least_squares_very_high")}; v.push_back(sp);
        // 20261031 ZJH 单帧查找上限：隐藏档，0 到 60000 毫秒，0 为自动 10 秒兜底
        v.push_back(integer("timeoutMs", "单帧查找上限", T::Hidden, "查找", 0, 0, 60000, "毫秒；0 = 自动（10 秒兜底）。超时按「未找到」处理，绝不无限期等待"));
        // 20261031 ZJH 原点行偏移：专家档，相对训练域重心
        v.push_back(dbl("originRow", "定位点行偏移", T::Expert, "原点", 0.0, -10000.0, 10000.0, "相对训练域重心，参考图方向，像素"));
        v.push_back(dbl("originCol", "定位点列偏移", T::Expert, "原点", 0.0, -10000.0, 10000.0));  // 20261031 ZJH 原点列偏移：专家档，相对训练域重心
        // 20261031 ZJH 杂波对比度：隐藏档，缺省 0 自动
        v.push_back(integer("clutterContrast", "杂波对比度", T::Hidden, "负区域", 0, 0, 255, "0 = auto；必须 ≥ 最小对比度"));
        // 20260908 ZJH 收尾波 C3：tip 补「仅在负区域文件非空时生效」——这个键在属性表里是**常显**的，
        // 但算子只在 m_bClutter（即 clutterFile 非空）时才把它下发成 max_clutter（ShapeMatchTool::train）。
        // 本该按 lstShowWhen 隐藏，可 lstShowWhen 只能表达「依赖键 == 某枚举值」、判断不了「某 Text 键非空」
        // （终审 M3 判为能力缺口而非实现遗漏，spec §4.3 已按此勘误），只能退而在 tip 里说清，
        // 免得用户改了这个数却看不到任何效果、以为参数没生效
        v.push_back(dbl("maxClutter", "杂波上限", T::Hidden, "负区域", 0.1, 0.0, 1.0, "负区域内杂波分数超过它的实例被剔除；仅在负区域文件非空时生效"));
        return v;  // 20261031 ZJH 交回整张规格表
    }();
    return s_vecSpecs;  // 20261031 ZJH 交回静态规格表
}
// 20261031 ZJH 校验并读进成员：先填进局部对象，全部校验通过才整体覆盖，失败不改成员
bool ShapeMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 校验会钳位、填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "ShapeMatch")) return false;  // 20261031 ZJH 单键校验：越界钳位落日志，被拒就原样返回
    // 20260907 ZJH 修复轮 1（终审 Important）：先解析进本地临时对象 p，全部区间校验通过才整体赋回 *this。
    // 起因：fromJson 没有返回值通道给调用方，如果像旧写法那样一边解析一边直接写 m_* 成员、校验又排在赋值
    // 之后才做，一旦某条区间检查失败就会中途 return false，*this 已经被前面的键改写、只差没改后面几个键——
    // 停在"部分新值 + 部分旧值"的半成品状态，比整体保留旧值更糟（旧值至少自洽，能继续正常跑）。applyParams
    // 那条路径本来就安全（外面套了一层 next 局部对象），这里补齐 fromSet 自身的事务性，两条调用路径都不再
    // 依赖"调用方记得包一层"。p 从默认构造开始而不是拷贝 *this：validate() 已经把 c 里所有键都补成了缺省值
    // （缺键填 varDefault），不存在"某个键漏读、沿用 *this 旧值"的情况，默认构造更直白
    ShapeMatchParams p;
    p.m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    p.m_strRefImage = c.value(QStringLiteral("refImage")).toString();    // 20261031 ZJH 参考图路径
    p.m_strModelFile = c.value(QStringLiteral("modelFile")).toString();  // 20261031 ZJH 模型文件路径
    p.m_strMaskFile = c.value(QStringLiteral("maskFile")).toString();    // 20261031 ZJH 掩模文件
    p.m_strClutterFile = c.value(QStringLiteral("clutterFile")).toString();  // 20261031 ZJH 负区域文件
    p.m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();     // 20261031 ZJH 训练计数
    // 20261109 ZJH R1：模型区域两种存法都认（rect2 五键 = 旋转框；否则老四键原样、等价转角 0，缺键得 0 同改前）
    p.m_roi = abi::modelBoxOf(c.value(QStringLiteral("modelRoi")).toMap());
    // 20260912 ZJH A3-T1：搜索范围与搜索区域。与 modelRoi 同样是 rect1，读法一致
    p.m_strSearchMode = c.value(QStringLiteral("searchMode")).toString();
    const QVariantMap sr = c.value(QStringLiteral("searchRoi")).toMap();  // 20261031 ZJH 搜索区域的 JSON 对象
    // 20261031 ZJH 搜索区域左上角的行、列
    p.m_searchRoi.dR1 = sr.value(QStringLiteral("r1")).toDouble(); p.m_searchRoi.dC1 = sr.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 搜索区域右下角的行、列
    p.m_searchRoi.dR2 = sr.value(QStringLiteral("r2")).toDouble(); p.m_searchRoi.dC2 = sr.value(QStringLiteral("c2")).toDouble();
    p.m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();       // 20261031 ZJH 最低分数
    p.m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();   // 20261031 ZJH 起始角（度）
    p.m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();  // 20261031 ZJH 角度范围（度）
    p.m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();    // 20261031 ZJH 最大重叠
    p.m_nNumMatches = c.value(QStringLiteral("numMatches")).toInt();      // 20261031 ZJH 查找个数
    p.m_bPerInstance = c.value(QStringLiteral("perInstance")).toBool();   // 20260928 ZJH ⑤b：引擎读，算子只保存
    p.m_strCavities = c.value(QStringLiteral("cavities")).toString();     // 20260928 ZJH ⑤b P5b：固定穴位
    p.m_dCavityTol = c.value(QStringLiteral("cavityTol")).toDouble();     // 20261031 ZJH 穴位容差
    p.m_strCavityFp = c.value(QStringLiteral("cavityFp")).toString();     // 20261031 ZJH 穴位示教指纹
    p.m_strSortBy = c.value(QStringLiteral("sortBy")).toString();         // 20261031 ZJH 结果顺序
    p.m_nCountMin = c.value(QStringLiteral("countMin")).toInt();          // 20261031 ZJH 个数下限
    p.m_strScaleMode = c.value(QStringLiteral("scaleMode")).toString();   // 20261031 ZJH 缩放模式
    // 20261031 ZJH 各向同性缩放上下限
    p.m_dIsoScaleMin = c.value(QStringLiteral("isoScaleMin")).toDouble(); p.m_dIsoScaleMax = c.value(QStringLiteral("isoScaleMax")).toDouble();
    // 20261031 ZJH 各向异性行缩放上下限
    p.m_dScaleRowMin = c.value(QStringLiteral("scaleRowMin")).toDouble(); p.m_dScaleRowMax = c.value(QStringLiteral("scaleRowMax")).toDouble();
    // 20261031 ZJH 各向异性列缩放上下限
    p.m_dScaleColMin = c.value(QStringLiteral("scaleColMin")).toDouble(); p.m_dScaleColMax = c.value(QStringLiteral("scaleColMax")).toDouble();
    p.m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();  // 20261031 ZJH 金字塔层数
    p.m_nContrast = c.value(QStringLiteral("contrast")).toInt();    // 20261031 ZJH 对比度（高阈）
    p.m_nContrastLow = c.value(QStringLiteral("contrastLow")).toInt();  // 20261031 ZJH 对比度低阈
    p.m_nMinContrast = c.value(QStringLiteral("minContrast")).toInt();  // 20261031 ZJH 最小对比度
    p.m_strTextureMode = c.value(QStringLiteral("textureMode")).toString();  // 20261031 ZJH 纹理模板开关
    p.m_nTemplateSmooth = c.value(QStringLiteral("templateSmooth")).toInt();  // 20261031 ZJH 模板平滑
    p.m_nMinSize = c.value(QStringLiteral("minSize")).toInt();                // 20261031 ZJH 最小段长
    p.m_strPolarity = c.value(QStringLiteral("polarity")).toString();         // 20261031 ZJH 明暗极性
    p.m_nMaxDeformation = c.value(QStringLiteral("maxDeformation")).toInt();  // 20261031 ZJH 最大形变
    p.m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();       // 20261031 ZJH 贪婪度
    p.m_strSubpixel = c.value(QStringLiteral("subpixel")).toString();         // 20261031 ZJH 亚像素档
    p.m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();            // 20261031 ZJH 单帧查找上限（毫秒）
    // 20261031 ZJH 原点行、列偏移
    p.m_dOriginRow = c.value(QStringLiteral("originRow")).toDouble(); p.m_dOriginCol = c.value(QStringLiteral("originCol")).toDouble();
    p.m_nClutterContrast = c.value(QStringLiteral("clutterContrast")).toInt();  // 20261031 ZJH 杂波对比度
    p.m_dMaxClutter = c.value(QStringLiteral("maxClutter")).toDouble();         // 20261031 ZJH 杂波上限
    // 20260920 ZJH 用户 09-20「从轮廓建模」
    p.m_strModelSource = c.value(QStringLiteral("modelSource")).toString();
    p.m_dEdgeAlpha = c.value(QStringLiteral("edgeAlpha")).toDouble();           // 20261031 ZJH 颗粒度
    p.m_dEdgeLow = c.value(QStringLiteral("edgeLow")).toDouble();               // 20261031 ZJH 轮廓低阈
    p.m_dEdgeHigh = c.value(QStringLiteral("edgeHigh")).toDouble();             // 20261031 ZJH 轮廓高阈
    p.m_dMinContourLen = c.value(QStringLiteral("minContourLen")).toDouble();   // 20261031 ZJH 最短轮廓长度
    p.m_dMinContourMag = c.value(QStringLiteral("minContourMag")).toDouble();   // 20260921 ZJH 幅值和下限
    p.m_nKeepLongest = c.value(QStringLiteral("keepLongest")).toInt();          // 20261031 ZJH 只保留最长的几条
    // 20260920 ZJH 多模板
    p.m_strTemplates = c.value(QStringLiteral("templates")).toString();
    if (!p.m_strTemplates.trimmed().isEmpty()) {  // 20261031 ZJH 填了多模板：逐项核合法性
        QJsonParseError je{};                     // 20261031 ZJH JSON 解析错误的详情
        const QJsonDocument doc = QJsonDocument::fromJson(p.m_strTemplates.toUtf8(), &je);  // 20261031 ZJH 解析模板列表
        if (je.error != QJsonParseError::NoError || !doc.isArray()) {                       // 20261031 ZJH 解析出错，或顶层不是数组
            // 20261031 ZJH 带上解析器给的原因
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "模板列表不是合法的 JSON 数组：%1").arg(je.errorString());
            return false;  // 20261031 ZJH 拒绝，参数一个都不改
        }
        // 20260920 ZJH 名字必须**非空且互不相同**——这不是我们的洁癖，是 HALCON 的硬要求：
        // find_generic_shape_model 的文档明写「各模型必须设不同的 model_identifier，否则抛异常」。
        // 拦在参数这一关，比让现场看见一句英文异常好得多
        QSet<QString> setNames;
        QSet<QString> setStems;  // 20261031 ZJH 已见过的参考图主干名
        int nOn = 0;             // 20261031 ZJH 启用的模板数
        const QJsonArray arr = doc.array();  // 20261031 ZJH 模板数组
        // 20261031 ZJH 逐项核名字与参考图主干名
        for (int i = 0; i < arr.size(); ++i) {
            const QJsonObject o = arr.at(i).toObject();  // 20261031 ZJH 第 i 项
            const QString strName = o.value(QStringLiteral("name")).toString().trimmed();  // 20261031 ZJH 模板名，去首尾空白
            if (strName.isEmpty()) {                     // 20261031 ZJH 没有名字
                // 20261031 ZJH 点名第几项没有名字（从 1 数）
                if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "模板列表第 %1 项没有名字：名字是 HALCON 区分「这个实例是哪个模板匹到的」的唯一凭据").arg(i + 1);
                return false;  // 20261031 ZJH 拒绝
            }
            if (setNames.contains(strName)) {  // 20261031 ZJH 名字与前面的重复
                // 20261031 ZJH 点名重复的模板名
                if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "模板名「%1」重复了：HALCON 要求各模板的标识互不相同，否则查找时直接抛异常").arg(strName);
                return false;                  // 20261031 ZJH 拒绝
            }
            setNames.insert(strName);          // 20261031 ZJH 记下这个名字
            // 20260920 ZJH **资产主干名也必须两两不同**。主干名是参考图路径去掉最后一个扩展名
            // （assetStemOf 的规则），所以两个模板指向**同一张参考图**（"同一张照片上框两个特征"正是
            // 多模板最常见的用法之一）就会撞同一个 stem，三份资产互相覆盖：A 训完 B 盖掉 A，
            // 下次 loadModel 对 A 比摘要必然不等 → 重训 A → 又把 B 盖回去，每次 applyParams 都全量重训，
            // 盘上永远只有最后一份。这条不拦住，就是一条必然被现场踩到的数据覆盖路
            const QString strRef = o.value(QStringLiteral("refImage")).toString();
            const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
            // 20260929 ZJH 最后一个路径分隔符，两种分隔符都认
            const qsizetype nSlash = qMax(strRef.lastIndexOf(QLatin1Char('/')), strRef.lastIndexOf(QLatin1Char('\\')));
            const QString strStem = nDot > nSlash ? strRef.left(nDot) : strRef;  // 20261031 ZJH 点在最后一个分隔符之后才算扩展名，去掉它得主干名
            if (!strStem.isEmpty() && setStems.contains(strStem)) {              // 20261031 ZJH 主干名与前面某个模板相同
                // 20261031 ZJH 点名撞车的模板与主干名，提示各用一张参考图
                if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "模板「%1」与前面某个模板的参考图主干名相同（%2）："
                                                 "两者的模型/轮廓/摘要三份资产会互相覆盖——请各自用一张单独的参考图")
                                      .arg(strName, strStem);
                return false;  // 20261031 ZJH 拒绝
            }
            setStems.insert(strStem);  // 20261031 ZJH 记下这个主干名
            if (o.value(QStringLiteral("on")).toBool(true)) ++nOn;  // 20261031 ZJH 缺键按启用，计入启用数
        }
        if (arr.isEmpty()) {           // 20261031 ZJH 空数组
            // 20261031 ZJH 说明要么填至少一个模板、要么留空
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "模板列表是空数组：要么填至少一个模板，要么把这一项留空（留空 = 用上面那套单模板）");
            return false;              // 20261031 ZJH 拒绝
        }
        // 20260920 ZJH 一个都没勾**不在这里拒绝**：用户正在逐个取消勾选的中途会路过这个状态，
        // 为它拒绝整份参数提交会让人没法编辑。留给 run() 报 ConfigError——那时才是真的跑不了
        (void)nOn;
    }
    // 20260920 ZJH 跨键校验：Canny 高阈必须 ≥ 低阈。写反了滞后阈值接不上断头的轮廓，
    // 表现是「提出来全是碎段、怎么调最短长度都筛不出主轮廓」——跑得通但结果悄悄变差，当场拒绝
    if (p.m_strModelSource == QLatin1String("contour") && p.m_dEdgeLow > p.m_dEdgeHigh) {
        // 20261031 ZJH 写出两个阈值，并说明滞后阈值为何要高阈在上
        if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "轮廓低阈（%1）不能高于高阈（%2）：滞后阈值要求高阈在上，否则接不上断头的轮廓")
                              .arg(p.m_dEdgeLow, 0, 'f', 0).arg(p.m_dEdgeHigh, 0, 'f', 0);
        return false;  // 20261031 ZJH 拒绝
    }
    p.m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();  // 20261031 ZJH 判定的相似度下限
    // 20260907 ZJH 两键区间关系 validate 管不了（它只按单键 varMin/varMax 钳）；这里用 fail-closed 写法 !(a <= b)，NaN 也拦住。
    // 检查全部对着局部对象 p 的成员做，*this 此刻还是改动前的旧值，任何一条不满足都能直接 return false 而不留手尾
    if (p.m_strScaleMode == QStringLiteral("iso") && !(p.m_dIsoScaleMin <= p.m_dIsoScaleMax)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "isoScaleMin 必须 ≤ isoScaleMax"); return false; }
    if (p.m_strScaleMode == QStringLiteral("aniso")) {  // 20261031 ZJH 各向异性：行、列两个方向各自核上下限
        // 20261031 ZJH 行缩放下限大于上限（或为 NaN）：拒绝
        if (!(p.m_dScaleRowMin <= p.m_dScaleRowMax)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "scaleRowMin 必须 ≤ scaleRowMax"); return false; }
        // 20261031 ZJH 列缩放下限大于上限（或为 NaN）：拒绝
        if (!(p.m_dScaleColMin <= p.m_dScaleColMax)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "scaleColMin 必须 ≤ scaleColMax"); return false; }
    }
    // 20261031 ZJH 两个阈值都手填、且低阈高于高阈：拒绝
    if (p.m_nContrastLow > 0 && p.m_nContrast > 0 && p.m_nContrastLow > p.m_nContrast) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "contrastLow 必须 ≤ contrast（高阈）"); return false; }
    // 20261031 ZJH 两者都手填、且杂波对比度低于最小对比度：拒绝
    if (p.m_nClutterContrast > 0 && p.m_nMinContrast > 0 && p.m_nClutterContrast < p.m_nMinContrast) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "clutterContrast 必须 ≥ minContrast"); return false; }
    // 20260917 ZJH 高斯尺寸只认 0 或 ≥3 的奇数（HALCON gauss_filter 的合法尺寸）；单键范围管不了「奇偶」，这里补
    if (p.m_nTemplateSmooth != 0 && (p.m_nTemplateSmooth < 3 || p.m_nTemplateSmooth % 2 == 0)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "templateSmooth 必须是 0 或 ≥3 的奇数（3/5/7/9/11）"); return false; }
    // 20260917 ZJH 大图训练失败复盘（红外同轴光 AA 区 20 MP 图，现场设了低阈 10 / 高阈 50 / 最小对比度 30）：HALCON 在训练时抛
    // #8675「Neither contrast_low nor contrast_high can be smaller than min_contrast」，用户只看到一句英文。这条关系原来没拦。
    // 低阈 0 = auto 时算子把低阈设成高阈（applyTrainParams 的 nLow），所以等效低阈 = contrastLow>0 ? contrastLow : contrast；
    // 两个阈值都是 auto 时 HALCON 自己估阈值、会照顾 min_contrast，不拦
    const int nEffLow = p.m_nContrastLow > 0 ? p.m_nContrastLow : p.m_nContrast;
    if (p.m_nMinContrast > 0 && nEffLow > 0 && p.m_nMinContrast > nEffLow) {  // 20261031 ZJH 最小对比度手填、且高过等效低阈
        // 20261031 ZJH 写出两个值，点名 HALCON 8675 号错误并给出两种改法
        if (pErr) *pErr = QCoreApplication::translate("ShapeMatchParams", "minContrast（%1）必须 ≤ 对比度低阈（%2）：查找时要求的最小对比度不能比建模时提边的阈值还高（HALCON #8675）——把最小对比度调低，或把阈值设为 0 让 HALCON 自动估")
                              .arg(p.m_nMinContrast).arg(nEffLow);
        return false;  // 20261031 ZJH 拒绝
    }
    // 20260907 ZJH 全部校验通过，才整体覆盖 *this；上面任何一条 return false 之前 *this 都没被动过
    *this = p;
    return true;  // 20261031 ZJH 全部通过，已整体覆盖
}
// 20261031 ZJH 把多模板 JSON 翻成条目，合法性已在校验读入时拦过
QVector<TemplateEntry> ShapeMatchParams::templateList() const {
    // 20260920 ZJH 空串 = 单模板模式，返回空表；算子看到空表就照旧走 currentSpec() 那条路。
    // 这里**不再校验**（合法性在 fromSet 里已经拦过一遍），只负责把合法的 JSON 翻成条目
    QVector<TemplateEntry> vec;
    const QString strRaw = m_strTemplates.trimmed();  // 20261031 ZJH 去首尾空白的原文
    if (strRaw.isEmpty()) return vec;                 // 20261031 ZJH 单模板模式：空表
    const QJsonDocument doc = QJsonDocument::fromJson(strRaw.toUtf8());  // 20261031 ZJH 解析
    if (!doc.isArray()) return vec;                   // 20261031 ZJH 不是数组（防御）：空表
    // 20261031 ZJH 逐项翻成条目
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();           // 20261031 ZJH 这一项
        TemplateEntry e;  // 20261031 ZJH 条目
        e.strName = o.value(QStringLiteral("name")).toString().trimmed();  // 20261031 ZJH 模板名
        e.bOn = o.value(QStringLiteral("on")).toBool(true);   // 缺键按启用：手写 JSON 时少打一个键不该让模板静默消失
        e.strRefImage = o.value(QStringLiteral("refImage")).toString();    // 20261031 ZJH 参考图路径
        // 20261031 ZJH 模型区域（20261109 ZJH R1：每份模板的框同节点级那个一样能转，两种存法都认）
        e.roi = abi::modelBoxOf(o.value(QStringLiteral("modelRoi")).toObject().toVariantMap());
        e.strMaskFile = o.value(QStringLiteral("maskFile")).toString();        // 20261031 ZJH 掩模文件
        e.strClutterFile = o.value(QStringLiteral("clutterFile")).toString();  // 20261031 ZJH 负区域文件
        // 20260920 ZJH 原点十字：**键在才算数**。缺键 = 没拖过 = 老行为（原点 = 质心 + 节点级偏移）。
        // 不能用「值为 0 就算没设」来判——(0,0) 是参考图左上角，是一个合法的十字位置
        if (o.contains(QStringLiteral("origin"))) {
            const QJsonObject g = o.value(QStringLiteral("origin")).toObject();  // 20261031 ZJH 原点十字的 JSON 对象
            e.bHasOrigin = true;  // 20261031 ZJH 拖过十字
            e.dOriginRow = g.value(QStringLiteral("row")).toDouble();            // 20261031 ZJH 十字的行（参考图绝对像素）
            e.dOriginCol = g.value(QStringLiteral("col")).toDouble();            // 20261031 ZJH 十字的列（参考图绝对像素）
        }
        vec.push_back(e);  // 20261031 ZJH 收下这一条
    }
    return vec;            // 20261031 ZJH 交回全部条目
}

// 20261031 ZJH 判模型来源是否变了：盘上换了一份模型，重读即可
bool ShapeMatchParams::modelSourceDiffers(const ShapeMatchParams& o) const {
    // 20261031 ZJH 参考图、模型文件、训练计数三项任一不同即为真
    return m_strRefImage != o.m_strRefImage || m_strModelFile != o.m_strModelFile || m_nTrainRequest != o.m_nTrainRequest;
}
// 20261031 ZJH 判建模输入是否变了：盘上那份模型已过期，要重训或作废
bool ShapeMatchParams::modelBuildInputsDiffer(const ShapeMatchParams& o) const {
    // 20261031 ZJH 逐项比全部建模期的键，任一不同即为真
    return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
        // 20261109 ZJH R1：转角与旋转框的中心 / 半长同样是建模输入（只转不挪，四角摆正后的范围可能一个都不变）
        || m_roi.dPhi != o.m_roi.dPhi || m_roi.dRow != o.m_roi.dRow || m_roi.dCol != o.m_roi.dCol || m_roi.dLen1 != o.m_roi.dLen1 || m_roi.dLen2 != o.m_roi.dLen2
        || m_strMaskFile != o.m_strMaskFile || m_strClutterFile != o.m_strClutterFile
        || m_strScaleMode != o.m_strScaleMode
        || m_dIsoScaleMin != o.m_dIsoScaleMin || m_dIsoScaleMax != o.m_dIsoScaleMax
        || m_dScaleRowMin != o.m_dScaleRowMin || m_dScaleRowMax != o.m_dScaleRowMax || m_dScaleColMin != o.m_dScaleColMin || m_dScaleColMax != o.m_dScaleColMax
        || m_nNumLevels != o.m_nNumLevels || m_nContrast != o.m_nContrast || m_nContrastLow != o.m_nContrastLow || m_nMinContrast != o.m_nMinContrast
        || m_strPolarity != o.m_strPolarity || m_nMaxDeformation != o.m_nMaxDeformation
        || m_dOriginRow != o.m_dOriginRow || m_dOriginCol != o.m_dOriginCol
        || m_nClutterContrast != o.m_nClutterContrast || m_dMaxClutter != o.m_dMaxClutter
        || m_strTextureMode != o.m_strTextureMode || m_nTemplateSmooth != o.m_nTemplateSmooth || m_nMinSize != o.m_nMinSize   // 20260917 ZJH 纹理模板三键
        // 20260920 ZJH 从轮廓建模六键**必须**进这个判据。漏掉的后果不是报错而是**静默无效**：
        // applyParams 会走「只改了查找期键」那条快路，把这几个键当成查找参数写进模型（它们根本不是），
        // 于是用户把建模方式切到「从轮廓」、或把 Canny 阈值调了一遍，模型纹丝不动、画面毫无变化。
        // 这正是本算子一路在防的那类错——「跑得通但结果悄悄不对」
        || m_strModelSource != o.m_strModelSource
        || m_dEdgeAlpha != o.m_dEdgeAlpha || m_dEdgeLow != o.m_dEdgeLow || m_dEdgeHigh != o.m_dEdgeHigh
        || m_dMinContourLen != o.m_dMinContourLen || m_nKeepLongest != o.m_nKeepLongest
        // 20260921 ZJH 幅值和下限是第七个。**我第一版就漏在这里**：键进了 buildInputsJson 的摘要、
        // 也真的参与筛选，唯独没进这个判据——于是改它走的是查找期快路，模型纹丝不动、摘要也不变，
        // 表现正是上面那段注释警告过的「静默无效」。闸门当场照出来（新用例 ① 与 ② 同时红），
        // 这就是那两条断言存在的理由
        || m_dMinContourMag != o.m_dMinContourMag
        // 20260920 ZJH 模板列表改了当然要重训——加/删/改名/换参考图/挪区域全在这一个字符串里。
        // 逐字比整串而不是逐项比：这串是用户在界面上编出来的，任何一处不同都意味着模型集合变了
        || m_strTemplates != o.m_strTemplates;
}
// 20261031 ZJH 全部成员写回 JSON，键与规格一致，存盘再打开不丢
void ShapeMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("refImage"), m_strRefImage);    // 20261031 ZJH 参考图路径
    o.insert(QStringLiteral("modelFile"), m_strModelFile);  // 20261031 ZJH 模型文件路径
    o.insert(QStringLiteral("maskFile"), m_strMaskFile);    // 20261031 ZJH 掩模文件
    o.insert(QStringLiteral("clutterFile"), m_strClutterFile);  // 20261031 ZJH 负区域文件
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);  // 20261031 ZJH 训练计数
    // 20261031 ZJH 模型区域写成 rect1 的四个坐标（20261109 ZJH R1：按原样写——老四键还是四键、旋转框写 rect2 五键，存盘往返逐位不变）
    o.insert(QStringLiteral("modelRoi"), QJsonObject::fromVariantMap(abi::modelBoxMap(m_roi)));
    // 20260912 ZJH A3-T1 照常落盘；老配方缺这两个键时 validate 填 specs() 缺省（full + 100×100 框，不起作用）
    o.insert(QStringLiteral("searchMode"), m_strSearchMode);
    // 20261031 ZJH 搜索区域写成 rect1 的四个坐标
    o.insert(QStringLiteral("searchRoi"), QJsonObject{{"r1", m_searchRoi.dR1}, {"c1", m_searchRoi.dC1}, {"r2", m_searchRoi.dR2}, {"c2", m_searchRoi.dC2}});
    o.insert(QStringLiteral("minScore"), m_dMinScore);  // 20261031 ZJH 最低分数
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);  // 20261031 ZJH 起始角
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);   // 20261031 ZJH 角度范围
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);     // 20261031 ZJH 最大重叠
    o.insert(QStringLiteral("numMatches"), m_nNumMatches);     // 20261031 ZJH 查找个数
    o.insert(QStringLiteral("perInstance"), m_bPerInstance);   // 20260928 ZJH ⑤b
    o.insert(QStringLiteral("cavities"), m_strCavities);       // 20260928 ZJH ⑤b P5b
    o.insert(QStringLiteral("cavityTol"), m_dCavityTol);       // 20261031 ZJH 穴位容差
    o.insert(QStringLiteral("cavityFp"), m_strCavityFp);       // 20261031 ZJH 穴位示教指纹
    o.insert(QStringLiteral("sortBy"), m_strSortBy);           // 20261031 ZJH 结果顺序
    o.insert(QStringLiteral("countMin"), m_nCountMin);         // 20261031 ZJH 个数下限
    o.insert(QStringLiteral("scaleMode"), m_strScaleMode);     // 20261031 ZJH 缩放模式
    // 20261031 ZJH 各向同性缩放上下限
    o.insert(QStringLiteral("isoScaleMin"), m_dIsoScaleMin); o.insert(QStringLiteral("isoScaleMax"), m_dIsoScaleMax);
    // 20261031 ZJH 各向异性行缩放上下限
    o.insert(QStringLiteral("scaleRowMin"), m_dScaleRowMin); o.insert(QStringLiteral("scaleRowMax"), m_dScaleRowMax);
    // 20261031 ZJH 各向异性列缩放上下限
    o.insert(QStringLiteral("scaleColMin"), m_dScaleColMin); o.insert(QStringLiteral("scaleColMax"), m_dScaleColMax);
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);  // 20261031 ZJH 金字塔层数
    o.insert(QStringLiteral("contrast"), m_nContrast);    // 20261031 ZJH 对比度（高阈）
    o.insert(QStringLiteral("contrastLow"), m_nContrastLow);  // 20261031 ZJH 对比度低阈
    o.insert(QStringLiteral("minContrast"), m_nMinContrast);  // 20261031 ZJH 最小对比度
    o.insert(QStringLiteral("textureMode"), m_strTextureMode);  // 20261031 ZJH 纹理模板开关
    o.insert(QStringLiteral("templateSmooth"), m_nTemplateSmooth);  // 20261031 ZJH 模板平滑
    o.insert(QStringLiteral("minSize"), m_nMinSize);                // 20261031 ZJH 最小段长
    o.insert(QStringLiteral("polarity"), m_strPolarity);            // 20261031 ZJH 明暗极性
    o.insert(QStringLiteral("maxDeformation"), m_nMaxDeformation);  // 20261031 ZJH 最大形变
    o.insert(QStringLiteral("greediness"), m_dGreediness);          // 20261031 ZJH 贪婪度
    o.insert(QStringLiteral("subpixel"), m_strSubpixel);            // 20261031 ZJH 亚像素档
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);            // 20261031 ZJH 单帧查找上限
    // 20261031 ZJH 原点行、列偏移
    o.insert(QStringLiteral("originRow"), m_dOriginRow); o.insert(QStringLiteral("originCol"), m_dOriginCol);
    o.insert(QStringLiteral("clutterContrast"), m_nClutterContrast);  // 20261031 ZJH 杂波对比度
    o.insert(QStringLiteral("maxClutter"), m_dMaxClutter);            // 20261031 ZJH 杂波上限
    o.insert(QStringLiteral("modelSource"), m_strModelSource);        // 20261031 ZJH 建模方式
    o.insert(QStringLiteral("edgeAlpha"), m_dEdgeAlpha);              // 20261031 ZJH 颗粒度
    o.insert(QStringLiteral("edgeLow"), m_dEdgeLow);                  // 20261031 ZJH 轮廓低阈
    o.insert(QStringLiteral("edgeHigh"), m_dEdgeHigh);                // 20261031 ZJH 轮廓高阈
    o.insert(QStringLiteral("minContourLen"), m_dMinContourLen);      // 20261031 ZJH 最短轮廓长度
    o.insert(QStringLiteral("minContourMag"), m_dMinContourMag);      // 20261031 ZJH 幅值和下限
    o.insert(QStringLiteral("keepLongest"), m_nKeepLongest);          // 20261031 ZJH 只保留最长的几条
    o.insert(QStringLiteral("templates"), m_strTemplates);            // 20261031 ZJH 多模板 JSON 原文
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);                // 20261031 ZJH 判定的相似度下限
}
// 20261031 ZJH 从方案 JSON 读回：走与校验读入同一条路，被拒时保留旧参数并记警告
void ShapeMatchParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 拒绝原因
    // 20260903 ZJH 同一条校验路径：坏值钳回来，load(save()) 恒等
    // 20260907 ZJH 修复轮 1：fromJson 没有返回值通道给调用方，fromSet 拒绝时不能悄无声息——现在 fromSet
    // 本身是事务式的（失败不改 *this），这里只需要把拒绝原因打到日志，方案文件里的坏值就此原地保留旧参数
    if (!fromSet(abi::ParamSet::fromJson(o), &strErr)) {
        // 20261031 ZJH 记一条警告，写明被拒的原因
        qWarning("%s", qPrintable(QStringLiteral("ShapeMatchParams::fromJson 拒绝：%1").arg(strErr)));
    }
}
}
