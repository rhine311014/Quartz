// 20260920 ZJH 多模板清单的纯逻辑层实现。规则的**出处**见 TemplateList.h 的注释；
// 这里只补「为什么这么写」而不重复「是什么」。
#include "TemplateList.h"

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
const QLatin1String kOn("on");
const QLatin1String kRefImage("refImage");
const QLatin1String kModelRoi("modelRoi");
const QLatin1String kMaskFile("maskFile");
const QLatin1String kClutterFile("clutterFile");
// 20261011 ZJH Q2c-T1：第七个键——这一份的原点十字 {row, col}（算子侧 ShapeMatchParams::templateList 早就认它）
const QLatin1String kOrigin("origin");
const QLatin1String kRow("row");
const QLatin1String kCol("col");

// ROI 的四个角。与 modelRoi 参数同构，所以直接用同名键
const QLatin1String kR1("r1");
const QLatin1String kC1("c1");
const QLatin1String kR2("r2");
const QLatin1String kC2("c2");

// 20260920 ZJH HALCON 的 MatchSelector 保留词。get_generic_shape_model_result 用
// 'all' / 'best' 选"全部实例"与"最好的那个"，一份模板要是叫这两个名字之一，
// 回读标识时到底是选择器还是模板名就说不清了。拦在这里，别让它变成一句英文异常
bool isReservedName(const QString& strName) {
    const QString s = strName.trimmed().toLower();
    return s == QLatin1String("all") || s == QLatin1String("best");
}
}   // namespace

QString keyTemplates() { return QStringLiteral("templates"); }

QString assetStemOfRef(const QString& strRefImage) {
    // 20260920 ZJH 与算子侧 ShapeMatchTool::assetStemOf 逐字同一套规则：
    // 两种分隔符都认（Windows 上方案里写反斜杠路径是常事），最后一个 '.' 在最后一个分隔符**之后**
    // 才算扩展名——否则 "D:/a.b/model" 会被切成 "D:/a"
    const qsizetype nSlash = qMax(strRefImage.lastIndexOf(QLatin1Char('/')), strRefImage.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strRefImage.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return nDot > nSlash ? strRefImage.left(nDot) : strRefImage;
}

QVector<TemplateItem> parseTemplates(const QString& strJson, QString* pErr) {
    QVector<TemplateItem> vec;
    if (pErr) pErr->clear();
    const QString strRaw = strJson.trimmed();
    if (strRaw.isEmpty()) return vec;   // 空串 = 单模板模式，不是错误

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(strRaw.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError) {
        // 20260920 ZJH 把 Qt 的错误位置一起报出来：现场要是真手敲坏了一串 JSON，
        // 「第 47 个字符附近」比「JSON 格式错误」有用得多
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板列表不是合法的 JSON（%1，位置 %2）").arg(err.errorString()).arg(err.offset);
        return vec;
    }
    if (!doc.isArray()) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板列表必须是一个 JSON 数组（形如 [{...},{...}]）");
        return vec;
    }
    const QJsonArray arr = doc.array();
    vec.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        TemplateItem it;
        it.strName = o.value(kName).toString().trimmed();
        it.bOn = o.value(kOn).toBool(true);   // 缺键按启用，与算子侧同口径
        it.strRefImage = o.value(kRefImage).toString();
        const QJsonObject r = o.value(kModelRoi).toObject();
        // 20260920 ZJH 四个角逐个取而不是整体转 QVariantMap：QJsonObject::toVariantMap 会把
        // 数值一律变成 double 之外还带上**多余的键**（手敲的 JSON 里可能有注释性的字段），
        // 那些键随后会被 serialize 丢掉 —— 逐个取等于顺手做了一次规范化，round-trip 才稳
        it.roiModel = QVariantMap{{kR1, r.value(kR1).toDouble()},
                                  {kC1, r.value(kC1).toDouble()},
                                  {kR2, r.value(kR2).toDouble()},
                                  {kC2, r.value(kC2).toDouble()}};
        it.strMaskFile = o.value(kMaskFile).toString();
        it.strClutterFile = o.value(kClutterFile).toString();
        // 20261011 ZJH Q2c-T1：原点**键在才算设过**（与算子侧同口径）——(0,0) 是参考图左上角，是合法的十字位置
        if (o.contains(kOrigin)) {
            const QJsonObject g = o.value(kOrigin).toObject();   // 20261011 ZJH {row, col}
            it.bHasOrigin = true;
            it.dOriginRow = g.value(kRow).toDouble();
            it.dOriginCol = g.value(kCol).toDouble();
        }
        vec.push_back(it);
    }
    return vec;
}

QString serializeTemplates(const QVector<TemplateItem>& vecItems) {
    // 20260920 ZJH 空表 → **空串**而不是 "[]"。空串的含义是「回到单模板」（算子侧照此处理），
    // 而 "[]" 会被算子侧的校验当成「配了列表却一个都没有」而拒绝。用户把最后一份删掉时走的正是这条路
    if (vecItems.isEmpty()) return QString();
    QJsonArray arr;
    for (const TemplateItem& it : vecItems) {
        QJsonObject o;
        // 20260920 ZJH QJsonObject 序列化时按**键名字典序**输出，所以插入顺序不影响结果——
        // 稳定性不靠这里的书写顺序，靠的是「同样的条目一定插入同样的键集合」。
        // 于是可选键的处理必须是确定性的：空就**一个都不写**，绝不写成空串
        o.insert(kName, it.strName);
        o.insert(kOn, it.bOn);
        o.insert(kRefImage, it.strRefImage);
        o.insert(kModelRoi, QJsonObject{{kR1, it.roiModel.value(kR1).toDouble()},
                                        {kC1, it.roiModel.value(kC1).toDouble()},
                                        {kR2, it.roiModel.value(kR2).toDouble()},
                                        {kC2, it.roiModel.value(kC2).toDouble()}});
        if (!it.strMaskFile.isEmpty()) o.insert(kMaskFile, it.strMaskFile);
        if (!it.strClutterFile.isEmpty()) o.insert(kClutterFile, it.strClutterFile);
        // 20261011 ZJH Q2c-T1：设过原点才写（没设不写键 = 老行为：原点 = 质心 + 节点级偏移；往返逐字稳定）
        if (it.bHasOrigin) o.insert(kOrigin, QJsonObject{{kRow, it.dOriginRow}, {kCol, it.dOriginCol}});
        arr.push_back(o);
    }
    // Compact：整串要塞进一个参数值里，缩进与换行只会让属性表里那一格更难看
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

QString uniqueName(const QVector<TemplateItem>& vecItems, const QString& strBase) {
    QSet<QString> setUsed;
    for (const TemplateItem& it : vecItems) setUsed.insert(it.strName);
    if (!setUsed.contains(strBase)) return strBase;
    // 20260920 ZJH 从 2 起试。上界取 size()+2：清单里有 N 份时，N+1 个候选名里必有一个空着，
    // 死循环在界面线程上是挂死，宁可多留一个名额也不写 while(true)
    for (int i = 2; i <= vecItems.size() + 2; ++i) {
        const QString strTry = strBase + QString::number(i);
        if (!setUsed.contains(strTry)) return strTry;
    }
    return strBase + QString::number(vecItems.size() + 3);   // 理论上到不了，兜底给一个必定没用过的
}

bool validateList(const QVector<TemplateItem>& vecItems, QString* pErr) {
    if (pErr) pErr->clear();
    if (vecItems.isEmpty()) return true;   // 空表 = 回到单模板，合法
    QSet<QString> setNames;
    QSet<QString> setStems;
    for (const TemplateItem& it : vecItems) {
        if (it.strName.trimmed().isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "有一份模板没有名字：名字是查找结果里区分"
                                             "「这个实例是哪个模板匹到的」的唯一凭据，不能留空");
            return false;
        }
        if (isReservedName(it.strName)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板名「%1」是 HALCON 的保留词（all / best 用来选择匹配结果），"
                                             "请换一个名字").arg(it.strName);
            return false;
        }
        if (setNames.contains(it.strName)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板名「%1」重复了：一起查找的几份模板，名字必须两两不同"
                                             "（否则 HALCON 会当场报错）").arg(it.strName);
            return false;
        }
        setNames.insert(it.strName);
        const QString strStem = assetStemOfRef(it.strRefImage);
        if (!strStem.isEmpty() && setStems.contains(strStem)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateList", "模板「%1」与前面某一份用了同一张参考图（%2）："
                                             "两者的模型/轮廓/摘要三份资产会互相覆盖，请各自用一张单独的参考图")
                                  .arg(it.strName, it.strRefImage);
            return false;
        }
        setStems.insert(strStem);
    }
    return true;
}

namespace {
// 20260925 ZJH 模型区按**数值**比：同一个框经 JSON 往返可能一边是 805、一边是 805.0，按 QVariant 类型比会误判成两个框
bool sameRoi(const QVariantMap& a, const QVariantMap& b) {
    if (a.size() != b.size()) return false;
    for (auto it = a.constBegin(); it != a.constEnd(); ++it) {
        const auto jt = b.constFind(it.key());
        if (jt == b.constEnd()) return false;   // 键不同：不是同一个框
        bool bA = false, bB = false;
        const double dA = it.value().toDouble(&bA);
        const double dB = jt.value().toDouble(&bB);
        if (bA && bB) {
            if (dA != dB) return false;   // 都是数：按数比（JSON 往返的 double 是逐位还原的，不必容差）
        } else if (it.value().toString() != jt.value().toString()) {
            return false;                 // 有一边不是数：按字面比
        }
    }
    return true;
}
}   // namespace

int flatOwnerIndex(const QVector<TemplateItem>& vecItems, const TemplateItem& flat) {
    // 第一轮：四个编辑字段全等——常态（上次关窗时两边是一致的，镜像保证了这一点）
    for (int i = 0; i < vecItems.size(); ++i) {
        const TemplateItem& it = vecItems.at(i);
        if (it.strRefImage == flat.strRefImage && sameRoi(it.roiModel, flat.roiModel)
            && it.strMaskFile == flat.strMaskFile && it.strClutterFile == flat.strClutterFile) {
            return i;
        }
    }
    // 第二轮：按参考图认。空参考图不认——「新增」出来的几份都可以是空的，认不出唯一的一份
    if (!flat.strRefImage.isEmpty()) {
        for (int i = 0; i < vecItems.size(); ++i) {
            if (vecItems.at(i).strRefImage == flat.strRefImage) return i;
        }
    }
    return -1;   // 认不出：交给调用方按清单重载平键
}

QVector<TemplateItem> mirrorFlatInto(const QVector<TemplateItem>& vecItems, int nIndex, const TemplateItem& flat) {
    if (nIndex < 0 || nIndex >= vecItems.size()) return vecItems;   // 常态，不是异常
    QVector<TemplateItem> vec = vecItems;
    // 20260920 ZJH 只覆盖**编辑缓冲**里那四个字段。名字与勾选状态归清单自己管
    // （改名走 rename、勾选走 toggle），从平键抄过来会把它们清成空/默认
    vec[nIndex].strRefImage = flat.strRefImage;
    vec[nIndex].roiModel = flat.roiModel;
    vec[nIndex].strMaskFile = flat.strMaskFile;
    vec[nIndex].strClutterFile = flat.strClutterFile;
    return vec;
}

QVector<TemplateItem> addTemplate(const QVector<TemplateItem>& vecItems, const TemplateItem& flat,
                                  const QVariantMap& roiDefault) {
    QVector<TemplateItem> vec = vecItems;
    if (vec.isEmpty()) {
        // 原本是单模板：先把现有这一份收进来（理由见头文件）
        TemplateItem cur = flat;
        cur.bOn = true;
        if (cur.strName.isEmpty()) cur.strName = QCoreApplication::translate("quartz::ui::TemplateList", "模板");
        vec.push_back(cur);
    }
    TemplateItem add;
    add.strName = uniqueName(vec, QCoreApplication::translate("quartz::ui::TemplateList", "模板"));
    add.bOn = true;
    add.roiModel = roiDefault;   // strRefImage 刻意留空
    vec.push_back(add);
    return vec;
}

InlineTemplateTarget inlineTemplateTarget(const QString& strTemplatesJson, const TemplateItem& flat) {
    InlineTemplateTarget target;   // 缺省 = 单模板：平键就是算子读的那份
    // 20260930 ZJH 空白与空串都是单模板（与 parseTemplates 同一口径）
    if (strTemplatesJson.trimmed().isEmpty()) return target;
    // 20260930 ZJH 有内容就是多模板——**哪怕解析不了**。坏 JSON 当成单模板会让主界面往平键里写，
    // 而算子那边照样拿这串坏清单去校验、整个节点起不来，用户看到的是「我改了、它还是坏的」
    target.bMulti = true;
    QString strErr;   // 解析失败的原因（带位置）
    const QVector<TemplateItem> vecItems = parseTemplates(strTemplatesJson, &strErr);
    if (vecItems.isEmpty()) {
        target.strWhyNot = strErr.isEmpty()
            ? QCoreApplication::translate("quartz::ui::TemplateList", "模板列表是空的，请在「模板设置」里整理")
            : QCoreApplication::translate("quartz::ui::TemplateList", "%1；请在「模板设置」里修好模板列表").arg(strErr);
        return target;
    }
    // 20260930 ZJH 认的规则与窗口开窗时同一个（先四字段全等、再按参考图）。认不出**不猜**：
    // 猜成别的那一份，改动就写进了别人的模板，比拒绝糟得多
    target.nIndex = flatOwnerIndex(vecItems, flat);
    if (target.nIndex < 0) {
        target.strWhyNot = QCoreApplication::translate("quartz::ui::TemplateList",
                                                       "这个节点挂了 %1 份模板，认不出现在改的是哪一份——先在「模板设置」里选中要改的那份")
                               .arg(vecItems.size());
        return target;
    }
    target.strName = vecItems.at(target.nIndex).strName;   // 参考图 / 掩模文件名要带它
    return target;
}

bool mirrorFlatJson(const QString& strOldJson, int nIndex, const TemplateItem& flat, QString* pNewJson) {
    QString strErr;   // 解析失败的原因（这里只用来判断，不报：认目标那一步已经报过）
    const QVector<TemplateItem> vecOld = parseTemplates(strOldJson, &strErr);
    // 20260930 ZJH 单模板（空表）/ 解析不了 / 下标越界：一律不写。越界在 mirrorFlatInto 里也会原样返回，
    // 这里先挡住是为了语义清楚——返回假 = 调用方什么都不做
    if (vecOld.isEmpty() || !strErr.isEmpty() || nIndex < 0 || nIndex >= vecOld.size()) return false;
    const QString strOldNorm = serializeTemplates(vecOld);                               // 原文规范化（手敲的 JSON 键序 / 空白不同）
    const QString strNew = serializeTemplates(mirrorFlatInto(vecOld, nIndex, flat));   // 镜像后的规范写法
    if (strNew == strOldNorm) return false;   // 内容没变：不写，免得白白置脏、触发一次重训判定
    if (pNewJson) *pNewJson = strNew;
    return true;   // 清单确实变了，*pNewJson 是要写的新串
}

}   // namespace quartz::ui
