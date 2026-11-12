#include "HalconView.h"
#include "RegionClip.h"   // 20261106 ZJH ensureRegionClipFits：界面线程在换上的图上生成区域前撑大裁剪范围（经 07 转交引擎）
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的叠加文字按界面语言上屏）
#include <QTimer>   // 20260925 ZJH P3 复查 R10：读数补发
#include <QMetaMethod>   // 20260925 ZJH P3 复查 R10：读数补发
#include <QCursor>   // 20260925 ZJH P3 复查 R10：读数补发
#include "Logger.h"
#include "Overlay.h"
#include "Theme.h"   // 20260907 ZJH ensureWindow() 里 HALCON 清屏色取自令牌 colorImageBg，见该函数注释
#include "PixelReadout.h"   // 20260925 ZJH B1：像素读数文字
#include <QEvent>
#include <QMouseEvent>
#include <QPaintEvent>   // 20260904 ZJH 缺陷 1 修复：新增的 paintEvent 重载要这个事件类型的完整定义
#include <QResizeEvent>
#include <QShowEvent>
#include <QWheelEvent>
#include <algorithm>   // 20261007 ZJH P2-5b std::max（选点标记按缩放换算）
#include <cmath>
#include <vector>

namespace quartz::ui {
namespace {
// 20260917 ZJH H_ERR_WPVS（HErrorDef.h:1190）「Wrong values for image area」：set_window_extents 在父 HWND 已销毁时报它
constexpr Herror kErrWindowAreaInvalid = 5154;
// 20261102 ZJH 钉图 P2：用例口子（setBufferWindowForTest）——真 = ensureWindow 开 HALCON 内存窗口，不认原生句柄。只在主线程读写
bool s_bBufferWindowForTest = false;
}   // namespace

// 20261102 ZJH 用例口子：离屏平台开内存窗口代替真窗口（见头文件）
void HalconView::setBufferWindowForTest(bool bOn) {
    s_bBufferWindowForTest = bOn;   // 20261102 ZJH 之后再开的窗口按它开
}

// 20261102 ZJH 用例读：窗口此刻的内容；没开窗或读不出交回未初始化的图
HalconCpp::HImage HalconView::dumpWindowForTest() const {
    if (!m_pWindow) return HalconCpp::HImage();   // 20261102 ZJH 没开窗：没东西可读
    try {                                         // 20261102 ZJH 读窗口可能抛
        return m_pWindow->DumpWindowImage();      // 20261102 ZJH 窗口内容（三通道）
    } catch (HalconCpp::HException&) {            // 20261102 ZJH 读不出
        return HalconCpp::HImage();               // 20261102 ZJH 交回未初始化的图
    }
}

// 20261102 ZJH 钉图 P2：只换叠加——显示包与节点过滤换成这一份，重画一次；底图、冻结、drawing object 都不碰（理由见头文件）
void HalconView::setDisplayPack(const std::shared_ptr<const vision::DisplayPack>& pDisplay, const QString& strNodeFilter) {
    m_pDisplay = pDisplay;             // 20261102 ZJH 换上这一轮的显示包（检查项与图元）
    m_strNodeFilter = strNodeFilter;   // 20261102 ZJH 节点过滤同时换（与 PreviewStrip::showRecord 先过滤后上屏同一个次序，一次重画）
    redraw();                          // 20261102 ZJH 清屏 + 底图 + 新叠加 + 刷屏；挂着的手柄由 HALCON 随窗口照常画
}

// 20261031 ZJH 构造：设成原生窗口、跟主题换底色、建取样用的两个定时器
HalconView::HalconView(QWidget* pParent)
    : QWidget(pParent) {
    // 20260904 ZJH 原生窗口三件套（类注释已说明为什么要原生窗口）：
    // WA_PaintOnScreen    这块区域自己管显示内容，Qt 的合成绘制别插手——HALCON 直接画在真 HWND 上
    // WA_NativeWindow     强制立刻分配一个真正的 HWND，showEvent 时 winId() 才能给 HWindow 当父窗口用
    // WA_OpaquePaintEvent 告诉 Qt 这个控件自己会画满整个区域，不用先擦一遍背景色再等重绘，省一次无意义的填色
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NativeWindow);  // 20261031 ZJH 立刻分配真正的原生句柄
    setAttribute(Qt::WA_OpaquePaintEvent);  // 20261031 ZJH 自己画满整块，不用先擦背景
    // 20260904 ZJH 不按住按钮也要收到 mouseMoveEvent：wheelEvent 的缩放锚点等着鼠标当前位置，不能只在按下时才更新
    setMouseTracking(true);
    setMinimumSize(320, 240);               // 20261031 ZJH 最小尺寸
    // 20260907 ZJH 评审修复轮 1 I1：原先这里有一段"HALCON 窗口建成前先垫主题色"的 QPalette 兜底——
    // pal.setColor(QPalette::Window, colorImageBg) + setAutoFillBackground(true)，外加 Theme::changed 里
    // 重复同一套——已删除。根因：本构造函数最开头就设了 WA_PaintOnScreen，本类的 paintEngine() 也重载成永远
    // 返回 nullptr（见头文件类声明），这两者叠加的直接后果是 Qt 的绘制栈根本不会替这块区域画任何东西，
    // 包括 autoFillBackground 这层调色板填色——QWidget 只有在存在有效 paintEngine() 时才会在 paintEvent 之前
    // 用 QPalette::Window 填底色。也就是说这段代码从写下的那一刻起就是死代码：无论 HALCON 窗口开没开成功、
    // 无论主题深浅，屏幕上从来没有真正显示过这层颜色，唯一的效果是让 Theme::changed 每次都多做一次没人看得见
    // 的调色板拷贝。真正会被用户看到的"HALCON 窗口开成功之前"那段空白，其颜色由 Windows 对这块原生子窗口
    // 区域的默认擦除决定，不受 QPalette 控制；HALCON 窗口开成功之后的清屏色另有 ensureWindow() 里
    // SetWindowAttr("background_color", ...) 一次性设定（与这里删掉的 QPalette 无关，不受本次改动影响，
    // 该函数内有详细注释说明为什么只能设一次）
    // 20261004 ZJH 用户 10-04「要变浅」：图像区在浅色主题下变成浅底，运行中点顶栏切主题时已开的窗口也要跟着换——
    // 上面那段说的「只能设一次」是 set_window_attr（全局、只管接下来开的窗）；已开的窗口另有 set_window_param 的
    // 'background_color'（HALCON 26.05 文档写明 clear_window 用它清屏），在 applyThemeBackground 里设。
    // 以本控件为上下文连接：控件先析构时 Qt 自动断开，不会回调到已死对象
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { applyThemeBackground(); });
    // 20261012 ZJH Q5 取样：停手 60 ms 才发一次悬停（移动中只更新坐标，最新的胜）；确认态 600 ms 后自清
    m_pTouchTimer = new QTimer(this);
    m_pTouchTimer->setSingleShot(true);  // 20261031 ZJH 单发：停手才发
    m_pTouchTimer->setInterval(60);      // 20261031 ZJH 停手 60 ms
    connect(m_pTouchTimer, &QTimer::timeout, this, [this] {  // 20261031 ZJH 到点发悬停
        if (m_bTouch) emit touchHover(m_dTouchRow, m_dTouchCol);  // 20261031 ZJH 取样还开着才发
    });
    m_pTouchFade = new QTimer(this);  // 20261031 ZJH 确认态自清定时器
    m_pTouchFade->setSingleShot(true);                        // 20261031 ZJH 单发
    m_pTouchFade->setInterval(600);   // 20261031 ZJH 600 ms 后自清
    connect(m_pTouchFade, &QTimer::timeout, this, [this] {    // 20261031 ZJH 到点清掉确认态预览
        if (m_eTouchShade != TouchShade::Confirmed) return;   // 20261012 ZJH 期间已换成别的预览：不动
        m_vecTouchPreview.clear();    // 20261031 ZJH 清掉预览图元
        m_eTouchShade = TouchShade::None;                     // 20261031 ZJH 预览状态归零
        redraw();                     // 20261031 ZJH 重画去掉预览
    });
}

// 20261031 ZJH 主题切换：已开窗口的清屏色换成新令牌并重画
void HalconView::applyThemeBackground() {
    if (!m_pWindow) return;   // 还没开窗（或开失败）：开窗时 ensureWindow 会按当时的令牌设，这里不用管
    try {                     // 20261031 ZJH 换色失败只记日志
        // 已开窗口的清屏色（set_window_param，不是只管新窗口的 set_window_attr）；toUtf8() 临时对象活过整条表达式
        m_pWindow->SetWindowParam("background_color", Theme::instance().tokens().colorImageBg.name().toUtf8().constData());
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 换不了色
        // 换不了色不该拦住重画：底色留旧的，图照样能看
        QZ_LOGW("HalconView", QStringLiteral("SetWindowParam(background_color) 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    redraw();   // 立刻按新底色重画（不可见时 redraw 早退，重新可见时 paintEvent 会补画）
}

// 20261031 ZJH 析构：先摘绘制对象再关窗口，异常一律吞掉
HalconView::~HalconView() {
    // 20260904 ZJH 顺序有意义（Step 2.13）：drawing object 必须先于窗口处理。它还挂在窗口上时先 detach 再释放；
    // 若窗口先没了，detach 会对着已失效的窗口句柄抛异常。整段包 try/catch——析构函数抛异常等于 std::terminate，
    // 这里再危险的失败也不能向外传
    if (m_pDrawing) {
        try {  // 20261031 ZJH 摘对象失败只记日志
            if (m_pWindow) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing);                   // 20261031 ZJH 从窗口摘下绘制对象
            if (m_pWindow && m_pDrawing2) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing2);   // 20260914 ZJH M1-T6：环的内圆
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 摘不下
            QZ_LOGW("HalconView", QStringLiteral("析构 detach drawing object 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
        } catch (...) {  // 20261031 ZJH 其它异常也不往外抛
        }
        m_pDrawing.reset();  // 20261031 ZJH 释放绘制对象
        m_pDrawing2.reset();  // 20261031 ZJH 释放环的内圆
    }
    m_pWindow.reset();        // 20261031 ZJH 关掉 HALCON 窗口
}

// 20261031 ZJH 收下节流器给的一条记录（冻结或静态底图时整条不收）：换显示包与帧，图幅变了重新适配，再重画
void HalconView::showRecord(const RecordView& view) {
    // 20260904 ZJH 终审 I3：冻结期间底图与叠加**一起**冻住，直接返回。原实现只冻底图、显示包照换，于是
    // 冻住第 3 张图、100 ms 后画上去的却是第 4 张算出来的轮廓/卡尺框/拟合圆——框明显不在零件上。
    // 冻结是为了「把这一帧看仔细」，图元必须和这一帧同源，否则操作员看到的是一个永远对不齐的画面，
    // 最自然的结论是「这个算子在乱量」。
    // 20260907 ZJH T5 终审 Ruling 10（D4）改写：旧注释这里原话是"计数与检查项表由运行画面窗口类另走一路，
    // 照常刷新（设计 §6.1「图像停住，计数继续走」仍然成立）"——那是"只冻图像"的窄语义，已被收紧：右栏的
    // 本帧数据三件（判定块/检查项表/底栏件号与节拍）现在跟图像一起冻住，只有底栏的跨帧累计（OK/NG/丢帧）
    // 继续走。判定/检查项表本就该和屏幕上这张图同源（同本函数上面这条 I3 的理由），冻结中途换成下一帧算出
    // 来的判定，操作员没法把"这个数字"跟"眼前这张图"对上。
    // 20260907 ZJH 终审 F5 注释订正：这套收紧语义的开关在 U1-c 换成多工位网格时已经搬家——旧注释指的
    // `RunWindow::onFlushed` 里那句 `m_pView->frozen()` 早已不存在（图像区不再是单个 HalconView，成员 m_pView
    // 随之删除）。现在的判据是 `StepGate::admit()`（U1-c Task 1 的纯状态机）：它为假时 onFlushed 提前 return、
    // 只调 StatusFooter::setCumulative 把跨帧累计放过去。本类的 m_bFrozen 从"被回读的判据"降级成"窗口下发的
    // 结果"（RunWindow 进单帧时 setFrozen），只负责挡住图像这一半，不重复判断右栏该不该刷
    // 20260907 ZJH SM P2 Task 6：静态图会话期间新帧一律不接，底图换成别的图，用户正在画的区域就落到另一张图上了
    if (m_bFrozen || m_bStatic) return;
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：换帧了，光标下那个像素的值也换了
    m_pDisplay = view.pDisplay;  // 20261031 ZJH 换上这一条的显示包
    // 20260904 ZJH view.pFrame 可能为空——桥的在途上限保护主线程，这一条只带计数与显示包不带像素，不算错误；
    // 保留原帧而不是清空：这一跳只是没给像素，不代表"没有图"，清了会以 10 Hz 闪黑
    // （冻结的情况已在函数顶部返回，这里不必再判 m_bFrozen）
    if (view.pFrame) {
        m_pFrame = view.pFrame;  // 20261031 ZJH 换上新帧
        // 20261106 ZJH 帧在采集线程建：界面线程之后在这张图上涂掩模 / 框选区时生成的区域，按本线程的裁剪范围裁（见 HalconEngine.h）
        ensureRegionClipFits(m_pFrame->hoImage);
        // 20260926 ZJH P3 复查 R12：画面上是替身时 m_nImgW/H 是**替身**的图幅，不能拿新帧的图幅去比——输出图幅与底图
        // 不同的算子（几何校正裁切、图像变换缩放）下每次自动重跑都会比出「变了」、按底图重新适配，把用户放大的那块
        // 重置掉，中间还闪一帧错位画面。替身留不留、要不要重适配由紧随其后的 set/clearDisplayOverride 决定
        // （同 beginStaticImage 的处理）
        if (hasDisplayOverride()) { redraw(); return; }
        // 20260909 ZJH U1-e A 修复轮 1（I1 纵深防御）：未初始化的 HImage 不问图幅。上游（displayFrameFor）
        // 已经把这种帧换成空指针，本守卫是第二道——本类是全项目唯一把 HImage 交给 HALCON 窗口的地方，
        // 任何一条现在或将来的路径喂进未初始化的图，代价都是每帧一条 Warn 加下面 redraw() 的整段跳过。
        // 写法同 setEditRegion 对 HRegion 的既有守卫（IsInitialized() 见 HObjectBase.h:60）
        if (m_pFrame->hoImage.IsInitialized()) try {
            // 20260904 ZJH HImage::Width()/Height() 返回 HTuple（单元素），.L() 取第一个元素的整数值；
            // 图幅正常时不会抛，但帧数据万一异常（理论上不该发生），这里兜一下，别让 showRecord 直接崩出去
            const int nW = static_cast<int>(m_pFrame->hoImage.Width().L());
            const int nH = static_cast<int>(m_pFrame->hoImage.Height().L());  // 20261031 ZJH 新帧的高
            if (nW != m_nImgW || nH != m_nImgH) {  // 20261031 ZJH 图幅变了
                // 20260904 ZJH 图幅变了（换方案、换相机分辨率）：旧的可视矩形是按老图幅算的，直接沿用会错位
                // 或露黑边，重新以新图幅居中适配；fitToWindow() 内部会调 redraw()，下面不用再画一次
                m_nImgW = nW;
                m_nImgH = nH;  // 20261031 ZJH 记下新高
                fitToWindow();  // 20261031 ZJH 按新图幅居中适配（内部会重画）
                return;         // 20261031 ZJH 已经画过
            }
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图幅失败
            QZ_LOGW("HalconView", QStringLiteral("读取帧尺寸失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告，照样重画
        }
    }
    redraw();  // 20261031 ZJH 按新数据重画
}

// 20261031 ZJH 清掉当前帧、显示包与静态会话的全部状态并涂黑
void HalconView::clear() {
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：画面归零，读数跟着（只剩尺寸 / 清空）
    // 20260904 ZJH 终审 C2：把「正在显示的这一帧」整套状态归零。这些字段必须一起清，缺一个都会留下假象：
    // m_pFrame 是底图（redraw() 看它为空就 ClearWindow 涂黑），m_pDisplay 是叠加图元（不清就会把旧工位的
    // 轮廓画在黑底上），m_nImgW/H 是图幅（不清则下一张同幅图到达时 showRecord 的「图幅变了才 fit」判断
    // 不成立、沿用上一个工位的缩放矩形），m_bPartValid 让下一次 applyPart 重新走 fitToWindow；
    // 20260907 ZJH 修复轮 1 Important 1 补：m_bStatic/m_hoStatic/m_vecStaticOverlays/m_bEditRegion/
    // m_hoEditRegion/m_strEditColor 这一组静态图会话状态也必须一起清——clear() 常在切工位时调用，若漏了
    // 这几个字段，m_bStatic 仍是 true 而上面几行已经把 m_nImgW/H 清零、m_bPartValid 置假，redraw() 会拿着
    // 已经失效的图幅信息继续画 m_hoStatic（此刻理应已经离开静态会话），编辑区域也会跟着把上一个工位画的
    // 内容叠到新工位的底图上。这里直接就地置位归零，不调 endStaticImage()/clearEditRegion()——那两个函数
    // 各自都会 redraw() 一次，本函数末尾已经统一 redraw() 一次，调用现成函数只会多画一遍白费功夫
    // 释放 m_pFrame 同时把那一块相机池块还给池子——界面持帧账要求视图只钉住"当前正在看的那一帧"
    m_pFrame.reset();
    m_pDisplay.reset();  // 20261031 ZJH 丢掉显示包
    m_nImgW = 0;         // 20261031 ZJH 图幅宽归零
    m_nImgH = 0;         // 20261031 ZJH 图幅高归零
    m_bPartValid = false;                   // 20261031 ZJH 视野作废，下次重新适配
    m_bEditPan = false;                     // 20261111 ZJH 评审 S4：画面归零（换工位 / 清空）：编辑态左键平移的标记也清，不带到下一幅图
    m_bStatic = false;                      // 20261031 ZJH 退出静态图模式
    m_hoStatic = HalconCpp::HImage();       // 20260907 ZJH 释放静态底图持有的 HALCON 对象，不留着已经不代表任何东西的老图
    m_vecStaticOverlays.clear();            // 20261031 ZJH 清掉静态叠加
    m_bEditRegion = false;                  // 20261031 ZJH 不再叠编辑区域
    m_hoEditRegion = HalconCpp::HRegion();  // 20260907 ZJH 同上，释放编辑区域对象
    m_bEditRegion2 = false;                 // 20261104 ZJH P5-6 第二层一起清
    m_hoEditRegion2 = HalconCpp::HRegion();
    m_strEditColor.clear();        // 20261031 ZJH 清掉编辑区域的颜色
    dropOverrideForBaseChange();   // 20260925 ZJH B5：画面归零，替身一并撤（它描述的是被清掉的那张底图）
    redraw();                      // 20261031 ZJH 重画：没帧可画就涂黑
}

// 20261031 ZJH 只画某个节点的图元，空 = 全部，立刻重画
void HalconView::setNodeFilter(const QString& strNode) {
    // 20260904 ZJH 立刻重画：切换选中节点时叠加图元的过滤要马上反映，不等下一帧——工位可能已经停了，下一帧
    // 遥遥无期，用户点了节点树没反应会以为是卡住了
    m_strNodeFilter = strNode;
    redraw();  // 20261031 ZJH 立刻按新过滤重画
}

// 20261031 ZJH 设冻结：只翻标志，不重画
void HalconView::setFrozen(bool bFrozen) {
    // 20260904 ZJH 单纯翻标志位：画面此刻不变——冻结不影响已经显示的这帧，只影响下一次 showRecord 要不要换
    // 底图；这里不主动 redraw()，没有新数据也没什么可重画的
    m_bFrozen = bFrozen;
}

// 20261031 ZJH 把整张图放进窗口，倍率吸到整数档并重画
void HalconView::fitToWindow() {
    if (!fitPartGeometry()) return;   // 20261104 ZJH 图幅或控件尺寸还没有：不算也不画（原因见 fitPartGeometry）
    redraw();             // 20261031 ZJH 按新视野重画
}

// 20261104 ZJH P5-5 从 fitToWindow 拆出来的几何那一半：只算视野、不碰 HALCON（resizeEvent 在窗口重建之前也要算）
bool HalconView::fitPartGeometry() {
    // 20260904 ZJH 图幅为 0（还没收到过带尺寸的帧）或控件自身尚无有效尺寸（第一帧恰好在控件还没铺开、
    // width()/height() 仍是 0 时到达）时，fitRect 内部的除零保护都会直接返回全零矩形——那样的矩形毫无意义，
    // 也不该被当成"已适配过"，故提前返回：既不误置 m_bPartValid，也不必再画一次空窗口。少了控件尺寸这半句
    // 判断的话，m_bPartValid 会被错误地置真，直到下一次真正 resize 之前，SetPart(0,0,0,0) 会一直生效
    if (m_nImgW <= 0 || m_nImgH <= 0 || width() <= 0 || height() <= 0) return false;
    // 20260921 ZJH 适配之后把倍率吸到档位（整数倍缩放吸附）。
    // 代价是**图不再正好占满窗口**：640 宽的图放进 1584 宽的窗口，连续倍率是 2.414，吸附到 2 之后
    // 只占 1280，两侧各留 152 px 白边。这是这个特性本身要的——整数倍才能让每个图像像素是均匀方块，
    // 与 HDevelop 的观感一致；窗口再拉大一点档位会跳到 3，图又占满。
    // 注意用 deviceExtent() 而不是 width()/height()：吸附是按**物理像素**算的，
    // 用逻辑像素会在 150% 缩放的屏幕上把 2 倍算成 3 倍
    {
        // fitRect 只用到视图的**宽高比**，逻辑/物理像素都一样（DPR 自己消掉）；
        // 而吸附算的是**绝对倍率**（屏幕像素 / 图像像素），必须按物理像素来，
        // 否则在 150% 缩放的屏幕上会把 2 倍算成 3 倍
        const QSize szDev = deviceExtent();
        m_part = snapRect(fitRect(m_nImgW, m_nImgH, width(), height()), szDev.width(), szDev.height());  // 20261031 ZJH 按宽高比适配，再按物理像素把倍率吸到档位
    }
    m_bPartValid = true;  // 20261031 ZJH 视野有效
    m_bFitted = true;     // 20261104 ZJH P5-5 整图适配来的：之后改尺寸重新适配（缩放 / 平移时清掉）
    return true;          // 20261104 ZJH 算好了
}

// 20261031 ZJH 底图换成一张静态图，此后不再接实况帧
void HalconView::beginStaticImage(const HalconCpp::HImage& hoImage) {
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：底图换了
    m_hoStatic = hoImage;       // 20261031 ZJH 记下静态底图（句柄拷贝）
    ensureRegionClipFits(hoImage);   // 20261106 ZJH 调机图常是钉住的相机帧：同 showRecord
    m_bStatic = true;           // 20261031 ZJH 进静态图模式
    // 20260925 ZJH B5：有替身时画面上是替身，换底图不改画面图幅，只重画一次。替身留不留由宿主定（见头文件）：
    // 节点设置窗口试跑回填时先留着旧替身、紧接着换上新的，中间不闪一下底图
    if (hasDisplayOverride()) { redraw(); return; }
    try {  // 20261031 ZJH 读图幅失败只记日志
        const int nW = static_cast<int>(hoImage.Width().L()), nH = static_cast<int>(hoImage.Height().L());  // 20261031 ZJH 静态图的宽与高
        if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }   // fitToWindow 内部 redraw
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图幅失败
        QZ_LOGW("HalconView", QStringLiteral("静态图尺寸读取失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告，照样重画
    }
    redraw();                   // 20261031 ZJH 重画
}
// 20261031 ZJH 退出静态图模式：撤替身、清静态叠加与编辑区域，回到实况帧
void HalconView::endStaticImage() {
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：回实况帧
    dropOverrideForBaseChange();   // 20260925 ZJH B5：退出静态模式 = 画面要回实况帧，替身不能挂着
    m_bStatic = false;                      // 20261031 ZJH 退出静态图模式
    m_hoStatic = HalconCpp::HImage();       // 20260907 ZJH 修复轮 1 minor(a)：静态图会话结束，释放持有的 HALCON 对象，不留着已经不代表任何东西的老图
    m_vecStaticOverlays.clear();            // 20261031 ZJH 清掉静态叠加
    // 20260907 ZJH 修复轮 1 minor(b)：就地置位而不调 clearEditRegion()——那个函数自己会 redraw() 一次，
    // 这里跟下面这一次 redraw()/fitToWindow() 合并成一次，不用画两遍
    m_bEditRegion = false;
    m_hoEditRegion = HalconCpp::HRegion();  // 同上，释放编辑区域对象
    m_strEditColor.clear();                 // 20261031 ZJH 清掉编辑区域的颜色
    m_bEditRegion2 = false;                 // 20261104 ZJH P5-6 第二层一起清
    m_hoEditRegion2 = HalconCpp::HRegion();
    // 20260907 ZJH 回到实况帧：尺寸可能与静态图不同，按 showRecord 同一套规则重新适配
    if (m_pFrame) {
        try {  // 20261031 ZJH 读图幅失败只记日志
            const int nW = static_cast<int>(m_pFrame->hoImage.Width().L()), nH = static_cast<int>(m_pFrame->hoImage.Height().L());  // 20261031 ZJH 实况帧的宽与高
            if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }  // 20261031 ZJH 图幅变了：重新适配（内部会重画）
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图幅失败
            // 20260907 ZJH 修复轮 1 Important 4：与 beginStaticImage 失败分支对称，之前这里是静默吞掉——
            // 尺寸读取失败虽不致命（下面照样 redraw()，只是没重新 fit），但发生了就该留痕，不能连日志都没有
            QZ_LOGW("HalconView", QStringLiteral("回实况帧尺寸读取失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
    }
    redraw();  // 20261031 ZJH 重画
}
// 20260921 ZJH 嵌套静态底图：在宿主那一层**之上**再铺一张（头文件里写了为什么要分成两对）。
// 这里把宿主那一层连同它的叠加一起压栈，剩下的直接复用 beginStaticImage —— 换图、尺寸变化就重新 fit，
// 两条路只有一份实现，不会在"什么时候该 fitToWindow"这种细节上分叉
void HalconView::pushStaticImage(const HalconCpp::HImage& hoImage) {
    // 20260925 ZJH B5：会话要在**它自己那张参考图**上画，替身先撤；m_nImgW/H 此刻还是替身的图幅，
    // 下面 beginStaticImage 按它比较——比的正是「画面上原来那张」与「会话这张」，该重新适配就会适配
    dropOverrideForBaseChange();
    m_vecStaticStack.push_back(StaticLayer{m_hoStatic, m_vecStaticOverlays, m_bStatic});  // 20261031 ZJH 宿主这一层连同叠加与模式一起压栈
    beginStaticImage(hoImage);  // 20261031 ZJH 铺上会话这一张
}

// 20260921 ZJH 弹回上一层。注意这里**不能**转调 endStaticImage()：那个函数的语义是"退出静态图模式"，
// 正是它把画面扔回空实况帧造成黑屏的
void HalconView::popStaticImage() {
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：弹回上一层
    dropOverrideForBaseChange();   // 20260925 ZJH B5：理论上会话期间不会有替身（宿主把切换器禁了），防一手
    // 没人压过栈：说明调用方并不在嵌套会话里，退化成老行为，不把这次调用吞掉
    if (m_vecStaticStack.isEmpty()) { endStaticImage(); return; }
    const StaticLayer layer = m_vecStaticStack.takeLast();  // 20261031 ZJH 取出上一层
    // 编辑区域是**本层**独有的（会话画出来的那块），无条件清掉——与 endStaticImage 同款处理
    m_bEditRegion = false;
    m_hoEditRegion = HalconCpp::HRegion();     // 20261031 ZJH 释放编辑区域
    m_bEditRegion2 = false;                    // 20261104 ZJH P5-6 第二层一起清
    m_hoEditRegion2 = HalconCpp::HRegion();
    m_strEditColor.clear();                    // 20261031 ZJH 清掉编辑区域的颜色
    m_vecStaticOverlays = layer.vecOverlays;   // 宿主那一层的叠加原样还回去
    // 压栈时宿主根本不在静态模式：弹回去就该回实况帧，交给 endStaticImage 走它那条既有的路
    if (!layer.bStatic) { endStaticImage(); return; }
    m_hoStatic = layer.hoImage;                // 20261031 ZJH 换回上一层的底图
    m_bStatic = true;                          // 仍在静态图模式，只是换回了外层那张
    try {  // 20261031 ZJH 读图幅失败只记日志
        const int nW = static_cast<int>(layer.hoImage.Width().L()), nH = static_cast<int>(layer.hoImage.Height().L());  // 20261031 ZJH 上一层底图的宽与高
        // 尺寸与会话那张不同（参考图常常比工作图小）：按同一套规则重新适配，fitToWindow 内部会 redraw
        if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图幅失败
        // 与 begin/endStaticImage 的失败分支对称：不致命（下面照样 redraw），但发生了必须留痕
        QZ_LOGW("HalconView", QStringLiteral("弹回上一层静态图时尺寸读取失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    redraw();  // 20261031 ZJH 重画
}
// 20260925 ZJH B5：显示替身。契约见头文件 setDisplayOverride 的注释
void HalconView::setDisplayOverride(const HalconCpp::HImage& hoImage, bool bDrawOverlays, const QString& strReadoutLabel) {
    // 传未初始化的图 = 撤替身，调用方不用分两次调
    if (!hoImage.IsInitialized()) { clearDisplayOverride(); return; }
    m_hoOverride = hoImage;                 // 只拷句柄：像素的寿命由调用方连同它的 keepAlive 一起持有
    ensureRegionClipFits(hoImage);   // 20261106 ZJH 替身是别的线程算出的图：同 showRecord
    m_bOverrideOverlays = bDrawOverlays;    // 20261031 ZJH 替身上画不画叠加
    m_strOverrideLabel = strReadoutLabel;   // 20261031 ZJH 替身的读数前缀
    adoptDisplayedSize();                   // 20261031 ZJH 按替身图幅适配或重画
}

// 20261031 ZJH 撤掉替身回到底图，图幅不同就重新适配
void HalconView::clearDisplayOverride() {
    if (!m_hoOverride.IsInitialized()) return;   // 本来就没有替身：不白重画一遍
    m_hoOverride = HalconCpp::HImage();          // 20261031 ZJH 释放替身
    m_bOverrideOverlays = false;                 // 20261031 ZJH 替身叠加标志归零
    m_strOverrideLabel.clear();                  // 20261031 ZJH 清掉读数前缀
    adoptDisplayedSize();   // 底图与替身图幅可能不同（几何校正、图像变换）：按底图重新适配
}

// 20261031 ZJH 本类自己的动作撤替身：只清字段并发信号，重画留给调用处
void HalconView::dropOverrideForBaseChange() {
    if (!m_hoOverride.IsInitialized()) return;  // 20261031 ZJH 没有替身：什么都不做
    m_hoOverride = HalconCpp::HImage();         // 20261031 ZJH 释放替身
    m_bOverrideOverlays = false;                // 20261031 ZJH 替身叠加标志归零
    m_strOverrideLabel.clear();      // 20261031 ZJH 清掉读数前缀
    emit displayOverrideCleared();   // 不重画：调用处（压层/弹层/退出静态/clear）紧接着自己会画
}

// 20261031 ZJH 画面上此刻那张：替身、静态底图、实况帧依次取第一个有的
HalconCpp::HImage HalconView::displayedImage() const {
    if (m_hoOverride.IsInitialized()) return m_hoOverride;  // 20261031 ZJH 有替身取替身
    if (m_bStatic) return m_hoStatic;                       // 20261031 ZJH 静态模式取静态底图
    return m_pFrame ? m_pFrame->hoImage : HalconCpp::HImage();  // 20261031 ZJH 否则取实况帧，没帧为未初始化
}

// 20261031 ZJH 底图：静态图或当前帧，不看替身
HalconCpp::HImage HalconView::baseImage() const {
    if (m_bStatic) return m_hoStatic;   // 20261012 ZJH 静态图（ROI 参考图 / 用例）
    return m_pFrame ? m_pFrame->hoImage : HalconCpp::HImage();   // 20261012 ZJH 当前帧（没有帧 = 未初始化）
}

// 20261031 ZJH 按画面上那张的图幅：变了重新适配，没变只重画
void HalconView::adoptDisplayedSize() {
    scheduleReadoutRefresh();   // 20260925 ZJH P3 复查 R10：切了输入 / 输出（替身换了），前缀与值都要重读
    const HalconCpp::HImage hoShow = displayedImage();  // 20261031 ZJH 画面上此刻那张
    if (hoShow.IsInitialized()) {                       // 20261031 ZJH 有图才读图幅
        try {                   // 20261031 ZJH 读图幅失败只记日志
            const int nW = static_cast<int>(hoShow.Width().L()), nH = static_cast<int>(hoShow.Height().L());  // 20261031 ZJH 那张图的宽与高
            // 图幅变了才重新适配（fitToWindow 内部会重画）；没变保留缩放与位置——切图对比的就是同一块
            if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图幅失败
            QZ_LOGW("HalconView", QStringLiteral("显示图尺寸读取失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告，照样重画
        }
    }
    redraw();  // 20261031 ZJH 重画
}

void HalconView::setStaticOverlays(const QVector<abi::OverlayItem>& vec) { m_vecStaticOverlays = vec; redraw(); }  // 20261031 ZJH 换静态叠加并重画
// 20261031 ZJH 设编辑区域与填充色，空区域按清除处理，并重画
void HalconView::setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) {
    // 20260907 ZJH 修复轮 1 Important 2：头文件承诺"传空区域等价于 clearEditRegion()"，原实现却无条件把
    // m_bEditRegion 置真——未初始化/空的 HRegion 会在每次 redraw() 都被 DispObj 一次，若这一步恰好抛异常
    // （两次都抛：SetColor 的 try 分支与 catch 里的兜底分支都失败），紧跟在后面的 FlushBuffer() 会被跳过。
    // 用 AreaCenter 的返回值判断是否真有内容——HRegion.h:1434 确认 `Hlong AreaCenter(double*, double*) const`
    // 返回值就是区域像素数（面积），<=0 视为空；IsInitialized()（HObjectBase.h:60）先挡掉压根没初始化过的
    // HRegion（对未初始化对象调 AreaCenter 本身就可能抛）。两步都可能抛，异常时按"空"处理，不能让这段
    // 判断本身的失败挡住 m_hoEditRegion/m_strEditColor 的正常赋值
    bool bEmpty = true;
    try {  // 20261031 ZJH 判空失败按空处理
        if (hoRegion.IsInitialized()) {  // 20261031 ZJH 初始化过才问面积
            double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 面积重心（这里只要面积）
            bEmpty = hoRegion.AreaCenter(&dRow, &dCol) <= 0;  // 20261031 ZJH 面积不大于 0 算空
        }
    } catch (HalconCpp::HException&) {                        // 20261031 ZJH 判空失败
        bEmpty = true;  // 20261031 ZJH 按空处理
    }
    m_hoEditRegion = hoRegion; m_strEditColor = strColor; m_bEditRegion = !bEmpty; redraw();  // 20261031 ZJH 记下区域与颜色，非空才叠显，立刻重画
}
void HalconView::clearEditRegion() { m_bEditRegion = false; redraw(); }                       // 20261031 ZJH 去掉编辑区域叠显并重画

// 20261104 ZJH P5-6 第二层编辑区域（见头文件）：判空同第一层
void HalconView::setSecondEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) {
    bool bEmpty = true;                       // 20261104 ZJH 判空失败按空处理
    try {
        if (hoRegion.IsInitialized()) {       // 20261104 ZJH 初始化过才问面积
            double dRow = 0.0, dCol = 0.0;    // 20261104 ZJH 面积重心（只要面积）
            bEmpty = hoRegion.AreaCenter(&dRow, &dCol) <= 0;
        }
    } catch (HalconCpp::HException&) {        // 20261104 ZJH 判空失败
        bEmpty = true;
    }
    m_hoEditRegion2 = hoRegion; m_strEditColor2 = strColor; m_bEditRegion2 = !bEmpty; redraw();   // 20261104 ZJH 记下，非空才叠显
}
void HalconView::clearSecondEditRegion() { m_bEditRegion2 = false; redraw(); }   // 20261104 ZJH 去掉第二层

// 20261104 ZJH P5-6 逐点画多边形（见头文件）：与其它图上交互互斥
void HalconView::beginPolygonDraw() {
    endTouch();                                   // 20261104 ZJH 与取样互斥
    if (m_bRoiEditing) endRoiEdit(false);         // 20261104 ZJH 手柄挂着：先收掉
    cancelRoiDraw();                              // 20261104 ZJH 拖框中：退出
    cancelStamp();                                // 20261104 ZJH 等粘贴落点：退出
    if (hasDisplayOverride() && !m_bRoiKeepsOverride) {   // 20261104 ZJH 画在底图上（同 beginRoiDraw）；20261111 ZJH 宿主说画在这张替身上的不撤
        clearDisplayOverride();
        emit displayOverrideCleared();
    }
    m_bPolyDrawing = true;                        // 20261104 ZJH 进逐点画
    m_vecPoly.clear();                            // 20261104 ZJH 一个顶点都还没有
    m_bPolyCursor = false;                        // 20261104 ZJH 光标还没进来
    setCursor(Qt::CrossCursor);                   // 20261104 ZJH 十字光标：点一下放一个顶点
}
void HalconView::cancelPolygonDraw() {
    if (!m_bPolyDrawing) return;                  // 20261104 ZJH 本来就没在画
    m_bPolyDrawing = false;                       // 20261104 ZJH 退出
    m_vecPoly.clear();                            // 20261104 ZJH 丢掉放过的顶点
    unsetCursor();                                // 20261104 ZJH 光标复原
    redraw();                                     // 20261104 ZJH 擦掉橡皮线
}
bool HalconView::popPolygonVertex() {
    if (!m_bPolyDrawing || m_vecPoly.isEmpty()) return false;   // 20261104 ZJH 没有可撤的顶点
    m_vecPoly.removeLast();                       // 20261104 ZJH 撤掉最后一个
    redraw();                                     // 20261104 ZJH 橡皮线跟上
    return true;
}

// 20261104 ZJH P5-6 粘贴落点（见头文件）
void HalconView::beginStamp(double dHeight, double dWidth) {
    endTouch();                                   // 20261104 ZJH 与取样互斥
    if (m_bRoiEditing) endRoiEdit(false);         // 20261104 ZJH 手柄挂着：先收掉
    cancelRoiDraw();                              // 20261104 ZJH 拖框中：退出
    cancelPolygonDraw();                          // 20261104 ZJH 逐点画中：退出
    m_bStamp = true;                              // 20261104 ZJH 等落点
    m_dStampH = dHeight;                          // 20261104 ZJH 块高
    m_dStampW = dWidth;                           // 20261104 ZJH 块宽
    m_bStampCursor = false;                       // 20261104 ZJH 光标还没进来
    setCursor(Qt::CrossCursor);                   // 20261104 ZJH 十字光标：点一下放下
}
void HalconView::cancelStamp() {
    if (!m_bStamp) return;                        // 20261104 ZJH 本来就没在等
    m_bStamp = false;                             // 20261104 ZJH 退出
    unsetCursor();                                // 20261104 ZJH 光标复原
    redraw();                                     // 20261104 ZJH 擦掉预览框
}

// 20261104 ZJH P5-6 手柄外按下接着画（见头文件）：按在图形外接框外一圈（12 个逻辑像素）才算「外」，按在手柄上交给 HALCON 拖
bool HalconView::chainDrawAt(const QPoint& ptWidget) {
    if (!m_bRoiEditing || m_strChainShape.isEmpty() || m_bFreehand) return false;   // 20261104 ZJH 没挂手柄 / 不接 / 画笔
    QPointF pt;                                   // 20261104 ZJH 按下点的图像坐标（x = 行、y = 列）
    // 20261111 ZJH 外接框判定抽成 roiHitAtWidget（与编辑态左键平移共用，口径不变：按下点钳到图内、手柄那一圈 12 逻辑像素）。
    // 只有「外面」才接着画；按在图形 / 手柄上、或说不清（换算不出、读不出手柄、别的形状）都交给 HALCON
    if (roiHitAtWidget(ptWidget, 12.0, true, &pt) != RoiHit::Outside) return false;
    const QString strShape = m_strChainShape;     // 20261104 ZJH 接着画什么（endRoiEdit 里宿主可能改它）
    endRoiEdit(true);                             // 20261104 ZJH 先按「确定」收起（交出 roiEdited：宿主按最后的手柄位置定这一笔）
    if (strShape == QStringLiteral("polygon")) {  // 20261104 ZJH 多边形：从这一点起逐点画
        beginPolygonDraw();
        m_vecPoly.push_back(pt);                  // 20261104 ZJH 这一下就是第一个顶点
        redraw();
    } else {                                      // 20261104 ZJH 矩形 / 椭圆：从这一点起拖
        beginRoiDraw(strShape);
        m_ptDraw0 = pt;                           // 20261104 ZJH 起点
        m_ptDraw1 = pt;                           // 20261104 ZJH 终点先与起点重合
        m_bDrawDragging = true;                   // 20261104 ZJH 已经按下：直接进拖
    }
    return true;                                  // 20261104 ZJH 接上了
}

// 20261111 ZJH 按下点相对正在编辑的图形落在哪（见头文件）
RoiHit HalconView::roiHitAtWidget(const QPoint& ptWidget, double dMarginLogical, bool bClamp, QPointF* pPtImage) const {
    if (!m_bRoiEditing || !m_pDrawing || m_bFreehand) return RoiHit::Unknown;   // 20261111 ZJH 没挂手柄 / 画笔态：说不清
    QPointF pt;                                   // 20261111 ZJH 按下点的图像坐标（x = 行、y = 列）
    if (bClamp) {                                 // 20261111 ZJH 钳到图内（chainDrawAt 的原口径：接着画的起点要落在图上）
        if (!freehandPointAt(ptWidget, &pt)) return RoiHit::Unknown;   // 20261111 ZJH 换算不出（没图）
    } else {                                      // 20261111 ZJH 不钳：图边外的灰底按实际位置算（贴边的框，外面那一圈才算得出「外面」）
        const QSize szView = size();              // 20261111 ZJH 控件尺寸（逻辑像素，同 freehandPointAt）
        if (m_nImgW <= 0 || m_nImgH <= 0 || szView.width() <= 0 || szView.height() <= 0) return RoiHit::Unknown;   // 20261111 ZJH 没图 / 没铺开
        double dRow = 0.0, dCol = 0.0;            // 20261111 ZJH 换算出的行、列
        widgetToImage(m_part, szView.width(), szView.height(), ptWidget.x(), ptWidget.y(), &dRow, &dCol);   // 20261111 ZJH 按当前视野换算
        pt = QPointF(dRow, dCol);                 // 20261111 ZJH 记下
    }
    if (pPtImage) *pPtImage = pt;                 // 20261111 ZJH 调用方要按下点（接着画的起点）
    QVariantMap roi;                              // 20261111 ZJH 手柄此刻框着哪里
    if (!readDrawingRoi(&roi, false)) return RoiHit::Unknown;   // 20261111 ZJH 读不出（圆环内圆比外圆大等）：说不清
    const QSize szDev = deviceExtent();           // 20261111 ZJH 物理像素尺寸
    if (szDev.height() <= 0 || m_part.height() <= 0.0) return RoiHit::Unknown;   // 20261111 ZJH 没铺开 / 视野还没有：余量换算不了
    const double dScale = m_part.height() / static_cast<double>(szDev.height());   // 20261111 ZJH 每个物理像素多少图像像素
    const double dMargin = dMarginLogical * devicePixelRatioF() * dScale;          // 20261111 ZJH 手柄那一圈换成图像像素（放得越大，一圈越窄）
    return roiHitAt(m_strRoiShape, roi, pt.x(), pt.y(), dMargin);   // 20261111 ZJH 交回三态
}

// 20261104 ZJH 从上一点平移到 ptNow（左键平移与右键 / 中键平移共用；原样从 mouseMoveEvent 抽出）
void HalconView::panStep(const QPoint& ptNow) {
    const QPoint ptDelta = ptNow - m_ptDragFrom;   // 20260904 ZJH 只算"这一小步"相对上一帧的增量，不是相对按下点的总位移
    // 20260904 ZJH 控件像素位移 → 图像位移：两个方向共用 m_part.height()/height() 这一个比例（Step 2.10
    // 原文），与 fitRect 保持宽高比一致的前提吻合。符号取负——鼠标往下拖，画面内容应跟着往下走（像抓着
    // 图拖），也就是可视矩形往上（行变小的方向）挪
    // 20260907 ZJH 评审修复轮 1 I1：dScale 的分母改用 deviceExtent().height()（物理像素，同 SetWindowExtents
    // 的基准），分子 ptDelta 也一并乘 devicePixelRatioF() 换成物理像素——两者必须同源改、不能只改一边：
    // 只改分母不改分子会让 dScale 变成"图像单位 / 物理像素"却仍然乘一个"逻辑像素"位移，凭空多除一次
    // devicePixelRatioF()，150% 缩放下拖拽手感会变慢 1.5 倍（同分子一起乘回来，效果与原始全逻辑像素写法
    // 完全等价，这里只是把"分子分母必须同一套单位"这件事显式钉死，不依赖两处以后一直被人同步维护）
    const qreal dDpr = devicePixelRatioF();
    const double dScale = m_part.height() / static_cast<double>(deviceExtent().height());  // 20261031 ZJH 每个物理像素对应多少图像像素
    m_part = panRect(m_part, -(ptDelta.y() * dDpr) * dScale, -(ptDelta.x() * dDpr) * dScale, m_nImgW, m_nImgH);  // 20261031 ZJH 按这一小步挪视野（方向取反，像抓着图拖）
    // 20260921 ZJH 平移不改倍率，但会让范围起点离开格子，于是重新贴回去。
    // 副作用是平移以"一个屏幕像素"为最小步长（格距 = 1/倍率 个图像像素 = 恰好 1 个屏幕像素）——
    // 这正是应该的：比一个屏幕像素更细的平移，画面上本来就看不出来
    { const QSize szDevPan = deviceExtent(); m_part = snapRect(m_part, szDevPan.width(), szDevPan.height()); }
    if (!ptDelta.isNull()) m_bFitted = false;   // 20261104 ZJH P5-5 用户拖过：改尺寸保住倍率与中心（评审 L4：按下没挪的不算）
    m_ptDragFrom = ptNow;   // 20260904 ZJH 更新为本次位置：下一次移动只算"下一小步"，不重复应用已经挪过的部分
    redraw();               // 20261031 ZJH 按新视野重画
}

// 20261031 ZJH 开始 ROI 编辑：按形状挂 HALCON 绘制对象（非阻塞），画笔走自采，全图填充开一个盖满整图的矩形
void HalconView::beginRoiEdit(const QString& strShape, const QVariantMap& roiInit) {
    endTouch();   // 20261012 ZJH Q5：与取样互斥（宿主也会先收，这里兜底）
    // 20260904 ZJH 已经在编辑另一个 ROI：先按"取消"结束上一个，不留悬挂的 drawing object，也不让两个 ROI
    // 编辑叠在一起（画面上会出现两套手柄，谁都拖不清楚）
    if (m_pDrawing) endRoiEdit(false);
    // 20260925 ZJH B5：ROI 一律画在底图上（训练、算子读的都是它）。画面此刻若是替身（输入/输出图），先撤回底图
    // ——图幅可能不同，要按底图重新适配，所以走会重画的 clearDisplayOverride，而不是只清字段
    if (hasDisplayOverride() && !m_bRoiKeepsOverride) {   // 20261111 ZJH 宿主说画在这张替身上的（第 2 路起的图）不撤
        clearDisplayOverride();  // 20261031 ZJH 撤掉替身（会按底图重新适配）
        emit displayOverrideCleared();  // 20261031 ZJH 告诉宿主切换器回到「底图」
    }
    if (!m_pWindow) {                   // 20261031 ZJH 还没开窗
        // 20260904 ZJH 没窗口没法挂 drawing object（开窗失败，或还没到第一次 showEvent）：视为取消，不静默吞掉
        QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：窗口未就绪"));
        emit roiEditCancelled();        // 20261031 ZJH 告诉宿主编辑没开成
        return;  // 20261031 ZJH 不往下建
    }
    // 20260907 ZJH SM P2 Task 6：多边形是第四种形状，走独立的 xld drawing object 构造路径（顶点数组而非
    // 固定参数个数），不复用下面 rect1/rect2/circle 共用的 roiToDrawingParams 换算——那条路径按形状固定
    // 参数个数取键，多边形点数不固定，硬塞进去反而别扭
    // 20260921 ZJH 全图填充：**不开任何 drawing object**，当场把"整幅图"这个形状报出去就完了（用户 09-21）。
    // 它没有可拖的手柄，也不需要——"整幅图"没有第二种画法。图幅取当前底图：
    // 静态会话（编辑掩模/负区域走的正是这条）用 m_hoStatic，它就是用户眼前那张参考图
    // 20260921 ZJH 全图填充（用户 09-21）：本质是"一个盖满整幅图的矩形"，所以**照常开一个 rect1
    // drawing object**，而不是当场把结果报出去。
    // 第一版我写成了当场 emit roiEdited —— 那会把用户按「擦除」的机会整个跳过：
    // 加入/擦除是靠宿主先设 m_nextStroke、再由按钮触发 endRoiEdit(true) 实现的（NodeSetupController::onRoiEdited），
    // 画完就自动并进去等于永远只能"加入"。走既有那条路，两个按钮才都还在
    if (strShape == QStringLiteral("fullimage")) {
        if (!m_hoStatic.IsInitialized()) {  // 20261031 ZJH 没有静态底图：没法知道整图多大
            QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：全图填充要有底图"));  // 20261031 ZJH 记警告
            emit roiEditCancelled();        // 20261031 ZJH 告诉宿主编辑没开成
            return;  // 20261031 ZJH 不往下建
        }
        try {        // 20261031 ZJH 建对象失败兜到 catch
            const Hlong nW = m_hoStatic.Width()[0].L(), nH = m_hoStatic.Height()[0].L();  // 20261031 ZJH 静态底图的宽与高
            m_pDrawing = std::make_unique<HalconCpp::HDrawingObject>();                   // 20261031 ZJH 新建绘制对象
            // 20260921 ZJH 内缩半个像素：drawing object 的手柄画在边界上，正好贴着图边时手柄有一半在画面外，
            // 用户想微调都抓不住。半像素不改变它覆盖的像素集合（GenRectangle1 按四舍五入取整）
            m_pDrawing->CreateDrawingObjectRectangle1(0.5, 0.5, static_cast<double>(nH) - 1.5, static_cast<double>(nW) - 1.5);
            m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing);  // 20261031 ZJH 挂到窗口上，出现手柄
            m_bRoiEditing = true;  // 20261031 ZJH 进编辑态
            // 形状记成 rect1：endRoiEdit 按它取 row1/column1/row2/column2 四个参数，
            // 而会话侧用的是自己记的 m_strSessionShape（"fullimage"），两边各取所需、互不打架
            m_strRoiShape = QStringLiteral("rect1");
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建对象失败
            m_pDrawing.reset();  // 20261031 ZJH 丢掉建了一半的对象
            QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 全图填充失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
            emit roiEditCancelled();  // 20261031 ZJH 告诉宿主编辑没开成
        }
        return;                       // 20261031 ZJH 全图填充到此为止
    }
    // 20260921 ZJH 自由路径：进入**自采模式**，不开 drawing object（HALCON 没有这一档交互图元）。
    // 采点在 mousePress/Move/Release 里做，松手时把轨迹当多边形顶点报出去
    if (strShape == QStringLiteral("freehand")) {
        m_bFreehand = true;  // 20261031 ZJH 进画笔态
        m_vecFreehand.clear();  // 20261031 ZJH 清掉旧轨迹
        m_bRoiEditing = true;   // 20261031 ZJH 进编辑态
        m_strRoiShape = strShape;  // 20261031 ZJH 记下形状
        // 20260921 ZJH 笔宽随 roiInit 传进来（宿主从界面那个「画笔 N px」读）。
        // 缺了按 30 —— 与界面缺省一致，不静默退化成 1 px 的发丝线
        m_dBrushSize = roiInit.contains(QStringLiteral("brush")) ? roiInit.value(QStringLiteral("brush")).toDouble() : 30.0;
        setCursor(Qt::CrossCursor);  // 20261031 ZJH 十字光标
        return;                      // 20261031 ZJH 画笔不建绘制对象
    }
    if (strShape == QStringLiteral("polygon")) {  // 20261031 ZJH 多边形
        HalconCpp::HTuple htRows, htCols;         // 20261031 ZJH 顶点的行、列两串
        QString strPolyErr;                       // 20261031 ZJH 顶点换算失败的原因
        if (!polygonRoiToTuples(roiInit, &htRows, &htCols, &strPolyErr)) { QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：%1").arg(strPolyErr)); emit roiEditCancelled(); return; }  // 20261031 ZJH 顶点不足 3 个或行列个数对不上：记警告、发取消
        try {  // 20261031 ZJH 建对象失败兜到 catch
            m_pDrawing = std::make_unique<HalconCpp::HDrawingObject>();  // 20261031 ZJH 新建绘制对象
            m_pDrawing->CreateDrawingObjectXld(htRows, htCols);          // 20261031 ZJH 按顶点建多边形对象
            m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing);         // 20261031 ZJH 挂到窗口上
            m_bRoiEditing = true;  // 20261031 ZJH 进编辑态
            m_strRoiShape = strShape;  // 20261031 ZJH 记下形状
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建对象失败
            m_pDrawing.reset();        // 20261031 ZJH 丢掉建了一半的对象
            QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 多边形失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
            emit roiEditCancelled();   // 20261031 ZJH 告诉宿主编辑没开成
        }
        return;                        // 20261031 ZJH 多边形到此为止
    }
    QVector<double> vecParams;         // 20261031 ZJH 按形状换成的参数
    QString strErr;                    // 20261031 ZJH 换算失败的原因
    // 20260904 ZJH 手写/回填的 ROI JSON 缺键就地报错，不静默补 0——ViewGeometry.h 的约定
    if (!roiToDrawingParams(strShape, roiInit, &vecParams, &strErr)) {
        QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：%1").arg(strErr));  // 20261031 ZJH 记警告
        emit roiEditCancelled();  // 20261031 ZJH 告诉宿主编辑没开成
        return;                   // 20261031 ZJH 不往下建
    }
    try {  // 20261031 ZJH 建对象失败兜到 catch
        m_pDrawing = std::make_unique<HalconCpp::HDrawingObject>();  // 20261031 ZJH 新建绘制对象
        // 20260904 ZJH CreateDrawingObjectRectangle1/2/Circle 是"就地构造"的成员函数而非静态工厂（HALCON 26.05
        // 头文件确认，任务简报已核实），直接在刚 new 出来的默认对象上调；参数顺序与 roiToDrawingParams 的输出
        // 顺序一一对应（ViewGeometry.h 注释：rect1→row1,col1,row2,col2；rect2→row,col,phi,len1,len2；circle→row,col,radius）
        if (strShape == QStringLiteral("rect1") && vecParams.size() >= 4) {
            m_pDrawing->CreateDrawingObjectRectangle1(vecParams[0], vecParams[1], vecParams[2], vecParams[3]);  // 20261031 ZJH 两角
        } else if (strShape == QStringLiteral("rect2") && vecParams.size() >= 5) {  // 20261031 ZJH 旋转矩形
            m_pDrawing->CreateDrawingObjectRectangle2(vecParams[0], vecParams[1], vecParams[2], vecParams[3], vecParams[4]);  // 20261031 ZJH 中心、角度、两个半长
        } else if (strShape == QStringLiteral("circle") && vecParams.size() >= 3) {  // 20261031 ZJH 圆
            m_pDrawing->CreateDrawingObjectCircle(vecParams[0], vecParams[1], vecParams[2]);  // 20261031 ZJH 圆心与半径
        } else if (strShape == QStringLiteral("ellipse") && vecParams.size() >= 5) {          // 20261031 ZJH 椭圆
            // 20260914 ZJH M1-T6：签名先查 HDrawingObject.h——CreateDrawingObjectEllipse(Row, Column, Phi, Radius1, Radius2)，
            // 与 ViewGeometry 表里 row,col,phi,ra,rb 的顺序一致
            m_pDrawing->CreateDrawingObjectEllipse(vecParams[0], vecParams[1], vecParams[2], vecParams[3], vecParams[4]);
        } else if (strShape == QStringLiteral("annulus") && vecParams.size() >= 4) {  // 20261031 ZJH 圆环
            // 20260914 ZJH M1-T6：环 = 外圆 + 内圆两个对象（HALCON 没有环的 drawing object）。
            // 外圆是 m_pDrawing（圆心以它为准），内圆是 m_pDrawing2，各自可拖；取回时若内径 ≥ 外径按取消处理
            m_pDrawing->CreateDrawingObjectCircle(vecParams[0], vecParams[1], vecParams[3]);
            m_pDrawing2 = std::make_unique<HalconCpp::HDrawingObject>();  // 20261031 ZJH 内圆另建一个对象
            m_pDrawing2->CreateDrawingObjectCircle(vecParams[0], vecParams[1], vecParams[2]);  // 20261031 ZJH 同心、半径取内径
        } else {  // 20261031 ZJH 形状不认识或参数不够
            // 20260904 ZJH roiToDrawingParams 只认表里那几种形状（20260914 M1-T6 起含 ellipse/annulus）且已按形状校验过键的个数，理论上
            // 走不到这里；防御式兜底，不让半初始化的 m_pDrawing 挂到窗口上
            m_pDrawing.reset();
            QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：未知形状或参数不足 %1").arg(strShape));  // 20261031 ZJH 记警告
            emit roiEditCancelled();  // 20261031 ZJH 告诉宿主编辑没开成
            return;                   // 20261031 ZJH 不挂窗口
        }
        // 20260904 ZJH 挂到窗口上才会真正出现手柄、才能交互；非阻塞——挂完立刻返回，用户拖动由 HALCON 自己接管
        m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing);
        if (m_pDrawing2) m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing2);   // 20260914 ZJH M1-T6：环的内圆
        m_bRoiEditing = true;      // 20261031 ZJH 进编辑态
        m_strRoiShape = strShape;  // 20261031 ZJH 记下正在编辑的形状
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建或挂绘制对象失败
        m_pDrawing.reset();        // 20261031 ZJH 丢掉建了一半的对象
        m_pDrawing2.reset();       // 20261031 ZJH 环的内圆一并丢掉
        QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
        emit roiEditCancelled();   // 20261031 ZJH 告诉宿主编辑没开成
    }
}

// 20260930 ZJH 方案 G：从正在编辑的 drawing object 读出当前框（原先整段写在 endRoiEdit 的「确定」分支里，
// 实时回报要反复读，抽出来两处共用）。bLog 假 = 静默（定时读的时候，一条读不出的原因不该每 150 ms 刷一遍日志）。
// 返回假 = 读不出或换算得空表——调用方按「没有有效的框」处理，绝不把空表当 ROI 用（见下面终审 I4 那段）
bool HalconView::readDrawingRoi(QVariantMap* pOut, bool bLog) const {
    if (!pOut || !m_pDrawing) return false;   // 不在编辑态：没有框可读
    // 20260907 ZJH SM P2 Task 6：多边形走独立取参路径——GetDrawingObjectParams("row"/"column") 直接拿
    // 顶点数组（Task 1 已在本机验证：CreateDrawingObjectXld 建出的 xld drawing object 答得出这两个参数名，
    // HDrawingObject.h:147/:136），不进下面 rect1/rect2/circle 共用的 htNames 定长参数表逻辑
    if (m_strRoiShape == QStringLiteral("polygon")) {
        try {  // 20261031 ZJH 取参数失败当读不出
            const QVariantMap mapRoi = tuplesToPolygonRoi(m_pDrawing->GetDrawingObjectParams("row"), m_pDrawing->GetDrawingObjectParams("column"));   // V6：参数名 row/column
            if (mapRoi.value(QStringLiteral("rows")).toList().size() < 3) return false;   // 围不出面积
            *pOut = mapRoi;  // 20261031 ZJH 交出多边形
            return true;     // 20261031 ZJH 读成了
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 取参数失败
            if (bLog) QZ_LOGW("HalconView", QStringLiteral("endRoiEdit 多边形取参数失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 要记日志时才记
            return false;    // 20261031 ZJH 读不出
        }
    }
    try {                    // 20261031 ZJH 取参数失败当读不出
        // 20260904 ZJH GenParamName 用的是 HALCON 自己的参数名（get_drawing_object_params 参考文档核实，
        // 报告里写了核实过程），与 roiToDrawingParams/drawingParamsToRoi 用的 JSON 键名（r1/c1/... 等）
        // 是两套不同的名字，只靠顺序一一对应；按形状拼出对应的参数名 tuple，一次取回，不用来回调好几次
        HalconCpp::HTuple htNames;
        if (m_strRoiShape == QStringLiteral("rect1")) {  // 20261031 ZJH 轴对齐矩形：两角
            htNames.Append(HalconCpp::HTuple("row1")).Append(HalconCpp::HTuple("column1"))  // 20261031 ZJH 参数名：左上行列、右下行列
                   .Append(HalconCpp::HTuple("row2")).Append(HalconCpp::HTuple("column2"));
        } else if (m_strRoiShape == QStringLiteral("rect2")) {  // 20261031 ZJH 旋转矩形：中心、角度、两个半长
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("phi"))  // 20261031 ZJH 参数名：中心行列、角度、两个半长
                   .Append(HalconCpp::HTuple("length1")).Append(HalconCpp::HTuple("length2"));
        } else if (m_strRoiShape == QStringLiteral("circle")) {  // 20261031 ZJH 圆：圆心与半径
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("radius"));  // 20261031 ZJH 参数名：圆心行列、半径
        } else if (m_strRoiShape == QStringLiteral("ellipse")) {  // 20261031 ZJH 椭圆：中心、角度、两个半轴
            // 20260914 ZJH M1-T6：椭圆 drawing object 的参数名 row/column/phi/radius1/radius2（get_drawing_object_params 文档）
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("phi"))
                   .Append(HalconCpp::HTuple("radius1")).Append(HalconCpp::HTuple("radius2"));
        } else if (m_strRoiShape == QStringLiteral("annulus")) {  // 20261031 ZJH 圆环：先取外圆
            // 20260914 ZJH M1-T6：先取外圆的 row/column/radius，内径在下面另取（两个对象各问各的）
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("radius"));
        }
        if (htNames.Length() <= 0) {  // 20261031 ZJH 没拼出参数名：形状不认识
            // 20260904 ZJH m_strRoiShape 不是已知形状之一（polygon 已在上面的分支拦截，走不到这里）：理论上不会——
            // beginRoiEdit 只在已知形状成功建出 drawing object 时才会置位 m_strRoiShape；防御式当读不出处理
            if (bLog) QZ_LOGW("HalconView", QStringLiteral("endRoiEdit 取消：未知形状 %1").arg(m_strRoiShape));
            return false;  // 20261031 ZJH 读不出
        }
        const HalconCpp::HTuple htVals = m_pDrawing->GetDrawingObjectParams(htNames);  // 20261031 ZJH 一次取回全部参数
        QVector<double> vecParams;  // 20261031 ZJH 取回的数，顺序与参数名一致
        // 20260904 ZJH 按位置取回：GetDrawingObjectParams 承诺返回顺序与传入的 GenParamName 顺序一致
        for (Hlong i = 0; i < htVals.Length(); ++i) vecParams.push_back(htVals[i].D());
        if (m_strRoiShape == QStringLiteral("annulus") && m_pDrawing2 && vecParams.size() == 3) {  // 20261031 ZJH 圆环：再取内圆半径，拼成行、列、内径、外径
            // 20260914 ZJH M1-T6：环 → row, col, rIn, rOut（ViewGeometry 表的键序）。圆心以外圆为准——
            // 两圆各自可拖，用户把内圆拖偏了也只取它的半径，环仍是同心的；内径 ≥ 外径由
            // drawingParamsToRoi 返回空表 → 下面按读不出处理
            const double dOuter = vecParams[2];
            const double dInner = m_pDrawing2->GetDrawingObjectParams(HalconCpp::HTuple("radius"))[0].D();  // 20261031 ZJH 内圆半径
            vecParams[2] = dInner;  // 20261031 ZJH 第三个换成内径
            vecParams.push_back(dOuter);  // 20261031 ZJH 第四个补上外径
        }
        // 20260904 ZJH 终审 I4：drawingParamsToRoi 在形状不认识或元素个数不足时返回**空表**
        // （ViewGeometry.cpp 注释写的是"调用方保留原值"，而这里是它唯一的调用方）。空表一路提交下去
        // 就是把这个 Roi 参数清空——abi::ParamSet::validate 的 Roi 分支是空 break（Ruling 8 记录的
        // 缺口，本切片不动 abi），一个字都不校验，`{}` 原样落进方案、置脏、关窗写盘，且原值已被覆盖
        // 不可恢复。概率低（要求 GetDrawingObjectParams 返回的元素数少于请求数）× 不可逆 = 现在就堵：
        // 换算失败当读不出处理，绝不把空表当成一次有效编辑发出去
        const QVariantMap mapRoi = drawingParamsToRoi(m_strRoiShape, vecParams);
        if (mapRoi.isEmpty()) {  // 20261031 ZJH 换算得空表
            if (bLog) QZ_LOGW("HalconView", QStringLiteral("endRoiEdit 取消：drawing object 参数换算得到空 ROI（形状 %1，取回 %2 个）")  // 20261031 ZJH 要记日志时才记
                                                .arg(m_strRoiShape).arg(vecParams.size()));
            return false;        // 20261031 ZJH 读不出
        }
        *pOut = mapRoi;          // 20261031 ZJH 交出读到的框
        return true;             // 20261031 ZJH 读成了
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 取参数失败
        if (bLog) QZ_LOGW("HalconView", QStringLiteral("endRoiEdit 取参数失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 要记日志时才记
        return false;            // 20261031 ZJH 读不出
    }
}

// 20261031 ZJH 结束 ROI 编辑：确定时读框发 roiEdited，否则发取消，摘掉绘制对象并重画
void HalconView::endRoiEdit(bool bAccept) {
    m_bEditPan = false;   // 20261111 ZJH 评审 S4：手柄收掉时编辑态左键平移一并结束（按着左键平移的当口被外部收手柄：之后的移动 / 松手不再续平移）
    // 20260922 ZJH **画笔态要单独收尾**（用户 09-22：「节点界面长按鼠标左键无法拖动」）。
    // 画笔不建 drawing object（一笔笔迹没有可拖的手柄），于是下面那句 `if (!m_pDrawing) return;`
    // 会把整个收尾跳过 —— m_bRoiEditing 与 m_bFreehand 永远清不掉。两个后果都很难查：
    //   · **从此再也拖不动画面**：mousePressEvent 里开始平移的判据正是 `!m_bRoiEditing`；
    //   · 每一次左键按下都被画笔分支吞掉，用户以为界面死了。
    // 只要进过一次「自由路径」又没画完就退出（点了别的形状、关了区域条、切了节点…），就会踩到。
    if (m_bFreehand) {
        m_bFreehand = false;  // 20261031 ZJH 画笔态收掉
        m_vecFreehand.clear();  // 20261031 ZJH 清掉没画完的轨迹
        m_bBrushCurValid = false;  // 20261031 ZJH 笔尖圆不再画
        m_bRoiEditing = false;     // 20261031 ZJH 退出编辑态
        unsetCursor();             // 20261031 ZJH 光标复原
        // 与下面非画笔那条路同款：没被接受就是取消，宿主据此收回提示行/按钮态
        if (!bAccept) emit roiEditCancelled();
        redraw();   // 把没画完的那半条笔迹与笔尖圆擦掉，不留残影
        return;     // 20261031 ZJH 画笔没有绘制对象要摘
    }
    if (!m_pDrawing) return;   // 20260904 ZJH 没有正在编辑的 ROI（重复调用，或 beginRoiEdit 本身没成功过）：无事可做
    if (bAccept) {             // 20261031 ZJH 确定：读出当前框
        // 20260930 ZJH 方案 G：读框的那一大段抽成 readDrawingRoi（实时回报要每 150 ms 读一次，同一套换算不能写两遍）。
        // 读不出（取参数抛异常 / 换算得空表 / 多边形不足 3 点）一律当取消——绝不把空表当成一次有效编辑发出去（终审 I4）
        QVariantMap mapRoi;
        if (readDrawingRoi(&mapRoi, true)) emit roiEdited(mapRoi); else emit roiEditCancelled();  // 20261031 ZJH 读得出就发编辑结果，读不出当取消
    } else {  // 20261031 ZJH 取消
        emit roiEditCancelled();  // 20261031 ZJH 告诉宿主取消了
    }
    try {  // 20261031 ZJH 摘对象失败只记日志
        if (m_pWindow) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing);                   // 20261031 ZJH 从窗口摘下绘制对象
        if (m_pWindow && m_pDrawing2) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing2);   // 20260914 ZJH M1-T6：环的内圆
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 摘不下
        QZ_LOGW("HalconView", QStringLiteral("endRoiEdit detach 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
    }
    m_pDrawing.reset();  // 20261031 ZJH 释放绘制对象
    m_pDrawing2.reset();  // 20261031 ZJH 释放环的内圆
    m_bRoiEditing = false;  // 20261031 ZJH 退出编辑态
    // 20260930 ZJH 方案 G：实时回报的记忆随这次编辑一起清掉——下一次编辑的起点不能拿这次的框当「上一拍」比
    m_roiLastSeen.clear();
    m_bRoiUnsettled = false;  // 20261031 ZJH 没有待报的变化
    m_nRoiStableTicks = 0;    // 20261031 ZJH 停住计拍清零
    redraw();   // 20260904 ZJH ROI 手柄本身也是窗口上的图形，撤下后要重画一次，不然残影会留在屏幕上
}

// ============================================================================
// 20260930 ZJH 方案 G（用户 09-30：像猫头鹰那样框选）——拖拽画框 / 松手就生效 / 数值写回 / 缩放按钮
// ============================================================================

void HalconView::beginRoiDraw(const QString& strShape) {
    endTouch();   // 20261012 ZJH Q5：与取样互斥（宿主也会先收，这里兜底）
    if (m_bRoiEditing) endRoiEdit(false);   // 手柄还挂着：先按取消收掉，同一时刻只有一种图上交互
    cancelPolygonDraw();                    // 20261104 ZJH P5-6 逐点画多边形中：退出
    cancelStamp();                          // 20261104 ZJH P5-6 等粘贴落点：退出
    // ROI 一律画在底图上（训练、算子读的都是它）：画面此刻若是「输入 / 输出」替身，先撤回底图（理由同 beginRoiEdit）
    if (hasDisplayOverride() && !m_bRoiKeepsOverride) {   // 20261111 ZJH 宿主说画在这张替身上的（第 2 路起的图）不撤
        clearDisplayOverride();             // 20261031 ZJH 撤掉替身
        emit displayOverrideCleared();      // 20261031 ZJH 告诉宿主切换器回到「底图」
    }
    m_bRoiDrawing = true;                   // 20261031 ZJH 进画框态
    m_bDrawDragging = false;                // 20261031 ZJH 还没按下
    m_strDrawShape = strShape;    // 20261031 ZJH 记下要拖出的形状
    setCursor(Qt::CrossCursor);   // 十字光标：告诉用户「现在按住拖就是画框」
}

// 20261031 ZJH 退出拖拽画框
void HalconView::cancelRoiDraw() {
    if (!m_bRoiDrawing) return;   // 本来就没在画：什么都不做（宿主收尾时可以放心多调）
    m_bRoiDrawing = false;        // 20261031 ZJH 退出画框态
    m_bDrawDragging = false;      // 20261031 ZJH 不在拖
    unsetCursor();                // 20261031 ZJH 光标复原
    redraw();   // 拖到一半取消：把预览框擦掉
}

// 20261031 ZJH 开关松手就生效：开着时每 150 ms 读一次手柄
void HalconView::setRoiLiveReport(bool bOn) {
    m_bRoiLive = bOn;  // 20261031 ZJH 记下开关
    if (bOn && !m_pRoiPoll) {  // 20261031 ZJH 第一次打开：建定时器
        // 150 ms 一读：拖手柄时数值框跟得上手，又不至于每帧都去问 HALCON（问一次是微秒级，这个频率毫无负担）
        m_pRoiPoll = new QTimer(this);
        m_pRoiPoll->setInterval(150);  // 20261031 ZJH 150 ms 一拍
        connect(m_pRoiPoll, &QTimer::timeout, this, [this] { pollRoiLive(false); });  // 20261031 ZJH 每拍读一次手柄
    }
    if (m_pRoiPoll) {        // 20261031 ZJH 有定时器才启停
        if (bOn) m_pRoiPoll->start(); else m_pRoiPoll->stop();                        // 20261031 ZJH 开着就启动，关了就停
    }
    m_roiLastSeen.clear();   // 开关一次都从头记
    m_bRoiUnsettled = false;  // 20261031 ZJH 没有待报的变化
    m_nRoiStableTicks = 0;    // 20261031 ZJH 停住计拍清零
}

// 20261031 ZJH 读一次手柄：变了报「在动」，停住两拍或强制时报「停住」
void HalconView::pollRoiLive(bool bForceSettle) {
    if (!m_bRoiLive) return;  // 20261031 ZJH 没开实时回报：不读
    // 不在编辑态（或画笔态，它没有 drawing object）：把记忆清掉，等下一次编辑
    if (!m_bRoiEditing || !m_pDrawing || m_bFreehand) {
        m_roiLastSeen.clear();  // 20261031 ZJH 清掉上一拍
        m_bRoiUnsettled = false;  // 20261031 ZJH 没有待报的变化
        m_nRoiStableTicks = 0;    // 20261031 ZJH 停住计拍清零
        return;                   // 20261031 ZJH 不读
    }
    QVariantMap roi;              // 20261031 ZJH 这一拍读到的框
    if (!readDrawingRoi(&roi, false)) return;   // 这一拍读不出（比如圆环内圆被拖得比外圆大）：不报，等用户拖回来
    if (m_roiLastSeen.isEmpty()) {              // 20261031 ZJH 还没有上一拍
        m_roiLastSeen = roi;   // 编辑刚开始的第一拍：记下起点，不算变化
        return;                // 20261031 ZJH 第一拍不报
    }
    if (roi != m_roiLastSeen) {  // 20261031 ZJH 与上一拍不同：手柄动了
        // 手柄动了：记下、数值框跟着刷（还没停住，先不写参数）
        m_roiLastSeen = roi;
        m_bRoiUnsettled = true;  // 20261031 ZJH 有待报的停住
        m_nRoiStableTicks = 0;   // 20261031 ZJH 重新数停住的拍数
        emit roiLiveChanged(roi, false);  // 20261031 ZJH 报「在动」，宿主只刷数值框
        if (!bForceSettle) return;        // 20261031 ZJH 不强制就等后面几拍
    }
    if (!m_bRoiUnsettled) return;   // 没有待报的变化
    // 连续两拍没再动（约 300 ms），或刚松开鼠标：报「停住」，宿主写进参数
    if (bForceSettle || ++m_nRoiStableTicks >= 2) {
        m_bRoiUnsettled = false;    // 20261031 ZJH 已报停住
        m_nRoiStableTicks = 0;      // 20261031 ZJH 停住计拍清零
        emit roiLiveChanged(roi, true);  // 20261031 ZJH 报「停住」，宿主写进参数
    }
}

// 20261031 ZJH 把数值框里的框写回正在编辑的手柄，成功返回真
bool HalconView::setCurrentRoi(const QVariantMap& roi) {
    // 只改正在编辑的那个框；画笔 / 多边形 / 全图填充没有「几个数」可写（数值框也不给它们出）
    if (!m_bRoiEditing || !m_pDrawing || m_bFreehand) return false;
    if (m_strRoiShape == QStringLiteral("polygon") || m_strRoiShape == QStringLiteral("freehand")) return false;  // 20261031 ZJH 多边形与画笔没有几个数可写
    QVector<double> vecParams;  // 20261031 ZJH 按形状换成的参数
    QString strErr;             // 20261031 ZJH 换算失败的原因
    if (!roiToDrawingParams(m_strRoiShape, roi, &vecParams, &strErr)) return false;   // 缺键：不动手柄
    try {                       // 20261031 ZJH 写参数失败返回假
        HalconCpp::HTuple htNames, htVals;   // HALCON 自己的参数名（与 readDrawingRoi 同一张表）与对应的值
        if (m_strRoiShape == QStringLiteral("rect1") && vecParams.size() == 4) {      // 20261031 ZJH 轴对齐矩形
            htNames.Append(HalconCpp::HTuple("row1")).Append(HalconCpp::HTuple("column1"))  // 20261031 ZJH 参数名：左上行列、右下行列
                   .Append(HalconCpp::HTuple("row2")).Append(HalconCpp::HTuple("column2"));
        } else if (m_strRoiShape == QStringLiteral("rect2") && vecParams.size() == 5) {     // 20261031 ZJH 旋转矩形
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("phi"))  // 20261031 ZJH 参数名：中心行列、角度、两个半长
                   .Append(HalconCpp::HTuple("length1")).Append(HalconCpp::HTuple("length2"));
        } else if (m_strRoiShape == QStringLiteral("circle") && vecParams.size() == 3) {  // 20261031 ZJH 圆
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("radius"));  // 20261031 ZJH 参数名：圆心行列、半径
        } else if (m_strRoiShape == QStringLiteral("ellipse") && vecParams.size() == 5) {  // 20261031 ZJH 椭圆
            htNames.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("phi"))      // 20261031 ZJH 参数名：中心行列、角度、两个半轴
                   .Append(HalconCpp::HTuple("radius1")).Append(HalconCpp::HTuple("radius2"));
        } else if (m_strRoiShape == QStringLiteral("annulus") && vecParams.size() == 4 && m_pDrawing2) {                       // 20261031 ZJH 圆环：内外两个圆分别写
            // 环是两个同心圆对象：外圆 row/column/radius = rOut，内圆同心、radius = rIn
            HalconCpp::HTuple htOuter, htInner, htNamesCircle;
            htNamesCircle.Append(HalconCpp::HTuple("row")).Append(HalconCpp::HTuple("column")).Append(HalconCpp::HTuple("radius"));  // 20261031 ZJH 圆的参数名：圆心行列、半径
            htOuter.Append(HalconCpp::HTuple(vecParams[0])).Append(HalconCpp::HTuple(vecParams[1])).Append(HalconCpp::HTuple(vecParams[3]));  // 20261031 ZJH 外圆：圆心与外径
            htInner.Append(HalconCpp::HTuple(vecParams[0])).Append(HalconCpp::HTuple(vecParams[1])).Append(HalconCpp::HTuple(vecParams[2]));  // 20261031 ZJH 内圆：同一圆心与内径
            m_pDrawing->SetDrawingObjectParams(htNamesCircle, htOuter);  // 20261031 ZJH 写外圆
            m_pDrawing2->SetDrawingObjectParams(htNamesCircle, htInner);  // 20261031 ZJH 写内圆
        } else {            // 20261031 ZJH 形状与个数对不上
            return false;   // 形状与参数个数对不上：不动
        }
        if (htNames.Length() > 0) {  // 20261031 ZJH 环以外的形状：一次写全部参数
            for (const double dVal : vecParams) htVals.Append(HalconCpp::HTuple(dVal));  // 20261031 ZJH 值按参数名的顺序排
            m_pDrawing->SetDrawingObjectParams(htNames, htVals);   // HALCON 自己会重画手柄
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 写参数失败
        QZ_LOGW("HalconView", QStringLiteral("setCurrentRoi 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
        return false;  // 20261031 ZJH 没写成
    }
    // 这是宿主（数值框）改的，不是用户拖的：把「上一拍」对齐到新框，下一拍读到它不算一次变化、不再回报一遍
    QVariantMap roiNow;
    if (readDrawingRoi(&roiNow, false)) m_roiLastSeen = roiNow;  // 20261031 ZJH 读得出就把上一拍对齐到新框
    m_bRoiUnsettled = false;  // 20261031 ZJH 没有待报的变化
    m_nRoiStableTicks = 0;    // 20261031 ZJH 停住计拍清零
    return true;              // 20261031 ZJH 写成了
}

// 20261031 ZJH 缩放按钮：以视野中心为锚走一档
void HalconView::zoomStep(bool bIn) {
    // 与滚轮同一套档位，只是锚点换成视野中心（按钮没有「光标指着哪」可言）
    if (!m_pWindow || !(m_pFrame || m_bStatic)) return;   // 没东西可看：没有缩放的基准
    const QSize szDev = deviceExtent();                   // 20261031 ZJH 物理像素尺寸
    if (szDev.width() <= 0 || szDev.height() <= 0) return;           // 20261031 ZJH 控件还没铺开：不缩
    const double dNewZoom = stepZoom(zoomOf(m_part, szDev.width()), bIn);  // 20261031 ZJH 按当前倍率往上或往下走一档
    const double dCenterRow = (m_part.dRow1 + m_part.dRow2) / 2.0;   // 视野中心不动
    const double dCenterCol = (m_part.dCol1 + m_part.dCol2) / 2.0;   // 20261031 ZJH 视野中心列
    m_part = rectAtZoom(dNewZoom, dCenterRow, dCenterCol, szDev.width(), szDev.height());  // 20261031 ZJH 按新倍率与原中心重建视野
    m_part = panRect(m_part, 0.0, 0.0, m_nImgW, m_nImgH);   // 同滚轮：借「图像至少一半还在视野里」的夹持
    m_bPartValid = true;  // 20261031 ZJH 视野有效
    m_bFitted = false;    // 20261104 ZJH P5-5 用户缩放过：改尺寸保住倍率
    redraw();             // 20261031 ZJH 按新视野重画
}

// 20261031 ZJH 当前倍率：屏幕物理像素对图像像素
double HalconView::currentZoom() const {
    const QSize szDev = deviceExtent();     // 20261031 ZJH 物理像素尺寸
    return zoomOf(m_part, szDev.width());   // 屏幕像素 / 图像像素（按物理像素算，与档位同一口径）
}

// 20261031 ZJH 倍率变了才发 zoomChanged
void HalconView::reportZoomIfChanged() {
    if (m_nImgW <= 0 || m_nImgH <= 0) return;   // 还没图：倍率没有意义
    const double dZoom = currentZoom();                 // 20261031 ZJH 此刻的倍率
    if (std::abs(dZoom - m_dLastZoom) < 1e-9) return;   // 没变不报（redraw 每帧都来，不能每帧都发）
    m_dLastZoom = dZoom;                        // 20261031 ZJH 记下报出去的倍率
    emit zoomChanged(dZoom);                    // 20261031 ZJH 报倍率
}

// 20261031 ZJH 系统要求重绘：窗口置脏或没开就先重建，再整帧重画
void HalconView::paintEvent(QPaintEvent* pEvent) {
    // 20260904 ZJH 缺陷 1 修复（残影：窗口「刷不过来」）：WA_PaintOnScreen 把绘制责任交给了本类，Qt 不会替它画——
    // 系统（被遮挡后重新露出、最小化还原、DPI/主题变化、窗口移动出屏幕再回来）要求重绘时，必须由我们把 HALCON 的
    // 内容重新画上去，否则屏幕上留的是上一次 redraw() 留下的旧像素。原实现只在「新记录到达」和「resize」两处调
    // redraw()，工位一停就再也没有下一条记录，画面从此定格在被遮挡时的残缺状态。
    // 不调 QWidget::paintEvent(pEvent)：基类实现对 WA_PaintOnScreen 的部件什么都不做，且这里绝不能让 Qt 的绘制栈
    // 插手这块原生 HWND。redraw() 内部自带 try/catch，异常不会从事件处理函数里漏出去把事件循环带崩
    Q_UNUSED(pEvent)
    // 20260918 ZJH 懒重建的落点：paint 只在控件真正映射、原生句柄有效时到来，此时开窗才开得成（详见 releaseWindow 的注释）
    if (!m_pWindow || m_bWindowDirty) {
        if (m_pWindow) releaseWindow("paint 时发现窗口已置脏");   // i18n: skip（只进日志的原因）
        ensureWindow();  // 20261031 ZJH 按当时的句柄开窗
        if (m_pWindow) { m_bWindowDirty = false; attachDrawingObjects(); }  // 20261031 ZJH 开成了：清脏标记并挂回正在编辑的 ROI
    }
    redraw();            // 20261031 ZJH 整帧重画
}

// 20261031 ZJH 第一次显示时开 HALCON 窗口
void HalconView::showEvent(QShowEvent* pEvent) {
    // 20260904 ZJH HWindow 要一个真 HWND 当父窗口；WA_NativeWindow 保证 winId() 到第一次 show 时已经是真句柄，
    // 构造函数刚跑完那一刻 winId() 可能还没分配，所以开窗放在这里而不是构造函数里
    ensureWindow();
    QWidget::showEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20261031 ZJH 尺寸变了：同步 HALCON 窗口尺寸，保住倍率与中心重画，或重新适配
void HalconView::resizeEvent(QResizeEvent* pEvent) {
    // 20261104 ZJH P5-5（用户 11-04「图像被压缩了」）：视野先按新尺寸重算——纯几何、不碰 HALCON，窗口被放掉 / 置脏（等下一次 paint 重建）时也算。
    // 原来这一步整段包在下面「窗口开着且没置脏」里：重建之前改的尺寸被跳过，paint 按新尺寸开窗却沿用旧尺寸的视野，set_part 不保宽高比，
    // 图被拉扁（对位就地模板摆到六步页下面变成扁长条时正好撞上：640×512 的刹车盘成了扁椭圆）
    resizePart(pEvent->oldSize());
    if (m_pWindow && !m_bWindowDirty) {  // 20261031 ZJH 窗口开着且没置脏才同步
        // 20260904 ZJH SetWindowExtents 作用在一个存活的原生句柄上，控件在 resize/reparent/销毁前后都可能触发
        // 这个事件，恰恰是句柄最容易失效的几个时机；Qt 的事件处理函数绝不能让 HException 穿过事件循环（会直接
        // 崩进程），全文件其余每处 HALCON 调用都包了 try/catch，这里连同它喂给的 SetPart/redraw 分支一起补上：
        // 只记一条 Warn，不重新抛出，函数照常往下走到 QWidget::resizeEvent(pEvent)
        try {
            // 20260904 ZJH 控件本身的像素尺寸变了，先同步给 HALCON 窗口，不然它还按旧尺寸画，新露出来的边角是空的
            // 20260907 ZJH 评审修复轮 1 I1：改用 deviceExtent()（物理像素），理由同 ensureWindow 里 HWindow 构造
            // 那处——SetWindowExtents 最终也是设 HWND 客户区大小，同一套单位要求
            // 20260907 ZJH T5 终审 m9（D11）：提取成局部变量只调一次，与 :event() 里 DevicePixelRatioChange 分支
            // 的写法统一——原写法两次调用 deviceExtent()，各自重算一遍 devicePixelRatioF() 乘法，结果不会不一致
            // （同一帧内 DPI 不会变），纯粹是没必要的重复计算，不是正确性问题
            const QSize szDev = deviceExtent();
            // 20260908 ZJH 用户实测拖分割条时 SetWindowExtents 抛过 #5154（Wrong values for image area）：HALCON 不接受 0 宽/高
            // （-1 才是"不变"），而 0 尺寸的窗口也没有任何东西可画——直接跳过，等下一次有效尺寸再同步，不让一条异常把
            // 整段（含后面的清屏/重画）都掐掉
            if (szDev.width() <= 0 || szDev.height() <= 0) { QWidget::resizeEvent(pEvent); return; }
            m_pWindow->SetWindowExtents(0, 0, szDev.width(), szDev.height());  // 20261031 ZJH 窗口按新物理尺寸
            // 20261104 ZJH P5-5 视野上面已按新尺寸算好（resizePart），这里只按它重画。
            // 20260904 ZJH 缺陷 1 修复配套：一帧都还没来过（m_nImgW/H 仍是 0）时视野算不出来，而 SetWindowExtents 刚把窗口改成新尺寸——
            // 新露出来的那块是没人画过的区域。redraw() 走「没有帧」分支把整窗涂黑，保证任何时刻 resize 之后窗口内容都是确定的
            redraw();
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 同步失败
            // 20260908 ZJH 用户实测拖分割条时这里抛过 #5154（Wrong values for image area），只有一句原因查不出是哪组
            // 尺寸触发的——把当时的逻辑尺寸与物理尺寸一并记下，日志本身就是复现证据
            QZ_LOGW("HalconView", QStringLiteral("resizeEvent 失败：%1（逻辑 %2x%3，物理 %4x%5）")
                                      .arg(QString::fromUtf8(e.ErrorMessage().Text()))
                                      .arg(width()).arg(height()).arg(deviceExtent().width()).arg(deviceExtent().height()));
            // 20260917 ZJH #5154 = HWindow 的父句柄已销毁（探针 setpart/main.cpp 逐一排过：巨大/越界的 part、超出父窗口的
            // extents 都不报这个码，只有父 HWND 被 DestroyWindow 之后才报）——当场按新句柄重建，不让白屏留到下一次
            if (e.ErrorCode() == kErrWindowAreaInvalid) { releaseWindow("resize 撞 #5154：父句柄已死"); update(); }   // i18n: skip（只进日志的原因）
        }
    }
    QWidget::resizeEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20261104 ZJH P5-5 改尺寸时的视野（见头文件）
void HalconView::resizePart(const QSize& szOld) {
    if (m_bPartValid && !m_bFitted) {  // 20261031 ZJH 缩放 / 平移过：保住倍率与中心
        // 20260904 ZJH 已经有一个用户在意的可视矩形（缩放/平移过）：控件变大变小时要
        // 保持这个矩形代表的"图像范围"不变，只是显示尺寸变了——不能借机偷偷跳回 fit，否则用户刚放大看
        // 完细节，一拖窗口边框就前功尽弃。redraw() 内部第一步就是 applyPart()，m_bPartValid 已真，
        // 它会走 SetPart 分支，不会重新触发 fitToWindow()
        // 20260908 ZJH 用户实测：拖预览分割条后图像被拉伸成椭圆。set_part 不保宽高比，旧矩形原样喂给新尺寸的窗口就会变形；
        // 用 resizeRect 保住缩放级别与中心、按新控件宽高比重算（旧尺寸取事件里的 oldSize，逻辑像素与新尺寸同基准）
        // 20260921 ZJH resizeRect 保住倍率、只换视野范围，所以这里**不重新吸附倍率**，
        // 只把范围起点重新贴回 1/倍率 的格子——否则窗口每动一下，像素块边界就偏离整数屏幕像素一点点
        // 20260930 ZJH 订正上一句：原写法 resizeRect(逻辑像素) → snapRect(物理像素) 其实**会**重新定档，而且两边口径差一点点，
        // 宽度一变窄就掉一档、变宽回不去——用户 09-30 实测「一直运行图像会变小」（1/9 → 1/18）。
        // 改走 resizeSnapped：倍率按旧物理宽读回、同档位同中心按新物理尺寸重建（推导与用例见 ViewGeometry.cpp / TestViewGeometry.cpp）
        m_part = resizeSnapped(m_part, szOld.width(), szOld.height(), width(), height(), devicePixelRatioF());
        return;   // 20261104 ZJH 算好了
    }
    // 20261104 ZJH 整图适配来的（没人缩放过），或还没有视野但已经知道图幅：按新尺寸整图重新适配——整图照旧放得下，控件变大图跟着变大。
    // 原来适配过之后也走上面那一支保住倍率：控件从扁条变回高的，图还停在扁条那一档的小图。重新适配每次只由图幅与控件尺寸算出，
    // 不在上一次的矩形上累积（09-30 一档一档往下缩的病根是在旧矩形上反复重新定档，这里没有）
    // 图幅或控件尺寸还没有时（一帧都还没来过）什么都不动
    fitPartGeometry();
}

// 20261031 ZJH 滚轮：以光标指着的像素为锚走一档缩放
void HalconView::wheelEvent(QWheelEvent* pEvent) {
    // 20260904 ZJH 没窗口（开窗失败/还没显示过）或没帧（还没画出任何东西）时，缩放没有基准可言，忽略；
    // 仍然 accept()，免得事件继续冒泡给父级（比如被外层容器当成普通滚动处理）
    // 20260922 ZJH **不能只认实况帧**（用户 09-22：「这个界面滚轮无法缩放」）。
    // m_pFrame 是工位推来的实况帧；而静态图模式（原节点设置窗口走 setWorkingImage → beginStaticImage，S5 窗口已撤；现在是调机图 / 掩模编辑 / 模板页走 beginStaticImage），
    // 那里工位根本没在跑，m_pFrame 恒为空 —— 于是滚轮缩放在那个窗口里**从来就没能用过**。
    // redraw() 早在 09-07 就把这件事想明白了（`if (!m_bStatic && !m_pFrame)`，注释原文
    // 「静态图会话时即使 m_pFrame 为空也有图可画」），但滚轮与平移这两处交互没跟着改，漏到今天。
    // 判据统一成「**有东西可看**」：实况帧或静态底图，二者有其一即可
    if (m_pWindow && (m_pFrame || m_bStatic)) {
        double dAnchorRow = 0.0, dAnchorCol = 0.0;  // 20261031 ZJH 光标指着的图像点
        const QPointF ptPos = pEvent->position();   // 20260904 ZJH Qt6：position() 取代已弃用的 pos()，控件坐标（逻辑像素）
        // 20260907 ZJH 评审修复轮 1 I1：widgetToImage 算的是"鼠标位置 / 控件宽高"这个无量纲比例，分子分母只要
        // 同源，用逻辑像素还是物理像素结果都一样（devicePixelRatioF() 会自行消掉）——这里仍然显式换算成与
        // SetWindowExtents 一致的物理像素基准（事件坐标乘 devicePixelRatioF()，宽高用 deviceExtent()），不是因为
        // 当前写法算出来的锚点是错的，而是不让这道比例式的分子分母以后被人拆开成两套不同单位（真出现那种半改
        // 状态才会是评审报告里说的"锚点错位"），把"分子分母同源"这件事从注释里的口头约定变成代码本身能看出来的事实
        const qreal dDpr = devicePixelRatioF();
        const QSize szDev = deviceExtent();  // 20261031 ZJH 物理像素尺寸
        // 20261031 ZJH 把光标位置换成图像坐标（物理像素基准）
        widgetToImage(m_part, szDev.width(), szDev.height(),
                      static_cast<int>(ptPos.x() * dDpr), static_cast<int>(ptPos.y() * dDpr), &dAnchorRow, &dAnchorCol);
        // 20260921 ZJH 滚轮改成**走一档**（整数倍缩放吸附），不再乘 0.8 / 1.25 那种连续倍率。
        // 连续倍率滚三下就落到 2.048 这种数上，像素块又变得宽窄不匀；走档则永远停在 …1/2, 1, 2, 3… 上。
        // 锚点语义不变：光标指着的那个图像像素，缩放前后仍在光标底下。
        // 推导：设新倍率 z、光标在屏幕 (x, y)、它指的图像点是 (aRow, aCol)，
        // 要让该点缩放后仍落在 (x, y)，视野中心就应当是 a + (视图中心 − 光标) / z
        const bool bIn = pEvent->angleDelta().y() > 0;   // 向前（远离用户）= 放大
        const double dOldZoom = zoomOf(m_part, szDev.width());   // 20261104 ZJH P5-5 滚之前的倍率（到顶 / 到底时走不动）
        const double dNewZoom = stepZoom(dOldZoom, bIn);  // 20261031 ZJH 按当前倍率往上或往下走一档
        const double dCenterRow = dAnchorRow + (szDev.height() / 2.0 - ptPos.y() * dDpr) / dNewZoom;  // 20261031 ZJH 新视野中心行：让锚点仍落在光标底下
        const double dCenterCol = dAnchorCol + (szDev.width()  / 2.0 - ptPos.x() * dDpr) / dNewZoom;  // 20261031 ZJH 新视野中心列
        m_part = rectAtZoom(dNewZoom, dCenterRow, dCenterCol, szDev.width(), szDev.height());         // 20261031 ZJH 按新倍率与新中心重建视野
        // 借 panRect(0,0) 那道"图像至少一半还在视野里"的夹持，不另写一套边界规则
        m_part = panRect(m_part, 0.0, 0.0, m_nImgW, m_nImgH);
        if (dNewZoom != dOldZoom) m_bFitted = false;   // 20261104 ZJH P5-5 用户滚轮缩放过：改尺寸保住倍率（评审 L4：到顶 / 到底没变的不算）
        redraw();  // 20261031 ZJH 按新视野重画
    }
    pEvent->accept();  // 20261031 ZJH 吞掉事件，不让外层滚动
}

// 20260921 ZJH 控件坐标 → 图像坐标（行、列）。自由路径采点与既有的 viewClickedAt 用的是同一套换算，
// 抽成一个小函数免得两处各写一遍、哪天 m_part 的语义变了只改一半
bool HalconView::freehandPointAt(const QPoint& ptWidget, QPointF* pOut) const {
    if (!pOut || m_nImgW <= 0 || m_nImgH <= 0) return false;  // 20261031 ZJH 没出参或还没有图幅：换算不了
    const QSize szDev = size();  // 20261031 ZJH 控件尺寸（逻辑像素）
    if (szDev.width() <= 0 || szDev.height() <= 0) return false;  // 20261031 ZJH 控件还没铺开：换算不了
    double dRow = 0, dCol = 0;   // 20261031 ZJH 换算出的行、列
    widgetToImage(m_part, szDev.width(), szDev.height(), ptWidget.x(), ptWidget.y(), &dRow, &dCol);  // 20261031 ZJH 按当前视野把控件坐标换成图像坐标
    // 20260921 ZJH 钳到图内：拖出画面外时 HALCON 的 GenRegionPolygonFilled 对越界顶点的行为不是我们想赌的，
    // 而用户的意图一定是"贴着边"。钳位比丢点好——丢点会让轨迹在边缘处突然抄近路
    *pOut = QPointF(qBound(0.0, dRow, static_cast<double>(m_nImgH - 1)),
                    qBound(0.0, dCol, static_cast<double>(m_nImgW - 1)));
    return true;  // 20261031 ZJH 换算成功
}

// 20261031 ZJH 按下：画笔开始收点、画框记起点，否则记下按下点准备平移或判点击
void HalconView::mousePressEvent(QMouseEvent* pEvent) {
    m_bEditPan = false;   // 20261111 ZJH 评审 S4：任何键按下都重新判定编辑态平移（上一次的标记不残留：松手 / 收手柄事件丢了、两个键先后按下都不会让旧平移续上）
    // 20261104 ZJH P5-6 右键 / 中键按住拖 = 平移（任何模式下都行：画笔、拖框、逐点画时左键只管画，看不到别处就用右键挪）
    if ((pEvent->button() == Qt::RightButton || pEvent->button() == Qt::MiddleButton) && m_pWindow && (m_pFrame || m_bStatic)) {
        m_bSidePan = true;                            // 20261104 ZJH 右键平移开始
        m_ptDragFrom = pEvent->position().toPoint();  // 20261104 ZJH 从按下点算增量
        pEvent->accept();
        return;
    }
    if (m_bStamp && pEvent->button() == Qt::LeftButton) {   // 20261104 ZJH P5-6 粘贴落点：单击放下
        QPointF pt;                                         // 20261104 ZJH 单击处的图像坐标（x = 行、y = 列）
        if (freehandPointAt(pEvent->position().toPoint(), &pt)) {
            m_bStamp = false;                               // 20261104 ZJH 一次性
            unsetCursor();
            redraw();                                       // 20261104 ZJH 擦掉预览框
            emit stampPlaced(pt.x(), pt.y());               // 20261104 ZJH 交出落点（块左上角）
        }
        pEvent->accept();
        return;
    }
    if (m_bPolyDrawing && pEvent->button() == Qt::LeftButton) {   // 20261104 ZJH P5-6 逐点画：放一个顶点
        QPointF pt;                                               // 20261104 ZJH 单击处的图像坐标
        if (freehandPointAt(pEvent->position().toPoint(), &pt)) {
            m_vecPoly.push_back(pt);                              // 20261104 ZJH 收下
            redraw();                                             // 20261104 ZJH 橡皮线跟上
        }
        pEvent->accept();
        return;
    }
    if (pEvent->button() == Qt::LeftButton && chainDrawAt(pEvent->position().toPoint())) {   // 20261104 ZJH P5-6 手柄外按下：接着画下一个
        pEvent->accept();
        return;
    }
    // 20260921 ZJH 自由路径采点：按下开始收，此时**不能**让下面那段平移逻辑接手（否则拖的是画面不是轨迹）
    if (m_bFreehand && pEvent->button() == Qt::LeftButton) {
        m_vecFreehand.clear();  // 20261031 ZJH 新的一笔：清掉上一笔的点
        QPointF pt;             // 20261031 ZJH 按下点的图像坐标
        if (freehandPointAt(pEvent->position().toPoint(), &pt)) m_vecFreehand.push_back(pt);  // 20261031 ZJH 在图内就收第一个点
        pEvent->accept();       // 20261031 ZJH 事件到此为止
        return;                 // 20261031 ZJH 不走下面的平移
    }
    // 20260930 ZJH 方案 G 拖拽画框：按下点就是框的一角（圆是圆心）。同画笔一样**不能**让下面的平移接手
    if (m_bRoiDrawing && pEvent->button() == Qt::LeftButton) {
        QPointF pt;  // 20261031 ZJH 按下点的图像坐标
        if (freehandPointAt(pEvent->position().toPoint(), &pt)) {   // 图内（越界钳到图边）才开始
            m_ptDraw0 = pt;  // 20261031 ZJH 框的起点
            m_ptDraw1 = pt;  // 20261031 ZJH 终点先与起点重合
            m_bDrawDragging = true;  // 20261031 ZJH 开始拖框
        }
        pEvent->accept();            // 20261031 ZJH 事件到此为止
        return;                      // 20261031 ZJH 不走下面的平移
    }
    // 20261111 ZJH 用户 11-11「模板页图放大后只看得到一部分，不能拖动图像」：手柄挂着（ROI 编辑态）时，按在图形外接框外扩一圈
    // （16 逻辑像素，比接着画的 12 更宽：宁可拖不动图，也不能想抓手柄却把图拖走）之外的空白处 = 左键平移。
    // 只在判定为「外面」时接；「里面」或「说不清」照旧交给 HALCON。设了「接着画」时外面按下归接着画（上面 chainDrawAt 已接走，
    // 这里再拦一道：两边钳位口径不同，图边外的灰底也不抢），那时平移靠右键 / 中键。
    // 不置 m_bDragging：编辑态松手照旧不发 viewClicked / pixelClicked / touchClicked
    if (pEvent->button() == Qt::LeftButton && m_bRoiEditing && !m_bFreehand && m_strChainShape.isEmpty() && m_pWindow && (m_pFrame || m_bStatic)
        && roiHitAtWidget(pEvent->position().toPoint(), 16.0, false, nullptr) == RoiHit::Outside) {
        m_bEditPan = true;                            // 20261111 ZJH 编辑态左键平移开始
        m_ptDragFrom = pEvent->position().toPoint();  // 20261111 ZJH 从按下点算增量
        pEvent->accept();                             // 20261111 ZJH 事件到此为止
        return;                                       // 20261111 ZJH 不走下面的判点击
    }
    // 20260904 ZJH ROI 编辑中：交互全部交给 HALCON 的 drawing object（它自己响应鼠标改手柄），本控件不能抢
    // 事件，否则用户拖不动 ROI 手柄
    if (!m_bRoiEditing && pEvent->button() == Qt::LeftButton) {
        // 20260904 ZJH m_ptPressPos 全程钉住不动，只给 mouseReleaseEvent 判"这一下是点击还是拖拽"用；
        // m_ptDragFrom 会在 mouseMoveEvent 里逐帧更新，用来算相邻两帧之间的增量位移——两者用途不同，见头文件
        // 里 m_ptPressPos 声明处的说明
        m_ptPressPos = pEvent->position().toPoint();
        m_ptDragFrom = m_ptPressPos;  // 20261031 ZJH 拖动的增量从按下点开始算
        m_bDragging = true;           // 20261031 ZJH 左键按着：移动时平移画面
    }
    QWidget::mousePressEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20261031 ZJH 移动：先发像素读数，再按当前模式处理取样、画框、画笔或平移
void HalconView::mouseMoveEvent(QMouseEvent* pEvent) {
    // 20260925 ZJH B1：读数排在最前——下面画笔、平移两支都会提前 return，放后面就只有"什么都没在做"时才有读数
    emitCursorReadout(pEvent->position().toPoint(), true);
    if (m_bSidePan && !(pEvent->buttons() & (Qt::RightButton | Qt::MiddleButton))) m_bSidePan = false;   // 20261104 ZJH P5-6 评审 7：松手事件丢了，复位
    if (m_bSidePan) {                                     // 20261104 ZJH P5-6 右键 / 中键平移
        if (m_pWindow && (m_pFrame || m_bStatic) && height() > 0) panStep(pEvent->position().toPoint());
        pEvent->accept();
        return;
    }
    if (m_bEditPan && !(pEvent->buttons() & Qt::LeftButton)) m_bEditPan = false;   // 20261111 ZJH 编辑态左键平移：松手事件丢了，复位（同上）
    if (m_bEditPan) {                                     // 20261111 ZJH 编辑态空白处左键平移
        if (m_pWindow && (m_pFrame || m_bStatic) && height() > 0) panStep(pEvent->position().toPoint());   // 20261111 ZJH 有图可挪才挪
        pEvent->accept();                                 // 20261111 ZJH 事件到此为止
        return;                                           // 20261111 ZJH 不走下面的画框 / 画笔分支
    }
    if (m_bPolyDrawing || m_bStamp) {                     // 20261104 ZJH P5-6 逐点画的橡皮线 / 粘贴预览框跟着光标
        QPointF pt;                                       // 20261104 ZJH 光标的图像坐标
        const bool bIn = freehandPointAt(pEvent->position().toPoint(), &pt);
        if (m_bPolyDrawing) { m_bPolyCursor = bIn; m_ptPolyCursor = pt; }
        if (m_bStamp) { m_bStampCursor = bIn; m_ptStamp = pt; }
        redraw();
        pEvent->accept();
        return;
    }
    // 20261012 ZJH Q5 取样：没按着左键时记下光标的图像坐标，停手 60 ms 才发 touchHover（移动中只更新坐标）
    if (m_bTouch && !(pEvent->buttons() & Qt::LeftButton)) {
        double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 光标的图像坐标
        if (imageAt(pEvent->position().toPoint(), &dRow, &dCol)) {  // 20261031 ZJH 光标在图上才记
            m_dTouchRow = dRow;         // 20261031 ZJH 记下光标行
            m_dTouchCol = dCol;         // 20261031 ZJH 记下光标列
            m_pTouchTimer->start();     // 20261031 ZJH 重开停手计时，停够 60 ms 才发悬停
        }
    }
    // 20260930 ZJH 方案 G 拖拽画框：按住拖的时候跟着画预览框；没按住时什么都不做（也不平移——左键此刻归画框）
    if (m_bRoiDrawing) {
        if (m_bDrawDragging && (pEvent->buttons() & Qt::LeftButton)) {  // 20261031 ZJH 按住左键在拖框
            QPointF pt;     // 20261031 ZJH 当前点的图像坐标
            if (freehandPointAt(pEvent->position().toPoint(), &pt)) {   // 20261031 ZJH 换算得出才更新
                m_ptDraw1 = pt;  // 20261031 ZJH 框的终点跟着鼠标
                redraw();   // 预览框在 redraw 末尾画（见那里）
            }
        }
        pEvent->accept();   // 20261031 ZJH 事件到此为止
        return;             // 20261031 ZJH 不走下面的平移
    }
    // 20260921 ZJH 自由路径：持续收点。**按最小间距抽稀**——鼠标事件在高 DPI 上一拖就是几百个点，
    // 原样塞进 GenRegionPolygonFilled 既慢又没有额外精度（相邻两点不足 2 px 时形状上看不出差别）；
    // 这与 10斑点 里轮廓抽稀是同一条理由
    if (m_bFreehand) {
        // 20260922 ZJH 笔尖位置**不按按钮也要更新**：没按下时也得让用户看见笔有多粗
        // （控件开了 mouseTracking，见构造里那条注释）。原先这一段只在按住左键时才跑、而且
        // 收完点就 return **一次 redraw 都不调**，于是整个绘画过程什么都看不见 —— 这正是
        // 用户 09-22 报的「自由路径画笔在绘画时不显示大小」
        QPointF pt;
        const bool bInside = freehandPointAt(pEvent->position().toPoint(), &pt);  // 20261031 ZJH 能否换算成图像坐标（越界的钳到图边，只有没图或控件没铺开才失败）
        m_bBrushCurValid = bInside;  // 20261031 ZJH 换算得出位置才画笔尖圆
        if (bInside) { m_dBrushCurRow = pt.x(); m_dBrushCurCol = pt.y(); }        // 20261031 ZJH 记下笔尖位置（x 是行、y 是列）
        if (bInside && (pEvent->buttons() & Qt::LeftButton)) {                    // 20261031 ZJH 按着左键在刷：收点
            // 按最小间距抽稀——鼠标事件在高 DPI 上一拖就是几百个点，原样塞进后续的轮廓/膨胀既慢
            // 又没有额外精度（相邻两点不足 2 px 时形状上看不出差别）；与 10斑点 的轮廓抽稀同一条理由
            const bool bFar = m_vecFreehand.isEmpty() ||
                              std::hypot(pt.x() - m_vecFreehand.back().x(), pt.y() - m_vecFreehand.back().y()) >= 2.0;
            if (bFar) m_vecFreehand.push_back(pt);  // 20261031 ZJH 离上一个点够远才收
        }
        redraw();   // 20260922 ZJH 要害：不调它，笔尖圆与已刷轨迹一个都画不出来
        pEvent->accept();  // 20261031 ZJH 事件到此为止
        return;            // 20261031 ZJH 不走下面的平移
    }
    // 20260922 ZJH 同上那条：平移也不能只认实况帧，否则节点设置窗口里长按左键拖不动
    // （用户 09-22：「在空白的地方长按鼠标左键不能拖动」）。dScale 用 m_part 与视口尺寸算，
    // 与底图是实况还是静态无关，所以放开这个判据不需要改别的
    if (m_bDragging && m_pWindow && (m_pFrame || m_bStatic) && height() > 0) {
        panStep(pEvent->position().toPoint());   // 20261104 ZJH P5-6 抽成 panStep（右键平移共用），下面原样留着的注释见它
    }
    QWidget::mouseMoveEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20260925 ZJH P3 复查 R10：按光标此刻的位置重读一次（不走限速）。没人接读数信号（运行网格里的格子）就什么都不做
void HalconView::refreshCursorReadout() {
    if (!isSignalConnected(QMetaMethod::fromSignal(&HalconView::cursorReadout))) return;  // 20261031 ZJH 没人接读数信号：不读
    const QPoint pt = mapFromGlobal(QCursor::pos());  // 20261031 ZJH 光标此刻在控件里的位置
    m_nLastReadoutMs = -1000;   // 画面刚换了，这一下必须发
    emitCursorReadout(pt, underMouse() && rect().contains(pt));  // 20261031 ZJH 光标在控件里才读像素，否则只报尺寸
}

// 20261031 ZJH 画面换了：排一次延后的读数重读
void HalconView::scheduleReadoutRefresh() {
    if (m_bReadoutRefreshPending) return;   // 一次画面变化里连着几个函数都调：合并成一次
    if (!isSignalConnected(QMetaMethod::fromSignal(&HalconView::cursorReadout))) return;  // 20261031 ZJH 没人接读数信号：不排
    m_bReadoutRefreshPending = true;        // 20261031 ZJH 记下已排
    QTimer::singleShot(0, this, [this] {    // 20261031 ZJH 下一轮事件循环再读，合并同一时刻的多次调用
        m_bReadoutRefreshPending = false;   // 20261031 ZJH 清掉已排标记
        refreshCursorReadout();             // 20261031 ZJH 按光标此刻的位置重读
    });
}

// 20261031 ZJH 鼠标离开控件：作废取样悬停与尾沿补发，读数只留尺寸
void HalconView::leaveEvent(QEvent* pEvent) {
    if (m_bTouch) {   // 20261012 ZJH Q5 取样：光标离开，作废还没发的悬停，告诉宿主清预览
        m_pTouchTimer->stop();  // 20261031 ZJH 停掉停手计时
        emit touchHoverLeft();  // 20261031 ZJH 告诉宿主清掉取样预览
    }
    ++m_nTailGen;   // 20260925 ZJH P3 复查 R10：作废还没补发的尾沿，免得离开之后又补出一个像素值
    emitCursorReadout(QPoint(), false);   // 20260925 ZJH B1：鼠标走了，读数只留尺寸，不挂着最后一个像素的值
    QWidget::leaveEvent(pEvent);          // 20261031 ZJH 交给基类
}

// 20261031 ZJH 按光标位置取像素值拼读数发出，约 30 Hz 限速，被挡掉的那一下 34 ms 后补发
void HalconView::emitCursorReadout(const QPoint& ptWidget, bool bInsideWidget) {
    if (!m_readoutClock.isValid()) m_readoutClock.start();  // 20261031 ZJH 第一次用时启动计时
    const qint64 nNow = m_readoutClock.elapsed();           // 20261031 ZJH 此刻的毫秒数
    // 20260925 ZJH 限速约 30 Hz；离开控件那一次不限（否则最后一个值会挂在标签上）
    if (bInsideWidget && nNow - m_nLastReadoutMs < 33) {
        // 20260925 ZJH P3 复查 R10：被限速挡掉的这一下记下来，34 ms 后补发（尾沿）——鼠标停下时标签停在真正的位置
        m_ptReadoutPending = ptWidget;
        if (!m_bTailPending) {  // 20261031 ZJH 还没排尾沿补发：排一次
            m_bTailPending = true;  // 20261031 ZJH 记下已排
            const int nGen = m_nTailGen;  // 20261031 ZJH 记下世代号，离开控件后加一就作废
            QTimer::singleShot(34, this, [this, nGen] {            // 20261031 ZJH 34 ms 后补发
                m_bTailPending = false;   // 20261031 ZJH 清掉已排标记
                if (nGen != m_nTailGen || !underMouse()) return;   // 已经离开控件：不补
                // 20260926 ZJH P3 复查 R11：这期间已经有一下真发过、而且就是最新的位置——不补，否则把更早的点盖回去
                if (m_ptReadoutPending == m_ptReadoutEmitted) return;
                emitCursorReadout(m_ptReadoutPending, true);       // 20261031 ZJH 补发最后被挡掉的位置
            });
        }
        return;  // 20261031 ZJH 这一下被限速挡掉
    }
    m_nLastReadoutMs = nNow;  // 20261031 ZJH 记下这次发的时刻
    // 20260926 ZJH P3 复查 R11：真发的这一下就是最新位置——在途的尾沿据此判断自己已经没必要补
    m_ptReadoutPending = ptWidget;
    m_ptReadoutEmitted = ptWidget;  // 20261031 ZJH 记下真发的位置
    // 当前底图：静态会话（节点设置窗口的工作图、编辑掩模）画的是 m_hoStatic，否则是实况帧
    // 20260925 ZJH B5：有替身时读替身（画面上是它），前缀写替身的名字
    const HalconCpp::HImage hoImg = displayedImage();
    if (m_nImgW <= 0 || m_nImgH <= 0 || !hoImg.IsInitialized()) {  // 20261031 ZJH 没有图幅或底图：读数为空
        emit cursorReadout(QString());   // 没有底图
        return;  // 20261031 ZJH 不再往下取像素
    }
    bool bInside = false;                // 20261031 ZJH 光标在不在图内
    int nRow = 0, nCol = 0;              // 20261031 ZJH 光标所在像素的行、列
    QVector<double> vecVals;             // 20261031 ZJH 该像素各通道的值
    if (bInsideWidget && width() > 0 && height() > 0) {  // 20261031 ZJH 光标在控件里且控件有尺寸：换算取值
        double dRow = 0, dCol = 0;                       // 20261031 ZJH 换算出的行、列（小数）
        // 与点选、画笔同一套换算（widgetToImage 算的是无量纲比例，逻辑像素即可）
        widgetToImage(m_part, width(), height(), ptWidget.x(), ptWidget.y(), &dRow, &dCol);
        // HALCON 的像素中心在整数坐标上：(r, c) 这一格覆盖 [r-0.5, r+0.5)，所以四舍五入
        nRow = qRound(dRow);
        nCol = qRound(dCol);  // 20261031 ZJH 列按像素中心四舍五入
        bInside = nRow >= 0 && nRow < m_nImgH && nCol >= 0 && nCol < m_nImgW;  // 20261031 ZJH 落在图内才取值
        if (bInside) {        // 20261031 ZJH 图内：取像素值
            try {             // 20261031 ZJH 取值失败只报坐标
                // 多通道图一次返回每个通道一个值
                const HalconCpp::HTuple htVal = hoImg.GetGrayval(static_cast<Hlong>(nRow), static_cast<Hlong>(nCol));
                for (Hlong i = 0; i < htVal.Length(); ++i) vecVals.push_back(htVal[i].D());  // 20261031 ZJH 每个通道一个值
            } catch (HalconCpp::HException&) {  // 20261031 ZJH 取不到值
                vecVals.clear();   // 取不到值就只报坐标（极少见：图在两次事件之间被换掉了）
            }
        }
    }
    const QString strLabel = hasDisplayOverride() && !m_strOverrideLabel.isEmpty() ? m_strOverrideLabel : tr("底图");  // 20261031 ZJH 读数前缀：有替身用替身名，否则写「底图」
    emit cursorReadout(pixelReadoutText(m_nImgW, m_nImgH, bInside, nRow, nCol, vecVals, strLabel));                  // 20261031 ZJH 发出拼好的一句读数
}

// 20261031 ZJH 松开：画笔交一笔、画框交一个框，否则收尾平移，位移很小当点击
void HalconView::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (m_bSidePan && (pEvent->button() == Qt::RightButton || pEvent->button() == Qt::MiddleButton)) {   // 20261104 ZJH P5-6 右键平移收尾
        m_bSidePan = false;
        pEvent->accept();
        return;
    }
    if (m_bEditPan && pEvent->button() == Qt::LeftButton) {   // 20261111 ZJH 编辑态左键平移收尾：不判点击、不读手柄（这一下没碰手柄）
        m_bEditPan = false;                                   // 20261111 ZJH 平移结束
        pEvent->accept();                                     // 20261111 ZJH 事件到此为止
        return;                                               // 20261111 ZJH 不走下面
    }
    // 20260921 ZJH 自由路径：松手收尾，把轨迹当**多边形顶点**报出去（首尾自动相接，与多边形同构）
    if (m_bFreehand && pEvent->button() == Qt::LeftButton) {
        // 20261104 ZJH P5-6 评审 1：这一笔没按下过（按下归了别的交互——粘贴落点、撤销后刚重装）：这个松手不算，画笔照旧装着
        if (m_vecFreehand.isEmpty()) {
            pEvent->accept();
            return;
        }
        m_bFreehand = false;  // 20261031 ZJH 这一笔收尾
        unsetCursor();   // 20260921 ZJH m_bRoiEditing **不在这里清**：下面要接着建 drawing object，编辑态是连着的
        // 20260921 ZJH 画笔只要**两个点**就能刷出一段（一个点也能点一个圆，但那更可能是误触，
        // 所以下限取 2）。这与多边形"少于 3 点围不出面积"是两码事，别沿用那条判据
        // 20261104 ZJH P5-6 评审 1：开了「单击也落一笔」一个点就够
        if (m_vecFreehand.size() < (m_bBrushDot ? 1 : 2)) {
            QZ_LOGW("HalconView", QStringLiteral("画笔取消：只收到 %1 个点").arg(m_vecFreehand.size()));  // 20261031 ZJH 记一条：点太少，取消
            m_vecFreehand.clear();  // 20261031 ZJH 清掉轨迹
            // 20261104 ZJH P5-6 评审 1：编辑态一起收掉（原来只清了 m_bFreehand：没有绘制对象、endRoiEdit 清不掉 m_bRoiEditing，左键平移与单击从此全被挡）
            m_bRoiEditing = false;
            m_bBrushCurValid = false;   // 20261104 ZJH 笔尖圆收掉
            redraw();                   // 20261104 ZJH 擦掉那一点残影
            emit roiEditCancelled();  // 20261031 ZJH 告诉宿主这一笔取消了
            pEvent->accept();         // 20261031 ZJH 事件到此为止
            return;                   // 20261031 ZJH 不再往下
        }
        // 20260921 ZJH 松手 = **一笔画完，当场落下**（用户 09-21：「像画笔一样直接画」）。
        // 画笔不该走"画完再按加入/擦除"那条路：那是给矩形/圆这类**可微调图元**准备的流程
        // （画出来还能拖手柄改），而一笔笔迹没有可调的东西，刷完就该在那儿。
        // 涂哪种由宿主当前的笔模式决定（加入 / 擦除），模式在连续几笔之间**保持不变** ——
        // 这正是"先选擦除，然后一路擦"的用法，也是用户要的那个流程的另一半。
        QVariantList lstRows, lstCols;
        for (const QPointF& pt : m_vecFreehand) { lstRows << pt.x(); lstCols << pt.y(); }  // 20261031 ZJH 轨迹点拆成行、列两串
        m_vecFreehand.clear();      // 20261031 ZJH 轨迹交出去后清空
        m_bBrushCurValid = false;   // 20260922 ZJH 这一笔落下了，笔尖圆先收掉；宿主随即重进采集态会再点亮
        m_bRoiEditing = false;      // 20261031 ZJH 画笔一笔即落下，不留编辑态
        QVariantMap roi;            // 20261031 ZJH 交出去的区域
        roi.insert(QStringLiteral("rows"), lstRows);         // 20261031 ZJH 行串
        roi.insert(QStringLiteral("cols"), lstCols);         // 20261031 ZJH 列串
        roi.insert(QStringLiteral("brush"), m_dBrushSize);   // 笔宽由宿主在 beginRoiEdit 之前设进来
        m_strRoiShape = QStringLiteral("freehand");          // 20261031 ZJH 记下形状是自由路径
        emit roiEdited(roi);  // 20261031 ZJH 交出这一笔
        pEvent->accept();     // 20261031 ZJH 事件到此为止
        return;               // 20261031 ZJH 不再往下
    }
    // 20260930 ZJH 方案 G 拖拽画框：松手 = 框画成了。拖不出 2 像素（手滑点了一下）不算，留在画框态等下一次拖
    if (m_bRoiDrawing && m_bDrawDragging && pEvent->button() == Qt::LeftButton) {
        m_bDrawDragging = false;  // 20261031 ZJH 拖框结束
        const QVariantMap roi = roiFromDrag(m_strDrawShape, m_ptDraw0.x(), m_ptDraw0.y(), m_ptDraw1.x(), m_ptDraw1.y());  // 20261031 ZJH 按起止两点算出框
        if (roi.isEmpty()) {      // 20261031 ZJH 拖得太小算不出框
            redraw();   // 擦掉那一点点预览
            pEvent->accept();     // 20261031 ZJH 事件到此为止
            return;               // 20261031 ZJH 留在画框态等下一次
        }
        m_bRoiDrawing = false;   // 画成了：退出画框态（宿主接着挂手柄让用户微调）
        unsetCursor();           // 20261031 ZJH 光标复原
        redraw();                // 20261031 ZJH 重画去掉预览框
        emit roiDrawn(roi);      // 20261031 ZJH 交出画成的框
        pEvent->accept();        // 20261031 ZJH 事件到此为止
        return;                  // 20261031 ZJH 不再往下
    }
    // 20260930 ZJH 方案 G 松手就生效：编辑中松开鼠标（多半刚拖完手柄）——稍等 HALCON 把手柄的新位置落定，按「停住」读一次。
    // 收不到这条事件也没关系：定时读的那一路停住两拍同样会报，这里只是让它更快
    if (m_bRoiEditing && m_bRoiLive) QTimer::singleShot(60, this, [this] { pollRoiLive(true); });
    if (m_bDragging) {  // 20261031 ZJH 在平移或待判点击
        m_bDragging = false;  // 20261031 ZJH 左键已松开
        const QPoint ptNow = pEvent->position().toPoint();  // 20261031 ZJH 松开点
        // 20260904 ZJH 必须用按下时刻钉住的 m_ptPressPos，不能用逐帧更新的 m_ptDragFrom——鼠标是连续移动的，
        // 松手前最后一次 mouseMoveEvent 记录的位置天然紧挨着松手位置，拿它判点击会把每一次拖拽的收尾都误判
        // 成点击，松手后属性抽屉被 viewClicked() 意外收起（头文件里 m_ptPressPos 声明处有详细说明）
        if ((ptNow - m_ptPressPos).manhattanLength() < 3) {
            if (m_bTouch) {   // 20261012 ZJH Q5 取样：单击发 touchClicked（带 Ctrl），不发下面两条（取样期间它们的订阅者不该响应）
                double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 单击点的图像坐标
                if (imageAt(ptNow, &dRow, &dCol)) {  // 20261031 ZJH 点在图上才发
                    m_pTouchTimer->stop();           // 20261031 ZJH 已单击，作废还没发的悬停
                    emit touchClicked(dRow, dCol, (pEvent->modifiers() & Qt::ControlModifier) != 0);  // 20261031 ZJH 发单击：坐标与是否按着 Ctrl
                }
                QWidget::mouseReleaseEvent(pEvent);  // 20261031 ZJH 交给基类
                return;           // 20261031 ZJH 取样期间不发下面两条
            }
            emit viewClicked();   // 20260904 ZJH 点空白处（类头注释：U1-a 起暂无订阅者，留作以后复用）
            // 20260915 ZJH M5-T2：带图像坐标的那一条。换算与滚轮缩放的锚点同一套（物理像素基准，见 wheelEvent 的注释）
            if (m_pWindow && m_nImgW > 0 && m_nImgH > 0) {
                double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 点的图像坐标
                const qreal dDpr = devicePixelRatioF();  // 20261031 ZJH 屏幕缩放比
                const QSize szDev = deviceExtent();      // 20261031 ZJH 物理像素尺寸
                // 20261031 ZJH 按物理像素换算点击位置
                widgetToImage(m_part, szDev.width(), szDev.height(),
                              static_cast<int>(ptNow.x() * dDpr), static_cast<int>(ptNow.y() * dDpr), &dRow, &dCol);
                emit pixelClicked(dRow, dCol);           // 20261031 ZJH 发带坐标的点击
            }
        }
    }
    QWidget::mouseReleaseEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20261031 ZJH 控件坐标换成图像坐标（物理像素基准），没开窗或没图返回假
bool HalconView::imageAt(const QPoint& ptWidget, double* pdRow, double* pdCol) const {
    if (!m_pWindow || m_nImgW <= 0 || m_nImgH <= 0) return false;   // 20261012 ZJH 没图 / 没开窗
    const qreal dDpr = devicePixelRatioF();   // 20261012 ZJH 物理像素基准（同点击与滚轮锚点）
    const QSize szDev = deviceExtent();       // 20261031 ZJH 物理像素尺寸
    widgetToImage(m_part, szDev.width(), szDev.height(), static_cast<int>(ptWidget.x() * dDpr), static_cast<int>(ptWidget.y() * dDpr), pdRow, pdCol);  // 20261031 ZJH 按当前视野换算
    return true;  // 20261031 ZJH 换算成功
}

// 20261031 ZJH 进取样模式，ROI 编辑、拖框、画笔开着时返回假
bool HalconView::beginTouch() {
    if (m_bRoiEditing || m_bRoiDrawing || m_bFreehand) return false;   // 20261012 ZJH 与 ROI 编辑 / 拖框 / 画笔互斥
    m_bTouch = true;              // 20261031 ZJH 记下取样开着
    setCursor(Qt::CrossCursor);   // 20261012 ZJH 取样时十字光标
    return true;                  // 20261031 ZJH 进成了
}

// 20261031 ZJH 退取样模式：停计时、清预览、光标复原并重画
void HalconView::endTouch() {
    if (!m_bTouch) return;   // 20261012 ZJH 没开：什么都不动（开 ROI 编辑时也会调）
    m_bTouch = false;        // 20261031 ZJH 记下取样关了
    m_pTouchTimer->stop();   // 20261031 ZJH 停掉停手计时
    m_pTouchFade->stop();    // 20261031 ZJH 停掉确认态自清计时
    m_vecTouchPreview.clear();  // 20261031 ZJH 清掉预览图元
    m_eTouchShade = TouchShade::None;  // 20261031 ZJH 预览状态归零
    unsetCursor();                     // 20261031 ZJH 光标复原
    redraw();                   // 20261031 ZJH 重画去掉预览
}

// 20261031 ZJH 设取样预览的图元与状态，确认态约 0.6 秒后自清
void HalconView::setTouchPreview(const QVector<abi::OverlayItem>& items, TouchShade eShade) {
    m_vecTouchPreview = items;  // 20261031 ZJH 记下预览图元
    m_eTouchShade = items.isEmpty() ? TouchShade::None : eShade;   // 20261012 ZJH 空 = 清掉
    if (m_eTouchShade == TouchShade::Confirmed) m_pTouchFade->start();   // 20261012 ZJH 确认态闪一下就自清
    else m_pTouchFade->stop();  // 20261031 ZJH 其余状态不自清
    redraw();                   // 20261031 ZJH 重画显示预览
}

// 20261031 ZJH 画取样预览：按状态取色，先黑衬边再本色，圆按圆画、其余按折线画
void HalconView::drawTouchPreview() {
    if (m_vecTouchPreview.isEmpty() || m_eTouchShade == TouchShade::None || !m_pWindow) return;  // 20261031 ZJH 没预览或没窗口：不画
    const ThemeTokens& tk = Theme::instance().tokens();   // 20261012 ZJH 三态配色：候选强调色、确认 OK 色、相反 NG 色
    // 20261028 ZJH P3-f：改取叠加专用令牌（亮色，两套同值）
    const QColor color = m_eTouchShade == TouchShade::Confirmed ? tk.colorOverlayOk : (m_eTouchShade == TouchShade::Conflict ? tk.colorOverlayNg : tk.colorOverlayInfo);
    const double dWidth = m_eTouchShade == TouchShade::Confirmed ? 3.0 : 2.0;   // 20261012 ZJH 确认态粗一点（20261028 ZJH P3-f：逻辑像素，下面乘缩放比）
    try {  // 20261031 ZJH 画不出来只记日志
        m_pWindow->SetDraw("margin");              // 20261031 ZJH 只画轮廓
        for (const bool bHalo : {true, false}) {   // 20261012 ZJH 先黑色衬边、再本色（亮图暗图都看得见，同选点标记）
            m_pWindow->SetColor(bHalo ? "black" : color.name().toUtf8().constData());                     // 20261031 ZJH 衬边黑，本色取状态色
            m_pWindow->SetLineWidth(overlayLinePx(bHalo ? dWidth + 2.0 : dWidth, devicePixelRatioF()));   // 20261028 ZJH P3-f：HALCON 窗口是物理像素
            for (const abi::OverlayItem& item : m_vecTouchPreview) {  // 20261031 ZJH 逐个预览图元
                if (!overlayDrawable(item)) continue;   // 20261012 ZJH 坏坐标不画（HALCON 收到 NaN 会抛）
                if (item.kind == abi::OverlayKind::Circle) {          // 20261031 ZJH 圆
                    m_pWindow->DispCircle(item.dRow, item.dCol, item.dRadius);  // 20261031 ZJH 画圆
                    continue;
                }
                if (item.pts.size() < 2) continue;    // 20261031 ZJH 不足两点连不成线
                std::vector<double> vecRow, vecCol;   // 20261012 ZJH pts 是 (列, 行)，HALCON 要行在前
                for (const QPointF& pt : item.pts) {  // 20261031 ZJH 坐标转成行、列两串
                    vecRow.push_back(pt.y());         // 20261031 ZJH 行
                    vecCol.push_back(pt.x());         // 20261031 ZJH 列
                }
                // 20261031 ZJH 画折线
                m_pWindow->DispPolygon(HalconCpp::HTuple(vecRow.data(), static_cast<Hlong>(vecRow.size())),
                                       HalconCpp::HTuple(vecCol.data(), static_cast<Hlong>(vecCol.size())));
            }
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 画不出来
        QZ_LOGW("HalconView", QStringLiteral("取样预览画不出来：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));   // 20261012 ZJH 不拖累这一帧
    }
    try { m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF())); } catch (HalconCpp::HException&) {}   // 20261012 ZJH 还回缺省线宽
}

// 20261102 ZJH 设或去掉落点标记（模板制作页的原点）
void HalconView::setPickMarker(bool bShow, double dRow, double dCol) {
    m_bPickMarker = bShow;   // 20261007 ZJH P2-5b 开关
    m_dPickRow = dRow;       // 20261007 ZJH 行
    m_dPickCol = dCol;       // 20261007 ZJH 列
    redraw();                // 20261007 ZJH 立刻画上 / 去掉（冻结着的画面也要更新标记）
}

// 20261031 ZJH 双击：整张图放进窗口（取样态除外）
void HalconView::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    // 20261104 ZJH P5-6 逐点画多边形：双击闭合（第一下的按下已经放了最后一个顶点）；不足 3 个顶点接着画
    if (m_bPolyDrawing && pEvent->button() == Qt::LeftButton) {
        if (m_vecPoly.size() >= 3) {
            QVariantList lstRows, lstCols;                    // 20261104 ZJH 顶点拆成行、列两串（同画笔交的口径）
            for (const QPointF& pt : m_vecPoly) { lstRows << pt.x(); lstCols << pt.y(); }
            m_bPolyDrawing = false;                           // 20261104 ZJH 画完了
            m_vecPoly.clear();
            unsetCursor();
            redraw();                                         // 20261104 ZJH 擦掉橡皮线
            emit roiDrawn(QVariantMap{{QStringLiteral("rows"), lstRows}, {QStringLiteral("cols"), lstCols}});   // 20261104 ZJH 交出多边形
        }
        pEvent->accept();
        return;
    }
    // 20261012 ZJH Q5 评审 B-1：取样态下双击什么都不做——第一下已经按单击写过了；适应窗口会改缩放，再转调「按下」会让第二次松手
    // 按新缩放换算出别处的坐标、再写一次（Ctrl 双击会连加两把工具）
    if (m_bTouch) {
        pEvent->accept();  // 20261031 ZJH 取样态：吞掉双击
        return;            // 20261031 ZJH 不适配窗口
    }
    fitToWindow();         // 20261031 ZJH 双击：整张图放进窗口
    QWidget::mouseDoubleClickEvent(pEvent);  // 20261031 ZJH 交给基类
}

// 20261031 ZJH 处理句柄变化与屏幕缩放比变化：句柄变了放掉窗口等重建，缩放比变了同步窗口尺寸
bool HalconView::event(QEvent* pEvent) {
    // 20260907 ZJH 评审修复轮 1 I1：deviceExtent() 依赖 devicePixelRatioF()，这个比值只在"控件当前所在的那块
    // 屏幕"变化时才会变（跨屏拖动到缩放比例不同的显示器、或系统缩放设置被修改），控件本身的逻辑尺寸
    // width()/height() 可以完全不变——resizeEvent 不会触发，ensureWindow 只在第一次 showEvent 时跑一次，
    // 两处都补不到这种"逻辑尺寸不变、物理尺寸变了"的情况，窗口会继续按旧 DPI 算出来的物理尺寸显示，出现
    // 与 I1 修复前同样的"图像只填一部分"症状，只是触发条件从"这台机器的缩放设置"变成"挪到另一块屏幕"。
    // m_pWindow 判空：DevicePixelRatioChange 在窗口还没开成功时也可能先于 showEvent 到达（比如构造后立刻被
    // 加进一个已经跨屏的布局），此时没有原生句柄可设，交给随后真正的 ensureWindow() 用当时的 DPI 一次性算对
    // 20260917 ZJH 原生句柄变了（祖先控件后来变成原生窗口、被重新挂父等都会让 Qt 销毁再重建本控件的 HWND）：
    // 旧 HWindow 的父窗口已经不存在，必须按新句柄重建，否则此后每次 SetWindowExtents 都是 #5154、画面一片白
    // 20260918 ZJH 句柄生命周期三件事：① 父窗口要换（Qt 会销毁再重建本控件的 HWND，HALCON 子窗口随旧 HWND 一起死）——
    // 在它死之前先放掉，别留一个指向死句柄的 HWindow；② 句柄换好了——置脏，下一次 paint 重建；③ 句柄变化但没收到①
    // （某些路径 Qt 只发 WinIdChange）——同样置脏。三条都不在事件里当场 open_window：日志证实那一刻常开不成（#5101）
    if (pEvent->type() == QEvent::ParentAboutToChange && m_pWindow) releaseWindow("ParentAboutToChange");
    if (pEvent->type() == QEvent::WinIdChange || pEvent->type() == QEvent::ParentChange) {  // 20261031 ZJH 句柄换了或换了父控件
        if (m_pWindow) releaseWindow(pEvent->type() == QEvent::WinIdChange ? "WinIdChange" : "ParentChange");  // 20261031 ZJH 还挂着旧窗口就放掉
        m_bWindowDirty = true;  // 20261031 ZJH 置脏，下一次 paint 重建
        update();   // 让下一次 paint 尽快来，重建落在那里
    }
    if (pEvent->type() == QEvent::DevicePixelRatioChange && m_pWindow) {  // 20261031 ZJH 屏幕缩放比变了且窗口开着
        try {       // 20261031 ZJH 失败只记日志
            const QSize szDev = deviceExtent();  // 20261031 ZJH 新缩放比下的物理像素尺寸
            m_pWindow->SetWindowExtents(0, 0, szDev.width(), szDev.height());  // 20261031 ZJH 同步 HALCON 窗口尺寸
            redraw();  // 20261031 ZJH 按新尺寸重画
        } catch (HalconCpp::HException& e) {     // 20261031 ZJH 同步失败
            QZ_LOGW("HalconView", QStringLiteral("DevicePixelRatioChange 处理失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
        }
    }
    return QWidget::event(pEvent);   // 20260907 ZJH 基类还要用这个事件做它自己的字体/DPI 内部记账，不能吞掉
}

// 20261031 ZJH 放掉 HALCON 窗口并置脏：先摘绘制对象，真正的重建推迟到下一次 paint
void HalconView::releaseWindow(const char* szWhy) {
    QZ_LOGI("HalconView", QStringLiteral("放掉 HALCON 窗口（%1），下一次 paint 按当时的句柄重建").arg(QString::fromUtf8(szWhy)));  // 20261031 ZJH 记一条：为什么放掉
    if (m_pWindow) {  // 20261031 ZJH 有窗口才要放
        // 旧窗口多半挂在已销毁/将销毁的 HWND 上，detach 可能抛：尽力而为，抛了也照样 reset
        try {
            if (m_pDrawing) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing);  // 20261031 ZJH 摘下 ROI 绘制对象（环时是外圆）
            if (m_pDrawing2) m_pWindow->DetachDrawingObjectFromWindow(*m_pDrawing2);  // 20261031 ZJH 环的内圆一并摘下
        } catch (...) {  // 20261031 ZJH 摘不下也不管，照样放掉窗口
        }
        m_pWindow.reset();  // 20261031 ZJH 关掉旧窗口
    }
    m_bWindowDirty = true;  // 20261031 ZJH 下一次 paint 时重建
}

// 20261031 ZJH 重建窗口后把正在编辑的 ROI 绘制对象挂回去
void HalconView::attachDrawingObjects() {
    if (!m_pWindow || !m_pDrawing) return;  // 20261031 ZJH 没窗口或不在编辑 ROI：不用挂
    try {  // 20261031 ZJH 挂回失败只记日志
        // 正在编辑的 ROI 不能丢：drawing object 句柄还活着，挂到新窗口上即可
        m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing);
        if (m_pDrawing2) m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing2);  // 20261031 ZJH 环的内圆一并挂回
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 挂不上：记警告，不影响看图
        QZ_LOGW("HalconView", QStringLiteral("重建后重挂 drawing object 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 记警告
    }
}

// 20261031 ZJH 重建窗口：放掉旧的、置脏、请求重画
void HalconView::recreateWindow(const char* szWhy) {
    // 20260918 ZJH 第二轮改成懒重建：这里只放掉 + 置脏 + 请求重画，真正的 open_window 在 paintEvent
    releaseWindow(szWhy);
    update();  // 20261031 ZJH 请求一次 paint，真正开窗在那里
}

// 20261031 ZJH 建 HALCON 窗口：设清屏底色、按物理像素尺寸挂到本控件句柄上，失败置脏等下次 paint
void HalconView::ensureWindow() {
    if (m_pWindow) return;   // 20260904 ZJH 已经建过：showEvent 可能触发多次（隐藏再显示），不重复开窗
    try {                    // 20261031 ZJH 开窗失败兜到下面两个 catch
        // 20260907 ZJH U1-a Task 4：HALCON 窗口的清屏底色（ClearWindow 用它涂底）改用令牌 colorImageBg——
        // 核实过 set_window_attr 的官方文档（HALCON 26.05 Operator Reference）：Attention 段明文写着"必须在
        // open_window 之前调用"，对已开的窗口不生效；HSystem::SetWindowAttr 是静态方法（对应 HDevelop 的全局态
        // set_window_attr），不是 HWindow 的实例方法，这也印证了它只能影响"接下来要开的窗口"。本类的窗口只在
        // 这里开一次、全生命周期不重开（上面 if(m_pWindow) return 的早退守卫），所以运行期切主题不会重新触发
        // 这一句——ClearWindow 会沿用开窗那一刻的令牌色，之后运行期切主题不会重新着色（评审修复轮 1 I1 已删掉
        // 构造函数里那段"实时跟主题换"的 QPalette 兜底代码——那段在 WA_PaintOnScreen 下从未真正画出来过，是
        // 死代码，见构造函数处注释，删除不影响这里）；两者不同步是 HALCON 这个 API 形状决定的已知限制（构造
        // 函数只能开一次窗），报告的"关注点"一节写了。
        // 20261004 ZJH 上面「运行期切主题不会重新着色」已不成立：已开的窗口改由 applyThemeBackground 用 set_window_param
        // 的 'background_color' 换色（实例方法，对已开窗口生效）；这里的 set_window_attr 仍只管「接下来要开的这一个」
        // set_color 的官方文档确认过颜色串接受 "#RRGGBB"（甚至带 alpha 的 "#RRGGBBAA"），同一套颜色语法这里
        // 直接复用；toUtf8() 产生的临时对象在这一整条表达式求值期间存活，constData() 拿到的指针不会悬空
        // （同 trainCurrentNode 那处 toStdString().c_str() 的既有写法同一条道理）
        try {
            HalconCpp::HSystem::SetWindowAttr("background_color", Theme::instance().tokens().colorImageBg.name().toUtf8().constData());  // 20261031 ZJH 下一个窗口的清屏色取主题令牌
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 设色失败：记警告，照常开窗
            // 20260907 ZJH 这一句失败不该阻止开窗：清屏色定制只是锦上添花，退回 HALCON 内置默认色（通常是黑）
            // 仍然能看图，比因为这一句异常导致整个视图开不出窗口划算得多
            QZ_LOGW("HalconView", QStringLiteral("SetWindowAttr(background_color) 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
        // 20260904 ZJH winId() 到这里才是真 HWND：WA_NativeWindow 保证 showEvent 时已分配。father window 用
        // void* 重载（HALCON 26.05 头文件确认存在，见报告），mode "visible" 建好即可见，machine 传空串代表本机
        // 20260907 ZJH 评审修复轮 1 I1：前两个尺寸参数改用 deviceExtent()（物理像素）而不是 width()/height()
        // （逻辑像素）——这个构造函数最终把尺寸原样传给 Win32 层设置 HWND 客户区大小，HWND 是物理像素的世界，
        // 塞逻辑像素进去在有缩放的显示器上开出来的窗口就会比控件实际占的屏幕区域小（本机 150% 缩放下小 1/1.5），
        // 详见头文件 deviceExtent() 声明处的根因说明
        const QSize szDev = deviceExtent();
        // 20261102 ZJH 钉图 P2 用例口子：离屏平台没有真句柄——开 HALCON 内存窗口（'buffer'：不可见、内容存在内存里，父窗口无意义），
        // drawing object 照样挂；只要控件已铺开（0 尺寸 HALCON 报错）
        if (s_bBufferWindowForTest) {
            if (szDev.width() <= 0 || szDev.height() <= 0) { m_bWindowDirty = true; return; }   // 20261102 ZJH 还没铺开：置脏等下一次 paint
            // 20261102 ZJH 内存窗口：父窗口给 0（文档：buffer 窗口的行列与父窗口没有意义）
            m_pWindow = std::make_unique<HalconCpp::HWindow>(0, 0, szDev.width(), szDev.height(), HalconCpp::HTuple(0),
                                                               HalconCpp::HString("buffer"), HalconCpp::HString(""));
        } else {   // 20261102 ZJH 产品路径：挂在本控件的原生句柄上（原样）
        // 20260918 ZJH 句柄还没建成 / 控件还没铺开（0 尺寸开窗 HALCON 报 #1303）：不开，置脏等下一次 paint
        if (!testAttribute(Qt::WA_WState_Created) || internalWinId() == 0 || szDev.width() <= 0 || szDev.height() <= 0) { m_bWindowDirty = true; return; }
        m_pWindow = std::make_unique<HalconCpp::HWindow>(0, 0, szDev.width(), szDev.height(),  // 20261031 ZJH 按物理像素尺寸开窗，父窗口是本控件的原生句柄
                                                           reinterpret_cast<void*>(winId()),
                                                           "visible", "");
        }   // 20261102 ZJH 两种开法到此
        m_nOpenFailures = 0;  // 20261031 ZJH 开成了：失败计数清零
        // 20260904 ZJH 关自动 flush：每次 Disp* 调用都立刻刷屏会闪（尤其一帧里叠加好几个图元时一项项蹦出来），
        // 改成手动攒到 redraw() 末尾一次性 FlushBuffer()
        m_pWindow->SetWindowParam("flush", "false");
        // 20260904 ZJH margin：区域只画轮廓不画实心。叠加图元本来就是细线/角点，不需要整片填色挡住底图
        m_pWindow->SetDraw("margin");
        m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF()));   // 20261028 ZJH 缺省线宽 2 逻辑像素，按屏幕缩放比换成物理像素
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 开窗失败
        // 20260904 ZJH 开窗失败（极端情况，比如 HALCON 运行时没起来）：清空指针退回"没有窗口"状态，redraw()
        // 等函数看 m_pWindow 是否为空就知道要不要跳过；原因记 tooltip 给现场肉眼看，日志走 QZ_LOGE 留痕
        m_pWindow.reset();
        setToolTip(tr("HALCON 窗口创建失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 原因写进悬停
        // 20260918 ZJH 开失败（典型是 #5101：句柄正在重建）：置脏，下一次 paint 再试；日志只记前 3 次与之后每 50 次，免得每帧刷屏
        m_bWindowDirty = true;
        ++m_nOpenFailures;  // 20261031 ZJH 连续失败次数加一
        if (m_nOpenFailures <= 3 || m_nOpenFailures % 50 == 0)  // 20261031 ZJH 只记前 3 次与之后每 50 次
            QZ_LOGW("HalconView", QStringLiteral("ensureWindow 失败（第 %1 次，下次 paint 重试）：%2").arg(m_nOpenFailures).arg(QString::fromUtf8(e.ErrorMessage().Text())));
    } catch (...) {         // 20261031 ZJH 其它异常
        m_pWindow.reset();  // 20261031 ZJH 退回没有窗口
        setToolTip(tr("HALCON 窗口创建失败：未知异常"));  // 20261031 ZJH 原因写进悬停
        QZ_LOGE("HalconView", QStringLiteral("ensureWindow 失败：未知异常"));  // 20261031 ZJH 记错误
    }
}

// 20261031 ZJH 整帧重画：清屏、底图、图边、叠加、落点、编辑区域、画笔与画框预览，最后一次性刷屏
void HalconView::redraw() {
    if (!m_pWindow) return;   // 20260904 ZJH 窗口都没有：开窗失败，或还没到第一次 showEvent，什么都不做
    // 20260907 ZJH U1-c Task 2 评审 M3（本任务唯一允许改本文件的地方）：不可见时直接返回。多工位网格的
    // "放大"是把非选中格 setVisible(false)（StationGrid::applyZoomVisibility），但那些格子的 HalconView 仍在
    // 收 onFlushed 喂来的记录——每条都往一个看不见的原生窗口上画一遍底图 + 叠加 + FlushBuffer，是 9 格场景下
    // 白扔掉的绝大部分绘制开销。安全性：WA_PaintOnScreen 的部件重新可见时 Qt 必定发 showEvent + paintEvent
    // （见本文件 paintEvent 那处"缺陷 1 修复"的注释），paintEvent 无条件调 redraw()，此刻已经可见、不会被这条
    // 新守卫拦下，屏幕内容会被补齐；被跳过期间 m_pFrame/m_pDisplay/m_part 这些状态照常在 showRecord 里更新，
    // 补画用的是最新数据，不是跳过那一刻的旧数据
    if (!isVisible()) return;
    try {  // 20261031 ZJH 画一帧失败只记日志，不抛出
        // 20260907 ZJH SM P2 Task 6：静态图会话（m_bStatic）时即使 m_pFrame 为空也有图可画（底图是
        // m_hoStatic，不是 m_pFrame->hoImage）——两个条件都要满足才走"没帧可画"这条清屏分支
        // 20260925 ZJH B5：有替身时照样有图可画（替身不依赖 m_pFrame）
        const bool bOverride = m_hoOverride.IsInitialized();
        if (!bOverride && !m_bStatic && !m_pFrame) {  // 20261031 ZJH 没替身、不在静态模式、也没实况帧：没东西可画
            // 20260904 ZJH 没帧可画（方案刚启动/相机还没出第一帧/桥在途丢帧后一直没补上）：清空窗口，别留着
            // 上一次的残影误导操作员以为还是当前帧
            m_pWindow->ClearWindow();
            m_pWindow->FlushBuffer();  // 20261031 ZJH 清屏立刻上屏
            return;                    // 20261031 ZJH 本帧到此为止
        }
        // 20260904 ZJH 缺陷 1 修复（残影：缩放窗口留残影）：有帧可画的这条路径也必须先清窗口。图像按原比例
        // letterbox/pillarbox 摆在窗口里（fitRect 保持宽高比），DispObj 只覆盖图像自己那一块，四周的留白带
        // 谁也不碰——里面留着的正是上一次画上去的旧内容。窗口一改尺寸，宽高比跟着变，留白带的位置和大小都变，
        // 于是旧画面的边条被原样留在新露出来的地方，就是用户看到的残影。原实现只在「没有帧」的分支里 ClearWindow，
        // 恰好漏掉了最常见的这条路。
        // 位置必须在 applyPart()/DispObj 之前、且和它们同处一段缓冲序列内：ensureWindow 里关掉了自动 flush，
        // 清屏与重画一起攒到末尾那一次 FlushBuffer 才上屏，中间不会出现「先黑一下再出图」的闪烁；反过来把
        // ClearWindow 放到 FlushBuffer 之后（或自己单独 flush 一次）就一定会闪
        m_pWindow->ClearWindow();
        applyPart();  // 20261031 ZJH 设视野
        // 20260907 ZJH SM P2 Task 6：静态图会话画 m_hoStatic，否则照旧画当前实况帧
        // 20260909 ZJH U1-e A 修复轮 1（I1 纵深防御）：底图未初始化时**跳过 DispObj 但继续往下走**——
        // 关键在于不能让这一句抛出去，否则后面的叠加、编辑区域、以及末尾那次 FlushBuffer() 全被跳过，
        // 屏幕保持着上一次的内容（一张过期的图），而不是本该看到的"清屏后什么都没有"。同 setEditRegion 的写法
        // 20260925 ZJH B5：有替身画替身（displayedImage 的次序：替身 → 静态底图 → 实况帧）
        const HalconCpp::HImage hoBase = displayedImage();
        if (hoBase.IsInitialized()) m_pWindow->DispObj(hoBase);  // 20261031 ZJH 有底图才画
        // 20261004 ZJH 用户 10-04「要变浅」：浅色主题图像区是浅底，白底 / 背光图与留白带只差 1.3:1，看不出图到哪为止——
        // 沿图像外沿（像素中心坐标 -0.5 ~ 尺寸-0.5）勾一道 1 px 线。令牌全透明（深色主题）就不画，深色视觉不变。
        // 画完线宽还回 ensureWindow 设的缺省 2，后面的叠加照旧
        Hlong nShownW = 0, nShownH = 0;   // 画面上那张图的尺寸（替身 / 静态底图 / 实况帧都按它自己的）；没图保持 0
        // 20261004 ZJH 评审：图幅用元组重载读、就地兜住——0 个对象（光度立体没要的输出就是这样）或图像数组时，
        // 标量重载抛 #7001，会跳过本帧末尾的 FlushBuffer、屏幕停在旧图上。读不出 / 不是恰好一张就按「没图」：不描边、不裁剪
        if (hoBase.IsInitialized()) {
            try {  // 20261031 ZJH 读图幅失败按没图处理
                HalconCpp::HTuple htShownW, htShownH;  // 20261031 ZJH 宽、高
                hoBase.GetImageSize(&htShownW, &htShownH);  // 20261031 ZJH 读画面上那张图的尺寸
                if (htShownW.Length() == 1 && htShownH.Length() == 1) { nShownW = htShownW[0].L(); nShownH = htShownH[0].L(); }  // 20261031 ZJH 恰好一张图才取它的宽高
            } catch (HalconCpp::HException&) {              // 20261031 ZJH 读不出：按没图
                nShownW = nShownH = 0;                      // 20261031 ZJH 宽高归零：不描边、不裁剪
            }
        }
        const QColor colorEdge = Theme::instance().tokens().colorImageEdge;  // 20261031 ZJH 图边描边色取主题令牌（深色主题全透明）
        if (nShownW > 0 && nShownH > 0 && colorEdge.alpha() > 0) {           // 20261031 ZJH 有图且描边色不透明才描
            try {  // 20261031 ZJH 描边失败只记日志
                m_pWindow->SetColor(colorEdge.name().toUtf8().constData());  // 20261031 ZJH 设描边色
                m_pWindow->SetLineWidth(1);  // 20261031 ZJH 描边线宽 1
                // 20261004 ZJH 评审：画成封闭 XLD 再 DispObj，不用 DispRectangle1——挂着 ROI 手柄（drawing object）时，HALCON
                // 拖手柄是按窗口图形栈自己重放，栈里只收 disp_obj / disp_xld 一类，DispRectangle1 不进栈、一拖手柄描边就没了
                const double dEdgeR = static_cast<double>(nShownH) - 0.5;   // 末行像素的下沿
                const double dEdgeC = static_cast<double>(nShownW) - 0.5;   // 末列像素的右沿
                HalconCpp::HTuple htEdgeR, htEdgeC;   // 左上 → 右上 → 右下 → 左下 → 回左上
                htEdgeR.Append(-0.5); htEdgeR.Append(-0.5); htEdgeR.Append(dEdgeR); htEdgeR.Append(dEdgeR); htEdgeR.Append(-0.5);  // 20261031 ZJH 五个点的行：沿图外沿走一圈
                htEdgeC.Append(-0.5); htEdgeC.Append(dEdgeC); htEdgeC.Append(dEdgeC); htEdgeC.Append(-0.5); htEdgeC.Append(-0.5);  // 20261031 ZJH 五个点的列
                HalconCpp::HXLDCont hoEdge;           // 20261031 ZJH 描边轮廓
                hoEdge.GenContourPolygonXld(htEdgeR, htEdgeC);  // 20261031 ZJH 由五个点生成封闭轮廓
                m_pWindow->DispObj(hoEdge);                     // 20261031 ZJH 画上描边
            } catch (HalconCpp::HException& e) {                // 20261031 ZJH 描边失败
                // 描边画不出来不该拖累这一帧的其余内容（叠加、编辑区域、末尾 flush）：记一条 Warn 就走
                QZ_LOGW("HalconView", QStringLiteral("图边描边失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            }
            m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF()));   // 还回缺省线宽（成功失败都还）
        }
        // 20260907 ZJH 静态图期间叠加图元换成 m_vecStaticOverlays（独立数据源，见该成员声明处注释），且不过
        // 节点过滤——静态图场景（编辑/检视）没有"选中节点"这个上下文，全部画出来
        // 20260925 ZJH B5：替身是输出图时一律不画叠加——算子的叠加坐标在它的输入坐标系里
        if (!bOverride || m_bOverrideOverlays) {
            if (m_bStatic) drawOverlayItems(m_vecStaticOverlays, false); else drawOverlays();  // 20261031 ZJH 静态图画静态叠加（不过节点过滤），否则画实况叠加
        }
        // 20261102 ZJH 落点标记（十字 + 小圈，盖在叠加之上；模板制作页的原点）。大小按屏幕像素定（缩放多少都一样大），
        // 先黑色宽线垫一道衬边再画本色细线（亮图暗图、两套主题都看得见，同画笔预览的做法）
        if (m_bPickMarker) {
            try {  // 20261031 ZJH 标记画不出来只记日志
                const double dZoom = std::max(1e-6, currentZoom());   // 20261007 ZJH 屏幕像素 / 图像像素
                const double dCross = 36.0 / dZoom;                   // 20261007 ZJH 十字臂长：屏幕 36 px
                const double dRadius = 10.0 / dZoom;                  // 20261007 ZJH 小圈半径：屏幕 10 px
                m_pWindow->SetDraw("margin");  // 20261031 ZJH 只画轮廓
                for (const bool bHalo : {true, false}) {              // 20261007 ZJH 先衬边后本色
                    m_pWindow->SetColor(bHalo ? "black" : overlayEditColor().name().toUtf8().constData());   // 20261028 ZJH P3-f：编辑色（原 HALCON 洋红）
                    m_pWindow->SetLineWidth(overlayLinePx(bHalo ? 4.0 : 2.0, devicePixelRatioF()));          // 20261028 ZJH 衬边 4、本色 2（逻辑像素，按缩放比换算）
                    m_pWindow->DispCross(m_dPickRow, m_dPickCol, dCross, 0.0);  // 20261031 ZJH 十字
                    m_pWindow->DispCircle(m_dPickRow, m_dPickCol, dRadius);     // 20261031 ZJH 小圈
                }
            } catch (HalconCpp::HException& e) {  // 20261031 ZJH 画不出来
                QZ_LOGW("HalconView", QStringLiteral("落点标记画不出来：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));   // 20261102 ZJH 不拖累这一帧
            }
            m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF()));   // 20261007 ZJH 还回缺省线宽
        }
        if (m_bEditRegion) {  // 20261031 ZJH 叠着编辑区域
            // 20260907 ZJH 累计区域半透明填充：HALCON set_color 接受 '#rrggbbaa'；老驱动不认 alpha 时退回实心边框，不让会话画不出来
            // 20260907 ZJH 修复轮 1 minor(c)：catch 分支第一句先把画笔模式复位成 margin，再去尝试 SetColor("yellow")——
            // 原写法是先设色再设模式，若"设黄色"这一步本身又抛（两次失败），margin 这句永远执行不到，画笔会一直
            // 停在上面 try 分支成功设过的 "fill"，后续任何一次画面（含函数末尾这行本该幂等的复位）全部遗漏，
            // 编辑区域撤销之后别的图元也会被 fill 模式误染。调换顺序后即使 SetColor("yellow") 再抛一次，
            // margin 已经落地，只是这一帧的黄色兜底轮廓没画出来（比"画笔模式泄漏"影响小得多）
            // 20261004 ZJH 用户 10-04「要变浅」：显示时按图幅裁掉图外部分——笔刷刷到图边时区域会伸出半个笔宽，浅色留白带上
            // 半透明黄 1.10:1 几乎看不见；图外那部分本来也不起作用，两套主题都只显示真正生效的部分（存的区域不动）
            try {
                m_pWindow->SetColor(m_strEditColor.toUtf8().constData());  // 20261031 ZJH 带透明度的填充色
                m_pWindow->SetDraw("fill");  // 20261031 ZJH 填充模式
                if (nShownW > 0 && nShownH > 0) m_pWindow->DispObj(m_hoEditRegion.ClipRegion(0, 0, nShownH - 1, nShownW - 1));  // 20261031 ZJH 有图幅就裁到图内再画
                else m_pWindow->DispObj(m_hoEditRegion);                   // 20261031 ZJH 没图幅：整块画
            }
            catch (HalconCpp::HException&) { m_pWindow->SetDraw("margin"); m_pWindow->SetColor("yellow"); m_pWindow->DispObj(m_hoEditRegion); }  // 20261031 ZJH 设不了带透明度的色：退回黄色轮廓
            m_pWindow->SetDraw("margin");   // ensureWindow 设的缺省，正常路径画完也要还回去（catch 分支已经设过一次，这里对它是幂等的）
        }
        if (m_bEditRegion2) {  // 20261104 ZJH P5-6 第二层（不关注但计分）：同第一层的画法，叠在它上面
            try {
                m_pWindow->SetColor(m_strEditColor2.toUtf8().constData());   // 20261104 ZJH 带透明度的填充色
                m_pWindow->SetDraw("fill");                                  // 20261104 ZJH 填充
                if (nShownW > 0 && nShownH > 0) m_pWindow->DispObj(m_hoEditRegion2.ClipRegion(0, 0, nShownH - 1, nShownW - 1));
                else m_pWindow->DispObj(m_hoEditRegion2);
            }
            catch (HalconCpp::HException&) { m_pWindow->SetDraw("margin"); m_pWindow->SetColor("orange"); m_pWindow->DispObj(m_hoEditRegion2); }   // 20261104 ZJH 退回实线边框
            m_pWindow->SetDraw("margin");   // 20261104 ZJH 还回缺省
        }
        // 20260922 ZJH 画笔的**实时预览**（用户 09-22：「绘画时不显示大小」）。两样东西：
        //   · **笔尖圆**：直径就是当前笔宽，一眼看出笔多粗——这是用户点名要的那个；
        //   · **已刷轨迹**：这一笔刷到哪里了，松手之前就看得见，不必等落下才知道刷歪没有。
        // 画的是轨迹折线而不是膨胀后的带子：带子要一次 DilationCircle，而本函数在鼠标移动时
        // 每帧都会被调到，20 MP 画布上逐帧做形态学不划算；折线 + 笔尖圆已经把"多粗、到哪"两件事说清了。
        // 摆在 FlushBuffer 之前、编辑区域之后：它要盖在累计区域上面
        if (m_bFreehand) {
            try {  // 20261031 ZJH 预览画不出来只记日志
                m_pWindow->SetDraw("margin");  // 20261031 ZJH 只画轮廓
                // 20261004 ZJH 用户 10-04「要变浅」：亮绿压浅色留白带 1.13:1、压白图 1.4:1 几乎看不见——先用深色宽线垫一道衬边，
                // 再画绿色细线（两套主题、任何图上都看得见）。轨迹轮廓只建一次，两遍共用
                HalconCpp::HXLDCont cont;
                const bool bTrace = m_vecFreehand.size() >= 2;  // 20261031 ZJH 轨迹至少两点才画
                if (bTrace) {  // 20261031 ZJH 有轨迹：把轨迹点拼成折线
                    HalconCpp::HTuple htR, htC;                 // 20261031 ZJH 行、列两串
                    for (const QPointF& ptTrace : m_vecFreehand) {  // 20261031 ZJH 逐个轨迹点
                        htR.Append(HalconCpp::HTuple(ptTrace.x()));  // 20261031 ZJH 点的 x 存的是行
                        htC.Append(HalconCpp::HTuple(ptTrace.y()));  // 20261031 ZJH 点的 y 存的是列
                    }
                    cont.GenContourPolygonXld(htR, htC);   // 20261031 ZJH 生成轨迹折线
                }
                for (const bool bHalo : {true, false}) {   // 先衬边（黑、4 px）后本色（绿、2 px）
                    m_pWindow->SetColor(bHalo ? "black" : overlayEditColor().name().toUtf8().constData());   // 20261028 ZJH P3-f：编辑色（原 HALCON 绿，与判定 OK 绿撞色）
                    m_pWindow->SetLineWidth(overlayLinePx(bHalo ? 4.0 : 2.0, devicePixelRatioF()));          // 20261028 ZJH 衬边 4、本色 2（逻辑像素，按缩放比换算）
                    if (bTrace) m_pWindow->DispObj(cont);  // 20261031 ZJH 画轨迹
                    if (m_bBrushCurValid) m_pWindow->DispCircle(m_dBrushCurRow, m_dBrushCurCol, std::max(0.5, m_dBrushSize / 2.0));  // 20261031 ZJH 有笔尖位置：画笔尖圆，半径取笔宽一半
                }
            } catch (HalconCpp::HException& e) {           // 20261031 ZJH 预览失败
                // 预览画不出来不该拖累这一帧的其余内容：记一条 Warn 就走
                QZ_LOGW("HalconView", QStringLiteral("画笔预览失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            }
            // 20261004 ZJH 衬边那遍设过 4 px：中途抛了也要还回缺省 2，否则线宽是窗口状态、会泄漏给以后每帧的叠加
            try { m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF())); } catch (HalconCpp::HException&) {}
        }
        // 20260930 ZJH 方案 G 拖拽画框的预览：按住拖的时候就看得见框多大、在哪（与松手后的框是同一个换算 roiFromDrag）
        if (m_bRoiDrawing && m_bDrawDragging) {
            try {  // 20261031 ZJH 预览画不出来只记日志
                const QVariantMap roi = roiFromDrag(m_strDrawShape, m_ptDraw0.x(), m_ptDraw0.y(), m_ptDraw1.x(), m_ptDraw1.y());  // 20261031 ZJH 按起止两点算出框（与松手时同一换算）
                if (!roi.isEmpty()) {  // 20261031 ZJH 算得出框才画
                    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };      // 20261031 ZJH 按键名取框参数
                    m_pWindow->SetDraw("margin");  // 20261031 ZJH 只画轮廓
                    // 20261004 ZJH 用户 10-04「要变浅」：圆 / 椭圆 / 圆环按拖动距离取半径，会伸进留白带，亮青压浅色留白带
                    // 1.03:1 看不见、压白图也只有 1.25:1——先黑色宽线垫一道衬边，再画青色细线（与画笔预览同一手法）
                    for (const bool bHalo : {true, false}) {
                        // 青色：与叠加的判定色（绿 / 红）分开，一眼认出这是正在画的框
                        m_pWindow->SetColor(bHalo ? "black" : overlayEditColor().name().toUtf8().constData());   // 20261028 ZJH P3-f：编辑色（原 HALCON 青）
                        m_pWindow->SetLineWidth(overlayLinePx(bHalo ? 4.0 : 2.0, devicePixelRatioF()));          // 20261028 ZJH 衬边 4、本色 2（逻辑像素，按缩放比换算）
                        if (m_strDrawShape == QStringLiteral("rect1")) {  // 20261031 ZJH 轴对齐矩形
                            m_pWindow->DispRectangle1(v("r1"), v("c1"), v("r2"), v("c2"));                       // 20261031 ZJH 左上、右下两角
                        } else if (m_strDrawShape == QStringLiteral("rect2")) {  // 20261031 ZJH 旋转矩形
                            m_pWindow->DispRectangle2(v("row"), v("col"), v("phi"), v("len1"), v("len2"));       // 20261031 ZJH 中心、角度、两个半长
                        } else if (m_strDrawShape == QStringLiteral("circle")) {  // 20261031 ZJH 圆
                            m_pWindow->DispCircle(v("row"), v("col"), v("radius"));  // 20261031 ZJH 圆心与半径
                        } else if (m_strDrawShape == QStringLiteral("ellipse")) {    // 20261031 ZJH 椭圆
                            // DispEllipse 的标量重载圆心是 Hlong（会把小数截掉），包成 HTuple 走 double 那条
                            m_pWindow->DispEllipse(HalconCpp::HTuple(v("row")), HalconCpp::HTuple(v("col")), HalconCpp::HTuple(v("phi")),
                                                   HalconCpp::HTuple(v("ra")), HalconCpp::HTuple(v("rb")));
                        } else if (m_strDrawShape == QStringLiteral("annulus")) {  // 20261031 ZJH 圆环
                            m_pWindow->DispCircle(v("row"), v("col"), v("rOut"));  // 20261031 ZJH 外圆
                            m_pWindow->DispCircle(v("row"), v("col"), v("rIn"));   // 20261031 ZJH 内圆
                        }
                    }
                }
            } catch (HalconCpp::HException& e) {  // 20261031 ZJH 预览失败
                QZ_LOGW("HalconView", QStringLiteral("画框预览失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));       // 20261031 ZJH 记警告
            }
            try { m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF())); } catch (HalconCpp::HException&) {}   // 20261004 ZJH 同画笔预览：衬边的 4 px 不许泄漏
        }
        drawPaintPreviews();        // 20261104 ZJH P5-6 逐点画的橡皮线、粘贴预览框
        drawTouchPreview();         // 20261012 ZJH Q5 取样预览：盖在全部叠加与编辑区域之上
        m_pWindow->FlushBuffer();   // 20260904 ZJH 手动 flush（配 ensureWindow 里关掉的自动 flush）：清屏 + 底图 + 叠加一次性呈现，不会看见半张图
        reportZoomIfChanged();      // 20260930 ZJH 方案 G：适配 / 滚轮 / 按钮 / 改尺寸之后都会走到这里，倍率变了才报（缩放按钮旁的百分比）
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 异常：记警告
        // 20260904 ZJH 画一帧失败不该弹窗、不该崩——工位还在跑，下一帧很快又来；这里只记一条 Warn，
        // 频繁失败靠日志本身的出现频率体现，不用额外做节流
        QZ_LOGW("HalconView", QStringLiteral("redraw 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    } catch (...) {  // 20261031 ZJH 其它异常
        QZ_LOGW("HalconView", QStringLiteral("redraw 失败：未知异常"));  // 20261031 ZJH 记警告
    }
}

// 20261104 ZJH P5-6 逐点画的橡皮线与粘贴预览框：先黑衬边再编辑色（同拖框预览），画不出来只记日志
void HalconView::drawPaintPreviews() {
    if (!m_pWindow || (!m_bPolyDrawing && !(m_bStamp && m_bStampCursor))) return;   // 20261104 ZJH 没有要画的
    try {
        m_pWindow->SetDraw("margin");                                                // 20261104 ZJH 只画线
        for (const bool bHalo : {true, false}) {                                     // 20261104 ZJH 衬边一遍、本色一遍
            m_pWindow->SetColor(bHalo ? "black" : overlayEditColor().name().toUtf8().constData());
            m_pWindow->SetLineWidth(overlayLinePx(bHalo ? 4.0 : 2.0, devicePixelRatioF()));
            if (m_bPolyDrawing && !m_vecPoly.isEmpty()) {                            // 20261104 ZJH 已放的顶点连线 + 到光标的橡皮线
                HalconCpp::HTuple htRows, htCols;                                    // 20261104 ZJH 折线的行、列
                for (const QPointF& pt : m_vecPoly) { htRows.Append(pt.x()); htCols.Append(pt.y()); }
                if (m_bPolyCursor) { htRows.Append(m_ptPolyCursor.x()); htCols.Append(m_ptPolyCursor.y()); }
                if (htRows.Length() >= 2) m_pWindow->DispPolygon(htRows, htCols);   // 20261104 ZJH 折线（不闭合）
                for (const QPointF& pt : m_vecPoly) m_pWindow->DispCross(pt.x(), pt.y(), 8.0 * m_part.height() / std::max(1, deviceExtent().height()), 0.785398);   // 20261104 ZJH 顶点打叉
            }
            if (m_bStamp && m_bStampCursor) {                                        // 20261104 ZJH 粘贴块的落点预览（左上角 = 光标）
                m_pWindow->DispRectangle1(m_ptStamp.x(), m_ptStamp.y(), m_ptStamp.x() + m_dStampH - 1.0, m_ptStamp.y() + m_dStampW - 1.0);
            }
        }
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("HalconView", QStringLiteral("涂抹预览失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    try { m_pWindow->SetLineWidth(overlayLinePx(2.0, devicePixelRatioF())); } catch (HalconCpp::HException&) {}   // 20261104 ZJH 衬边的 4 px 不许泄漏
}

// 20261031 ZJH 画实况显示包的叠加，按节点过滤
void HalconView::drawOverlays() {
    // 20260907 ZJH SM P2 Task 6：实况路径的主体已抽到 drawOverlayItems——这里只负责"没有显示包就不画"这条
    // 实况专属的早退（静态图会话不经过这个函数，见 redraw() 里的 m_bStatic 分支），以及"要不要过节点过滤"
    // 这条实况专属的规则（true）
    if (!m_pDisplay) return;   // 20260904 ZJH 还没收到任何显示包（刚起，第一条记录都没到）：无图元可画
    drawOverlayItems(m_pDisplay->overlays, true);  // 20261031 ZJH 实况叠加，过节点过滤
}

// 20261031 ZJH 画一批叠加图元：折线、圆、矩形先黑衬边再本色，文字带半透明底框
void HalconView::drawOverlayItems(const QVector<abi::OverlayItem>& items, bool bApplyNodeFilter) {
    // 20261028 ZJH P3-f（设计 §6，审核 V3）：几何图元两遍画（先黑衬线宽 + 2、再本色），线宽按缩放比换物理像素（原来固定 2 物理像素，
    // 150% 屏上只合 1.33 逻辑像素、比 GL 引擎细三分之一）；文字设雅黑字体（按缩放比）、带半透明黑底框（原来缺省字体、没有底）
    const double dDpr = devicePixelRatioF();
    bool bFontSet = false;   // 20261028 ZJH 这一批里第一次碰到文字才设字体（没有文字的帧不花这一下）
    for (const abi::OverlayItem& item : items) {  // 20261031 ZJH 逐个图元
        // 20260904 ZJH 节点过滤：选中某节点时只看它产的图元；空串（未选中任何节点）显示全部节点的叠加，方便整体看
        // 20260907 ZJH SM P2 Task 6：bApplyNodeFilter 为假时（静态图/编辑场景）整段过滤直接跳过——那些场景
        // 没有"选中节点"这个概念，item.strNode 是不是等于 m_strNodeFilter 与画不画它无关
        if (bApplyNodeFilter && !m_strNodeFilter.isEmpty() && item.strNode != m_strNodeFilter) continue;
        // 20260914 ZJH M0-T5（叠加防护）：坐标里混进 NaN/±Inf 的图元一律不画。这一支不是"少画一个圆"那么
        // 轻——HALCON 的 DispCircle/DispPolygon 收到 NaN 会**抛异常**，异常从这里一路抛到 redraw() 的 catch，
        // 紧跟在 drawOverlays() 后面的 FlushBuffer() 被整段跳过，屏幕就冻在**上一张好图**上。操作员盯着一张
        // 早已过期的画面以为还在实时刷新，日志还被 Warn 刷屏。同一个机理 DisplayPack.cpp 里分析过一次
        // （那次是未初始化的 HImage）。另外 Text 那一支的 static_cast<Hlong>(std::llround(NaN)) 本身就是
        // 未定义行为。算子把"量不出来"写成 NaN 是本项目的既定约定，这道闸挡的是够得着的现实情形不是臆想
        if (!overlayDrawable(item)) continue;
        switch (item.kind) {                  // 20261031 ZJH 按图元种类画
        case abi::OverlayKind::Polyline: {    // 20261031 ZJH 折线
            if (item.pts.size() < 2) break;   // 20260904 ZJH 不足两点连不成线，跳过——先判有效性再设色，色只花在真正会画的图元上
            {
                std::vector<double> vecRow, vecCol;   // 20261028 ZJH HALCON 要行、列两串
                vecRow.reserve(static_cast<size_t>(item.pts.size()));   // 20261028 ZJH 按点数预留
                vecCol.reserve(static_cast<size_t>(item.pts.size()));   // 20261028 ZJH 按点数预留
                // 20260904 ZJH pts 是 (col,row)=(x,y)（Overlay.h 注释），HALCON 要行在前列在后，这里做转置
                for (const QPointF& pt : item.pts) { vecRow.push_back(pt.y()); vecCol.push_back(pt.x()); }
                const HalconCpp::HTuple htRow(vecRow.data(), static_cast<Hlong>(vecRow.size()));   // 20261028 ZJH 行坐标转成元组
                const HalconCpp::HTuple htCol(vecCol.data(), static_cast<Hlong>(vecCol.size()));   // 20261028 ZJH 列坐标转成元组
                for (const bool bHalo : {true, false}) {   // 20261028 ZJH P3-f：先衬边后本色
                    m_pWindow->SetColor(bHalo ? "black" : overlayColorName(item.color));           // 20261028 ZJH 衬边黑、本色取语义色
                    m_pWindow->SetLineWidth(overlayLinePx(overlayLineWidth(item.color) + (bHalo ? 2.0 : 0.0), dDpr));   // 20261028 ZJH 本色线宽、衬边再粗 2（按缩放比换物理像素）
                    m_pWindow->DispPolygon(htRow, htCol);  // 20261028 ZJH 画折线
                }
            }
            break;
        }
        case abi::OverlayKind::Circle:                 // 20261031 ZJH 圆
            // 20260904 ZJH Circle 专用 dRow/dCol/dRadius（Overlay.h 注释），不走 pts；这一支没有可跳过的无效
            // 状态，SetColor 仍放在真正画之前这个位置，与其余分支保持同一顺序
            for (const bool bHalo : {true, false}) {   // 20261028 ZJH P3-f：先衬边后本色
                m_pWindow->SetColor(bHalo ? "black" : overlayColorName(item.color));   // 20261028 ZJH 衬边黑、本色取语义色
                m_pWindow->SetLineWidth(overlayLinePx(overlayLineWidth(item.color) + (bHalo ? 2.0 : 0.0), dDpr));   // 20261028 ZJH 本色线宽、衬边再粗 2（按缩放比换物理像素）
                m_pWindow->DispCircle(item.dRow, item.dCol, item.dRadius);             // 20261028 ZJH 画圆
            }
            break;
        case abi::OverlayKind::Rect: {        // 20261031 ZJH 矩形（四角）
            if (item.pts.size() < 4) break;   // 20260904 ZJH 四角不全画不出闭合矩形，跳过——同上，先判再设色
            {
                std::vector<double> vecRow, vecCol;   // 20261028 ZJH HALCON 要行、列两串
                vecRow.reserve(5); vecCol.reserve(5);   // 20261028 ZJH 四角 + 闭合点共 5 个
                for (const QPointF& pt : item.pts) { vecRow.push_back(pt.y()); vecCol.push_back(pt.x()); }   // 20261028 ZJH (x, y) 转成 (行, 列)
                // 20260904 ZJH DispPolygon 不会自动闭合：把第一个点再接一遍，四角连成闭合折线——比 DispRectangle1
                // 更通用，旋转矩形（rect2 的 ROI 结果）也画得出（Step 2.6）
                vecRow.push_back(vecRow.front());          // 20261028 ZJH 行接回第一个点（闭合）
                vecCol.push_back(vecCol.front());          // 20261028 ZJH 列接回第一个点（闭合）
                const HalconCpp::HTuple htRow(vecRow.data(), static_cast<Hlong>(vecRow.size()));             // 20261028 ZJH 行坐标转成元组
                const HalconCpp::HTuple htCol(vecCol.data(), static_cast<Hlong>(vecCol.size()));             // 20261028 ZJH 列坐标转成元组
                for (const bool bHalo : {true, false}) {   // 20261028 ZJH P3-f：先衬边后本色
                    m_pWindow->SetColor(bHalo ? "black" : overlayColorName(item.color));                     // 20261028 ZJH 衬边黑、本色取语义色
                    m_pWindow->SetLineWidth(overlayLinePx(overlayLineWidth(item.color) + (bHalo ? 2.0 : 0.0), dDpr));   // 20261028 ZJH 本色线宽、衬边再粗 2（按缩放比换物理像素）
                    m_pWindow->DispPolygon(htRow, htCol);  // 20261028 ZJH 画闭合折线
                }
            }
            break;
        }
        case abi::OverlayKind::Text:         // 20261031 ZJH 文字
            if (item.pts.isEmpty()) break;   // 20260904 ZJH 没有锚点：没法定位文字，跳过——同上，先判再设色
            if (!bFontSet) {                 // 20261028 ZJH 每次重画只设一次字体（第一个文字图元时）
                // 20261028 ZJH P3-f：雅黑、按缩放比定像素字号；本机没有这款字体时 HALCON 抛异常——留着缺省字体照画，不拖累这一帧
                try { m_pWindow->SetFont(overlayHalconFont(dDpr).toUtf8().constData()); } catch (HalconCpp::HException&) {}
                bFontSet = true;             // 20261028 ZJH 记下已设
            }
            // 20260904 ZJH Text 的锚点存在 pts[0]（Overlay.h 注释："Text：锚点"），不是 dRow/dCol——那两个字段
            // 连同 dRadius 专属 Circle；四舍五入到整数像素（disp_text 的行列收 Hlong）
            // 20261028 ZJH P3-f：WriteString（没有底、亮图暗图都难读）换成 disp_text 带半透明黑底框（同 GL 引擎的底衬，90% 黑）
            // 20261028 ZJH P3-e：底框色不再写死，取 GL 引擎同一个底衬 overlayLabelBacking()，拼成 HALCON 的 '#rrggbbaa'
            // 20261028 ZJH P3-z：拼串挪进 ViewGeometry 的 overlayHalconBoxColor（有用例钉住与 GL 底衬同源），这里只取
            const QByteArray baBox = overlayHalconBoxColor();   // 20261028 ZJH '#000000e6'（90% 黑）
            m_pWindow->DispText(trTool(item.strText).toUtf8().constData(), "image",                     // 20261028 ZJH 写叠加字：译过的字、按图像坐标摆
                                static_cast<Hlong>(std::llround(item.pts.first().y())), static_cast<Hlong>(std::llround(item.pts.first().x())),
                                overlayColorName(item.color),
                                HalconCpp::HTuple("box").Append("box_color").Append("shadow"),
                                HalconCpp::HTuple("true").Append(baBox.constData()).Append("false"));   // 20260930 ZJH P6g：叠加文字上屏译
            break;
        }
    }
}

// 20261031 ZJH 把当前视野设给 HALCON 窗口，还没适配过就先适配
void HalconView::applyPart() {
    if (!m_bPartValid) {  // 20261031 ZJH 视野还没初始化过
        // 20260904 ZJH 兜底：理论上走到这里之前应该已经 fit 过一次（showRecord 收到首帧即适配），但 applyPart
        // 是私有工具函数，防它将来被别的路径先调用，仍保留这条自愈分支
        fitToWindow();
        return;  // 20261031 ZJH 视野交给适配去设（它内部会重画），这里不再设
    }
    // 20260904 ZJH SetPart 收 Hlong（整数），可视矩形是 double；四舍五入而不是截断，避免长期累积的半像素漂移
    m_pWindow->SetPart(static_cast<Hlong>(std::llround(m_part.dRow1)), static_cast<Hlong>(std::llround(m_part.dCol1)),
                        static_cast<Hlong>(std::llround(m_part.dRow2)), static_cast<Hlong>(std::llround(m_part.dCol2)));
}

}
