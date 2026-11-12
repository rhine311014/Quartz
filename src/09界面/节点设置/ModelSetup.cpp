// 20260919 ZJH 「建模」页的纯逻辑层：见 ModelSetup.h 头注。
// 20261111 ZJH S5：原来这里还有 modelSteps 等建模主线（窗口建模页用），已随节点设置窗口删除，本文件只剩键名与规格查询。
#include "ModelSetup.h"

namespace quartz::ui {

QString keyRefImage()   { return QStringLiteral("refImage"); }          // 20261031 ZJH 参考图路径的键名
QString keyModelRoi()   { return QStringLiteral("modelRoi"); }          // 20261031 ZJH 模型区的键名

// 20261031 ZJH 规格表里有没有这个键
bool hasSpec(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return true;    // 20261031 ZJH 找到就是有
    }
    return false;  // 20261031 ZJH 整张表都没有
}

// 20261031 ZJH 取某个键的规格缺省值
QVariant specDefault(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return s.varDefault;  // 20261031 ZJH 找到就返回它的缺省值
    }
    return QVariant();  // 20261031 ZJH 键不在规格里，返回空值
}

// 20261031 ZJH 需不需要建模：规格里有参考图这个键就要
bool needsModeling(const QVector<abi::ParamSpec>& vecSpecs) {
    return hasSpec(vecSpecs, keyRefImage());  // 20261031 ZJH 按参考图键在不在规格里判
}

}   // namespace quartz::ui
