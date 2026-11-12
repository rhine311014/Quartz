#pragma once
#include "AbiExport.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {



// 20260902 ZJH 校验后的参数值集（spec §5.2 / §5.6）：算子的 applyParams 只收它；未知键原样保留（前向兼容）
class ParamSet {
public:
    QUARTZ_ABI_API void     set(const QString& strKey, const QVariant& value);  // 20261031 ZJH 写入一个键值，已有就覆盖
    QUARTZ_ABI_API QVariant value(const QString& strKey, const QVariant& varDefault = QVariant()) const;  // 20261031 ZJH 读一个键，没有就返回给定的缺省值
    QUARTZ_ABI_API bool     contains(const QString& strKey) const;              // 20261031 ZJH 有没有这个键
    QUARTZ_ABI_API QStringList keys() const;  // 20261031 ZJH 全部键名
    // 20260922 ZJH 整份取出来（paramsToRollback 要逐键比对；比反复 value() 少一路查找）
    QUARTZ_ABI_API QVariantMap toMap() const;
    QUARTZ_ABI_API QJsonObject toJson() const;  // 20261031 ZJH 转成 JSON 对象，存方案用
    QUARTZ_ABI_API static ParamSet fromJson(const QJsonObject& o);  // 20261031 ZJH 从方案 JSON 读回一份参数（不做校验）
    // 20260902 ZJH 热更新语义（spec §5.6）：能自动修正的修正并回显（钳到边界、偶数加一、缺省填入），
    // 不能的拒绝并给原因（枚举值不在表内）。pCorrections 每条形如 "key: 旧 -> 新"
    QUARTZ_ABI_API static bool validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections = nullptr);
private:
    QVariantMap m_map;  // 20261031 ZJH 键 → 值，未知键也原样留着
};


// 20260922 ZJH **把一份参数回滚到快照时，要写哪些键**（用户 09-22：
// 「参数调整要实时生效，但是不进最终保存，只有点击确定才保存」）。
//
// 做法是**开窗快照 + 取消回滚**，不是草稿覆盖层。理由：参数照旧立即生效（热更新进工位、
// 预览实时重算）正是用户要的「实时生效」；而"不落盘"靠取消时把值逐键写回快照来保证。
// 覆盖层的做法要让属性面板的**显示路径**也分叉，很容易出现"面板显示的"与"实际在跑的"
// 不是同一份值——那种不一致比这个功能本身更危险。
//
// 返回的是 **需要写回的键 → 快照里的值**。三种情况都要管：
//   · 值被改过         → 写回旧值
//   · 快照里有、现在没有（键被删）→ 写回旧值
//   · 快照里没有、现在有（键是新加的）→ **不管**。没有"删掉一个参数键"这种操作，
//     而且凭空写一个空值进去比留着它更糟
//
// 抽成纯函数是为了能被单元用例钉住：回滚写错会**静默改坏用户的配方**，
// 是那种"点了取消反而弄丢了原来的值"的最难查的故障。
// 20261111 ZJH S5 评审 S1：节点设置窗口撤除后暂无调用者（它的「取消按快照回滚」没了），QUARTZ_ABI_API 导出面保留、TestParamSet 照旧钉着。
QUARTZ_ABI_API QVariantMap paramsToRollback(const ParamSet& snapshot, const ParamSet& current);

}
