#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

namespace quartz::abi {

enum class ParamTier { Field, Judge, Expert, Display };   // 现场 / 判定 / 专家 / 显示
// 20260903 ZJH Roi 类型的值是 JSON 对象，形状写在 ParamSpec::lstEnumText[0]（S1 设计 §2.4；abi 不加字段、不升版）：
//   "rect1"  → {"r1","c1","r2","c2"}（轴对齐矩形）
//   "rect2"  → {"row","col","phi","len1","len2"}（旋转矩形，phi 弧度）
//   "circle" → {"row","col","radius"}
// 属性表与 HalconView 按它选编辑器；算子的 Params 类按它解析
// 20260918 ZJH P2（用户 09-18 对照参考软件 XXVision）：File / Folder 追加在**末尾**——既有取值的数值一个不动
// （ParamSignature 按类型**名**签，两端一老一新也不会把每个算子都判成不一致；但枚举值本身仍进 QVariant 序列化，
// 插在中间会让老方案里存的类型整体错位）。
// 语义：值仍然是一个路径字符串（与 Text 一模一样，算子侧一行不用改），差别只在**界面怎么让人填**——
// File 弹选文件框、Folder 弹选目录框，`strFileFilter` 给文件框用。此前这些参数都是裸文本框，
// 用户要改就得手敲「assets/工位1/形状匹配.ref.png」这种路径，打错一个字的表现是运行期报"文件不存在"
enum class ParamType { Bool, Int, Double, Text, Enum, Button, Roi, File, Folder };

// 20260902 ZJH 算子静态声明参数（spec §2 原则 4）：界面按它渲染，没有手写的算子对话框；
// Roi 由界面层的在图编辑器处理，值以 JSON 存
struct ParamSpec {
    QString      strKey;
    QString      strLabel;
    ParamTier    tier = ParamTier::Field;
    QString      strGroup;
    ParamType    type = ParamType::Double;
    QVariant     varDefault, varMin, varMax;
    int          nDecimals = 2;
    QStringList  lstEnumText;
    QVariantList lstEnumValue;
    QString      strSuffix;
    QString      strTip;
    QString      strDependKey;
    QVariantList lstShowWhen;
    bool         bOddOnly = false;
    // 20260918 ZJH P2：File 类型的文件框过滤器，形如「图像文件 (*.png *.bmp);;所有文件 (*)」。
    // 空串 = 不过滤（所有文件）。只对 File 有意义，Folder 用不上（目录框没有类型过滤这回事）
    QString      strFileFilter;
};

}
