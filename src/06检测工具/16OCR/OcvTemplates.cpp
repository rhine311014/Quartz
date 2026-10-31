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
    static std::mutex s_mtxRegistry;  // 20261031 ZJH 保护锁表本身的锁
    static std::map<QString, std::shared_ptr<std::mutex>> s_mapLocks;  // 20261031 ZJH 文件绝对路径到它那把锁的表（进程内共享）
    std::lock_guard<std::mutex> guard(s_mtxRegistry);                  // 20261031 ZJH 查表、建锁期间持着表锁
    std::shared_ptr<std::mutex>& p = s_mapLocks[strPath];              // 20261031 ZJH 按路径取（没有就插一个空位）
    if (!p) p = std::make_shared<std::mutex>();                        // 20261031 ZJH 第一次用这个路径：建一把锁
    return p;  // 20261031 ZJH 交回这把锁（表里留一份）
}

// 20260930 ZJH 从 img 截左上角 (nR0, nC0)、nW × nH 的一块：整数平移 + 最近邻 = 逐像素拷贝，伸出图外的部分补 0（窗口永远与字模一样大）
HalconCpp::HImage cropWindow(const HalconCpp::HImage& img, Hlong nR0, Hlong nC0, Hlong nW, Hlong nH) {
    HalconCpp::HHomMat2D hoShift;   // 缺省构造即单位阵
    hoShift = hoShift.HomMat2dTranslate(static_cast<double>(-nR0), static_cast<double>(-nC0));   // hom_mat2d 的 x 是行
    return img.AffineTransImageSize(hoShift, "nearest_neighbor", nW, nH).FullDomain();           // 20261031 ZJH 最近邻搬到原点、截成 nW×nH，域放满整幅
}

// 20260930 ZJH 四舍五入到整像素（对位窗口的左上角）：floor(x + 0.5)，负数也一致
Hlong roundPx(double d) { return static_cast<Hlong>(std::floor(d + 0.5)); }

// 20260930 ZJH 图的位深（"byte" / "uint2" …）：字模与被比的帧必须同位深，变差模型按字模的类型建
QString imageType(const HalconCpp::HImage& img) {
    return QString::fromUtf8(img.GetImageType()[0].S().Text());  // 20261031 ZJH 取第一通道的像素类型名
}

// 20260930 ZJH 文件的缓存键：绝对路径 + 修改时间 + 大小（别的实例重新示教、覆盖了文件，键就变）
QString fileKey(const QString& strPath) {
    const QFileInfo fi(strPath);  // 20261031 ZJH 文件信息（路径、修改时间、大小）
    // 20261031 ZJH 绝对路径、毫秒级修改时间、字节数，用竖线连成一串
    return fi.absoluteFilePath() + QLatin1Char('|') + QString::number(fi.lastModified().toMSecsSinceEpoch())
         + QLatin1Char('|') + QString::number(fi.size());
}
}   // namespace

// 20261031 ZJH 字模文件的实际路径：没填交回空串，相对路径按配方目录解，没有 .hobj 就补上
QString OcvTemplates::filePath(const QString& strFile) {
    if (strFile.trimmed().isEmpty()) return QString();  // 20261031 ZJH 没填文件：交回空串（只在内存里）
    QString strPath = abi::resolveRecipePath(strFile.trimmed());  // 20261031 ZJH 相对路径按配方目录解成绝对路径
    // 20261031 ZJH 没带 .hobj 扩展名就补上（与 HALCON 写对象时的命名一致）
    if (!strPath.endsWith(QStringLiteral(".hobj"), Qt::CaseInsensitive)) strPath += QStringLiteral(".hobj");
    return strPath;  // 20261031 ZJH 交回补齐后的路径
}

// 20261031 ZJH 换上一套字模：记下各张里字的重心，域放满整幅，作废旧模型
void OcvTemplates::adopt(const std::vector<HalconCpp::HImage>& vecWithDomain, const QString& strKey) {
    m_vecTpl.clear();  // 20261031 ZJH 清掉旧字模图
    m_vecCenterRow.clear();  // 20261031 ZJH 清掉旧重心行
    m_vecCenterCol.clear();  // 20261031 ZJH 清掉旧重心列
    // 20261031 ZJH 逐张字模取重心、收图
    for (const HalconCpp::HImage& tpl : vecWithDomain) {
        double dRow = 0.0, dCol = 0.0;              // 20261031 ZJH 字的重心（字模坐标）
        tpl.GetDomain().AreaCenter(&dRow, &dCol);   // 域 = 示教那一帧的字区域：它的重心就是对位点（域是整幅时退化成字模中心）
        m_vecCenterRow.push_back(dRow);             // 20261031 ZJH 记下重心行
        m_vecCenterCol.push_back(dCol);             // 20261031 ZJH 记下重心列
        m_vecTpl.push_back(tpl.FullDomain());       // 比对看整个窗口：字周围多出来的墨、缺了的底都在窗口里
    }
    m_strLoadedKey = strKey;                        // 20261031 ZJH 记下这套字模的来源（文件键，空 = 只在内存里）
    m_vecModel.clear();  // 20261031 ZJH 旧的变差模型作废
    m_dPreparedAbs = m_dPreparedVar = -1.0;         // 20261031 ZJH 标成还没备模型，下次比对按当前阈值重备
}

// 20261031 ZJH 示教：每个字截一张字模（外接框外扩一圈），填了文件就先写临时文件再改名落盘，最后换上
bool OcvTemplates::teach(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, const QString& strFile, QString* pErr) {
    const Hlong nChars = chars.CountObj();  // 20261031 ZJH 字数
    // 20261031 ZJH 一个字也没有：没法示教
    if (nChars == 0) {
        // 20261031 ZJH 说明原因：先调好分割
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "这一帧一个字也没分割出来，没法示教字模：先把分割调好（阈值、字宽高或自动分割）再示教");
        return false;                        // 20261031 ZJH 示教失败，原有字模不动
    }
    std::vector<HalconCpp::HImage> vecTpl;   // 先攒在局部：写盘失败时内存里原有的字模不动
    HalconCpp::HImage hoAll;                 // 落盘用：所有字模接成一个元组（张数、尺寸、字区域都在图里，不另存元数据）
    hoAll.GenEmptyObj();                        // 20261031 ZJH 先置成零个对象，再逐张接
    HalconCpp::HTuple htR1, htC1, htR2, htC2;   // 一次取全部字的外接框；元素是整数，按 .D() 取对整数元素同样安全
    chars.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);              // 20261031 ZJH 各字外接框的左上、右下
    // 20261031 ZJH 逐个字截字模
    for (Hlong i = 0; i < nChars; ++i) {
        const Hlong nR0 = static_cast<Hlong>(htR1[i].D()) - kMargin;   // 外接框外扩一圈
        const Hlong nC0 = static_cast<Hlong>(htC1[i].D()) - kMargin;   // 20261031 ZJH 窗口左上角列，外扩一圈
        const Hlong nW = static_cast<Hlong>(htC2[i].D()) + kMargin - nC0 + 1;  // 20261031 ZJH 窗口宽（含两边外扩）
        const Hlong nH = static_cast<Hlong>(htR2[i].D()) + kMargin - nR0 + 1;  // 20261031 ZJH 窗口高（含两边外扩）
        // 图 = 整个窗口的灰度；域 = 字区域挪到窗口坐标（落盘带着，重心从文件里读得回来）
        const HalconCpp::HImage tpl = cropWindow(img, nR0, nC0, nW, nH).ReduceDomain(chars.SelectObj(i + 1).MoveRegion(-nR0, -nC0));
        vecTpl.push_back(tpl);  // 20261031 ZJH 收进局部字模表
        hoAll = hoAll.ConcatObj(tpl);  // 20261031 ZJH 接进落盘元组
    }
    QString strKey;   // 落了盘就记下文件键：本实例下一帧不必把自己刚写的文件再读一遍
    const QString strPath = filePath(strFile);  // 20261031 ZJH 字模文件的实际路径（空 = 不落盘）
    if (!strPath.isEmpty()) {   // 填了文件才落盘；没填只在内存里，重启就没了（与差分比对同口径）
        const QString strTmp = strPath.left(strPath.size() - 5) + QStringLiteral(".tmp.hobj");   // 先写临时文件再改名：读的一方绝不会读到写了一半的文件
        // 20261031 ZJH 按目标文件的绝对路径取锁
        const std::shared_ptr<std::mutex> pLock = fileLockFor(QFileInfo(strPath).absoluteFilePath());
        std::lock_guard<std::mutex> guard(*pLock);  // 20261031 ZJH 写临时文件到改名提交全程持锁
        QDir().mkpath(QFileInfo(strPath).absolutePath());  // 20261031 ZJH 目录不在就建
        try {  // 20261031 ZJH 写对象失败要清临时文件
            hoAll.WriteObject(strTmp.toUtf8().constData());  // 20261031 ZJH 所有字模写进临时文件
        } catch (const HalconCpp::HException& e) {           // 20261031 ZJH 写不了
            QFile::remove(strTmp);  // 20261031 ZJH 删掉写了一半的临时文件
            // 20261031 ZJH 说明原因：路径与 HALCON 原文
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模写不了：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;           // 20261031 ZJH 示教失败，原有字模不动
        }
        QFile::remove(strPath);     // 20261031 ZJH 删掉旧文件，给改名腾出名字
        // 20261031 ZJH 临时文件改成正式名，失败就清掉临时文件
        if (!QFile::rename(strTmp, strPath)) {
            QFile::remove(strTmp);  // 20261031 ZJH 删掉临时文件
            // 20261031 ZJH 说明原因：改名失败
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件提交不了（改名失败，可能被别的程序占着）：%1").arg(strPath);
            return false;           // 20261031 ZJH 示教失败，原有字模不动
        }
        strKey = fileKey(strPath);  // 20261031 ZJH 落盘成功：记下文件键
    }
    adopt(vecTpl, strKey);          // 20261031 ZJH 换上新字模
    return true;                    // 20261031 ZJH 示教成功
}

// 20261031 ZJH 装载字模：没填文件只认内存里的，填了就按文件键缓存读文件
bool OcvTemplates::ensureLoaded(const QString& strFile, QString* pErr) {
    const QString strPath = filePath(strFile);  // 20261031 ZJH 字模文件的实际路径
    if (strPath.isEmpty()) {   // 没填文件：只认内存里示教的（文件里读来的也算——换成不落盘时不必重新示教）
        if (!m_vecTpl.empty()) return true;     // 20261031 ZJH 内存里有字模就能用
        // 20261031 ZJH 说明原因：还没示教
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模比对还没示教：把「示教字模计数」加一，下一帧就把当前分割出的字存成字模（要长期用请填「字模文件」）");
        return false;          // 20261031 ZJH 没有可用的字模
    }
    // 20261031 ZJH 填了文件但文件不在
    if (!QFileInfo::exists(strPath)) {
        // 20261031 ZJH 说明原因：文件不存在，先示教
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件不存在：%1（先示教：把「示教字模计数」加一）").arg(strPath);
        return false;  // 20261031 ZJH 没有可用的字模
    }
    // 20261031 ZJH 按文件绝对路径取锁，与示教写盘互斥
    const std::shared_ptr<std::mutex> pLock = fileLockFor(QFileInfo(strPath).absoluteFilePath());
    std::lock_guard<std::mutex> guard(*pLock);                        // 20261031 ZJH 读文件全程持锁
    const QString strKey = fileKey(strPath);  // 20261031 ZJH 当前文件的缓存键
    if (!m_vecTpl.empty() && strKey == m_strLoadedKey) return true;   // 路径、修改时间、大小都没变：不重读
    try {  // 20261031 ZJH 读对象失败转成说明
        HalconCpp::HImage hoAll;              // 20261031 ZJH 装载用的图元组
        hoAll.ReadObject(strPath.toUtf8().constData());               // 20261031 ZJH 读出全部字模
        const Hlong nCount = hoAll.CountObj();                        // 20261031 ZJH 字模张数
        // 20261031 ZJH 文件里一张也没有
        if (nCount == 0) {
            // 20261031 ZJH 说明原因
            if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件里一张字模也没有：%1").arg(strPath);
            return false;  // 20261031 ZJH 没有可用的字模
        }
        std::vector<HalconCpp::HImage> vecTpl;  // 20261031 ZJH 逐张拆开的字模
        // 20261031 ZJH 逐张取出（HALCON 对象下标从 1 起）
        for (Hlong i = 1; i <= nCount; ++i) vecTpl.push_back(hoAll.SelectObj(i));
        adopt(vecTpl, strKey);                  // 20261031 ZJH 换上读到的字模，并记下文件键
        return true;  // 20261031 ZJH 装载成功
    } catch (const HalconCpp::HException& e) {   // 不是 HALCON 对象文件、或里面不是图：说清是哪个文件
        // 20261031 ZJH 说明原因：哪个文件、HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模文件读不了：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 没有可用的字模
    }
}

// 20261031 ZJH 核位深：这一帧与字模的像素类型要相同
bool OcvTemplates::sameDepth(const HalconCpp::HImage& img, QString* pErr) const {
    if (m_vecTpl.empty()) return true;   // 没有字模就谈不上位深（ensureLoaded 那一步已经报过）
    const QString strTplType = imageType(m_vecTpl.front());  // 20261031 ZJH 字模的像素类型
    const QString strImgType = imageType(img);               // 20261031 ZJH 这一帧的像素类型
    if (strImgType == strTplType) return true;               // 20261031 ZJH 相同：可以比
    // 20261031 ZJH 不同：说明要重新示教
    if (pErr) *pErr = QCoreApplication::translate("OcvTemplates", "字模是 %1 图示教的，这一帧是 %2：换了位深要重新示教字模").arg(strTplType, strImgType);
    return false;  // 20261031 ZJH 位深不同，不能比
}

// 20261031 ZJH 逐字比对：阈值变了先重备模型，按重心对位截窗口，出每字差异面积与并起来的差异区域
void OcvTemplates::compare(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, double dAbsThreshold, double dVarThreshold,
                           std::vector<double>* pDiffs, HalconCpp::HRegion* pDiffRegion) {
    pDiffs->clear();                // 20261031 ZJH 清掉上次的逐字差异
    pDiffRegion->GenEmptyRegion();  // 20261031 ZJH 差异区域置成空区域
    if (m_vecTpl.empty()) return;   // 调用方先 ensureLoaded；走到这里没有字模就是没东西可比
    // 阈值变了（属性表刚调过）或字模刚换：按当前阈值重备——调阈值即时生效，不必重新示教
    if (m_vecModel.size() != m_vecTpl.size() || dAbsThreshold != m_dPreparedAbs || dVarThreshold != m_dPreparedVar) {
        std::vector<HalconCpp::HVariationModel> vecModel;  // 20261031 ZJH 新一套变差模型
        const std::string strType = imageType(m_vecTpl.front()).toStdString();  // 20261031 ZJH 模型按字模的像素类型建
        // 20261031 ZJH 每张字模一个模型
        for (const HalconCpp::HImage& tpl : m_vecTpl) {
            // 20261031 ZJH 字模大小、像素类型，direct 模式（直接给容差图）
            HalconCpp::HVariationModel model(static_cast<Hlong>(tpl.Width()), static_cast<Hlong>(tpl.Height()), strType.c_str(), "direct");
            // 容差图 = 字模的 sobel 幅值：边上宽（对位取整剩下的半个像素在边上改的灰度都在容差里）、平处严（笔画中间、底上的点逃不掉）。
            // 不膨胀——膨胀会把细笔画整条吞进容差带（裁定 P8-d′）
            model.PrepareDirectVariationModel(tpl, tpl.SobelAmp("sum_abs", 3), dAbsThreshold, dVarThreshold);
            vecModel.push_back(model);  // 20261031 ZJH 收进新模型表
        }
        m_vecModel = vecModel;          // 20261031 ZJH 换上新模型
        m_dPreparedAbs = dAbsThreshold;  // 20261031 ZJH 记下备模型用的灰度容差
        m_dPreparedVar = dVarThreshold;  // 20261031 ZJH 记下备模型用的边缘倍数
    }
    // 20261031 ZJH 逐字比的个数：字数与字模数取小
    const Hlong nN = std::min<Hlong>(chars.CountObj(), static_cast<Hlong>(m_vecTpl.size()));
    if (nN == 0) return;                 // 20261031 ZJH 没有可比的：直接返回
    // 一次取全部字的重心：按重心对位——外接框只看最外面那几个像素，边上抖一个像素、连着字的小点就能把它挪一两个像素；
    // 重心是全部像素的平均，这两样都几乎挪不动它（亚像素），取整后的对位误差 ≤ 0.5 px，边上的容差吸收得了
    HalconCpp::HTuple htRow, htCol;
    chars.AreaCenter(&htRow, &htCol);  // 20261031 ZJH 各字重心
    // 20261031 ZJH 逐字对位比对
    for (Hlong i = 0; i < nN; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);             // 20261031 ZJH 容器下标
        const HalconCpp::HImage& tpl = m_vecTpl[k];                    // 20261031 ZJH 第 i 张字模
        const Hlong nR0 = roundPx(htRow[i].D() - m_vecCenterRow[k]);   // 窗口左上角：让当前字的重心落在字模里字的重心上
        const Hlong nC0 = roundPx(htCol[i].D() - m_vecCenterCol[k]);   // 20261031 ZJH 窗口左上角列（同上，按重心对位）
        // 20261031 ZJH 截与字模一样大的窗口，比出差异区域（窗口坐标）
        const HalconCpp::HRegion diff = m_vecModel[k].CompareVariationModel(cropWindow(img, nR0, nC0, tpl.Width(), tpl.Height()));
        double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 差异区域重心（不用）
        const Hlong nArea = diff.AreaCenter(&dRow, &dCol);             // 20261031 ZJH 差异面积（像素）
        pDiffs->push_back(static_cast<double>(nArea));                 // 20261031 ZJH 记下这个字的差异面积
        if (nArea > 0) *pDiffRegion = pDiffRegion->Union2(diff.MoveRegion(nR0, nC0));   // 回原图坐标
    }
}

}   // namespace quartz::tools
