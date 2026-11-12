// 20260920 ZJH 多模板清单的纯逻辑层实现。规则的**出处**见 TemplateList.h 的注释；
// 这里只补「为什么这么写」而不重复「是什么」。
#include "TemplateList.h"
#include "ModelBox.h"   // 20261109 ZJH R1：每份模板的模型框两种存法（老四键 / rect2 五键）
#include "TemplateEntries.h"   // 20261111 ZJH S3c：templateFileSafe（取名避开落在同一个版本文件上的名字）

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260920 ZJH JSON 里的键名。与算子侧 ShapeMatchParams::templateList() 读的那六个**逐字相同**——
// 这是两份实现之间唯一的契约，TestTemplateList.cpp 有一条用例专门钉它
// 20261011 ZJH Q2c-T1：契约补成七个（加 origin），见下面 kOrigin
const QLatin1String kName("name");
const QLatin1String kOn("on");  // 20261031 ZJH 是否启用（参与训练与查找）
const QLatin1String kRefImage("refImage");  // 20261031 ZJH 这一份的参考图路径
const QLatin1String kModelRoi("modelRoi");  // 20261031 ZJH 这一份的模型区
const QLatin1String kMaskFile("maskFile");  // 20261031 ZJH 这一份的掩模文件（可选）
const QLatin1String kClutterFile("clutterFile");  // 20261031 ZJH 这一份的负区域文件（可选）
// 20261011 ZJH Q2c-T1：第七个键——这一份的原点十字 {row, col}（算子侧 ShapeMatchParams::templateList 早就认它）
const QLatin1String kOrigin("origin");
const QLatin1String kRow("row");                  // 20261031 ZJH 原点的行
const QLatin1String kCol("col");                  // 20261031 ZJH 原点的列

// ROI 的四个角。与 modelRoi 参数同构，所以直接用同名键
const QLatin1String kR1("r1");
const QLatin1String kC1("c1");  // 20261031 ZJH 左上角列
const QLatin1String kR2("r2");  // 20261031 ZJH 右下角行
const QLatin1String kC2("c2");  // 20261031 ZJH 右下角列

// 20260920 ZJH HALCON 的 MatchSelector 保留词。get_generic_shape_model_result 用
// 'all' / 'best' 选"全部实例"与"最好的那个"，一份模板要是叫这两个名字之一，
// 回读标识时到底是选择器还是模板名就说不清了。拦在这里，别让它变成一句英文异常
bool isReservedName(const QString& strName) {
    const QString s = strName.trimmed().toLower();  // 20261031 ZJH 去掉首尾空白、转小写后再比
    return s == QLatin1String("all") || s == QLatin1String("best");  // 20261031 ZJH 是 all 或 best 就算保留词
}
}   // namespace

// 20261031 ZJH 多模板清单住的参数键名
QString keyTemplates() { return QStringLiteral("templates"); }

// 20261031 ZJH 参考图路径转资产主干名：去掉最后一个扩展名
QString assetStemOfRef(const QString& strRefImage) {
    // 20260920 ZJH 与算子侧 ShapeMatchTool::assetStemOf 逐字同一套规则：
    // 两种分隔符都认（Windows 上方案里写反斜杠路径是常事），最后一个 '.' 在最后一个分隔符**之后**
    // 才算扩展名——否则 "D:/a.b/model" 会被切成 "D:/a"
    const qsizetype nSlash = qMax(strRefImage.lastIndexOf(QLatin1Char('/')), strRefImage.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strRefImage.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return nDot > nSlash ? strRefImage.left(nDot) : strRefImage;        // 20261031 ZJH 点在最后一个分隔符之后才去扩展名，否则原样
}

// 20261031 ZJH 把清单原文解析成条目表：空串交回空表，解析失败交回空表并写原因
QVector<TemplateItem> parseTemplates(const QString& strJson, QString* pErr) {
    QVector<TemplateItem> vec;          // 20261031 ZJH 交回的条目表
    if (pErr) pErr->clear();            // 20261031 ZJH 先清掉旧的错误文字
    const QString strRaw = strJson.trimmed();  // 20261031 ZJH 去掉首尾空白
    if (strRaw.isEmpty()) return vec;   // 空串 = 单模板模式，不是错误

    QJsonParseError err{};              // 20261031 ZJH 解析错误信息（含出错位置）
    const QJsonDocument doc = QJsonDocument::fromJson(strRaw.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析
    if (err.error != QJsonParseError::NoError) {  // 20261031 ZJH 有语法错
        // 20260920 ZJH 把 Qt 的错误位置一起报出来：现场要是真手敲坏了一串 JSON，
        // 「第 47 个字符附近」比「JSON 格式错误」有用得多
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板列表不是合法的 JSON（%1，位置 %2）").arg(err.errorString()).arg(err.offset);
        return vec;  // 20261031 ZJH 交回空表
    }
    if (!doc.isArray()) {  // 20261031 ZJH 顶层不是数组
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板列表必须是一个 JSON 数组（形如 [{...},{...}]）");  // 20261031 ZJH 说明要的是 JSON 数组
        return vec;        // 20261031 ZJH 交回空表
    }
    const QJsonArray arr = doc.array();  // 20261031 ZJH 顶层数组
    vec.reserve(arr.size());             // 20261031 ZJH 按条数预留
    for (const QJsonValue& v : arr) {    // 20261031 ZJH 逐条翻成一份模板
        const QJsonObject o = v.toObject();   // 20261031 ZJH 这一条的对象（不是对象时为空对象）
        TemplateItem it;                      // 20261031 ZJH 这一份模板
        it.strName = o.value(kName).toString().trimmed();  // 20261031 ZJH 名字，去掉首尾空白
        it.bOn = o.value(kOn).toBool(true);   // 缺键按启用，与算子侧同口径
        it.strRefImage = o.value(kRefImage).toString();    // 20261031 ZJH 参考图路径
        const QJsonObject r = o.value(kModelRoi).toObject();  // 20261031 ZJH 模型区对象
        // 20260920 ZJH 四个角逐个取而不是整体转 QVariantMap：QJsonObject::toVariantMap 会把
        // 数值一律变成 double 之外还带上**多余的键**（手敲的 JSON 里可能有注释性的字段），
        // 那些键随后会被 serialize 丢掉 —— 逐个取等于顺手做了一次规范化，round-trip 才稳
        // 20261031 ZJH 模型区四个角逐个转成数
        // 20261109 ZJH R1：模型框能转——rect2 五键原样留（逐个转成数，同样顺手规范化），老四键照旧四个数（缺键得 0，与改前逐字相同）。
        // 口径与算子侧 ShapeMatchParams::templateList 同一份（abi::modelBoxOf）
        it.roiModel = abi::modelBoxMap(abi::modelBoxOf(r.toVariantMap()));
        it.strMaskFile = o.value(kMaskFile).toString();  // 20261031 ZJH 掩模文件，缺键为空
        it.strClutterFile = o.value(kClutterFile).toString();    // 20261031 ZJH 负区域文件，缺键为空
        // 20261011 ZJH Q2c-T1：原点**键在才算设过**（与算子侧同口径）——(0,0) 是参考图左上角，是合法的十字位置
        if (o.contains(kOrigin)) {
            const QJsonObject g = o.value(kOrigin).toObject();   // 20261011 ZJH {row, col}
            it.bHasOrigin = true;  // 20261031 ZJH 记下设过原点
            it.dOriginRow = g.value(kRow).toDouble();            // 20261031 ZJH 原点行
            it.dOriginCol = g.value(kCol).toDouble();            // 20261031 ZJH 原点列
        }
        vec.push_back(it);  // 20261031 ZJH 收进条目表
    }
    return vec;             // 20261031 ZJH 交回解析出的条目表
}

// 20261031 ZJH 把条目表写成规范、稳定的 JSON 串（键固定、空的可选键不写、Compact）
QString serializeTemplates(const QVector<TemplateItem>& vecItems) {
    // 20260920 ZJH 空表 → **空串**而不是 "[]"。空串的含义是「回到单模板」（算子侧照此处理），
    // 而 "[]" 会被算子侧的校验当成「配了列表却一个都没有」而拒绝。用户把最后一份删掉时走的正是这条路
    if (vecItems.isEmpty()) return QString();
    QJsonArray arr;  // 20261031 ZJH 输出的数组
    for (const TemplateItem& it : vecItems) {  // 20261031 ZJH 逐条写一份模板
        QJsonObject o;  // 20261031 ZJH 这一份的对象
        // 20260920 ZJH QJsonObject 序列化时按**键名字典序**输出，所以插入顺序不影响结果——
        // 稳定性不靠这里的书写顺序，靠的是「同样的条目一定插入同样的键集合」。
        // 于是可选键的处理必须是确定性的：空就**一个都不写**，绝不写成空串
        o.insert(kName, it.strName);
        o.insert(kOn, it.bOn);  // 20261031 ZJH 是否启用
        o.insert(kRefImage, it.strRefImage);  // 20261031 ZJH 参考图路径
        // 20261031 ZJH 模型区四个角，按数写（20261109 ZJH R1：按原样写——转过的框写 rect2 五键，老框照旧四角；原来一律写四角，转框会被写成 0）
        o.insert(kModelRoi, QJsonObject::fromVariantMap(abi::modelBoxMap(abi::modelBoxOf(it.roiModel))));
        if (!it.strMaskFile.isEmpty()) o.insert(kMaskFile, it.strMaskFile);  // 20261031 ZJH 有掩模才写
        if (!it.strClutterFile.isEmpty()) o.insert(kClutterFile, it.strClutterFile);  // 20261031 ZJH 有负区域才写
        // 20261011 ZJH Q2c-T1：设过原点才写（没设不写键 = 老行为：原点 = 质心 + 节点级偏移；往返逐字稳定）
        if (it.bHasOrigin) o.insert(kOrigin, QJsonObject{{kRow, it.dOriginRow}, {kCol, it.dOriginCol}});
        arr.push_back(o);  // 20261031 ZJH 收进数组
    }
    // Compact：整串要塞进一个参数值里，缩进与换行只会让属性表里那一格更难看
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

// 20261031 ZJH 在清单里挑一个没被占用的名字：strBase、strBase2、strBase3……
QString uniqueName(const QVector<TemplateItem>& vecItems, const QString& strBase, const std::function<bool(const QString&)>& fnTaken) {
    QSet<QString> setUsed;  // 20261031 ZJH 已用的名字
    for (const TemplateItem& it : vecItems) setUsed.insert(it.strName);  // 20261031 ZJH 收集已用的名字
    QSet<QString> setFileKeys;   // 20261111 ZJH S3c：已用名字的版本文件键（净化后、小写：落在同一个版本文件的名字也不能用）
    for (const TemplateItem& it : vecItems) setFileKeys.insert(templateFileSafe(it.strName).toLower());   // 20261112 ZJH 逐个已用名字收它的文件键（净化 + 小写）
    // 20261111 ZJH S3c：一个名字能不能用——名字没被占、版本文件键没被占、调用方也没说它被占（盘上遗留了它的版本清单）
    const auto fnUsable = [&](const QString& strName) {
        return !setUsed.contains(strName) && !setFileKeys.contains(templateFileSafe(strName).toLower()) && !(fnTaken && fnTaken(strName));   // 20261112 ZJH 名字没被占、文件键没被占、调用方也没说它被占
    };
    if (fnUsable(strBase)) return strBase;                               // 20261031 ZJH 原名能用就直接用
    // 20260920 ZJH 从 2 起试。上界取 size()+2：清单里有 N 份时，N+1 个候选名里必有一个空着，
    // 死循环在界面线程上是挂死，宁可多留一个名额也不写 while(true)
    // 20261111 ZJH S3c：fnTaken 可能再占掉一批名字（盘上遗留的清单），上界放宽到 size()+2+1000
    for (int i = 2; i <= vecItems.size() + 2 + 1000; ++i) {              // 20261031 ZJH 从 2 起依次试，上界保证必有一个空着
        const QString strTry = strBase + QString::number(i);             // 20261031 ZJH 候选名：基名加序号
        if (fnUsable(strTry)) return strTry;                             // 20261031 ZJH 能用就用它
    }
    return strBase + QString::number(vecItems.size() + 1003);   // 理论上到不了，兜底给一个必定没用过的
}

// 20261031 ZJH 校验清单：名字非空、不是保留词、两两不同，参考图主干名两两不同（空表合法）
bool validateList(const QVector<TemplateItem>& vecItems, QString* pErr) {
    if (pErr) pErr->clear();               // 20261031 ZJH 先清掉旧的错误文字
    if (vecItems.isEmpty()) return true;   // 空表 = 回到单模板，合法
    QSet<QString> setNames;                // 20261031 ZJH 已见过的名字
    QSet<QString> setStems;                // 20261031 ZJH 已见过的参考图主干名
    for (const TemplateItem& it : vecItems) {  // 20261031 ZJH 逐份检查
        if (it.strName.trimmed().isEmpty()) {  // 20261031 ZJH 名字为空
            // 20261031 ZJH 说明名字为什么不能空
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "有一份模板没有名字：名字是查找结果里区分"
                                             "「这个实例是哪个模板匹到的」的唯一凭据，不能留空");
            return false;                      // 20261031 ZJH 校验不过
        }
        if (isReservedName(it.strName)) {      // 20261031 ZJH 名字是 HALCON 保留词
            // 20261031 ZJH 说明保留词的含义，请换名
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板名「%1」是 HALCON 的保留词（all / best 用来选择匹配结果），"
                                             "请换一个名字").arg(it.strName);
            return false;                      // 20261031 ZJH 校验不过
        }
        if (setNames.contains(it.strName)) {   // 20261031 ZJH 名字与前面某一份重复
            // 20261031 ZJH 说明名字必须两两不同
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板名「%1」重复了：一起查找的几份模板，名字必须两两不同"
                                             "（否则 HALCON 会当场报错）").arg(it.strName);
            return false;                      // 20261031 ZJH 校验不过
        }
        setNames.insert(it.strName);           // 20261031 ZJH 记下这个名字
        const QString strStem = assetStemOfRef(it.strRefImage);  // 20261031 ZJH 这一份参考图的主干名
        if (!strStem.isEmpty() && setStems.contains(strStem)) {  // 20261031 ZJH 主干名与前面某一份相同
            // 20261031 ZJH 说明两份资产会互相覆盖
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板「%1」与前面某一份用了同一张参考图（%2）："
                                             "两者的模型/轮廓/摘要三份资产会互相覆盖，请各自用一张单独的参考图")
                                  .arg(it.strName, it.strRefImage);
            return false;  // 20261031 ZJH 校验不过
        }
        setStems.insert(strStem);  // 20261031 ZJH 记下这个主干名
    }
    return true;                   // 20261031 ZJH 全部通过
}

namespace {
// 20260925 ZJH 模型区按**数值**比：同一个框经 JSON 往返可能一边是 805、一边是 805.0，按 QVariant 类型比会误判成两个框
bool sameRoi(const QVariantMap& a, const QVariantMap& b) {
    if (a.size() != b.size()) return false;     // 20261031 ZJH 键数不同：不是同一个框
    for (auto it = a.constBegin(); it != a.constEnd(); ++it) {  // 20261031 ZJH 逐键比
        const auto jt = b.constFind(it.key());  // 20261031 ZJH 在另一边找同名键
        if (jt == b.constEnd()) return false;   // 键不同：不是同一个框
        bool bA = false, bB = false;            // 20261031 ZJH 两边能否转成数
        const double dA = it.value().toDouble(&bA);  // 20261031 ZJH 这边的数值
        const double dB = jt.value().toDouble(&bB);  // 20261031 ZJH 那边的数值
        if (bA && bB) {                   // 20261031 ZJH 两边都是数
            if (dA != dB) return false;   // 都是数：按数比（JSON 往返的 double 是逐位还原的，不必容差）
        } else if (it.value().toString() != jt.value().toString()) {  // 20261031 ZJH 有一边不是数
            return false;                 // 有一边不是数：按字面比
        }
    }
    return true;  // 20261031 ZJH 全部键都一致
}
}   // namespace

// 20261031 ZJH 平键此刻属于清单里的哪一份：先找四个编辑字段全等的，再按参考图认，都认不出交回 -1
int flatOwnerIndex(const QVector<TemplateItem>& vecItems, const TemplateItem& flat) {
    // 第一轮：四个编辑字段全等——常态（上次关窗时两边是一致的，镜像保证了这一点）
    for (int i = 0; i < vecItems.size(); ++i) {  // 20261031 ZJH 第一轮：逐份比
        const TemplateItem& it = vecItems.at(i);  // 20261031 ZJH 第 i 份
        // 20261031 ZJH 参考图、模型区、掩模、负区域四样全等
        if (it.strRefImage == flat.strRefImage && sameRoi(it.roiModel, flat.roiModel)
            && it.strMaskFile == flat.strMaskFile && it.strClutterFile == flat.strClutterFile) {
            return i;  // 20261031 ZJH 交回这一份的下标
        }
    }
    // 第二轮：按参考图认。空参考图不认——「新增」出来的几份都可以是空的，认不出唯一的一份
    if (!flat.strRefImage.isEmpty()) {  // 20261031 ZJH 平键的参考图非空才按它认
        for (int i = 0; i < vecItems.size(); ++i) {  // 20261031 ZJH 第二轮：逐份比参考图
            if (vecItems.at(i).strRefImage == flat.strRefImage) return i;  // 20261031 ZJH 参考图相同就是这一份
        }
    }
    return -1;   // 认不出：交给调用方按清单重载平键
}

// 20261031 ZJH 把平键里的四个编辑字段写回第 nIndex 份，下标越界时原样交回
QVector<TemplateItem> mirrorFlatInto(const QVector<TemplateItem>& vecItems, int nIndex, const TemplateItem& flat) {
    if (nIndex < 0 || nIndex >= vecItems.size()) return vecItems;   // 常态，不是异常
    QVector<TemplateItem> vec = vecItems;  // 20261031 ZJH 拷一份再改
    // 20260920 ZJH 只覆盖**编辑缓冲**里那四个字段。名字与勾选状态归清单自己管
    // （改名走 rename、勾选走 toggle），从平键抄过来会把它们清成空/默认
    vec[nIndex].strRefImage = flat.strRefImage;  // 20261031 ZJH 参考图
    vec[nIndex].roiModel = flat.roiModel;        // 20261031 ZJH 模型区
    vec[nIndex].strMaskFile = flat.strMaskFile;  // 20261031 ZJH 掩模
    vec[nIndex].strClutterFile = flat.strClutterFile;  // 20261031 ZJH 负区域
    return vec;  // 20261031 ZJH 交回写好的清单
}

// 20261031 ZJH 新增一份模板：清单原为空时先把平键收成第一份，新的一份取不重名的名字、不带参考图
QVector<TemplateItem> addTemplate(const QVector<TemplateItem>& vecItems, const TemplateItem& flat,
                                  const QVariantMap& roiDefault, const std::function<bool(const QString&)>& fnTaken) {
    QVector<TemplateItem> vec = vecItems;  // 20261031 ZJH 拷一份再改
    if (vec.isEmpty()) {                   // 20261031 ZJH 原本是单模板（清单为空）
        // 原本是单模板：先把现有这一份收进来（理由见头文件）
        TemplateItem cur = flat;           // 20261031 ZJH 以平键为底
        cur.bOn = true;                    // 20261031 ZJH 收进来的这份设为启用
        // 20261112 ZJH S3d（评审建议 5）：没名字就叫「模板」——盘上留着「模板」的版本清单时也要避开（fnTaken），不然这一份会接手别人的历史
        if (cur.strName.isEmpty()) cur.strName = uniqueName(QVector<TemplateItem>(), QCoreApplication::translate("quartz::ui::TemplateList", "模板"), fnTaken);
        vec.push_back(cur);                // 20261031 ZJH 作为第一份
    }
    TemplateItem add;                      // 20261031 ZJH 新增的那一份
    add.strName = uniqueName(vec, QCoreApplication::translate("quartz::ui::TemplateList", "模板"), fnTaken);  // 20261031 ZJH 取不重名的名字（盘上有遗留清单的名字也跳过）
    add.bOn = true;              // 20261031 ZJH 新的一份默认启用
    add.roiModel = roiDefault;   // strRefImage 刻意留空
    vec.push_back(add);          // 20261031 ZJH 追加到末尾
    return vec;                  // 20261031 ZJH 交回新清单
}

// 20261031 ZJH 主界面要改的是哪一份模板：单模板直接改平键，多模板时认出平键属于哪一份，认不出写原因
InlineTemplateTarget inlineTemplateTarget(const QString& strTemplatesJson, const TemplateItem& flat) {
    InlineTemplateTarget target;   // 缺省 = 单模板：平键就是算子读的那份
    // 20260930 ZJH 空白与空串都是单模板（与 parseTemplates 同一口径）
    if (strTemplatesJson.trimmed().isEmpty()) return target;  // 20261031 ZJH 空白或空串：单模板，直接交回
    // 20260930 ZJH 有内容就是多模板——**哪怕解析不了**。坏 JSON 当成单模板会让主界面往平键里写，
    // 而算子那边照样拿这串坏清单去校验、整个节点起不来，用户看到的是「我改了、它还是坏的」
    target.bMulti = true;
    QString strErr;   // 解析失败的原因（带位置）
    const QVector<TemplateItem> vecItems = parseTemplates(strTemplatesJson, &strErr);  // 20261031 ZJH 解析清单
    if (vecItems.isEmpty()) {  // 20261031 ZJH 清单为空或解析不了
        // 20261031 ZJH 解析不了说原因，空表说请去整理
        target.strWhyNot = strErr.isEmpty()
            ? QCoreApplication::translate("quartz::ui::TemplateList", "模板列表是空的，请在「模板设置」里整理")
            : QCoreApplication::translate("quartz::ui::TemplateList", "%1；请在「模板设置」里修好模板列表").arg(strErr);
        return target;  // 20261031 ZJH 不能在主界面改
    }
    // 20260930 ZJH 认的规则与窗口开窗时同一个（先四字段全等、再按参考图）。认不出**不猜**：
    // 猜成别的那一份，改动就写进了别人的模板，比拒绝糟得多
    target.nIndex = flatOwnerIndex(vecItems, flat);  // 20261031 ZJH 平键属于第几份
    if (target.nIndex < 0) {  // 20261031 ZJH 认不出是哪一份
        // 20261031 ZJH 说明挂了几份、认不出，请先在「模板设置」里选中
        target.strWhyNot = QCoreApplication::translate("quartz::ui::TemplateList",
                                                       "这个节点挂了 %1 份模板，认不出现在改的是哪一份——先在「模板设置」里选中要改的那份")
                               .arg(vecItems.size());
        return target;  // 20261031 ZJH 不能在主界面改
    }
    target.strName = vecItems.at(target.nIndex).strName;   // 参考图 / 掩模文件名要带它
    return target;      // 20261031 ZJH 交回目标
}

// 20261031 ZJH 把平键镜像回第 nIndex 份并得到新的清单原文，清单真的变了才交回真
bool mirrorFlatJson(const QString& strOldJson, int nIndex, const TemplateItem& flat, QString* pNewJson) {
    QString strErr;   // 解析失败的原因（这里只用来判断，不报：认目标那一步已经报过）
    const QVector<TemplateItem> vecOld = parseTemplates(strOldJson, &strErr);  // 20261031 ZJH 解析旧清单
    // 20260930 ZJH 单模板（空表）/ 解析不了 / 下标越界：一律不写。越界在 mirrorFlatInto 里也会原样返回，
    // 这里先挡住是为了语义清楚——返回假 = 调用方什么都不做
    if (vecOld.isEmpty() || !strErr.isEmpty() || nIndex < 0 || nIndex >= vecOld.size()) return false;
    const QString strOldNorm = serializeTemplates(vecOld);                               // 原文规范化（手敲的 JSON 键序 / 空白不同）
    const QString strNew = serializeTemplates(mirrorFlatInto(vecOld, nIndex, flat));   // 镜像后的规范写法
    if (strNew == strOldNorm) return false;   // 内容没变：不写，免得白白置脏、触发一次重训判定
    if (pNewJson) *pNewJson = strNew;         // 20261031 ZJH 交出新串
    return true;   // 清单确实变了，*pNewJson 是要写的新串
}

}   // namespace quartz::ui
