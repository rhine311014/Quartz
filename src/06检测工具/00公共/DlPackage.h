#pragma once
// 20260930 ZJH P7a（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md §1 P7a、裁定 P7-a … P7-e）：
// 深度学习节点共用的底座——读姊妹项目 QuartzDeepLearningTool 的交付包（一个目录：model.hdl + manifest.json + 校核报告 + README.txt），
// 按它训练时的公式预处理，选设备载模型并缓存，推理，把结果区域映回原图坐标。
// 源文件同时编进各 DL 插件与用例（同 00公共/Expr.cpp 的做法：公共目录不是目标，插件只链 quartz_abi）。
#include <HalconCpp.h>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::tools::dl {

// 20260930 ZJH 交付包的模型种类（清单 kind 字段）。OCR 不能交付；检测包目前都是 ONNX（留 M10）
enum class DlKind { Classify, Detect, Segment, Anomaly, Unknown };

// 20260930 ZJH 推理设备：自动 = 有 GPU 用 GPU、没有退 CPU（裁定 P7-d）
enum class DlDevice { Auto, Cpu, Gpu };

// 20260930 ZJH 交付包清单（manifest.json 的字段，qdl_version "1"）。全部预处理参数都在这里——节点上不重复一份（裁定 P7-b）
struct DlManifest {
    QString     strDir;                     // 包目录（绝对路径）
    QString     strName;                    // 包名（姊妹项目：<项目>_yyyyMMdd-HHmmss）
    QString     strKind;                    // kind 原文
    DlKind      kind = DlKind::Unknown;     // kind 解析结果
    QString     strWeightFile;              // 权重文件名（相对包目录）
    QString     strFormat;                  // hdl / onnx
    QString     strPrecision;               // float32 / float16 / int8
    QStringList lstClassNames;              // 类别名：顺序 = 输出通道；分割第 0 个是背景
    int         nWidth = 0;                 // 模型输入宽
    int         nHeight = 0;                // 模型输入高
    int         nChannels = 0;              // 模型输入通道数（1 或 3）
    double      dRangeMin = 0.0;            // 归一化值域下限
    double      dRangeMax = 0.0;            // 归一化值域上限
    QString     strPreprocess;              // 预处理说明：.hdl 包为空 = 直接拉伸；非空 = 本机不认（裁定 P7-c）
    bool        bHasAnomalyThreshold = false;   // 清单里有没有异常阈值
    double      dAnomalyThreshold = 0.0;        // 异常阈值：分数 > 它 = NG，相等算 OK
    QString     strAnomalyNote;                 // 阈值怎么定的（姊妹项目写的人话）
    QString     strDeviceName;              // build_environment.device_name：TensorRT 包是在哪张卡上转的
    QString     strTensorRtVersion;         // build_environment.tensorrt_version：非空 = TensorRT 优化过
    int         nVramInferMib = 0;          // vram_infer_mib：推理实测显存（MiB，0 = 没测）

    // 20260930 ZJH TensorRT 优化过的包（或 fp16 / int8，这两种精度在姊妹项目里只经 TensorRT 出）只能在 GPU 上跑（裁定 P7-d）
    bool needsGpu() const { return !strTensorRtVersion.isEmpty() || strPrecision == QLatin1String("float16") || strPrecision == QLatin1String("int8"); }
    // 20260930 ZJH 权重文件的绝对路径
    QString weightPath() const { return strDir + QLatin1Char('/') + strWeightFile; }
};

// 20260930 ZJH kind 原文 → 枚举；认不出 = Unknown
DlKind kindOf(const QString& strKind);
// 20260930 ZJH 界面上说这个种类的名字（报错句子里用：「这个包是异常检测模型，本节点要分类模型」）
QString kindText(DlKind kind);

// 20260930 ZJH 读包目录里的 manifest.json 并校验（格式版本、种类、权重文件在不在、尺寸 / 值域 / 类别名合理、预处理本机认不认）。
// 参数: strDir - 交付包目录；pOut - 读出的清单；pErr - 失败时的原因（给人看的整句，随界面语言）
// 返回: true = 可以用
bool readManifest(const QString& strDir, DlManifest* pOut, QString* pErr);

// 20260930 ZJH 预处理——逐步照抄姊妹项目 src/09训练/HalconSample.cpp:47-86（裁定 P7-c）：
// 通道对齐（单通道 → Compose3 复制三份；三通道 → Rgb1ToGray）→ ZoomImageSize(W, H, 'constant') 直接拉伸 → 转 real → ScaleImage((max−min)/255, min)。
// 用原图：16 位图不先压 8 位（训练就是这么喂的）
// 参数: hoSrc - 输入图（已裁好检测区域）；m - 清单；pOut - 预处理后的图（real，W×H×C）；pErr - 失败原因
bool preprocess(const HalconCpp::HObject& hoSrc, const DlManifest& m, HalconCpp::HObject* pOut, QString* pErr);

// 20260930 ZJH 模型缓存：包目录、权重文件修改时间与设备都没变就不重载（裁定 P7-e；read_dl_model 大模型要几百毫秒到几秒）。
// 一个节点实例一份，只在工位线程上用（不跨线程共享：裁定 P7-a）
class DlModelCache {
public:
    // 20260930 ZJH 确保模型已按这个清单与设备载好；设备选择与 TensorRT 包的限制见裁定 P7-d。
    // 参数: m - 已校验的清单；dev - 设备参数；pErr - 失败原因
    // 返回: true = model() 可用
    bool ensure(const DlManifest& m, DlDevice dev, QString* pErr);
    // 20260930 ZJH 推理：生成只含 image 的样本字典，apply_dl_model，交回结果字典（HTuple 句柄）
    bool apply(const HalconCpp::HObject& hoPreprocessed, HalconCpp::HTuple* pResult, QString* pErr);
    // 20260930 ZJH 实际用的设备（"GPU：<名字>" / "CPU"），节点说明里带一句
    QString deviceText() const { return m_strDeviceText; }
    // 20260930 ZJH 载过没有（用例查缓存命中）
    bool loaded() const { return m_bLoaded; }
    // 20260930 ZJH 已载入的次数（用例查「没变就不重载」）
    int loadCount() const { return m_nLoads; }
    // 20260930 ZJH 模型的 class_ids（下标 = 输出通道 = 清单类别名的下标）；异常检测模型没有类别，为空
    const QVector<Hlong>& classIds() const { return m_vecClassIds; }
private:
    HalconCpp::HTuple m_hvModel;        // 模型句柄
    bool    m_bLoaded = false;          // 句柄有效
    QString m_strKey;                   // 缓存键：权重路径 + 修改时间 + 设备参数
    QString m_strDeviceText;            // 实际用的设备
    int     m_nLoads = 0;               // 载入次数
    QVector<Hlong> m_vecClassIds;       // 模型的 class_ids
};

// 20260930 ZJH 送进模型的那张图与它回原图的矩阵（裁定 P7-g）
struct DlCrop {
    HalconCpp::HObject hoImage;        // 整图，或按基准摆正裁出的框（定义域补满）
    int  nWidth = 0;                   // hoImage 的宽
    int  nHeight = 0;                  // hoImage 的高
    bool bWhole = true;                // 整图：不裁不转，结果区域只缩放
    HalconCpp::HTuple hvToImage;       // 裁剪图坐标 → 原图坐标（hom_mat2d，像素口径；整图时不用）
};

// 20260930 ZJH 整图送进模型（不裁不转；定义域补满——上游缩过定义域时模型照样要整张图）
bool wholeImage(const HalconCpp::HObject& hoSrc, DlCrop* pOut, QString* pErr);

// 20260930 ZJH 检测框按基准摆正后裁（裁定 P7-g）：框 (dR1, dC1) ~ (dR2, dC2) 画在标准件坐标里（含两端，先取整）；
// 裁剪图 (r, c) ↔ 标准件 (nR1 + r, nC1 + c) ↔ 当前图 = 基准(标准件)。一次 affine_trans_image_size（基准的逆再平移到框的左上角），
// 框伸出图外的部分补 0。基准是单位阵时就是逐像素拷贝（09-30 hrunxl 实测）
// 参数: hoSrc - 当前图；dR1 … dC2 - 框（标准件坐标）；hoBase - 基准（标准件 → 当前图，像素口径）；pOut - 结果；pErr - 失败原因
bool cropRect1(const HalconCpp::HObject& hoSrc, double dR1, double dC1, double dR2, double dC2,
               const HalconCpp::HHomMat2D& hoBase, DlCrop* pOut, QString* pErr);

// 20260930 ZJH 模型输出（输入尺寸坐标）上的区域 → 原图坐标：先按拉伸比缩回裁剪图大小，再过裁剪矩阵（整图时不过）。
// affine_trans_region 与 affine_trans_image 同属像素口径，两者的边界对得上。会抛 HException（调用方在 try 里）
HalconCpp::HObject regionToImage(const HalconCpp::HObject& hoRegion, const DlManifest& m, const DlCrop& crop);

// 20260930 ZJH 三个 DL 节点共用的推理会话：按节点参数读清单（目录或清单改了才重读）、核种类、载模型、核类别数、预处理 + 推理。
// 一个节点实例一份，只在工位线程上用
class DlSession {
public:
    // 20260930 ZJH 准备：目录（相对路径按配方目录解）→ 读清单 → 核种类 → 载模型 → 核类别数。失败 = 配置问题（节点报 ConfigError）
    bool prepare(const QString& strDirParam, DlKind expect, DlDevice dev, QString* pErr);
    // 20260930 ZJH 预处理 + 推理（prepare 成功之后）；失败 = 运行出错（节点报 Failed）
    bool infer(const HalconCpp::HObject& hoInput, HalconCpp::HTuple* pResult, QString* pErr);
    const DlManifest& manifest() const { return m_manifest; }
    QString deviceText() const { return m_cache.deviceText(); }
    int loadCount() const { return m_cache.loadCount(); }
    // 20260930 ZJH 模型给的类别号 → 类别名：按模型 class_ids 里的位置取清单的名字（位置 = 输出通道）；认不出就用号本身
    QString className(Hlong nClassId) const;
    // 20260930 ZJH 类别号在清单里的位置（分割按它跳过背景）；认不出 -1
    int classIndex(Hlong nClassId) const;
    // 20260930 ZJH 清单第 nIndex 个类别在模型里的号（分割按号从类别图里取区域）：模型报了 class_ids 取它，没报就是下标本身
    Hlong classIdAt(int nIndex) const;
private:
    DlManifest   m_manifest;          // 当前清单
    bool         m_bManifestOk = false;   // 清单读成功过
    QString      m_strManifestKey;    // 清单缓存键：目录 + manifest.json 的修改时间
    DlModelCache m_cache;             // 模型
};

}   // namespace quartz::tools::dl
