// 20260930 ZJH P7a：深度学习节点共用底座的实现（头注见 DlPackage.h；设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）
#include "DlPackage.h"
#include "DlCropMath.h"   // 20261027 ZJH A3：裁剪数学（与样本库取图共用）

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
    // 20261031 ZJH 拼成「HALCON #错误号: 英文说明」
    return QStringLiteral("HALCON #%1: %2").arg(static_cast<int>(e.ErrorCode())).arg(QString::fromUtf8(e.ErrorMessage().Text()));
}
}   // namespace

// 20261031 ZJH 清单 kind 原文换成枚举，认不出得 Unknown
DlKind kindOf(const QString& strKind) {
    if (strKind == QLatin1String("classify")) return DlKind::Classify;   // 分类
    if (strKind == QLatin1String("detect")) return DlKind::Detect;       // 检测（目前只有 ONNX 包）
    if (strKind == QLatin1String("segment")) return DlKind::Segment;     // 语义分割（实例分割也记成 segment，见姊妹项目 ModelPackage.cpp:14）
    if (strKind == QLatin1String("anomaly")) return DlKind::Anomaly;     // 异常检测
    return DlKind::Unknown;                                              // 认不出
}

// 20261031 ZJH 种类的界面名字，拼进报错句子
QString kindText(DlKind kind) {
    switch (kind) {  // 20261031 ZJH 每种各有一个译名
    case DlKind::Classify: return QCoreApplication::translate("DlPackage", "分类");  // 20261031 ZJH 分类
    case DlKind::Detect:   return QCoreApplication::translate("DlPackage", "检测");  // 20261031 ZJH 检测
    case DlKind::Segment:  return QCoreApplication::translate("DlPackage", "分割");  // 20261031 ZJH 分割
    case DlKind::Anomaly:  return QCoreApplication::translate("DlPackage", "异常检测");  // 20261031 ZJH 异常检测
    case DlKind::Unknown:  break;  // 20261031 ZJH 认不出：走到下面的「未知」
    }
    return QCoreApplication::translate("DlPackage", "未知");   // 认不出的种类
}

// 20261031 ZJH 读交付包清单并逐项校验，任何一项不对就带原因返回假
bool readManifest(const QString& strDir, DlManifest* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回假的小工具，下面每处失败都用它
    if (!pOut) return fail(QCoreApplication::translate("DlPackage", "输出指针为空"));         // 20261031 ZJH 防御：调用方没给输出位置
    // 20261031 ZJH 目录参数还空着：现场还没选包
    if (strDir.trimmed().isEmpty()) return fail(QCoreApplication::translate("DlPackage", "还没选模型交付包目录"));
    const QString strPath = strDir + QStringLiteral("/manifest.json");   // 清单固定叫这个名字（姊妹项目 ModelPackage.cpp）
    QFile f(strPath);  // 20261031 ZJH 清单文件
    // 20261031 ZJH 打不开：多半选错了目录，提示去核对
    if (!f.open(QIODevice::ReadOnly)) return fail(QCoreApplication::translate("DlPackage", "打不开交付包清单：%1（选的是不是姊妹项目导出的包目录？）").arg(strPath));
    QJsonParseError jerr;  // 20261031 ZJH JSON 解析错误的详情
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &jerr);  // 20261031 ZJH 整份读进来解析
    // 20261031 ZJH 顶层不是对象：带上文件路径与解析器给的原因
    if (!doc.isObject()) return fail(QCoreApplication::translate("DlPackage", "交付包清单不是合法的 JSON 对象：%1（%2）").arg(strPath, jerr.errorString()));
    const QJsonObject o = doc.object();  // 20261031 ZJH 清单顶层对象

    DlManifest m;                        // 20261031 ZJH 先填在局部，全部通过才交出
    m.strDir = QFileInfo(strDir).absoluteFilePath();  // 20261031 ZJH 包目录记成绝对路径，权重路径由它拼
    // 格式版本：只认 "1"（姊妹项目 qdl_version；是包格式的版本，不是模型版本）
    const QString strVer = o.value(QStringLiteral("qdl_version")).toString();
    // 20261031 ZJH 格式版本不是 1：本机不认，提示用匹配的版本重新导出
    if (strVer != QLatin1String("1")) return fail(QCoreApplication::translate("DlPackage", "交付包格式版本「%1」本机不认（只认 1）——请用匹配的姊妹项目版本重新导出").arg(strVer));
    m.strName = o.value(QStringLiteral("name")).toString();  // 20261031 ZJH 包名
    m.strKind = o.value(QStringLiteral("kind")).toString();  // 20261031 ZJH 种类原文
    m.kind = kindOf(m.strKind);  // 20261031 ZJH 种类解析成枚举
    // 20261031 ZJH 种类认不出：拒绝
    if (m.kind == DlKind::Unknown) return fail(QCoreApplication::translate("DlPackage", "交付包的模型种类「%1」本机不认").arg(m.strKind));
    m.strFormat = o.value(QStringLiteral("format")).toString();  // 20261031 ZJH 权重格式
    if (m.strFormat == QLatin1String("onnx")) {                  // 20261031 ZJH ONNX 包这一轮不接
        // 20261031 ZJH 说明原因，并提示改导 HALCON 训练的包
        return fail(QCoreApplication::translate("DlPackage", "这是 ONNX 包（PyTorch 训的）——这一轮只接 .hdl 包，ONNX 留到 M10；请导出 HALCON 训练的包"));
    }
    // 20261031 ZJH 其余不是 hdl 的格式一律不认
    if (m.strFormat != QLatin1String("hdl")) return fail(QCoreApplication::translate("DlPackage", "交付包的权重格式「%1」本机不认（只认 hdl）").arg(m.strFormat));
    m.strWeightFile = o.value(QStringLiteral("weight_file")).toString();  // 20261031 ZJH 权重文件名（相对包目录）
    if (m.strWeightFile.isEmpty() || !QFileInfo::exists(m.weightPath())) {  // 20261031 ZJH 没写文件名，或包里没有这个文件
        // 20261031 ZJH 点名缺的权重文件
        return fail(QCoreApplication::translate("DlPackage", "交付包里没有权重文件「%1」").arg(m.strWeightFile));
    }
    m.strPrecision = o.value(QStringLiteral("precision")).toString(QStringLiteral("float32"));  // 20261031 ZJH 精度，缺键按 float32
    // 20261031 ZJH 类别名按清单顺序收下，顺序即输出通道
    for (const QJsonValue& v : o.value(QStringLiteral("class_names")).toArray()) m.lstClassNames << v.toString();
    // 20261031 ZJH 一个类别名都没有：拒绝
    if (m.lstClassNames.isEmpty()) return fail(QCoreApplication::translate("DlPackage", "交付包清单里没有类别名（class_names）"));
    m.nWidth = o.value(QStringLiteral("input_width")).toInt();  // 20261031 ZJH 模型输入宽
    m.nHeight = o.value(QStringLiteral("input_height")).toInt();  // 20261031 ZJH 模型输入高
    m.nChannels = o.value(QStringLiteral("input_channels")).toInt();  // 20261031 ZJH 模型输入通道数
    // 20261031 ZJH 宽高不是正数：拒绝
    if (m.nWidth <= 0 || m.nHeight <= 0) return fail(QCoreApplication::translate("DlPackage", "交付包的输入尺寸不合理：%1 × %2").arg(m.nWidth).arg(m.nHeight));
    // 20261031 ZJH 只认单通道或三通道
    if (m.nChannels != 1 && m.nChannels != 3) return fail(QCoreApplication::translate("DlPackage", "交付包的输入通道数 %1 本机不认（只认 1 或 3）").arg(m.nChannels));
    m.dRangeMin = o.value(QStringLiteral("range_min")).toDouble();    // 20261031 ZJH 归一化值域下限
    m.dRangeMax = o.value(QStringLiteral("range_max")).toDouble();    // 20261031 ZJH 归一化值域上限
    // 20261031 ZJH 上限不大于下限：值域不成立，拒绝
    if (m.dRangeMax <= m.dRangeMin) return fail(QCoreApplication::translate("DlPackage", "交付包的归一化值域不合理：%1 ~ %2").arg(m.dRangeMin).arg(m.dRangeMax));
    m.strPreprocess = o.value(QStringLiteral("preprocess")).toString();  // 20261031 ZJH 预处理说明
    if (!m.strPreprocess.isEmpty()) {   // .hdl 包为空 = 直接拉伸；非空的写法本机不猜（裁定 P7-c）
        // 20261031 ZJH 点名这个本机不认的预处理写法
        return fail(QCoreApplication::translate("DlPackage", "这个包要的预处理「%1」本机不认（本机只做直接拉伸）").arg(m.strPreprocess));
    }
    if (o.contains(QStringLiteral("anomaly_threshold"))) {   // 可选：异常检测包的判定线
        m.bHasAnomalyThreshold = true;                       // 20261031 ZJH 记下清单带了阈值
        m.dAnomalyThreshold = o.value(QStringLiteral("anomaly_threshold")).toDouble();  // 20261031 ZJH 异常阈值：分数大于它为 NG
        m.strAnomalyNote = o.value(QStringLiteral("anomaly_note")).toString();          // 20261031 ZJH 阈值的由来说明，载入模型时写进日志
    }
    m.nVramInferMib = o.value(QStringLiteral("vram_infer_mib")).toInt();                // 20261031 ZJH 推理实测显存（MiB），缺键为 0
    const QJsonObject env = o.value(QStringLiteral("build_environment")).toObject();    // 20261031 ZJH 导出时的构建环境
    m.strDeviceName = env.value(QStringLiteral("device_name")).toString();              // 20261031 ZJH 包是在哪张卡上转的
    m.strTensorRtVersion = env.value(QStringLiteral("tensorrt_version")).toString();    // 20261031 ZJH 非空表示 TensorRT 优化过
    *pOut = m;     // 20261031 ZJH 全部通过才交出
    return true;   // 可以用
}

// 20261031 ZJH 按训练时的公式预处理：通道对齐、拉伸到输入尺寸、按值域线性映射
bool preprocess(const HalconCpp::HObject& hoSrc, const DlManifest& m, HalconCpp::HObject* pOut, QString* pErr) {
    using namespace HalconCpp;               // 20261031 ZJH 本函数大量用 HALCON 过程式接口
    try {  // 20261031 ZJH HALCON 算子可能抛异常，统一在下面接住
        HTuple htChannels;                   // 20261031 ZJH 输入图的通道数
        CountChannels(hoSrc, &htChannels);   // 输入图几个通道
        const int nSrcCh = htChannels.I();   // 20261031 ZJH 通道数取成整数
        HObject hoImg = hoSrc;               // 20261031 ZJH 当前处理到的图，先指向输入图
        // 通道对齐：灰度喂三通道模型复制三份；三通道喂单通道模型转灰度（与姊妹项目逐字同）
        if (m.nChannels == 3 && nSrcCh == 1) {
            HObject hoRgb;                   // 20261031 ZJH 三通道结果
            Compose3(hoImg, hoImg, hoImg, &hoRgb);  // 20261031 ZJH 同一张灰度图复制成三个通道
            hoImg = hoRgb;                   // 20261031 ZJH 往下用三通道图
        } else if (m.nChannels == 1 && nSrcCh == 3) {  // 20261031 ZJH 三通道图喂单通道模型
            HObject hoGray;                  // 20261031 ZJH 灰度结果
            Rgb1ToGray(hoImg, &hoGray);      // 20261031 ZJH 三通道转灰度
            hoImg = hoGray;                  // 20261031 ZJH 往下用灰度图
        } else if (nSrcCh != m.nChannels) {   // 其它组合（比如 4 通道）姊妹项目也不处理：说清楚，不猜
            // 20261031 ZJH 说明两边的通道数，不猜怎么转
            if (pErr) *pErr = QCoreApplication::translate("DlPackage", "图是 %1 通道，模型要 %2 通道——对不上").arg(nSrcCh).arg(m.nChannels);
            return false;                    // 20261031 ZJH 通道对不上：失败
        }
        // 直接拉伸到模型输入尺寸（改变长宽比；姊妹项目训练就是这么拉的）
        HObject hoZoomed;
        ZoomImageSize(hoImg, &hoZoomed, m.nWidth, m.nHeight, "constant");  // 20261031 ZJH 缩放到模型输入的宽高，插值档 constant
        // 转 real 再按值域线性映射：byte 的 0~255 → min~max；16 位图照同一公式（不先压 8 位：训练就是这么喂的）
        HObject hoReal;
        ConvertImageType(hoZoomed, &hoReal, "real");                // 20261031 ZJH 转成浮点图
        const double dMult = (m.dRangeMax - m.dRangeMin) / 255.0;   // 缩放系数
        ScaleImage(hoReal, pOut, dMult, m.dRangeMin);               // 20261031 ZJH 灰度乘系数再加下限，映射到模型值域
        return true;   // 预处理完成
    } catch (const HalconCpp::HException& e) {                      // 20261031 ZJH 预处理算子抛了异常
        // 20261031 ZJH 带上 HALCON 错误号与原话
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "预处理失败：%1").arg(halconText(e));
        return false;  // 20261031 ZJH 预处理失败
    }
}

// 20261031 ZJH 按清单与设备参数选设备、载模型，缓存键没变就直接复用
bool DlModelCache::ensure(const DlManifest& m, DlDevice dev, QString* pErr) {
    using namespace HalconCpp;  // 20261031 ZJH 本函数大量用 HALCON 过程式接口
    const QString strPath = m.weightPath();  // 20261031 ZJH 权重文件的绝对路径
    // 缓存键：权重路径 + 修改时间 + 设备参数（换了包、同目录里重新导出、换了设备才重载）
    const QString strKey = strPath + QLatin1Char('|') + QString::number(QFileInfo(strPath).lastModified().toMSecsSinceEpoch())
                         + QLatin1Char('|') + QString::number(static_cast<int>(dev));
    if (m_bLoaded && strKey == m_strKey) return true;   // 没变：不重载
    m_bLoaded = false;          // 20261031 ZJH 要重载：先作废旧句柄，中途失败也不会误用
    try {                       // 20261031 ZJH 查设备、读模型、设参数都可能抛 HALCON 异常
        // 先定设备、查 TensorRT 包的限制，再读模型（大模型读一次要几百毫秒到几秒，注定跑不了的别白读）
        HTuple hvDevice;        // 选中的设备句柄
        bool bUseGpu = false;   // 用的是 GPU（普通 GPU 或 TensorRT 加速器）
        if (m.needsGpu()) {     // 20261031 ZJH TensorRT 包：只能走 TensorRT 加速器
            // 20260930 ZJH TensorRT 优化过的包（裁定 P7-d）：姊妹项目是在 AI² 的 TensorRT 加速器设备上优化的（Exporter.cpp:683），推理也得用它——
            // 设普通 GPU 设备（runtime = gpu）报 #7742「Runtime unsupported」，读进来不设设备也一样（09-30 验收查出，三个 TensorRT 包都是）
            if (dev == DlDevice::Cpu) {
                // 20261031 ZJH 设备选了 CPU：说明这种包只能上 GPU，提示改设备
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是 TensorRT 优化过的（精度 %1），只能在 GPU 上跑——设备改成「自动」或「GPU」").arg(m.strPrecision);
                return false;  // 20261031 ZJH 配置不允许：失败
            }
            HTuple hvTrt;      // 20261031 ZJH 本机的 TensorRT 加速器设备
            try {              // 20261031 ZJH 没装 TensorRT 插件时查询会抛异常
                // 20261031 ZJH 只查 AI² TensorRT 加速器接口下的设备
                QueryAvailableDlDevices(HTuple("ai_accelerator_interface"), HTuple("tensorrt"), &hvTrt);
            } catch (const HalconCpp::HException&) {  // 20261031 ZJH 查询抛了异常
                hvTrt = HTuple();   // 没装 AI² 的 TensorRT 插件：按认不到处理，下面说清楚
            }
            if (hvTrt.Length() == 0) {  // 20261031 ZJH 认不到 TensorRT 设备
                // 20261031 ZJH 说明认不到的两种原因，并给出改导 float32 包的出路
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是 TensorRT 优化过的（精度 %1），要用 TensorRT 加速器跑，本机认不到（没有 GPU，或 HALCON 的 AI² TensorRT 插件没装）——在姊妹项目里导出 float32 包").arg(m.strPrecision);
                return false;           // 20261031 ZJH 没有设备可用：失败
            }
            hvDevice = hvTrt[0];        // 20261031 ZJH 用第一个 TensorRT 设备
            bUseGpu = true;             // 20261031 ZJH TensorRT 也算 GPU 这条路
        } else {                        // 20261031 ZJH 普通包：按设备参数在 GPU 与 CPU 之间选
            HTuple hvGpus;              // 20261031 ZJH 本机能用的 GPU 设备
            QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);   // 本机能用的 GPU
            const bool bHasGpu = hvGpus.Length() > 0;  // 20261031 ZJH 本机有没有可用的 GPU
            if (dev == DlDevice::Gpu && !bHasGpu) {    // 20261031 ZJH 指定了 GPU 却没有
                // 20261031 ZJH 说明本机认不到 GPU
                if (pErr) *pErr = QCoreApplication::translate("DlPackage", "选了 GPU，但本机没有可用的 GPU（深度学习运行时认不到）");
                return false;  // 20261031 ZJH 配置不成立：失败
            }
            bUseGpu = dev == DlDevice::Gpu || (dev == DlDevice::Auto && bHasGpu);   // 自动：有 GPU 用 GPU（裁定 P7-d）
            if (bUseGpu) {     // 20261031 ZJH 走 GPU
                hvDevice = hvGpus[0];  // 20261031 ZJH 用第一块 GPU
            } else {                   // 20261031 ZJH 走 CPU
                HTuple hvCpus;         // 20261031 ZJH 本机的 CPU 推理设备
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);  // 20261031 ZJH 查 CPU 运行时设备
                if (hvCpus.Length() == 0) {  // 20261031 ZJH 连 CPU 设备都认不到
                    // 20261031 ZJH 多半是 HALCON 深度学习库没装全
                    if (pErr) *pErr = QCoreApplication::translate("DlPackage", "本机的深度学习运行时认不到 CPU 设备（HALCON 深度学习库没装全？）");
                    return false;            // 20261031 ZJH 没有设备可用：失败
                }
                hvDevice = hvCpus[0];        // 20261031 ZJH 用第一个 CPU 设备
            }
        }
        HTuple hvModel;                      // 20261031 ZJH 模型句柄
        ReadDlModel(HTuple(strPath.toUtf8().constData()), &hvModel);   // HALCON 26 的 C++ 接口按 UTF-8 解析路径（中文目录）
        SetDlModelParam(hvModel, HTuple("device"), hvDevice);          // 20261031 ZJH 把模型挂到选中的设备上
        // TensorRT 转过的模型不能设 batch_size（HALCON #7916）；其余按一张一张推
        if (!m.needsGpu()) SetDlModelParam(hvModel, HTuple("batch_size"), HTuple(1));
        HTuple htName;  // 20261031 ZJH 设备名
        GetDlDeviceParam(hvDevice, HTuple("name"), &htName);   // 设备名：给节点说明看
        // 设备说明：TensorRT 包标出来（节拍差一个量级，现场要看得出用的是哪条路）
        m_strDeviceText = (m.needsGpu() ? QStringLiteral("GPU (TensorRT): ") : bUseGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: "))
                        + QString::fromUtf8(htName.S().Text());
        // 类别号：下标 = 输出通道 = 清单类别名的下标；异常检测模型没有这个参数（#1302），留空
        QVector<Hlong> vecIds;
        try {  // 20261031 ZJH 异常检测模型没有 class_ids，取它会抛
            HTuple htIds;  // 20261031 ZJH 模型的类别号
            GetDlModelParam(hvModel, HTuple("class_ids"), &htIds);  // 20261031 ZJH 取类别号列表
            for (Hlong i = 0; i < htIds.Length(); ++i) vecIds.push_back(htIds[i].L());  // 20261031 ZJH 逐个收进整数表
        } catch (const HalconCpp::HException&) {}                   // 20261031 ZJH 没有这个参数：留空表
        // 包是在哪张卡上转的与本机不同：只记日志、照试（姊妹项目 checkCompatibility 同口径，裁定 P7-d）
        const QString strGpuName = QString::fromUtf8(htName.S().Text());
        // 20261031 ZJH 走 GPU、包里记了卡名、且与本机的卡不同
        if (bUseGpu && !m.strDeviceName.isEmpty() && m.strDeviceName != strGpuName) {
            // 20261031 ZJH 只记警告，照常往下试
            QZ_LOGW("DlPackage", QStringLiteral("交付包「%1」是在「%2」上转的，本机是「%3」：照试（TensorRT 包换卡可能跑不了）").arg(m.strName, m.strDeviceName, strGpuName));
        }
        // 20261031 ZJH 记一条载入日志：包名、设备、精度、推理显存
        QZ_LOGI("DlPackage", QStringLiteral("载入模型「%1」：%2，精度 %3，推理显存约 %4 MiB（0 = 包里没测）").arg(m.strName, m_strDeviceText, m.strPrecision).arg(m.nVramInferMib));
        if (m.bHasAnomalyThreshold) {   // 异常阈值怎么定的：姊妹项目写的人话（分数重叠之类的警告就在这里），节点上只显示数
            // 20261031 ZJH 记下阈值数值与姊妹项目给的由来说明
            QZ_LOGI("DlPackage", QStringLiteral("交付包「%1」的异常阈值 %2：%3").arg(m.strName).arg(m.dAnomalyThreshold, 0, 'g', 8).arg(m.strAnomalyNote));
        }
        m_vecClassIds = vecIds;         // 20261031 ZJH 缓存类别号
        m_hvModel = hvModel;            // 20261031 ZJH 缓存模型句柄
        m_strKey = strKey;              // 20261031 ZJH 记下这次载入的缓存键
        m_bLoaded = true;               // 20261031 ZJH 句柄生效
        ++m_nLoads;    // 20261031 ZJH 载入次数加一，用例据此核没变就不重载
        return true;   // 载好了
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH 读模型或设参数抛了异常
        // 20261031 ZJH 带上 HALCON 错误号与原话
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "载入模型失败：%1").arg(halconText(e));
        return false;  // 20261031 ZJH 载入失败
    }
}

// 20261031 ZJH 推理一张预处理好的图，交回它的结果字典
bool DlModelCache::apply(const HalconCpp::HObject& hoPreprocessed, HalconCpp::HTuple* pResult, QString* pErr) {
    using namespace HalconCpp;  // 20261031 ZJH 本函数大量用 HALCON 过程式接口
    if (!m_bLoaded) {           // 20261031 ZJH 还没载入成功就不能推理
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "模型还没载入");  // 20261031 ZJH 说明模型还没载入
        return false;           // 20261031 ZJH 失败
    }
    try {                       // 20261031 ZJH 建字典与推理都可能抛 HALCON 异常
        HTuple hvSample;        // 20261031 ZJH 样本字典
        CreateDict(&hvSample);                                  // 样本只有 image（与姊妹项目同：HalconSample.cpp 的样本也只放 image）
        SetDictObject(hoPreprocessed, hvSample, HTuple("image"));  // 20261031 ZJH 预处理后的图放进样本的 image 键
        HTuple hvResults;       // 20261031 ZJH 结果字典列表（每个样本一个）
        ApplyDlModel(m_hvModel, hvSample, HTuple(), &hvResults);   // batch 1
        if (hvResults.Length() < 1) {  // 20261031 ZJH 一个结果都没有
            if (pErr) *pErr = QCoreApplication::translate("DlPackage", "推理没有结果");  // 20261031 ZJH 说明推理没有结果
            return false;                  // 20261031 ZJH 失败
        }
        *pResult = HTuple(hvResults[0]);   // 这一张的结果字典
        return true;                       // 20261031 ZJH 推理成功
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH 推理抛了异常
        // 20261031 ZJH 带上 HALCON 错误号与原话
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "推理失败：%1").arg(halconText(e));
        return false;                      // 20261031 ZJH 推理失败
    }
}

// 20261031 ZJH 整图模式：不裁剪，整张图交给预处理，只记尺寸、不要回原图的矩阵
bool wholeImage(const HalconCpp::HObject& hoSrc, DlCrop* pOut, QString* pErr) {
    using namespace HalconCpp;  // 20261031 ZJH 本函数用 HALCON 过程式接口
    try {                       // 20261031 ZJH 读图幅会对没有像素的图抛异常
        HTuple htW, htH;        // 20261031 ZJH 输入图的宽、高
        GetImageSize(hoSrc, &htW, &htH);                   // 20261031 ZJH 读图幅
        pOut->hoImage = cropmath::wholeImageFull(hoSrc);   // 不拷像素，只把定义域补满（20261027 ZJH A3：与样本库取图共用 DlCropMath.h）
        pOut->nWidth = htW.I();  // 20261031 ZJH 送进模型那张图的宽
        pOut->nHeight = htH.I();  // 20261031 ZJH 送进模型那张图的高
        pOut->bWhole = true;      // 20261031 ZJH 整图：结果区域只缩放、不过矩阵
        pOut->hvToImage = HTuple();  // 20261031 ZJH 整图用不上回原图的矩阵，清空
        return true;                 // 20261031 ZJH 准备好了
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH 读图抛了异常
        // 20261031 ZJH 带上 HALCON 错误号与原话
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "取输入图失败：%1").arg(halconText(e));
        return false;                // 20261031 ZJH 取图失败
    }
}

// 20261031 ZJH 矩形模式：框按基准摆正后裁出来，并记下回原图的矩阵
bool cropRect1(const HalconCpp::HObject& hoSrc, double dR1, double dC1, double dR2, double dC2,
               const HalconCpp::HHomMat2D& hoBase, DlCrop* pOut, QString* pErr) {
    using namespace HalconCpp;  // 20261031 ZJH 本函数用 HALCON 类型
    // 取整：框是界面上画的，亚像素没有意义；整数框 + 单位基准 = 逐像素拷贝（不插值、不糊）
    // 20261027 ZJH A3：取整与裁剪挪进 DlCropMath.h（header-only），样本库取图与推理用同一份
    const cropmath::Rect1Px r = cropmath::roundRect1(dR1, dC1, dR2, dC2);
    try {                // 20261031 ZJH 仿射裁剪可能抛 HALCON 异常
        // 当前图 → 裁剪图：先过基准的逆回到标准件坐标，再把框的左上角挪到原点（hom_mat2d 的 x 是行）
        HTuple hvBack;   // 裁剪图 → 当前图：结果区域回原图用
        pOut->hoImage = cropmath::cropRect1Image(hoSrc, hoBase.ConvertToTuple(), r, &hvBack);   // 伸出图外的部分值是 0，定义域补满
        pOut->nWidth = static_cast<int>(r.width());  // 20261031 ZJH 裁剪图宽 = 取整后的框宽
        pOut->nHeight = static_cast<int>(r.height());  // 20261031 ZJH 裁剪图高 = 取整后的框高
        pOut->bWhole = false;                        // 20261031 ZJH 不是整图：结果区域要过回原图的矩阵
        pOut->hvToImage = hvBack;                    // 20261031 ZJH 裁剪图坐标到当前图坐标的矩阵
        return true;  // 20261031 ZJH 裁好了
    } catch (const HalconCpp::HException& e) {       // 20261031 ZJH 裁剪抛了异常
        // 20261031 ZJH 带上 HALCON 错误号与原话
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "裁检测框失败：%1").arg(halconText(e));
        return false;  // 20261031 ZJH 裁剪失败
    }
}

// 20261031 ZJH 模型输出上的区域映回原图坐标
HalconCpp::HObject regionToImage(const HalconCpp::HObject& hoRegion, const DlManifest& m, const DlCrop& crop) {
    using namespace HalconCpp;  // 20261031 ZJH 本函数用 HALCON 过程式接口
    HObject hoZoomed;           // 20261031 ZJH 缩回裁剪图大小的区域
    // 先按拉伸比缩回裁剪图大小（zoom_region 以原点为中心缩放：宽按列、高按行）
    ZoomRegion(hoRegion, &hoZoomed, static_cast<double>(crop.nWidth) / m.nWidth, static_cast<double>(crop.nHeight) / m.nHeight);
    if (crop.bWhole) return hoZoomed;   // 整图：裁剪图坐标就是原图坐标
    HObject hoBack;                     // 20261031 ZJH 回到原图坐标的区域
    AffineTransRegion(hoZoomed, &hoBack, crop.hvToImage, "nearest_neighbor");   // 再过裁剪矩阵的逆回原图
    return hoBack;                      // 20261031 ZJH 原图坐标里的区域
}

// 20261031 ZJH 推理前的准备：读清单、核种类、载模型、核类别数，失败按配置问题报
bool DlSession::prepare(const QString& strDirParam, DlKind expect, DlDevice dev, QString* pErr) {
    const QString strDir = abi::resolveRecipePath(strDirParam);   // 相对路径按配方目录解（与模板、标定同一条规矩）
    // 清单缓存：目录与 manifest.json 的修改时间都没变就不重读
    const QString strKey = strDir + QLatin1Char('|')
                         + QString::number(QFileInfo(strDir + QStringLiteral("/manifest.json")).lastModified().toMSecsSinceEpoch());
    if (!m_bManifestOk || strKey != m_strManifestKey) {  // 20261031 ZJH 没读成功过，或目录、清单改过：重读
        m_bManifestOk = false;  // 20261031 ZJH 先作废旧清单，读失败也不会沿用
        DlManifest m;           // 20261031 ZJH 新清单
        if (!readManifest(strDir, &m, pErr)) return false;  // 20261031 ZJH 读或校验失败：原因已写好
        m_manifest = m;         // 20261031 ZJH 换上新清单
        m_strManifestKey = strKey;     // 20261031 ZJH 记下缓存键
        m_bManifestOk = true;          // 20261031 ZJH 清单可用
    }
    if (m_manifest.kind != expect) {   // 种类对不上：分类包拖进了异常检测节点之类
        // 20261031 ZJH 说明包是哪种、本节点要哪种
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "这个包是%1模型，本节点要%2模型").arg(kindText(m_manifest.kind), kindText(expect));
        return false;                  // 20261031 ZJH 种类不符：失败
    }
    if (!m_cache.ensure(m_manifest, dev, pErr)) return false;  // 20261031 ZJH 载模型（键没变就复用），失败原因已写好
    // 类别数核对：清单的名字与模型的输出通道一一对应，数目不同说明包不配套（名字会张冠李戴）
    const qsizetype nIds = m_cache.classIds().size();   // 20260930 ZJH 合 main：与容器 size 同型
    if (nIds > 0 && nIds != m_manifest.lstClassNames.size()) {  // 20261031 ZJH 模型报了类别号，且个数与清单不同
        // 20261031 ZJH 说明两边各有几类，提示重新导出
        if (pErr) *pErr = QCoreApplication::translate("DlPackage", "清单有 %1 个类别名，模型有 %2 类——包不配套，请重新导出").arg(m_manifest.lstClassNames.size()).arg(nIds);
        return false;  // 20261031 ZJH 包不配套：失败
    }
    return true;       // 20261031 ZJH 准备就绪
}

// 20261031 ZJH 预处理加推理，交回结果字典
bool DlSession::infer(const HalconCpp::HObject& hoInput, HalconCpp::HTuple* pResult, QString* pErr) {
    HalconCpp::HObject hoPre;  // 20261031 ZJH 预处理后的图
    if (!preprocess(hoInput, m_manifest, &hoPre, pErr)) return false;  // 20261031 ZJH 按清单预处理，失败原因已写好
    return m_cache.apply(hoPre, pResult, pErr);                        // 20261031 ZJH 推理，交回成败
}

// 20261031 ZJH 类别号换成清单里的下标，认不出得 −1
int DlSession::classIndex(Hlong nClassId) const {
    const QVector<Hlong>& vecIds = m_cache.classIds();  // 20261031 ZJH 模型报的类别号表
    const qsizetype nPos = vecIds.indexOf(nClassId);    // 20261031 ZJH 这个号在表里的位置
    if (nPos >= 0) return static_cast<int>(nPos);   // 20260930 ZJH 合 main：类别数是几个到几十个，接口用 int 足够   // 模型的 class_ids 里的位置 = 输出通道 = 清单名字的下标
    if (vecIds.isEmpty() && nClassId >= 0 && nClassId < m_manifest.lstClassNames.size()) return static_cast<int>(nClassId);   // 模型不报 class_ids：号就是下标
    return -1;  // 20261031 ZJH 认不出
}

// 20261031 ZJH 清单下标换成模型的类别号
Hlong DlSession::classIdAt(int nIndex) const {
    const QVector<Hlong>& vecIds = m_cache.classIds();  // 20261031 ZJH 模型报的类别号表
    // 20261031 ZJH 下标在表内取表里的号，否则号就是下标本身
    return nIndex >= 0 && nIndex < vecIds.size() ? vecIds[nIndex] : static_cast<Hlong>(nIndex);
}

// 20261031 ZJH 类别号换成清单里的类别名
QString DlSession::className(Hlong nClassId) const {
    const int nIdx = classIndex(nClassId);  // 20261031 ZJH 号在清单里的下标
    // 20261031 ZJH 下标有效取类别名，否则用号本身的数字
    return nIdx >= 0 && nIdx < m_manifest.lstClassNames.size() ? m_manifest.lstClassNames[nIdx] : QString::number(nClassId);
}

}   // namespace quartz::tools::dl
