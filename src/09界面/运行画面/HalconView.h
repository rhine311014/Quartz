#pragma once
#include "RecordView.h"
#include "ViewGeometry.h"
#include <QPoint>
#include <QString>
#include <QVariantMap>
#include <QWidget>
#include <memory>
#include <HalconCpp.h>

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
    explicit HalconView(QWidget* pParent = nullptr);
    ~HalconView() override;

    // 20260904 ZJH 节流器每 100 ms 给一条：冻结时只更新叠加与内部状态、不换底图；view.pFrame 可能为空（桥的在途上限）
    void showRecord(const RecordView& view);
    // 20260904 ZJH 终审 C2：丢掉当前帧与显示包并把窗口涂黑。切到一个还没出过记录的工位时必须显式调它——
    // 否则视图会一直显示上一个工位的零件与叠加，而窄栏/抽屉已经换成了新工位，操作员会把旧工位的画面
    // 当成新工位的实况读。顺带释放那一块相机池块（持帧账，见 src/07适配层/README.md）
    void clear();
    void setNodeFilter(const QString& strNode);   // 空串 = 显示全部节点的图元
    void setFrozen(bool bFrozen);
    bool frozen() const { return m_bFrozen; }
    abi::FramePtr currentFrame() const { return m_pFrame; }   // 训练用：把当前这张写成参考图
    void fitToWindow();

    // 20260904 ZJH ROI 编辑：非阻塞。挂一个 HALCON drawing object 到窗口上，用户拖手柄，确定时取参数发信号
    void beginRoiEdit(const QString& strShape, const QVariantMap& roiInit);
    void endRoiEdit(bool bAccept);
    bool roiEditing() const { return m_bRoiEditing; }

signals:
    void roiEdited(const QVariantMap& roi);   // 20260904 ZJH 确定：携带按形状约定组好的 JSON（设计 §2.4）
    void roiEditCancelled();
    // 20260904 ZJH 点空白处（非拖拽、非 ROI 编辑中）触发。S1-b 曾用它收起悬浮属性抽屉；U1-a Task 4 起属性面板
    // 改成固定页签、不再是可收起的浮层，运行画面这一侧暂时没有槽订阅这个信号——继续 emit 不删，留给以后若有
    // 新用途（比如点空白处清空某种选中态）时复用，不需要因为一次不需要就先删掉再重新声明一遍
    void viewClicked();

protected:
    // 20260904 ZJH 原生窗口：Qt 不替它画，paintEngine() 返回空就是告诉 Qt「这块区域由本类自己负责显示内容」
    QPaintEngine* paintEngine() const override { return nullptr; }
    // 20260904 ZJH 缺陷 1 修复：必须实现 paintEvent 并在里面重画。WA_PaintOnScreen + paintEngine()==nullptr 把
    // 绘制责任整个交给了本类，Qt 既不缓存这块区域的像素、也不会替它补画；原来只有「新记录到达」「resize」两条
    // 路径会调 redraw()，于是窗口被别的窗口盖住又露出来、最小化后还原、或系统出于任何理由要求重绘时，屏幕上
    // 留的还是上一次画完的旧像素（工位停了更是永远刷不过来）。系统要求重绘 = 必须由我们把 HALCON 的内容重新画上去
    void paintEvent(QPaintEvent* pEvent) override;
    void showEvent(QShowEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;

private:
    void ensureWindow();     // 20260904 ZJH 第一次 show 时建 HWindow（此前 winId() 还没有真句柄）
    void redraw();           // 底图 + 叠加 + flush，一次性画完防闪
    void drawOverlays();
    void applyPart();

    std::unique_ptr<HalconCpp::HWindow>        m_pWindow;
    std::unique_ptr<HalconCpp::HDrawingObject> m_pDrawing;
    abi::FramePtr                              m_pFrame;
    std::shared_ptr<const vision::DisplayPack> m_pDisplay;
    ViewRect                                   m_part;
    QString                                    m_strNodeFilter;
    QString                                    m_strRoiShape;
    QPoint                                     m_ptDragFrom;
    // 20260904 ZJH 实现笔记（Task 2 自查发现，Step 2.10 原文只给了 m_ptDragFrom 一个点）：panRect 是相对位移
    // 语义（每次调用把 m_part 挪一个 delta，不是挪到绝对位置），mouseMoveEvent 要拿它算「这一小步」的增量并把
    // m_ptDragFrom 逐帧更新为当前位置，否则要么拖拽方向错乱要么位移越叠越多；但这样一来松手时 m_ptDragFrom 已经
    // 紧挨着松手位置了（鼠标连续移动，不会瞬移），拿它判「位移 < 3 像素 = 点击」会把每一次拖拽的收尾都误判成
    // 点击。两个用途天然冲突，必须分两个字段记：m_ptDragFrom 逐帧更新供算增量，m_ptPressPos 按下时钉住不动，
    // 只给 mouseReleaseEvent 判点击/拖拽用（报告里详细写了这处偏离）
    QPoint                                     m_ptPressPos;
    int                                        m_nImgW = 0, m_nImgH = 0;
    bool                                       m_bFrozen = false;
    bool                                       m_bDragging = false;
    bool                                       m_bRoiEditing = false;
    bool                                       m_bPartValid = false;
};

}
