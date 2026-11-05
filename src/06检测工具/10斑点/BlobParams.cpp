#include "BlobParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：区域、分割、形态学、筛选、判定、排序与专家档各键
const QVector<abi::ParamSpec>& BlobParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20261031 ZJH 区域形状：矩形、旋转矩形、圆三选一，缺省矩形
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};  // 20261031 ZJH 下拉框显示的文字
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        v.push_back(shape);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 矩形区域：左上与右下两个角，缺省 (60,60) 到 (140,140)
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        // 20261031 ZJH ROI 的形状写在 lstEnumText 首项，只在形状选矩形时显示
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        // 20261031 ZJH 旋转矩形区域：中心、方向角（弧度）与两个半长
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        // 20261031 ZJH 只在形状选旋转矩形时显示
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        // 20261031 ZJH 圆区域：圆心与半径
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        // 20261031 ZJH 只在形状选圆时显示
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
        // 20260904 ZJH 裁定：brief 原有 polarity 参数在此删除（矛盾说明见 BlobParams.h 头注）；
        // 灰度区间只由 grayMin/grayMax 决定，暗斑亮斑都用同一个 [min,max] 区间表达
        // 20260910 ZJH T2 P1（设计 §5.3）：这两个键只在固定阈值模式下有意义，加显示条件让界面在切到
        // 自动/动态/方差阈值时自动收起——其余字段（标签、范围、缺省、层、组）一个字都不动，老配方读出来完全一样
        abi::ParamSpec gmin = spec("grayMin", "灰度下限", T::Field, "分割", P::Double, 0.0); gmin.varMin = 0.0; gmin.varMax = 255.0;
        // 20261031 ZJH 只在固定阈值档显示，再加进规格表
        gmin.strDependKey = QStringLiteral("segMode"); gmin.lstShowWhen = {QStringLiteral("fixed")}; v.push_back(gmin);
        // 20261031 ZJH 灰度上限 0 到 255，缺省 128
        abi::ParamSpec gmax = spec("grayMax", "灰度上限", T::Field, "分割", P::Double, 128.0); gmax.varMin = 0.0; gmax.varMax = 255.0;
        // 20261031 ZJH 只在固定阈值档显示，再加进规格表
        gmax.strDependKey = QStringLiteral("segMode"); gmax.lstShowWhen = {QStringLiteral("fixed")}; v.push_back(gmax);
        // 20261031 ZJH 单斑面积下限：比它小的斑筛掉，缺省 20
        abi::ParamSpec amin = spec("areaMin", "单斑面积下限", T::Field, "筛选", P::Double, 20.0); amin.varMin = 1.0; amin.varMax = 1e9; v.push_back(amin);
        // 20261031 ZJH 单斑面积上限：比它大的斑筛掉，缺省 1e9 即不筛
        abi::ParamSpec amax = spec("areaMax", "单斑面积上限", T::Field, "筛选", P::Double, 1e9); amax.varMin = 1.0; amax.varMax = 1e9; v.push_back(amax);
        // 20261031 ZJH 输入图键（专家档），缺省接图像源的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261031 ZJH 叠加轮廓上限 0 到 500，斑多于它就只画 ROI 框
        abi::ParamSpec mo = spec("maxOverlay", "叠加轮廓上限", T::Expert, "显示", P::Int, 50); mo.varMin = 0; mo.varMax = 500; v.push_back(mo);
        // 20261031 ZJH 个数下限：缺省 -1e9 即不限，区间取到哨兵
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, -1e9); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        // 20261031 ZJH 个数上限：缺省 1e9 即不限
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        // 20261031 ZJH 总面积下限：单位 px2、一位小数，缺省不限
        abi::ParamSpec asmin = spec("areaSumMin", "总面积下限", T::Judge, "判定", P::Double, -1e9); asmin.varMin = -1e9; asmin.varMax = 1e9; asmin.strSuffix = QStringLiteral("px2"); asmin.nDecimals = 1; v.push_back(asmin);
        // 20261031 ZJH 总面积上限：缺省不限
        abi::ParamSpec asmax = spec("areaSumMax", "总面积上限", T::Judge, "判定", P::Double, 1e9); asmax.varMin = -1e9; asmax.varMax = 1e9; asmax.strSuffix = QStringLiteral("px2"); asmax.nDecimals = 1; v.push_back(asmax);
        // 20260910 ZJH T2 P1（设计 §5.3）新键一律追加在现有条目之后：JSON 按键名读写，顺序只影响属性表的
        // 排布，不影响老配方兼容。以下 11 个键的缺省合起来就是本任务之前的老行为——固定阈值、不做形态学、三条筛选全关
        abi::ParamSpec sm = spec("segMode", "分割方式", T::Field, "分割", P::Enum, QStringLiteral("fixed"));
        // 20260913 ZJH M6c / A-21：第五档「分段均值差」。缺口存档把它列在 A-21「新节点」下，
        // 但斑点已经有动态阈值与方差阈值两档局部方法（09-10 的 T2 P1 加的，晚于 09-09 写的存档），
        // 另起一个节点会有约九成重复，所以并进来当一档——设计文档 §0 记了这个判断的来龙去脉
        // 20260916 ZJH M6e P3（书 6.2 / 6.3）：第六档区域生长、第七档分水岭。两者与前五档的分野：
        // 前五档都是「像素比阈值亮/暗」，生长与分水岭是「像素和它的邻居像不像」——
        // 一个内部有渐变的目标（阴影、曲面反光），任何阈值都只能框住一半，生长能整块拿到；
        // 两个粘在一起的亮斑，阈值给一个连通域，分水岭能从颈部切开
        sm.lstEnumText = {QStringLiteral("固定阈值"), QStringLiteral("自动阈值"), QStringLiteral("动态阈值"),
                          QStringLiteral("方差阈值"), QStringLiteral("分段均值差"), QStringLiteral("区域生长"), QStringLiteral("分水岭")};
        // 20261031 ZJH 存进配方的取值，与上面的文字逐项对应
        sm.lstEnumValue = {QStringLiteral("fixed"), QStringLiteral("auto"), QStringLiteral("dyn"),
                           QStringLiteral("var"), QStringLiteral("block"), QStringLiteral("regionGrow"), QStringLiteral("watershed")};
        // 20260910 ZJH 提示里点名各档对应的 HALCON 算子，现场照着算子名就能去查文档；「照明不均」是选后两档的判据
        sm.strTip = QStringLiteral("fixed=threshold 固定灰度区间；auto=binary_threshold(max_separability) 大津法自适应；"
                                   "dyn=mean_image+dyn_threshold 与当地均值比；var=var_threshold 与当地均值+标准差比；"
                                   "block=把 ROI 切成格子、每格与邻域格子的中位数比。照明不均时用后三档，"
                                   "尺度一档比一档粗：dyn 看像素与邻域、var 看像素与邻域的噪声水平、block 看整块与邻块；"
                                   "regionGrow=regiongrowing 把灰度相近的邻居长成一片（目标内部有渐变时用）；"
                                   "watershed=watersheds_threshold 从颈部切开粘连的斑（先按极性自动阈值取前景，再用分水岭线切）");
        v.push_back(sm);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 斑点极性：亮斑或暗斑，缺省亮斑
        abi::ParamSpec pol = spec("polarity", "斑点极性", T::Field, "分割", P::Enum, QStringLiteral("light"));
        pol.lstEnumText = {QStringLiteral("亮斑"), QStringLiteral("暗斑")};  // 20261031 ZJH 下拉框显示的文字
        pol.lstEnumValue = {QStringLiteral("light"), QStringLiteral("dark")};  // 20261031 ZJH 存进配方的取值（HALCON LightDark）
        // 20261031 ZJH 悬停提示：只有固定阈值以外的几档用它
        pol.strTip = QStringLiteral("三种自适应阈值共用的 HALCON LightDark：light 取比阈值亮的、dark 取比阈值暗的（固定阈值模式由灰度区间表达，不用它）");
        pol.strDependKey = QStringLiteral("segMode");                    // 20261031 ZJH 显示与否跟着分割方式
        // 20260913 ZJH M6c：分段均值差同样要分亮暗（一块比邻块亮还是暗），显示条件加上 block
        pol.lstShowWhen = {QStringLiteral("auto"), QStringLiteral("dyn"), QStringLiteral("var"), QStringLiteral("block"),
                           QStringLiteral("regionGrow"), QStringLiteral("watershed")}; v.push_back(pol);
        // 20261031 ZJH 掩码尺寸 3 到 201 px，缺省 15
        abi::ParamSpec ms = spec("maskSize", "掩码尺寸", T::Field, "分割", P::Int, 15); ms.varMin = 3; ms.varMax = 201; ms.strSuffix = QStringLiteral("px");
        // 20260910 ZJH 掩码要比目标斑大——HALCON 文档给 dyn_threshold 的经验值是目标尺寸的约 2 倍：
        // 掩码比斑小的话，斑的中心会被自己抬高的均值盖住，现场表现是「大斑只框到一圈边、中间空的」。
        // 这里不设 bOddOnly（那是「偶数自动加一」的静默修正），偶数由 fromSet 直接拒绝——见下面的校验注释
        ms.strTip = QStringLiteral("mean_image / var_threshold 的掩码边长（须为奇数）：**它决定多大的东西才算缺陷**。"
                                   "参考图是被检图自身的模糊版，掩码比斑小的话，斑的中心会被自己抬高的均值盖住——"
                                   "检出来的只剩沿边一圈（宽约 掩码/4）、中间是空的，斑再大或对比度再低就整个消失。"
                                   "现场表现是「大的反而检不出」，与直觉相反。取目标斑尺寸的约 2 倍");
        // 20260910 ZJH 修复轮 1（评审 Critical）：掩码尺寸只被动态阈值的 mean_image 与方差阈值的 var_threshold 用到，
        // 固定/自动阈值那两档根本不看它。原来漏了这两行，现场切到固定阈值后面板上还挂着一个不起作用的「掩码尺寸」，
        // 调它没有任何反应——比参数藏起来更容易让人怀疑软件坏了。与 dynOffset/varStdDev 同款写法
        ms.strDependKey = QStringLiteral("segMode");
        ms.lstShowWhen = {QStringLiteral("dyn"), QStringLiteral("var")}; v.push_back(ms);  // 20261031 ZJH 只在动态与方差两档显示，再加进规格表
        // 20260929 ZJH 讲义精读 P2：下限由 1 提到 2（与 35 二值化同一处改动）。dyn_threshold 文档原文：Offset 取 −1～1
        // 「usually a very noisy region is generated, requiring large storage」——1 仍在这个区间里
        abi::ParamSpec dof = spec("dynOffset", "动态阈值偏移", T::Field, "分割", P::Double, 15.0); dof.varMin = 2.0; dof.varMax = 255.0; dof.nDecimals = 1;
        // 20261031 ZJH 悬停提示：常用取值与下限为什么是 2
        dof.strTip = QStringLiteral("dyn_threshold 的 Offset：高出（亮斑）/低于（暗斑）当地均值多少灰度才算斑，常用 5–40，越小越灵敏也越容易吃噪声；"
                                    "HALCON 文档：取 −1～1 会生成满屏噪声区域、吃掉大量内存，所以下限是 2");
        // 20261031 ZJH 只在动态阈值档显示，再加进规格表
        dof.strDependKey = QStringLiteral("segMode"); dof.lstShowWhen = {QStringLiteral("dyn")}; v.push_back(dof);
        // 20261031 ZJH 标准差系数（专家档）0.1 到 20，缺省 2
        abi::ParamSpec vsd = spec("varStdDev", "标准差系数", T::Expert, "分割", P::Double, 2.0); vsd.varMin = 0.1; vsd.varMax = 20.0; vsd.nDecimals = 1;
        // 20261031 ZJH 悬停提示：阈值怎么由均值与标准差组成
        vsd.strTip = QStringLiteral("var_threshold 的 StdDevScale：阈值 = 当地均值 + 本系数×当地标准差，纹理越强要给得越大");
        // 20261031 ZJH 只在方差阈值档显示，再加进规格表
        vsd.strDependKey = QStringLiteral("segMode"); vsd.lstShowWhen = {QStringLiteral("var")}; v.push_back(vsd);
        // 20261031 ZJH 最小灰度差（专家档）0 到 255，缺省 15
        abi::ParamSpec vat = spec("varAbsThreshold", "最小灰度差", T::Expert, "分割", P::Double, 15.0); vat.varMin = 0.0; vat.varMax = 255.0; vat.nDecimals = 1;
        // 20261031 ZJH 悬停提示：平坦区域靠它防噪
        vat.strTip = QStringLiteral("var_threshold 的 AbsThreshold：与当地均值的最小灰度差，平坦区域靠它挡住噪声被当成斑");
        // 20261031 ZJH 只在方差阈值档显示，再加进规格表
        vat.strDependKey = QStringLiteral("segMode"); vat.lstShowWhen = {QStringLiteral("var")}; v.push_back(vat);
        // 20261031 ZJH 开运算半径 0 到 50 px，缺省 0 即不做
        abi::ParamSpec opr = spec("openRadius", "开运算半径", T::Field, "形态学", P::Double, 0.0); opr.varMin = 0.0; opr.varMax = 50.0; opr.nDecimals = 1; opr.strSuffix = QStringLiteral("px");
        // 20260910 ZJH 开闭都在 Connection **之前**做（设计 §5.3 的流水顺序）：先把二值区域整形好再数连通域，
        // 否则开运算删掉的碎点已经被数进个数里了，闭运算该合并的两半也已经被数成两个
        opr.strTip = QStringLiteral("opening_circle 半径，0=关：先腐蚀后膨胀，去掉比它小的孤立噪点与毛刺（在连通域标记之前做）"); v.push_back(opr);
        // 20261031 ZJH 闭运算半径 0 到 50 px，缺省 0 即不做
        abi::ParamSpec clr = spec("closeRadius", "闭运算半径", T::Field, "形态学", P::Double, 0.0); clr.varMin = 0.0; clr.varMax = 50.0; clr.nDecimals = 1; clr.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 悬停提示，再加进规格表
        clr.strTip = QStringLiteral("closing_circle 半径，0=关：先膨胀后腐蚀，填掉窄缝与小孔、把被断开的斑接回一块（在连通域标记之前做）"); v.push_back(clr);
        // 20260910 ZJH 三条形状筛选都用 0 表示「关」，理由是它们的有效取值都不含 0：圆度/矩形度为 0 的区域
        // 不存在（面积为 0 才可能），各向异性恒 ≥1。这样不用额外加三个 Bool 开关，界面上少三行
        abi::ParamSpec cir = spec("circularityMin", "圆度下限", T::Field, "筛选", P::Double, 0.0); cir.varMin = 0.0; cir.varMax = 1.0;   // nDecimals 默认 2，与设计表一致
        // 20260929 ZJH 讲义精读 P2：典型值按 26.05 实测改正（原写「正方形≈0.7、细长条≈0.2」）。
        // circularity = 面积 / (π·中心到轮廓最远距离²)：正方形 2/π≈0.64（hrun 实测 0.641）、1:4 长条 0.30、1:10 长条 0.13
        cir.strTip = QStringLiteral("select_shape 的 circularity 下限，0=关：面积与外接圆面积之比——圆为 1、正方形≈0.64、"
                                    "2:1 椭圆≈0.50、1:4 长条≈0.30、1:10 长条≈0.13，越接近 1 越圆"); v.push_back(cir);
        // 20261031 ZJH 各向异性上限 0 到 100，缺省 0 即关
        abi::ParamSpec ani = spec("anisometryMax", "各向异性上限", T::Field, "筛选", P::Double, 0.0); ani.varMin = 0.0; ani.varMax = 100.0; ani.nDecimals = 1;
        // 20260910 ZJH 取值落在 (0,1) 由 fromSet 直接拒绝：anisometry 恒 ≥1，上限小于 1 会让筛选区间成空集，
        // 而 HALCON 的 select_shape 在 Min > Max 时是抛异常（节点记 Failed）而不是「筛出 0 个」——理由见 fromSet 的校验 2
        ani.strTip = QStringLiteral("select_shape 的 anisometry 上限，0=关：等效椭圆长轴/短轴，圆与正方形为 1、越细长越大；开启时须填 ≥1（填 0~1 会被拒绝）"); v.push_back(ani);
        abi::ParamSpec rec = spec("rectangularityMin", "矩形度下限", T::Field, "筛选", P::Double, 0.0); rec.varMin = 0.0; rec.varMax = 1.0;   // nDecimals 默认 2
        // 20260929 ZJH 讲义精读 P2：定义改正。原写「与最小外接矩形的面积比、圆≈0.79」——0.79 正是 π/4，按错的定义算出来的。
        // rectangularity 文档原文：先求与区域**一阶、二阶矩相同**的矩形，再按两者差异面积（对矩形面积归一）计。
        // 26.05 hrun 实测：矩形（任意长宽比）1.000、圆与 2:1 椭圆 0.806、三角形 0.600
        rec.strTip = QStringLiteral("select_shape 的 rectangularity 下限，0=关：与「一阶二阶矩相同的矩形」比差异面积"
                                    "（不是与最小外接矩形的面积比）——任意长宽比的矩形为 1、圆与椭圆≈0.81、三角形≈0.60"); v.push_back(rec);
        // 20260913 ZJH M6c / A-21：分段均值差的三个键。把 ROI 外接框切成格子，每格均值与
        // **它 8 邻域格子的中位数**比，超差的格子整块标成缺陷。
        // 与邻域比（不与全体比）是这一档抗照明渐变的关键：线性渐变在格子尺度上局部对称，
        // 邻域中位数≈本格值、差值≈0；若与全体中位数比，一条 0→199 的斜坡两端会被整片报成缺陷，
        // 正好毁掉这一档存在的理由。取中位数不取均值：一两个脏格子会把均值拉走，中位数不会
        abi::ParamSpec br = spec("blockRows", "格子行数", T::Field, "分割", P::Int, 16);
        br.varMin = 2; br.varMax = 256;  // 20261031 ZJH 格子行数 2 到 256
        // 20261031 ZJH 悬停提示：格子大小怎么取
        br.strTip = QStringLiteral("格子越细定位越准、也越容易被噪声带偏；格子必须比待检缺陷大，"
                                   "否则缺陷会占满整个邻域、与邻域的差就没了");
        // 20261031 ZJH 只在分段均值差档显示，再加进规格表
        br.strDependKey = QStringLiteral("segMode"); br.lstShowWhen = {QStringLiteral("block")}; v.push_back(br);
        abi::ParamSpec bc = spec("blockCols", "格子列数", T::Field, "分割", P::Int, 16);  // 20261031 ZJH 格子列数，缺省 16
        bc.varMin = 2; bc.varMax = 256;  // 20261031 ZJH 格子列数 2 到 256
        // 20261031 ZJH 只在分段均值差档显示，再加进规格表
        bc.strDependKey = QStringLiteral("segMode"); bc.lstShowWhen = {QStringLiteral("block")}; v.push_back(bc);
        abi::ParamSpec bo = spec("blockOffset", "格子灰度差", T::Field, "分割", P::Double, 15.0);  // 20261031 ZJH 格子灰度差，缺省 15
        bo.varMin = 1.0; bo.varMax = 255.0; bo.nDecimals = 1;  // 20261031 ZJH 1 到 255，一位小数
        // 20261031 ZJH 悬停提示：下限由照明渐变定
        bo.strTip = QStringLiteral("本格均值与邻域中位数相差超过它就算缺陷。下限由照明渐变定——"
                                   "相邻格子之间本来就有的灰度差，要比它小");
        // 20261031 ZJH 只在分段均值差档显示，再加进规格表
        bo.strDependKey = QStringLiteral("segMode"); bo.lstShowWhen = {QStringLiteral("block")}; v.push_back(bo);
        // ---- 20260916 ZJH M6e P3：区域生长 / 分水岭的五个键 ----
        abi::ParamSpec gr = spec("growRaster", "生长光栅", T::Expert, "分割", P::Int, 1);
        gr.varMin = 1; gr.varMax = 15; gr.bOddOnly = true;  // 20261031 ZJH 光栅 1 到 15，偶数在校验时自动改成奇数
        // 20261031 ZJH 悬停提示：窗口边长怎么取
        gr.strTip = QStringLiteral("regiongrowing 的比较窗口边长（奇数）。1 = 逐像素比；噪声大时取 3 或 5，"
                                   "书 6.2.1 提醒：大于 1 要先对图平滑，平滑核至少这么大");
        // 20261031 ZJH 只在区域生长档显示，再加进规格表
        gr.strDependKey = QStringLiteral("segMode"); gr.lstShowWhen = {QStringLiteral("regionGrow")}; v.push_back(gr);
        abi::ParamSpec gt = spec("growTolerance", "生长容差", T::Field, "分割", P::Double, 6.0);  // 20261031 ZJH 生长容差，缺省 6
        gt.varMin = 0.5; gt.varMax = 255.0; gt.nDecimals = 1;  // 20261031 ZJH 0.5 到 255，一位小数
        // 20261031 ZJH 悬停提示：管的是邻居之间的差
        gt.strTip = QStringLiteral("相邻两块灰度差小于它就长成一片（书缺省 6）。**它管的是邻居之间的差，不是与背景的差**——"
                                   "目标内部从 60 缓变到 110 也能整块长出来，只要相邻像素差不过它");
        // 20261031 ZJH 只在区域生长档显示，再加进规格表
        gt.strDependKey = QStringLiteral("segMode"); gt.lstShowWhen = {QStringLiteral("regionGrow")}; v.push_back(gt);
        abi::ParamSpec gm = spec("growMinSize", "生长最小像素", T::Expert, "分割", P::Int, 100);  // 20261031 ZJH 生长最小像素（专家档），缺省 100
        gm.varMin = 1; gm.varMax = 1000000;  // 20261031 ZJH 1 到 1000000
        // 20261031 ZJH 悬停提示：与面积下限是两道门
        gm.strTip = QStringLiteral("长出来不足这么多像素的区域直接丢（书缺省 100）。与「筛选」组的面积下限是两道门：这一道在生长时就把碎片扔了");
        // 20261031 ZJH 只在区域生长档显示，再加进规格表
        gm.strDependKey = QStringLiteral("segMode"); gm.lstShowWhen = {QStringLiteral("regionGrow")}; v.push_back(gm);
        abi::ParamSpec smg = spec("segMargin", "与全区均值最小差", T::Field, "分割", P::Double, 20.0);  // 20261031 ZJH 与全区均值最小差，缺省 20
        smg.varMin = 0.0; smg.varMax = 255.0; smg.nDecimals = 1;  // 20261031 ZJH 0 到 255，一位小数
        // 20261031 ZJH 悬停提示：靠它从均匀区里挑出斑
        smg.strTip = QStringLiteral("生长与分水岭给出的是一片片均匀区，**哪些算斑**靠它挑：区域均值比整个 ROI 的均值暗/亮至少这么多才算。"
                                    "背景区因此被排除。0 = 只按极性方向挑、不设门槛");
        // 20261031 ZJH 区域生长与分水岭两档都显示，再加进规格表
        smg.strDependKey = QStringLiteral("segMode"); smg.lstShowWhen = {QStringLiteral("regionGrow"), QStringLiteral("watershed")}; v.push_back(smg);
        abi::ParamSpec wt = spec("watershedThresh", "分水岭合并阈值", T::Field, "分割", P::Int, 3);  // 20261031 ZJH 分水岭合并阈值，缺省 3
        wt.varMin = 0; wt.varMax = 255; wt.strSuffix = QStringLiteral("px");                // 20261031 ZJH 0 到 255，单位 px
        // 20261031 ZJH 悬停提示：作用在距离变换上，所以单位是像素
        wt.strTip = QStringLiteral("分水岭作用在前景的**距离变换**上（切粘连必须这样，灰度上两个相切的斑是一片平的），"
                                   "所以单位是像素：两个斑之间颈部的「深度」不足这么多像素就合并成一个。"
                                   "调大 = 合并更多、切得更少。书 6.3 的木材例子直接在灰度上做，那是找暗洼不是切粘连");
        // 20261031 ZJH 只在分水岭档显示，再加进规格表
        wt.strDependKey = QStringLiteral("segMode"); wt.lstShowWhen = {QStringLiteral("watershed")}; v.push_back(wt);
        // 20260913 ZJH M6c / A-23：面积占比。「有无判定」最直接的形态——占比低于下限即「没装上」。
        // 分母取 **ROI 区域的真实面积**（run() 里用 area_center 算），不是参数里的标称尺寸：
        // ROI 被基准缩放过、或被图幅裁掉一角时标称值是错的，占比会算大
        abi::ParamSpec rrmin = spec("areaRatioMin", "面积占比下限", T::Judge, "判定", P::Double, -1e9);
        rrmin.varMin = -1e9; rrmin.varMax = 1e9; rrmin.nDecimals = 4;  // 20261031 ZJH 区间取到正负哨兵，四位小数
        // 20261031 ZJH 悬停提示：做有无判定时最直接
        rrmin.strTip = QStringLiteral("斑点总面积 ÷ ROI 面积。做「有无」判定时填它最直接：占比低于下限即没装上");
        v.push_back(rrmin);  // 20261031 ZJH 加进规格表
        abi::ParamSpec rrmax = spec("areaRatioMax", "面积占比上限", T::Judge, "判定", P::Double, 1e9);  // 20261031 ZJH 面积占比上限，缺省 1e9 即不限
        rrmax.varMin = -1e9; rrmax.varMax = 1e9; rrmax.nDecimals = 4; v.push_back(rrmax);       // 20261031 ZJH 区间取到哨兵，四位小数，再加进规格表
        // 20260913 ZJH M6c / A-21：最大斑面积**判定**。与「筛选」组的 areaMax 不是一回事——
        // 那个是筛掉不要的斑（进不了统计），这个是判「有没有哪一个特别大」。
        // 总面积那条替代不了它：一百个小点与一个大坑的总面积可以相同，严重程度天差地别
        abi::ParamSpec aml = spec("areaMaxLimit", "最大斑面积上限", T::Judge, "判定", P::Double, 1e9);
        aml.varMin = -1e9; aml.varMax = 1e9; aml.strSuffix = QStringLiteral("px2"); aml.nDecimals = 1;  // 20261031 ZJH 区间取到哨兵，单位 px2、一位小数
        // 20261031 ZJH 悬停提示：与筛选组的面积上限不同
        aml.strTip = QStringLiteral("与「筛选」组的面积上限不同：那个筛掉不要的斑，这个判「有没有哪一个特别大」。"
                                    "一百个小点和一个大坑的总面积可以相同，严重程度却天差地别");
        v.push_back(aml);  // 20261031 ZJH 加进规格表
        // 20261021 ZJH Q16a-P1（设计 R1，取舍 A-a）：逐斑列表（rows / cols / areas）的次序。缺省 none = 连通域原序，老配方结果不变；
        // 照 MERLIC 的 Sort Coordinates（按 X / Y 排），另加「面积从大到小」与阅读顺序
        abi::ParamSpec sb = spec("sortBy", "逐斑排序", T::Field, "筛选", P::Enum, QStringLiteral("none"));
        // 20261031 ZJH 下拉框显示的文字
        sb.lstEnumText = {QStringLiteral("不排（原序）"), QStringLiteral("面积从大到小"), QStringLiteral("先行后列（阅读顺序）"), QStringLiteral("先列后行")};
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        sb.lstEnumValue = {QStringLiteral("none"), QStringLiteral("areaDesc"), QStringLiteral("rowCol"), QStringLiteral("colRow")};
        // 20261031 ZJH 悬停提示：分带规则与 5000 项上限
        sb.strTip = QStringLiteral("各斑行 / 列 / 面积三个列表的次序。先行后列：按行排好后，与上一个斑的行差不超过中位斑高一半的算同一行（一行斜着也连得起来）、行内从左到右；先列后行同理按中位斑宽。"
                                   "列表最多 5000 项（排序后取前 5000），个数照报全数");
        v.push_back(sb);  // 20261031 ZJH 加进规格表

        return v;         // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集，再拦偶数掩码与 0 到 1 之间的各向异性上限，全过才写成员
bool BlobParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "Blob")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    // 20260910 ZJH T2 P1 maskSize 奇数校验必须在写任何成员**之前**（与 CaliperParams::fromSet 同一条纪律，
    // 源头是 ParamSet::validate 终审 I4）：「拒绝」要等于「一个字都没改」，否则界面回显的是一份既没被接受、
    // 也不等于用户输入的半成品参数。
    // 为什么是拒绝而不是像 ParamSpec::bOddOnly 那样「偶数自动加一」：偶数掩码没有唯一的中心像素，
    // 滤波结果会相对原图整体偏移半个像素，斑的位置就带上了半像素的系统误差（HALCON 文档给 mean_image /
    // var_threshold 的建议值也全是 3,5,7… 这一串奇数）。静默加一虽然也能跑，但现场填 30 拿到的是按 31
    // 算出来的结果、面板上还显示着 30，对不上账；不如当场说清楚让人自己改
    const int nMaskSize = c.value(QStringLiteral("maskSize")).toInt();
    if (nMaskSize % 2 == 0) {  // 20261031 ZJH 偶数掩码：拒绝
        // 20261031 ZJH 文案点名填的值与为什么必须是奇数
        if (pErr) *pErr = QCoreApplication::translate("BlobParams", "掩码尺寸 maskSize=%1 须为奇数：mean_image / var_threshold 的掩码要有唯一的中心像素，偶数会让结果整体偏移半个像素").arg(nMaskSize);
        return false;          // 20261031 ZJH 拒绝：成员一个都不改
    }
    // 20260910 ZJH 校验 2：各向异性上限落在 (0,1) 是无意义配置——HALCON 的 anisometry 是「等效椭圆长轴/短轴」，
    // 恒 ≥1，上限小于 1 意味着筛选区间 [1, 上限] 是空集。这不是「筛光所有斑」那么温和：实测 HALCON 26.05 的
    // select_shape 在 Min > Max 时**直接抛异常**，整个节点会记成 Failed（界面上是故障色）。
    // 参数填得没道理是业务问题、不是设备故障——现场看到故障色会去查相机和光源，查半天查不到这里。
    // 所以在参数层当场拒绝并说清楚，与 CaliperParams::fromSet 拦「单边模式 + *_strongest」是同一条纪律
    const double dAnisometryMax = c.value(QStringLiteral("anisometryMax")).toDouble();
    if (dAnisometryMax > 0.0 && dAnisometryMax < 1.0) {  // 20261031 ZJH 开了且小于 1：筛选区间为空，拒绝
        if (pErr) *pErr = QCoreApplication::translate("BlobParams", "各向异性上限 anisometryMax=%1 无效：该特征恒 ≥1，上限只能填 0（关闭本条筛选）或 ≥1").arg(dAnisometryMax, 0, 'f', 1);   // 20260910 ZJH 修复轮 1（评审 Minor 2）：小数位与 ParamSpec 的 nDecimals=1 对齐，报文与面板显示一致
        return false;  // 20261031 ZJH 拒绝：成员一个都不改
    }
    // 20260913 ZJH M6c / A-21：格子数至少 2×2（1×1 没有邻域可比，这一档会退化成「与自己比」、
    // 恒不报缺陷）。这一条**不需要**在这里再拦：ParamSpec 的 varMin=2 已经由 validate() 保证，
    // 而 validate() 对越界值是**静默钳到边界**、不是拒绝——本函数开头那句 validate 跑完之后，
    // c 里的 blockRows 不可能小于 2，写一条 `< 2 就拒绝` 的判断是永远进不去的死代码。
    // JSON 路径也绕不过去：fromJson → fromSet → 同一句 validate。
    // （曾经写过那条判断并为它立了用例，用例红了才发现这一层——记在这里免得下次再写一遍）
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();  // 20261031 ZJH 当前选用的形状
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();  // 20261031 ZJH 矩形区域的四个角坐标
    // 20261031 ZJH 左上角的行与列
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角的行与列
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();  // 20261031 ZJH 旋转矩形区域
    // 20261031 ZJH 旋转矩形的中心
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();             // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 两个半长
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();  // 20261031 ZJH 圆区域
    // 20260904 ZJH 修复轮 1：三组 ROI 无条件全读，不再按 shape 挑着读。rect2 与 circle 现在各存各的中心
    // （dRow2/dCol2 与 dRowC/dColC），不存在「读哪个」的选择；若只读当前形状那组，另外两组会停在
    // ParamSpec 的默认值上，toJson() 再把默认值写回去，用户在非当前形状里调好的框就被静默冲掉了
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();  // 20261031 ZJH 圆半径
    // 20261031 ZJH 固定阈值的灰度区间
    m_dGrayMin = c.value(QStringLiteral("grayMin")).toDouble(); m_dGrayMax = c.value(QStringLiteral("grayMax")).toDouble();
    // 20261031 ZJH 单斑面积筛选区间
    m_dAreaMin = c.value(QStringLiteral("areaMin")).toDouble(); m_dAreaMax = c.value(QStringLiteral("areaMax")).toDouble();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();  // 20261031 ZJH 叠加轮廓上限
    // 20261031 ZJH 个数上下限
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble(); m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    // 20261031 ZJH 总面积上下限
    m_dAreaSumMin = c.value(QStringLiteral("areaSumMin")).toDouble(); m_dAreaSumMax = c.value(QStringLiteral("areaSumMax")).toDouble();
    // 20260910 ZJH T2 P1 11 个新键；maskSize 用上面校验过的局部量，不再从 c 里读第二遍
    m_strSegMode = c.value(QStringLiteral("segMode")).toString();
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();  // 20261031 ZJH 斑点极性
    m_nMaskSize = nMaskSize;  // 20261031 ZJH 已过奇数检查的掩码尺寸
    m_dDynOffset = c.value(QStringLiteral("dynOffset")).toDouble();  // 20261031 ZJH 动态阈值偏移
    m_dVarStdDev = c.value(QStringLiteral("varStdDev")).toDouble();  // 20261031 ZJH 标准差系数
    m_dVarAbsThreshold = c.value(QStringLiteral("varAbsThreshold")).toDouble();  // 20261031 ZJH 最小灰度差
    m_dOpenRadius = c.value(QStringLiteral("openRadius")).toDouble();            // 20261031 ZJH 开运算半径
    m_dCloseRadius = c.value(QStringLiteral("closeRadius")).toDouble();          // 20261031 ZJH 闭运算半径
    m_dCircularityMin = c.value(QStringLiteral("circularityMin")).toDouble();    // 20261031 ZJH 圆度下限
    m_dAnisometryMax = dAnisometryMax;   // 20260910 ZJH 用上面校验过的局部量，不再从 c 里读第二遍
    m_dRectangularityMin = c.value(QStringLiteral("rectangularityMin")).toDouble();  // 20261031 ZJH 矩形度下限
    m_nBlockRows = c.value(QStringLiteral("blockRows")).toInt();                     // 20261031 ZJH 格子行数
    m_nBlockCols = c.value(QStringLiteral("blockCols")).toInt();                     // 20261031 ZJH 格子列数
    m_dBlockOffset = c.value(QStringLiteral("blockOffset")).toDouble();              // 20261031 ZJH 格子灰度差
    m_nGrowRaster = c.value(QStringLiteral("growRaster")).toInt();                   // 20261031 ZJH 生长光栅
    m_dGrowTolerance = c.value(QStringLiteral("growTolerance")).toDouble();          // 20261031 ZJH 生长容差
    m_nGrowMinSize = c.value(QStringLiteral("growMinSize")).toInt();                 // 20261031 ZJH 生长最小像素
    m_dSegMargin = c.value(QStringLiteral("segMargin")).toDouble();                  // 20261031 ZJH 与全区均值最小差
    m_nWatershedThresh = c.value(QStringLiteral("watershedThresh")).toInt();         // 20261031 ZJH 分水岭合并阈值
    m_dAreaRatioMin = c.value(QStringLiteral("areaRatioMin")).toDouble();            // 20261031 ZJH 面积占比下限
    m_dAreaRatioMax = c.value(QStringLiteral("areaRatioMax")).toDouble();            // 20261031 ZJH 面积占比上限
    m_dAreaMaxLimit = c.value(QStringLiteral("areaMaxLimit")).toDouble();            // 20261031 ZJH 最大斑面积上限
    m_strSortBy = c.value(QStringLiteral("sortBy")).toString();   // 20261021 ZJH Q16a-P1：逐斑列表的次序
    return true;  // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON，三组 ROI 不论当前形状都各写各的
void BlobParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("shape"), m_roi.strShape);      // 20261031 ZJH 当前形状
    // 20261031 ZJH 矩形区域的四个角
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    // 20261031 ZJH 旋转矩形的中心、角度与半长
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 圆心与半径
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    // 20261031 ZJH 固定阈值的灰度区间
    o.insert(QStringLiteral("grayMin"), m_dGrayMin); o.insert(QStringLiteral("grayMax"), m_dGrayMax);
    // 20261031 ZJH 单斑面积筛选区间
    o.insert(QStringLiteral("areaMin"), m_dAreaMin); o.insert(QStringLiteral("areaMax"), m_dAreaMax);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);  // 20261031 ZJH 叠加轮廓上限
    // 20261031 ZJH 个数上下限
    o.insert(QStringLiteral("countMin"), m_dCountMin); o.insert(QStringLiteral("countMax"), m_dCountMax);
    // 20261031 ZJH 总面积上下限
    o.insert(QStringLiteral("areaSumMin"), m_dAreaSumMin); o.insert(QStringLiteral("areaSumMax"), m_dAreaSumMax);
    // 20260910 ZJH T2 P1 11 个新键照常落盘；反向的 fromJson 走 ParamSet::validate，
    // 老配方缺这些键时逐个填 specs() 的缺省（fixed / light / 15 / 15 / 2.0 / 15 / 0 / 0 / 0 / 0 / 0），行为与本任务之前一致
    o.insert(QStringLiteral("segMode"), m_strSegMode); o.insert(QStringLiteral("polarity"), m_strPolarity);
    // 20260913 ZJH M6c / A-21：分段均值差三键照常落盘；老配方缺键时 validate 填 specs() 缺省
    o.insert(QStringLiteral("blockRows"), m_nBlockRows); o.insert(QStringLiteral("blockCols"), m_nBlockCols);
    o.insert(QStringLiteral("blockOffset"), m_dBlockOffset);  // 20261031 ZJH 格子灰度差
    // 20261031 ZJH 生长光栅与生长容差
    o.insert(QStringLiteral("growRaster"), m_nGrowRaster); o.insert(QStringLiteral("growTolerance"), m_dGrowTolerance);
    // 20261031 ZJH 生长最小像素与最小差
    o.insert(QStringLiteral("growMinSize"), m_nGrowMinSize); o.insert(QStringLiteral("segMargin"), m_dSegMargin);
    o.insert(QStringLiteral("watershedThresh"), m_nWatershedThresh);  // 20261031 ZJH 分水岭合并阈值
    // 20260913 ZJH M6c / A-23：两条占比与一条最大斑面积判定照常落盘
    o.insert(QStringLiteral("areaRatioMin"), m_dAreaRatioMin); o.insert(QStringLiteral("areaRatioMax"), m_dAreaRatioMax);
    o.insert(QStringLiteral("areaMaxLimit"), m_dAreaMaxLimit);        // 20261031 ZJH 最大斑面积上限
    // 20261031 ZJH 掩码尺寸与动态阈值偏移
    o.insert(QStringLiteral("maskSize"), m_nMaskSize); o.insert(QStringLiteral("dynOffset"), m_dDynOffset);
    // 20261031 ZJH 方差阈值的两个参数
    o.insert(QStringLiteral("varStdDev"), m_dVarStdDev); o.insert(QStringLiteral("varAbsThreshold"), m_dVarAbsThreshold);
    // 20261031 ZJH 开闭运算半径
    o.insert(QStringLiteral("openRadius"), m_dOpenRadius); o.insert(QStringLiteral("closeRadius"), m_dCloseRadius);
    // 20261031 ZJH 圆度下限与各向异性上限
    o.insert(QStringLiteral("circularityMin"), m_dCircularityMin); o.insert(QStringLiteral("anisometryMax"), m_dAnisometryMax);
    o.insert(QStringLiteral("rectangularityMin"), m_dRectangularityMin);  // 20261031 ZJH 矩形度下限
    o.insert(QStringLiteral("sortBy"), m_strSortBy);   // 20261021 ZJH Q16a-P1：老配方缺键时 validate 填缺省 none
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void BlobParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
