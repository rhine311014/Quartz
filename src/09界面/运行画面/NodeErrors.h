#pragma once
// 20260915 ZJH M3-T4：显示包里的节点简报 → 检查项表要的「失败节点 + 原因」表。原是 RunWindow.cpp 的文件级函数
// （M0-T2），历史面板回看也要同一份，搬到这里成为唯一出处。不放进 CheckItemRows：那是纯格式化层，不该认识
// vision::NodeBrief（内核的显示包类型），否则那一层会跟着内核头文件一起变动，也没法单独做单测。
// 只挑 strError 非空的节点：一轮里绝大多数节点是正常跑完的，把它们也摆进去会把表撑满而毫无信息量。pDisplay 允许为空
#include "CheckItemRows.h"
#include "DisplayPack.h"

#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 从显示包挑出带原因的节点，排成检查项表的「失败节点 + 原因」行
inline QVector<NodeError> nodeErrorsOf(const vision::DisplayPack* pDisplay) {
    QVector<NodeError> vecErrors;              // 20261031 ZJH 要交回的行
    if (!pDisplay) return vecErrors;           // 20261031 ZJH 没有显示包：空表
    for (const vision::NodeBrief& nb : pDisplay->nodes) {  // 20261031 ZJH 按显示包里的节点顺序逐个看
        if (nb.strError.isEmpty()) continue;   // 正常跑完的节点不占行
        // 20260925 ZJH A5b：**Skipped 不是故障**，口径同 buildDisplayPack（DisplayPack.cpp，`Ok || Skipped` 算通过）。
        // 引擎给跳过的节点也写了一句原因（「已停用（未运行）」/「本轮只跑「X」，未运行」），那是说明不是报错。
        // 原先只看 strError 非空 ⇒ 停用节点在检查项表里是**红底「失败」行**：用户方案停着 7 个节点，
        // 生产屏每一帧挂 7 行红，同时判定块是绿的——操作员会被练成无视红行，真故障混在里面没人看
        if (nb.status == abi::ToolStatus::Skipped) {
            // 20260927 ZJH ④ J1 / J3 例外：引擎给跳过的节点判了不合格（停用的判定写了 ok=false、本件一个判定都没参与），
            // 那正是本件 NG 的原因——不出行的话，工位块是红的、表里却找不到一个字说为什么
            if (!vision::skippedButNg(nb.status, nb.bOk, nb.skipReason)) continue;   // 20260928 ZJH ④-r：与画布同一判据
            vecErrors.push_back({nb.strNode, nb.strError, true, nb.status, nb.bOk});   // 20260929 ZJH 一个根因一行红：带状态与结论
            continue;
        }
        // 20260927 ZJH ④ 落空：条件跑成了（状态 Ok）却挂着原因，只能是引擎补的「同源条件都没放行，这一件一项都没检」——判定列写「未判」
        // 20260929 ZJH 一个根因一行红：带上节点状态与结论——检查项表据此分「跑成了（原因是解释）/ 真失败」与「NG / 说明」
        vecErrors.push_back({nb.strNode, nb.strError, nb.nGate != 0 && nb.status == abi::ToolStatus::Ok, nb.status, nb.bOk});
    }
    return vecErrors;  // 20261031 ZJH 交回挑出的行
}

}
