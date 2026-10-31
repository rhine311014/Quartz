#pragma once
// 20260913 ZJH H1 P1：GPU 瓦片图像视图（设计 §2 D-1/D-6/D-7/D-8/D-9/D-10）。
// 与 HalconView 的分野：HalconView 每次重绘让 HALCON 把**整幅图**按可视矩形重采样一遍（代价随原图面积增长），
// 本类每次重绘只把**可见的那几块瓦片**贴到屏幕上（代价随屏幕面积增长）。16384² 的图放大到 100:1 时，
// 前者每帧触 256 MB，后者触几块 512² 瓦片、命中缓存后零上传。
//
// 交互语义**完全复用** ViewGeometry（设计 D-9）：fitRect / zoomRect / panRect / resizeRect / widgetToImage
// 与 HalconView 是同一套函数同一批用例，"鼠标指着的像素不动""一甩不丢图""resize 保住缩放级别与中心"
// 两条路径逐字一致。本类不自己发明任何一条交互规则。
//
// 本头文件因 ImagePyramid.h 间接含 <HalconCpp.h>（→ windows.h → far/near 空宏），与 HalconView.h 同例；
// 包含本头文件的翻译单元里不要出现叫 far / near 的变量名。
#include "Frame.h"          // abi::FramePtr（实况帧要持住它才不悬垂，见下 setFrame）
#include "ImagePyramid.h"
#include "RecordView.h"     // 20260913 ZJH H1 P3：showRecord 的入参（帧 + 显示包），与 HalconView 同一条契约
#include "TileGrid.h"
#include <QHash>
#include <QList>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWidget>
#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QVector>

class QOpenGLShaderProgram;       // 20260913 ZJH 前置声明即可：成员是指针，实现文件才需要完整类型
class QOpenGLVertexArrayObject;   // 20261031 ZJH 前置声明：顶点数组对象，成员是指针
class QOpenGLBuffer;              // 20261031 ZJH 前置声明：顶点缓冲，成员是指针
class QPainter;                   // 20260913 ZJH H1 P2：paintOverlays 的入参，只用引用，前置声明够

namespace quartz::ui {

// 20260913 ZJH 每帧最多上传的瓦片块数。这是"不卡顿"的硬机制（不是调优）：第一次平移进没看过的区域时，
// 可见瓦片可能全部未命中，不设上限就会在一帧里搬几十兆，那一帧必然超时。超出上限的块本帧不画，
// 改由底层总览层兜住（见 paintGL 的两层绘制），并立刻再请求一次重绘接着传——表现为"先糊后清"，
// 而不是"卡一下再出来"
constexpr int kMaxUploadsPerPaint = 12;

// 20260913 ZJH 纹理缓存缺省预算（字节）。256 MB 对现代显卡/集显都不算多，够装满一屏 1:1 的瓦片加好几层总览
constexpr quint64 kDefaultTextureBudget = 256ull << 20;

// 20261031 ZJH GPU 瓦片图像视图：只把可见瓦片贴上屏，交互规则全用 ViewGeometry
class GlImageView : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    // 20260913 ZJH 运行统计：bench 靠它给出上传字节数、缓存命中率、逐帧绘制耗时；
    // 将来接进产品界面后也可以挂到统计面板上
    struct Stats {
        quint64 nUploads = 0;        // 累计上传瓦片块数
        quint64 nUploadBytes = 0;    // 累计上传字节数
        quint64 nCacheHits = 0;      // 缓存命中次数
        quint64 nCacheMisses = 0;    // 未命中次数（= 需要上传的次数）
        quint64 nDeferred = 0;       // 因每帧上传上限被推到下一帧的块数
        quint64 nEvicted = 0;        // 被预算淘汰掉的块数
        quint64 nTexBytes = 0;       // 当前缓存占用字节数
        int     nTexCount = 0;       // 当前缓存块数
        int     nPaints = 0;         // paintGL 被调用次数
        int     nLastLevel = -1;     // 最近一帧用的金字塔层
        int     nLastTiles = 0;      // 最近一帧的可见瓦片数
        double  dLastPaintMs = 0.0;  // 最近一帧绘制耗时（毫秒）
        double  dMaxPaintMs = 0.0;   // 历次最大绘制耗时
    };

    explicit GlImageView(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：要 3.3 Core 格式、开鼠标跟踪、订阅主题，GL 资源到 initializeGL 才建
    ~GlImageView() override;  // 20261031 ZJH 析构：在自己的上下文里删纹理、着色器与顶点对象

    // 20260913 ZJH 实况帧入口（设计 D-10）：**本类持住 FramePtr**，因为 Frame::hoImage 可能引用相机帧池内存，
    // 池块的存活靠 Frame 的 pKeepAlive；只存 HImage 会在池块回收后变成悬垂读（Frame.h 明文警告过这件事）。
    // 深拷贝 256 MB/帧不可接受，所以持帧而不是拷像素
    bool setFrame(const abi::FramePtr& pFrame, QString* pErr = nullptr);
    // 20260913 ZJH 静态图入口：像素由 HALCON 自己管（读盘得到的图、训练参考图等），调用方保证其存活到下次换图
    bool setStaticImage(const HalconCpp::HImage& hoImage, QString* pErr = nullptr);
    void clear();                                   // 丢图、丢纹理、涂背景色

    // 20260913 ZJH H1 P3：节流器每 100 ms 喂一条记录。**逐条对齐 HalconView::showRecord 的契约**
    // （那边每一条都是终审裁定过的，两条路径行为必须一致，否则换引擎就是换行为）：
    //   ① 冻结或静态图会话期间**直接返回**——底图与叠加要一起冻住，否则会出现"图是第 3 帧、框是第 4 帧"
    //      的画面，操作员最自然的结论是"这个算子在乱量"；
    //   ② view.pFrame 可能为空（桥的在途上限只送计数不送像素），此时**保留原帧**而不是清空，
    //      清了会以 10 Hz 闪黑；
    //   ③ 只有图幅变了才重新适配，否则保持当前视野——实况下每帧重置缩放等于没法放大看
    void showRecord(const RecordView& view);
    void setFrozen(bool bFrozen);  // 20261031 ZJH 冻结或解冻：冻结时不接收新帧
    bool frozen() const { return m_bFrozen; }  // 20261031 ZJH 当前是否冻结
    abi::FramePtr currentFrame() const { return m_pFrame; }  // 20261031 ZJH 当前持着的实况帧，静态图会话时为空

    bool hasImage() const { return m_pyramid.valid(); }      // 20261031 ZJH 有没有底图
    int imageWidth() const { return m_pyramid.width(); }     // 20261031 ZJH 底图宽，单位像素
    int imageHeight() const { return m_pyramid.height(); }   // 20261031 ZJH 底图高，单位像素
    int pyramidLevelCount() const { return m_pyramid.levels(); }  // 20261031 ZJH 金字塔层数
    quint64 pyramidBytes() const { return m_pyramid.builtBytes(); }  // 20261031 ZJH 金字塔已建各层合计字节数

    void fitToWindow();                             // 整幅图落进视图并居中（ViewGeometry::fitRect）
    void setZoom1to1();                             // 一个图像像素 = 一个**物理**像素，中心不动
    // 20260913 ZJH 以图像点为锚缩放，dFactor < 1 放大。bench 用它编程复现"连续滚轮"手势；
    // 滚轮事件内部也走这一条，保证手动与编程两条路完全同构
    void zoomBy(double dFactor, double dAnchorRow, double dAnchorCol);
    void panByImage(double dDeltaRow, double dDeltaCol);   // 按图像像素平移（ViewGeometry::panRect）
    ViewRect part() const { return m_part; }        // 当前可视矩形（图像坐标）
    double imagePixelsPerScreenPixel() const;       // 当前缩放比（> 1 缩小，< 1 放大）

    void setTextureBudgetBytes(quint64 nBytes);     // 改纹理预算（立刻按新预算淘汰）
    quint64 textureBudgetBytes() const { return m_nBudgetBytes; }  // 20261031 ZJH 当前纹理预算，单位字节

    // ---- 20260913 ZJH H1 P2：叠加层与看图工具 ----
    // 20260913 ZJH 叠加图元（算子给的图像坐标，与 HalconView 吃的是同一份 DisplayPack::overlays）。
    // 画法用 QPainter 而不是自己写 GL 线段/圆/文字着色器：文字要字形栅格化与排版，自己写等于重造半个字体引擎；
    // QPainter 在 QOpenGLWidget 上走的是 GL 后端（硬件加速），抗锯齿线与文字都现成。代价是每帧多一次
    // QPainter 状态机开销，实测见设计 §10 的叠加层耗时一行
    void setOverlays(const QVector<abi::OverlayItem>& vecOverlays);
    void clearOverlays();  // 20261031 ZJH 清掉全部叠加图元
    void setNodeFilter(const QString& strNode);     // 空串 = 画全部节点的图元（与 HalconView 同语义）

    void setCrosshairVisible(bool bVisible);        // 十字线跟随鼠标
    // 20261007 ZJH P2-5b 手动选点的落点标记（图像坐标：行、列）；bShow 假 = 去掉。画在叠加之上（与 HalconView::setPickMarker 同形）
    void setPickMarker(bool bShow, double dRow, double dCol);
    bool crosshairVisible() const { return m_bCrosshair; }  // 20261031 ZJH 十字线开没开
    // 20260913 ZJH 两点测距（U-02）：开着时左键点两下量距离，右键清除。结果是**图像像素**；
    // M5 标定落地后这里会多一个 mm 读数，那时再改（现在给 mm 等于凭空捏一个比例）
    void setMeasureMode(bool bOn);
    bool measureMode() const { return m_bMeasure; }  // 20261031 ZJH 两点测距模式开没开
    void clearMeasure();  // 20261031 ZJH 清掉已点的测距端点
    double measureDistance() const;                 // 未点满两点时返回 -1

    // 20260913 ZJH 截图：存的是 GL 帧缓冲（含叠加层），不是屏幕抓图，所以窗口被别的窗口挡住也照样正确。
    // **不可在 paintGL 里调**（grabFramebuffer 自己要触发一次绘制）
    bool saveScreenshot(const QString& strPath);

    // 20260913 ZJH bench 专用：绘制末尾插一次 glFinish 再停表，让耗时包含 GPU 真正画完的时间。
    // 产线上**不要**开：glFinish 会把 CPU 与 GPU 串起来，白丢并行度
    void setSyncPaint(bool bSync) { m_bSyncPaint = bSync; }

    Stats stats() const { return m_stats; }          // 20261031 ZJH 交回运行统计的一份拷贝
    void resetStats();  // 20261031 ZJH 运行统计清零
    QString glInfo() const { return m_strGlInfo; }   // 实际拿到的 GL 版本与渲染器字符串（设计 §7 风险二）
    bool glReady() const { return m_bGlReady; }      // 20261031 ZJH 是否已拿到可用的 3.3 Core 上下文

signals:
    // 20260913 ZJH H1 P2：鼠标所在的图像坐标 + **层 0 原始灰度**（不是当前显示层的降采样值，理由见
    // ImagePyramid::pixelAt 的注释）。nGray = -1 表示鼠标在图外或读不到；三通道图时 nGray 是 R 分量，
    // 完整三分量在 strPixel 里（形如 "R 12 G 34 B 56"），单通道时 strPixel 就是灰度数字
    // 20260929 ZJH 16 位显示：第三个参数 int nGray 改为 bool bOnImage（鼠标在图上且读到了值）。nGray 当年兼作「-1 = 图外」
    // 的哨兵，唯一的接收方 ViewToolBar 也只拿它判图外；显示放开 int2 / real 之后，真实值为负的像素会被误判成图外、读数一闪而空。
    // 值只走 strPixel：原图真值（16 位图报 16 位的数、real 带小数），写法与 HalconView 的读数同一套（pixelValueText）
    void mousePositionChanged(double dRow, double dCol, bool bOnImage, const QString& strPixel);
    // 20260929 ZJH 工位格读数：整句读数文字，与 HalconView::cursorReadout **同名同形、同一写法**（ImagePyramid::readoutText →
    // pixelReadoutText），工位格经窄接口 ImageViewPort::setReadoutSink 接它，换引擎不换读数的样子。发的时机也对齐 HalconView：
    // 鼠标移动（在图上报坐标与原值，图外只报尺寸）；离开控件只报尺寸；换帧时鼠标还停在图上就按光标位置重读；无图发空串。
    // 同样的字不重发（鼠标在同一像素里挪、实况同值换帧都不白刷标签）；没人接这个信号时换帧不做重读
    void cursorReadout(const QString& strText);
    // 20261007 ZJH P2-5b 左键在图上点了一下（按下松开位移 < 3 px、不在测距模式），带图像坐标（行、列）。与 HalconView::pixelClicked 同名同形，
    // 工位格经窄接口 ImageViewPort::setPickSink 接它（BV 对位「就地手动选点」）
    void pixelClicked(double dRow, double dCol);
    void zoomChanged(double dImagePixelsPerScreenPixel);           // 缩放比变化
    void measureChanged(double dPixels);                           // 两点测距结果（图像像素），清除时发 -1
    void glUnavailable(const QString& strReason);                  // 拿不到 3.3 Core：调用方应回落 HalconView

protected:
    void initializeGL() override;  // 20261031 ZJH 建上下文后调一次：拿 GL 函数、编着色器
    void paintGL() override;       // 20261031 ZJH 每帧绘制：先画瓦片，再用 QPainter 画叠加
    void resizeGL(int nW, int nH) override;  // 20261031 ZJH 控件改尺寸时按新宽高比重算可视矩形
    void wheelEvent(QWheelEvent* pEvent) override;  // 20261031 ZJH 滚轮缩放，以鼠标处的像素为锚
    void mousePressEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 按下：中键或左键开始拖动平移，测距模式下左键落点、右键清除
    void mouseMoveEvent(QMouseEvent* pEvent) override;   // 20261031 ZJH 移动：拖动平移、更新十字线与读数
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 松开：结束拖动，位移很小算点了一下
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 双击：适应窗口
    void leaveEvent(QEvent* pEvent) override;   // 20260929 ZJH 工位格读数：离开控件只报尺寸，不挂着最后一个像素的值

private:
    // 20260913 ZJH 一块已上传的瓦片纹理
    struct Tex {
        quint32 nId = 0;        // GLuint（头文件里不引 GL 类型名，用等宽的 quint32）
        int nW = 0, nH = 0;     // 纹理尺寸 = 瓦片真实尺寸（边缘块不足一整块）
        quint64 nBytes = 0;     // 占用字节数，用于预算记账
    };

    QSize deviceExtent() const;                       // 控件的**物理**像素尺寸（高 DPI 下与 size() 不同）
    bool ensureProgram();                             // 编译链接着色器 + 建单位方块 VAO/VBO
    // 20260913 ZJH 取（必要时上传）一块瓦片的纹理。返回 0 = 这块拿不到（取像素失败/显存耗尽），调用方跳过不画。
    // pOutUploaded 回填"这次是否真的上传了"，供每帧上传上限记账
    quint32 textureFor(const TileKey& key, bool* pOutUploaded);
    // 20260913 ZJH 画一块瓦片。纹理坐标恒为 0..1（一块瓦片一张纹理、不做图集），所以不需要知道纹理尺寸
    void drawTile(const TileKey& key, quint32 nTexId, bool bNearest);
    void touchLru(const TileKey& key);                // 标记最近使用（移到表头）
    void evictIfNeeded(const QList<TileKey>& lstKeep);  // 按预算淘汰，但不淘汰本帧要用的
    void dropAllTextures();                           // 删掉全部纹理（必须在当前上下文里调）
    void resetViewToFit();                            // 换图后重置可视矩形
    // 20260913 ZJH H1 P2：叠加层/十字线/测距的绘制。收**逻辑**尺寸而不是物理尺寸——QPainter 在
    // QOpenGLWidget 上以设备无关坐标作画（Qt 自己乘 DPR），而 GL 那一半用的是物理像素，两套单位别混
    void paintOverlays(QPainter& painter, const QSize& szLogical);
    void emitCursorReadout(const QPointF& ptPosLogical);   // 算图像坐标 + 取层 0 像素值并发信号
    // 20260929 ZJH 工位格读数：发 cursorReadout，与上一次相同就不发
    void emitReadoutText(const QString& strText);
    // 20260929 ZJH 工位格读数：底图换了（换帧 / 静态图 / 清空）时重读——鼠标还停在图上就按光标位置重读新图，
    // 否则只报尺寸（无图为空）。对齐 HalconView::scheduleReadoutRefresh：没人接 cursorReadout 时直接返回
    void refreshReadout();

    ImagePyramid   m_pyramid;                         // 金字塔（值成员，故本头文件要含 ImagePyramid.h）
    abi::FramePtr  m_pFrame;                          // 实况帧：持住它 = 持住池块（设计 D-10）
    ViewRect       m_part;                            // 当前可视矩形（图像坐标，与 HalconView 同口径）
    bool           m_bPartValid = false;              // 可视矩形是否已算过（首次 show 之前控件无尺寸）
    // 20260913 ZJH 上一次的物理尺寸，resizeGL 靠它按新宽高比重算可视矩形。必须是**成员**不能是函数静态量：
    // P3 接入多工位网格时同窗有 9 个本类实例，函数静态量会让它们互相串尺寸
    QSize          m_szLastDevice;

    QHash<TileKey, Tex> m_mapTex;                     // 瓦片纹理缓存
    QList<TileKey>      m_lstLru;                     // LRU：表头 = 最近用过
    quint64             m_nBudgetBytes = kDefaultTextureBudget;  // 20261031 ZJH 纹理缓存预算，超了按最久没用的淘汰

    QOpenGLShaderProgram*     m_pProgram = nullptr;   // 着色器
    QOpenGLVertexArrayObject* m_pVao = nullptr;       // 单位方块
    QOpenGLBuffer*            m_pVbo = nullptr;       // 20261031 ZJH 单位方块的顶点缓冲
    int m_nLocRect = -1;                              // uniform uRect 的位置
    int m_nLocMono = -1;                              // uniform uMono 的位置

    bool    m_bGlReady = false;                       // initializeGL 成功拿到 3.3 Core
    bool    m_bSyncPaint = false;                     // 绘制末尾 glFinish（bench 用）
    QString m_strGlInfo;                              // GL 版本/渲染器字符串
    QPoint  m_ptDragLast;                             // 上一次拖动位置（逻辑像素）
    bool    m_bDragging = false;                      // 正在拖动平移
    Stats   m_stats;                                  // 运行统计

    // ---- 20260913 ZJH H1 P2 ----
    QVector<abi::OverlayItem> m_vecOverlays;          // 叠加图元（图像坐标）
    QString m_strNodeFilter;                          // 只画这个节点的图元；空串 = 全部
    bool    m_bCrosshair = false;                     // 十字线开关
    bool    m_bMeasure = false;                       // 两点测距模式
    bool    m_bFrozen = false;                        // 单帧步进：挡住新帧（与 HalconView 同语义）
    bool    m_bStatic = false;                        // 静态图会话中：节流器喂来的实况帧一律忽略
    QSize   m_szImage;                                // 当前底图图幅，用来判「图幅变了才重新适配」
    // 20260913 ZJH 光标处的图像坐标（行, 列）。用 QPointF 存 (row, col) 而不是 (x, y)：本项目整体行在前，
    // 存成 x/y 早晚会有人按 (x=row) 用错。列 < 0 表示光标不在图上
    QPointF m_ptCursorImage{-1.0, -1.0};
    QVector<QPointF> m_vecMeasurePts;                 // 测距的两个端点（图像坐标，行在前），最多 2 个
    QPoint  m_ptPressPos;                             // 20261007 ZJH P2-5b 左键按下的位置（松手时判「点了一下」还是拖动）
    bool    m_bPickMarker = false;                    // 20261007 ZJH P2-5b 画不画手动选点的落点标记
    QPointF m_ptPickMarker;                           // 20261007 ZJH P2-5b 落点（行、列）
    QString m_strLastReadout;                         // 20260929 ZJH 最近一次发出的 cursorReadout 文字（去重用）
};

}
