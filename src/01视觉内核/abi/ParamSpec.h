#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

namespace quartz::abi {

// 20260921 ZJH Hidden **追加在末尾**（与 09-18 给 ParamType 追加 File/Folder 逐字同一条理由：
// 既有取值的数值一个不动；插在中间会让老方案里存的档位整体错位）。
// 它的用途是用户 09-21 那句「参数是折叠的导致做起来很麻烦」的解药：
// 一批参数是**路径与管道**（参考图、模型文件、掩模、负区域、输入图键、训练计数），由按钮和连线写，
// 它们的提示里本来就写着「一般不用手填」；另一批是**算法旋钮**，正确值只有一个、填错就是事故
// （金字塔层数手填 2 让查找从 13.7 ms 变 11652 ms，分数一模一样）。
// 这些移进 Hidden：**键仍在、值仍在、算子照读**，只是属性表不渲染 —— 要改仍可改方案文件，
// 控制权没丢，只是从"随手可填"变成"要刻意去改"。参考软件里有同款先例：BetterVision 把作废的输入框
// 在 .rc 里标 NOT WS_VISIBLE | WS_DISABLED、原地不删。
// **要紧**：tier 不进 ParamSignature（那里只签 类型名|下界|上界），所以整批挪档
// 不动主从握手的键集合、不停线；也不在 buildInputsJson 里，不触发任何重训。
enum class ParamTier { Field, Judge, Expert, Display, Hidden };   // 现场 / 判定 / 专家 / 显示 / 不上属性表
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
    QString      strKey;  // 20261031 ZJH 参数键，方案 JSON 与算子都按它读写
    QString      strLabel;  // 20261031 ZJH 属性表上显示的参数名
    ParamTier    tier = ParamTier::Field;  // 20261031 ZJH 显示档位，缺省「现场」
    QString      strGroup;                 // 20261031 ZJH 属性表里的分组名
    ParamType    type = ParamType::Double;  // 20261031 ZJH 值类型，决定界面用哪种编辑器
    QVariant     varDefault, varMin, varMax;  // 20261031 ZJH 缺省值、下界、上界（无效表示不限）
    int          nDecimals = 2;               // 20261031 ZJH 浮点显示几位小数
    QStringList  lstEnumText;                 // 20261031 ZJH 枚举的显示文字（区域类型时第一项写形状）
    QVariantList lstEnumValue;                // 20261031 ZJH 枚举的取值，与显示文字一一对应
    QString      strSuffix;                   // 20261031 ZJH 数值后面显示的单位后缀
    QString      strTip;                      // 20261031 ZJH 悬停提示
    QString      strDependKey;                // 20261031 ZJH 显示条件依赖的另一个参数键
    QVariantList lstShowWhen;                 // 20261031 ZJH 依赖键取这些值之一时才显示本参数
    bool         bOddOnly = false;            // 20261031 ZJH 真 = 整数只能取奇数（如滤波核尺寸）
    // 20260918 ZJH P2：File 类型的文件框过滤器，形如「图像文件 (*.png *.bmp);;所有文件 (*)」。
    // 空串 = 不过滤（所有文件）。只对 File 有意义，Folder 用不上（目录框没有类型过滤这回事）
    QString      strFileFilter;
    // 20260923 ZJH **本键装的是一串值（逗号分隔），不是一个值**。目前只有「输入图键」用得上：
    // 景深融合要按对焦顺序给多层图、光度立体要按光源顺序给多张图，而其余算子都只吃一张。
    //
    // 为什么非要算子显式声明、不靠界面去猜：界面此前把 imageFrom 一律渲染成**单选下拉**，
    // 于是这两个算子在界面上**根本配不出合法状态**——连一次线就把三键缺省抹成单键，
    // 而单键过不了算子自己的 ≥2 校验，整个工位起不来（用户 09-23 实撞，退出码 4）。
    // 也可以改成"缺省值里有逗号就算多键"，但那是嗅探：哪天谁把缺省改成单键，界面就会悄悄退化。
    //
    // 它是**算子的静态属性**（与 PropertyModel 里那条"候选必须现算、不能进规格"的规矩不冲突：
    // 候选取决于这条流程，而"要几个键"取决于算法本身），所以放进规格是对的。
    // **不进参数签名**（ParamSignature 只签 类型|下界|上界），主从不会因此判不一致。
    // 追加在结构体末尾：ParamSpec 跨算子 DLL 边界传递，改布局要主程序与全部插件一起重建
    bool         bMultiKey = false;
};

}
