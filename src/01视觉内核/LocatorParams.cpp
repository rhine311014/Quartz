// 20261105 ZJH P6 评审 3 定位节点参数的认主与暂存（见头文件）
#include "LocatorParams.h"

#include <QVariantMap>

namespace quartz::vision {

// 20261105 ZJH 见头文件
abi::ParamSet locatorDefaultParams(const QString& strType) {
    abi::ParamSet ps;   // 20261105 ZJH 交回（其余键由节点按规格缺省补）
    if (strType == QLatin1String("FindCorner")) ps.set(QStringLiteral("emitBase"), true);   // 20261027 ZJH 找顶点：发基准（A2 评审严重 1）
    return ps;
}

// 20261105 ZJH 见头文件
void swapLocatorParams(FlowNode* pNode, const QString& strFrom, const QString& strTo) {
    if (!pNode) return;   // 20261105 ZJH 没给节点
    const QString strStashKey = QLatin1String(kLocatorStashKey);   // 20261105 ZJH 暂存键
    const QString strOfKey = QLatin1String(kLocatorOfKey);         // 20261105 ZJH 认主键
    QVariantMap stash = pNode->params.value(strStashKey).toMap();  // 20261105 ZJH 已经存着的各类型参数
    if (strFrom != strTo) {                                        // 20261105 ZJH 真换了：此刻这份进暂存
        QVariantMap cur = pNode->params.toMap();                   // 20261105 ZJH 此刻这一种的参数
        cur.remove(strStashKey);
        cur.remove(strOfKey);
        stash.insert(strFrom, cur);
    }
    abi::ParamSet psNew = locatorDefaultParams(strTo);             // 20261105 ZJH 没暂存过：缺省
    if (strFrom == strTo) {                                        // 20261105 ZJH 没换：参数照留（只补认主；暂存下面照放回）
        psNew = abi::ParamSet();
        QVariantMap cur = pNode->params.toMap();                   // 20261105 ZJH 此刻的参数（参数集没有删键：拷一份去掉暂存再装回）
        cur.remove(strStashKey);
        for (auto it = cur.cbegin(); it != cur.cend(); ++it) psNew.set(it.key(), it.value());
    } else if (stash.contains(strTo)) {                            // 20261105 ZJH 这一种以前用过：原样还原
        psNew = abi::ParamSet();
        const QVariantMap back = stash.value(strTo).toMap();
        for (auto it = back.cbegin(); it != back.cend(); ++it) psNew.set(it.key(), it.value());
        stash.remove(strTo);                                       // 20261105 ZJH 还原了的不再留副本
    }
    if (!stash.isEmpty()) psNew.set(strStashKey, stash);           // 20261105 ZJH 别的类型的照存着
    psNew.set(strOfKey, strTo);                                    // 20261105 ZJH 认主
    pNode->params = psNew;
}

// 20261105 ZJH 见头文件
bool reconcileLocatorParams(FlowNode* pNode) {
    if (!pNode) return false;
    const QString strOwner = pNode->params.value(QLatin1String(kLocatorOfKey)).toString();   // 20261105 ZJH 这份参数属于哪种
    if (strOwner.isEmpty() || strOwner == pNode->strType) return false;                     // 20261105 ZJH 没认主 / 对得上：不动
    swapLocatorParams(pNode, strOwner, pNode->strType);                                     // 20261105 ZJH 换位
    return true;
}

}   // namespace quartz::vision
