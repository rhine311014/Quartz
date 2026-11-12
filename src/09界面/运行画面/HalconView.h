#pragma once
#include "RecordView.h"
#include "ViewGeometry.h"
#include <QElapsedTimer>   // 20260925 ZJH B1：像素读数限速
#include <QEvent>      // 20260907 ZJH 评审修复轮 1 I1：event() 重载要判 QEvent::DevicePixelRatioChange，见该重载声明处注释
#include <QPoint>
#include <QSize>       // 20260907 ZJH 评审修复轮 1 I1：deviceExtent() 返回值类型
#include <QPointF>
#include <QString>
#include <QVector>
#include <QVariantMap>
#include <QWidget>
#include <memory>
#include <HalconCpp.h>

class QTimer;   // 20260930 ZJH 方案 G：松手就生效的定时读手柄（m_pRoiPoll）

namespace quartz::ui {

// 20260904 ZJH 运行画面的图像视图（设计 §6.1，用户决策 6）：一个原生子窗口，直接把 HALCON 的 HWindow 画在上面，
// 不转 QImage。为什么用原生窗口：HWindow 要一个 HWND 当父窗口，Qt 的合成绘制拿不到；代价是它不参与 Qt 的绘制栈，
// 普通 Qt 子部件挂在它上面画不出来——S1-b/S2-b 那版浮层设计（属性抽屉、统计面板、若干浮动按钮）正是为此才把
// 每一块都做成独立的顶层无边框部件；U1-a Task 4 起运行画面改五区固定布局，这些部件全部退回普通兄弟部件
// （与 HalconView 一起装进同一个 QSplitter），不再需要挂在它上面，这条限制目前不再有实际影响，仅供以后
// 若又要在图像上加悬浮元素时参考。
// 线程：只在主线程用。帧的所有权在 RecordView 里，本类只借出去画，不持有到下一帧之后。
class HalconView : public QWidget {
    Q_OBJECT
public:
    explicit HalconView(QWidget* pParent = nullptr);  // 20261031 ZJH 建原生子窗口，HWindow 推迟到第一次显示时建
    ~HalconView() override;  // 20261031 ZJH 摘掉绘制对象、关 HALCON 窗口

    // 20260904 ZJH 节流器每 100 ms 给一条：冻结时只更新叠加与内部状态、不换底图；view.pFrame 可能为空（桥的在途上限）
    void showRecord(const RecordView& view);
    // 20261102 ZJH 钉图 P2（用户 11-02「卡尺没有像 visionpro 一样直接生效能看到抓到的边」）：只换叠加——显示包与节点过滤换成这一份并重画一次；
    // 底图（m_pFrame / 静态底图）、冻结标志、ROI 手柄（drawing object）一律不碰。调机图钉住后框选 / 调手柄期间重算回来走这里：
    // 手底下那张图不换，抓到的边照样画上去。HALCON 挂在窗口上的 drawing object 不随 clear_window 摘下、刷屏时照常画（attach_drawing_object_to_window /
    // flush_buffer 文档：「drawing objects … are always updated」），所以重画之后手柄还在，不用重挂
    void setDisplayPack(const std::shared_ptr<const vision::DisplayPack>& pDisplay, const QString& strNodeFilter);
    std::shared_ptr<const vision::DisplayPack> displayPack() const { return m_pDisplay; }   // 20261102 ZJH 此刻画的那一份显示包（用例读叠加）
    bool currentRoi(QVariantMap* pOut) const { return readDrawingRoi(pOut, false); }      // 20261102 ZJH 手柄此刻框着哪里（不在编辑态交回假；用例核手柄没被挪）
    // 20261102 ZJH 用例口子：离屏平台（offscreen）没有真窗口句柄，开窗必失败、手柄挂不上。打开后 ensureWindow 改开 HALCON 内存窗口（'buffer'），
    // drawing object 照样挂得上、读得出——界面子进程用例才测得到「调手柄期间重画手柄不丢」。产品代码不调（缺省关）
    static void setBufferWindowForTest(bool bOn);
    HalconCpp::HImage dumpWindowForTest() const;   // 20261102 ZJH 用例读：窗口此刻的内容（DumpWindowImage；没开窗或读不出交回未初始化的图）
    ViewRect partForTest() const { return m_part; }   // 20261104 ZJH 用例读：此刻的视野（图像坐标下的可见矩形；宽高比要跟控件一致，不然图被拉扁）
    // 20260904 ZJH 终审 C2：丢掉当前帧与显示包并把窗口涂黑。切到一个还没出过记录的工位时必须显式调它——
    // 否则视图会一直显示上一个工位的零件与叠加，而窄栏/抽屉已经换成了新工位，操作员会把旧工位的画面
    // 当成新工位的实况读。顺带释放那一块相机池块（持帧账，见 src/07适配层/README.md）
    void clear();
    void setNodeFilter(const QString& strNode);   // 空串 = 显示全部节点的图元
    void setFrozen(bool bFrozen);                 // 20261031 ZJH 冻结：底图与叠加一起停住，冻结期间 showRecord 不接新记录
    bool frozen() const { return m_bFrozen; }                 // 20261031 ZJH 此刻是否冻结
    abi::FramePtr currentFrame() const { return m_pFrame; }   // 训练用：把当前这张写成参考图
    void fitToWindow();  // 20261031 ZJH 缩放到整张图放进窗口

    // 20260904 ZJH ROI 编辑：非阻塞。挂一个 HALCON drawing object 到窗口上，用户拖手柄，确定时取参数发信号
    void beginRoiEdit(const QString& strShape, const QVariantMap& roiInit);
    void endRoiEdit(bool bAccept);  // 20261031 ZJH 结束 ROI 编辑：确定发 roiEdited，取消发 roiEditCancelled
    bool roiEditing() const { return m_bRoiEditing; }  // 20261031 ZJH 此刻是否在编辑 ROI

    // 20260930 ZJH 方案 G（用户 09-30：像猫头鹰那样框选）——三样新能力，都只在调机态主界面那份预览里用：
    // ① **拖拽画框**：beginRoiDraw 之后光标变十字，用户在图上按住拖出一个新框（拖的时候画预览），松手发 roiDrawn；
    //    拖不出 2 像素（手滑点一下）不算，继续等下一次拖。cancelRoiDraw 退出。画框期间不平移画面（左键归画框）
    void beginRoiDraw(const QString& strShape);
    void cancelRoiDraw();  // 20261031 ZJH 退出拖拽画框
    bool roiDrawing() const { return m_bRoiDrawing; }  // 20261031 ZJH 此刻是否在等拖出新框
    // ② **松手就生效**：开着时，ROI 编辑期间每 150 ms 读一次手柄当前的框——变了发 roiLiveChanged(框, false)
    //    （数值框跟着动），停住两拍（约 300 ms）或松开鼠标发 roiLiveChanged(框, true)（宿主据此写进参数）。
    //    缺省关：模板设置窗口那份照旧「确定」才出结果
    void setRoiLiveReport(bool bOn);
    // ③ **数值写回手柄**：用户在数值框里改了数，把正在编辑的 drawing object 挪到这个框。成功返回真（多边形 / 不在编辑态返回假）
    bool setCurrentRoi(const QVariantMap& roi);
    // ④ 缩放按钮（− / +）：以视野中心为锚走一档，与滚轮同一套档位。currentZoom 读当前倍率（屏幕像素 / 图像像素）
    void zoomStep(bool bIn);
    double currentZoom() const;  // 20261031 ZJH 当前倍率（屏幕像素 / 图像像素）

    // 20260907 ZJH SM P2 Task 6：静态底图会话（编辑区域/检视用，设计 P2）——底图换成一张固定的 HImage，
    // 节流器再喂来的实况帧一律忽略（showRecord 早退），直到 endStaticImage() 换回来。三个成对/独立接口：
    // beginStaticImage 开、endStaticImage 关（恢复实况帧，尺寸不同则重新 fit）、staticImage() 供调用方查当前
    // 处于哪种模式（比如 RunWindow 决定要不要照常把新记录喂给这个视图）
    void beginStaticImage(const HalconCpp::HImage& hoImage);   // 底图换成静态图并忽略节流器新帧
    void endStaticImage();                                     // 恢复最近一帧
    // 20260921 ZJH 嵌套静态底图（用户 09-21 黑屏的修复）。与上面那一对的分工：
    //   begin/end —— **宿主自己那一层**。begin 反复调用是常态（「换图…」「抓当前帧」每次都调），
    //                 语义是"把当前这张换掉"；end 的语义是"不再有静态图了"，回落实况帧。
    //   push/pop  —— **会话在宿主那一层之上再铺一张**（编辑掩模时铺参考图），pop 弹回宿主那张。
    // 出事的原因正是两者混用：区域会话用 begin 铺、用 end 收，而 end 是"退出静态模式"，
    // 于是掩模编辑一结束就回落实况帧 —— 节点设置窗里工位没在跑、实况帧是空的，画面全黑，
    // 且再也回不来（宿主不会重铺，它以为自己那张还在）
    void pushStaticImage(const HalconCpp::HImage& hoImage);    // 在当前底图之上再铺一层
    void popStaticImage();                                     // 弹回上一层；栈空时等价于 endStaticImage()
    bool staticImage() const { return m_bStatic; }             // 20261031 ZJH 此刻是否在静态底图模式
    // 20260907 ZJH 静态图期间要画的叠加：与实况的 m_pDisplay->overlays 是两条独立的数据源，互不干扰；
    // 不过 setNodeFilter 的节点过滤——静态图场景（编辑/检视）没有"选中节点看它的图元"这回事，全部一起画
    void setStaticOverlays(const QVector<abi::OverlayItem>& vec);
    const QVector<abi::OverlayItem>& staticOverlays() const { return m_vecStaticOverlays; }   // 20261107 ZJH 用例读：静态底图上此刻的叠加（标定向导的找板结果）
    // 20260907 ZJH 累计编辑区域（Task 7/8 的掩膜/杂散光编辑会话用）：半透明填充叠在底图上，strColor 是带
    // alpha 的 HALCON 颜色串（'#rrggbbaa'）；传空区域等价于 clearEditRegion()，调用方不用分两次调
    void setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor);   // 半透明填充；空区域等于清除
    void clearEditRegion();  // 20261031 ZJH 去掉编辑区域叠显
    bool editRegionShown() const { return m_bEditRegion; }   // 20261025 ZJH P2-b4b2：此刻叠着编辑区域没有（用例核撤销后画面跟上）
    // 20261104 ZJH P5-6（照 VisionPro 掩模编辑器：不关注红、不关注但计分黄同时看得见）：第二层编辑区域，画在第一层之上；空区域 = 不画这一层
    void setSecondEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor);
    void clearSecondEditRegion();   // 20261104 ZJH 去掉第二层
    bool secondEditRegionShown() const { return m_bEditRegion2; }   // 20261104 ZJH 用例读
    // 20261104 ZJH P5-6 逐点画多边形（原来「多边形」交的是矩形键，beginRoiEdit 拿不到顶点、一声不响就取消了）：左键点一下放一个顶点，
    // 移动时从最后一个顶点拉一根线到光标，双击（≥ 3 个顶点）闭合、交出 roiDrawn({rows, cols})；cancelPolygonDraw / Esc（宿主转来）取消
    void beginPolygonDraw();
    void cancelPolygonDraw();
    bool polygonDrawing() const { return m_bPolyDrawing; }   // 20261104 ZJH 此刻在逐点画多边形
    int polygonVertexCount() const { return static_cast<int>(m_vecPoly.size()); }   // 20261104 ZJH 已放的顶点数
    bool popPolygonVertex();   // 20261104 ZJH 撤掉最后一个顶点（撤销键转来）；没有顶点交回假
    // 20261104 ZJH P5-6 粘贴落点：光标处预览一个 dHeight × dWidth 的框（左上角 = 光标），左键单击交出 stampPlaced(左上行, 左上列)、退出；cancelStamp 取消
    void beginStamp(double dHeight, double dWidth);
    void cancelStamp();
    bool stamping() const { return m_bStamp; }   // 20261104 ZJH 此刻在等粘贴落点
    // 20261104 ZJH P5-6 接着画：手柄挂着时在手柄外（图形外接框外一圈）左键按下——先按「确定」收起手柄（交出 roiEdited），
    // 再按 strShape 从这一点接着画下一个（rect1 / ellipse 拖、polygon 从这一点起逐点画）；空 = 不接（缺省）
    void setChainDraw(const QString& strShape) { m_strChainShape = strShape; }
    // 20261104 ZJH P5-6 评审 1：画笔单击（不拖）也落一笔——一个点的圆（VisionPro 的笔点一下就是一个点）；缺省关（别的页面照旧：两点以下当误触取消）
    void setBrushClickDot(bool bOn) { m_bBrushDot = bOn; }

    // 20260925 ZJH B5（阿丘 txcz.png / gdlt.png：多图算子画布上方可切图）：**显示替身**——只换画面上画的是哪张，
    // 底图（m_hoStatic / m_pFrame）一个字都不动：currentFrame()、宿主的工作图、训练、ROI 编辑、下一轮试跑的帧
    // 仍然都是底图。预览切到「本节点输入 / 输出」就走这里。
    //   bDrawOverlays    —— 替身上画不画叠加。算子的叠加坐标在它的**输入**坐标系里：看输入画、看输出一律不画
    //                       （镜像、保持尺寸的旋转、几何校正「摆正」都是图幅不变而坐标已变，不能按图幅判）
    //   strReadoutLabel  —— 像素读数的前缀（「输入」「输出」），读数读的是替身这张
    // 图幅与当前显示的不同才重新适配窗口；相同则保留缩放与位置——切来切去对比的正是同一块。
    // 以下动作会**自己撤掉**替身并发 displayOverrideCleared：压/弹静态层（区域会话）、退出静态模式、clear()、
    // 开始 ROI 编辑——这些动作都要求画面上就是底图（在替身上画 ROI，坐标会落在另一张图上）。
    // beginStaticImage **不**撤：宿主换底图时自己决定替身留不留（试跑回填时先留着旧的、紧接着换新的，免得闪一下底图）
    void setDisplayOverride(const HalconCpp::HImage& hoImage, bool bDrawOverlays, const QString& strReadoutLabel);
    // 20261102 ZJH 落点标记（图像坐标：行、列；模板制作页画模板原点用）；bShow 假 = 去掉。画在叠加之上，冻结时也立刻重画（原为 BV 就地手动选点加的，随删 BV 只剩模板页在用）
    void setPickMarker(bool bShow, double dRow, double dCol);
    bool pickMarkerShown() const { return m_bPickMarker; }   // 20261025 ZJH P2-b4b2：此刻画着落点标记没有（用例读）
    void clearDisplayOverride();                                   // 撤掉替身，回到底图（宿主主动撤，不发信号）
    // 20261111 ZJH 多图像源调机图第 4 件：宿主把「这一路的图」摆成了替身（第 2 路起的节点没有试跑结果时的底图替身）并要在它上面画 ROI / 搜索框时设真——
    // 开始画框 / 挂手柄 / 逐点画多边形不再撤掉这张替身（框的坐标就按画面上这张图算，不落到第一路那张图上）。缺省假 = 上面说的老规矩：开始 ROI 编辑一律撤回底图；
    // 宿主在框选收尾时放回假
    void setRoiKeepsOverride(bool bKeep) { m_bRoiKeepsOverride = bKeep; }
    bool roiKeepsOverride() const { return m_bRoiKeepsOverride; }   // 20261111 ZJH 仅测试用：此刻「画框不撤替身」标志是真是假（框选收尾 / 挂不上都该放回假）

    // 20261012 ZJH Q5 easyTouch 取样模式（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §2）：开着时鼠标停手约 60 ms
    // 发 touchHover（光标的图像坐标），单击（按下松开位移 < 3 px）发 touchClicked（带不带 Ctrl）；拖动照旧平移、滚轮照旧缩放。
    // 与 ROI 编辑 / 拖框 / 画笔互斥：它们开着时 beginTouch 返回假；开 ROI 编辑或拖框时本类先收掉取样
    bool beginTouch();                                              // 进取样；互斥的会话开着时返回假
    void endTouch();                                                // 退取样：清预览、停计时、光标复原
    bool touchActive() const { return m_bTouch; }                   // 20261031 ZJH 此刻是否在取样模式
    // 20261012 ZJH 取样预览三态：候选（强调色）、确认（OK 色，约 0.6 s 后自清）、极性与上一次相反（NG 色）
    enum class TouchShade : int { None = 0, Hover = 1, Confirmed = 2, Conflict = 3 };
    void setTouchPreview(const QVector<abi::OverlayItem>& items, TouchShade eShade);   // 图像坐标；空 = 清掉
    int touchPreviewCount() const { return static_cast<int>(m_vecTouchPreview.size()); }   // 用例读
    TouchShade touchShade() const { return m_eTouchShade; }                                // 用例读
    bool dragArmed() const { return m_bDragging; }   // 20261012 ZJH Q5 评审 B-1 用例读：按下记着、松手会判点击
    const QVector<abi::OverlayItem>& touchPreviewItems() const { return m_vecTouchPreview; }   // 20261012 ZJH Q5-T5 用例读（离屏截图按它画示意）
    HalconCpp::HImage shownImage() const { return displayedImage(); }                       // 取样用：画面上此刻那张（句柄拷贝）
    HalconCpp::HImage baseImage() const;   // 20261012 ZJH Q5-T5：底图（静态图或当前帧，不看「输入 / 输出」替身；句柄拷贝，可能未初始化）
    HalconCpp::HImage displayOverrideImage() const { return m_hoOverride; }   // 20261111 ZJH S4b 用例读：此刻的显示替身图（句柄拷贝；没有 = 未初始化）
    bool hasDisplayOverride() const { return m_hoOverride.IsInitialized(); }               // 20261031 ZJH 此刻是否有显示替身

signals:
    void roiEdited(const QVariantMap& roi);   // 20260904 ZJH 确定：携带按形状约定组好的 JSON（设计 §2.4）
    void roiEditCancelled();                  // 20261031 ZJH ROI 编辑被取消
    void roiDrawn(const QVariantMap& roi);    // 20260930 ZJH 方案 G：拖拽画框松手，画成了这个框（形状 = beginRoiDraw 给的）
    // 20260930 ZJH 方案 G：手柄当前的框。bSettled 假 = 还在拖（只刷数值框），真 = 停住 / 松手了（宿主写进参数）
    void roiLiveChanged(const QVariantMap& roi, bool bSettled);
    void zoomChanged(double dZoom);            // 20260930 ZJH 方案 G：倍率变了（缩放按钮旁的百分比跟着变）
    // 20260904 ZJH 点空白处（非拖拽、非 ROI 编辑中）触发。S1-b 曾用它收起悬浮属性抽屉；U1-a Task 4 起属性面板
    // 改成固定页签、不再是可收起的浮层，运行画面这一侧暂时没有槽订阅这个信号——继续 emit 不删，留给以后若有
    // 新用途（比如点空白处清空某种选中态）时复用，不需要因为一次不需要就先删掉再重新声明一遍
    void viewClicked();
    // 20260915 ZJH M5-T2：点了图上某一点（非拖拽、非 ROI 编辑中），带图像坐标（行、列）。标定向导拿它采点；
    // 与 viewClicked 同一时机发，只是多带坐标——两者并存，老订阅者不必改
    void pixelClicked(double dRow, double dCol);
    // 20260925 ZJH B1（阿丘 txck.png）：鼠标所在像素的读数（「底图 1920×1080 · x 166 y 52 · 灰度 165」）。
    // 鼠标移动时发，限速约 30 Hz；离开控件时发一次只带尺寸的。**绝不触发重画**——只读一个像素、拼一句话
    void cursorReadout(const QString& strText);
    // 20260925 ZJH B5：替身被**本类自己**撤掉了（会话压层、ROI 编辑开始、退出静态模式、clear）。宿主据此把
    // 「底图 / 输入 / 输出」切换器摆回「底图」——否则开关写着「输出」，画面却已经是底图
    void displayOverrideCleared();
    // 20261012 ZJH Q5 取样：停手（约 60 ms）时光标的图像坐标（行、列）；光标离开控件；单击（bCtrl = 按着 Ctrl）
    void touchHover(double dRow, double dCol);
    void touchHoverLeft();  // 20261031 ZJH 取样中光标离开了控件
    void touchClicked(double dRow, double dCol, bool bCtrl);  // 20261031 ZJH 取样中单击：图像坐标与是否按着 Ctrl
    void stampPlaced(double dRow, double dCol);   // 20261104 ZJH P5-6 粘贴落点：单击处（块的左上角，图像坐标）

protected:
    // 20260904 ZJH 原生窗口：Qt 不替它画，paintEngine() 返回空就是告诉 Qt「这块区域由本类自己负责显示内容」
    QPaintEngine* paintEngine() const override { return nullptr; }
    // 20260904 ZJH 缺陷 1 修复：必须实现 paintEvent 并在里面重画。WA_PaintOnScreen + paintEngine()==nullptr 把
    // 绘制责任整个交给了本类，Qt 既不缓存这块区域的像素、也不会替它补画；原来只有「新记录到达」「resize」两条
    // 路径会调 redraw()，于是窗口被别的窗口盖住又露出来、最小化后还原、或系统出于任何理由要求重绘时，屏幕上
    // 留的还是上一次画完的旧像素（工位停了更是永远刷不过来）。系统要求重绘 = 必须由我们把 HALCON 的内容重新画上去
    void paintEvent(QPaintEvent* pEvent) override;
    void showEvent(QShowEvent* pEvent) override;  // 20261031 ZJH 第一次显示时建窗口
    void resizeEvent(QResizeEvent* pEvent) override;  // 20261031 ZJH 尺寸变：同步原生窗口大小并重画
    void wheelEvent(QWheelEvent* pEvent) override;    // 20261031 ZJH 滚轮：以光标为锚缩放
    // 20260921 ZJH 控件坐标 → 图像坐标（行、列），并钳到图内。自由路径采点用
    bool freehandPointAt(const QPoint& ptWidget, QPointF* pOut) const;
    void mousePressEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 按下：开始拖动、画框或画笔
    void mouseMoveEvent(QMouseEvent* pEvent) override;   // 20261031 ZJH 移动：平移、画框预览、画笔收点或像素读数
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 松开：收尾拖动或画框，位移很小算点击
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 双击：适配窗口
    void leaveEvent(QEvent* pEvent) override;   // 20260925 ZJH B1：鼠标离开 → 读数退回只报尺寸
    // 20260907 ZJH 评审修复轮 1 I1：显示器 DPI 变化（窗口被拖到另一块缩放比例不同的屏幕、或系统缩放设置被改）
    // 时 Qt 发 QEvent::DevicePixelRatioChange——核实过 qtbase 源码（qwidget.cpp 里 QWidget::event() 的 switch
    // 分支）：这个事件类型是在 event() 内部直接处理掉的（更新字体缓存等），并不会像 EnabledChange/PaletteChange
    // 那批一样转发给 changeEvent()，所以必须重载 event() 本身，重载 changeEvent() 收不到它。HALCON 原生窗口的
    // 物理像素尺寸（deviceExtent()）只在开窗（ensureWindow）与控件本身 resize（resizeEvent）两处同步，DPI 单独
    // 变化、控件逻辑尺寸不变的这一种情况（同一逻辑尺寸对应的物理尺寸变了）原本两处都不会触发，这里补上
    bool event(QEvent* pEvent) override;

private:
    void ensureWindow();     // 20260904 ZJH 第一次 show 时建 HWindow（此前 winId() 还没有真句柄）
    // 20260917 ZJH 用户现场（卡尺设置窗口整片白）：控件的原生 HWND 被 Qt 重建后，HWindow 还挂在已销毁的旧句柄上，
    // 此后每次 SetWindowExtents 都报 #5154（探针证实：父 HWND 销毁 → set_window_extents 恰好是这个码），一笔都画不出来。
    // 句柄一变（QEvent::WinIdChange）或 resize 时撞到 #5154，就把 HWindow 按新句柄重建、drawing object 重新挂上、重画
    void recreateWindow(const char* szWhy);
    // 20260918 ZJH 第二轮（用户：修后仍白）：日志证实 #5154 之后立刻按 winId() 重开会报 #5101「Error while opening the window」——
    // 那一刻 Qt 正在销毁/重建原生句柄（重挂父、祖先变原生等），winId() 给的句柄还不能用。改成**懒重建**：
    // 句柄要变（ParentAboutToChange）或已死（#5154）就先 releaseWindow() 放掉旧窗口并置脏，真正的重建推迟到下一次
    // paintEvent——Qt 只会在控件真正映射到屏幕、句柄有效时派发 paint，那时 open_window 才开得成。开失败也只置脏，下次 paint 再试
    void releaseWindow(const char* szWhy);
    void attachDrawingObjects();   // 重建后把正在编辑的 ROI 绘制对象挂回新窗口
    bool m_bWindowDirty = false;   // 窗口要重建（句柄变过 / 上次开窗失败）
    int  m_nOpenFailures = 0;      // 连续开窗失败次数：日志只记前几次，免得每帧刷屏
    void redraw();           // 底图 + 叠加 + flush，一次性画完防闪
    // 20261004 ZJH 用户 10-04「要变浅」：切主题时把已开窗口的清屏色换成新令牌并重画（Theme::changed 触发）。
    // 没开窗就什么都不做——开窗时 ensureWindow 会按当时的令牌设
    void applyThemeBackground();
    void drawOverlays();  // 20261031 ZJH 画实况显示包里的图元
    void drawOverlayItems(const QVector<abi::OverlayItem>& items, bool bApplyNodeFilter);   // 20260907 ZJH drawOverlays 的主体抽出来，静态叠加复用
    void applyPart();     // 20261031 ZJH 把当前视野（m_part）设给 HALCON 窗口
    bool fitPartGeometry();   // 20261104 ZJH P5-5 整图适配的几何（只算 m_part、置有效与「适配来的」，不画）；图幅或控件尺寸还没有交回假
    // 20261104 ZJH P5-5 改尺寸时的视野（不碰 HALCON，窗口重建之前也算）：缩放 / 平移过的保住倍率与中心，整图适配来的或还没视野的按新尺寸重新适配
    void resizePart(const QSize& szOld);
    // 20260907 ZJH 评审修复轮 1 I1 根因：本控件设了 WA_NativeWindow，winId() 是一个真 HWND；HWindow 构造与
    // SetWindowExtents 直接把这个 HWND 的尺寸告诉 HALCON 的 Win32 层，而原生 HWND 的尺寸单位是**物理像素**——
    // width()/height() 是 Qt 的**逻辑像素**（HighDPI 缩放前的设备无关像素）。本机 150% 缩放下两者相差 1.5 倍，
    // 原实现直接把逻辑像素传给按物理像素解释的 API，实际开出来的 HALCON 窗口只有该有大小的 1/1.5≈67%，
    // 表现为图像只填满控件左上角一块、其余留白（评审截图现象）。deviceExtent() 统一算这个换算，两处开窗/
    // 改窗口尺寸的调用都改用它，不再各自重复 devicePixelRatioF() 的乘法
    QSize deviceExtent() const { const qreal d = devicePixelRatioF(); return QSize(qRound(width() * d), qRound(height() * d)); }

    std::unique_ptr<HalconCpp::HWindow>        m_pWindow;  // 20261031 ZJH HALCON 窗口，挂在本控件的原生句柄上
    std::unique_ptr<HalconCpp::HDrawingObject> m_pDrawing;  // 20261031 ZJH ROI 编辑的绘制对象（环时是外圆）
    // 20260914 ZJH M1-T6：环（annulus）用**两个同心圆** drawing object——HALCON 没有环的 drawing object。
    // m_pDrawing 是外圆（它的圆心为准），m_pDrawing2 是内圆；其余形状 m_pDrawing2 恒空。
    // 挂/摘/析构三处都要成对处理它，漏一处就是一个挂在窗口上的悬空对象
    std::unique_ptr<HalconCpp::HDrawingObject> m_pDrawing2;
    abi::FramePtr                              m_pFrame;  // 20261031 ZJH 当前帧，只借来画
    std::shared_ptr<const vision::DisplayPack> m_pDisplay;  // 20261031 ZJH 当前帧的显示包（检查项与图元）
    ViewRect                                   m_part;      // 20261031 ZJH 当前视野：图像坐标下的可见矩形
    QString                                    m_strNodeFilter;  // 20261031 ZJH 只画这个节点的图元，空 = 全部
    QString                                    m_strRoiShape;    // 20261031 ZJH 正在编辑的 ROI 形状
    QPoint                                     m_ptDragFrom;     // 20261031 ZJH 拖动中上一刻的鼠标位置，逐次更新算增量
    // 20260904 ZJH 实现笔记（Task 2 自查发现，Step 2.10 原文只给了 m_ptDragFrom 一个点）：panRect 是相对位移
    // 语义（每次调用把 m_part 挪一个 delta，不是挪到绝对位置），mouseMoveEvent 要拿它算「这一小步」的增量并把
    // m_ptDragFrom 逐帧更新为当前位置，否则要么拖拽方向错乱要么位移越叠越多；但这样一来松手时 m_ptDragFrom 已经
    // 紧挨着松手位置了（鼠标连续移动，不会瞬移），拿它判「位移 < 3 像素 = 点击」会把每一次拖拽的收尾都误判成
    // 点击。两个用途天然冲突，必须分两个字段记：m_ptDragFrom 逐帧更新供算增量，m_ptPressPos 按下时钉住不动，
    // 只给 mouseReleaseEvent 判点击/拖拽用（报告里详细写了这处偏离）
    QPoint                                     m_ptPressPos;
    int                                        m_nImgW = 0, m_nImgH = 0;  // 20261031 ZJH 当前底图的宽与高
    bool                                       m_bFrozen = false;         // 20261031 ZJH 冻结中
    bool                                       m_bDragging = false;       // 20261031 ZJH 左键按着，在拖动或待判点击
    bool                                       m_bRoiEditing = false;     // 20261031 ZJH 在编辑 ROI
    // 20260921 ZJH 自由路径（用户 09-21：「掩模少了自由路径和全图填充」）。
    // 它不走 HALCON 的 drawing object —— HALCON 的交互图元只有矩形/圆/多边形那几种固定形状，
    // 没有"跟着鼠标拖出一条轨迹"这一档（阻塞式的 draw_region 有，但它会把界面整个冻住，
    // 本项目全程用非阻塞的 drawing object，不能为这一个功能破例）。
    // 所以自己采：按下开始收点、移动持续收、松开收尾，收到的点当成多边形顶点交给既有那条 XLD 路径。
    // m_bFreehand 为真期间，本视图的平移/缩放一律让路（否则拖轨迹会变成拖画面）
    bool                                       m_bFreehand = false;
    QVector<QPointF>                           m_vecFreehand;   // 图像坐标系的轨迹点（行=y、列=x）
    double                                     m_dBrushSize = 30.0;   // 20260921 ZJH 画笔直径（px），由 beginRoiEdit 传进来
    // 20260922 ZJH 画笔光标当前所在的图像坐标（行、列）。用户 09-22：「画笔在绘画时不显示大小」——
    // 原先 mouseMoveEvent 的画笔分支收完点就 return，**一次 redraw 都不调**，于是整个过程什么都看不见：
    // 既不知道笔多粗，也不知道已经刷到哪里。现在每次移动都重画一遍，画出笔尖圆 + 已刷轨迹
    double                                     m_dBrushCurRow = 0.0, m_dBrushCurCol = 0.0;
    bool                                       m_bBrushCurValid = false;  // 20261031 ZJH 画笔光标位置有效（能换算成图像坐标，越界的已钳到图边）
    // 20260930 ZJH 方案 G 拖拽画框（beginRoiDraw）：同画笔一样自己收鼠标，不走 drawing object——drawing object 只能拖已有的手柄，
    // 「在空白处按住拖出一个新框」HALCON 没有非阻塞的做法
    bool                                       m_bRoiDrawing = false;   // 在等用户拖出新框
    bool                                       m_bDrawDragging = false;  // 左键按住、正在拖
    QString                                    m_strDrawShape;          // 拖出来的是什么形状
    QPointF                                    m_ptDraw0, m_ptDraw1;    // 按下点、当前点（图像坐标：x=行、y=列，同 m_vecFreehand）
    // 20260930 ZJH 方案 G 松手就生效（setRoiLiveReport）：编辑期定时读手柄
    bool                                       m_bRoiLive = false;       // 宿主开了实时回报
    QTimer*                                    m_pRoiPoll = nullptr;     // 150 ms 一读
    QVariantMap                                m_roiLastSeen;            // 上一次读到的框
    bool                                       m_bRoiUnsettled = false;  // 读到过变化、还没报「停住」
    int                                        m_nRoiStableTicks = 0;    // 变化之后连续几拍没再变
    double                                     m_dLastZoom = 0.0;        // 上一次报出去的倍率（没变不报）
    bool readDrawingRoi(QVariantMap* pOut, bool bLog) const;   // 从正在编辑的 drawing object 读出当前框（endRoiEdit 与实时回报共用；bLog 假 = 静默）
    void pollRoiLive(bool bForceSettle);            // 读一次手柄：变了报「在动」，停住 / 强制时报「停住」
    void reportZoomIfChanged();                     // 倍率变了才发 zoomChanged
    bool                                       m_bPartValid = false;      // 20261031 ZJH 视野已初始化过
    // 20261104 ZJH P5-6 掩模涂抹的几样图上交互
    HalconCpp::HRegion                         m_hoEditRegion2;           // 第二层编辑区域（不关注但计分）
    QString                                    m_strEditColor2;           // 第二层的颜色
    bool                                       m_bEditRegion2 = false;    // 第二层有没有内容
    bool                                       m_bPolyDrawing = false;    // 逐点画多边形中
    QVector<QPointF>                           m_vecPoly;                 // 已放的顶点（x = 行、y = 列，同画笔）
    QPointF                                    m_ptPolyCursor;            // 光标此刻的图像坐标（橡皮线的另一头）
    bool                                       m_bPolyCursor = false;     // 光标在图上（橡皮线画不画）
    bool                                       m_bStamp = false;          // 等粘贴落点中
    double                                     m_dStampH = 0.0;           // 粘贴块的高
    double                                     m_dStampW = 0.0;           // 粘贴块的宽
    QPointF                                    m_ptStamp;                 // 光标此刻的图像坐标（预览框左上角）
    bool                                       m_bStampCursor = false;    // 光标在图上
    QString                                    m_strChainShape;           // 手柄外按下接着画什么（空 = 不接）
    bool                                       m_bSidePan = false;        // 右键 / 中键按着在平移（任何模式下都能）
    bool                                       m_bBrushDot = false;       // 20261104 ZJH P5-6 评审 1：画笔单击也落一笔（setBrushClickDot）
    void panStep(const QPoint& ptNow);         // 20261104 ZJH 从上一点平移到 ptNow（左键平移与右键平移共用）
    void drawPaintPreviews();                  // 20261104 ZJH 多边形橡皮线与粘贴预览框（redraw 末尾画）
    bool chainDrawAt(const QPoint& ptWidget);  // 20261104 ZJH 手柄外按下：收手柄、接着画；按在手柄上交回假
    // 20261111 ZJH 按下点相对正在编辑的图形落在哪（三态，口径见 ViewGeometry.h 的 roiHitAt）。dMarginLogical = 手柄余量（逻辑像素，按屏幕缩放与当前倍率换成图像像素）；
    // bClamp 真 = 按下点先钳到图内（chainDrawAt 原口径）；pPtImage 非空时交出按下点的图像坐标（x = 行、y = 列）。
    // 不在编辑态 / 画笔态 / 没图 / 读不出手柄 = 说不清
    RoiHit roiHitAtWidget(const QPoint& ptWidget, double dMarginLogical, bool bClamp, QPointF* pPtImage) const;
    // 20261111 ZJH 手柄挂着时在空白处左键按着在平移（用户 11-11「模板页图放大后不能拖动图像」）。不借 m_bDragging：编辑态松手照旧不发点击
    bool                                       m_bEditPan = false;
    // 20261104 ZJH 视野是「整图适配」来的、之后没人缩放 / 平移过：控件改尺寸时重新适配（整图照旧放得下）；缩放 / 平移过的保住倍率
    bool                                       m_bFitted = false;
    // 20261012 ZJH Q5 取样模式
    bool                                       m_bTouch = false;          // 取样开着
    double                                     m_dTouchRow = 0.0;         // 最近一次光标的图像行
    double                                     m_dTouchCol = 0.0;         // 列
    QTimer*                                    m_pTouchTimer = nullptr;   // 停手计时（60 ms 单发；移动一下重开）
    QTimer*                                    m_pTouchFade = nullptr;    // 确认态自清（600 ms 单发）
    QVector<abi::OverlayItem>                  m_vecTouchPreview;         // 预览图元（图像坐标）
    TouchShade                                 m_eTouchShade = TouchShade::None;   // 预览此刻的状态
    void drawTouchPreview();                                              // 画在全部叠加之后、刷屏之前
    bool imageAt(const QPoint& ptWidget, double* pdRow, double* pdCol) const;   // 控件坐标 → 图像坐标（同点击那套换算）；没图返回假
    bool                                       m_bPickMarker = false;   // 20261102 ZJH 画不画落点标记
    double                                     m_dPickRow = 0.0;        // 20261007 ZJH 落点行
    double                                     m_dPickCol = 0.0;        // 20261007 ZJH 落点列
    // 20260907 ZJH SM P2 Task 6：静态底图会话 + 编辑区域叠显（beginStaticImage/setEditRegion 等公开接口用，
    // 见上方声明处的注释）
    HalconCpp::HImage          m_hoStatic;
    bool                       m_bStatic = false;  // 20261031 ZJH 在静态底图模式
    // 20260925 ZJH B1：像素读数限速。鼠标事件在高 DPI 上一秒上百个，每个都取一次像素、刷一次标签没有意义
    QElapsedTimer              m_readoutClock;
    qint64                     m_nLastReadoutMs = -1000;  // 20261031 ZJH 上一次发读数的时刻，起始足够早保证第一次就发
    void                       emitCursorReadout(const QPoint& ptWidget, bool bInsideWidget);  // 20261031 ZJH 按光标位置取像素拼读数并发出（限速）
    // 20260925 ZJH P3 复查 R10：读数的两处补发。
    //   ① 尾沿：限速只放前沿，鼠标停下前最后一下常被挡掉、之后再没事件，标签停在 33 ms 前那个像素——
    //      被挡掉的那一下记进 m_ptReadoutPending，34 ms 后补发一次（离开控件时 ++m_nTailGen 作废它）；
    //   ② 画面换了（切输入/输出、换工作图、会话压层弹层、换帧）：鼠标没动也要按光标位置重读，否则标签挂着
    //      上一张图的前缀、尺寸与灰度。scheduleReadoutRefresh 在这些函数开头调一次，延后一拍合并成一次重读
    void                       refreshCursorReadout();
    void                       scheduleReadoutRefresh();  // 20261031 ZJH 排一次延后的读数重读（多次合并成一次）
    QPoint                     m_ptReadoutPending;   // 20261031 ZJH 被限速挡掉、待尾沿补发的位置
    QPoint                     m_ptReadoutEmitted;   // 20260926 ZJH P3 复查 R11：最近一次真发的位置；尾沿等于它就不补（否则盖回旧点）
    bool                       m_bTailPending = false;    // 20261031 ZJH 有一次尾沿补发在排队
    int                        m_nTailGen = 0;            // 20261031 ZJH 尾沿补发的世代号，离开控件时加一作废
    bool                       m_bReadoutRefreshPending = false;  // 20261031 ZJH 已排了一次延后重读
    QVector<abi::OverlayItem>  m_vecStaticOverlays;               // 20261031 ZJH 静态底图上的叠加
    // 20260921 ZJH 静态底图的**层栈**：pushStaticImage 压一层、popStaticImage 弹一层。
    // bStatic 一并记下来，是为了区分"宿主本来就铺着一张"和"宿主根本不在静态模式"——
    // 后者弹回去应当回实况帧，而不是把一张未初始化的 HImage 当底图画出去
    struct StaticLayer {
        HalconCpp::HImage          hoImage;       // 这一层的底图
        QVector<abi::OverlayItem>  vecOverlays;   // 这一层的叠加，弹回时一并还原
        bool                       bStatic = false;   // 压栈时宿主是否真的在静态图模式
    };
    QVector<StaticLayer>       m_vecStaticStack;      // 20261031 ZJH 静态底图的层栈
    HalconCpp::HRegion         m_hoEditRegion;        // 20261031 ZJH 编辑区域（掩模、负区域等）
    bool                       m_bEditRegion = false;  // 20261031 ZJH 是否叠显编辑区域
    QString                    m_strEditColor;         // 20261031 ZJH 编辑区域的填充色（带透明度）
    // 20260925 ZJH B5：显示替身（见 setDisplayOverride 的注释）。未初始化 = 没有替身，画底图
    HalconCpp::HImage          m_hoOverride;
    bool                       m_bOverrideOverlays = false;   // 替身上画不画叠加
    QString                    m_strOverrideLabel;            // 替身的读数前缀
    bool                       m_bRoiKeepsOverride = false;   // 20261111 ZJH 开始 ROI 编辑时不撤替身（见 setRoiKeepsOverride）
    HalconCpp::HImage          displayedImage() const;        // 画面上此刻画的那张：有替身画替身，否则底图（可能未初始化；句柄拷贝，不拷像素）
    void                       adoptDisplayedSize();          // 按 displayedImage() 的图幅：变了重新适配（内含重画），没变只重画
    void                       dropOverrideForBaseChange();   // 本类自己的动作撤替身：只清字段并发信号，重画交给调用处自己那一次
};

}
