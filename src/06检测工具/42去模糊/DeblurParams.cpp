// 20260923 ZJH 单图去模糊：见 DeblurParams.h 头注
#include "DeblurParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>
#include <initializer_list>

namespace quartz::tools {
namespace {
abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                   double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef);
    s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip);
    return s;
}
// 20260923 ZJH 只在某一种方式下才显示的参数（与二值化的 whenMethod 同一套）：
// 摆一堆当前用不上的参数，比少几个参数更让人不知所措
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lst) {
    s.strDependKey = QStringLiteral("method");
    for (const char* sz : lst) s.lstShowWhen << QString::fromUtf8(sz);
    return s;
}
}   // namespace

const QVector<abi::ParamSpec>& DeblurParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        abi::ParamSpec method = spec("method", "方式", T::Field, "去模糊", P::Enum, QStringLiteral("emphasize"));
        method.lstEnumText  = {QStringLiteral("锐化（快，最稳）"),
                               QStringLiteral("去散焦（反卷积）"),
                               QStringLiteral("去运动模糊（反卷积）")};
        method.lstEnumValue = {QStringLiteral("emphasize"), QStringLiteral("defocus"), QStringLiteral("motion")};
        method.strTip = QStringLiteral(
            "锐化：不问模糊怎么来的，只把已有边缘的对比度拉高——最快最稳、不会出振铃，"
            "但它**没有恢复任何信息**，只是让眼睛更容易看见；"
            "去散焦/去运动：真正的反卷积，模糊半径给对了细节是真解回来的，给大了边缘旁会出一圈鬼影");
        v.push_back(method);

        // ---- 锐化档 ----
        abi::ParamSpec mask = spec("maskSize", "锐化窗口", T::Field, "去模糊", P::Int, 7);
        mask.varMin = 3; mask.varMax = 51; mask.bOddOnly = true;
        mask.strTip = QStringLiteral("看多大一片邻域算局部对比。细小特征用 5~7；大面积缓变用 15 以上");
        v.push_back(whenMethod(mask, {"emphasize"}));
        v.push_back(whenMethod(dbl("factor", "锐化强度", T::Field, "去模糊", 1.5, 0.1, 10.0,
                                   "拉多狠。超过 3 一般就开始把噪点也一起拉出来了"), {"emphasize"}));

        // ---- 反卷积两档共用 ----
        v.push_back(whenMethod(dbl("blurRadius", "模糊半径", T::Field, "去模糊", 3.0, 0.5, 50.0,
                                   "散焦圆斑的半径（像素），或运动拖影的长度。**这是本节点最关键的一个数**："
                                   "给小了去不干净，给大了边缘旁边会出一圈明显的鬼影（振铃）。"
                                   "从小往大调，看到鬼影就退回去一点"), {"defocus", "motion"}));
        abi::ParamSpec angle = spec("motionAngle", "运动方向", T::Field, "去模糊", P::Int, 0);
        angle.varMin = -180; angle.varMax = 180; angle.strSuffix = QStringLiteral("°");
        angle.strTip = QStringLiteral("拖影的方向。0 = 水平；与件的实际运动方向一致。给错方向反而会更糊");
        v.push_back(whenMethod(angle, {"motion"}));

        // 20260923 ZJH 这里原本有一个「核尺寸」参数（缺省 31），**已删除**：
        // 它建立在"PSF 是个小卷积核"的错误理解上。实测 wiener_filter_ni 要求
        // **PSF 与被处理的图同尺寸**（HALCON error #3117 当场打脸，官方例程也写得很明白：
        // 256×256 的图配 gen_psf_motion(&psf, 256, 256, …)）。
        // 尺寸既然由图决定，就不该是一个参数——摆出来只会让用户去调一个调了没用的数
        abi::ParamSpec nm = spec("noiseMask", "噪声估计窗口", T::Expert, "去模糊", P::Int, 15);
        nm.varMin = 3; nm.varMax = 101; nm.bOddOnly = true;
        nm.strTip = QStringLiteral("维纳滤波靠它估噪声强度。噪声大的图放大这个值，否则反卷积会把噪点放大成麻点");
        v.push_back(whenMethod(nm, {"defocus", "motion"}));

        abi::ParamSpec img = spec("imageFrom", "输入图键", T::Expert, "输入", P::Text,
                                  QStringLiteral("图像源.image"));
        img.strTip = QStringLiteral("从哪个节点取图，形如「节点名.image」");
        v.push_back(img);
        return v;
    }();
    return s_vecSpecs;
}

bool DeblurParams::fromSet(const abi::ParamSet& c, QString* pErr) {
    // 20260923 ZJH 枚举/文本键带缺省兜底：宿主正常会先 validate 填缺省，
    // 但直接构造 ParamSet 调 applyParams 的路径（用例/脚本）没有那一步，
    // 空串会一路传进 HALCON 变成看不懂的「Wrong value of control parameter」
    m_strMethod    = c.value(QStringLiteral("method"), QStringLiteral("emphasize")).toString();
    if (m_strMethod.isEmpty()) m_strMethod = QStringLiteral("emphasize");
    m_strImageFrom = c.value(QStringLiteral("imageFrom"), QStringLiteral("图像源.image")).toString();
    if (m_strImageFrom.isEmpty()) m_strImageFrom = QStringLiteral("图像源.image");
    m_nMaskSize    = c.value(QStringLiteral("maskSize"), 7).toInt();
    m_dFactor      = c.value(QStringLiteral("factor"), 1.5).toDouble();
    m_dBlurRadius  = c.value(QStringLiteral("blurRadius"), 3.0).toDouble();
    m_nMotionAngle = c.value(QStringLiteral("motionAngle"), 0).toInt();
    m_nNoiseMask   = c.value(QStringLiteral("noiseMask"), 15).toInt();
    if (m_nMaskSize  < 3) m_nMaskSize  = 7;
    if (m_nNoiseMask < 3) m_nNoiseMask = 15;

    // 20260923 ZJH 这里原本有一条「核尺寸装不下模糊半径就拒」的跨键校验，**已随 psfSize 一并删除**：
    // 那条校验建立在同一个错误模型上（PSF 是小卷积核）。PSF 尺寸现在由图决定，没有可校验的东西。
    //
    // **于是本算子没有任何会被拒绝的参数组合**——每个键的合法范围都由 varMin/varMax 管住，
    // 而三个键之间不存在互相矛盾的取法。pErr 因此永远用不上；签名是 ITool 的契约、不能改，
    // 显式标注掉比留一个编译警告好（闸门要求 error/warning 双零）
    Q_UNUSED(pErr);
    return true;
}

void DeblurParams::toJson(QJsonObject& o) const {
    // 20260923 ZJH specs() 里声明的每个键都要在这里写一遍；
    // 漏一个的表现是"界面改得动、存盘再开就退回缺省"（09-22 踩过）。
    // TestDeblur 有一条遍历 paramSpecs() 的往返用例钉住，不靠人记得
    o.insert(QStringLiteral("method"), m_strMethod);
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("maskSize"), m_nMaskSize);
    o.insert(QStringLiteral("factor"), m_dFactor);
    o.insert(QStringLiteral("blurRadius"), m_dBlurRadius);
    o.insert(QStringLiteral("motionAngle"), m_nMotionAngle);
    o.insert(QStringLiteral("noiseMask"), m_nNoiseMask);
}

void DeblurParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);
}

}   // namespace quartz::tools
