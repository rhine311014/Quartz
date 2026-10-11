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
    const QString s = abi::expandEnv(strRel);
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);
}
// 20261011 ZJH 统一的失败出口
bool failCand(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;
    return false;
}
// 20261011 ZJH 把训练图写到 strAbs：源文件是 png 直接拷（字节不变，省一次编码），否则编码成 png
bool writeImageFile(const CandidateImage& img, const QString& strAbs, QString* pErr) {
    if (!img.strSourceFile.isEmpty() && QFileInfo(img.strSourceFile).suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) == 0
        && QFile::exists(img.strSourceFile)) {
        if (QFile::copy(img.strSourceFile, strAbs)) return true;   // 20261011 ZJH 拷成了
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "拷训练图失败：%1 → %2").arg(img.strSourceFile, strAbs));
    }
    try {
        img.hoImage.WriteImage("png", 0, strAbs.toStdString().c_str());   // 20261011 ZJH PNG 无损（第二个参数对 PNG 无意义）
        return true;
    } catch (HalconCpp::HException& e) {
        QFile::remove(strAbs);   // 20261011 ZJH 半截文件删掉
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "写训练图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}
// 20261011 ZJH 把区域写到 strAbs（.hobj）
bool writeRegionFile(const HalconCpp::HRegion& ho, const QString& strAbs, QString* pErr) {
    try {
        ho.WriteRegion(strAbs.toStdString().c_str());
        return true;
    } catch (HalconCpp::HException& e) {
        QFile::remove(strAbs);
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "写区域文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}
// 20261011 ZJH BV 按内容命名：先写临时文件、按内容摘要起正式名；同名已在且内容相同 = 沿用（*pNew 假）；同名内容不同 = 报错（不覆盖）
bool writeContentNamedFile(const QString& strDirAbs, const QString& strDirRel, const QString& strStem, const QString& strSuffix,
                           const std::function<bool(const QString&)>& fnWrite, QString* pRel, bool* pNew, QString* pErr) {
    const QString strTmp = strDirAbs + QLatin1Char('/') + strStem + QStringLiteral(".tmp-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)
                           + strSuffix;   // 20261011 ZJH 临时文件（后缀照正式的：HALCON 按扩展名认格式）
    if (!fnWrite(strTmp)) return false;
    QFile fTmp(strTmp);
    if (!fTmp.open(QIODevice::ReadOnly)) {
        QFile::remove(strTmp);
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "读回刚写的文件失败：%1").arg(strTmp));
    }
    const QByteArray baMd5 = QCryptographicHash::hash(fTmp.readAll(), QCryptographicHash::Md5);
    fTmp.close();   // 20261011 ZJH Windows 下开着改不了名
    const QString strName = strStem + QLatin1Char('_') + QString::fromLatin1(baMd5.toHex()).left(12) + strSuffix;   // 20261011 ZJH 同导入口径 R-033
    const QString strFinal = strDirAbs + QLatin1Char('/') + strName;
    *pRel = strDirRel + QLatin1Char('/') + strName;
    if (QFile::exists(strFinal)) {
        QFile fOld(strFinal);
        const bool bSame = fOld.open(QIODevice::ReadOnly) && QCryptographicHash::hash(fOld.readAll(), QCryptographicHash::Md5) == baMd5;
        fOld.close();
        QFile::remove(strTmp);
        if (!bSame) {
            return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "资产文件 %1 的内容与文件名里的摘要不符（坏文件），先查明再训").arg(strName));
        }
        *pNew = false;   // 20261011 ZJH 同内容：沿用
        return true;
    }
    if (!QFile::rename(strTmp, strFinal)) {
        QFile::remove(strTmp);
        return failCand(pErr, QCoreApplication::translate("quartz::ui::TemplateCandidate", "改名失败：%1").arg(strFinal));
    }
    *pNew = true;
    return true;
}
// 20261011 ZJH 读一个掩模文件（相对 recipes）；读不到返回假
bool readMask(const QString& strRecipesDir, const QString& strRel, HalconCpp::HRegion* pOut) {
    if (strRel.isEmpty()) return false;
    const QString strAbs = absIn(strRecipesDir, strRel);
    if (!QFile::exists(strAbs)) return false;
    try {
        pOut->ReadRegion(strAbs.toStdString().c_str());
        return true;
    } catch (HalconCpp::HException&) {
        return false;
    }
}

}   // namespace

QString candidateTag(int nVersion, const QDateTime& now) {
    return QStringLiteral("v%1-%2").arg(nVersion).arg(now.toString(QStringLiteral("yyyyMMdd'T'HHmmss")));   // 20261011 ZJH v3-20261011T081500
}

bool originOffset(const QVariantMap& roi, const HalconCpp::HRegion* pMask, double dRow, double dCol, double* pRowOff, double* pColOff) {
    try {
        HalconCpp::HRegion domain;
        domain.GenRectangle1(roi.value(QStringLiteral("r1")).toDouble(), roi.value(QStringLiteral("c1")).toDouble(), roi.value(QStringLiteral("r2")).toDouble(),
                             roi.value(QStringLiteral("c2")).toDouble());
        if (pMask && pMask->IsInitialized()) domain = domain.Difference(*pMask);   // 20261011 ZJH 训练域 = 模型框 − 掩模（与 ShapeMatchTool::train 同口径）
        double dCr = 0.0, dCc = 0.0;
        if (domain.AreaCenter(&dCr, &dCc) <= 0) return false;   // 20261011 ZJH 全挡掉了：没有重心
        if (pRowOff) *pRowOff = dRow - dCr;
        if (pColOff) *pColOff = dCol - dCc;
        return true;
    } catch (HalconCpp::HException&) {
        return false;
    }
}

bool buildCandidate(const TemplateEntry& e, const TrainKeys& keys, const QVariantMap& onlineModel, const TemplateDraft& draft, const CandidateImage& img,
                    const QString& strRecipesDir, const QString& strAssetPrefix, int nVersion, const QDateTime& now, CandidateBuild* pOut, QString* pErr) {
    CandidateBuild b;   // 20261011 ZJH 这次的产物（失败时按它删）
    const QString strDirRel = strAssetPrefix + QLatin1Char('/') + templateFileSafe(e.strStation);   // 20261011 ZJH <前缀>/<工位>
    const QString strDirAbs = absIn(strRecipesDir, strDirRel);
    QDir().mkpath(strDirAbs);
    const auto fail = [&](const QString& strWhy) {   // 20261011 ZJH 失败：删已写的、交原因
        discardCandidate(b, strRecipesDir);
        return failCand(pErr, strWhy);
    };
    const bool bMulti = e.nTemplate >= 0;                                       // 20261011 ZJH 多模板那一份
    QString strBase = templateFileSafe(e.strNode);                              // 20261011 ZJH 文件名起头：节点[.模板]
    if (bMulti) strBase += QLatin1Char('.') + templateFileSafe(e.strTemplate);
    QVariantMap model = onlineModel;                                            // 20261011 ZJH 从线上那套起
    for (auto it = draft.modelParams.cbegin(); it != draft.modelParams.cend(); ++it) model.insert(it.key(), it.value());   // 20261011 ZJH 草稿里的建模键
    const QString strRefKey = bMulti ? QStringLiteral("refImage") : keys.strRefKey;
    const QString strMaskKey = bMulti ? QStringLiteral("maskFile") : keys.strMaskKey;
    // 20261011 ZJH 模型框写到哪个键：多模板 / 模板类 = modelRoi；BV 几何方式 = geoRoi
    QString strRoiKey = bMulti ? QStringLiteral("modelRoi") : keys.strRoiKey;
    if (e.eKind == TrainKind::BvSlot && !keys.strRoiKeyAlt.isEmpty() && onlineModel.value(QStringLiteral("mode")).toString() == QLatin1String("geometry")) {
        strRoiKey = keys.strRoiKeyAlt;
    }
    if (e.eKind == TrainKind::BvSlot) {
        // 20261011 ZJH BV：按内容命名（同一内容同一个文件；已在沿用、不算新写——别的品种可能也在用它）
        const QString strStem = strBase + (e.nProduct >= 0 ? QLatin1Char('.') + bvSlotFileTag(BvSlotRef{e.nProduct, e.nSlot}) : QString());
        bool bNew = false;
        QString strRel;
        if (!writeContentNamedFile(strDirAbs, strDirRel, strStem, QStringLiteral(".ref.png"),
                                   [&img, pErr](const QString& strTmp) { return writeImageFile(img, strTmp, pErr); }, &strRel, &bNew, pErr)) {
            return fail(pErr ? *pErr : QString());
        }
        if (bNew) b.lstWritten << strRel;
        b.strRefRel = strRel;
        model.insert(strRefKey, strRel);
        if (draft.bMaskCleared && !strMaskKey.isEmpty()) {
            model.insert(strMaskKey, QString());
        } else if (draft.bMask && !strMaskKey.isEmpty()) {
            QString strMaskRel;
            bool bMaskNew = false;
            if (!writeContentNamedFile(strDirAbs, strDirRel, strStem, QStringLiteral(".mask.hobj"),
                                       [&draft, pErr](const QString& strTmp) { return writeRegionFile(draft.hoMask, strTmp, pErr); }, &strMaskRel, &bMaskNew,
                                       pErr)) {
                return fail(pErr ? *pErr : QString());
            }
            if (bMaskNew) b.lstWritten << strMaskRel;
            model.insert(strMaskKey, strMaskRel);
        }
        if (draft.bRoi && !strRoiKey.isEmpty()) model.insert(strRoiKey, draft.roi);
        QVariantMap out;   // 20261011 ZJH 只留建模键（BV 原点是查找期键，不进候选）
        for (const QString& k : keys.lstModel) {
            if (model.contains(k)) out.insert(k, model.value(k));
        }
        b.model = out;
        if (pOut) *pOut = b;
        return true;
    }
    // 20261011 ZJH 模板类：带标签的新名，同名已在就报错（从不覆盖）
    b.strTag = candidateTag(nVersion, now);
    const QString strStem = strBase + QLatin1Char('.') + b.strTag;                // 20261011 ZJH 形状匹配.模板2.v3-20261011T081500
    const QString strRefRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".ref.png");
    if (QFile::exists(absIn(strRecipesDir, strRefRel))) {
        return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strRefRel));
    }
    b.strRefRel = strRefRel;
    if (!writeImageFile(img, absIn(strRecipesDir, strRefRel), pErr)) return fail(pErr ? *pErr : QString());
    b.lstWritten << strRefRel;
    model.insert(strRefKey, strRefRel);
    // 20261011 ZJH 模型文件：形状匹配随参考图主干名（置空）；灰度 / 形变给带标签的新名（模型落在候选主干下）。多模板那一份没有这个键
    if (!bMulti && !keys.strModelFileKey.isEmpty()) {
        if (e.strToolType == QLatin1String("ShapeMatch")) {
            model.insert(keys.strModelFileKey, QString());
        } else {
            const QString strExt = e.strToolType == QLatin1String("NccMatch") ? QStringLiteral(".ncm") : QStringLiteral(".dfm");
            model.insert(keys.strModelFileKey, strDirRel + QLatin1Char('/') + strStem + strExt);
        }
    }
    // 20261011 ZJH 掩模：清空置空；画了新的写带标签的新名；没改沿用
    HalconCpp::HRegion hoMaskNow;            // 20261011 ZJH 候选的掩模（算原点重心用）
    bool bHasMaskNow = false;
    if (draft.bMaskCleared && !strMaskKey.isEmpty()) {
        model.insert(strMaskKey, QString());
    } else if (draft.bMask && !strMaskKey.isEmpty()) {
        const QString strMaskRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".mask.hobj");
        if (QFile::exists(absIn(strRecipesDir, strMaskRel))) {
            return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strMaskRel));
        }
        if (!writeRegionFile(draft.hoMask, absIn(strRecipesDir, strMaskRel), pErr)) return fail(pErr ? *pErr : QString());
        b.lstWritten << strMaskRel;
        model.insert(strMaskKey, strMaskRel);
        hoMaskNow = draft.hoMask;
        bHasMaskNow = true;
    } else if (!strMaskKey.isEmpty()) {
        bHasMaskNow = readMask(strRecipesDir, model.value(strMaskKey).toString(), &hoMaskNow);   // 20261011 ZJH 沿用的那份
    }
    // 20261011 ZJH Q2c-T10 负区域：同掩模——清空置空；画了新的写带标签的新名（算新写，训练不过时随候选删）；没改沿用
    const QString strClutterKey = bMulti ? QStringLiteral("clutterFile") : keys.strClutterKey;
    if (draft.bClutterCleared && !strClutterKey.isEmpty()) {
        model.insert(strClutterKey, QString());
    } else if (draft.bClutter && !strClutterKey.isEmpty()) {
        const QString strClutterRel = strDirRel + QLatin1Char('/') + strStem + QStringLiteral(".clutter.hobj");
        if (QFile::exists(absIn(strRecipesDir, strClutterRel))) {
            return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "候选文件已在（不覆盖）：%1").arg(strClutterRel));
        }
        if (!writeRegionFile(draft.hoClutter, absIn(strRecipesDir, strClutterRel), pErr)) return fail(pErr ? *pErr : QString());
        b.lstWritten << strClutterRel;
        model.insert(strClutterKey, strClutterRel);
    }
    if (draft.bRoi && !strRoiKey.isEmpty()) model.insert(strRoiKey, draft.roi);
    // 20261011 ZJH 原点：多模板写那一份的 origin；单模板形状匹配换算成相对训练域重心的偏移（进建模）
    if (draft.bOrigin) {
        if (bMulti) {
            model.insert(QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), draft.dOriginRow}, {QStringLiteral("col"), draft.dOriginCol}});
        } else if (keys.bOrigin && !keys.bOriginLive) {
            double dRo = 0.0, dCo = 0.0;
            if (!originOffset(model.value(strRoiKey).toMap(), bHasMaskNow ? &hoMaskNow : nullptr, draft.dOriginRow, draft.dOriginCol, &dRo, &dCo)) {
                return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "原点算不出来：模型框减掉掩模之后什么都不剩"));
            }
            model.insert(QStringLiteral("originRow"), dRo);
            model.insert(QStringLiteral("originCol"), dCo);
        }
    }
    QVariantMap out;   // 20261011 ZJH 只留该留的键
    const QStringList lstKeep = bMulti ? templateItemModelKeys() : keys.lstModel;
    for (const QString& k : lstKeep) {
        if (model.contains(k)) out.insert(k, model.value(k));
    }
    b.model = out;
    if (pOut) *pOut = b;
    return true;
}

void discardCandidate(const CandidateBuild& build, const QString& strRecipesDir) {
    for (const QString& strRel : build.lstWritten) QFile::remove(absIn(strRecipesDir, strRel));   // 20261011 ZJH 这次新写的
    if (build.strTag.isEmpty() || build.strRefRel.isEmpty()) return;   // 20261011 ZJH BV（按内容命名）没有候选主干：到此为止
    // 20261011 ZJH 候选主干下派生的模型文件：<…>.<标签>.* 全部删（标签每次唯一，碰不到别的版本与产线那份）
    const QFileInfo fi(absIn(strRecipesDir, build.strRefRel));
    const QString strName = fi.fileName();
    const qsizetype nTag = strName.indexOf(QLatin1Char('.') + build.strTag + QLatin1Char('.'));
    if (nTag < 0) return;
    const QString strPrefix = strName.left(nTag + build.strTag.size() + 2);   // 20261011 ZJH 「形状匹配.v2-20261011T081500.」
    const QDir dir = fi.absoluteDir();
    for (const QString& f : dir.entryList(QDir::Files)) {
        if (f.startsWith(strPrefix)) QFile::remove(dir.filePath(f));
    }
}

}   // namespace quartz::ui
