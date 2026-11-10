#include "DeformableMatchParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& DeformableMatchParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // 20261031 ZJH 形变类型（建模输入）：局部 / 透视 / 描述符三选一，缺省局部
        abi::ParamSpec mode = spec("mode", "形变类型", T::Field, "模型", P::Enum, QStringLiteral("local"));
        // 20261031 ZJH 三个取值，与下一行的中文显示名一一对应
        mode.lstEnumValue = {QStringLiteral("local"), QStringLiteral("planar"), QStringLiteral("descriptor")};
        // 20261031 ZJH 下拉框里显示的中文名
        mode.lstEnumText = {QStringLiteral("局部形变"), QStringLiteral("透视形变"), QStringLiteral("描述符")};
        // 20261031 ZJH 悬停提示：按件怎么变选模式，改了要重训
        mode.strTip = QStringLiteral("按「件怎么变」选（书 11.4.5–11.4.7）：件本身会弯/胀（薄膜、软包）选局部形变，结果带变形后的轮廓；"
                                     "件是平面、相机斜看（标签、板卡）选透视形变，结果是单应矩阵；纹理丰富还要快选描述符，"
                                     "靠角点而不是边缘，分数是内点比例。改这一项要重训");
        v.push_back(mode);  // 20261031 ZJH 形变类型登记进规格表
        // 20261031 ZJH 模型区域（建模输入）：参考图上框模板的轴对齐矩形，缺省 0..100
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        // 20261109 ZJH R1（用户 11-09「这个矩形不能旋转」）：模型框改成旋转矩形；值两种存法都认（ModelBox.h：老四键 = 转角 0，rect2 五键 = 转过的框），缺省仍写老四键
        roi.lstEnumText = {QStringLiteral("rect2")};  // 20261031 ZJH Roi 的形状（20261109 ZJH R1：rect1 → rect2）
        // 20261031 ZJH 提示：局部 / 透视吃框内边缘，描述符吃框内角点（20261109 ZJH R1：补一句能转）
        roi.strTip = QStringLiteral("参考图上框出模板。局部/透视形变吃的是框内的**边缘**，描述符吃的是框内的**角点**——"
                                    "描述符模式下框里至少要有几十个角点（光滑的件、纯色块不行）；斜着的件拖角上的手柄把框转过去");
        v.push_back(roi);  // 20261031 ZJH 模型区域登记进规格表
        // 20261031 ZJH 参考图路径：给了才能训练，空串表示只从模型文件装载
        abi::ParamSpec ri = spec("refImage", "参考图", T::Field, "模型", P::File, QString());
        ri.strFileFilter = QStringLiteral("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        // 20261031 ZJH 提示：相对路径按配方目录解析
        ri.strTip = QStringLiteral("训练用的参考图路径（相对路径按配方目录解）。给了它就能训；留空则只从「模型文件」装载");
        v.push_back(ri);  // 20261031 ZJH 参考图登记进规格表
        // 20261031 ZJH 模型文件路径：训练完落盘的位置，空串表示只放在内存里
        abi::ParamSpec mf = spec("modelFile", "模型文件", T::Field, "模型", P::File, QString());
        mf.strFileFilter = QStringLiteral("模型文件 (*.dfm);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        // 20261031 ZJH 提示：后缀按模式自动定，局部 / 透视是 .dfm，描述符是 .dsm
        mf.strTip = QStringLiteral("训练完落盘的路径（局部/透视是 .dfm，描述符是 .dsm，后缀按模式自动定）。**留空就只在内存里**——换配方或重启就没了");
        v.push_back(mf);  // 20261031 ZJH 模型文件登记进规格表
        // 20261031 ZJH 训练计数（专家档）：每递增一次就用参考图重训一次
        abi::ParamSpec tr = spec("trainRequest", "训练计数", T::Expert, "模型", P::Int, 0);
        tr.varMin = 0; tr.varMax = 1000000000;  // 20261031 ZJH 界面只往上加，值一变就算点一次训练，上限给足
        // 20261031 ZJH 提示：界面「训练」按钮改的就是它
        tr.strTip = QStringLiteral("递增一次 = 用参考图重训一次。界面的「训练」按钮改的就是它（与形状匹配、NCC 同一套机制）");
        v.push_back(tr);                        // 20261031 ZJH 训练计数登记进规格表
        // 20261031 ZJH 金字塔层数（专家档，建模输入），0 表示交给 HALCON 自动定
        abi::ParamSpec nl = spec("numLevels", "金字塔层数", T::Expert, "建模", P::Int, 0);
        nl.varMin = 0; nl.varMax = 10; nl.strTip = QStringLiteral("0 = auto");  // 20261031 ZJH 0..10 层，0 为自动
        // 20261031 ZJH 只在局部 / 透视模式下显示，描述符模式用不到
        nl.strDependKey = QStringLiteral("mode"); nl.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(nl);  // 20261031 ZJH 金字塔层数登记进规格表
        // 20261031 ZJH 起始角（度）：查找时角度窗的起点，缺省 -30°
        abi::ParamSpec as = spec("angleStart", "起始角", T::Field, "建模", P::Double, -30.0);
        // 20261031 ZJH 范围 ±180°，一位小数，单位度
        as.varMin = -180.0; as.varMax = 180.0; as.nDecimals = 1; as.strSuffix = QStringLiteral("°");
        // 20261031 ZJH 只在局部 / 透视模式下显示
        as.strDependKey = QStringLiteral("mode"); as.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        // 20261031 ZJH 提示：角度窗越窄越快，描述符模式不用角度
        as.strTip = QStringLiteral("形变模型的角度范围越窄越快；描述符模式不用角度（透视本身就含旋转）");
        v.push_back(as);  // 20261031 ZJH 起始角登记进规格表
        // 20261031 ZJH 角度范围（度）：从起始角往正方向扫多大，缺省 60°
        abi::ParamSpec ae = spec("angleExtent", "角度范围", T::Field, "建模", P::Double, 60.0);
        // 20261031 ZJH 0..360°，一位小数，单位度
        ae.varMin = 0.0; ae.varMax = 360.0; ae.nDecimals = 1; ae.strSuffix = QStringLiteral("°");
        // 20261031 ZJH 只在局部 / 透视模式下显示
        ae.strDependKey = QStringLiteral("mode"); ae.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ae);  // 20261031 ZJH 角度范围登记进规格表
        // 20261031 ZJH 角度步长（专家档，建模输入），0 表示自动
        abi::ParamSpec ast = spec("angleStep", "角度步长", T::Expert, "建模", P::Double, 0.0);
        // 20261031 ZJH 0..45°，两位小数，0 为自动
        ast.varMin = 0.0; ast.varMax = 45.0; ast.nDecimals = 2; ast.strSuffix = QStringLiteral("°"); ast.strTip = QStringLiteral("0 = auto");
        // 20261031 ZJH 只在局部 / 透视模式下显示
        ast.strDependKey = QStringLiteral("mode"); ast.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ast);  // 20261031 ZJH 角度步长登记进规格表
        // 20261031 ZJH 行方向最小缩放（建模输入），缺省 0.9
        abi::ParamSpec smn = spec("scaleMin", "最小缩放", T::Field, "建模", P::Double, 0.9);
        smn.varMin = 0.1; smn.varMax = 1.0; smn.nDecimals = 2;  // 20261031 ZJH 下限 0.1..1，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        smn.strDependKey = QStringLiteral("mode"); smn.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        // 20261031 ZJH 提示：范围放宽会变慢，也更容易在纹理里找到假的
        smn.strTip = QStringLiteral("**行**方向的缩放范围。范围给宽了会慢，也更容易在纹理里找到假的");
        v.push_back(smn);  // 20261031 ZJH 最小缩放登记进规格表
        // 20261031 ZJH 行方向最大缩放（只在查找时生效），缺省 1.1
        abi::ParamSpec smx = spec("scaleMax", "最大缩放", T::Field, "建模", P::Double, 1.1);
        smx.varMin = 1.0; smx.varMax = 10.0; smx.nDecimals = 2;  // 20261031 ZJH 上限 1..10，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        smx.strDependKey = QStringLiteral("mode"); smx.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(smx);  // 20261031 ZJH 最大缩放登记进规格表
        // 20260922 ZJH 列方向缩放单独成键。此前行列共用 scaleMin/scaleMax，于是缺省的 0.9~1.1
        // 变成一个**二维各向异性**缩放空间，而用户在界面上根本没有钮能把它关掉。
        // HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0. The search is then performed
        // with isotropic scaling only, **which is much faster**.」
        // 实测（20 MP 真图、600×600 模板）：行列都放 0.9~1.1 是 4108 ms/帧，列钉成 1.0 之后 154 ms —— **27 倍**。
        // 所以缺省就给 1.0/1.0（各向同性快档），要各向异性再自己放开
        abi::ParamSpec scmn = spec("scaleColMin", "列向最小缩放", T::Expert, "建模", P::Double, 1.0);
        scmn.varMin = 0.1; scmn.varMax = 1.0; scmn.nDecimals = 2;  // 20261031 ZJH 下限 0.1..1，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        scmn.strDependKey = QStringLiteral("mode"); scmn.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        // 20261031 ZJH 提示：行列一起放开才是各向异性搜索，很慢
        scmn.strTip = QStringLiteral("列方向的缩放下限。与上面两个一起放开才是各向异性搜索——**很贵**，"
                                     "实测 20 MP 图上比各向同性慢 27 倍。件只是整体大小有波动就别动它");
        v.push_back(scmn);  // 20261031 ZJH 列向最小缩放登记进规格表
        // 20261031 ZJH 列方向最大缩放（专家档），缺省 1.0
        abi::ParamSpec scmx = spec("scaleColMax", "列向最大缩放", T::Expert, "建模", P::Double, 1.0);
        scmx.varMin = 1.0; scmx.varMax = 10.0; scmx.nDecimals = 2;  // 20261031 ZJH 上限 1..10，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        scmx.strDependKey = QStringLiteral("mode"); scmx.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(scmx);  // 20261031 ZJH 列向最大缩放登记进规格表
        // 20261031 ZJH 模板边缘对比度（专家档，建模输入），0 表示自动
        abi::ParamSpec ct = spec("contrast", "对比度", T::Expert, "建模", P::Int, 0);
        // 20261031 ZJH 0..255 灰度，提示调高会丢弱边
        ct.varMin = 0; ct.varMax = 255; ct.strTip = QStringLiteral("0 = auto。模板里边缘的最低梯度幅值；调高会丢弱边");
        // 20261031 ZJH 只在局部 / 透视模式下显示，描述符模式不看边缘
        ct.strDependKey = QStringLiteral("mode"); ct.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(ct);  // 20261031 ZJH 对比度登记进规格表
        // 20261031 ZJH 最低对比度（专家档，建模时定下，查找时用来压噪声），0 表示自动
        abi::ParamSpec mc = spec("minContrast", "最低对比度", T::Expert, "建模", P::Int, 0);
        // 20261031 ZJH 0..255 灰度
        mc.varMin = 0; mc.varMax = 255; mc.strTip = QStringLiteral("0 = auto。查找时图上边缘至少要有的梯度幅值，压噪声用");
        // 20261031 ZJH 只在局部 / 透视模式下显示
        mc.strDependKey = QStringLiteral("mode"); mc.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(mc);  // 20261031 ZJH 最低对比度登记进规格表
        // 20261031 ZJH 描述符模式的角点检测器（专家档，建模输入），缺省 Harris 二项式
        abi::ParamSpec det = spec("detector", "角点检测", T::Expert, "建模", P::Enum, QStringLiteral("harris_binomial"));
        // 20261031 ZJH 三个取值，与下一行的显示名一一对应
        det.lstEnumValue = {QStringLiteral("harris_binomial"), QStringLiteral("harris"), QStringLiteral("lepetit")};
        // 20261031 ZJH 下拉框里的显示名
        det.lstEnumText = {QStringLiteral("Harris 二项式"), QStringLiteral("Harris"), QStringLiteral("Lepetit")};
        // 20261031 ZJH 只在描述符模式下显示
        det.strDependKey = QStringLiteral("mode"); det.lstShowWhen = {QStringLiteral("descriptor")};
        det.strTip = QStringLiteral("harris_binomial 最稳，lepetit 最快但角点质量差些");  // 20261031 ZJH 提示：二项式最稳，lepetit 最快
        v.push_back(det);  // 20261031 ZJH 角点检测登记进规格表
        // 20261031 ZJH 最低分数（查找期）：低于它的候选直接不报，缺省 0.5
        abi::ParamSpec ms = spec("minScore", "最低分数", T::Field, "查找", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; ms.nDecimals = 2;                   // 20261031 ZJH 0..1，两位小数
        // 20261031 ZJH 提示：局部 / 透视是边缘找到的比例，描述符是内点比例
        ms.strTip = QStringLiteral("低于它的候选直接不报。局部/透视：模型边缘被找到的比例；描述符：内点比例。都是 0..1");
        v.push_back(ms);  // 20261031 ZJH 最低分数登记进规格表
        // 20261031 ZJH 查找个数，缺省 1
        abi::ParamSpec nm = spec("numMatches", "查找个数", T::Field, "查找", P::Int, 1);
        // 20261031 ZJH 0..100，0 表示找全部，提示里说明单值字段只是分数最高的那个，随后登记进规格表
        nm.varMin = 0; nm.varMax = 100; nm.strTip = QStringLiteral("0 = 找全部。找多个时：行 / 列 / 分数这些单值字段只是分数最高的那个，全部的在「全部…」字段里；"
                                                                  "下游跟着本节点位置量的节点也只量这一个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N"); v.push_back(nm);
        // 20260928 ZJH ⑤b 逐个检测：引擎读这个键决定下游逐个跑，算子自己不用它；专家档（Ruling ⑤b-u）
        abi::ParamSpec pi = spec("perInstance", "逐个检测", T::Expert, "查找", P::Bool, false);
        // 20261031 ZJH 提示：逐个检测的作用与代价，随后登记进规格表
        pi.strTip = QStringLiteral("对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号按分数排，同一位置每件可能换号"); v.push_back(pi);
        // 20260928 ZJH ⑤b P5b 固定穴位（R9 / R11）：三个都藏着，由节点设置窗口的「穴位」页写（示教、增删、容差、核对）
        abi::ParamSpec cav = spec("cavities", "穴位", T::Hidden, "穴位", P::Text, QString());
        // 20261031 ZJH 提示：有穴位就是固定穴位模式，随后登记进规格表
        cav.strTip = QStringLiteral("示教的穴位（参考系坐标）。有穴位 = 固定穴位模式：找到的个按穴归位，结果按穴排、空穴留位，另判有料穴数与穴位外；"
                                    "穴位跟着输入基准走（有上游基准就跟）"); v.push_back(cav);
        abi::ParamSpec ctol = spec("cavityTol", "穴位容差", T::Hidden, "穴位", P::Double, 0.0);   // 名字避开上面「对比度」的 ct
        // 20261031 ZJH 容差 0..100000 像素，一位小数，0 为自动
        ctol.varMin = 0.0; ctol.varMax = 100000.0; ctol.nDecimals = 1; ctol.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：0 表示相邻穴最小间距的一半，随后登记进规格表
        ctol.strTip = QStringLiteral("件中心离穴位多远以内算归这一穴（参考系像素）。0 = 自动：相邻穴最小间距的一半；大于半间距时按半间距算"); v.push_back(ctol);
        // 20261031 ZJH 穴位示教时的模型指纹（隐藏档），模型改过时用来提醒重新示教
        v.push_back(spec("cavityFp", "穴位示教指纹", T::Hidden, "穴位", P::Text, QString()));
        // 20260922 ZJH 搜索区域（与形状匹配 09-12 那一版同一套语义与实现）。
        // 此前本算子把**整帧**直接喂给 find_\*：20 MP 图上找一个 600×600 的模板，
        // 每个角度 × 每个缩放档都要把整幅扫一遍，而零件只占视野一小块。
        // HALCON 的提速清单里「把搜索限制到 ROI」排第一条，收益按面积比例
        abi::ParamSpec smode = spec("searchMode", "搜索范围", T::Field, "查找", P::Enum, QStringLiteral("full"));
        smode.lstEnumText = {QStringLiteral("整幅图"), QStringLiteral("指定区域")};  // 20261031 ZJH 下拉框显示名，与取值一一对应
        smode.lstEnumValue = {QStringLiteral("full"), QStringLiteral("roi")};  // 20261031 ZJH 取值：整幅 / 只在框里
        // 20261031 ZJH 提示：指定区域时只在框里搜，框跟随上游基准
        smode.strTip = QStringLiteral("指定区域时只在框里搜索，大幅面相机上能省掉大量无谓扫描；区域跟随上游基准坐标系");
        v.push_back(smode);  // 20261031 ZJH 搜索范围登记进规格表
        // 20261031 ZJH 搜索区域：轴对齐矩形，缺省 0..100
        abi::ParamSpec sroi = spec("searchRoi", "搜索区域", T::Field, "查找", P::Roi,
                                   QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        sroi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH 形状：轴对齐矩形
        sroi.strDependKey = QStringLiteral("searchMode");  // 20261031 ZJH 显示与否看搜索范围
        sroi.lstShowWhen = {QStringLiteral("roi")};        // 20261031 ZJH 只在选了指定区域时显示
        // 20261031 ZJH 提示：判的是实例中心在框内，轮廓可以探出框外
        sroi.strTip = QStringLiteral("判据是**实例中心**落在框内，轮廓可以探出框外（HALCON 既有语义）——给框留点余量");
        v.push_back(sroi);  // 20261031 ZJH 搜索区域登记进规格表
        // 20261031 ZJH 最大重叠（专家档）：两个实例重叠超过这个比例时只留一个，缺省 0.5
        abi::ParamSpec mo = spec("maxOverlap", "最大重叠", T::Expert, "查找", P::Double, 0.5);
        mo.varMin = 0.0; mo.varMax = 1.0; mo.nDecimals = 2;  // 20261031 ZJH 0..1，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        mo.strDependKey = QStringLiteral("mode"); mo.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        v.push_back(mo);  // 20261031 ZJH 最大重叠登记进规格表
        // 20261031 ZJH 贪婪度（专家档），缺省 0.9
        abi::ParamSpec gr = spec("greediness", "贪婪度", T::Expert, "查找", P::Double, 0.9);
        gr.varMin = 0.0; gr.varMax = 1.0; gr.nDecimals = 2;  // 20261031 ZJH 0..1，两位小数
        // 20261031 ZJH 只在局部 / 透视模式下显示
        gr.strDependKey = QStringLiteral("mode"); gr.lstShowWhen = {QStringLiteral("local"), QStringLiteral("planar")};
        gr.strTip = QStringLiteral("越高越快、越容易漏；0 = 保证不漏但最慢");  // 20261031 ZJH 提示：越高越快、越容易漏
        v.push_back(gr);  // 20261031 ZJH 贪婪度登记进规格表
        // 20261031 ZJH 输入图键（专家档）：从结果表的哪个「节点.字段」取图，缺省接图像源
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261031 ZJH 判定：分数下限，缺省 0.6
        abi::ParamSpec smin = spec("scoreMin", "分数下限", T::Judge, "判定", P::Double, 0.6);
        smin.varMin = 0.0; smin.varMax = 1.0; smin.nDecimals = 2; v.push_back(smin);  // 20261031 ZJH 0..1，两位小数，登记进规格表
        // 20261031 ZJH 判定：个数下限，缺省 1
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Int, 1);
        // 20261031 ZJH 0..100，0 表示找不到也不判 NG，登记进规格表
        cmin.varMin = 0; cmin.varMax = 100; cmin.strTip = QStringLiteral("0 = 找不到也不判 NG"); v.push_back(cmin);
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员：先按规格校验、再做跨键检查，最后逐键赋值
bool DeformableMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "DeformableMatch")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    // 20261031 ZJH 模型区域（20261109 ZJH R1：两种存法都认；dR1..dC2 是框在自己方向上摆正后的范围，量宽高转不转口径一样）
    const abi::ModelBox box = abi::modelBoxOf(c.value(QStringLiteral("modelRoi")).toMap());
    // 20261031 ZJH 模型区域左上角（行、列）
    const double dR1 = box.dR1, dC1 = box.dC1;
    // 20261031 ZJH 模型区域右下角（行、列）
    const double dR2 = box.dR2, dC2 = box.dC2;
    // 跨键：模板至少 16×16——形变模型要建金字塔、描述符要凑得出角点
    if (dR2 - dR1 < 16.0 || dC2 - dC1 < 16.0) {
        // 20261031 ZJH 报出框的宽×高
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "模型区域太小（%1×%2）：至少 16×16").arg(dC2 - dC1, 0, 'f', 0).arg(dR2 - dR1, 0, 'f', 0);
        return false;      // 20261031 ZJH 拒绝：此时成员一个都没写
    }
    // 20261031 ZJH 行方向缩放的上下限
    const double dSMin = c.value(QStringLiteral("scaleMin")).toDouble(), dSMax = c.value(QStringLiteral("scaleMax")).toDouble();
    if (dSMax < dSMin) {   // 跨键：单键范围已各自钳在 [0.1,1] / [1,10]，这里只剩相等或反向
        // 20261031 ZJH 报出两个值
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "scaleMax（%1）不能小于 scaleMin（%2）").arg(dSMax).arg(dSMin);
        return false;      // 20261031 ZJH 拒绝：此时成员一个都没写
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_strMode = c.value(QStringLiteral("mode")).toString();            // 20261031 ZJH 形变类型
    m_strRefImage = c.value(QStringLiteral("refImage")).toString();    // 20261031 ZJH 参考图路径
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();  // 20261031 ZJH 模型文件路径
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();  // 20261031 ZJH 训练计数
    m_roi = box;   // 20261031 ZJH 模型区域四个端点（20261109 ZJH R1：整个框连同存法与转角一起收）
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();         // 20261031 ZJH 金字塔层数
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();    // 20261031 ZJH 起始角（度）
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();  // 20261031 ZJH 角度范围（度）
    m_dAngleStep = c.value(QStringLiteral("angleStep")).toDouble();      // 20261031 ZJH 角度步长（度）
    m_dScaleMin = dSMin; m_dScaleMax = dSMax;  // 20261031 ZJH 行方向缩放上下限（上面已核过）
    // 20260922 ZJH 列方向同款跨键校验：上限不能低于下限
    const double dSCMin = c.value(QStringLiteral("scaleColMin")).toDouble(), dSCMax = c.value(QStringLiteral("scaleColMax")).toDouble();
    if (dSCMax < dSCMin) {                     // 20261031 ZJH 列向上限低于下限就拒绝
        // 20261031 ZJH 报出两个值
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchParams", "scaleColMax（%1）不能小于 scaleColMin（%2）").arg(dSCMax).arg(dSCMin);
        return false;  // 20261031 ZJH 拒绝（此时前面几项成员已经赋过值）
    }
    m_dScaleColMin = dSCMin; m_dScaleColMax = dSCMax;  // 20261031 ZJH 列方向缩放上下限
    m_strSearchMode = c.value(QStringLiteral("searchMode")).toString();  // 20261031 ZJH 搜索范围（full / roi）
    {
        const QVariantMap sr = c.value(QStringLiteral("searchRoi")).toMap();  // 20261031 ZJH 搜索区域的 JSON 对象
        m_searchRoi.dR1 = sr.value(QStringLiteral("r1")).toDouble();          // 20261031 ZJH 搜索区域上边（行）
        m_searchRoi.dC1 = sr.value(QStringLiteral("c1")).toDouble();          // 20261031 ZJH 搜索区域左边（列）
        m_searchRoi.dR2 = sr.value(QStringLiteral("r2")).toDouble();          // 20261031 ZJH 搜索区域下边（行）
        m_searchRoi.dC2 = sr.value(QStringLiteral("c2")).toDouble();          // 20261031 ZJH 搜索区域右边（列）
    }
    m_nContrast = c.value(QStringLiteral("contrast")).toInt();                // 20261031 ZJH 模板边缘对比度（0 自动）
    m_nMinContrast = c.value(QStringLiteral("minContrast")).toInt();          // 20261031 ZJH 最低对比度（0 自动）
    m_strDetector = c.value(QStringLiteral("detector")).toString();           // 20261031 ZJH 角点检测器
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();             // 20261031 ZJH 最低分数
    m_nNumMatches = c.value(QStringLiteral("numMatches")).toInt();      // 20261031 ZJH 查找个数（0 找全部）
    m_bPerInstance = c.value(QStringLiteral("perInstance")).toBool();   // 20260928 ZJH ⑤b：引擎读，算子只保存
    m_strCavities = c.value(QStringLiteral("cavities")).toString();     // 20260928 ZJH ⑤b P5b：固定穴位
    m_dCavityTol = c.value(QStringLiteral("cavityTol")).toDouble();     // 20261031 ZJH 穴位容差（0 自动）
    m_strCavityFp = c.value(QStringLiteral("cavityFp")).toString();     // 20261031 ZJH 穴位示教指纹
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();   // 20261031 ZJH 最大重叠
    m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();   // 20261031 ZJH 贪婪度
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();       // 20261031 ZJH 判定：分数下限
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();          // 20261031 ZJH 判定：个数下限
    return true;  // 20261031 ZJH 全部写进成员
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void DeformableMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("mode"), m_strMode);            // 20261031 ZJH 形变类型
    o.insert(QStringLiteral("refImage"), m_strRefImage);    // 20261031 ZJH 参考图路径
    o.insert(QStringLiteral("modelFile"), m_strModelFile);  // 20261031 ZJH 模型文件路径
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);  // 20261031 ZJH 训练计数
    // 20261031 ZJH 模型区域按 r1 / c1 / r2 / c2 四个键存（20261109 ZJH R1：按原样写——老四键还是四键、旋转框写 rect2 五键）
    o.insert(QStringLiteral("modelRoi"), QJsonObject::fromVariantMap(abi::modelBoxMap(m_roi)));
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);        // 20261031 ZJH 金字塔层数
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);      // 20261031 ZJH 起始角（度）
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);    // 20261031 ZJH 角度范围（度）
    o.insert(QStringLiteral("angleStep"), m_dAngleStep);        // 20261031 ZJH 角度步长（度）
    o.insert(QStringLiteral("scaleMin"), m_dScaleMin);          // 20261031 ZJH 行方向最小缩放
    o.insert(QStringLiteral("scaleMax"), m_dScaleMax);          // 20261031 ZJH 行方向最大缩放
    o.insert(QStringLiteral("scaleColMin"), m_dScaleColMin);    // 20261031 ZJH 列方向最小缩放
    o.insert(QStringLiteral("scaleColMax"), m_dScaleColMax);    // 20261031 ZJH 列方向最大缩放
    o.insert(QStringLiteral("searchMode"), m_strSearchMode);    // 20261031 ZJH 搜索范围
    // 20261031 ZJH 搜索区域按同样四个键存
    o.insert(QStringLiteral("searchRoi"), QJsonObject{{"r1", m_searchRoi.dR1}, {"c1", m_searchRoi.dC1},
                                                      {"r2", m_searchRoi.dR2}, {"c2", m_searchRoi.dC2}});
    o.insert(QStringLiteral("contrast"), m_nContrast);          // 20261031 ZJH 模板边缘对比度
    o.insert(QStringLiteral("minContrast"), m_nMinContrast);    // 20261031 ZJH 最低对比度
    o.insert(QStringLiteral("detector"), m_strDetector);        // 20261031 ZJH 角点检测器
    o.insert(QStringLiteral("minScore"), m_dMinScore);          // 20261031 ZJH 最低分数
    o.insert(QStringLiteral("numMatches"), m_nNumMatches);     // 20261031 ZJH 查找个数
    o.insert(QStringLiteral("perInstance"), m_bPerInstance);   // 20260928 ZJH ⑤b
    o.insert(QStringLiteral("cavities"), m_strCavities);       // 20260928 ZJH ⑤b P5b
    o.insert(QStringLiteral("cavityTol"), m_dCavityTol);       // 20261031 ZJH 穴位容差
    o.insert(QStringLiteral("cavityFp"), m_strCavityFp);       // 20261031 ZJH 穴位示教指纹
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);     // 20261031 ZJH 最大重叠
    o.insert(QStringLiteral("greediness"), m_dGreediness);     // 20261031 ZJH 贪婪度
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);         // 20261031 ZJH 判定：分数下限
    o.insert(QStringLiteral("countMin"), m_nCountMin);         // 20261031 ZJH 判定：个数下限
}

// 20261031 ZJH 从 JSON 读回参数：转成值集后走同一套校验与赋值，失败原因丢弃不报
void DeformableMatchParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
