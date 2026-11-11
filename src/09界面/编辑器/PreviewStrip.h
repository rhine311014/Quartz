#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 4）：流程编辑器中列下半的预览条——第二个 HalconView（与运行画面那个
// 是各自独立的实例，互不影响）+ 确定/取消（ROI 编辑期才现身）+ 冻结 + 当前节点的检查项摘要。本类拥有并
// 直接管理自己的 HalconView 子部件（view() 只是把指针借给 FlowEditController 做 ROI 编辑与训练取当前帧用），
// 不认识 Solution/FlowCanvasModel——摘要行只从 RecordView::pDisplay 里已经打包好的 CheckItem 取，不反查内核
#include "CheckItem.h"   // 20260926 ZJH P3 复查 R13：m_vecLastItems
#include "RecordView.h"
#include <QString>
#include <QVariantMap>   // 20260930 ZJH 方案 G：数值框的 ROI
#include <QVector>   // 20260930 ZJH 框选工具的区域表
#include <QWidget>

class QDoubleSpinBox;   // 20260930 ZJH 方案 G：数值框
class QMenu;            // 20260930 ZJH 方案 G：ROI 按钮的 ▾ 表
class QToolButton;      // 20260930 ZJH 方案 G：ROI 按钮（主体 + ▾）
class QLabel;           // 20261031 ZJH 前置声明：标题、读数、信息等文字
class QPushButton;      // 20261031 ZJH 前置声明：各个按钮
class QComboBox;        // 20261031 ZJH 前置声明：形状与输出图下拉
class QSpinBox;         // 20261031 ZJH 前置声明：顶点数与画笔直径框
class QButtonGroup;     // 20261031 ZJH 前置声明：底图、输入、输出三键互斥组

namespace quartz::ui {

class HalconView;   // 20261031 ZJH 前置声明：本类拥有的图像视图
class ElidedChip;   // 20260925 ZJH 摘要行（会让路的标签）
class ProfileChart;   // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线
class CaliperWaveChart;   // 20261103 ZJH 卡尺波形图

// 20261031 ZJH 预览条：一个图像视图加标题行工具、区域编辑条与检查项摘要
class PreviewStrip : public QWidget {
    Q_OBJECT
public:
    explicit PreviewStrip(QWidget* pParent = nullptr);  // 20261031 ZJH 建标题行、图像视图、区域编辑条与摘要行，并接好按钮信号

    // 20260907 ZJH SM Task 7：区域编辑条的三态——Hidden 缺省不占高度；Edit 供 Task 8 的掩模/负区域编辑会话
    // 全部控件现身；Inspect 供 Task 9「检视」模式只看标题+信息、按钮收敛成一个「关闭」
    enum class RegionBarMode { Hidden, Edit, Inspect };

    HalconView* view();   // 供 FlowEditController 做 ROI 编辑（beginRoiEdit/endRoiEdit/roiEditing）与训练（currentFrame）

    // 20260907 ZJH 顺序要求（简报原文）：内部先 setNodeFilter(strNode) 再 showRecord(v)——HalconView::showRecord
    // 画叠加时按"当前过滤条件"取舍图元，过滤条件必须先于这一帧画面到达，顺序反了会看见上一个节点的过滤结果。
    // 顶部标题「预览 · <节点>」与底部检查项摘要同步跟着这次调用刷新
    void showRecord(const RecordView& v, const QString& strNode);
    // 20260926 ZJH P3 复查 R12：只换「这是哪个节点的预览」——标题与叠加过滤，画面不动。本地结果态下换选节点时用：
    // 那时 onFlushed 整条早退、再没有 showRecord，标题与过滤会一直停在试跑那一刻的节点上，而切换器已经按新选中
    // 节点出选项——「输入」图上画的却是另一个节点的叠加
    void setNode(const QString& strNode);
    // 20261102 ZJH 钉图 P2：只换叠加与摘要——标题、节点过滤、显示包、检查项摘要按这条记录换，底图与冻结不动（HalconView::setDisplayPack）。
    // 框选 / 调手柄期间重算回来用：手底下的调机图不换、手柄不丢，抓到的边照样上屏
    void showOverlays(const RecordView& v, const QString& strNode);
    void setRoiButtonsVisible(bool bVisible);   // 确定/取消：只在 ROI 编辑期可见，缺省隐藏
    void setFrozen(bool bFrozen);               // 20260916 ZJH 「冻结」按钮已删（用户指令）：只转发到 view，供 ROI 编辑期与本地试跑结果态用
    bool frozen() const;                        // 20261031 ZJH 视图此刻是否冻住
    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：冻结键的可用性。为什么需要这个方法——本类的冻结键是
    // 也拦不住它换帧；而 FlowEditController 在 ROI 编辑期必须堵死这个入口，否则用户能在 ROI 手柄底下把底图换成
    // 下一帧，画好的框落在另一张图上。原先 FlowEditController 靠 findChildren + isCheckable 从外面摸这个按钮，
    // 那是绕过公开接口的脆弱做法（本类内部一改结构就静默失效），改成正式方法

    // 20260907 ZJH SM Task 7：区域编辑条对外接口，Task 8/9 消费。setRegionBarMode 切三态并按模式收放控件与
    // 「取消/关闭」文案；setRegionInfo 只改右侧信息文本；regionShape/regionVertexCount 读当前形状选择与顶点数
    void setRegionBarMode(RegionBarMode mode, const QString& strTitle);
    void setRegionInfo(const QString& strText);  // 20261031 ZJH 只改区域编辑条右侧的信息文字
    QString regionShape() const;          // "rect1" / "rect2" / "circle" / "polygon"
    int     regionVertexCount() const;    // polygon 的顶点数：4 / 6 / 8 / 12
    // 20260921 ZJH 自由路径的**画笔直径**（px，缺省 30）。用户 09-21：「像画笔一样直接画，
    // 可以调整画笔大小，默认 30PX」。对标创科掩模编辑组里那个「画笔大小」
    int     regionBrushSize() const;

    // 20260925 ZJH B5（阿丘 txcz.png / gdlt.png）：预览切「底图 / 输入 / 输出」。只换画面上那张（HalconView 的显示替身），
    // 工作图、训练、ROI 一概不动。**缺省整组隐藏**：只有宿主调了 setImageViews 且真有可切的图才出现
    // （流程编辑器那个预览条不调，永远看不到它）。
    // 20260930 ZJH 订正：上一句已过时——09-26 B5 后半起流程编辑器也调了（FlowEditController::applyImageView），
    // 只在本地结果态、且选中节点这一轮真有输入 / 输出图时出现；改版后这个预览条就是调机态中央上半的大图
    //   Base   —— 底图（工作图），带本节点叠加：现状行为
    //   Input  —— 本节点真正读的那张（参数 imageFrom 指的键；一串键取第一个），带本节点叠加
    //   Output —— 本节点这一轮写出的图，不画叠加；多张时旁边出一个下拉选哪张
    enum class ImageView { Base, Input, Output };
    // strInputName 空 = 本节点读的就是底图（或这一轮没这张），不出「输入」；lstOutputs = 输出图的中文名，空 = 不出「输出」。
    // 两者都空时整组隐藏。本函数只摆选项，不改选中项——选中哪个由宿主随后调 setImageView 定
    void setImageViews(const QString& strInputName, const QStringList& lstOutputs);
    void setImageView(ImageView view, int nOutput);   // 程序化选中（不发 imageViewChosen），标题后缀跟着改
    void setImageViewsEnabled(bool bEnabled);         // 图上编辑会话期间置灰（画面归会话）

    // 20260930 ZJH **框选工具**（用户 09-30：「在我红色标注的地方像猫头鹰一样增加框选功能」；方案 G 按猫头鹰的图像窗改）。
    // 并在标题行里，照猫头鹰排成「− 百分比 + 适应 ｜ ▢ ROI ▾ ｜ 完成 取消」：
    //   · 缩放：− / + 走一档（同滚轮），百分比跟着视图报；「适应」= 双击图像
    //   · ROI 按钮：点主体 = 按缺省那个区域参数开始画框；点 ▾ = 列出这个节点能框的区域与形状（形状匹配：搜索区域 / 模型区域；
    //     斑点：矩形 / 旋转矩形 / 圆），选哪个就画哪个
    //   · 画框 / 调手柄的时候，像素读数那一格换成这个框的数值（矩形 X / Y / 宽 / 高……），可以直接改；
    //     右边出「完成」（改动已随手生效）与「取消」（退回开始框之前）
    // **只有调机态主界面那份预览条启用它**（FlowEditController）；模板设置窗口那份从不调 setRoiBarEnabled，标题行照旧
    struct RoiTool {
        QString strKey;             // Roi 参数键：选它 = 在图上框这个参数
        QString strLabel;           // 菜单上的名字（参数的中文名）
        QString strShape;           // rect1 / rect2 / circle / ellipse / annulus / polygon（决定形状符号与画法）
        bool    bActive = true;     // 假 = 同组的另一种形状（此刻没在用，选它会先把形状切过去再框）
    };
    void setRoiBarEnabled(bool bEnabled);               // 真 = 标题行出缩放与 ROI 工具（常驻）
    void setRoiTools(const QVector<RoiTool>& vecTools);  // 换一组可框的区域（换节点 / 参数变了时宿主重给）；空 = ROI 按钮置灰
    void setRoiToolEditing(const QString& strKey);      // 正在框哪个：ROI 按钮按下、完成 / 取消出现；空串 = 没在框
    QStringList roiToolKeys() const;                    // 20261011 ZJH Q2c-T10 用例：此刻这组可框区域的键
    // 20260930 ZJH 暂时锁住 ROI 按钮（掩模 / 负区域会话占着大图时）。只灰这一颗、提示写原因，缩放那组照常可用、
    // 版面不动（整条收起会让图像区跳一下）。strWhy 在锁住时当按钮提示；解锁传空串
    void setRoiToolsLocked(bool bLocked, const QString& strWhy);
    // 数值框：显示这个框的几个数（roiFields 那一套）。形状变了才重建框；用户改完一个数发 roiFieldsEdited
    void setRoiFields(const QString& strShape, const QVariantMap& roi);
    void clearRoiFields();                              // 收起数值框，像素读数回来

    // 20261012 ZJH Q5 easyTouch：「取样」开关与「调优」按钮（ROI 按钮右边；只有启用了框选工具的那份预览条才露，见 setRoiBarEnabled）。
    // bAvailable 假 = 两颗都灰、提示写 strWhy（工具不支持取样、正在编辑掩模……）；bActive = 取样开着（按钮按下）
    // 20261021 ZJH Q16b：bTunable 假 = 「调优」单独灰（斑点 / 读码 / OCR 能取样、没有一键调优，取舍 B-c）；strTouchTip 非空 = 取样按钮按工具写的提示
    //（斑点的 Ctrl 是放宽）。两个参数有缺省，老调用方不变
    // 20261103 ZJH strTuneWhy 非空 = 「调优」灰着时说这句（如自动找边的卡尺不用调阈值），空 = 照旧说「这个工具没有一键调优」
    void setTouchState(bool bAvailable, bool bActive, const QString& strWhy, bool bTunable = true, const QString& strTouchTip = QString(),
                       const QString& strTuneWhy = QString());
    bool touchButtonEnabled() const;   // 用例读
    bool touchButtonChecked() const;   // 用例读
    bool tuneButtonEnabled() const;    // 用例读
    QString touchButtonTip() const;    // 用例读
    QString tuneButtonTip() const;     // 20261103 ZJH 用例读：调优按钮的提示（灰着时是原因）
    void clickTouchButton();           // 用例按（与用户点同一条路）
    void clickTuneButton();            // 用例按
    // 20261021 ZJH Q17 交测后用户 21:31：装配节点工作区用不着图上编辑——藏掉 ROI、取样、调优（缩放留着）；假 = 照常
    void setEditToolsHidden(bool bHidden);
    bool editToolsShown() const;       // 20261021 ZJH 用例看：三颗都露着（不管灰不灰）

    // 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：**调机图条**（标题行下面一行）——
    // 芯片「调机图：<文件名>」（相机帧「调机图：<相机> <时刻>」，悬停看全路径）+「‹ 上一张」「下一张 ›」「从文件打开…」「用最新一帧」。
    // 只换图：点了发信号，钉哪张、写不写进配方、跑不跑由宿主（FlowEditController）定。**只有调机态主界面那份预览条启用它**；
    // 模板设置窗口那份从不调 setSetupBarEnabled，版面一个像素都不变
    struct SetupBarState {
        QString strChip;              // 20261102 ZJH 芯片上的字（「调机图：…」/「没有调机图：…」）
        QString strTip;               // 20261102 ZJH 芯片悬停（全路径 / 原因全文）
        bool    bProblem = false;     // 20261102 ZJH 有问题（没有调机图 / 记下的找不到）：芯片挂警示图标
        bool    bCanStep = false;     // 20261102 ZJH 「上一张 / 下一张」能按（调机图来自盘上某个文件夹里的图）
        QString strStepTip;           // 20261102 ZJH 翻图键的悬停（灰着时说为什么）
        bool    bCanOpen = false;     // 20261102 ZJH 「从文件打开…」能按
        bool    bCanLatest = false;   // 20261102 ZJH 「用最新一帧」能按（产线 / 相机在出图）
        QString strLatestTip;         // 20261102 ZJH 它的悬停（灰着时说为什么）
    };
    void setSetupBarEnabled(bool bEnabled);               // 20261102 ZJH 真 = 调机图条露面（常驻）
    void setSetupBarState(const SetupBarState& state);    // 20261102 ZJH 摆芯片与四颗按钮
    QString setupChipText() const;                        // 20261102 ZJH 用例读：芯片全文
    QString setupChipTip() const;                         // 20261102 ZJH 用例读：芯片悬停
    // 20261111 ZJH S4b（节点设置窗口退役第四段：顶栏「看第几个」搬进调机图条）：选中的工具在逐个检测区里、最近一次试跑有实例时，调机图条上露出「看第几个」下拉。
    // lstLabels = 各个的选项文字（instanceChoiceLabels 拼：「看 #3 · NG」「看 2 号穴」）、nCurrent = 选中第几个（0 起）；空表 = 收起。程序化设值不发 instanceChosen；
    // 用户在下拉里选了一项才发（activated），宿主据此只重跑那一个
    void setInstanceChoices(const QStringList& lstLabels, int nCurrent);
    QComboBox* instancePick() const { return m_pInstPick; }   // 20261111 ZJH S4b 用例读：下拉本体（露没露、选项、选中项；用例设选中项再发 activated = 与用户选同一条路）
    bool setupBarShown() const;                          // 20261102 ZJH 用例读：条露着

    // 20261102 ZJH 钉图 P4b（用户 11-02「我的曲线图你怎么搞没了」）：大图正下方的**幅值曲线**（ProfileChart：灰度剖面 + 全部边候选 + 可拖阈值线，
    // 原来只在节点设置窗口里）。缺省收着；宿主 showProfile 喂一轮的数据才露，hideProfile 收起。拖阈值线松手发 profileThresholdChanged，
    // 写不写、跑不跑由宿主定。只有调机态主界面那份预览条调它；节点设置窗口有自己那一张，不调
    void showProfile(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos, const QVector<double>& vecEdgeAmp,
                     int nProfileLen, double dThreshold, int nInst, bool bCavity);
    void hideProfile();                                   // 20261102 ZJH 收起曲线（清数据）
    ProfileChart* profileChart() const { return m_pProfile; }   // 20261102 ZJH 用例读
    // 20261103 ZJH 用户 11-03「这个曲线图不友好，不像 visionpro」：卡尺换成照 DEMO 的波形图（CaliperWaveChart）——与幅值曲线同一个位置，
    // 露一个收另一个；单击峰发 waveClicked（宿主锁边），阈值档拖阈值线发 profileThresholdChanged（同幅值曲线）
    void showWave(const QVariantMap& mapWave, const QString& strNote);
    void hideWave();                                         // 20261103 ZJH 收起波形图（清数据）
    CaliperWaveChart* waveChart() const { return m_pWave; }  // 20261103 ZJH 用例读
    // 20261104 ZJH P3c（设计 §4 P3「卡尺：CaliperWaveChart 占图区下方约三分之一高」）：检测排法——波形露着时与大图按 1:2 分高（波形不低于 200、大图不低于 160）；
    // 缺省关 = 旧样子（波形按自己的建议高、大图吃剩下的；装配节点工作区、节点设置窗口照旧）。波形藏着时大图照旧吃满，不受它影响
    void setWaveShare(bool bOn);
    bool waveShare() const { return m_bWaveShare; }           // 20261104 ZJH 用例读：此刻按不按 1:2 分

signals:
    void roiToolClicked(const QString& strKey);   // 20260930 ZJH 选了某个区域参数（宿主据此进入画框）
    void roiFieldsEdited(const QVariantMap& roi);  // 20260930 ZJH 用户在数值框里改了数（已换成 ROI；坏值不发）
    void roiAccept();               // 「确定」按钮：直接转发，不自己调 endRoiEdit——由 FlowEditController 统一收尾（同 S1-b）
    void roiCancel();               // 「取消」按钮：同上
    void touchToggled(bool bOn);    // 20261012 ZJH Q5：点了「取样」（真开没开由宿主随后 setTouchState 摆正）
    void tuneClicked();             // 20261012 ZJH Q5：点了「调优」
    void setupStepRequested(int nDelta);   // 20261102 ZJH 钉图 P1：点了「‹ 上一张」（−1）/「下一张 ›」（+1）
    void setupOpenRequested();             // 20261102 ZJH 钉图 P1：点了「从文件打开…」
    void setupLatestRequested();           // 20261102 ZJH 钉图 P1：点了「用最新一帧」
    void instanceChosen(int nInst);        // 20261111 ZJH S4b：用户在「看第几个」里选了一项（0 起；程序化设值不发）
    void profileThresholdChanged(double dThreshold);   // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线上拖阈值线松手（正数）
    void waveClicked(double dT);                       // 20261103 ZJH 卡尺波形图上单击（吸附到峰）：线上位置

    // 20260907 ZJH SM Task 7：区域编辑条六个动作按钮的转发信号，Task 8 的编辑会话据此驱动 Halcon 交互式绘制
    void regionNewShape();   // 「新图形」：开始画一个新的候选图形
    void regionAdd();        // 「加入」：把当前候选图形并入区域
    // 20260919 ZJH 用户 09-19 点名看创科：创科的屏蔽编辑有「恢复」笔、奥普特有「擦除屏蔽」。
    // 与「加入」同一套节拍——先「新图形」画一个，再点这颗而不是「加入」
    void regionErase();      // 「擦除」：把当前候选图形从区域里减掉
    void regionUndo();       // 「撤销」：撤销上一次加入/擦除
    // 20260919 ZJH 「还原」：丢掉这一轮画的所有笔，保留盘上原有的那份（创科「恢复」/奥普特「还原」）。
    // 与「清空」是两件事：清空连盘上那份一起清
    void regionRestore();
    void regionClear();      // 「清空」：清空已加入的全部图形（含盘上原有那份）
    void regionFinish();     // 「完成」：结束编辑会话并提交
    void regionCancel();     // 「取消」（Edit）/「关闭」（Inspect）：结束编辑会话不提交
    // 20260925 ZJH B5：用户点了「底图 / 输入 / 输出」或换了输出下拉。程序化 setImageView 不发
    void imageViewChosen(quartz::ui::PreviewStrip::ImageView view, int nOutput);

private:
    void refreshTitle();   // 按 m_strNode 刷新顶部「预览 · <节点>」标签；节点名为空时只显示「预览」
    void refreshSummary();  // 20260926 ZJH P3 复查 R13：按 m_strNode 从最近一次记录的检查项里筛出摘要（showRecord 与 setNode 共用）
    void emitImageViewChosen();   // 20260925 ZJH B5：按当前按钮与下拉发 imageViewChosen，并刷新标题
    // 20261012 ZJH Q5 评审 B-11：标题行让位。框选期间（数值框或完成 / 取消露着）切换器（框选期间本来灰着、画面固定底图）与取样 / 调优
    // （框选期间用不了）藏起来，收尾按「有没有可切的图」摆回——两样同时露，检测工位调机态的中央会被撑过 1600、无边框全屏的主窗口不缩回
    void fitTitleRow();     // 按此刻挤不挤摆这三样
    void compactTitleButtons();   // 20261012 ZJH Q5 评审 B-11：切换键、缩放键、完成 / 取消按字宽给最小宽度（构造时一次）
    void yieldTitleRow();   // 只藏：露数值框 / 完成取消之前先调（先藏后露，先露后藏那一下就会把窗口撑宽）
    void invalidateTitleRow();   // 20261012 ZJH Q5 评审 B-11：内层两组（框选工具、切换器）露藏之后当场作废外层的尺寸缓存
    ImageView currentImageView() const;   // 20260925 ZJH B5：三颗按钮里此刻选中的是哪个

    ElidedChip*  m_pTitle     = nullptr;   // 20260930 ZJH 标题行也改会让路的 chip：每轮都变的长标题不许撑宽调机态中央列
    QPushButton* m_pBtnAccept = nullptr;   // 20261031 ZJH ROI 编辑期的「确定」
    QPushButton* m_pBtnCancel = nullptr;   // 20261031 ZJH ROI 编辑期的「取消」
    HalconView*  m_pView      = nullptr;   // 20261031 ZJH 本类拥有的图像视图
    QLabel*      m_pReadout   = nullptr;   // 20260925 ZJH B1：顶行右侧常驻的像素读数（HalconView::cursorReadout）
    // 「名 实测 判定 · 名 实测 判定 · …」，该节点无检查项时显示「—」。
    // 20260925 ZJH 改用会让路的 ElidedChip：普通 QLabel 的最小宽度就是整句话的宽度，检查项一多（aa_corner 那条 AA 区圆角流程
    // 十来项），调机态底带里这一句把主窗口撑到 2282 px、比屏幕还宽（记忆 qt-fullscreen-window-outgrows-screen 同一机制）
    ElidedChip*  m_pSummary   = nullptr;
    ProfileChart* m_pProfile  = nullptr;   // 20261102 ZJH 钉图 P4b：大图正下方的幅值曲线（缺省收着）
    CaliperWaveChart* m_pWave = nullptr;   // 20261103 ZJH 卡尺波形图（同一位置，缺省收着）
    bool m_bWaveShare = false;             // 20261104 ZJH P3c：波形与大图按 1:2 分高（检测排法开）
    QString      m_strNode;                // 最近一次 showRecord 的节点名，供 refreshTitle 复用
    QVector<abi::CheckItem> m_vecLastItems;   // 20260926 ZJH P3 复查 R13：最近一次记录的全部检查项——换节点时摘要要按新节点重筛

    // 20260925 ZJH B5：「底图 | 输入 | 输出」切换器（标题行，缺省隐藏）
    QWidget*      m_pViewBar     = nullptr;   // 整组的容器：没有可切的图时整组隐藏
    bool          m_bViewBarWanted = false;   // 20261012 ZJH Q5 评审 B-11：有可切的图（框选期间藏着时记着，收尾按它摆回）
    QButtonGroup* m_pViewGroup   = nullptr;   // 三颗按钮互斥
    QPushButton*  m_pBtnViewBase   = nullptr;  // 20261031 ZJH 「底图」
    QPushButton*  m_pBtnViewInput  = nullptr;  // 20261031 ZJH 「输入」
    QPushButton*  m_pBtnViewOutput = nullptr;  // 20261031 ZJH 「输出」
    QComboBox*    m_pOutputBox   = nullptr;   // 输出图多于一张时才出现，选哪张
    QString       m_strInputName;             // 「输入」那张的键名，标题后缀用

    // 20260930 ZJH 框选工具（标题行里，见 setRoiBarEnabled）
    QWidget*      m_pRoiTools      = nullptr;   // 缩放 + ROI 按钮 + 完成 / 取消 的容器（宿主启用后常驻）
    QPushButton*  m_pBtnZoomOut    = nullptr;   // 「−」缩小一档
    QLabel*       m_pZoomLabel     = nullptr;   // 当前倍率百分比
    QPushButton*  m_pBtnZoomIn     = nullptr;   // 「+」放大一档
    QPushButton*  m_pBtnRoiFit     = nullptr;   // 「适应」：整幅图放回视野正中
    QToolButton*  m_pBtnRoi        = nullptr;   // ROI 按钮：主体 = 画缺省那个；▾ = 选画哪个
    QMenu*        m_pRoiMenu       = nullptr;   // ▾ 弹出的那张表（setRoiTools 重建）
    QPushButton*  m_pBtnRoiAccept  = nullptr;   // 「完成」（启用框选工具时代替标题行那颗「确定」）
    QPushButton*  m_pBtnRoiCancel  = nullptr;   // 「取消」
    QToolButton*  m_pBtnTouch      = nullptr;   // 20261012 ZJH Q5「取样」开关（QToolButton：Fusion 下 QPushButton 有 80 px 下限，标题行放不下）
    QToolButton*  m_pBtnTune       = nullptr;   // 20261012 ZJH Q5「调优」（一键调优）
    bool          m_bEditToolsHidden = false;   // 20261021 ZJH Q17：装配节点工作区藏掉 ROI / 取样 / 调优
    QWidget*      m_pRoiNums       = nullptr;   // 数值框的容器（框的时候顶替像素读数）
    QVector<QLabel*>         m_vecRoiNumLabels;   // 数值框前的短名
    QVector<QDoubleSpinBox*> m_vecRoiNumSpins;    // 数值框
    QString       m_strRoiNumShape;             // 数值框此刻按哪个形状摆的（形状变了才重建）
    QVector<RoiTool>      m_vecRoiTools;        // 当前这组可框的区域
    QString       m_strRoiDefaultKey;           // 点 ROI 按钮主体时画哪个（在用的第一个）
    QString       m_strRoiEditingKey;           // 正在框的那个参数键；空 = 没在框
    bool          m_bRoiBarEnabled = false;     // 宿主启用过框选工具（确定 / 取消改由框选工具出）
    bool          m_bRoiToolsLocked = false;    // 20260930 ZJH ROI 按钮被宿主暂时锁住（掩模会话中）
    QString       m_strRoiLockWhy;              // 20260930 ZJH 锁住的原因（按钮提示）
    void          refreshRoiButton();           // 按「正在框谁 / 有没有可框的」刷新 ROI 按钮的字、勾与可用

    // 20261102 ZJH 钉图 P1：调机图条（见 setSetupBarEnabled）
    QWidget*     m_pSetupBar      = nullptr;   // 20261102 ZJH 整条（缺省隐藏）
    ElidedChip*  m_pSetupChip     = nullptr;   // 20261102 ZJH 「调机图：…」芯片（会让路：长文件名不撑宽中央列）
    QToolButton* m_pBtnSetupPrev  = nullptr;   // 20261102 ZJH 「‹ 上一张」
    QToolButton* m_pBtnSetupNext  = nullptr;   // 20261102 ZJH 「下一张 ›」
    QToolButton* m_pBtnSetupOpen  = nullptr;   // 20261102 ZJH 「从文件打开…」
    QToolButton* m_pBtnSetupLatest = nullptr;  // 20261102 ZJH 「用最新一帧」
    QComboBox*   m_pInstPick      = nullptr;   // 20261111 ZJH S4b：「看第几个」下拉（缺省收起；选中的工具在逐个检测区里且有实例时才露）

    QWidget*     m_pRegionBar    = nullptr;   // 20260907 ZJH 区域编辑条：掩模/负区域会话与检视共用，缺省隐藏
    QLabel*      m_pRegionTitle  = nullptr;   // 20261031 ZJH 区域编辑条的标题
    QComboBox*   m_pShapeBox     = nullptr;   // 20261031 ZJH 形状下拉
    QSpinBox*    m_pVertexBox    = nullptr;   // 只在 polygon 时可见（裁定 R6）
    QSpinBox*    m_pBrushBox  = nullptr;   // 20260921 ZJH 自由路径的画笔直径
    QPushButton* m_pBtnNewShape  = nullptr;   // 20261031 ZJH 「新图形」
    QPushButton* m_pBtnAdd       = nullptr;   // 20261031 ZJH 「加入」
    QPushButton* m_pBtnErase     = nullptr;   // 20260919 ZJH 擦除一笔
    QPushButton* m_pBtnUndo      = nullptr;   // 20261031 ZJH 「撤销」
    QPushButton* m_pBtnRestore   = nullptr;   // 20260919 ZJH 还原成刚进来的样子
    QPushButton* m_pBtnClear     = nullptr;   // 20261031 ZJH 「清空」
    QPushButton* m_pBtnFinish    = nullptr;      // 20261031 ZJH 「完成」
    QPushButton* m_pBtnRegionCancel = nullptr;   // Edit 模式文案「取消」，Inspect 模式「关闭」
    QLabel*      m_pRegionInfo   = nullptr;      // 20261031 ZJH 区域编辑条右侧的信息文字
};

}
