// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV XML 元素树与带缺键规则的读取器（规则见 BvXmlTree.h）
#include "BvXmlTree.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错与报告在产生处翻译
#include <QFile>              // 读文件
#include <QFileInfo>          // 判断文件是否存在
#include <QHash>              // 同名元素计数
#include <QJsonArray>         // 同名兄弟元素 → 数组
#include <QStringList>        // 多级键路径拆分
#include <QXmlStreamReader>   // Qt Core 自带的流式 XML 解析
#include <climits>            // INT_MIN / INT_MAX：布尔按任意整数读
#include <cmath>              // std::isfinite：拒绝非有限数

namespace quartz::align {

namespace {

constexpr qint64 kMaxXmlBytes = 64LL * 1024 * 1024;   // 20261005 ZJH 单个配置文件上限 64 MB（BV 最大的 Job.xml 不到 100 KB，超了必不是 BV 配置）
constexpr int kMaxXmlDepth = 64;                       // 20261005 ZJH 元素嵌套上限（BV 最深 6 层；防御恶意文件把递归栈打穿）

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

// 20261005 ZJH 空元素（子读取器读缺失的子段时指向它，读出来全是缺省）
const BvXmlNode& emptyNode() {
    static const BvXmlNode s_empty;   // 20261005 ZJH 函数内静态：首次使用时构造，线程安全
    return s_empty;                   // 20261005 ZJH 返回同一个空元素
}

// 20261005 ZJH 递归读一个元素（当前记号已是它的 StartElement）。nDepth：当前深度（防御超深嵌套）
bool readElement(QXmlStreamReader& xr, BvXmlNode* pNode, int nDepth, QString* pErr) {
    pNode->strTag = xr.name().toString();                    // 20261005 ZJH 元素名
    pNode->nLine = static_cast<int>(xr.lineNumber());        // 20261005 ZJH 起始行号
    QString strText;                                         // 20261005 ZJH 累积的文本（叶子才用）
    while (!xr.atEnd()) {                                    // 20261005 ZJH 逐个记号读到本元素结束
        const QXmlStreamReader::TokenType eToken = xr.readNext();   // 20261005 ZJH 下一个记号
        if (eToken == QXmlStreamReader::StartElement) {      // 20261005 ZJH 子元素开始
            if (nDepth + 1 >= kMaxXmlDepth) {                // 20261005 ZJH 嵌套过深：不是 BV 配置
                // 20261031 ZJH 报出嵌套层数上限与出错行号
                return fail(pErr, QCoreApplication::translate("BvImport", "XML 嵌套超过 %1 层（第 %2 行）")
                                      .arg(kMaxXmlDepth).arg(xr.lineNumber()));
            }
            BvXmlNode child;                                 // 20261005 ZJH 子元素
            if (!readElement(xr, &child, nDepth + 1, pErr)) {   // 20261005 ZJH 递归读子元素
                return false;                                // 20261005 ZJH 子元素出错，原因已写
            }
            pNode->vecChildren.push_back(std::move(child));  // 20261005 ZJH 收下子元素
        } else if (eToken == QXmlStreamReader::Characters) {   // 20261005 ZJH 文本（含 CDATA 与实体展开后的字符）
            strText += xr.text();                            // 20261005 ZJH 累积（叶子元素的值）
        } else if (eToken == QXmlStreamReader::EndElement) {   // 20261005 ZJH 本元素结束
            if (pNode->vecChildren.isEmpty()) {              // 20261005 ZJH 叶子：文本就是值
                pNode->strText = strText;                    // 20261005 ZJH 原样保存（不裁空白）
            }
            return true;                                     // 20261005 ZJH 读完一个元素
        }
        // 20261005 ZJH 注释、处理指令、DTD 等其余记号与 BV 配置无关，跳过
    }
    // 20261005 ZJH 走到这里说明文件提前结束或出错：错误信息由调用方从 xr 取
    return !xr.hasError();
}

// 20261005 ZJH 一组同名兄弟元素 → JSON（单个直接给值，多个给数组）
QJsonValue siblingsToJson(const QVector<const BvXmlNode*>& vecNodes) {
    if (vecNodes.size() == 1) {                    // 20261005 ZJH 只有一个：直接给值
        return bvXmlToJson(*vecNodes.first());     // 20261005 ZJH 返回该元素的 JSON
    }
    QJsonArray arr;                                // 20261005 ZJH 多个：按文件顺序成数组
    for (const BvXmlNode* p : vecNodes) {          // 20261005 ZJH 逐个
        arr.append(bvXmlToJson(*p));               // 20261005 ZJH 追加
    }
    return arr;   // 20261005 ZJH 返回数组
}

// 20261005 ZJH 一个元素的若干子元素 → JSON 对象（按名分组；bSkip 判断哪些不要）
template <typename SkipFn>
QJsonObject childrenToJson(const BvXmlNode& node, SkipFn fnSkip) {
    QHash<QString, QVector<const BvXmlNode*>> mapGroups;   // 20261005 ZJH 元素名 → 同名元素
    QVector<QString> vecOrder;                             // 20261005 ZJH 元素名首次出现的顺序（JSON 对象本身按键排序，这里只为分组稳定）
    for (const BvXmlNode& child : node.vecChildren) {      // 20261005 ZJH 逐个子元素
        if (fnSkip(child.strTag)) {                        // 20261005 ZJH 调用方不要的
            continue;                                      // 20261005 ZJH 跳过
        }
        if (!mapGroups.contains(child.strTag)) {           // 20261005 ZJH 第一次见到这个名字
            vecOrder.push_back(child.strTag);              // 20261005 ZJH 记顺序
        }
        mapGroups[child.strTag].push_back(&child);         // 20261005 ZJH 归组
    }
    QJsonObject o;                                         // 20261005 ZJH 结果
    for (const QString& strTag : vecOrder) {               // 20261005 ZJH 逐组
        o.insert(strTag, siblingsToJson(mapGroups.value(strTag)));   // 20261005 ZJH 写入
    }
    return o;   // 20261005 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH BvXmlNode
// ---------------------------------------------------------------------------

const BvXmlNode* BvXmlNode::firstChild(const QString& strName) const {
    for (const BvXmlNode& child : vecChildren) {   // 20261005 ZJH 线性找（子元素最多几百个）
        if (child.strTag == strName) {             // 20261005 ZJH 名字相同（区分大小写）
            return &child;                         // 20261005 ZJH 返回第一个
        }
    }
    return nullptr;   // 20261005 ZJH 没有
}

// 20261031 ZJH 数本元素下指定名字的直接子元素个数
int BvXmlNode::childCount(const QString& strName) const {
    int nCount = 0;                                // 20261005 ZJH 计数
    for (const BvXmlNode& child : vecChildren) {   // 20261005 ZJH 逐个
        if (child.strTag == strName) {             // 20261005 ZJH 名字相同
            ++nCount;                              // 20261005 ZJH 计一个
        }
    }
    return nCount;   // 20261005 ZJH 返回个数
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 解析与转换
// ---------------------------------------------------------------------------

bool bvParseXml(const QByteArray& bytes, BvXmlNode* pRoot, QString* pErr) {
    QXmlStreamReader xr(bytes);                 // 20261005 ZJH 自动识别 BOM 与声明里的编码；无声明按 UTF-8（BV 的写法）
    BvXmlNode root;                             // 20261005 ZJH 先在局部读，成功才输出
    bool bHasRoot = false;                      // 20261005 ZJH 读到根元素没有
    while (!xr.atEnd()) {                       // 20261005 ZJH 逐记号
        const QXmlStreamReader::TokenType eToken = xr.readNext();   // 20261005 ZJH 下一个记号
        if (eToken == QXmlStreamReader::StartElement) {   // 20261005 ZJH 根元素开始（第二个根会被 QXmlStreamReader 判为错误）
            if (!readElement(xr, &root, 0, pErr)) {        // 20261005 ZJH 读整棵树
                if (!xr.hasError()) {                      // 20261005 ZJH 我们自己判的错（嵌套过深），原因已写
                    return false;                          // 20261005 ZJH 返回假
                }
                break;                                     // 20261005 ZJH 解析器报的错，下面统一报
            }
            bHasRoot = true;                               // 20261005 ZJH 根元素读完
        }
    }
    if (xr.hasError()) {   // 20261005 ZJH 格式错误（截断、标签不配对、非法字符、编码不对…）
        // 20261031 ZJH 报出解析器给的原因与出错行列
        return fail(pErr, QCoreApplication::translate("BvImport", "XML 格式错误：%1（第 %2 行第 %3 列）")
                              .arg(xr.errorString()).arg(xr.lineNumber()).arg(xr.columnNumber()));
    }
    if (!bHasRoot) {       // 20261005 ZJH 空文件或只有声明
        return fail(pErr, QCoreApplication::translate("BvImport", "XML 里没有根元素"));  // 20261031 ZJH 报出整份 XML 没有根元素
    }
    *pRoot = std::move(root);   // 20261005 ZJH 输出
    return true;                // 20261005 ZJH 成功
}

// 20261031 ZJH 读一份 BV 配置文件并解析成元素树，文件不在不算错，由出参告诉调用方
bool bvLoadXmlFile(const QString& strPath, BvXmlNode* pRoot, bool* pbExists, QString* pErr) {
    if (!QFileInfo::exists(strPath)) {   // 20261005 ZJH 文件不在：交调用方按 BV 规则处理
        *pbExists = false;               // 20261005 ZJH 标记不存在
        return true;                     // 20261005 ZJH 不算错
    }
    *pbExists = true;                    // 20261005 ZJH 文件在
    QFile f(strPath);                    // 20261005 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) {  // 20261005 ZJH 打不开（被占用、无权限）
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：打不开（%2）").arg(strPath, f.errorString()));  // 20261031 ZJH 报出路径与打不开的原因
    }
    if (f.size() > kMaxXmlBytes) {       // 20261005 ZJH 过大：不是 BV 配置，免得把整个文件读进内存
        // 20261031 ZJH 报出路径与文件字节数
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：文件过大（%2 字节），不是 BV 配置").arg(strPath).arg(f.size()));
    }
    const QByteArray bytes = f.readAll();   // 20261005 ZJH 全部字节
    QString strErr;                         // 20261005 ZJH 解析原因
    if (!bvParseXml(bytes, pRoot, &strErr)) {   // 20261005 ZJH 解析失败
        return fail(pErr, QStringLiteral("%1: %2").arg(strPath, strErr));   // 20261005 ZJH 原因前加路径（原因已翻译）
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 元素转 JSON：叶子给原文，有子元素给按名分组的对象
QJsonValue bvXmlToJson(const BvXmlNode& node) {
    if (node.vecChildren.isEmpty()) {          // 20261005 ZJH 叶子（含空元素 <X/>）
        return QJsonValue(node.strText);       // 20261005 ZJH 文本原样（数值保留 BV 的 6 位小数原文）
    }
    return childrenToJson(node, [](const QString&) { return false; });   // 20261005 ZJH 有子元素：全部转对象
}

// 20261031 ZJH 浮点数转成与 BV 一致的 6 位小数文本
QString bvNumberText(double dValue) {
    return QString::number(dValue, 'f', 6);   // 20261005 ZJH 与 BV 的 %f 同口径：6 位小数
}

// ---------------------------------------------------------------------------
// 20261005 ZJH BvXmlIn
// ---------------------------------------------------------------------------

BvXmlIn::BvXmlIn(const BvXmlNode* pNode, const QString& strFile, const QString& strPath, BvImportReport* pReport)
    : m_pNode(pNode != nullptr ? pNode : &emptyNode()),   // 20261005 ZJH 空指针按空元素处理：读出来全是缺省
      m_strFile(strFile),                                  // 20261005 ZJH 文件相对路径
      m_strPath(strPath),                                  // 20261005 ZJH 元素路径
      m_pReport(pReport) {}                                // 20261005 ZJH 报告

// 20261031 ZJH 键在本读取器下的元素路径，本元素路径为空时就是键本身
QString BvXmlIn::pathOf(const QString& strKey) const {
    return m_strPath.isEmpty() ? strKey : (m_strPath + QLatin1Char('/') + strKey);   // 20261005 ZJH 返回 path/key
}

// 20261031 ZJH 键的出处文字，格式为「文件#路径」，写进报告用
QString BvXmlIn::where(const QString& strKey) const {
    return m_strFile + QLatin1Char('#') + pathOf(strKey);   // 20261005 ZJH 返回 file#path/key
}

// 20261031 ZJH 本读取器自身的出处文字
QString BvXmlIn::whereSelf() const {
    return m_strFile + QLatin1Char('#') + m_strPath;   // 20261005 ZJH 返回 file#path
}

// 20261031 ZJH 找第一个同名子元素，同名多个时告警一次，按需登记为已读
const BvXmlNode* BvXmlIn::find(const QString& strKey, bool bConsume) {
    const int nCount = m_pNode->childCount(strKey);              // 20261005 ZJH 同名元素个数
    if (nCount > 1 && !m_setDupWarned.contains(strKey)) {        // 20261005 ZJH 同名多个、还没告警过
        m_setDupWarned.insert(strKey);                           // 20261005 ZJH 每个名字只告警一次
        if (m_pReport != nullptr) {                              // 20261005 ZJH 有报告才记
            // 20261031 ZJH 报告记一条告警，说明同名出现几次、取了第一个
            m_pReport->add(BvImportItemKind::Warning, where(strKey),
                           QCoreApplication::translate("BvImport", "同名元素出现 %1 次，取第一个（BV 取哪一个未定，Q-01）").arg(nCount));
        }
    }
    const BvXmlNode* pChild = m_pNode->firstChild(strKey);       // 20261005 ZJH 取第一个
    if (pChild != nullptr && bConsume) {                         // 20261005 ZJH 找到且要登记
        m_setUsed.insert(strKey);                                // 20261005 ZJH 登记为已读（rest 里不再出现）
    }
    return pChild;   // 20261005 ZJH 返回（没有为空）
}

// 20261031 ZJH 只看有没有这个子元素，不登记为已读
bool BvXmlIn::exists(const QString& strKey) const {
    return m_pNode->firstChild(strKey) != nullptr;   // 20261005 ZJH 返回有没有
}

// 20261031 ZJH 必需的子元素在不在，不在就写报错并返回假
bool BvXmlIn::requirePresent(const QString& strKey, QString* pErr) const {
    if (exists(strKey)) {   // 20261005 ZJH 在：内容不登记，原样留在 rest 里
        return true;        // 20261005 ZJH 通过
    }
    // 20261031 ZJH 报出缺失的键，说明 BV 缺了它会整份重建
    return fail(pErr, QCoreApplication::translate("BvImport", "%1 缺失（BV 必需键：缺了 BV 整份加载失败并静默重建，Quartz 不导入）")
                          .arg(where(strKey)));
}

// 20261031 ZJH 取子段的读取器并登记为已读，缺失时子读取器读出来全是缺省
BvXmlIn BvXmlIn::sub(const QString& strKey, bool* pbFound) {
    const BvXmlNode* pChild = find(strKey, true);          // 20261005 ZJH 找子元素并登记
    if (pbFound != nullptr) {                              // 20261005 ZJH 调用方要知道有没有
        *pbFound = (pChild != nullptr);                    // 20261005 ZJH 写结果
    }
    BvXmlIn in(pChild, m_strFile, pathOf(strKey), m_pReport);   // 20261005 ZJH 子读取器（缺失时读空元素）
    in.m_strDefaultHint = m_strDefaultHint;               // 20261005 ZJH 缺省提示向下传（标定槽的「沿用上一槽」对子段同样成立）
    return in;   // 20261005 ZJH 返回
}

// 20261031 ZJH 取必需的子段，缺失就报错，找到才写出参
bool BvXmlIn::subRequired(const QString& strKey, BvXmlIn* pOut, QString* pErr) {
    bool bFound = false;                        // 20261005 ZJH 有没有
    BvXmlIn in = sub(strKey, &bFound);          // 20261005 ZJH 子读取器
    if (!bFound) {                              // 20261005 ZJH 必需的段缺失
        return requirePresent(strKey, pErr);    // 20261005 ZJH 写报错（必返回假）
    }
    *pOut = in;    // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 按斜杠分隔的路径只读看一个整数，不登记，缺失或解析失败给缺省
int BvXmlIn::peekInt(const QString& strKeyPath, int nDefault) const {
    const BvXmlNode* pNode = m_pNode;                                         // 20261005 ZJH 从本元素起
    const QStringList lstParts = strKeyPath.split(QLatin1Char('/'));         // 20261005 ZJH 逐级的名字
    for (const QString& strPart : lstParts) {                                 // 20261005 ZJH 逐级往下
        pNode = pNode->firstChild(strPart);                                   // 20261005 ZJH 下一级
        if (pNode == nullptr) {                                               // 20261005 ZJH 缺失
            return nDefault;                                                  // 20261005 ZJH 给缺省
        }
    }
    if (!pNode->vecChildren.isEmpty()) {                                      // 20261005 ZJH 不是叶子
        return nDefault;                                                      // 20261005 ZJH 给缺省
    }
    bool bOk = false;                                                         // 20261005 ZJH 解析成功没有
    const int nValue = pNode->strText.trimmed().toInt(&bOk);                  // 20261005 ZJH 按十进制整数解析
    return bOk ? nValue : nDefault;                                           // 20261005 ZJH 返回值或缺省
}

// 20261031 ZJH 取一个值元素并登记，缺失时按键规则决定报错、记报告或静默，出参为空表示缺失
bool BvXmlIn::fetchLeaf(const QString& strKey, BvKeyRule eRule, const QString& strDefaultText, const BvXmlNode** ppLeaf,
                        QString* pErr) {
    *ppLeaf = find(strKey, true);   // 20261005 ZJH 找并登记
    if (*ppLeaf == nullptr) {       // 20261005 ZJH 缺失：按规则处置
        // 20261005 ZJH 缺省提示（如「沿用上一槽的值（X-97）」）拼在说明后面
        const QString strHint = m_strDefaultHint.isEmpty() ? QString() : (QStringLiteral("; ") + m_strDefaultHint);
        switch (eRule) {   // 20261005 ZJH 四种规则（不写 default，漏枚举值由 /w44062 报出来）
            case BvKeyRule::Required:   // 20261005 ZJH 必需键：报错不导入
                // 20261031 ZJH 必需键缺失，报错并带出处
                return fail(pErr, QCoreApplication::translate("BvImport", "%1 缺失（BV 必需键：缺了 BV 整份加载失败并静默重建，Quartz 不导入）")
                                      .arg(where(strKey)));
            case BvKeyRule::Optional:   // 20261005 ZJH 可选键：记「缺省补了什么」
                if (m_pReport != nullptr) {  // 20261031 ZJH 有报告才记
                    // 20261031 ZJH 记一条缺省补值，写明补的值与提示
                    m_pReport->add(BvImportItemKind::Defaulted, where(strKey),
                                   QCoreApplication::translate("BvImport", "缺失，取缺省 %1").arg(strDefaultText) + strHint);
                }
                return true;            // 20261005 ZJH 不算错
            case BvKeyRule::Quiet:      // 20261005 ZJH 可选键、不记报告
                return true;            // 20261005 ZJH 不算错
            case BvKeyRule::FakeDefault:   // 20261005 ZJH 假缺省：提示核对
                if (m_pReport != nullptr) {  // 20261031 ZJH 有报告才记
                    // 20261031 ZJH 记一条假缺省，提示实际值未定义需人工核对
                    m_pReport->add(BvImportItemKind::FakeDefault, where(strKey),
                                   QCoreApplication::translate("BvImport", "缺失，取 BV 先赋的缺省 %1；BV 随后无条件读当前元素，实际值未定义（X-96 / Q-01），请对照 BV 核对")
                                           .arg(strDefaultText) + strHint);
                }
                return true;            // 20261005 ZJH 不算错
        }
        return true;   // 20261005 ZJH 越界的枚举值（只在内存被写坏时出现）：按可选键处理
    }
    if (!(*ppLeaf)->vecChildren.isEmpty()) {   // 20261005 ZJH 应为值却是一段：文件被改坏或键名撞了
        // 20261031 ZJH 报出这个键本该是值元素
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 应为一个值，却含子元素").arg(where(strKey)));
    }
    return true;   // 20261005 ZJH 取到值元素
}

// 20261031 ZJH 读一个整数键，缺失按规则处置并保留出参原值，不是整数或越界都报错
bool BvXmlIn::readInt(const QString& strKey, BvKeyRule eRule, int nMin, int nMax, int* pnOut, QString* pErr) {
    const BvXmlNode* pLeaf = nullptr;                                                  // 20261005 ZJH 值元素
    if (!fetchLeaf(strKey, eRule, QString::number(*pnOut), &pLeaf, pErr)) return false;   // 20261005 ZJH 必需键缺失等
    if (pLeaf == nullptr) {                                                            // 20261005 ZJH 缺失且允许：保留缺省
        return true;                                                                   // 20261005 ZJH 不动输出
    }
    const QString strText = pLeaf->strText.trimmed();                                  // 20261005 ZJH 去首尾空白后的文本
    bool bOk = false;                                                                  // 20261005 ZJH 解析成功没有
    const qlonglong nValue = strText.toLongLong(&bOk, 10);                             // 20261005 ZJH 十进制整数（先按 64 位读，越界判断在下面）
    if (!bOk) {                                                                        // 20261005 ZJH 不是整数（BV 的 _ttoi 会悄悄读成前缀值，这里拒绝）
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 的值「%2」不是整数").arg(where(strKey), pLeaf->strText));  // 20261031 ZJH 报出出处与原文
    }
    if (nValue < nMin || nValue > nMax) {                                              // 20261005 ZJH 越界
        // 20261031 ZJH 报出出处、读到的值与允许范围
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 配置值越界：%1 = %2（允许 %3 .. %4）")
                              .arg(where(strKey)).arg(nValue).arg(nMin).arg(nMax));
    }
    *pnOut = static_cast<int>(nValue);   // 20261005 ZJH 范围已核，收窄到 int
    return true;                         // 20261005 ZJH 成功
}

// 20261031 ZJH 读一个浮点键，缺失按规则处置并保留出参原值，非有限数或越界都报错
bool BvXmlIn::readDouble(const QString& strKey, BvKeyRule eRule, double dMin, double dMax, double* pdOut, QString* pErr) {
    const BvXmlNode* pLeaf = nullptr;                                                  // 20261005 ZJH 值元素
    if (!fetchLeaf(strKey, eRule, bvNumberText(*pdOut), &pLeaf, pErr)) return false;  // 20261005 ZJH 必需键缺失等
    if (pLeaf == nullptr) {                                                            // 20261005 ZJH 缺失且允许
        return true;                                                                   // 20261005 ZJH 不动输出
    }
    bool bOk = false;                                                                  // 20261005 ZJH 解析成功没有
    const double dValue = pLeaf->strText.trimmed().toDouble(&bOk);                     // 20261005 ZJH C 语言区域解析（BV 的 %f 用 '.'）；按读到的 6 位小数原样（S-CFG-04）
    if (!bOk || !std::isfinite(dValue)) {                                              // 20261005 ZJH 不是数或 nan / inf
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 的值「%2」不是有限数").arg(where(strKey), pLeaf->strText));  // 20261031 ZJH 报出出处与原文
    }
    if (dValue < dMin || dValue > dMax) {                                              // 20261005 ZJH 越界
        // 20261031 ZJH 报出出处、读到的原文与允许范围
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 配置值越界：%1 = %2（允许 %3 .. %4）")
                              .arg(where(strKey), pLeaf->strText.trimmed()).arg(dMin).arg(dMax));
    }
    *pdOut = dValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

// 20261031 ZJH 读一个浮点键，不限范围只要求有限
bool BvXmlIn::readDouble(const QString& strKey, BvKeyRule eRule, double* pdOut, QString* pErr) {
    return readDouble(strKey, eRule, -1.0e300, 1.0e300, pdOut, pErr);   // 20261005 ZJH 不限范围（只要求有限）
}

// 20261031 ZJH 读一个布尔键，按整数读入后非 0 即真
bool BvXmlIn::readBool(const QString& strKey, BvKeyRule eRule, bool* pbOut, QString* pErr) {
    int nValue = *pbOut ? 1 : 0;                                                       // 20261005 ZJH 缺省按 0/1
    if (!readInt(strKey, eRule, INT_MIN, INT_MAX, &nValue, pErr)) return false;       // 20261005 ZJH 按整数读（BV 写 0/1）
    *pbOut = (nValue != 0);   // 20261005 ZJH (BOOL)n：非 0 即真，与 BV 同口径
    return true;              // 20261005 ZJH 成功
}

// 20261031 ZJH 读一个字符串键，有值就原样覆盖出参，缺失保留原值
bool BvXmlIn::readString(const QString& strKey, BvKeyRule eRule, QString* pstrOut, QString* pErr) {
    const BvXmlNode* pLeaf = nullptr;                                                  // 20261005 ZJH 值元素
    if (!fetchLeaf(strKey, eRule, *pstrOut, &pLeaf, pErr)) return false;               // 20261005 ZJH 必需键缺失等
    if (pLeaf != nullptr) {                                                            // 20261005 ZJH 有值
        *pstrOut = pLeaf->strText;                                                     // 20261005 ZJH 原样
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 本读取器下还没登记过的子元素，原样转成 JSON 对象
QJsonObject BvXmlIn::rest() const {
    // 20261005 ZJH 没登记过的子元素全部原样（同名多个成数组）
    return childrenToJson(*m_pNode, [this](const QString& strTag) { return m_setUsed.contains(strTag); });
}

// 20261031 ZJH 把子读取器剩下没读的键并进 extra 的指定键下
void BvXmlIn::keepRest(QJsonObject* pExtra, const QString& strKey, const BvXmlIn& subIn) {
    const QJsonObject oRest = subIn.rest();   // 20261005 ZJH 子读取器剩下的
    if (!oRest.isEmpty()) {                   // 20261005 ZJH 有剩才写（空的不写，免得 extra 里一堆空对象）
        pExtra->insert(strKey, oRest);        // 20261005 ZJH 并进去
    }
}

}  // namespace quartz::align
