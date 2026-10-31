#pragma once
// 20260913 ZJH H1 P1：金字塔的 HALCON 侧（设计 §2 D-3/D-4/D-5）。职责只有两件：
//   ① 按需（懒）把某一层降采样出来；② 按瓦片把像素抠成一段可以直接喂给 glTexImage2D 的连续缓冲。
// 这里没有任何 QWidget、没有任何 GL——所以单元用例进程（只有 QCoreApplication）能直接跑它。
//
// 20260913 ZJH 本头文件 #include <HalconCpp.h>，它会传递包含 windows.h，其 <WinDef.h> 把 far/near
// 定义成空宏（参见 ViewGeometry.h 里同一条坑的详细说明）。因此**只有** ImagePyramid.cpp / GlImageView.cpp /
// TestTileGrid.cpp 这三个翻译单元包含它；任何包含本头文件的文件里不要出现叫 far / near 的变量名。
// HImage 作为成员必须有完整类型，无法像 ViewGeometry.h 那样只前置声明。
//
// 20260913 ZJH 底图生命周期（设计 D-10）：setImage 存的层 0 是入参的 FullDomain() 结果，它与入参
// **共享像素内存**（full_domain 只改定义域、不拷像素）。若入参的 HImage 引用的是相机帧池内存
// （abi::Frame::hoImage 就是这种），调用方必须在本对象存活期间持住那个 FramePtr，否则池块被回收后
// 这里就是悬垂读。GlImageView 通过持住 FramePtr 满足这条，见 GlImageView::setFrame。
// 20260929 ZJH 16 位显示之后分两种图：byte 图照上面，层 0 就是入参的 FullDomain()（零拷贝）；非 byte 图的层 0 是
// scale_image_max 新出的 8 位副本（独立 HALCON 对象，不引用池块），但**读数要原值**，入参的 FullDomain() 仍作为
// m_hoSource 留着——所以「调用方持住 FramePtr」这条对两种图都照旧成立，契约没有变（TestTileGrid 有一条用例钉住）。
#include "TileGrid.h"
#include <QByteArray>
#include <QCoreApplication>   // 20260930 ZJH 合并 main：缺省标签「底图」走翻译（与 PixelReadout 同一条译文）
#include <QSize>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include <HalconCpp.h>

namespace quartz::ui {

// 20260913 ZJH 多级分辨率金字塔。线程：只在一个线程里用（实际是主线程/渲染线程），内部无锁
class ImagePyramid {
public:
    ImagePyramid();  // 20261031 ZJH 构造：空金字塔，无图
    ~ImagePyramid();  // 20261031 ZJH 析构：各层 HImage 随之放掉引用

    // 20260913 ZJH 换底图：只记下层 0 与图幅，**不立刻**降采样（各层在第一次被取瓦片时才建）。
    // 只接受 8 位、1 或 3 通道的图；其余类型明确返回 false 并写 pErr——设计 §7 第四条：
    // 不支持就报错，绝不默默画错（16 位图当 8 位读会出现"半张图是噪声"的诡异画面）
    // 20260929 ZJH 16 位显示：「只接受 8 位」放宽为「显示层恒 8 位」——按像素类型分派：
    //   byte                                     → 原样（零拷贝；灰度即真值，设计 D-8）；
    //   int1 / int2 / uint2 / int4 / int8 / real → 最小..最大线性拉到 0..255 的 8 位副本（scale_image_max，int1 先无损转 int2），
    //       与 HalconView（HALCON 的 disp_obj）画面逐像素相同——三通道逐通道拉、常数图出 128 也一样（2026-09-29 实测）；
    //   direction / cyclic / complex / vector_field → 拒绝（方向码、相位、频域、光流不是亮度，拉伸没意义），pErr 点名类型。
    //   代价：非 byte 帧每张多一次整图转换，20 MP uint2 实测中位 7.0 ms；byte 帧不转，零开销。1 / 3 通道的限制不变
    bool setImage(const HalconCpp::HImage& hoImage, QString* pErr = nullptr);

    void clear();                                   // 丢掉所有层，回到无图状态
    bool valid() const { return m_nLevels > 0; }     // 有没有可画的底图
    int width() const { return m_nWidth; }           // 原图宽（层 0）
    int height() const { return m_nHeight; }         // 原图高（层 0）
    int channels() const { return m_nChannels; }     // 1 = mono8，3 = RGB8
    int levels() const { return m_nLevels; }         // 层数（含层 0）

    // 20260913 ZJH 取一块瓦片的像素：交织好的连续缓冲（mono8 每像素 1 字节；3 通道每像素 3 字节，R、G、B 顺序），
    // 行间无填充（行字节数 = 瓦片列数 × 通道数），正是 glTexImage2D 在 GL_UNPACK_ALIGNMENT=1 下要的布局。
    // pOutSize 回填这块瓦片的真实尺寸（右/下边缘不足一整块）。越界或未建成功返回 false
    bool tilePixels(const TileKey& key, QByteArray* pOut, QSize* pOutSize, QString* pErr = nullptr);

    // 20260913 ZJH H1 P2：读**层 0**（原始分辨率）单个像素，供鼠标读数用。
    // 必须读层 0 而不是当前显示层：读数是给量测人员看的真值，缩小时显示的是降采样结果，
    // 报那个值等于报了一个被平均过的数——在半导体量测界面上这是会误导判断的错。
    // arrOut 收 1 或 3 个分量（按 channels()），越界返回 false
    // 20260929 ZJH 出参由 quint8 改为 double：16 位 / 浮点图的原值装不进一个字节（uint2 到 65535、int2 / real 可为负、real 带小数）
    // 20260929 ZJH 16 位显示：读的是**原图**（m_hoSource），不是层 0——非 byte 图的层 0 是拉伸后的 8 位副本，读它等于
    // 报了个被重映射过的数。取法与 HalconView 相同（GetGrayval），两个引擎的读数一致
    bool pixelAt(int nRow, int nCol, double arrOut[3], int* pOutChannels) const;

    // 20260929 ZJH 工位格读数：鼠标所在的图像坐标（行, 列，可带小数）→ 读数文字，写法与 HalconView / 编辑器预览条同一套
    //（pixelReadoutText：「底图 W×H · x 列 y 行 · 灰度 v」，三通道「RGB a,b,c」；值是原图真值，16 位报 16 位的数）。
    //   · 取整用 floor：GL 视图里像素 (r, c) 占 [r, r+1)（GlImageView::emitCursorReadout 的既有口径）。HalconView 按像素中心四舍五入，
    //     两个引擎在像素边界上可能差一格——各按各的画法取，是 09-23 记下的半像素口径差，这里不动；
    //   · bInside = false（鼠标不在控件上），或落在图外（留白带、NaN）：只报尺寸；
    //   · 无图：空串（调用方据此清空标签）。
    // 纯函数（不碰 GL / QWidget），单元用例直接照
    QString readoutText(double dRow, double dCol, bool bInside, const QString& strLabel = QCoreApplication::translate("quartz::ui::PixelReadout", "底图")) const;

    // 20260913 ZJH 统计（bench 用）：已经真正降采样出来的层数与它们合计占的字节数
    int builtLevelCount() const;
    quint64 builtBytes() const { return m_nBuiltBytes; }  // 20261031 ZJH 已建各层合计占的字节数

private:
    // 20260913 ZJH 确保第 nLevel 层已建好：递归保证 nLevel-1 在手，再从它降采样一级
    bool ensureLevel(int nLevel, QString* pErr);

    QVector<HalconCpp::HImage> m_vecLevels;   // 各层图像（下标 = 层号），未建的位置是未初始化的 HImage
    // 20260929 ZJH 原图（入参的 FullDomain()），读数专用：非 byte 图的层 0 是拉伸副本，真值只能从这里读。
    // byte 图时它与层 0 是同一个对象（HALCON 引用计数，不多占内存）；可能引用相机池块——寿命约定见头注
    HalconCpp::HImage          m_hoSource;
    QVector<bool>              m_vecBuilt;    // 各层是否已建（HImage 自己没有"空"的可靠判据，单独记）
    int     m_nWidth = 0;                     // 原图宽
    int     m_nHeight = 0;                    // 原图高
    int     m_nChannels = 0;                  // 通道数（1 或 3）
    int     m_nLevels = 0;                    // 层数，0 = 无图
    quint64 m_nBuiltBytes = 0;                // 已建各层的像素字节合计
};

}
