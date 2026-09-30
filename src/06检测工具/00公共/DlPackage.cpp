// 20260930 ZJH P7a：深度学习节点共用底座的实现（头注见 DlPackage.h；设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）
#include "DlPackage.h"

#include <QCoreApplication>   // 报错在产生处译（裁定 P6-e）
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "Logger.h"       // 载入模型、显卡对不上只记日志（裁定 P7-d）
#include "PathExpand.h"   // 相对路径按配方目录解
#include <algorithm>
#include <cmath>

namespace quartz::tools::dl {

namespace {
// 20260930 ZJH HALCON 异常 → 一句人话（错误号 + HALCON 自己的英文说明）
QString halconText(const HalconCpp::HException& e) {
    return QStringLiteral("HALCON #%1: %2").arg(static_cast<int>(e.ErrorCode())).arg(QString::fromUtf8(e.ErrorMessage().Text()));
}
}   // namespace

DlKind kindOf(const QString& strKind) {
    if (strKind == QLatin1String("classify")) return DlKind::Classify;   // 分类
    if (strKind == QLatin1String("detect")) return DlKind::Detect;       // 检测（目前只有 ONNX 包）
    if (strKind == QLatin1String("segment")) return DlKind::Segment;     // 语义分割（实例分割也记成 segment，见姊妹项目 ModelPackage.cpp:14）
    if (strKind == QLatin1String("anomaly")) return DlKind::Anomaly;     // 异常检测
    return DlKind::Unknown;                                              // 认不出
}

QString kindText(DlKind kind) {
    switch (kind) {
    case DlKind::Classify: return QCoreApplication::translate("DlPackage", "分类");
    case DlKind::Detect:   return QCoreApplication::translate("DlPackage", "检测");
    case DlKind::Segment:  return QCoreApplication::translate("DlPackage", "分割");
    case DlKind::Anomaly:  return QCoreApplication::translate("DlPackage", "异常检测");
    case DlKind::Unknown:  break;
    }
    return QCoreApplication::translate("DlPackage", "未知");   // 认不出的种类
}

bool readManifest(const QString& strDir, DlManifest* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (!pOut) return fail(QCoreApplication::translate("DlPackage", "输出指针为空"));
    if (strDir.trimmed().isEmpty()) return fail(QCoreApplication::translate("DlPackage", "还没选模型交付包目录"));
    const QString strPath = strDir + QStringLiteral("/manifest.json");   // 清单固定叫这个名字（姊妹项目 ModelPackage.cpp）
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return fail(QCoreApplication::translate("DlPackage", "打不开交付包清单：%1（选的是不是姊妹项目导出的包目录？）").arg(strPath));
    QJsonParseError jerr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &jerr);
    if (!doc.isObject()) return fail(QCoreApplication::translate("DlPackage", "交付包清单不是合法的 JSON 对象：%1（%2）").arg(strPath, jerr.errorString()));
    const QJsonObject o = doc.object();

    DlManifest m;
    m.strDir = QFileInfo(strDir).absoluteFilePath();
    // 格式版本：只认 "1"（姊妹项目 qdl_version；是包格式的版本，不是模型版本）
    const QString strVer = o.value(QStringLiteral("qdl_version")).toString();
    if (strVer != QLatin1String("1")) return fail(QCoreApplication::translate("DlPackage", "交付包格式版本「%1」本机不认（只认 1）——请用匹配的姊妹项目版本重新导出").arg(strVer));
    m.strName = o.value(QStringLiteral("name")).toString();
    m.strKind = o.value(QStringLiteral("kind")).toString();
    m.kind = kindOf(m.strKind);
    if (m.kind == DlKind::Unknown) return fail(QCoreApplication::translate("DlPackage", "交付包的模型种类「%1」本机不认").arg(m.strKind));
    m.strFormat = o.value(QStringLiteral("format")).toString();
    if (m.strFormat == QLatin1String("onnx")) {
        return fail(QCoreApplication::translate("DlPackage", "这是 ONNX 包（PyTorch 训的）——这一轮只接 .hdl 包，ONNX 留到 M10；请导出 HALCON 训练的包"));
    }
    if (m.strFormat != QLatin1String("hdl")) return fail(QCoreApplication::translate("DlPackage", "交付包的权重格式「%1」本机不认（只认 hdl）").arg(m.strFormat));
    m.strWeightFile = o.value(QStringLiteral("weight_file")).toString();
    if (m.strWeightFile.isEmpty() || !QFileInfo::exists(m.weightPath())) {
        return fail(QCoreApplication::translate("DlPackage", "交付包里没有权重文件「%1」").arg(m.strWeightFile));
    }
    m.strPrecision = o.value(QStringLiteral("precision")).toString(QStringLiteral("float32"));
    for (const QJsonValue& v : o.value(QStringLiteral("class_names")).toArray()) m.lstClassNames << v.toString();
    if (m.lstClassNames.isEmpty()) return fail(QCoreApplication::translate("DlPackage", "交付包清单里没有类别名（class_names）"));
    m.nWidth = o.value(QStringLiteral("input_width")).toInt();
    m.nHeight = o.value(QStringLiteral("input_height")).toInt();
    m.nChannels = o.value(QStringLiteral("input_channels")).toInt();
    if (m.nWidth <= 0 || m.nHeight <= 0) return fail(QCoreApplication::translate("DlPackage", "交付包的输入尺寸不合理：%1 × %2").arg(m.nWidth).arg(m.nHeight));
    if (m.nChannels != 1 && m.nChannels != 3) return fail(QCoreApplication::translate("DlPackage", "交付包的输入通道数 %1 本机不认（只认 1 或 3）").arg(m.nChannels));
    m.dRangeMin = o.value(QStringLiteral("range_min")).toDouble();
    m.dRangeMax = o.value(QStringLiteral("range_max")).toDouble();
    if (m.dRangeMax <= m.dRangeMin) return fail(QCoreApplication::translate("DlPackage", "交付包的归一化值域不合理：%1 ~ %2").arg(m.dRangeMin).arg(m.dRangeMax));
    m.strPreprocess = o.value(QStringLiteral("preprocess")).toString();
    if (!m.strPreprocess.isEmpty()) {   // .hdl 包为空 = 直接拉伸；非空的写法本机不猜（裁定 P7-c）
        return fail(QCoreApplication::translate("DlPackage", "这个包要的预处理「%1」本机不认（本机只做直接拉伸）").arg(m.strPreprocess));
    }
    if (o.contains(QStringLiteral("anomaly_threshold"))) {   // 可选：异常检测包的判定线
        m.bHasAnomalyThreshold = true;
        m.dAnomalyThreshold = o.value(QStringLiteral("anomaly_threshold")).toDouble();
        m.strAnomalyNote = o.value(QStringLiteral("anomaly_note")).toString();
    }
    m.nVramInferMib = o.value(QStringLiteral("vram_infer_mib")).toInt();
    const QJsonObject env = o.value(QStringLiteral("build_environment")).toObject();
    m.strDeviceName = env.value(QStringLiteral("device_name")).toString();
    m.strTensorRtVersion = env.value(QStringLiteral("tensorrt_version")).toString();
    *pOut = m;
    return true;   // 可以用
}

bool preprocess(const HalconCpp::HObject& hoSrc, const DlManifest& m, HalconCpp::HObject* pOut, QString* pErr) {
    using namespace HalconCpp;
    try {
        HTuple htChannels;
        CountChannels(hoSrc, &htChannels);   // 输入图几个通道
        const int nSrcCh = htChannels.I();
        HObject hoImg = hoSrc;
        // 通道对齐：灰度喂三通道模型复制三份；三通道喂单通道模型转灰度（与姊妹项目逐字同）
        if (m.nChannels == 3 && nSrcCh == 1) {
            HObject hoRgb;
            Compose3(hoImg, hoImg, hoImg, &hoRgb);
            hoImg = hoRgb;
        } else if (m.nChannels == 1 && nSrcCh == 3) {
            HObject hoGray;
            Rgb1ToGray(hoImg, &hoGray);
            hoImg = hoGray;
        } else if (nSrcCh != m.nChannels) {   // 其它组合（比如 4 通道）姊妹项目也不处理：说清楚，不猜
            if (pErr) *pErr = QCoreApplication::translate("DlPackage", "图是 %1 通道，模型要 %2 通道——对不上").arg(nSrcCh).arg(m.nChannels);
            return false;
        }
        // 直接拉伸到模型输入尺寸（改变长宽比；姊妹项目训练就是这么拉的）
        HObject hoZoomed;
        ZoomImageSize(hoImg, &hoZoomed, m.nWidth, m.nHeight, "constant");
        // 转 real 再按值域线性映射：byte 的 0~255 → min~max；16 位图照同一公式（不先压 8 位：训练就是这么喂的）
        HObject hoReal;
        ConvertImageType(hoZoomed, &hoReal, "real");
        const double dMult = (m.dRangeMax - m.dRangeMin) / 255.0;   // 缩放系数
        ScaleImage(hoReal, pOut, dMult, m.dRangeMin);
        return true;   // 预处理完成
    } catch (const HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "预处理失败：%1").arg(halconText(e));
        return false;
    }
}

bool DlModelCache::ensure(const DlManifest& m, DlDevice dev, QString* pErr) {
    using namespace HalconCpp;
    const QString strPath = m.weightPath();
    // 缓存键：权重路径 + 修改时间 + 设备参数（换了包、同目录里重新导出、换了设备才重载）
    const QString strKey = strPath + QLatin1Char('|') + QString::number(QFileInfo(strPath).lastModified().toMSecsSinceEpoch())
                         + QLatin1Char('|') + QString::number(static_cast<int>(dev));
    if (m_bLoaded && strKey == m_strKey) return true;   // 没变：不重载
    m_bLoaded = false;
    try {
        // 先定设备、查 TensorRT 包的限制，再读模型（大模型读一次要几百毫秒到几秒，注定跑不了的别白读）
        HTuple hvDevice;        // 选中的设备句柄
        bool bUseGpu = false;   // 用的是 GPU（普通 GPU 或 TensorRT 加速器）
        if (m.needsGpu()) {
            // 20260930 ZJH TensorRT 优化过的包（裁定 P7-d）：姊妹项目是在 AI² 的 TensorRT 加速器设备上优化的（Exporter.cpp:683），推理也得用它——
            // 设普通 GPU 设备（runtime = gpu）报 #7742「Runtime unsupported」，读进来不设设备也一样（09-30 验收查出，三个 TensorRT 包都是）
            if (dev == DlDevice::Cpu) {
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是 TensorRT 优化过的（精度 %1），只能在 GPU 上跑——设备改成「自动」或「GPU」").arg(m.strPrecision);
                return false;
            }
            HTuple hvTrt;
            try {
                QueryAvailableDlDevices(HTuple("ai_accelerator_interface"), HTuple("tensorrt"), &hvTrt);
            } catch (const HalconCpp::HException&) {
                hvTrt = HTuple();   // 没装 AI² 的 TensorRT 插件：按认不到处理，下面说清楚
            }
            if (hvTrt.Length() == 0) {
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是 TensorRT 优化过的（精度 %1），要用 TensorRT 加速器跑，本机认不到（没有 GPU，或 HALCON 的 AI² TensorRT 插件没装）——在姊妹项目里导出 float32 包").arg(m.strPrecision);
                return false;
            }
            hvDevice = hvTrt[0];
            bUseGpu = true;
        } else {
            HTuple hvGpus;
            QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);   // 本机能用的 GPU
            const bool bHasGpu = hvGpus.Length() > 0;
            if (dev == DlDevice::Gpu && !bHasGpu) {
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "选了 GPU，但本机没有可用的 GPU（深度学习运行时认不到）");
                return false;
            }
            bUseGpu = dev == DlDevice::Gpu || (dev == DlDevice::Auto && bHasGpu);   // 自动：有 GPU 用 GPU（裁定 P7-d）
            if (bUseGpu) {
                hvDevice = hvGpus[0];
            } else {
                HTuple hvCpus;
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);
                if (hvCpus.Length() == 0) {
                    if (pErr) *pErr = QCoreApplication::translate("DlPackage", "本机的深度学习运行时认不到 CPU 设备（HALCON 深度学习库没装全？）");
                    return false;
                }
                hvDevice = hvCpus[0];
            }
        }
        HTuple hvModel;
        ReadDlModel(HTuple(strPath.toUtf8().constData()), &hvModel);   // HALCON 26 的 C++ 接口按 UTF-8 解析路径（中文目录）
        SetDlModelParam(hvModel, HTuple("device"), hvDevice);
        // TensorRT 转过的模型不能设 batch_size（HALCON #7916）；其余按一张一张推
        if (!m.needsGpu()) SetDlModelParam(hvModel, HTuple("batch_size"), HTuple(1));
        HTuple htName;
        GetDlDeviceParam(hvDevice, HTuple("name"), &htName);   // 设备名：给节点说明看
        // 设备说明：TensorRT 包标出来（节拍差一个量级，现场要看得出用的是哪条路）
        m_strDeviceText = (m.needsGpu() ? QStringLiteral("GPU (TensorRT): ") : bUseGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: "))
                        + QString::fromUtf8(htName.S().Text());
        // 类别号：下标 = 输出通道 = 清单类别名的下标；异常检测模型没有这个参数（#1302），留空
        QVector<Hlong> vecIds;
        try {
            HTuple htIds;
            GetDlModelParam(hvModel, HTuple("class_ids"), &htIds);
            for (Hlong i = 0; i < htIds.Length(); ++i) vecIds.push_back(htIds[i].L());
        } catch (const HalconCpp::HException&) {}
        // 包是在哪张卡上转的与本机不同：只记日志、照试（姊妹项目 checkCompatibility 同口径，裁定 P7-d）
        const QString strGpuName = QString::fromUtf8(htName.S().Text());
        if (bUseGpu && !m.strDeviceName.isEmpty() && m.strDeviceName != strGpuName) {
            QZ_LOGW("DlPackage", QStringLiteral("交付包「%1」是在「%2」上转的，本机是「%3」：照试（TensorRT 包换卡可能跑不了）").arg(m.strName, m.strDeviceName, strGpuName));
        }
        QZ_LOGI("DlPackage", QStringLiteral("载入模型「%1」：%2，精度 %3，推理显存约 %4 MiB（0 = 包里没测）").arg(m.strName, m_strDeviceText, m.strPrecision).arg(m.nVramInferMib));
        if (m.bHasAnomalyThreshold) {   // 异常阈值怎么定的：姊妹项目写的人话（分数重叠之类的警告就在这里），节点上只显示数
            QZ_LOGI("DlPackage", QStringLiteral("交付包「%1」的异常阈值 %2：%3").arg(m.strName).arg(m.dAnomalyThreshold, 0, 'g', 8).arg(m.strAnomalyNote));
        }
        m_vecClassIds = vecIds;
        m_hvModel = hvModel;
        m_strKey = strKey;
        m_bLoaded = true;
        ++m_nLoads;
        return true;   // 载好了
    } catch (const HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "载入模型失败：%1").arg(halconText(e));
        return false;
    }
}

bool DlModelCache::apply(const HalconCpp::HObject& hoPreprocessed, HalconCpp::HTuple* pResult, QString* pErr) {
    using namespace HalconCpp;
    if (!m_bLoaded) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "模型还没载入");
        return false;
    }
    try {
        HTuple hvSample;
        CreateDict(&hvSample);                                  // 样本只有 image（与姊妹项目同：HalconSample.cpp 的样本也只放 image）
        SetDictObject(hoPreprocessed, hvSample, HTuple("image"));
        HTuple hvResults;
        ApplyDlModel(m_hvModel, hvSample, HTuple(), &hvResults);   // batch 1
        if (hvResults.Length() < 1) {
            if (pErr) *pErr = QCoreApplication::translate("DlPackage", "推理没有结果");
            return false;
        }
        *pResult = HTuple(hvResults[0]);   // 这一张的结果字典
        return true;
    } catch (const HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "推理失败：%1").arg(halconText(e));
        return false;
    }
}

bool wholeImage(const HalconCpp::HObject& hoSrc, DlCrop* pOut, QString* pErr) {
    using namespace HalconCpp;
    try {
        HTuple htW, htH;
        GetImageSize(hoSrc, &htW, &htH);
        HObject hoFull;
        FullDomain(hoSrc, &hoFull);   // 不拷像素，只把定义域补满
        pOut->hoImage = hoFull;
        pOut->nWidth = htW.I();
        pOut->nHeight = htH.I();
        pOut->bWhole = true;
        pOut->hvToImage = HTuple();
        return true;
    } catch (const HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "取输入图失败：%1").arg(halconText(e));
        return false;
    }
}

bool cropRect1(const HalconCpp::HObject& hoSrc, double dR1, double dC1, double dR2, double dC2,
               const HalconCpp::HHomMat2D& hoBase, DlCrop* pOut, QString* pErr) {
    using namespace HalconCpp;
    // 取整：框是界面上画的，亚像素没有意义；整数框 + 单位基准 = 逐像素拷贝（不插值、不糊）
    const Hlong nR1 = std::llround(std::min(dR1, dR2)), nR2 = std::llround(std::max(dR1, dR2));
    const Hlong nC1 = std::llround(std::min(dC1, dC2)), nC2 = std::llround(std::max(dC1, dC2));
    const Hlong nW = nC2 - nC1 + 1, nH = nR2 - nR1 + 1;   // 含两端（与 gen_rectangle1 同口径）
    try {
        // 当前图 → 裁剪图：先过基准的逆回到标准件坐标，再把框的左上角挪到原点（hom_mat2d 的 x 是行）
        HTuple hvInv, hvFwd, hvBack;
        HomMat2dInvert(hoBase.ConvertToTuple(), &hvInv);
        HomMat2dTranslate(hvInv, HTuple(-nR1), HTuple(-nC1), &hvFwd);
        HomMat2dInvert(hvFwd, &hvBack);   // 裁剪图 → 当前图：结果区域回原图用
        HObject hoWarped, hoFull;
        AffineTransImageSize(hoSrc, &hoWarped, hvFwd, "bilinear", HTuple(nW), HTuple(nH));
        FullDomain(hoWarped, &hoFull);   // 伸出图外的部分在定义域外、值是 0；模型要整张图，定义域补满
        pOut->hoImage = hoFull;
        pOut->nWidth = static_cast<int>(nW);
        pOut->nHeight = static_cast<int>(nH);
        pOut->bWhole = false;
        pOut->hvToImage = hvBack;
        return true;
    } catch (const HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "裁检测框失败：%1").arg(halconText(e));
        return false;
    }
}

HalconCpp::HObject regionToImage(const HalconCpp::HObject& hoRegion, const DlManifest& m, const DlCrop& crop) {
    using namespace HalconCpp;
    HObject hoZoomed;
    // 先按拉伸比缩回裁剪图大小（zoom_region 以原点为中心缩放：宽按列、高按行）
    ZoomRegion(hoRegion, &hoZoomed, static_cast<double>(crop.nWidth) / m.nWidth, static_cast<double>(crop.nHeight) / m.nHeight);
    if (crop.bWhole) return hoZoomed;   // 整图：裁剪图坐标就是原图坐标
    HObject hoBack;
    AffineTransRegion(hoZoomed, &hoBack, crop.hvToImage, "nearest_neighbor");   // 再过裁剪矩阵的逆回原图
    return hoBack;
}

bool DlSession::prepare(const QString& strDirParam, DlKind expect, DlDevice dev, QString* pErr) {
    const QString strDir = abi::resolveRecipePath(strDirParam);   // 相对路径按配方目录解（与模板、标定同一条规矩）
    // 清单缓存：目录与 manifest.json 的修改时间都没变就不重读
    const QString strKey = strDir + QLatin1Char('|')
                         + QString::number(QFileInfo(strDir + QStringLiteral("/manifest.json")).lastModified().toMSecsSinceEpoch());
    if (!m_bManifestOk || strKey != m_strManifestKey) {
        m_bManifestOk = false;
        DlManifest m;
        if (!readManifest(strDir, &m, pErr)) return false;
        m_manifest = m;
        m_strManifestKey = strKey;
        m_bManifestOk = true;
    }
    if (m_manifest.kind != expect) {   // 种类对不上：分类包拖进了异常检测节点之类
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是%1模型，本节点要%2模型").arg(kindText(m_manifest.kind), kindText(expect));
        return false;
    }
    if (!m_cache.ensure(m_manifest, dev, pErr)) return false;
    // 类别数核对：清单的名字与模型的输出通道一一对应，数目不同说明包不配套（名字会张冠李戴）
    const qsizetype nIds = m_cache.classIds().size();   // 20260930 ZJH 合 main：与容器 size 同型
    if (nIds > 0 && nIds != m_manifest.lstClassNames.size()) {
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "清单有 %1 个类别名，模型有 %2 类——包不配套，请重新导出").arg(m_manifest.lstClassNames.size()).arg(nIds);
        return false;
    }
    return true;
}

bool DlSession::infer(const HalconCpp::HObject& hoInput, HalconCpp::HTuple* pResult, QString* pErr) {
    HalconCpp::HObject hoPre;
    if (!preprocess(hoInput, m_manifest, &hoPre, pErr)) return false;
    return m_cache.apply(hoPre, pResult, pErr);
}

int DlSession::classIndex(Hlong nClassId) const {
    const QVector<Hlong>& vecIds = m_cache.classIds();
    const qsizetype nPos = vecIds.indexOf(nClassId);
    if (nPos >= 0) return static_cast<int>(nPos);   // 20260930 ZJH 合 main：类别数是几个到几十个，接口用 int 足够   // 模型的 class_ids 里的位置 = 输出通道 = 清单名字的下标
    if (vecIds.isEmpty() && nClassId >= 0 && nClassId < m_manifest.lstClassNames.size()) return static_cast<int>(nClassId);   // 模型不报 class_ids：号就是下标
    return -1;
}

Hlong DlSession::classIdAt(int nIndex) const {
    const QVector<Hlong>& vecIds = m_cache.classIds();
    return nIndex >= 0 && nIndex < vecIds.size() ? vecIds[nIndex] : static_cast<Hlong>(nIndex);
}

QString DlSession::className(Hlong nClassId) const {
    const int nIdx = classIndex(nClassId);
    return nIdx >= 0 && nIdx < m_manifest.lstClassNames.size() ? m_manifest.lstClassNames[nIdx] : QString::number(nClassId);
}

}   // namespace quartz::tools::dl
