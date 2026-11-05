// 20260913 ZJH H1 P1：金字塔 HALCON 侧的实现。见 ImagePyramid.h 头注的职责与生命周期约定。
#include "ImagePyramid.h"
#include "PixelReadout.h"   // 20260929 ZJH 工位格读数：出字与 HalconView 同一个 pixelReadoutText
#include <algorithm>
#include <cmath>     // 20260929 ZJH std::floor：读数取像素下标
#include <cstring>   // std::memcpy
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 的类型，省去前缀

namespace quartz::ui {
namespace {

// 20260913 ZJH 单通道图的像素起点与行间距。把 GetImagePointer1Rect 的五个出参收到一个结构里，
// 免得每个调用点摆五个局部变量。**为什么用 Rect 版而不是 GetImagePointer1**（设计 D-5）：
// 只有 Rect 版显式给出 VerticalPitch（行间字节距）与 BitsPerPixel，不必假设"行紧密相连、每像素 1 字节"
struct ChannelPtr {
    // 20260913 ZJH hoChannel 必须跟着指针一起留在作用域里：access_channel 返回的是与母图**共享像素**的
    // 单通道图，虽然母图在我们手里（m_vecLevels 持着）理论上足够保命，但"指针的来源对象已经析构"这种
    // 写法在 HALCON 的引用计数下是纸面上的运气。把它一起存下来，指针的生命期就不再依赖这份运气
    HalconCpp::HImage hoChannel;
    const quint8* pData = nullptr;   // 第一个像素
    Hlong nWidth = 0, nHeight = 0;   // Rect 版给出的尺寸（= 定义域的最小外接矩形）
    Hlong nVerticalPitch = 0;        // 相邻两行之间的字节距
    Hlong nBitsPerPixel = 0;         // 每像素位数，本类只认 8
};

// 20260913 ZJH 取第 nChannel（1 基，与 HALCON 一致）个通道的像素指针。失败时写 pErr 返回 false
bool channelPointer(const HImage& hoImage, Hlong nChannel, ChannelPtr* pOut, QString* pErr) {
    // 20260913 ZJH 先抽单通道：多通道图直接调 GetImagePointer1Rect 语义不明确，抽出来没有额外拷贝
    // （access_channel 返回的是共享同一块像素的单通道图）
    pOut->hoChannel = hoImage.AccessChannel(nChannel);
    Hlong nHorizontalBitPitch = 0;  // 20261031 ZJH 水平位距出参，只用来核每像素是不是 8 位
    // 20261031 ZJH 取像素起点，同时拿到尺寸、行间字节距与位深
    void* pRaw = pOut->hoChannel.GetImagePointer1Rect(&pOut->nWidth, &pOut->nHeight,
                                                      &pOut->nVerticalPitch, &nHorizontalBitPitch,
                                                      &pOut->nBitsPerPixel);
    if (pRaw == nullptr) {                                  // 理论上不该发生，发生了也别往下走
        if (pErr) *pErr = QStringLiteral("取图像数据指针失败（通道 %1）").arg(static_cast<int>(nChannel));   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;  // 20261031 ZJH 拿不到指针，调用方别往下走
    }
    // 20260913 ZJH 只认 8 位、且水平方向也是一像素 8 位（hbit=8）。位图/16 位图在这里拦住，
    // 不进到下面的 memcpy——否则会按 1 字节步长读 2 字节数据，画出"半张噪声"
    // 20260929 ZJH 16 位显示之后这里只会见到显示层（displayLayerFor 的产物，恒 8 位），这道检查退为防御
    if (pOut->nBitsPerPixel != 8 || nHorizontalBitPitch != 8) {
        if (pErr) {  // 20261031 ZJH 调用方要错误说明才写
            *pErr = QStringLiteral("只支持 8 位像素，本图每像素 %1 位（水平位距 %2）")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                        .arg(static_cast<int>(pOut->nBitsPerPixel)).arg(static_cast<int>(nHorizontalBitPitch));
        }
        return false;  // 20261031 ZJH 位深不对，拒绝
    }
    pOut->pData = static_cast<const quint8*>(pRaw);  // 20261031 ZJH 记下第一个像素的地址
    return true;       // 20261031 ZJH 指针与行距都已就位
}

// 20260929 ZJH 16 位显示：给金字塔备「显示层 0」——恒为 8 位（取瓦片按 1 字节步长读、GL 按 GL_R8 / GL_RGB8 上传）。
// 返回 false = 本类不显示这种像素类型，pErr 点名类型。分派的理由见 ImagePyramid.h 的 setImage 注释。
// 不像浓淡 / 读码那样再接一次 ConvertImageType("byte")：scale_image_max 的输出恒为 byte（文档 Attention 段原话，
// 2026-09-29 探针也证实），多接那一次在 20 MP 上白花约 0.3 ms/帧，映射完全相同
bool displayLayerFor(const HImage& hoFull, HImage* pOut, QString* pErr) {
    const QString strType = QString::fromUtf8(hoFull.GetImageType()[0].S().Text());   // HALCON 像素类型名（各通道同型）
    if (strType == QLatin1String("byte")) {            // 20261031 ZJH 8 位无符号图
        // 20260929 ZJH 8 位无符号：灰度即真值，原样用（与源图共享像素，零拷贝，设计 D-10）
        *pOut = hoFull;
        return true;                                   // 显示层就是原图
    }
    // 20261031 ZJH 16 位、32 位、64 位整数与浮点图：都能直接线性拉伸
    if (strType == QLatin1String("int2") || strType == QLatin1String("uint2") || strType == QLatin1String("int4")
        || strType == QLatin1String("int8") || strType == QLatin1String("real")) {
        // 20260929 ZJH scale_image_max 直接收的数值类型：各通道按自己的最小..最大线性拉到 0..255，出一张新的 byte 图
        //（不引用源图像素）。与 HalconView 的 disp_obj 同一映射，也与浓淡检测的熵、读码的 8 位副本同一口径
        *pOut = hoFull.ScaleImageMax();
        return true;                                   // 显示层是独立副本
    }
    if (strType == QLatin1String("int1")) {            // 20261031 ZJH 有符号 8 位图
        // 20260929 ZJH 有符号 8 位：scale_image_max 不收 int1（#9001），先无损转 int2 再拉
        *pOut = hoFull.ConvertImageType("int2").ScaleImageMax();
        return true;                                   // 显示层是独立副本
    }
    // 20260929 ZJH 其余是语义类型（direction 方向码、cyclic 相位、complex 频域、vector_field 光流）：不是亮度，
    // 拉伸没有意义，也不会是相机帧——明确拒绝并点名，免得现场只看到一句「HALCON 异常 #9001」
    if (pErr) {
        *pErr = QCoreApplication::translate("quartz::ui::ImagePyramid", "不支持的像素类型 %1（只显示 byte / int1 / int2 / uint2 / int4 / int8 / real）").arg(strType);  // 20261031 ZJH 点名这种类型不支持
    }
    return false;                                      // 调用方据此拒绝这张图
}

}   // namespace

ImagePyramid::ImagePyramid() = default;  // 20261031 ZJH 构造：空金字塔
ImagePyramid::~ImagePyramid() = default;  // 20261031 ZJH 析构：各层引用随成员析构放掉

// 20261031 ZJH 放掉全部层与原图引用，回到无图状态
void ImagePyramid::clear() {
    m_vecLevels.clear();     // HImage 是 HALCON 引用计数的，clear 即释放这一份引用
    m_hoSource = HImage();   // 20260929 ZJH 放掉读数用的原图引用：它可能引用相机池块，无图时不该再扣着
    m_vecBuilt.clear();      // 20261031 ZJH 各层建没建的标记一起清
    m_nWidth = m_nHeight = m_nChannels = m_nLevels = 0;  // 20261031 ZJH 尺寸、通道数、层数归零
    m_nBuiltBytes = 0;       // 20261031 ZJH 已建字节数归零
}

// 20261031 ZJH 已经建好的层数
int ImagePyramid::builtLevelCount() const {
    int nCount = 0;                       // 20261031 ZJH 计数器
    for (bool bBuilt : m_vecBuilt) {      // 逐层数已建的
        if (bBuilt) ++nCount;             // 20261031 ZJH 建好了就数一个
    }
    return nCount;                        // 20261031 ZJH 交回已建层数
}

// 20261031 ZJH 换底图：验通道与像素格式，记下层 0 与图幅，其余层用到时再建
bool ImagePyramid::setImage(const HImage& hoImage, QString* pErr) {
    clear();                              // 先回到干净状态：中途失败时对象必须是"无图"而不是半套旧图
    try {  // 20261031 ZJH HALCON 调用都包在异常里，失败转成返回值
        if (!hoImage.IsInitialized()) {    // 未初始化的 HImage（上游读图失败时会出现）
            if (pErr) *pErr = QStringLiteral("底图未初始化");   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;                  // 20261031 ZJH 无图可用
        }
        const Hlong nChannels = hoImage.CountChannels()[0].L();  // 20261031 ZJH 取通道数
        if (nChannels != 1 && nChannels != 3) {     // 2 通道、4 通道（含 alpha）本阶段不做
            if (pErr) *pErr = QStringLiteral("只支持 1 或 3 通道，本图 %1 通道").arg(static_cast<int>(nChannels));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;  // 20261031 ZJH 通道数不支持
        }
        Hlong nW = 0, nH = 0;                       // 20261031 ZJH 原图宽高
        hoImage.GetImageSize(&nW, &nH);             // 原图尺寸（层 0）
        if (nW <= 0 || nH <= 0) {                   // 20261031 ZJH 宽或高非法时
            if (pErr) *pErr = QStringLiteral("图幅非法：%1×%2").arg(static_cast<int>(nW)).arg(static_cast<int>(nH));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;  // 20261031 ZJH 图幅非法，拒绝
        }

        // 20260913 ZJH 层 0 存 FullDomain()（设计 D-5）：定义域被裁过的图，GetImagePointer1Rect 给的是
        // **域的最小外接矩形**，尺寸与坐标原点都会与 GetImageSize 不一致，整幅图的坐标系就此偏移一个未知量。
        // full_domain 只改域不拷像素，代价可忽略，却把这类歧义一次消掉
        const HImage hoFull = hoImage.FullDomain();

        // 20260929 ZJH 16 位显示：层 0 = 显示层（恒 8 位）。byte 原样；数值类型拉伸出独立副本；语义类型拒绝。
        // 放在全域之后：scale_image_max 按定义域取最小..最大，全域才与整幅画面、与 HalconView 的口径一致
        HImage hoDisplay;
        if (!displayLayerFor(hoFull, &hoDisplay, pErr)) return false;   // 不支持的类型：对象保持「无图」

        // 20260913 ZJH 在真正接受这张图之前先验一次像素格式：拿通道 1 探一下位深。
        // 放在这里而不是等第一次取瓦片：setImage 返回 true 之后调用方就会去画，
        // 到那时才报"不支持 16 位"已经晚了（画面已经黑了一帧，而且错误从 paint 里冒出来很难归因）
        // 20260929 ZJH 探的是显示层：转换之后恒为 8 位，这一步退为防御（比如 scale_image_max 将来改了输出类型）
        ChannelPtr probe;
        if (!channelPointer(hoDisplay, 1, &probe, pErr)) return false;  // 20261031 ZJH 探不到像素指针就拒绝
        if (probe.nWidth != nW || probe.nHeight != nH) {                // 20261031 ZJH 定义域矩形与图幅不一致时
            // 20260913 ZJH FullDomain 之后理论上不会再有差异；真出现就说明这张图有本类没预料到的结构，
            // 宁可拒绝也不要按错的尺寸去切瓦片
            if (pErr) {
                *pErr = QStringLiteral("定义域矩形 %1×%2 与图幅 %3×%4 不一致")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                            .arg(static_cast<int>(probe.nWidth)).arg(static_cast<int>(probe.nHeight))
                            .arg(static_cast<int>(nW)).arg(static_cast<int>(nH));
            }
            return false;  // 20261031 ZJH 拒绝这张图
        }

        m_nWidth = static_cast<int>(nW);                    // 20261031 ZJH 记下原图宽
        m_nHeight = static_cast<int>(nH);                   // 20261031 ZJH 记下原图高
        m_nChannels = static_cast<int>(nChannels);          // 20261031 ZJH 记下通道数
        m_nLevels = pyramidLevels(m_nWidth, m_nHeight);     // 层数由纯逻辑层定义，两边同一个出处
        m_vecLevels.resize(m_nLevels);                  // 20261031 ZJH 每层一个位置，先空着
        m_vecBuilt = QVector<bool>(m_nLevels, false);   // 20260913 ZJH 用 (size, value) 构造，不用 assign（Qt 版本差异）
        m_vecLevels[0] = hoDisplay;                         // 20260929 ZJH 层 0 = 显示层（byte 图就是原图全域，零拷贝）
        m_hoSource = hoFull;                                // 20260929 ZJH 原图留作读数（非 byte 图的层 0 是拉伸副本）
        m_vecBuilt[0] = true;  // 20261031 ZJH 层 0 已就位
        m_nBuiltBytes = static_cast<quint64>(m_nWidth) * m_nHeight * m_nChannels;   // 层 0 本来就在，照实记
        return true;           // 20261031 ZJH 换图成功
    } catch (HException& ex) {  // 20261031 ZJH HALCON 抛异常时转成错误串
        // 20260913 ZJH 项目约定：所有 HALCON 调用都转成返回值/错误串，不让异常穿出界面层
        clear();
        if (pErr) *pErr = QStringLiteral("HALCON 异常：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text()));   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;  // 20261031 ZJH 换图失败，对象已回到无图
    }
}

// 20261031 ZJH 确保第 nLevel 层已建好，没建就从上一层降采样一级
bool ImagePyramid::ensureLevel(int nLevel, QString* pErr) {
    if (nLevel < 0 || nLevel >= m_nLevels) {                 // 层号越界
        if (pErr) *pErr = QStringLiteral("层号越界：%1（共 %2 层）").arg(nLevel).arg(m_nLevels);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;  // 20261031 ZJH 层号越界，失败
    }
    if (m_vecBuilt[nLevel]) return true;                     // 已建，直接用（这是最常走的一支）

    // 20260913 ZJH 逐级减半而不是一步从层 0 直接缩到目标层：一是每级只缩 2 倍时 "weighted" 的平均
    // 质量最好（一步缩 32 倍要在巨大的核上平均，HALCON 的实现不保证等价），二是中间层多半马上也要用到
    // （缩放是连续手势，用户会一路经过这些层），建出来就留着
    if (!ensureLevel(nLevel - 1, pErr)) return false;

    const QSize szTarget = levelSize(m_nWidth, m_nHeight, nLevel);   // 目标尺寸的唯一出处（设计 D-3）
    try {  // 20261031 ZJH 降采样可能抛 HALCON 异常
        const HImage& hoPrev = m_vecLevels[nLevel - 1];              // 20261031 ZJH 上一层，刚确保过已建
        HImage hoNext;  // 20261031 ZJH 降采样出来的这一层
        try {           // 20261031 ZJH 先试面积平均插值
            // 20260913 ZJH 首选 "weighted"：缩小时的面积平均（抗锯齿）。总览图上晶粒细纹用最近邻会抖成
            // 摩尔纹甚至整行抽掉划片道——那等于在总览里撒谎（设计 D-4）
            hoNext = hoPrev.ZoomImageSize(szTarget.width(), szTarget.height(), "weighted");
        } catch (HException&) {  // 20261031 ZJH 插值名不认就退到最近邻
            // 20260913 ZJH 回落最近邻：插值名在不同 HALCON 版本间有增删，宁可画得糙一点也不能让视图黑屏
            hoNext = hoPrev.ZoomImageSize(szTarget.width(), szTarget.height(), "constant");
        }
        m_vecLevels[nLevel] = hoNext;  // 20261031 ZJH 存下新建的这一层
        m_vecBuilt[nLevel] = true;     // 20261031 ZJH 标记已建
        m_nBuiltBytes += static_cast<quint64>(szTarget.width()) * szTarget.height() * m_nChannels;  // 20261031 ZJH 计入已建字节数
        return true;                   // 20261031 ZJH 建好了
    } catch (HException& ex) {         // 20261031 ZJH 降采样失败时
        if (pErr) {                    // 20261031 ZJH 调用方要错误说明才写
            *pErr = QStringLiteral("建第 %1 层（%2×%3）失败：%4")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                        .arg(nLevel).arg(szTarget.width()).arg(szTarget.height())
                        .arg(QString::fromUtf8(ex.ErrorMessage().Text()));
        }
        return false;  // 20261031 ZJH 这一层建不出来
    }
}

// 20261031 ZJH 取原图某像素各通道的原值，越界或取不到返回假
bool ImagePyramid::pixelAt(int nRow, int nCol, double arrOut[3], int* pOutChannels) const {
    if (arrOut == nullptr) return false;  // 20261031 ZJH 出参为空，没法交值
    // 20260913 ZJH 越界静默返回 false（不写 pErr）：鼠标划出图外是每秒都在发生的正常事件，不是错误
    if (!valid() || nRow < 0 || nCol < 0 || nRow >= m_nHeight || nCol >= m_nWidth) return false;
    if (m_vecBuilt.isEmpty() || !m_vecBuilt[0]) return false;  // 20261031 ZJH 层 0 还没就位
    if (!m_hoSource.IsInitialized()) return false;   // 20260929 ZJH 原图不在（valid() 时理论上必在）：不报读数
    try {  // 20261031 ZJH 取灰度值可能抛 HALCON 异常
        // 20260929 ZJH 16 位显示：读**原图**而不是层 0——非 byte 图的层 0 是拉伸副本。改用 GetGrayval（HalconView 同一取法）：
        // 任何像素类型都给原值，多通道一次给齐每个通道；原来的 GetImagePointer1Rect 路子对 int2 / real 等直接抛 #9001
        const HTuple htVal = m_hoSource.GetGrayval(static_cast<Hlong>(nRow), static_cast<Hlong>(nCol));
        if (htVal.Length() < m_nChannels) return false;   // 分量不够（不该发生）：宁可不报，也不报半个
        for (int nCIdx = 0; nCIdx < m_nChannels; ++nCIdx) {   // 逐通道取
            arrOut[nCIdx] = htVal[nCIdx].D();                // 整数类型也按 double 取（D() 会转换）
        }
    } catch (HException&) {  // 20261031 ZJH 读不到值
        return false;      // 20260913 ZJH 读数失败就不显示读数，绝不让它把整帧绘制掀翻
    }
    if (pOutChannels) *pOutChannels = m_nChannels;  // 20261031 ZJH 告诉调用方有几个分量
    return true;           // 20261031 ZJH 读到了
}

// 20261031 ZJH 按鼠标位置出一句读数文字：图幅、行列与原图灰度，无图返回空串
QString ImagePyramid::readoutText(double dRow, double dCol, bool bInside, const QString& strLabel) const {
    if (!valid()) return QString();   // 20260929 ZJH 无图：空串，调用方据此清空标签
    // 20260929 ZJH 先比范围再取整：NaN 在任何比较下都为假，自然落到「图外」；也免得对一个极大的 double 先 floor
    // 再转 int（越界的浮点转整数是未定义行为）。行 / 列恰好等于高 / 宽已经出界（像素下标到高 - 1 / 宽 - 1）
    const bool bOnImage = bInside && dRow >= 0.0 && dCol >= 0.0 && dRow < m_nHeight && dCol < m_nWidth;
    int nRow = 0;                     // 像素行下标（只在图上时有意义）
    int nCol = 0;                     // 像素列下标
    QVector<double> vecVals;          // 该像素各通道的原值（读原图，不是拉伸后的显示值）
    if (bOnImage) {                   // 20261031 ZJH 鼠标落在图上才取像素
        // 20260929 ZJH floor：GL 视图里像素 (r, c) 占 [r, r+1)，与 GlImageView::emitCursorReadout 同一口径
        nRow = static_cast<int>(std::floor(dRow));
        nCol = static_cast<int>(std::floor(dCol));        // 20261031 ZJH 列下标同样取整
        double arrVals[3] = {0.0, 0.0, 0.0};   // pixelAt 的出参：1 或 3 个分量
        int nChannels = 0;                     // 实际分量数
        if (pixelAt(nRow, nCol, arrVals, &nChannels)) {   // 取不到值时只报坐标（pixelReadoutText 的既有约定）
            for (int nCIdx = 0; nCIdx < nChannels; ++nCIdx) vecVals.push_back(arrVals[nCIdx]);   // 逐通道收
        }
    }
    // 20260929 ZJH 出字交给与 HalconView / 编辑器预览条同一个函数：两个引擎的读数长得一模一样
    return pixelReadoutText(m_nWidth, m_nHeight, bOnImage, nRow, nCol, vecVals, strLabel);
}

// 20261031 ZJH 取一块瓦片的像素，按通道交织成连续字节，供 GL 上传
bool ImagePyramid::tilePixels(const TileKey& key, QByteArray* pOut, QSize* pOutSize, QString* pErr) {
    if (pOut == nullptr || pOutSize == nullptr) return false;    // 调用方必须给两个出参
    if (!valid()) {  // 20261031 ZJH 没有底图时
        if (pErr) *pErr = QStringLiteral("没有底图");   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;  // 20261031 ZJH 没图可取
    }
    const TileRect rect = tileBounds(key, m_nWidth, m_nHeight);  // 这块瓦片在它那一层的像素范围
    if (rect.isEmpty()) {  // 20261031 ZJH 瓦片键越界时
        if (pErr) *pErr = QStringLiteral("瓦片越界：层 %1 行 %2 列 %3").arg(key.nLevel).arg(key.nRow).arg(key.nCol);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;      // 20261031 ZJH 这块不存在
    }
    if (!ensureLevel(key.nLevel, pErr)) return false;            // 该层还没建就现建

    const int nTileW = rect.width();                             // 本块真实列数（边缘块会不足 512）
    const int nTileH = rect.height();                            // 本块真实行数
    const int nCh = m_nChannels;  // 20261031 ZJH 通道数，决定交织步长
    pOut->resize(static_cast<qsizetype>(nTileW) * nTileH * nCh);  // 交织后的总字节数
    quint8* pDst = reinterpret_cast<quint8*>(pOut->data());      // 20261031 ZJH 输出缓冲区的写入起点

    try {  // 20261031 ZJH 取像素指针可能抛 HALCON 异常
        const HImage& hoLevel = m_vecLevels[key.nLevel];         // 20261031 ZJH 这块瓦片所在的那一层
        for (int nCIdx = 0; nCIdx < nCh; ++nCIdx) {              // 逐通道取指针再交织写出
            ChannelPtr src;  // 20261031 ZJH 这个通道的像素指针与行距
            if (!channelPointer(hoLevel, nCIdx + 1, &src, pErr)) return false;   // HALCON 通道是 1 基
            for (int nY = 0; nY < nTileH; ++nY) {                // 逐行搬
                // 20260913 ZJH 源行起点：用 HALCON 给的真实行间距（VerticalPitch），不用"宽度×字节数"猜
                const quint8* pSrcRow = src.pData + static_cast<qsizetype>(rect.nRow0 + nY) * src.nVerticalPitch
                                        + rect.nCol0;
                if (nCh == 1) {  // 20261031 ZJH 单通道
                    // 20260913 ZJH 单通道：整行一次 memcpy，这是最热的一条路径（mono8 工业相机的常态）
                    std::memcpy(pDst + static_cast<qsizetype>(nY) * nTileW, pSrcRow, static_cast<size_t>(nTileW));
                } else {         // 20261031 ZJH 三通道
                    // 20260913 ZJH 三通道：HALCON 是分离平面存储，GL 要交织，只能逐像素散写
                    quint8* pDstRow = pDst + static_cast<qsizetype>(nY) * nTileW * nCh + nCIdx;
                    // 20261031 ZJH 逐像素写到交织后的位置
                    for (int nX = 0; nX < nTileW; ++nX) {
                        pDstRow[static_cast<qsizetype>(nX) * nCh] = pSrcRow[nX];  // 20261031 ZJH 隔通道数步长写一个字节
                    }
                }
            }
        }
    } catch (HException& ex) {  // 20261031 ZJH 取像素失败时
        if (pErr) *pErr = QStringLiteral("取瓦片像素失败：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text()));   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;  // 20261031 ZJH 这块取不出来
    }

    *pOutSize = QSize(nTileW, nTileH);  // 20261031 ZJH 交出这块的真实宽高
    return true;                        // 20261031 ZJH 取到了
}

}
