#pragma once
#include "ParamSpec.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QString>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH 属性表的一行：算子的静态规格 + 这个节点当前的值。界面照它渲染，不写死任何算子的对话框（设计 §6.1）
struct PropertyRow {
    QString          strKey, strLabel, strGroup, strTip, strSuffix;  // 20261031 ZJH 键名、显示名、分组、说明、单位后缀
    abi::ParamTier   tier = abi::ParamTier::Field;                   // 20261031 ZJH 参数档：现场 / 专家 / 判定等
    abi::ParamType   type = abi::ParamType::Double;                  // 20261031 ZJH 参数类型，决定用哪种编辑器
    QVariant         varValue, varMin, varMax, varDefault;           // 20261031 ZJH 当前值、下限、上限、缺省
    int              nDecimals = 2;  // 20261031 ZJH 小数位
    QStringList      lstEnumText;    // 20261031 ZJH 枚举项的显示文字
    QVariantList     lstEnumValue;   // 20261031 ZJH 枚举项的值，与显示文字一一对应
    QString          strDependKey;   // 20261031 ZJH 依赖键：它的值决定本行显不显示
    QVariantList     lstShowWhen;    // 20261031 ZJH 依赖键取这些值之一时才显示
    bool             bOddOnly = false;   // 20261031 ZJH 只接受奇数（如滤波核尺寸）
    QString          strRoiShape;   // 20260904 ZJH 仅 Roi 类型有效：rect1 / rect2 / circle
    QString          strFileFilter;  // 20260918 ZJH P2：仅 File 类型有效，文件框的过滤器
    bool             bMultiKey = false;  // 20260923 ZJH 本行装的是一串逗号分隔的值（见 abi::ParamSpec::bMultiKey）
    // 20260925 ZJH B2：本行是对别的节点的引用（nodeA、useNodes、判定规则字段、发送模板）——面板给一颗「选…」。
    // 值是 vision::NodeRefFormat 的整数；-1 = 不是引用（或已有别的编辑器，如输入图键的下拉）
    int              nRefFormat = -1;
    // 20261111 ZJH 下拉里列着但此刻不可选的取值（几何运算 edgeA / edgeB：所选卡尺是单边模式时「第二边 / 两边中点」）；strEnumOffWhy = 悬停说明（灰项为什么灰）。**尾部追加**
    QStringList      lstEnumOff;
    QString          strEnumOffWhy;
};
// 20261111 ZJH 灰项的悬停说明「所选卡尺是单边模式」（属性表与工作区两套下拉共用同一句，按界面语言译）
QString geoCalcEdgeOffWhy();

// 20260923 ZJH 把「当前这串逗号分隔的键」与「这条流程里的候选键」合成选择器要的两份数据：
//   · 返回值 = **已选的键，严格按串里的原顺序**。顺序有语义（景深融合的对焦次序、
//     光度立体与天顶角/方位角的逐项对应），所以这里一个字都不许重排、不许去掉"候选里没有的"——
//     指向已删节点的键也要留着让用户看见，否则一打开选择器就被悄悄抹掉了。
//   · *pLstRest = 候选里还没被选中的，按流程顺序。
// 做成不碰 QWidget 的纯函数，是为了能在只有 QCoreApplication 的测试进程里真跑（同 fallbackTip）
QStringList splitMultiKeys(const QString& strValue, const QStringList& lstCandidates, QStringList* pLstRest);

// 20260922 ZJH 参数提示的**兜底文案**（用户 09-22：「鼠标挪到对应的参数旁边停留要有提示」）。
// 放在这里而不是 PropertyPanel.cpp 的匿名命名空间里，是为了**能被单元用例直接调**：
// PropertyRow 是纯数据，这个函数也是纯函数，不碰任何 QWidget——测试进程只有 QCoreApplication，
// 建部件会当场中止，而这一条可以真跑起来断言。属性表在 strTip 为空时用它顶上
QString fallbackTip(const PropertyRow& row);

// 20260925 ZJH A8：**参数悬停提示的全文**。原先是「有 strTip 就只给 strTip、没有才兜底」——
// 于是恰恰是作者认真写了说明的那些参数，悬停时反而看不到范围、缺省和键名（兜底那批倒都有）。
// 现在：有说明 = 说明 + 换行 + 事实（键名 · 范围 · 缺省）；没说明 = 只有事实
QString paramTooltip(const PropertyRow& row);

// 20260904 ZJH 终审 I5：编辑器交上来的值与这一行当前值是不是同一个值（按 ParamType 归一化后比较）。
// 为什么需要它：QAbstractSpinBox::focusOutEvent 末尾**无条件** emit editingFinished()（Qt 源码里
// d->pendingEmit 只挡 interpret()，不挡这条 emit），QLineEdit 在输入可接受时同样无条件发。于是把焦点从一个
// 编辑器移到另一个——哪怕一个字符都没改——也会走一遍提交，而 Solution::setParam 不比较新旧值、一律置脏；
// 状态栏的 ● 于是从"有未保存的改动"退化成"打开过抽屉"，关窗自动存每次都重写方案文件。
// 归一化按「编辑器产出什么类型就比什么类型」：QSpinBox 给 int、QDoubleSpinBox 给 double、QLineEdit 给
// QString、QCheckBox 给 bool——直接拿 QVariant 比会因为存量值的底层类型不同（方案 JSON 里的整数可能是
// qint64/double）而永远判不等，等于没加这个守卫。
// 放在这里而不是某个控件 .cpp 的匿名 namespace 里：这是一条纯逻辑规则，唯一能被离屏用例钉住的
// 位置就是本文件（QWidget 一侧没有离屏可测的缝，裁定 4）
bool sameAsRowValue(const PropertyRow& row, const QVariant& value);

// 20260904 ZJH 属性表模型（不含任何 QWidget，方便离屏测）：一个节点的行集合、可见性规则、提交通路。
// 提交只走 Solution::setParam——校验修正回显、置脏、发 paramChanged 都在那里，装配器再转给工位（设计 §6.2）
class PropertyModel {
public:
    void setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode);  // 20261031 ZJH 换成某工位的某节点：按方案与规格重建全部行
    QVector<PropertyRow> rows() const { return m_vecRows; }  // 20261031 ZJH 全部行（含当前不显示的）
    QString station() const { return m_strStation; }         // 20261031 ZJH 当前节点所在工位
    QString node() const { return m_strNode; }               // 20261031 ZJH 当前节点名
    QVariant value(const QString& strKey) const;             // 20261031 ZJH 取某键的当前值，没有返回空
    // 20260904 ZJH 依赖键控制显示：没写依赖键就一直显示；依赖键不在本节点里也显示（宁可多显示，别把参数藏没了）
    bool isVisible(const PropertyRow& row) const;
    // 20260904 ZJH 提交：成功时把钳制后的值回写进本模型（界面据此刷新编辑器），失败时模型与方案都不动
    bool commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections);

private:
    void reload(const vision::Solution& solution, const vision::ToolRegistry& registry);  // 20261031 ZJH 按方案现值与算子规格重建行
    QString              m_strStation, m_strNode;  // 20261031 ZJH 当前的工位与节点
    bool                 m_bIdleDiskCamera = false;   // 20261111 ZJH 图像源读盘、而本工位相机不足两台：「相机」行不露（reload 时定；工位概念留在摆行这一层，不进工具规格）
    QVector<PropertyRow> m_vecRows;                // 20261031 ZJH 本节点的全部行
};

}
