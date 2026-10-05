#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：读 BV 的 XML 配置——一棵最小的元素树 + 带路径、按 BV 缺键规则取值的读取器。
//
// BV 的 XML 约定（07 §2.1）：元素即值、不用属性；无 <?xml?> 声明（模板目录的 Model.xml 例外）、无 BOM、CRLF；
// 中文按 UTF-8；double 写 %f（6 位小数）、BOOL 写 0/1、枚举写整数；空串写 <X/> 或 <X></X>。
// 解析用 Qt Core 自带的 QXmlStreamReader（不链 Qt6::Xml），一次读成树，之后按名查找。
//
// 查找规则（C-01、07 §2.2 裁定）：**在父元素的子元素里按名字查找、与顺序无关**。同名兄弟元素取第一个并告警
// （BV 取哪一个未定，Q-01）。
//
// 缺键规则（07 §2.4，三套缺省要分清）：
//   · Required    BV 必需键（源码里 goto LoadFailed / return FALSE）：缺了 BV 整份加载失败、随后静默用缺省重建（X-15）。
//                 Quartz 导入时报错点名、不导入（S-CFG-17 的同一原则）；
//   · Optional    可选键：缺了取缺省（与 BV 启动路径一致：结构缺省或 BV 显式给的缺省），报告里记一条「缺省补了什么」；
//   · Quiet       可选键、缺省不进报告（数量大又没有信息量的，如 SearchData 的辅助点、标定移动点）；
//   · FakeDefault 假缺省（07 §2.4、X-96）：BV 找不到元素时先赋一个缺省，紧接着又无条件读「当前元素」，实际值未定义。
//                 取 BV 先赋的那个缺省、报告里提示对照 BV 核对（QF-07 实测之前不能更准）。
// 值的解析比 BV 严：整数必须是整数、浮点必须是有限数（BV 的 _ttoi / _ttof 会把 "1.5" 读成 1、"abc" 读成 0），
// 越界按「BV 配置值越界」报错并点名（A 阶段裁定：BV 只在界面编辑时钳位、文件原值照用，Quartz 拒绝）。
// ============================================================================
#include "BvImportReport.h"   // BvImportReport：缺省 / 假缺省 / 告警记账
#include <QByteArray>         // 文件原始字节
#include <QJsonObject>        // 未读子元素的原样保留
#include <QJsonValue>         // 单个元素的原样 JSON
#include <QSet>               // 已读键、已告警键
#include <QString>            // 标签、文本、路径
#include <QVector>            // 子元素表

namespace quartz::align {

// 20261005 ZJH 元素树的一个节点（只有元素与文本，BV 配置不用属性）
struct BvXmlNode {
    QString strTag;                  // 20261005 ZJH 元素名（区分大小写，按原拼写匹配：Anlge、RegiterType…，S-CFG-03）
    QString strText;                 // 20261005 ZJH 叶子元素的文本原样（不裁空白）；有子元素的节点为空
    QVector<BvXmlNode> vecChildren;  // 20261005 ZJH 子元素（文件里的顺序；查找不依赖它）
    int nLine = 0;                   // 20261005 ZJH 起始行号（报错定位用）

    // 20261005 ZJH 第一个名为 strTag 的子元素；没有返回空指针
    const BvXmlNode* firstChild(const QString& strName) const;
    // 20261005 ZJH 名为 strTag 的子元素个数
    int childCount(const QString& strName) const;
};

// 20261005 ZJH 解析一段 XML 字节为元素树（根元素写进 *pRoot）。格式错误返回假并写原因（含行列号）
bool bvParseXml(const QByteArray& bytes, BvXmlNode* pRoot, QString* pErr);
// 20261005 ZJH 读一个 XML 文件。文件不存在：*pbExists=false、返回真（「没有文件」由调用方按 BV 规则处理）；
// 存在但读不了 / 不是合法 XML：返回假并点名路径
bool bvLoadXmlFile(const QString& strPath, BvXmlNode* pRoot, bool* pbExists, QString* pErr);
// 20261005 ZJH 元素原样转 JSON：叶子 → 文本字符串（数值保持 BV 写的 6 位小数原文）；有子元素 → 对象；
// 同名兄弟元素 → 数组（按文件顺序）。用于把 P2+ 字段原样保留进各层 extra（10 章 §1.3）
QJsonValue bvXmlToJson(const BvXmlNode& node);

// 20261005 ZJH 缺键时的处置（见文件头）
enum class BvKeyRule {
    Required,     // 20261005 ZJH BV 必需键：缺了报错、不导入
    Optional,     // 20261005 ZJH 可选键：缺了取缺省并记入报告
    Quiet,        // 20261005 ZJH 可选键：缺了取缺省、不记报告
    FakeDefault,  // 20261005 ZJH 假缺省：缺了取 BV 先赋的缺省，报告提示 BV 实际值未定义
};

// 20261005 ZJH 带路径的读取器：包住一个元素，按名取子元素、按 BV 缺键规则取值并点名报错；记下读过的子元素，rest() 返回其余的原样 JSON。
// 约定（所有 read* 一致）：键缺失按 eRule 处置（Required 写 *pErr 返回假，其余不动输出、返回真）；
// 值格式不对 / 越界 / 非有限 → 写 *pErr（可空）返回假，输出不动
class BvXmlIn {
public:
    // 20261005 ZJH pNode - 要读的元素（空指针按空元素处理）；strFile - BV 文件相对路径（报告出处）；
    // strPath - 元素路径（如 JobConfig/AlignParam）；pReport - 记缺省 / 假缺省 / 告警的报告（可空）
    BvXmlIn(const BvXmlNode* pNode, const QString& strFile, const QString& strPath, BvImportReport* pReport);

    const BvXmlNode* node() const { return m_pNode; }       // 20261005 ZJH 被读的元素
    const QString& file() const { return m_strFile; }       // 20261005 ZJH 文件相对路径
    const QString& path() const { return m_strPath; }       // 20261005 ZJH 元素路径
    BvImportReport* report() const { return m_pReport; }    // 20261005 ZJH 报告
    // 20261005 ZJH 子元素路径：path/key
    QString pathOf(const QString& strKey) const;
    // 20261005 ZJH 子元素出处：file#path/key（报告与报错统一用这个格式）
    QString where(const QString& strKey) const;
    // 20261005 ZJH 本元素出处：file#path
    QString whereSelf() const;
    // 20261005 ZJH 缺省提示：非空时，缺键记报告的说明里带上它（如「沿用上一槽的值（X-97）」），不改取值
    void setDefaultHint(const QString& strHint) { m_strDefaultHint = strHint; }

    // 20261005 ZJH 找子元素（按名、与顺序无关；同名多个取第一个并告警）。bConsume = 登记为已读（rest 里不再出现）
    const BvXmlNode* find(const QString& strKey, bool bConsume = true);
    // 20261005 ZJH 有没有这个子元素（不登记）
    bool exists(const QString& strKey) const;
    // 20261005 ZJH 必需的子元素存在才返回真（不登记：内容原样留在 rest 里）；缺了写报错（BV 必需键）
    bool requirePresent(const QString& strKey, QString* pErr) const;
    // 20261005 ZJH 子读取器（登记为已读）。子元素缺失时 *pbFound（可空）= 假，返回读空元素的读取器（读出来全是缺省）
    BvXmlIn sub(const QString& strKey, bool* pbFound = nullptr);
    // 20261005 ZJH 必需的子段：缺失写报错返回假；存在时 *pOut = 子读取器
    bool subRequired(const QString& strKey, BvXmlIn* pOut, QString* pErr);
    // 20261005 ZJH 不登记地看一个整数（判功能开关用，原值仍留在 rest 里原样保留）。strKeyPath 可带「/」走多级；
    // 缺失、不是叶子、不是整数一律返回 nDefault
    int peekInt(const QString& strKeyPath, int nDefault) const;

    // 20261005 ZJH 整数：必须是整数且落在 [nMin, nMax]
    bool readInt(const QString& strKey, BvKeyRule eRule, int nMin, int nMax, int* pnOut, QString* pErr);
    // 20261005 ZJH 浮点：必须是有限数且落在 [dMin, dMax]（不限范围传 ±1e300）
    bool readDouble(const QString& strKey, BvKeyRule eRule, double dMin, double dMax, double* pdOut, QString* pErr);
    // 20261005 ZJH 浮点、不限范围
    bool readDouble(const QString& strKey, BvKeyRule eRule, double* pdOut, QString* pErr);
    // 20261005 ZJH 布尔：BV 写 0/1，按 (BOOL)整数 读——非 0 即真（与 BV 同口径）
    bool readBool(const QString& strKey, BvKeyRule eRule, bool* pbOut, QString* pErr);
    // 20261005 ZJH 字符串：叶子文本原样
    bool readString(const QString& strKey, BvKeyRule eRule, QString* pstrOut, QString* pErr);

    // 20261005 ZJH 没读过的子元素原样 JSON（键 = 元素名；同名多个 → 数组）
    QJsonObject rest() const;
    // 20261005 ZJH 把子读取器剩下的原样内容并进 *pExtra[strKey]（剩下为空则不写）
    static void keepRest(QJsonObject* pExtra, const QString& strKey, const BvXmlIn& subIn);

private:
    // 20261005 ZJH 取一个值元素：缺失按 eRule 处置（*ppLeaf 置空）；存在但含子元素报错。strDefaultText = 缺省值的文字（记报告用）
    bool fetchLeaf(const QString& strKey, BvKeyRule eRule, const QString& strDefaultText, const BvXmlNode** ppLeaf, QString* pErr);

    const BvXmlNode* m_pNode;       // 20261005 ZJH 被读的元素（构造保证非空）
    QString m_strFile;              // 20261005 ZJH 文件相对路径
    QString m_strPath;              // 20261005 ZJH 元素路径
    BvImportReport* m_pReport;      // 20261005 ZJH 报告（可空）
    QString m_strDefaultHint;       // 20261005 ZJH 缺省提示
    QSet<QString> m_setUsed;        // 20261005 ZJH 已读子元素名
    QSet<QString> m_setDupWarned;   // 20261005 ZJH 已告警过的同名元素名（每个名字只告警一次）
};

// 20261005 ZJH BV 写数的文字：按 %f 口径（6 位小数）给缺省值写报告，与 BV 文件里看到的一致
QString bvNumberText(double dValue);

}  // namespace quartz::align
