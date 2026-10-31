// 20260918 ZJH P3 图像变换：见 ImageTransformParams.h 头注
#include "ImageTransformParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <initializer_list>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
// 20260918 ZJH 只在某些模式下显示：四种模式的参数完全不相干，全摆出来的话面板上永远有四分之三是废的
abi::ParamSpec whenMode(abi::ParamSpec s, std::initializer_list<const char*> lstModes) {
    s.strDependKey = QStringLiteral("mode");  // 20261031 ZJH 显示与否看变换模式
    for (const char* sz : lstModes) s.lstShowWhen << QString::fromUtf8(sz);  // 20261031 ZJH 列出的模式下才显示
    return s;  // 20261031 ZJH 交回补好显示条件的规格
}
// 20260918 ZJH 四点透视的八个坐标：标签里写死「① 左上」这样的序号，因为点的**顺序**是本节点
// 唯一的隐含约定——顺序错了结果是一张扭曲的图，而不是一个报错，最难查
abi::ParamSpec corner(const char* szKey, const char* szLabel, double dDef) {
    // 20261031 ZJH 角点坐标：±1e5 像素，归「四点透视」组，只在四点透视模式下显示
    return whenMode(dbl(szKey, szLabel, abi::ParamTier::Field, "四点透视", dDef, -1.0e5, 1.0e5), {"projective"});
}
}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& ImageTransformParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // ---- 输入 ----
        abi::ParamSpec from = spec("imageFrom", "输入图", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        // 20261031 ZJH 提示：连线时自动绑到上游
        from.strTip = QStringLiteral("要变换的图的结果键。连线时会自动绑到上游（09-18 起）");
        v.push_back(from);  // 20261031 ZJH 输入图登记进规格表
        // ---- 变换 ----
        abi::ParamSpec mode = spec("mode", "变换", T::Field, "变换", P::Enum, QStringLiteral("rotate"));
        // 20261031 ZJH 下拉框显示名，与下面的取值一一对应
        mode.lstEnumText = {QStringLiteral("旋转"), QStringLiteral("镜像"), QStringLiteral("缩放到指定尺寸"),
                            QStringLiteral("四点透视（拉正）"), QStringLiteral("两图拼接")};
        // 20261031 ZJH 五种取值：旋转 / 镜像 / 缩放 / 四点透视 / 两图拼接
        mode.lstEnumValue = {QStringLiteral("rotate"), QStringLiteral("mirror"), QStringLiteral("resize"),
                             QStringLiteral("projective"), QStringLiteral("tile")};   // 20261021 ZJH Q16c-P4：MERLIC Tile Images
        // 20261031 ZJH 悬停提示：本节点只做装机时定死的几何，跟着零件走的找几何校正
        mode.strTip = QStringLiteral("本节点做的是**装机时定一次、之后不再动**的几何：相机装歪了转回来、装反了镜像回来、"
                                     "整幅缩小提速、斜着拍的梯形拉成矩形。要跟着零件走的几何（摆正、圆环展开、跟随基准的裁剪）"
                                     "请用「几何校正」");
        v.push_back(mode);  // 20261031 ZJH 变换登记进规格表
        // 20261031 ZJH 旋转角度：±360°，缺省 90°，只在旋转模式下显示
        v.push_back(whenMode(dbl("angleDeg", "旋转角度", T::Field, "变换", 90.0, -360.0, 360.0,
                                 "绕图像中心旋转，单位度。90 / 180 / 270 是无损的整格旋转；"
                                 "其他角度会重采样一次，边缘略有模糊"), {"rotate"}));
        // 20261031 ZJH 镜像方向，缺省左右翻转
        abi::ParamSpec mirror = spec("mirrorMode", "镜像方向", T::Field, "变换", P::Enum, QStringLiteral("column"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        mirror.lstEnumText = {QStringLiteral("左右翻转"), QStringLiteral("上下翻转"), QStringLiteral("主对角翻转")};
        // 20260918 ZJH HALCON 的 mirror_image：'row' 是**沿行轴翻**即上下颠倒，'column' 是左右颠倒。
        // 这个命名极易读反（"row" 听起来像"翻行"其实是"绕行轴"），所以界面上只给中文方向，值在这里对死
        mirror.lstEnumValue = {QStringLiteral("column"), QStringLiteral("row"), QStringLiteral("diagonal")};
        // 20261031 ZJH 提示：从背面拍或经反射镜拍时选左右翻转
        mirror.strTip = QStringLiteral("相机装在反射镜后面、或从工件背面拍时，图是左右颠倒的，选「左右翻转」");
        v.push_back(whenMode(mirror, {"mirror"}));  // 20261031 ZJH 只在镜像模式下显示，登记进规格表
        // 20260918 ZJH 图幅给 [1, 100000] 的范围：validateParams 是**钳位**不是拒绝，所以 0 或负数
        // 会被夹回 1，fromSet 里再写一条「必须大于 0」永远不可达（09-13 已在别处踩过这个坑）
        abi::ParamSpec ow = spec("outWidth", "输出图宽", T::Field, "变换", P::Int, 512);
        ow.varMin = 1; ow.varMax = 100000;  // 20261031 ZJH 1..100000 像素
        ow.strTip = QStringLiteral("缩放：目标图宽；四点透视：拉正之后那张矩形图的宽");  // 20261031 ZJH 提示：缩放是目标宽，四点透视是拉正后的宽
        v.push_back(whenMode(ow, {"resize", "projective"}));     // 20261031 ZJH 只在缩放与四点透视下显示，登记进规格表
        // 20261031 ZJH 输出图高（整数），缺省 512
        abi::ParamSpec oh = spec("outHeight", "输出图高", T::Field, "变换", P::Int, 512);
        oh.varMin = 1; oh.varMax = 100000;                       // 20261031 ZJH 1..100000 像素
        v.push_back(whenMode(oh, {"resize", "projective"}));     // 20261031 ZJH 只在缩放与四点透视下显示，登记进规格表
        // ---- 四点透视 ----
        // 20260918 ZJH 源四边形的四个角，顺序 左上 → 右上 → 右下 → 左下，对应输出矩形的四角。
        // 缺省给的是一个正矩形（等于"不变换"），这样刚拖出节点、还没点四个角时跑一遍不会得到一张鬼图
        v.push_back(corner("srcRow1", "① 左上 行", 0.0));
        v.push_back(corner("srcCol1", "① 左上 列", 0.0));  // 20261031 ZJH 左上角的列
        v.push_back(corner("srcRow2", "② 右上 行", 0.0));  // 20261031 ZJH 右上角的行
        v.push_back(corner("srcCol2", "② 右上 列", 511.0));  // 20261031 ZJH 右上角的列
        v.push_back(corner("srcRow3", "③ 右下 行", 511.0));  // 20261031 ZJH 右下角的行
        v.push_back(corner("srcCol3", "③ 右下 列", 511.0));  // 20261031 ZJH 右下角的列
        v.push_back(corner("srcRow4", "④ 左下 行", 511.0));  // 20261031 ZJH 左下角的行
        v.push_back(corner("srcCol4", "④ 左下 列", 0.0));    // 20261031 ZJH 左下角的列
        // ---- 专家 ----
        abi::ParamSpec interp = spec("interpolation", "插值", T::Expert, "专家", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        interp.lstEnumText = {QStringLiteral("双线性"), QStringLiteral("最近邻"), QStringLiteral("加权（缩小时抗锯齿）")};
        // 20261031 ZJH 三种取值：双线性 / 最近邻 / 加权
        interp.lstEnumValue = {QStringLiteral("bilinear"), QStringLiteral("nearest_neighbor"), QStringLiteral("weighted")};
        // 20260929 ZJH 讲义精读 P2：提示按 affine_trans_image 文档改正。原写「双线性够用…大幅缩小（超过两倍）选加权」——
        // 文档的门槛是**任何**缩小：比例 < 1 时双线性「no smoothing is performed, which may cause severe aliasing effects」。
        // 另补一句四点透视只有两档（选加权会被参数校验拒绝）
        interp.strTip = QStringLiteral("放大、旋转用双线性即可；**只要有缩小（比例 < 1）**，双线性不做平滑、可能严重混叠（HALCON 文档原话），"
                                       "选加权——否则细线会被采样漏掉。二值图 / 标签图要保持灰度不被插出中间值时选最近邻。"
                                       "四点透视只支持双线性 / 最近邻");
        v.push_back(interp);  // 20261031 ZJH 插值登记进规格表
        // 20261031 ZJH 旋转后保持原图幅（专家档），缺省开
        abi::ParamSpec keep = spec("keepSize", "旋转后保持原图幅", T::Expert, "专家", P::Bool, true);
        // 20261031 ZJH 提示：开则切角但坐标系不变，关则画布外扩、下游 ROI 会偏
        keep.strTip = QStringLiteral("开：输出与输入同尺寸，转出画面的四角被切掉——下游 ROI 的坐标系不变，"
                                     "通常要的就是这个。关：画布跟着外扩以免切角，但图幅与原点都会变，"
                                     "下游按原图幅画的 ROI 会整体偏掉");
        v.push_back(whenMode(keep, {"rotate"}));  // 20261031 ZJH 只在旋转模式下显示，登记进规格表
        // 20261021 ZJH Q16c-P4（设计 R4）：两图拼接——第二张图与方向（高 / 宽不一致时补黑边）
        abi::ParamSpec fromB = spec("imageFromB", "第二张图", T::Field, "拼接", P::Text, QString());
        // 20261031 ZJH 提示：两张的通道数要一样
        fromB.strTip = QStringLiteral("拼在后面的那张图的结果键（如 图像源2.image）；两张的通道数要一样");
        v.push_back(whenMode(fromB, {"tile"}));  // 20261031 ZJH 只在拼接模式下显示，登记进规格表
        // 20261031 ZJH 拼接方向，缺省左右
        abi::ParamSpec dir = spec("tileDir", "拼接方向", T::Field, "拼接", P::Enum, QStringLiteral("horizontal"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        dir.lstEnumText = {QStringLiteral("左右（第二张在右）"), QStringLiteral("上下（第二张在下）")};
        dir.lstEnumValue = {QStringLiteral("horizontal"), QStringLiteral("vertical")};  // 20261031 ZJH 取值：horizontal / vertical
        v.push_back(whenMode(dir, {"tile"}));  // 20261031 ZJH 只在拼接模式下显示，登记进规格表
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员：先拦透视配加权，再逐键赋值，最后核四个角不重合
bool ImageTransformParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "ImageTransform")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    // 20260929 ZJH 讲义精读 P2（TDD）：四点透视走 projective_trans_image_size，它的插值只有 bilinear / nearest_neighbor
    // 两档（26.05 文档 List of values）。加权交下去运行时每帧抛异常、节点判 Failed——跨键校验在写成员之前拦住
    if (c.value(QStringLiteral("mode")).toString() == QLatin1String("projective")
        && c.value(QStringLiteral("interpolation")).toString() == QLatin1String("weighted")) {
        // 20261031 ZJH 说清为什么不行、该怎么选
        if (pErr) *pErr = QCoreApplication::translate("ImageTransformParams", "四点透视不支持「加权」插值（HALCON 的 projective_trans_image 只有双线性 / 最近邻两档）："
                                         "透视模式请选双线性；加权只对旋转、缩放两种模式有效");
        return false;  // 20261031 ZJH 拒绝：此时成员一个都没写
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_strMode = c.value(QStringLiteral("mode")).toString();            // 20261031 ZJH 变换
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();  // 20261031 ZJH 插值
    m_dAngleDeg = c.value(QStringLiteral("angleDeg")).toDouble();              // 20261031 ZJH 旋转角度
    m_bKeepSize = c.value(QStringLiteral("keepSize")).toBool();                // 20261031 ZJH 旋转后保持原图幅
    m_strMirrorMode = c.value(QStringLiteral("mirrorMode")).toString();        // 20261031 ZJH 镜像方向
    m_nOutWidth = c.value(QStringLiteral("outWidth")).toInt();                 // 20261031 ZJH 输出图宽
    m_nOutHeight = c.value(QStringLiteral("outHeight")).toInt();                    // 20261031 ZJH 输出图高
    m_strImageFromB = c.value(QStringLiteral("imageFromB")).toString().trimmed();   // 20261021 ZJH Q16c-P4
    // 20261031 ZJH 拼接方向：vertical 为上下，其余为左右
    m_bTileVertical = c.value(QStringLiteral("tileDir")).toString() == QStringLiteral("vertical");
    const char* arrKeyRow[4] = {"srcRow1", "srcRow2", "srcRow3", "srcRow4"};        // 20261031 ZJH 四个角行坐标的键名
    const char* arrKeyCol[4] = {"srcCol1", "srcCol2", "srcCol3", "srcCol4"};        // 20261031 ZJH 四个角列坐标的键名
    for (int i = 0; i < 4; ++i) {  // 20261031 ZJH 四个角逐个读
        m_arrSrcRow[i] = c.value(QString::fromUtf8(arrKeyRow[i])).toDouble();       // 20261031 ZJH 第 i 个角的行
        m_arrSrcCol[i] = c.value(QString::fromUtf8(arrKeyCol[i])).toDouble();       // 20261031 ZJH 第 i 个角的列
    }
    // 20260918 ZJH 四个角**两两不能重合**：重合之后四点不再张成一个四边形，
    // HALCON 求出来的是一个退化矩阵，结果图是一片糊——跑得通但全错，必须当场拦
    if (m_strMode == QLatin1String("projective")) {
        for (int i = 0; i < 4; ++i) {  // 20261031 ZJH 两两比较四个角
            for (int j = i + 1; j < 4; ++j) {  // 20261031 ZJH 只比后面的，每对只比一次
                // 20261031 ZJH 行、列都相等就算重合
                if (qFuzzyCompare(m_arrSrcRow[i], m_arrSrcRow[j]) && qFuzzyCompare(m_arrSrcCol[i], m_arrSrcCol[j])) {
                    // 20261031 ZJH 说清是哪两个点、重合在哪
                    if (pErr) *pErr = QCoreApplication::translate("ImageTransformParams", "四点透视的第 %1 点与第 %2 点重合了（都在 %3, %4）："
                                                     "四个角必须各不相同，否则拉出来是一片糊")
                                          .arg(i + 1).arg(j + 1).arg(m_arrSrcRow[i]).arg(m_arrSrcCol[i]);
                    return false;  // 20261031 ZJH 拒绝（此时成员已经写过）
                }
            }
        }
    }
    return true;  // 20261031 ZJH 通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void ImageTransformParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("mode"), m_strMode);            // 20261031 ZJH 变换
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);  // 20261031 ZJH 插值
    o.insert(QStringLiteral("angleDeg"), m_dAngleDeg);              // 20261031 ZJH 旋转角度
    o.insert(QStringLiteral("keepSize"), m_bKeepSize);              // 20261031 ZJH 旋转后保持原图幅
    o.insert(QStringLiteral("mirrorMode"), m_strMirrorMode);        // 20261031 ZJH 镜像方向
    o.insert(QStringLiteral("outWidth"), m_nOutWidth);              // 20261031 ZJH 输出图宽
    o.insert(QStringLiteral("outHeight"), m_nOutHeight);       // 20261031 ZJH 输出图高
    o.insert(QStringLiteral("imageFromB"), m_strImageFromB);   // 20261021 ZJH Q16c-P4
    // 20261031 ZJH 拼接方向存成 vertical / horizontal
    o.insert(QStringLiteral("tileDir"), m_bTileVertical ? QStringLiteral("vertical") : QStringLiteral("horizontal"));
    const char* arrKeyRow[4] = {"srcRow1", "srcRow2", "srcRow3", "srcRow4"};  // 20261031 ZJH 四个角行坐标的键名
    const char* arrKeyCol[4] = {"srcCol1", "srcCol2", "srcCol3", "srcCol4"};  // 20261031 ZJH 四个角列坐标的键名
    for (int i = 0; i < 4; ++i) {  // 20261031 ZJH 四个角逐个存
        o.insert(QString::fromUtf8(arrKeyRow[i]), m_arrSrcRow[i]);            // 20261031 ZJH 第 i 个角的行
        o.insert(QString::fromUtf8(arrKeyCol[i]), m_arrSrcCol[i]);            // 20261031 ZJH 第 i 个角的列
    }
}

// 20261031 ZJH 从 JSON 读回参数：直接按键取值，缺键用缺省，不走校验
void ImageTransformParams::fromJson(const QJsonObject& o) {
    // 20261031 ZJH 输入图键，缺省接图像源
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMode = o.value(QStringLiteral("mode")).toString(QStringLiteral("rotate"));  // 20261031 ZJH 变换，缺省旋转
    // 20261031 ZJH 插值，缺省双线性
    m_strInterpolation = o.value(QStringLiteral("interpolation")).toString(QStringLiteral("bilinear"));
    m_dAngleDeg = o.value(QStringLiteral("angleDeg")).toDouble(90.0);                // 20261031 ZJH 旋转角度，缺省 90°
    m_bKeepSize = o.value(QStringLiteral("keepSize")).toBool(true);                  // 20261031 ZJH 保持原图幅，缺省开
    // 20261031 ZJH 镜像方向，缺省左右翻转
    m_strMirrorMode = o.value(QStringLiteral("mirrorMode")).toString(QStringLiteral("column"));
    m_nOutWidth = o.value(QStringLiteral("outWidth")).toInt(512);         // 20261031 ZJH 输出图宽，缺省 512
    m_nOutHeight = o.value(QStringLiteral("outHeight")).toInt(512);       // 20261031 ZJH 输出图高，缺省 512
    m_strImageFromB = o.value(QStringLiteral("imageFromB")).toString();   // 20261021 ZJH Q16c-P4（老配方没有：空）
    // 20261031 ZJH 拼接方向：vertical 为上下，缺键为左右
    m_bTileVertical = o.value(QStringLiteral("tileDir")).toString() == QStringLiteral("vertical");
    const char* arrKeyRow[4] = {"srcRow1", "srcRow2", "srcRow3", "srcRow4"};  // 20261031 ZJH 四个角行坐标的键名
    const char* arrKeyCol[4] = {"srcCol1", "srcCol2", "srcCol3", "srcCol4"};  // 20261031 ZJH 四个角列坐标的键名
    const double arrDefRow[4] = {0.0, 0.0, 511.0, 511.0};                     // 20261031 ZJH 四个角行坐标的缺省
    const double arrDefCol[4] = {0.0, 511.0, 511.0, 0.0};                     // 20261031 ZJH 四个角列坐标的缺省
    for (int i = 0; i < 4; ++i) {  // 20261031 ZJH 四个角逐个读
        m_arrSrcRow[i] = o.value(QString::fromUtf8(arrKeyRow[i])).toDouble(arrDefRow[i]);  // 20261031 ZJH 第 i 个角的行，缺键用缺省
        m_arrSrcCol[i] = o.value(QString::fromUtf8(arrKeyCol[i])).toDouble(arrDefCol[i]);  // 20261031 ZJH 第 i 个角的列，缺键用缺省
    }
}

}   // namespace quartz::tools
