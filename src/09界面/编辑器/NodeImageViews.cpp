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

// 20261110 ZJH 多图像源：选中节点所属那一路的图像源名（规则见头文件）。底图键、没试跑时的钉住图、取样图都按它认，只此一处
QString baseSourceNode(const vision::Flow& flow, const QString& strNode) {
    QStringList lstQueue{strNode};   // 20261110 ZJH 广度优先的待查队列，从选中节点自己起
    QSet<QString> setSeen{strNode};  // 20261110 ZJH 查过的节点名（防环，也防菱形上游重复入队）
    // 20261110 ZJH 逐个出队：是图像源就定论，否则把它的直接上游入队
    for (int i = 0; i < lstQueue.size(); ++i) {
        const vision::FlowNode* pNode = flow.node(lstQueue.at(i));   // 20261110 ZJH 队里这个名字对应的节点（名字不在流程里为空）
        if (!pNode) continue;   // 20261110 ZJH 找不到节点：不展开
        if (pNode->strType == QLatin1String("ImageSource")) return pNode->strName;   // 20261110 ZJH 最近的图像源：就是它
        // 20261110 ZJH 直接上游入队（没见过的才收）
        for (const QString& strPre : flow.predecessors(pNode->strName)) {
            if (setSeen.contains(strPre)) continue;   // 20261110 ZJH 已经查过或排着：跳过
            setSeen.insert(strPre);                   // 20261110 ZJH 记下
            lstQueue << strPre;                       // 20261110 ZJH 入队
        }
    }
    // 20261110 ZJH 上游没有图像源：退回第一个图像源（没有图像源 = 空串）
    for (const vision::FlowNode& n : flow.nodes) {
        if (n.strType == QLatin1String("ImageSource")) return n.strName;   // 20261110 ZJH 流程里第一个图像源
    }
    return QString();   // 20261110 ZJH 没有图像源
}

// 20261110 ZJH 多图像源：选中节点自己的底图键（规则见头文件）
QString baseImageKey(const vision::Flow& flow, const QString& strNode) {
    const QString strSrc = baseSourceNode(flow, strNode);   // 20261110 ZJH 这个节点所属那一路的图像源名
    return strSrc.isEmpty() ? QString() : abi::ResultTable::keyOf(strSrc, QStringLiteral("image"));   // 20261110 ZJH 拼图键（没有图像源 = 空串）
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
