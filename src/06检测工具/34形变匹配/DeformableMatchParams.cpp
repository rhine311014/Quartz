#include "DeformableMatchParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& DeformableMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec mode = spec("mode", "形变类型", T::Field, "模型", P::Enum, QStringLiteral("local"));
        mode.lstEnumValue = {QStringLiteral("local"), QStringLiteral("planar"), QStringLiteral("descriptor")};
        mode.lstEnumText = {QStringLiteral("局部形变"), QStringLiteral("透视形变"), QStringLiteral("描述符")};
        mode.strTip = QStringLiteral("按「件怎么变」选（书 11.4.5–11.4.7）：件本身会弯/胀（薄膜、软包）选局部形变，结果带变形后的轮廓；"
                                     "件是平面、相机斜看（标签、板卡）选透视形变，结果是单应矩阵；纹理丰富还要快选描述符，"
                                     "靠角点而不是边缘，分数是内点比例。改这一项要重训");
        v.push_back(mode);
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        roi.strTip = QStringLiteral("参考图上框出模板。局部/透视形变吃的是框内的**边缘**，描述符吃的是框内的**角点**——"
                                    "描述符模式下框里至少要有几十个角点（光滑的件、纯色块不行）");
        v.push_back(roi);
        abi::ParamSpec ri = spec("refImage", "参考图", T::Field, "模型", P::File, QString());
        ri.strFileFilter = QStringLiteral("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        ri.strTip = QStringLiteral("训练用的参考图路径（相对路径按配方目录解）。给了它就能训；留空则只从「模型文件」装载");
        v.push_back(ri);
        abi::ParamSpec mf = spec("modelFile", "模型文件", T::Field, "模型", P::File, QString());
        mf.strFileFilter = QStringLiteral("模型文件 (*.dfm);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        mf.strTip = QStringLiteral("训练完落盘的路径（局部/透视是 .dfm，描述符是 .dsm，后缀按模式自动定）。**留空就只在内存里**——换配方或重启就没了");
        v.push_back(mf);
        abi::ParamSpec tr = spec("trainRequest", "训练计数", T::Expert, "模型", P::Int, 0);
        tr.varMin = 0; tr.varMax = 1000000000;
        tr.strTip = QStringLiteral("递增一次 = 用参考图重训一次。界面的「训练」按钮改的就是它（与形状匹配、NCC 同一套机制）");
        v.push_back(tr);
        abi::ParamSpec nl = spec("numLevels", "金字塔层数", T::Expert, "建模", P::Int, 0);
        nl.varMin = 0; nl.varMax = 10; nl.strTip = QStringLiteral("0 = auto");
        nl.strDependKey = QStringLiteral("mode"); nl.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(nl);
        abi::ParamSpec as = spec("angleStart", "起始角", T::Field, "建模", P::Double, -30.0);
        as.varMin = -180.0; as.varMax = 180.0; as.nDecimals = 1; as.strSuffix = QStringLiteral("°");
        as.strDependKey = QStringLiteral("mode"); as.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        as.strTip = QStringLiteral("形变模型的角度范围越窄越快；描述符模式不用角度（透视本身就含旋转）");
        v.push_back(as);
        abi::ParamSpec ae = spec("angleExtent", "角度范围", T::Field, "建模", P::Double, 60.0);
        ae.varMin = 0.0; ae.varMax = 360.0; ae.nDecimals = 1; ae.strSuffix = QStringLiteral("°");
        ae.strDependKey = QStringLiteral("mode"); ae.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ae);
        abi::ParamSpec ast = spec("angleStep", "角度步长", T::Expert, "建模", P::Double, 0.0);
        ast.varMin = 0.0; ast.varMax = 45.0; ast.nDecimals = 2; ast.strSuffix = QStringLiteral("°"); ast.strTip = QStringLiteral("0 = auto");
        ast.strDependKey = QStringLiteral("mode"); ast.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ast);
        abi::ParamSpec smn = spec("scaleMin", "最小缩放", T::Field, "建模", P::Double, 0.9);
        smn.varMin = 0.1; smn.varMax = 1.0; smn.nDecimals = 2;
        smn.strDependKey = QStringLiteral("mode"); smn.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        smn.strTip = QStringLiteral("**行**方向的缩放范围。范围给宽了会慢，也更容易在纹理里找到假的");
        v.push_back(smn);
        abi::ParamSpec smx = spec("scaleMax", "最大缩放", T::Field, "建模", P::Double, 1.1);
        smx.varMin = 1.0; smx.varMax = 10.0; smx.nDecimals = 2;
        smx.strDependKey = QStringLiteral("mode"); smx.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(smx);
        // 20260922 ZJH 列方向缩放单独成键。此前行列共用 scaleMin/scaleMax，于是缺省的 0.9~1.1
        // 变成一个**二维各向异性**缩放空间，而用户在界面上根本没有钮能把它关掉。
        // HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0. The search is then performed
        // with isotropic scaling only, **which is much faster**.」
        // 实测（20 MP 真图、600×600 模板）：行列都放 0.9~1.1 是 4108 ms/帧，列钉成 1.0 之后 154 ms —— **27 倍**。
        // 所以缺省就给 1.0/1.0（各向同性快档），要各向异性再自己放开
        abi::ParamSpec scmn = spec("scaleColMin", "列向最小缩放", T::Expert, "建模", P::Double, 1.0);
        scmn.varMin = 0.1; scmn.varMax = 1.0; scmn.nDecimals = 2;
        scmn.strDependKey = QStringLiteral("mode"); scmn.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        scmn.strTip = QStringLiteral("列方向的缩放下限。与上面两个一起放开才是各向异性搜索——**很贵**，"
                                     "实测 20 MP 图上比各向同性慢 27 倍。件只是整体大小有波动就别动它");
        v.push_back(scmn);
        abi::ParamSpec scmx = spec("scaleColMax", "列向最大缩放", T::Expert, "建模", P::Double, 1.0);
        scmx.varMin = 1.0; scmx.varMax = 10.0; scmx.nDecimals = 2;
        scmx.strDependKey = QStringLiteral("mode"); scmx.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(scmx);
        abi::ParamSpec ct = spec("contrast", "对比度", T::Expert, "建模", P::Int, 0);
        ct.varMin = 0; ct.varMax = 255; ct.strTip = QStringLiteral("0 = auto。模板里边缘的最低梯度幅值；调高会丢弱边");
        ct.strDependKey = QStringLiteral("mode"); ct.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ct);
        abi::ParamSpec mc = spec("minContrast", "最低对比度", T::Expert, "建模", P::Int, 0);
        mc.varMin = 0; mc.varMax = 255; mc.strTip = QStringLiteral("0 = auto。查找时图上边缘至少要有的梯度幅值，压噪声用");
        mc.strDependKey = QStringLiteral("mode"); mc.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(mc);
        abi::ParamSpec det = spec("detector", "角点检测", T::Expert, "建模", P::Enum, QStringLiteral("harris_binomial"));
        det.lstEnumValue = {QStringLiteral("harris_binomial"), QStringLiteral("harris"), QStringLiteral("lepetit")};
        det.lstEnumText = {QStringLiteral("Harris 二项式"), QStringLiteral("Harris"), QStringLiteral("Lepetit")};
        det.strDependKey = QStringLiteral("mode"); det.lstShowWhen = {QStringLiteral("descriptor")};
        det.strTip = QStringLiteral("harris_binomial 最稳，lepetit 最快但角点质量差些");
        v.push_back(det);
        abi::ParamSpec ms = spec("minScore", "最低分数", T::Field, "查找", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; ms.nDecimals = 2;
        ms.strTip = QStringLiteral("低于它的候选直接不报。局部/透视：模型边缘被找到的比例；描述符：内点比例。都是 0..1");
        v.push_back(ms);
        abi::ParamSpec nm = spec("numMatches", "查找个数", T::Field, "查找", P::Int, 1);
        nm.varMin = 0; nm.varMax = 100; nm.strTip = QStringLiteral("0 = 找全部。找多个时：行 / 列 / 分数这些单值字段只是分数最高的那个，全部的在「全部…」字段里；"
                                                                  "下游跟着本节点位置量的节点也只量这一个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N"); v.push_back(nm);
        // 20260928 ZJH ⑤b 逐个检测：引擎读这个键决定下游逐个跑，算子自己不用它；专家档（Ruling ⑤b-u）
        abi::ParamSpec pi = spec("perInstance", "逐个检测", T::Expert, "查找", P::Bool, false);
        pi.strTip = QStringLiteral("对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号按分数排，同一位置每件可能换号"); v.push_back(pi);
        // 20260928 ZJH ⑤b P5b 固定穴位（R9 / R11）：三个都藏着，由节点设置窗口的「穴位」页写（示教、增删、容差、核对）
        abi::ParamSpec cav = spec("cavities", "穴位", T::Hidden, "穴位", P::Text, QString());
        cav.strTip = QStringLiteral("示教的穴位（参考系坐标）。有穴位 = 固定穴位模式：找到的个按穴归位，结果按穴排、空穴留位，另判有料穴数与穴位外；"
                                    "穴位跟着输入基准走（有上游基准就跟）"); v.push_back(cav);
        abi::ParamSpec ctol = spec("cavityTol", "穴位容差", T::Hidden, "穴位", P::Double, 0.0);   // 名字避开上面「对比度」的 ct
        ctol.varMin = 0.0; ctol.varMax = 100000.0; ctol.nDecimals = 1; ctol.strSuffix = QStringLiteral("px");
        ctol.strTip = QStringLiteral("件中心离穴位多远以内算归这一穴（参考系像素）。0 = 自动：相邻穴最小间距的一半；大于半间距时按半间距算"); v.push_back(ctol);
        v.push_back(spec("cavityFp", "穴位示教指纹", T::Hidden, "穴位", P::Text, QString()));
        // 20260922 ZJH 搜索区域（与形状匹配 09-12 那一版同一套语义与实现）。
        // 此前本算子把**整帧**直接喂给 find_\*：20 MP 图上找一个 600×600 的模板，
        // 每个角度 × 每个缩放档都要把整幅扫一遍，而零件只占视野一小块。
        // HALCON 的提速清单里「把搜索限制到 ROI」排第一条，收益按面积比例
        abi::ParamSpec smode = spec("searchMode", "搜索范围", T::Field, "查找", P::Enum, QStringLiteral("full"));
        smode.lstEnumText = {QStringLiteral("整幅图"), QStringLiteral("指定区域")};
        smode.lstEnumValue = {QStringLiteral("full"), QStringLiteral("roi")};
        smode.strTip = QStringLiteral("指定区域时只在框里搜索，大幅面相机上能省掉大量无谓扫描；区域跟随上游基准坐标系");
        v.push_back(smode);
        abi::ParamSpec sroi = spec("searchRoi", "搜索区域", T::Field, "查找", P::Roi,
                                   QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        sroi.lstEnumText = {QStringLiteral("rect1")};
        sroi.strDependKey = QStringLiteral("searchMode");
        sroi.lstShowWhen = {QStringLiteral("roi")};
        sroi.strTip = QStringLiteral("判据是**实例中心**落在框内，轮廓可以探出框外（HALCON 既有语义）——给框留点余量");
        v.push_back(sroi);
        abi::ParamSpec mo = spec("maxOverlap", "最大重叠", T::Expert, "查找", P::Double, 0.5);
        mo.varMin = 0.0; mo.varMax = 1.0; mo.nDecimals = 2;
        mo.strDependKey = QStringLiteral("mode"); mo.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(mo);
        abi::ParamSpec gr = spec("greediness", "贪婪度", T::Expert, "查找", P::Double, 0.9);
        gr.varMin = 0.0; gr.varMax = 1.0; gr.nDecimals = 2;
        gr.strDependKey = QStringLiteral("mode"); gr.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        gr.strTip = QStringLiteral("越高越快、越容易漏；0 = 保证不漏但最慢");
        v.push_back(gr);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec smin = spec("scoreMin", "分数下限", T::Judge, "判定", P::Double, 0.6);
        smin.varMin = 0.0; smin.varMax = 1.0; smin.nDecimals = 2; v.push_back(smin);
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Int, 1);
        cmin.varMin = 0; cmin.varMax = 100; cmin.strTip = QStringLiteral("0 = 找不到也不判 NG"); v.push_back(cmin);
        return v;
    }();
    return s_vecSpecs;
}

bool DeformableMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "DeformableMatch")) return false;
    const QVariantMap roi = c.value(QStringLiteral("modelRoi")).toMap();
    const double dR1 = roi.value(QStringLiteral("r1")).toDouble(), dC1 = roi.value(QStringLiteral("c1")).toDouble();
    const double dR2 = roi.value(QStringLiteral("r2")).toDouble(), dC2 = roi.value(QStringLiteral("c2")).toDouble();
    // 跨键：模板至少 16×16——形变模型要建金字塔、描述符要凑得出角点
    if (dR2 - dR1 < 16.0 || dC2 - dC1 < 16.0) {
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "模型区域太小（%1×%2）：至少 16×16").arg(dC2 - dC1, 0, 'f', 0).arg(dR2 - dR1, 0, 'f', 0);
        return false;
    }
    const double dSMin = c.value(QStringLiteral("scaleMin")).toDouble(), dSMax = c.value(QStringLiteral("scaleMax")).toDouble();
    if (dSMax < dSMin) {   // 跨键：单键范围已各自钳在 [0.1,1] / [1,10]，这里只剩相等或反向
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "scaleMax（%1）不能小于 scaleMin（%2）").arg(dSMax).arg(dSMin);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strMode = c.value(QStringLiteral("mode")).toString();
    m_strRefImage = c.value(QStringLiteral("refImage")).toString();
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    m_roi.dR1 = dR1; m_roi.dC1 = dC1; m_roi.dR2 = dR2; m_roi.dC2 = dC2;
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();
    m_dAngleStep = c.value(QStringLiteral("angleStep")).toDouble();
    m_dScaleMin = dSMin; m_dScaleMax = dSMax;
    // 20260922 ZJH 列方向同款跨键校验：上限不能低于下限
    const double dSCMin = c.value(QStringLiteral("scaleColMin")).toDouble(), dSCMax = c.value(QStringLiteral("scaleColMax")).toDouble();
    if (dSCMax < dSCMin) {
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "scaleColMax（%1）不能小于 scaleColMin（%2）").arg(dSCMax).arg(dSCMin);
        return false;
    }
    m_dScaleColMin = dSCMin; m_dScaleColMax = dSCMax;
    m_strSearchMode = c.value(QStringLiteral("searchMode")).toString();
    {
        const QVariantMap sr = c.value(QStringLiteral("searchRoi")).toMap();
        m_searchRoi.dR1 = sr.value(QStringLiteral("r1")).toDouble();
        m_searchRoi.dC1 = sr.value(QStringLiteral("c1")).toDouble();
        m_searchRoi.dR2 = sr.value(QStringLiteral("r2")).toDouble();
        m_searchRoi.dC2 = sr.value(QStringLiteral("c2")).toDouble();
    }
    m_nContrast = c.value(QStringLiteral("contrast")).toInt();
    m_nMinContrast = c.value(QStringLiteral("minContrast")).toInt();
    m_strDetector = c.value(QStringLiteral("detector")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_nNumMatches = c.value(QStringLiteral("numMatches")).toInt();
    m_bPerInstance = c.value(QStringLiteral("perInstance")).toBool();   // 20260928 ZJH ⑤b：引擎读，算子只保存
    m_strCavities = c.value(QStringLiteral("cavities")).toString();     // 20260928 ZJH ⑤b P5b：固定穴位
    m_dCavityTol = c.value(QStringLiteral("cavityTol")).toDouble();
    m_strCavityFp = c.value(QStringLiteral("cavityFp")).toString();
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();
    m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();
    return true;
}

void DeformableMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("mode"), m_strMode);
    o.insert(QStringLiteral("refImage"), m_strRefImage);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);
    o.insert(QStringLiteral("angleStep"), m_dAngleStep);
    o.insert(QStringLiteral("scaleMin"), m_dScaleMin);
    o.insert(QStringLiteral("scaleMax"), m_dScaleMax);
    o.insert(QStringLiteral("scaleColMin"), m_dScaleColMin);
    o.insert(QStringLiteral("scaleColMax"), m_dScaleColMax);
    o.insert(QStringLiteral("searchMode"), m_strSearchMode);
    o.insert(QStringLiteral("searchRoi"), QJsonObject{{"r1", m_searchRoi.dR1}, {"c1", m_searchRoi.dC1},
                                                      {"r2", m_searchRoi.dR2}, {"c2", m_searchRoi.dC2}});
    o.insert(QStringLiteral("contrast"), m_nContrast);
    o.insert(QStringLiteral("minContrast"), m_nMinContrast);
    o.insert(QStringLiteral("detector"), m_strDetector);
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("numMatches"), m_nNumMatches);
    o.insert(QStringLiteral("perInstance"), m_bPerInstance);   // 20260928 ZJH ⑤b
    o.insert(QStringLiteral("cavities"), m_strCavities);       // 20260928 ZJH ⑤b P5b
    o.insert(QStringLiteral("cavityTol"), m_dCavityTol);
    o.insert(QStringLiteral("cavityFp"), m_strCavityFp);
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);
    o.insert(QStringLiteral("greediness"), m_dGreediness);
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);
    o.insert(QStringLiteral("countMin"), m_nCountMin);
}

void DeformableMatchParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
