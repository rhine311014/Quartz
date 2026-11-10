#include "FitLineParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：直线区域、量测、边提取、判定与专家档各键
const QVector<abi::ParamSpec>& FitLineParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20260905 ZJH 只有 rect2 一种形状（lstEnumText 单元素声明形状，界面据此选编辑器），无 strDependKey——
        // 不像斑点/浓淡那样要在三种 ROI 形状间切换显示
        abi::ParamSpec roi = spec("lineRoi", "直线区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
        roi.lstEnumText = {QStringLiteral("rect2")};  // 20261031 ZJH 形状固定为旋转矩形，界面据此选编辑器
        // 20261031 ZJH 悬停提示：说明长轴与短轴各管什么
        roi.strTip = QStringLiteral("相对基准坐标系的期望直线：长轴沿边、短轴是垂直搜索半宽");
        v.push_back(roi);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 量测区切向半宽 1 到 100 px，缺省 5
        abi::ParamSpec mw = spec("measureWidth", "量测切向半宽", T::Field, "量测", P::Double, 5.0); mw.varMin = 1.0; mw.varMax = 100.0; v.push_back(mw);
        // 20261031 ZJH 量测区个数 5 到 360，缺省 30
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30); nm.varMin = 5; nm.varMax = 360; v.push_back(nm);
        // 20261031 ZJH 边幅值阈值 1 到 255，缺省 20
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0;
        // 20260919 ZJH 这个键同时是**速度**的主开关，不只是灵敏度，值得在提示里点名（用户 09-19「压到 ms 级」）：
        // 它决定每条测量射线上有多少个候选边缘点，而候选点数几乎线性地决定 apply_metrology_model 的耗时。
        // 20 MP 的过曝点阵件上实测：阈值 20 一条线 19.0 ms，提到 40 只要 0.65 ms——**29 倍**，
        // 而且位置反而更稳（低阈值把点阵纹理也收成了候选边，拟合被带偏）。缺省仍留 20：干净件上它最灵敏
        th.strTip = QStringLiteral("多亮的边才算数（HALCON MeasureThreshold）。调低更灵敏，但也更慢——"
                                   "它决定每条射线上有多少候选边缘点，纹理/过曝件上定低会既慢又被纹理带偏"
                                   "（20 MP 实测：20 → 19 ms，40 → 0.65 ms）。干净件用缺省 20，纹理件先往上调");
        v.push_back(th);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 边极性：全部、暗到亮、亮到暗，缺省全部
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20261031 ZJH 下拉文字与取值一一对应，然后加进规格表
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        // 20261031 ZJH 拟合分数下限 0 到 1，缺省 0.5
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5); ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        // 20261031 ZJH 输入图键（专家档），缺省接图像源的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH 评审修复轮 1（Important）：angleMin/angleMax（线性区间）换成 angleRef/angleTol（参考角+容差）。
        // phi 是无向直线的角度，模 180° 后与它反向的角是同一条线，归一到 [-90,90] 后再用线性 CheckItem::inRange
        // 判定，会在归一化的环绕点（±90°）留一圈盲区——90.3° 折成 -89.7°，[85,95] 这种线性窗口会把它挡在外面，
        // 而 90.3° 与 90° 物理上几乎是同一条边。CheckItem::inRange 是纯线性比较、在 abi 里不可改，只能换判据类型：
        // 参考角 + 容差 + 模 180° 的角差（见 FitLineTool.cpp 的 angularDiffDeg），任何窄于 180° 的窗口都能
        // 等价表示（原 [10,50] 就是 ref=30,tol=20），表达力不损失
        abi::ParamSpec aref = spec("angleRef", "参考角", T::Judge, "判定", P::Double, 0.0); aref.varMin = -90.0; aref.varMax = 90.0; aref.strSuffix = QStringLiteral("°"); aref.nDecimals = 3; v.push_back(aref);
        // 20260905 ZJH 评审修复轮 2：varMax 必须等于哨兵值 1e9，不能钳到 90——
        // 全仓库既有哨兵参数（BlobParams.areaMax、FindCircleParams.diameterMax、CaliperParams、GrayParams）
        // varDefault 与 varMax 无一例外相等；这里若像修复轮 1 那样把 varMax 写成"物理合理上界"90，会撞
        // ParamSet::validate() 的两级钳制暗坑：FlowEngine::instantiate() 第一次 validate() 时键缺省，
        // 原样填入未裁剪的 1e9（ParamSet::validate 的缺省分支）；紧接着 applyParams()→fromSet() 内部第二次
        // validate() 时键已存在，落进 Double 钳制分支，1e9>varMax 就被静默钳成 90——FlowEngine.applyParams()
        // 热更新路径同构地重复一次。判定结果不受影响（angularDiffDeg 值域本就是 [0,90]，dDiff<=90 恒真，
        // 与"不限"效果等价），但两个真实副作用：① item.dMax 存的是 90 而非 1e9，CheckItem::unlimited(90)
        // 返回 false，界面会把「不限」显示成一个看似真实存在的具体限值 90.000；② 持久化快照与运行期生效值
        // 不一致（save 出去的应是生效值，FlowEngine::applyParams 里的设计承诺）。varMax 放宽到 1e9 后这两条都不
        // 会发生，且不影响任何判定——见 TestFitLine.cpp 里模拟两级 validate 级联的回归用例
        // 20260922 ZJH **输出幅值曲线**（用户 09-22：「找线工具要像康耐视基恩士一样显示找线的曲线图」）。
        // 与卡尺的同名开关逐字同一个键名与语义（CaliperParams.cpp 那一处是样板）——
        // 节点设置窗口那段接线**是按键名通用写的、不认算子类型**：它遍历本节点算子的 paramSpecs，
        // 发现有 "outputProfile" 就在试跑请求里强制置真（只改请求拷贝、不动方案），
        // 再去读 <节点>.profile / .edgePos / .edgeAmp 三个字段喂给 ProfileChart。
        // 所以这个键名**不能改**，改了那条通用接线就认不出来了。
        //
        // 缺省关：30 条剖面每条约 40 个采样，一帧一千多个数；产线上没人看这张图，
        // 而 measure_projection 要把每个量测框整片重采样一遍（与一次量测同量级的开销）。
        // 20 MP 上单条线 apply 已经 19 ms，白花这份钱没有意义
        abi::ParamSpec op = spec("outputProfile", "输出幅值曲线", T::Expert, "输出", P::Bool, false);
        // 20261031 ZJH 悬停提示：开了能在节点设置里看剖面与边候选
        op.strTip = QStringLiteral("打开后在节点设置里画出每个量测点的灰度剖面与边候选，可拖阈值线调参；产线上关着");
        v.push_back(op);  // 20261031 ZJH 加进规格表
        // 20261110 ZJH 用户 11-10「找到的线要能选择显示拟合点，显示直线还是线段」：两项只管叠加怎么画（缺省：画点、画线段）
        abi::ParamSpec sp = spec("showPoints", "显示拟合点", T::Field, "显示", P::Bool, true);
        sp.strTip = QStringLiteral("在图上把每个量测点画成一个小叉（含被剔除的点）：看得出哪一段没量到、哪些点偏了");
        v.push_back(sp);
        abi::ParamSpec ld = spec("lineDisplay", "线的画法", T::Field, "显示", P::Enum, QStringLiteral("segment"));
        ld.lstEnumText = {QStringLiteral("线段"), QStringLiteral("直线")}; ld.lstEnumValue = {QStringLiteral("segment"), QStringLiteral("line")};
        ld.strTip = QStringLiteral("线段：只画量到的那一段；直线：延长到整幅图（看它与别的边交在哪）。只改画法，结果字段不变");
        v.push_back(ld);
        // 20261031 ZJH 角度容差（度）：缺省与上界都是哨兵 1e9，即不判
        abi::ParamSpec atol = spec("angleTol", "角度容差", T::Judge, "判定", P::Double, 1e9); atol.varMin = 0.0; atol.varMax = 1e9; atol.strSuffix = QStringLiteral("°"); atol.nDecimals = 3; v.push_back(atol);
        // 20260910 ZJH T2 P1 Task4：新键一律追加在现有条目之后（JSON 按键名读写，顺序不影响老配方兼容）。
        // 三者对应 add_metrology_object_line_measure 的 MeasureSigma 位置参数 + GenParam "distance_threshold"/
        // "rand_seed"（已用 HMetrologyModel.h 与 26.05 官方 html 文档核实：measure_sigma 是位置参数，不在这两个
        // 算子的 GenParamName 候选表内，不能塞进 GenParam；distance_threshold/rand_seed 才是真正的 GenParam）。
        // strTip 里点名的「半长」是 lineRoi.len2（垂直搜索半宽，本算子调用里真正喂给 MeasureLength1 的那个键）——
        // 不是 measureWidth（那个喂给 MeasureLength2，沿线切向半宽，与 Sigma 的 0.5× 约束无关，见 fromSet 的校验注释）
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;
        // 20261031 ZJH 提示点名 σ 的上限跟 lineRoi.len2 走，再加进规格表
        sg.strTip = QStringLiteral("HALCON measure_sigma：高斯平滑 σ，须 ≤ 0.5×量测半长（lineRoi.len2，垂直搜索半宽），否则量不到边"); v.push_back(sg);
        // 20261031 ZJH RANSAC 距离阈值 0.1 到 100 px，缺省 3.5 与 HALCON 相同
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5); dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1;
        // 20261031 ZJH 悬停提示，再加进规格表
        dt.strTip = QStringLiteral("HALCON distance_threshold：RANSAC 判内点的最大距离"); v.push_back(dt);
        // 20261031 ZJH 随机种子 0 到 1000000，缺省 42 与 HALCON 相同
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42); rs.varMin = 0; rs.varMax = 1000000;
        // 20261031 ZJH 提示里写明填 0 结果不可复现，再加进规格表
        rs.strTip = QStringLiteral("HALCON rand_seed：RANSAC 随机种子，固定后同参数复算结果逐位一致；填 0 表示用当前时间做种，结果不可复现"); v.push_back(rs);
        // 20260912 ZJH A2-T3：metrology 也补插值档位（HALCON 键名 measure_interpolation，已核实它在
        // add_metrology_object_{circle,line}_measure 的 GenParamName 表内，文档说明「含义/用法/缺省同
        // gen_measure_rectangle2 的 Interpolation 参数」）。缺省直接给 **bilinear**：量测扇区沿圆周/沿线
        // 排布，几乎每一个取样点都落在像素之间，最近邻会把亚像素信息抹平。依据见 A2-T1 评测台实测
        //（TestSubpixelAccuracy.cpp）：卡尺在旋转 ROI 下最近邻的偏差约为双线性的 23 倍，同一机理。
        // 影响面：老配方没有这个键，加载后落到新缺省，读数会有微小但非零的变化——用户 09-12「全做」已批准
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉框显示的文字
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 存进配方的 HALCON 取值，与上一行一一对应
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20261031 ZJH 悬停提示：为什么缺省双线性
        ip.strTip = QStringLiteral("HALCON measure_interpolation：量测扇区的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);  // 20261031 ZJH 加进规格表
        // 20260913 ZJH M6b / A-18 形位公差：直线度。定义按 GB/T 1958 的**最小包容区域宽度**——
        // 把所有实测边点投影到拟合线的法向，取 max(d) − min(d)，也就是「能把全部点夹进去的两条平行线
        // 相距多远」。不用 RMS：RMS 会把一处深 3 px 的崩边平均成零点几，而直线度要管的正是那一处。
        // 取值口径两条要写清楚：
        //   ① 统计的是 get_metrology_object_measures 返回的**全部**实测边点，含 RANSAC 判为外点的那些。
        //      这是有意的——毛刺、崩边、压痕本身就是外点，把它们剔掉等于把要找的缺陷扔了。
        //      代价是噪声也会顶高读数；噪声大就提 sigma 或 threshold，不要靠剔外点来"修"直线度。
        //   ② 与角度判定各管各的：一条线可以角度完全正确而边是波浪形（直线度大），
        //      也可以笔直但整条歪了（角差大）。两条都挂上才是完整的口径
        abi::ParamSpec st = spec("straightnessMax", "直线度上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 区间取到正负哨兵，显示三位小数、单位 px
        st.varMin = -1e9; st.varMax = 1e9; st.nDecimals = 3; st.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 悬停提示：口径含 RANSAC 外点
        st.strTip = QStringLiteral("全部实测边点到拟合线的最小包容带宽度（max−min），1e9 = 不判。"
                                   "含 RANSAC 外点——毛刺与崩边本身就是外点，剔掉就等于把要找的缺陷扔了");
        v.push_back(st);  // 20261031 ZJH 加进规格表
        return v;         // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集，再做 σ 与搜索半宽的跨键检查，全过才写成员
bool FitLineParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "FitLine")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    // 20260910 ZJH 跨键校验必须在写成员之前做（拒绝=一个字都没改，与 CaliperParams::fromSet 同一条纪律）：
    // r/dLen2/dSigma 先从校验完的 c 里取出来，判完再决定要不要往下写成员
    const QVariantMap r = c.value(QStringLiteral("lineRoi")).toMap();
    const double dLen2 = r.value(QStringLiteral("len2")).toDouble();  // 20261031 ZJH 垂直搜索半宽，跨键检查要用
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();  // 20261031 ZJH 高斯平滑 σ，跨键检查要用
    // 20260910 ZJH HALCON add_metrology_object_line_measure 的 MeasureSigma 须 ≤ 0.5×MeasureLength1；
    // 本算子调用（见 FitLineTool.cpp）里 MeasureLength1 传的是 lineRoi.len2（垂直于线的搜索半宽），不是
    // measureWidth（那是 MeasureLength2，沿线切向半宽，官方文档未把 Sigma 的约束跟它挂钩）——校验必须对齐
    // 真正喂给 HALCON 的那个键，不能套字面上更像「半长」的 measureWidth。超了高斯核比搜索窗还宽，量不到边
    if (dSigma > 0.5 * dLen2) {
        // 20261031 ZJH 文案带上当前 σ 与半长，各保留两位小数
        if (pErr) *pErr = QCoreApplication::translate("FitLineParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen2, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝：成员一个都不改
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    // 20261031 ZJH 直线区域中心
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();            // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 沿线半长与垂直搜索半宽
    m_roi.dLen1 = r.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = dLen2;
    m_dMeasureWidth = c.value(QStringLiteral("measureWidth")).toDouble();   // 20261031 ZJH 切向半宽
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();        // 20261031 ZJH 量测区个数
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();         // 20261031 ZJH 边幅值阈值
    m_bOutputProfile = c.value(QStringLiteral("outputProfile")).toBool();   // 20260922 ZJH 幅值曲线开关
    m_strTransition = c.value(QStringLiteral("transition")).toString();     // 20261031 ZJH 边极性
    m_bShowPoints = c.value(QStringLiteral("showPoints")).toBool();         // 20261110 ZJH 画量测点
    m_strLineDisplay = c.value(QStringLiteral("lineDisplay")).toString();   // 20261110 ZJH 线的画法
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();           // 20261031 ZJH 拟合分数下限
    // 20261031 ZJH 参考角与角度容差
    m_dAngleRef = c.value(QStringLiteral("angleRef")).toDouble(); m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();
    m_dSigma = dSigma;  // 20261031 ZJH 已过跨键检查的 σ
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();  // 20261031 ZJH RANSAC 距离阈值
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();                  // 20261031 ZJH RANSAC 随机种子
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();   // 20260912 ZJH A2-T3
    m_dStraightnessMax = c.value(QStringLiteral("straightnessMax")).toDouble();   // 20260913 ZJH A-18
    return true;  // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON（加键要同时改 specs、fromSet 与这里）
void FitLineParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 直线区域五个分量
    o.insert(QStringLiteral("lineRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("measureWidth"), m_dMeasureWidth);  // 20261031 ZJH 切向半宽
    // 20261031 ZJH 量测区个数与边幅值阈值
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures); o.insert(QStringLiteral("threshold"), m_dThreshold);
    // 20261031 ZJH 边极性与拟合分数下限
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("minScore"), m_dMinScore);
    // 20261031 ZJH 参考角与角度容差
    o.insert(QStringLiteral("angleRef"), m_dAngleRef); o.insert(QStringLiteral("angleTol"), m_dAngleTol);
    // 20260910 ZJH 三个新键照常落盘；fromJson 走 ParamSet::validate，老配方缺这三个键时自动回落 specs() 缺省
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold); o.insert(QStringLiteral("randSeed"), m_nRandSeed);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);   // 20260912 ZJH A2-T3 照常落盘；老配方缺键时 validate 填 specs() 缺省
    o.insert(QStringLiteral("straightnessMax"), m_dStraightnessMax);   // 20260913 ZJH A-18
    // 20260922 ZJH **加新键要同时改三处**（specs / fromSet / toJson），今天加 outputProfile 时漏了这一处。
    // 漏掉的表现极隐蔽：界面上勾得上、当场也生效，**一存盘再打开就没了**——
    // 因为它从来没被写进 JSON。下面那条往返用例就是为了不再靠人记得
    o.insert(QStringLiteral("outputProfile"), m_bOutputProfile);
    o.insert(QStringLiteral("showPoints"), m_bShowPoints);         // 20261110 ZJH 画量测点
    o.insert(QStringLiteral("lineDisplay"), m_strLineDisplay);     // 20261110 ZJH 线的画法
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void FitLineParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
