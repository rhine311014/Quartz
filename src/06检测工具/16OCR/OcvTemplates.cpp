#include "OcvTemplates.h"
#include "PathExpand.h"   // 20260930 ZJH 相对路径按配方目录解（与模板、标定、差分模型同一条规矩）
#include <QCoreApplication>   // 20260930 ZJH 报错在产生处译（裁定 P6-e）
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace quartz::tools {

namespace {
constexpr Hlong kMargin = 2;   // 字模在外接框外扩的像素：给对位的取整误差与边上的笔画过渡留一圈背景

// 20260930 ZJH 按文件路径互斥（同差分比对的 assetLockFor）：设置窗口在工位线程上示教写文件时，本地执行器的另一个实例可能正在读同一个文件
std::shared_ptr<std::mutex> fileLockFor(const QString& strPath) {
    static std::mutex s_mtxRegistry;
    static std::map<QString, std::shared_ptr<std::mutex>> s_mapLocks;
    std::lock_guard<std::mutex> guard(s_mtxRegistry);
    std::shared_ptr<std::mutex>& p = s_mapLocks[strPath];
    if (!p) p = std::make_shared<std::mutex>();
    return p;
}

// 20260930 ZJH 从 img 截左上角 (nR0, nC0)、nW × nH 的一块：整数平移 + 最近邻 = 逐像素拷贝，伸出图外的部分补 0（窗口永远与字模一样大）
HalconCpp::HImage cropWindow(const HalconCpp::HImage& img, Hlong nR0, Hlong nC0, Hlong nW, Hlong nH) {
    HalconCpp::HHomMat2D hoShift;   // 缺省构造即单位阵
    hoShift = hoShift.HomMat2dTranslate(static_cast<double>(-nR0), static_cast<double>(-nC0));   // hom_mat2d 的 x 是行
    return img.AffineTransImageSize(hoShift, "nearest_neighbor", nW, nH).FullDomain();
}

// 20260930 ZJH 四舍五入到整像素（对位窗口的左上角）：floor(x + 0.5)，负数也一致
Hlong roundPx(double d) { return static_cast<Hlong>(std::floor(d + 0.5)); }

// 20260930 ZJH 图的位深（"byte" / "uint2" …）：字模与被比的帧必须同位深，变差模型按字模的类型建
QString imageType(const HalconCpp::HImage& img) {
    return QString::fromUtf8(img.GetImageType()[0].S().Text());
}

// 20260930 ZJH 文件的缓存键：绝对路径 + 修改时间 + 大小（别的实例重新示教、覆盖了文件，键就变）
QString fileKey(const QString& strPath) {
    const QFileInfo fi(strPath);
    return fi.absoluteFilePath() + QLatin1Char('|') + QString::number(fi.lastModified().toMSecsSinceEpoch())
         + QLatin1Char('|') + QString::number(fi.size());
}
}   // namespace

QString OcvTemplates::filePath(const QString& strFile) {
    if (strFile.trimmed().isEmpty()) return QString();
    QString strPath = abi::resolveRecipePath(strFile.trimmed());
    if (!strPath.endsWith(QStringLiteral(".hobj"), Qt::CaseInsensitive)) strPath += QStringLiteral(".hobj");
    return strPath;
}

void OcvTemplates::adopt(const std::vector<HalconCpp::HImage>& vecWithDomain, const QString& strKey) {
    m_vecTpl.clear();
    m_vecCenterRow.clear();
    m_vecCenterCol.clear();
    for (const HalconCpp::HImage& tpl : vecWithDomain) {
        double dRow = 0.0, dCol = 0.0;
        tpl.GetDomain().AreaCenter(&dRow, &dCol);   // 域 = 示教那一帧的字区域：它的重心就是对位点（域是整幅时退化成字模中心）
        m_vecCenterRow.push_back(dRow);
        m_vecCenterCol.push_back(dCol);
        m_vecTpl.push_back(tpl.FullDomain());       // 比对看整个窗口：字周围多出来的墨、缺了的底都在窗口里
    }
    m_strLoadedKey = strKey;
    m_vecModel.clear();
    m_dPreparedAbs = m_dPreparedVar = -1.0;
}

bool OcvTemplates::teach(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, const QString& strFile, QString* pErr) {
    const Hlong nChars = chars.CountObj();
    if (nChars == 0) {
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "这一帧一个字也没分割出来，没法示教字模：先把分割调好（阈值、字宽高或自动分割）再示教");
        return false;
    }
    std::vector<HalconCpp::HImage> vecTpl;   // 先攒在局部：写盘失败时内存里原有的字模不动
    HalconCpp::HImage hoAll;                 // 落盘用：所有字模接成一个元组（张数、尺寸、字区域都在图里，不另存元数据）
    hoAll.GenEmptyObj();
    HalconCpp::HTuple htR1, htC1, htR2, htC2;   // 一次取全部字的外接框；元素是整数，按 .D() 取对整数元素同样安全
    chars.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    for (Hlong i = 0; i < nChars; ++i) {
        const Hlong nR0 = static_cast<Hlong>(htR1[i].D()) - kMargin;   // 外接框外扩一圈
        const Hlong nC0 = static_cast<Hlong>(htC1[i].D()) - kMargin;
        const Hlong nW = static_cast<Hlong>(htC2[i].D()) + kMargin - nC0 + 1;
        const Hlong nH = static_cast<Hlong>(htR2[i].D()) + kMargin - nR0 + 1;
        // 图 = 整个窗口的灰度；域 = 字区域挪到窗口坐标（落盘带着，重心从文件里读得回来）
        const HalconCpp::HImage tpl = cropWindow(img, nR0, nC0, nW, nH).ReduceDomain(chars.SelectObj(i + 1).MoveRegion(-nR0, -nC0));
        vecTpl.push_back(tpl);
        hoAll = hoAll.ConcatObj(tpl);
    }
    QString strKey;   // 落了盘就记下文件键：本实例下一帧不必把自己刚写的文件再读一遍
    const QString strPath = filePath(strFile);
    if (!strPath.isEmpty()) {   // 填了文件才落盘；没填只在内存里，重启就没了（与差分比对同口径）
        const QString strTmp = strPath.left(strPath.size() - 5) + QStringLiteral(".tmp.hobj");   // 先写临时文件再改名：读的一方绝不会读到写了一半的文件
        const std::shared_ptr<std::mutex> pLock = fileLockFor(QFileInfo(strPath).absoluteFilePath());
        std::lock_guard<std::mutex> guard(*pLock);
        QDir().mkpath(QFileInfo(strPath).absolutePath());
        try {
            hoAll.WriteObject(strTmp.toUtf8().constData());
        } catch (const HalconCpp::HException& e) {
            QFile::remove(strTmp);
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模写不了：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;
        }
        QFile::remove(strPath);
        if (!QFile::rename(strTmp, strPath)) {
            QFile::remove(strTmp);
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件提交不了（改名失败，可能被别的程序占着）：%1").arg(strPath);
            return false;
        }
        strKey = fileKey(strPath);
    }
    adopt(vecTpl, strKey);
    return true;
}

bool OcvTemplates::ensureLoaded(const QString& strFile, QString* pErr) {
    const QString strPath = filePath(strFile);
    if (strPath.isEmpty()) {   // 没填文件：只认内存里示教的（文件里读来的也算——换成不落盘时不必重新示教）
        if (!m_vecTpl.empty()) return true;
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模比对还没示教：把「示教字模计数」加一，下一帧就把当前分割出的字存成字模（要长期用请填「字模文件」）");
        return false;
    }
    if (!QFileInfo::exists(strPath)) {
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件不存在：%1（先示教：把「示教字模计数」加一）").arg(strPath);
        return false;
    }
    const std::shared_ptr<std::mutex> pLock = fileLockFor(QFileInfo(strPath).absoluteFilePath());
    std::lock_guard<std::mutex> guard(*pLock);
    const QString strKey = fileKey(strPath);
    if (!m_vecTpl.empty() && strKey == m_strLoadedKey) return true;   // 路径、修改时间、大小都没变：不重读
    try {
        HalconCpp::HImage hoAll;
        hoAll.ReadObject(strPath.toUtf8().constData());
        const Hlong nCount = hoAll.CountObj();
        if (nCount == 0) {
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件里一张字模也没有：%1").arg(strPath);
            return false;
        }
        std::vector<HalconCpp::HImage> vecTpl;
        for (Hlong i = 1; i <= nCount; ++i) vecTpl.push_back(hoAll.SelectObj(i));
        adopt(vecTpl, strKey);
        return true;
    } catch (const HalconCpp::HException& e) {   // 不是 HALCON 对象文件、或里面不是图：说清是哪个文件
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件读不了：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}

bool OcvTemplates::sameDepth(const HalconCpp::HImage& img, QString* pErr) const {
    if (m_vecTpl.empty()) return true;   // 没有字模就谈不上位深（ensureLoaded 那一步已经报过）
    const QString strTplType = imageType(m_vecTpl.front());
    const QString strImgType = imageType(img);
    if (strImgType == strTplType) return true;
    if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模是 %1 图示教的，这一帧是 %2：换了位深要重新示教字模").arg(strTplType, strImgType);
    return false;
}

void OcvTemplates::compare(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, double dAbsThreshold, double dVarThreshold,
                           std::vector<double>* pDiffs, HalconCpp::HRegion* pDiffRegion) {
    pDiffs->clear();
    pDiffRegion->GenEmptyRegion();
    if (m_vecTpl.empty()) return;   // 调用方先 ensureLoaded；走到这里没有字模就是没东西可比
    // 阈值变了（属性表刚调过）或字模刚换：按当前阈值重备——调阈值即时生效，不必重新示教
    if (m_vecModel.size() != m_vecTpl.size() || dAbsThreshold != m_dPreparedAbs || dVarThreshold != m_dPreparedVar) {
        std::vector<HalconCpp::HVariationModel> vecModel;
        const std::string strType = imageType(m_vecTpl.front()).toStdString();
        for (const HalconCpp::HImage& tpl : m_vecTpl) {
            HalconCpp::HVariationModel model(static_cast<Hlong>(tpl.Width()), static_cast<Hlong>(tpl.Height()), strType.c_str(), "direct");
            // 容差图 = 字模的 sobel 幅值：边上宽（对位取整剩下的半个像素在边上改的灰度都在容差里）、平处严（笔画中间、底上的点逃不掉）。
            // 不膨胀——膨胀会把细笔画整条吞进容差带（裁定 P8-d′）
            model.PrepareDirectVariationModel(tpl, tpl.SobelAmp("sum_abs", 3), dAbsThreshold, dVarThreshold);
            vecModel.push_back(model);
        }
        m_vecModel = vecModel;
        m_dPreparedAbs = dAbsThreshold;
        m_dPreparedVar = dVarThreshold;
    }
    const Hlong nN = std::min<Hlong>(chars.CountObj(), static_cast<Hlong>(m_vecTpl.size()));
    if (nN == 0) return;
    // 一次取全部字的重心：按重心对位——外接框只看最外面那几个像素，边上抖一个像素、连着字的小点就能把它挪一两个像素；
    // 重心是全部像素的平均，这两样都几乎挪不动它（亚像素），取整后的对位误差 ≤ 0.5 px，边上的容差吸收得了
    HalconCpp::HTuple htRow, htCol;
    chars.AreaCenter(&htRow, &htCol);
    for (Hlong i = 0; i < nN; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const HalconCpp::HImage& tpl = m_vecTpl[k];
        const Hlong nR0 = roundPx(htRow[i].D() - m_vecCenterRow[k]);   // 窗口左上角：让当前字的重心落在字模里字的重心上
        const Hlong nC0 = roundPx(htCol[i].D() - m_vecCenterCol[k]);
        const HalconCpp::HRegion diff = m_vecModel[k].CompareVariationModel(cropWindow(img, nR0, nC0, tpl.Width(), tpl.Height()));
        double dRow = 0.0, dCol = 0.0;
        const Hlong nArea = diff.AreaCenter(&dRow, &dCol);
        pDiffs->push_back(static_cast<double>(nArea));
        if (nArea > 0) *pDiffRegion = pDiffRegion->Union2(diff.MoveRegion(nR0, nC0));   // 回原图坐标
    }
}

}   // namespace quartz::tools
