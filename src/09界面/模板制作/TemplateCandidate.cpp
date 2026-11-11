// 20261011 ZJH Q2c-T5：模板候选。命名规则与「从不覆盖」见 TemplateCandidate.h
#include "TemplateCandidate.h"

#include "ModelBox.h"         // 20261109 ZJH R1：模型框两种存法（定位点偏移按转没转换基准）
#include "PathExpand.h"       // abi::expandEnv
#include "TemplateAccess.h"   // templateItemModelKeys（多模板那一份的键）

#include <QCoreApplication>     // 文字翻译
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>             // 20261104 ZJH P5-6b 启动清扫按修改时刻
#include <QDirIterator>          // 20261104 ZJH P5-6b 启动清扫逐个文件看
#include <QRegularExpression>    // 20261104 ZJH P5-6b 认涂抹预览的标签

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
        const abi::ModelBox box = abi::modelBoxOf(roi);   // 20261109 ZJH R1：模型框两种存法都认（老四键 = 转角 0，四个数原样）
        // 20261031 ZJH 先按模型框的左上与右下角生成矩形（20261109 ZJH R1：转框 gen_rectangle2，没转的四角原样 gen_rectangle1——同 ShapeMatchTool::train）
        HalconCpp::HRegion domain = abi::modelBoxRegion(box);
        if (pMask && pMask->IsInitialized()) domain = domain.Difference(*pMask);   // 20261011 ZJH 训练域 = 模型框 − 掩模（与 ShapeMatchTool::train 同口径）
        double dCr = 0.0, dCc = 0.0;  // 20261031 ZJH 训练域重心的行、列
        if (domain.AreaCenter(&dCr, &dCc) <= 0) return false;   // 20261011 ZJH 全挡掉了：没有重心
        // 20261109 ZJH R1：转了的框——算子把原点偏移的基准钉在框中心（不看掩模，ShapeMatchTool::train 的 dCentRow），偏移相对它算
        if (box.rotated()) { dCr = box.dRow; dCc = box.dCol; }
        if (pRowOff) *pRowOff = dRow - dCr;                     // 20261031 ZJH 行偏移 = 点行 − 重心行
        if (pColOff) *pColOff = dCol - dCc;                     // 20261031 ZJH 列偏移 = 点列 − 重心列
        return true;  // 20261031 ZJH 算成了
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 框不合法等 HALCON 异常
        return false;  // 20261031 ZJH 算不出来
    }
}

// 20261031 ZJH 造一套候选：按条目种类写新文件，并给出候选建模键（失败时删掉已写的）
bool buildCandidate(const TemplateEntry& e, const TrainKeys& keys, const QVariantMap& onlineModel, const TemplateDraft& draft, const CandidateImage& img,
                    const QString& strRecipesDir, const QString& strAssetPrefix, int nVersion, const QDateTime& now, CandidateBuild* pOut, QString* pErr,
                    const QString& strTag) {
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
    const QString strRoiKey = bMulti ? QStringLiteral("modelRoi") : keys.strRoiKey;  // 20261102 ZJH 模型框写到哪个键（多模板那一份固定叫 modelRoi）
    // 20261011 ZJH 模板类：带标签的新名，同名已在就报错（从不覆盖）
    b.strTag = strTag.isEmpty() ? candidateTag(nVersion, now) : strTag;   // 20261104 ZJH P5-6b：预览给了自己的标签就用它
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
    // 20261111 ZJH S3c（评审 N3）：多模板那一份撤掉原点——写空表（写入侧把空表当「撤掉原点」；版本快照里没有 origin 键 = 那一版没设原点）
    if (draft.bOriginCleared && !draft.bOrigin && bMulti) model.insert(QStringLiteral("origin"), QVariantMap());
    // 20261011 ZJH 原点：多模板写那一份的 origin；单模板形状匹配换算成相对训练域重心的偏移（进建模）
    if (draft.bOrigin) {
        if (bMulti) {  // 20261031 ZJH 多模板：原点写进那一份的 origin
            // 20261031 ZJH origin 是一张含 row 与 col 的表
            model.insert(QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), draft.dOriginRow}, {QStringLiteral("col"), draft.dOriginCol}});
        } else if (keys.bOrigin) {  // 20261102 ZJH 单模板且有原点可设（原点是建模键）
            double dRo = 0.0, dCo = 0.0;  // 20261031 ZJH 换算出的行、列偏移
            // 20261031 ZJH 按候选的模型框与掩模算偏移，算不出来就失败
            if (!originOffset(model.value(strRoiKey).toMap(), bHasMaskNow ? &hoMaskNow : nullptr, draft.dOriginRow, draft.dOriginCol, &dRo, &dCo)) {
                // 20261031 ZJH 报原点算不出来
                return fail(QCoreApplication::translate("quartz::ui::TemplateCandidate", "定位点算不出来：模型框减掉掩模之后什么都不剩"));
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
// 20261104 ZJH P5-6b 见头文件：预览标签只由涂抹预览起（「p」+ 序号 + 毫秒时刻），正式版本是「v」开头，不会误删
int sweepStalePreviewFiles(const QString& strRecipesDir, qint64 nOlderThanMs) {
    if (strRecipesDir.isEmpty() || !QDir(strRecipesDir).exists()) return 0;   // 20261104 ZJH 没有 recipes
    static const QRegularExpression s_re(QStringLiteral("\\.p\\d+-\\d{8}T\\d{9}\\."));   // 20261104 ZJH 预览标签
    const QDateTime dtLimit = QDateTime::currentDateTime().addMSecs(-nOlderThanMs);   // 20261104 ZJH 早于它的才删
    int nRemoved = 0;                                                                  // 20261104 ZJH 删了几个
    QDirIterator it(strRecipesDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strPath = it.next();
        const QFileInfo fi(strPath);
        if (!s_re.match(fi.fileName()).hasMatch() || fi.lastModified() > dtLimit) continue;   // 20261104 ZJH 不是预览的 / 还新
        if (QFile::remove(strPath)) ++nRemoved;
    }
    return nRemoved;
}

void discardCandidate(const CandidateBuild& build, const QString& strRecipesDir) {
    for (const QString& strRel : build.lstWritten) QFile::remove(absIn(strRecipesDir, strRel));   // 20261011 ZJH 这次新写的
    if (build.strTag.isEmpty() || build.strRefRel.isEmpty()) return;   // 20261102 ZJH 没有候选主干（空的产物）：到此为止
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
