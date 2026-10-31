// 20260923 ZJH 单图去模糊：见 DeblurParams.h 头注
#include "DeblurParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>
#include <initializer_list>

namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
// 20260923 ZJH 只在某一种方式下才显示的参数（与二值化的 whenMethod 同一套）：
// 摆一堆当前用不上的参数，比少几个参数更让人不知所措
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lst) {
    s.strDependKey = QStringLiteral("method");  // 20261031 ZJH 显示与否看方式
    for (const char* sz : lst) s.lstShowWhen << QString::fromUtf8(sz);  // 20261031 ZJH 列出的方式下才显示
    return s;  // 20261031 ZJH 交回补好显示条件的规格
}
}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& DeblurParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表

        // 20261031 ZJH 方式：锐化 / 去散焦 / 去运动模糊，缺省锐化
        abi::ParamSpec method = spec("method", "方式", T::Field, "去模糊", P::Enum, QStringLiteral("emphasize"));
        // 20261031 ZJH 下拉框显示名，与下面的取值一一对应
        method.lstEnumText  = {QStringLiteral("锐化（快，最稳）"),
                               QStringLiteral("去散焦（反卷积）"),
                               QStringLiteral("去运动模糊（反卷积）")};
        // 20261031 ZJH 三种取值：emphasize / defocus / motion
        method.lstEnumValue = {QStringLiteral("emphasize"), QStringLiteral("defocus"), QStringLiteral("motion")};
        // 20261031 ZJH 悬停提示：锐化不恢复信息，反卷积半径给大会出鬼影
        method.strTip = QStringLiteral(
            "锐化：不问模糊怎么来的，只把已有边缘的对比度拉高——最快最稳、不会出振铃，"
            "但它**没有恢复任何信息**，只是让眼睛更容易看见；"
            "去散焦/去运动：真正的反卷积，模糊半径给对了细节是真解回来的，给大了边缘旁会出一圈鬼影");
        v.push_back(method);  // 20261031 ZJH 方式登记进规格表

        // ---- 锐化档 ----
        abi::ParamSpec mask = spec("maskSize", "锐化窗口", T::Field, "去模糊", P::Int, 7);
        mask.varMin = 3; mask.varMax = 51; mask.bOddOnly = true;  // 20261031 ZJH 3..51，只收奇数
        // 20261031 ZJH 提示：细小特征用小窗口，缓变用大窗口
        mask.strTip = QStringLiteral("看多大一片邻域算局部对比。细小特征用 5~7；大面积缓变用 15 以上");
        v.push_back(whenMethod(mask, {"emphasize"}));             // 20261031 ZJH 只在锐化下显示，登记进规格表
        // 20261031 ZJH 锐化强度：0.1..10，缺省 1.5，只在锐化下显示
        v.push_back(whenMethod(dbl("factor", "锐化强度", T::Field, "去模糊", 1.5, 0.1, 10.0,
                                   "拉多狠。超过 3 一般就开始把噪点也一起拉出来了"), {"emphasize"}));

        // ---- 反卷积两档共用 ----
        v.push_back(whenMethod(dbl("blurRadius", "模糊半径", T::Field, "去模糊", 3.0, 0.5, 50.0,
                                   "散焦圆斑的半径（像素），或运动拖影的长度。**这是本节点最关键的一个数**："
                                   "给小了去不干净，给大了边缘旁边会出一圈明显的鬼影（振铃）。"
                                   "从小往大调，看到鬼影就退回去一点"), {"defocus", "motion"}));
        // 20261031 ZJH 运动方向（整数，度），缺省 0
        abi::ParamSpec angle = spec("motionAngle", "运动方向", T::Field, "去模糊", P::Int, 0);
        angle.varMin = -180; angle.varMax = 180; angle.strSuffix = QStringLiteral("°");  // 20261031 ZJH ±180°，单位度
        // 20261031 ZJH 提示：0 为水平，方向给错反而更糊
        angle.strTip = QStringLiteral("拖影的方向。0 = 水平；与件的实际运动方向一致。给错方向反而会更糊");
        v.push_back(whenMethod(angle, {"motion"}));  // 20261031 ZJH 只在去运动模糊下显示，登记进规格表

        // 20260923 ZJH 这里原本有一个「核尺寸」参数（缺省 31），**已删除**：
        // 它建立在"PSF 是个小卷积核"的错误理解上。实测 wiener_filter_ni 要求
        // **PSF 与被处理的图同尺寸**（HALCON error #3117 当场打脸，官方例程也写得很明白：
        // 256×256 的图配 gen_psf_motion(&psf, 256, 256, …)）。
        // 尺寸既然由图决定，就不该是一个参数——摆出来只会让用户去调一个调了没用的数
        abi::ParamSpec nm = spec("noiseMask", "噪声估计窗口", T::Expert, "去模糊", P::Int, 15);
        nm.varMin = 3; nm.varMax = 101; nm.bOddOnly = true;  // 20261031 ZJH 3..101，只收奇数
        // 20261031 ZJH 提示：噪声大就放大，否则反卷积会放大噪点
        nm.strTip = QStringLiteral("维纳滤波靠它估噪声强度。噪声大的图放大这个值，否则反卷积会把噪点放大成麻点");
        v.push_back(whenMethod(nm, {"defocus", "motion"}));  // 20261031 ZJH 只在两种反卷积下显示，登记进规格表

        // 20261031 ZJH 输入图键（专家档），缺省接图像源
        abi::ParamSpec img = spec("imageFrom", "输入图键", T::Expert, "输入", P::Text,
                                  QStringLiteral("图像源.image"));
        img.strTip = QStringLiteral("从哪个节点取图，形如「节点名.image」");  // 20261031 ZJH 提示：形如「节点名.image」
        v.push_back(img);  // 20261031 ZJH 输入图键登记进规格表
        return v;          // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;     // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把参数值集写进成员：缺键或空串回落缺省，窗口太小也回落缺省，没有会被拒绝的组合
bool DeblurParams::fromSet(const abi::ParamSet& c, QString* pErr) {
    // 20260923 ZJH 枚举/文本键带缺省兜底：宿主正常会先 validate 填缺省，
    // 但直接构造 ParamSet 调 applyParams 的路径（用例/脚本）没有那一步，
    // 空串会一路传进 HALCON 变成看不懂的「Wrong value of control parameter」
    m_strMethod    = c.value(QStringLiteral("method"), QStringLiteral("emphasize")).toString();
    if (m_strMethod.isEmpty()) m_strMethod = QStringLiteral("emphasize");  // 20261031 ZJH 空串也回落到锐化
    // 20261031 ZJH 输入图键，缺键用图像源
    m_strImageFrom = c.value(QStringLiteral("imageFrom"), QStringLiteral("图像源.image")).toString();
    if (m_strImageFrom.isEmpty()) m_strImageFrom = QStringLiteral("图像源.image");  // 20261031 ZJH 空串也回落到图像源
    m_nMaskSize    = c.value(QStringLiteral("maskSize"), 7).toInt();             // 20261031 ZJH 锐化窗口，缺键用 7
    m_dFactor      = c.value(QStringLiteral("factor"), 1.5).toDouble();          // 20261031 ZJH 锐化强度，缺键用 1.5
    m_dBlurRadius  = c.value(QStringLiteral("blurRadius"), 3.0).toDouble();      // 20261031 ZJH 模糊半径，缺键用 3
    m_nMotionAngle = c.value(QStringLiteral("motionAngle"), 0).toInt();          // 20261031 ZJH 运动方向，缺键用 0
    m_nNoiseMask   = c.value(QStringLiteral("noiseMask"), 15).toInt();           // 20261031 ZJH 噪声估计窗口，缺键用 15
    if (m_nMaskSize  < 3) m_nMaskSize  = 7;  // 20261031 ZJH 窗口小于 3 回落到 7
    if (m_nNoiseMask < 3) m_nNoiseMask = 15;  // 20261031 ZJH 窗口小于 3 回落到 15

    // 20260923 ZJH 这里原本有一条「核尺寸装不下模糊半径就拒」的跨键校验，**已随 psfSize 一并删除**：
    // 那条校验建立在同一个错误模型上（PSF 是小卷积核）。PSF 尺寸现在由图决定，没有可校验的东西。
    //
    // **于是本算子没有任何会被拒绝的参数组合**——每个键的合法范围都由 varMin/varMax 管住，
    // 而三个键之间不存在互相矛盾的取法。pErr 因此永远用不上；签名是 ITool 的契约、不能改，
    // 显式标注掉比留一个编译警告好（闸门要求 error/warning 双零）
    Q_UNUSED(pErr);
    return true;  // 20261031 ZJH 永远通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void DeblurParams::toJson(QJsonObject& o) const {
    // 20260923 ZJH specs() 里声明的每个键都要在这里写一遍；
    // 漏一个的表现是"界面改得动、存盘再开就退回缺省"（09-22 踩过）。
    // TestDeblur 有一条遍历 paramSpecs() 的往返用例钉住，不靠人记得
    o.insert(QStringLiteral("method"), m_strMethod);
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("maskSize"), m_nMaskSize);      // 20261031 ZJH 锐化窗口
    o.insert(QStringLiteral("factor"), m_dFactor);          // 20261031 ZJH 锐化强度
    o.insert(QStringLiteral("blurRadius"), m_dBlurRadius);  // 20261031 ZJH 模糊半径
    o.insert(QStringLiteral("motionAngle"), m_nMotionAngle);  // 20261031 ZJH 运动方向
    o.insert(QStringLiteral("noiseMask"), m_nNoiseMask);      // 20261031 ZJH 噪声估计窗口
}

// 20261031 ZJH 从 JSON 读回参数：转成值集走同一套解析
void DeblurParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 失败原因（这里永远用不上）
    fromSet(abi::ParamSet::fromJson(o), &strErr);  // 20261031 ZJH 转成值集后解析
}

}   // namespace quartz::tools
