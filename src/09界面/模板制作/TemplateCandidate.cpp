// 20261011 ZJH Q2c-T5：模板候选。命名规则与「从不覆盖」见 TemplateCandidate.h
#include "TemplateCandidate.h"

#include "BvTemplateEdit.h"   // bvSlotFileTag（BV 按品种的文件名片段 p<品种>c<槽>）
#include "PathExpand.h"       // abi::expandEnv
#include "TemplateAccess.h"   // templateItemModelKeys（多模板那一份的键）

#include <QCoreApplication>     // 文字翻译
#include <QCryptographicHash>   // 按内容命名
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

namespace quartz::ui {

namespace {

// 20261011 ZJH recipes 下的相对路径 → 绝对路径（展开 ${环境变量}；绝对路径原样）
QString absIn(const QString& strRecipesDir, const QString& strRel) {
    const QString s = abi::expandEnv(strRel);  // 20261031 ZJH 先展开路径里的环境变量
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);  // 20261031 ZJH 绝对路径原样，相对的拼到 recipes 目录下
}
// 20261011 ZJH 统一的失败出口
bool failCand(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
    return false;              // 20261031 ZJH 统一交回假
}
// 20261011 ZJH 把训练图写到 strAbs：源文件是 png 直接拷（字节不变，省一次编码），否则编码成 png
bool writeImageFile(const CandidateImage& img, const QString& strAbs, QString* pErr) {
    // 20261031 ZJH 源文件存在且是 png：直接拷文件
    if (!img.strSourceFile.isEmpty() && QFileInfo(img.strSourceFile).suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) == 0
        && QFile::exists(img.strSourceFile)) {
        if (QFile::copy(img.strSourceFile, strAbs)) return true;   // 20261011 ZJH 拷成了
        // 20261031 ZJH 拷失败：报源与目标路径
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "拷训练图失败：%1 → %2").arg(img.strSourceFile, strAbs));
    }
    try {  // 20261031 ZJH 编码写盘可能抛 HALCON 异常
        img.hoImage.WriteImage("png", 0, strAbs.toStdString().c_str());   // 20261011 ZJH PNG 无损（第二个参数对 PNG 无意义）
        return true;             // 20261031 ZJH 写成了
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 写图失败（盘满、没权限等）
        QFile::remove(strAbs);   // 20261011 ZJH 半截文件删掉
        // 20261031 ZJH 报 HALCON 给的错误信息
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "写训练图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}
// 20261011 ZJH 把区域写到 strAbs（.hobj）
bool writeRegionFile(const HalconCpp::HRegion& ho, const QString& strAbs, QString* pErr) {
    try {  // 20261031 ZJH 写区域可能抛 HALCON 异常
        ho.WriteRegion(strAbs.toStdString().c_str());  // 20261031 ZJH 按 HALCON 区域格式写盘
        return true;  // 20261031 ZJH 写成了
    } catch (HalconCpp::HException& e) {               // 20261031 ZJH 写失败
        QFile::remove(strAbs);  // 20261031 ZJH 半截文件删掉
        // 20261031 ZJH 报 HALCON 给的错误信息
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "写区域文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}
// 20261011 ZJH BV 按内容命名：先写临时文件、按内容摘要起正式名；同名已在且内容相同 = 沿用（*pNew 假）；同名内容不同 = 报错（不覆盖）
bool writeContentNamedFile(const QString& strDirAbs, const QString& strDirRel, const QString& strStem, const QString& strSuffix,
                           const std::function<bool(const QString&)>& fnWrite, QString* pRel, bool* pNew, QString* pErr) {
    // 20261031 ZJH 临时文件名：主干加 tmp 与 8 位随机串，后缀同正式名
    const QString strTmp = strDirAbs + QLatin1Char('/') + strStem + QStringLiteral(".tmp-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)
                           + strSuffix;   // 20261011 ZJH 临时文件（后缀照正式的：HALCON 按扩展名认格式）
    if (!fnWrite(strTmp)) return false;   // 20261031 ZJH 由调用方给的写法写临时文件，失败原因它已写好
    QFile fTmp(strTmp);                   // 20261031 ZJH 读回临时文件算摘要
    if (!fTmp.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 读不回来
        QFile::remove(strTmp);              // 20261031 ZJH 删掉临时文件
        // 20261031 ZJH 报读回失败
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "读回刚写的文件失败：%1").arg(strTmp));
    }
    const QByteArray baMd5 = QCryptographicHash::hash(fTmp.readAll(), QCryptographicHash::Md5);                     // 20261031 ZJH 整个文件内容的 MD5
    fTmp.close();   // 20261011 ZJH Windows 下开着改不了名
    const QString strName = strStem + QLatin1Char('_') + QString::fromLatin1(baMd5.toHex()).left(12) + strSuffix;   // 20261011 ZJH 同导入口径 R-033
    const QString strFinal = strDirAbs + QLatin1Char('/') + strName;  // 20261031 ZJH 正式文件的绝对路径
    *pRel = strDirRel + QLatin1Char('/') + strName;                   // 20261031 ZJH 交回给方案用的相对路径
    // 20261031 ZJH 同名文件已在：比内容，相同就沿用
    if (QFile::exists(strFinal)) {
        QFile fOld(strFinal);  // 20261031 ZJH 已有的那个文件
        // 20261031 ZJH 能打开且内容 MD5 相同才算同一个
        const bool bSame = fOld.open(QIODevice::ReadOnly) && QCryptographicHash::hash(fOld.readAll(), QCryptographicHash::Md5) == baMd5;
        fOld.close();          // 20261031 ZJH 读完关掉
        QFile::remove(strTmp);  // 20261031 ZJH 临时文件用不着了
        if (!bSame) {           // 20261031 ZJH 同名却内容不同（坏文件）：报错，不覆盖
            // 20261031 ZJH 说明哪个资产文件的内容与名字不符
            return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "资产文件 %1 的内容与文件名里的摘要不符（坏文件），先查明再训").arg(strName));
        }
        *pNew = false;   // 20261011 ZJH 同内容：沿用
        return true;     // 20261031 ZJH 沿用成功
    }
    if (!QFile::rename(strTmp, strFinal)) {  // 20261031 ZJH 临时文件改成正式名，失败就报
        QFile::remove(strTmp);               // 20261031 ZJH 删掉临时文件
        // 20261031 ZJH 报改名失败
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "改名失败：%1").arg(strFinal));
    }
    *pNew = true;  // 20261031 ZJH 新写了一个文件
    return true;   // 20261031 ZJH 写成了
}
// 20261011 ZJH 读一个掩模文件（相对 recipes）；读不到返回假
bool readMask(const QString& strRecipesDir, const QString& strRel, HalconCpp::HRegion* pOut) {
    if (strRel.isEmpty()) return false;  // 20261031 ZJH 没配掩模文件
    const QString strAbs = absIn(strRecipesDir, strRel);  // 20261031 ZJH 掩模文件的绝对路径
    if (!QFile::exists(strAbs)) return false;             // 20261031 ZJH 文件不在
    try {  // 20261031 ZJH 读区域可能抛 HALCON 异常
        pOut->ReadRegion(strAbs.toStdString().c_str());   // 20261031 ZJH 从盘上读入掩模区域
        return true;  // 20261031 ZJH 读到了
    } catch (HalconCpp::HException&) {                    // 20261031 ZJH 读坏了
        return false;  // 20261031 ZJH 当作没有掩模
    }
}

}   // namespace

// 20261031 ZJH 候选标签：版本号加生成时刻
QString candidateTag(int nVersion, const QDateTime& now) {
    return QStringLiteral("v%1-%2").arg(nVersion).arg(now.toString(QStringLiteral("yyyyMMdd'T'HHmmss")));   // 20261011 ZJH v3-20261011T081500
}

// 20261031 ZJH 单模板原点：点相对训练域（模型框减掩模）重心的偏移
bool originOffset(const QVariantMap& roi, const HalconCpp::HRegion* pMask, double dRow, double dCol, double* pRowOff, double* pColOff) {
    try {  // 20261031 ZJH 生成区域可能抛 HALCON 异常
        HalconCpp::HRegion domain;  // 20261031 ZJH 训练域
        // 20261031 ZJH 先按模型框的左上与右下角生成矩形
        domain.GenRectangle1(roi.value(QStringLiteral("r1")).toDouble(), roi.value(QStringLiteral("c1")).toDouble(), roi.value(QStringLiteral("r2")).toDouble(),
                             roi.value(QStringLiteral("c2")).toDouble());
        if (pMask && pMask->IsInitialized()) domain = domain.Difference(*pMask);   // 20261011 ZJH 训练域 = 模型框 − 掩模（与 ShapeMatchTool::train 同口径）
        double dCr = 0.0, dCc = 0.0;  // 20261031 ZJH 训练域重心的行、列
        if (domain.AreaCenter(&dCr, &dCc) <= 0) return false;   // 20261011 ZJH 全挡掉了：没有重心
        if (pRowOff) *pRowOff = dRow - dCr;                     // 20261031 ZJH 行偏移 = 点行 − 重心行
        if (pColOff) *pColOff = dCol - dCc;                     // 20261031 ZJH 列偏移 = 点列 − 重心列
        return true;  // 20261031 ZJH 算成了
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 框不合法等 HALCON 异常
        return false;  // 20261031 ZJH 算不出来
    }
}

// 20261031 ZJH 造一套候选：按条目种类写新文件，并给出候选建模键（失败时删掉已写的）
bool buildCandidate(const TemplateEntry& e, const TrainKeys& keys, const QVariantMap& onlineModel, const TemplateDraft& draft, const CandidateImage& img,
                    const QString& strRecipesDir, const QString& strAssetPrefix, int nVersion, const QDateTime& now, CandidateBuild* pOut, QString* pErr) {
    CandidateBuild b;   // 20261011 ZJH 这次的产物（失败时按它删）
    const QString strDirRel = strAssetPrefix + QLatin1Char('/') + templateFileSafe(e.strStation);   // 20261011 ZJH <前缀>/<工位>
    const QString strDirAbs = absIn(strRecipesDir, strDirRel);  // 20261031 ZJH 目录的绝对路径
    QDir().mkpath(strDirAbs);                        // 20261031 ZJH 目录不在就建出来
    const auto fail = [&](const QString& strWhy) {   // 20261011 ZJH 失败：删已写的、交原因
        discardCandidate(b, strRecipesDir);          // 20261031 ZJH 删掉这次已写的文件
        return failCand(pErr, strWhy);               // 20261031 ZJH 写原因并交回假
    };
    const bool bMulti = e.nTemplate >= 0;                                       // 20261011 ZJH 多模板那一份
    QString strBase = templateFileSafe(e.strNode);                              // 20261011 ZJH 文件名起头：节点[.模板]
    if (bMulti) strBase += QLatin1Char('.') + templateFileSafe(e.strTemplate);  // 20261031 ZJH 多模板再接上模板名
    QVariantMap model = onlineModel;                                            // 20261011 ZJH 从线上那套起
    for (auto it = draft.modelParams.cbegin(); it != draft.modelParams.cend(); ++it) model.insert(it.key(), it.value());   // 20261011 ZJH 草稿里的建模键
    const QString strRefKey = bMulti ? QStringLiteral("refImage") : keys.strRefKey;  // 20261031 ZJH 参考图写到哪个键（多模板那一份固定叫 refImage）
    const QString strMaskKey = bMulti ? QStringLiteral("maskFile") : keys.strMaskKey;  // 20261031 ZJH 掩模写到哪个键（多模板那一份固定叫 maskFile）
    // 20261011 ZJH 模型框写到哪个键：多模板 / 模板类 = modelRoi；BV 几何方式 = geoRoi
    QString strRoiKey = bMulti ? QStringLiteral("modelRoi") : keys.strRoiKey;
    // 20261031 ZJH BV 节点线上是几何方式时，模型框改写到备用键
    if (e.eKind == TrainKind::BvSlot && !keys.strRoiKeyAlt.isEmpty() && onlineModel.value(QStringLiteral("mode")).toString() == QLatin1String("geometry")) {
        strRoiKey = keys.strRoiKeyAlt;  // 20261031 ZJH 改用备用的模型框键
    }
    // 20261031 ZJH BV：参考图与掩模按内容命名
    if (e.eKind == TrainKind::BvSlot) {
        // 20261011 ZJH BV：按内容命名（同一内容同一个文件；已在沿用、不算新写——别的品种可能也在用它）
        const QString strStem = strBase + (e.nProduct >= 0 ? QLatin1Char('.') + bvSlotFileTag(BvSlotRef{e.nProduct, e.nSlot}) : QString());
        bool bNew = false;  // 20261031 ZJH 参考图是不是这次新写的
        QString strRel;     // 20261031 ZJH 参考图的相对路径
        // 20261031 ZJH 写参考图（文件名按内容摘要定），失败就清理并报
        if (!writeContentNamedFile(strDirAbs, strDirRel, strStem, QStringLiteral(".ref.png"),
                                   [&img, pErr](const QString& strTmp) { return writeImageFile(img, strTmp, pErr); }, &strRel, &bNew, pErr)) {
            return fail(pErr ? *pErr : QString());  // 20261031 ZJH 失败：删已写的并报原因
        }
        if (bNew) b.lstWritten << strRel;           // 20261031 ZJH 新写的才记下，丢弃时只删它
        b.strRefRel = strRel;                       // 20261031 ZJH 记下候选参考图
        model.insert(strRefKey, strRel);            // 20261031 ZJH 参考图键指向它
        if (draft.bMaskCleared && !strMaskKey.isEmpty()) {  // 20261031 ZJH 草稿清空了掩模
            model.insert(strMaskKey, QString());            // 20261031 ZJH 掩模键置空 = 不用掩模
        } else if (draft.bMask && !strMaskKey.isEmpty()) {  // 20261031 ZJH 草稿画了新掩模：同样按内容命名写出来
            QString strMaskRel;  // 20261031 ZJH 掩模的相对路径
            bool bMaskNew = false;  // 20261031 ZJH 掩模是不是这次新写的
            // 20261031 ZJH 写掩模（文件名按内容摘要定），失败就清理并报
            if (!writeContentNamedFile(strDirAbs, strDirRel, strStem, QStringLiteral(".mask.hobj"),
                                       [&draft, pErr](const QString& strTmp) { return writeRegionFile(draft.hoMask, strTmp, pErr); }, &strMaskRel, &bMaskNew,
                                       pErr)) {
                return fail(pErr ? *pErr : QString());  // 20261031 ZJH 失败：删已写的并报原因
            }
            if (bMaskNew) b.lstWritten << strMaskRel;   // 20261031 ZJH 新写的才记下
            model.insert(strMaskKey, strMaskRel);       // 20261031 ZJH 掩模键指向它
        }
        if (draft.bRoi && !strRoiKey.isEmpty()) model.insert(strRoiKey, draft.roi);  // 20261031 ZJH 草稿改了模型框才写进去
        QVariantMap out;   // 20261011 ZJH 只留建模键（BV 原点是查找期键，不进候选）
        // 20261031 ZJH 按建模键清单挑出该留的
        for (const QString& k : keys.lstModel) {
            if (model.contains(k)) out.insert(k, model.value(k));                    // 20261031 ZJH 有这个键才留
        }
        b.model = out;  // 20261031 ZJH 候选建模键
        if (pOut) *pOut = b;  // 20261031 ZJH 交给调用方
        return true;          // 20261031 ZJH BV 候选造好
    }
    // 20261011 ZJH 模板类：带标签的新名，同名已在就报错（从不覆盖）
    b.strTag = candidateTag(nVersion, now);
    const QString strStem = strBase + QLatin1Char('.') + b.strTag;                // 20261011 ZJH 形状匹配.模板2.v3-20261011T081500
    const QString strRefRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".ref.png");  // 20261031 ZJH 参考图的相对路径（带标签）
    if (QFile::exists(absIn(strRecipesDir, strRefRel))) {  // 20261031 ZJH 同名已在：报错，从不覆盖
        // 20261031 ZJH 报候选文件已在
        return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strRefRel));
    }
    b.strRefRel = strRefRel;  // 20261031 ZJH 记下候选参考图
    // 20261031 ZJH 写参考图，失败就清理并报
    if (!writeImageFile(img, absIn(strRecipesDir, strRefRel), pErr)) return fail(pErr ? *pErr : QString());
    b.lstWritten << strRefRel;  // 20261031 ZJH 记下新写的，丢弃时删
    model.insert(strRefKey, strRefRel);  // 20261031 ZJH 参考图键指向它
    // 20261011 ZJH 模型文件：形状匹配随参考图主干名（置空）；灰度 / 形变给带标签的新名（模型落在候选主干下）。多模板那一份没有这个键
    if (!bMulti && !keys.strModelFileKey.isEmpty()) {
        if (e.strToolType == QLatin1String("ShapeMatch")) {  // 20261031 ZJH 形状匹配：模型文件跟参考图主干走
            model.insert(keys.strModelFileKey, QString());   // 20261031 ZJH 置空 = 用参考图主干名
        } else {  // 20261031 ZJH 灰度或形变匹配
            // 20261031 ZJH 灰度匹配用 ncm 扩展名，形变匹配用 dfm
            const QString strExt = e.strToolType == QLatin1String("NccMatch") ? QStringLiteral(".ncm") : QStringLiteral(".dfm");
            model.insert(keys.strModelFileKey, strDirRel + QLatin1Char('/') + strStem + strExt);  // 20261031 ZJH 模型文件给带标签的新名，落在候选主干下
        }
    }
    // 20261011 ZJH 掩模：清空置空；画了新的写带标签的新名；没改沿用
    HalconCpp::HRegion hoMaskNow;            // 20261011 ZJH 候选的掩模（算原点重心用）
    bool bHasMaskNow = false;                // 20261031 ZJH 候选有没有掩模
    if (draft.bMaskCleared && !strMaskKey.isEmpty()) {  // 20261031 ZJH 清空了掩模
        model.insert(strMaskKey, QString());            // 20261031 ZJH 掩模键置空
    } else if (draft.bMask && !strMaskKey.isEmpty()) {  // 20261031 ZJH 画了新掩模
        // 20261031 ZJH 新掩模的相对路径（带标签）
        const QString strMaskRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".mask.hobj");
        if (QFile::exists(absIn(strRecipesDir, strMaskRel))) {  // 20261031 ZJH 同名已在：报错，从不覆盖
            // 20261031 ZJH 报候选文件已在
            return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strMaskRel));
        }
        // 20261031 ZJH 写掩模，失败就清理并报
        if (!writeRegionFile(draft.hoMask, absIn(strRecipesDir, strMaskRel), pErr)) return fail(pErr ? *pErr : QString());
        b.lstWritten << strMaskRel;  // 20261031 ZJH 记下新写的
        model.insert(strMaskKey, strMaskRel);  // 20261031 ZJH 掩模键指向它
        hoMaskNow = draft.hoMask;              // 20261031 ZJH 留一份算原点用
        bHasMaskNow = true;                    // 20261031 ZJH 有掩模
    } else if (!strMaskKey.isEmpty()) {        // 20261031 ZJH 没改，但配了掩模键
        bHasMaskNow = readMask(strRecipesDir, model.value(strMaskKey).toString(), &hoMaskNow);   // 20261011 ZJH 沿用的那份
    }
    // 20261011 ZJH Q2c-T10 负区域：同掩模——清空置空；画了新的写带标签的新名（算新写，训练不过时随候选删）；没改沿用
    const QString strClutterKey = bMulti ? QStringLiteral("clutterFile") : keys.strClutterKey;
    if (draft.bClutterCleared && !strClutterKey.isEmpty()) {  // 20261031 ZJH 清空了负区域
        model.insert(strClutterKey, QString());               // 20261031 ZJH 负区域键置空
    } else if (draft.bClutter && !strClutterKey.isEmpty()) {  // 20261031 ZJH 画了新负区域
        // 20261031 ZJH 新负区域的相对路径（带标签）
        const QString strClutterRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".clutter.hobj");
        if (QFile::exists(absIn(strRecipesDir, strClutterRel))) {  // 20261031 ZJH 同名已在：报错，从不覆盖
            // 20261031 ZJH 报候选文件已在
            return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strClutterRel));
        }
        // 20261031 ZJH 写负区域，失败就清理并报
        if (!writeRegionFile(draft.hoClutter, absIn(strRecipesDir, strClutterRel), pErr)) return fail(pErr ? *pErr : QString());
        b.lstWritten << strClutterRel;  // 20261031 ZJH 记下新写的，训练不过时随候选删
        model.insert(strClutterKey, strClutterRel);  // 20261031 ZJH 负区域键指向它
    }
    if (draft.bRoi && !strRoiKey.isEmpty()) model.insert(strRoiKey, draft.roi);  // 20261031 ZJH 草稿改了模型框才写进去
    // 20261011 ZJH 原点：多模板写那一份的 origin；单模板形状匹配换算成相对训练域重心的偏移（进建模）
    if (draft.bOrigin) {
        if (bMulti) {  // 20261031 ZJH 多模板：原点写进那一份的 origin
            // 20261031 ZJH origin 是一张含 row 与 col 的表
            model.insert(QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), draft.dOriginRow}, {QStringLiteral("col"), draft.dOriginCol}});
        } else if (keys.bOrigin && !keys.bOriginLive) {  // 20261031 ZJH 单模板且原点是建模键（不是查找期键）
            double dRo = 0.0, dCo = 0.0;  // 20261031 ZJH 换算出的行、列偏移
            // 20261031 ZJH 按候选的模型框与掩模算偏移，算不出来就失败
            if (!originOffset(model.value(strRoiKey).toMap(), bHasMaskNow ? &hoMaskNow : nullptr, draft.dOriginRow, draft.dOriginCol, &dRo, &dCo)) {
                // 20261031 ZJH 报原点算不出来
                return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "原点算不出来：模型框减掉掩模之后什么都不剩"));
            }
            model.insert(QStringLiteral("originRow"), dRo);  // 20261031 ZJH 行偏移进建模键
            model.insert(QStringLiteral("originCol"), dCo);  // 20261031 ZJH 列偏移进建模键
        }
    }
    QVariantMap out;   // 20261011 ZJH 只留该留的键
    const QStringList lstKeep = bMulti ? templateItemModelKeys() : keys.lstModel;  // 20261031 ZJH 多模板留那一份的键，其余留建模键清单
    // 20261031 ZJH 按清单挑出该留的键
    for (const QString& k : lstKeep) {
        if (model.contains(k)) out.insert(k, model.value(k));                      // 20261031 ZJH 有这个键才留
    }
    b.model = out;  // 20261031 ZJH 候选建模键
    if (pOut) *pOut = b;  // 20261031 ZJH 交给调用方
    return true;          // 20261031 ZJH 候选造好
}

// 20261031 ZJH 丢弃候选：删这次新写的文件，模板类再删候选主干下派生的模型文件
void discardCandidate(const CandidateBuild& build, const QString& strRecipesDir) {
    for (const QString& strRel : build.lstWritten) QFile::remove(absIn(strRecipesDir, strRel));   // 20261011 ZJH 这次新写的
    if (build.strTag.isEmpty() || build.strRefRel.isEmpty()) return;   // 20261011 ZJH BV（按内容命名）没有候选主干：到此为止
    // 20261011 ZJH 候选主干下派生的模型文件：<…>.<标签>.* 全部删（标签每次唯一，碰不到别的版本与产线那份）
    const QFileInfo fi(absIn(strRecipesDir, build.strRefRel));
    const QString strName = fi.fileName();  // 20261031 ZJH 候选参考图的文件名
    const qsizetype nTag = strName.indexOf(QLatin1Char('.') + build.strTag + QLatin1Char('.'));  // 20261031 ZJH 标签在文件名里的位置（前后各带一个点）
    if (nTag < 0) return;                   // 20261031 ZJH 文件名里找不到标签：不删别的
    const QString strPrefix = strName.left(nTag + build.strTag.size() + 2);   // 20261011 ZJH 「形状匹配.v2-20261011T081500.」
    const QDir dir = fi.absoluteDir();      // 20261031 ZJH 候选所在目录
    // 20261031 ZJH 目录里逐个文件看
    for (const QString& f : dir.entryList(QDir::Files)) {
        if (f.startsWith(strPrefix)) QFile::remove(dir.filePath(f));          // 20261031 ZJH 带候选前缀的一律删
    }
}

}   // namespace quartz::ui
