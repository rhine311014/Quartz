#pragma once
// 20260915 ZJH M3-T4：显示包里的节点简报 → 检查项表要的「失败节点 + 原因」表。原是 RunWindow.cpp 的文件级函数
// （M0-T2），历史面板回看也要同一份，搬到这里成为唯一出处。不放进 CheckItemRows：那是纯格式化层，不该认识
// vision::NodeBrief（内核的显示包类型），否则那一层会跟着内核头文件一起变动，也没法单独做单测。
// 只挑 strError 非空的节点：一轮里绝大多数节点是正常跑完的，把它们也摆进去会把表撑满而毫无信息量。pDisplay 允许为空
#include "CheckItemRows.h"
#include "DisplayPack.h"

#include <QVector>

namespace quartz::ui {

inline QVector<NodeError> nodeErrorsOf(const vision::DisplayPack* pDisplay) {
    QVector<NodeError> vecErrors;
    if (!pDisplay) return vecErrors;
    for (const vision::NodeBrief& nb : pDisplay->nodes) {
        if (nb.strError.isEmpty()) continue;   // 正常跑完的节点不占行
        vecErrors.push_back({nb.strNode, nb.strError});
    }
    return vecErrors;
}

}
