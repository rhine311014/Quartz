#include "NodeImageViews.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool / trToolField（插件给的显示串按界面语言译）

#include "ResultTable.h"   // 20260925 ZJH keyOf：「节点.字段」的拼法全项目只有这一处说了算

#include <QLatin1Char>
#include <QLatin1String>

namespace quartz::ui {

// 20261031 ZJH 流程的底图键：第一个图像源出的那张图
QString baseImageKey(const vision::Flow& flow) {
    // 20260925 ZJH 按流程里的顺序找第一个图像源——与执行器源图回填「只认第一个」同一口径
    for (const vision::FlowNode& n : flow.nodes) {
        if (n.strType == QLatin1String("ImageSource")) return abi::ResultTable::keyOf(n.strName, QStringLiteral("image"));  // 20261031 ZJH 第一个图像源：拼出它的图键
    }
    return QString();   // 没有图像源：不知道底图对应哪个键，调用方据此不做「等于底图」的剔除
}

// 20261031 ZJH 一个节点在预览条上能切的图：输入图一张、输出图若干
NodeImageViews nodeImageViews(const vision::FlowNode& node, const QVector<abi::FieldDesc>& vecFields,
                              const QSet<QString>& setImageKeys, const QString& strBaseKey) {
    NodeImageViews views;  // 20261031 ZJH 待返回的结果，两项初始都空
    // 20260925 ZJH 输入：imageFrom 的第一个键（一串键时逗号分隔，与 EdofParams / PhotometricParams 的 splitList 同一拆法）。
    // 三种情况不单列：没有这个参数（判定、PLC 这类不吃图的节点）、读的就是底图、这一轮结果里没有那张
    const QString strFrom = node.params.value(QStringLiteral("imageFrom")).toString().section(QLatin1Char(','), 0, 0).trimmed();
    if (!strFrom.isEmpty() && strFrom != strBaseKey && setImageKeys.contains(strFrom)) views.strInputKey = strFrom;  // 20261031 ZJH 不空、不是底图、这一轮确有这张：列为输入图
    // 20260925 ZJH 输出：按算子声明的字段顺序（作者把主输出排在前面：预处理的 image、光度立体的 albedo），
    // 只列这一轮真写出来的。图像源自己的 image 就是底图，被 strBaseKey 剔掉
    for (const abi::FieldDesc& fd : vecFields) {
        const QString strKey = abi::ResultTable::keyOf(node.strName, fd.strName);  // 20261031 ZJH 这个输出字段的图键
        if (strKey == strBaseKey || !setImageKeys.contains(strKey)) continue;      // 20261031 ZJH 是底图或这一轮没写出来：不列
        views.vecOutputs.push_back({strKey, fd.strDisplay.isEmpty() ? fd.strName : trToolField(fd.strDisplay)});   // 20260930 ZJH P6g：显示名按界面语言（键不动）
    }
    return views;   // 两项都空 = 这个节点没有可切的图，预览条整组收起
}

}
