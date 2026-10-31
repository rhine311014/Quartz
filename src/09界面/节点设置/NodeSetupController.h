#pragma once
// 20260909 ZJH U1-d Task 4（设计 §5.2）：节点设置控制器——把原本长在 FlowEditController 里的四条链整段搬过来：
//   ① 形状匹配训练链（写参考图 + refImage/trainRequest 两次 setParam）
//   ② 掩模/负区域编辑会话（静态底图 + 交互式绘制 + 累计区域写 .hobj + setParam + 重训计数）
//   ③ 检视模式（在参考图上叠显已训练模型的轮廓/原点/掩模/负区域，只读）
//   ④ ROI 在图编辑（PropertyPanel 的「在图上编辑」→ drawing object → 按发起时钉住的三元组提交）
//
// 为什么要抽出来：Task 5 的独立节点设置窗口要复用**同一份**逻辑。四条链里全是"半成功""成对还原""钉住发起
// 目标"这类踩过坑才写对的细节（见各方法内注释里点名的 Ruling / 终审条目），在两个窗口各写一份必然分叉。
//
// 分层：本类是 QObject 但不是部件，对画面的一切要求都经 ISetupView（编辑器给 PreviewStrip 的薄适配器，
// 单元测试给假视图）。对**宿主窗口**才有的能力（锁画布选中、禁工位下拉、把预览拉高、把 ROI 提交打到属性
// 面板、往提示区写字）走三个 std::function 钩子，宿主没有对应能力就传空。
//
// 20260909 ZJH QMessageBox 留在本类（父窗口一律传 nullptr）：那些弹框的文案与"哪一步失败了"绑得极死，
// 搬到宿主就得把每一种失败原因再定义一遍枚举往上抛，得不偿失。父窗口传 nullptr = 作为顶层窗口摆到最前面，
// 与 FlowEditController::noticeRebuildPending 在窗口不可见时的既有做法同款
#include "ISetupView.h"
#include "RegionEditSession.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <functional>

// 20260909 ZJH 修复轮 1（I2）：只前向声明，不 include 任何部件头——本类要能编进"只有 QCoreApplication"的
// 单元测试进程，`QWidget*` 作为不完整类型在函数指针/std::function 的签名里是合法的（.cpp 里才真正用它）
class QWidget;

namespace quartz::ui {

// 20261031 ZJH 节点设置控制器：训练、区域会话、ROI 在图编辑三条链，画面只经 ISetupView
class NodeSetupController : public QObject {
    Q_OBJECT
public:
    // 20260909 ZJH 锁/解宿主界面。真 = 进入图上编辑（编辑器：锁画布选中、禁工位下拉、把预览拉到一半高），
    // 假 = 逆操作。为什么把三件事压成一个布尔而不是三个钩子——它们在原 enterRoiUi/finishRoiUi 里本就是
    // 成对出现、从不单独调用的一组；压成一个，宿主那边"进入做了什么、收尾就还什么"一眼对得上。可空
    using LockUiFn   = std::function<void(bool bLock)>;
    // 20260909 ZJH ROI 提交。绑 PropertyPanel::applyRoi，保持设计 §6.2「提交只有一条路」——钳制、拒绝提示、
    // 摘要回显、paramCommitted 全在那条线上，本类不另开写通路。
    // 20260909 ZJH 与简报签名的偏差（有意）：多带 strStation/strNode 两个参数。原 FlowEditController::onRoiEdited 在
    // 调 applyRoi 之前会比对"面板此刻指着的节点"与"发起编辑时钉住的节点"，不一致就先把面板指回去再提交
    // （终审 C3(a)：同名键 measureRoi 会让"提交到当前选中节点"既通过校验又写错节点，是不报错的配方损坏）。
    // 面板指着谁只有宿主知道，所以把钉住的工位/节点交给宿主，那段比对与回指原样留在宿主的钩子里
    using ApplyRoiFn = std::function<void(const QString& strStation, const QString& strNode,
                                          const QString& strKey, const QVariantMap& roi)>;
    using HintFn     = std::function<void(const QString& strText, bool bError)>;   // 绑 EditorToolBar::setHint
    // 20260909 ZJH 修复轮 1（I2）：弹框的父窗口从哪来。本类里九处 QMessageBox 原来一律传 nullptr = 顶层窗口，
    // 在双屏机器上会跑到另一块屏、任务栏多出一项、还可能被别的窗口压在后面——用户看不见却又被模态挡住，
    // 现象与"卡死"无异。宿主传一个"此刻该给谁当子窗口"的取值器（编辑器给 `isVisible() ? this : nullptr`：
    // 窗口正在隐去时拿它当父，弹框会跟着一起被藏起来，那一路仍要退回顶层，同
    // FlowEditController::noticeRebuildPending 的既有处理）。取值器而不是裸指针：可见性是随时会变的运行期事实，
    // 存一个快照必然过期
    using ParentWidgetFn = std::function<QWidget*()>;

    // 20261031 ZJH 构造：方案与注册表按引用借用，视图由宿主提供
    NodeSetupController(vision::Solution& solution, const vision::ToolRegistry& registry,
                        ISetupView& view, QObject* pParent = nullptr);

    // 20261031 ZJH 设宿主的三个钩子，各自可空
    void setHooks(LockUiFn fnLock, ApplyRoiFn fnApplyRoi, HintFn fnHint);
    // 20260909 ZJH 修复轮 1（I2）：单独一个 setter 而不是给 setHooks 加第四参——三个钩子是"控制器要宿主
    // 替它做的事"，弹框父窗口是"宿主的身份"，两类东西分开设，宿主不需要弹框归属时也不必写一个空的占位实参。
    // 不设 = 保持原行为（父窗口 nullptr，顶层窗口），单元测试与无宿主场景照常
    void setParentWidgetFn(ParentWidgetFn fn);
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M3：写闸——训练、框选提交、掩模 / 负区域会话动手之前问宿主这个键能不能写（strKey：训练 = "train"、
    // 框选 = 区域参数键、区域会话 = 它写的文件键）。交回非空 = 不能写的原因（提示区红字、什么都不写）。模板设置窗口对按品种的 BV 节点装它：
    // 那里没有 R-119 取图变换、也不知道缓冲属于哪个品种的哪一份，按品种的模板只在主界面「BV 模板」条上改。不设 = 一律放行（编辑器）
    using WriteGuardFn = std::function<QString(const QString& strStation, const QString& strNode, const QString& strKey)>;
    void setWriteGuard(WriteGuardFn fn) { m_fnWriteGuard = std::move(fn); }  // 20261031 ZJH 存下写闸，空表示一律放行
    // 20260909 ZJH 当前作用的工位/节点（编辑器：属性面板此刻显示的那个）。会话进行中换目标会先把进行中的
    // 一切取消（cancelAll）——否则会话按旧节点收尾、界面却已经指着新节点，两边说的不是同一件事
    void setTarget(const QString& strStation, const QString& strNode);
    QString targetStation() const { return m_strTargetStation; }  // 20261031 ZJH 当前作用的工位
    QString targetNode() const { return m_strTargetNode; }        // 20261031 ZJH 当前作用的节点

    // 20260909 ZJH 「有图上交互正在进行」：区域会话 / 检视 / ROI 编辑任一为真。宿主据此挡住会抢同一个
    // drawing object 或静态底图的动作，以及判断"画面此刻不该被换"
    bool sessionActive() const;
    // 20260909 ZJH 只问"区域会话或检视"，不含普通 ROI 编辑。原 FlowEditController::onPropButton 的两道重入闸判的
    // 正是这个更窄的条件——「训练」在普通 ROI 编辑期是**允许**的（训练只读工作图，不碰 drawing object），
    // 用 sessionActive() 会把它一并挡掉，那是行为改变
    // 20260920 ZJH 原名 regionOrInspectActive；「检视」已删（见 ShapeMatchParams.cpp），只剩区域会话这一半
    bool regionSessionActive() const { return m_session.active(); }

    // ---- 训练链 ----
    // 20261007 ZJH P2-5a 复审 Minor 5：pUnchanged（可空）——按品种的 BV 粗定位节点这次训练的输入没变（内容命名下同一张图得同一个文件名、refImage 没变）。
    // 这时不白递增一次就完：递增一次 trainRequest，节点只让 editSlot 记的那一份「上次训练失败」的缓存作废重试（训好的模型不动，D-210），提示如实说没有重训
    bool trainCurrentNode(QString* pErr, QString* pRefPath, bool* pUnchanged = nullptr);
    // 20260917 ZJH 「画区域即训练」（用户 09-17）：trainCurrentNode 的前半段——把当前工作图写成 <recipes>/assets/<工位>/<节点>.ref.png
    // 并提交 refImage，**不**递增训练计数。模板类算子见到 refImage 变了会按"建模输入已改"自行重训（ShapeMatchTool::applyParams），
    // 紧接着提交的模型区域再训一次——两次都在工位线程，这里只负责把图存下来
    // 20260920 ZJH 多模板（用户 09-20）：当前正在编辑的是**哪一份**模板。
    // 参考图的文件名原本固定是 `assets/<工位>/<节点>.ref.png` —— 一个节点一个名。
    // 挂 N 份模板时，N 份会全存成同一个文件、资产主干名互撞（三份资产互相覆盖，
    // 且被 ShapeMatchParams::fromSet 的主干名唯一性校验当场拒掉）。
    // 设了名字之后文件名变成 `<节点>.<模板名>.ref.png`，各存各的。
    // **空串（缺省）时文件名一个字都不变**，单模板的老方案照旧读到同一张图
    void setCurrentTemplate(const QString& strName) { m_strCurTemplate = strName; }
    // 20261025 ZJH P2-b4a：这个节点（当前模板那一份）会被原地覆盖 / 删掉的资产文件——固定名的参考图、掩模、负区域的绝对路径
    //（撤销按字节写回它们；按品种的 BV 粗定位节点按内容命名、不覆盖：空表）
    QStringList inPlaceAssetFiles(const QString& strStation, const QString& strNode) const;
    // 20261025 ZJH P2-b4a 评审 3：这份资产（参考图 / 掩模 / 负区域）对应的形状匹配模型摘要 <主干>.ref.model.json——写回旧内容后要删掉它：
    // 摘要只算参数不算图像内容，新实例按路径与摘要会认下按新内容建的那份模型
    static QString modelCacheOf(const QString& strAssetPath);

    // 20261031 ZJH 把当前工作图存成参考图并登记 refImage，不递增训练计数
    bool saveWorkingImageAsReference(const QString& strStation, const QString& strNode, QString* pErr, QString* pRefPath);
    bool bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr);  // 20261031 ZJH 训练计数加一并提交，触发重建模型
    QString nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const;  // 20261031 ZJH 读节点某个参数的字符串值
    bool loadRefImage(const QString& strStation, const QString& strNode, HalconCpp::HImage* pOut, QString* pErr) const;  // 20261031 ZJH 读节点的参考图，失败原因写进 pErr

    // ---- 掩模/负区域编辑会话 ----
    bool beginRegionSession(RegionEditSession::Kind kind);
    void endRegionSession();  // 20261031 ZJH 结束区域会话并收回界面，本身不写盘

    // ---- 检视模式 ----

    // 20260909 ZJH 关窗 / 换节点前：进行中的一切取消并把界面收回去。三种态互斥，按"最外层的先收"的顺序判
    void cancelAll();
    // 20260930 ZJH 方案 G（调机态主界面「松手就生效」）：把一个框提交到给定的工位 / 节点 / 键，**不结束编辑**。
    // 走的就是「确定」那条提交路：模型区域先核参考图（画区域即训练），再交宿主的 ApplyRoiFn。空键 / 空框不写
    void commitRoi(const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi);

public slots:
    void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);   // 属性面板「在图上编辑」
    void onRoiEdited(const QVariantMap& roi);      // 视图「确定」：会话期=加入一笔，否则=按钉住的三元组提交
    void onRoiEditCancelled();                     // 视图「取消」/ beginRoiEdit 同步失败
    void onRegionNewShape();                       // 20261031 ZJH 编辑条「新图形」：按当前形状摆一个初始图形
    void onRegionAdd();  // 20261031 ZJH 编辑条「加入」：手上这一笔并进累计区域
    // 20260919 ZJH 用户 09-19 点名看创科：擦除一笔（创科「恢复」笔 / 奥普特「擦除屏蔽」）。
    // 与 onRegionAdd 共用一条路——都是 endRoiEdit(true) 同步触发 onRoiEdited 的会话分支，
    // 区别只在那一笔按哪个模式折进累计区域
    void onRegionErase();
    void onRegionRestore();   // 20260919 ZJH 丢掉这一轮的全部笔，保留盘上原有那份
    bool onRegionUndo();   // 20261025 ZJH P2-b4a：交回撤没撤成（一笔都没有 = 假；编辑器的 Ctrl+Z 按它说话）
    void onRegionClear();  // 20261031 ZJH 编辑条「清空」：连同载入的原有区域一起清成空白
    void onRegionFinish();    // 20261031 ZJH 编辑条「完成」：裁剪、写盘、登记并提交重训
    void onRegionCancel();    // 20261031 ZJH 编辑条「取消」：结束会话不保存

signals:
    // 20260909 ZJH 「图上交互开始/结束」。宿主据此禁启别的按钮；编辑器还靠它接上「解冻 = 退出本地结果态」
    // 那条出口（U1-d Task 3 修复轮 1 的 I3：本类收尾时经 setFrozen(false) 解冻，而 PreviewStrip::setFrozen
    // 内部用 QSignalBlocker 挡住了 freezeToggled，宿主收不到通知就会停在"界面显示未冻结、本地结果态还挂着"
    // 的假死状态）。发信号的时机排在 setFrozen 之后，宿主读 frozen() 拿到的才是收尾后的最终值
    void sessionStateChanged(bool bActive);
    // 20260909 ZJH 方案里的参数被本类改过了（训练两连击 / 区域会话完成），请宿主刷新属性面板——面板的
    // PropertyModel 不会自己感知外部对 Solution 的改动。原 FlowEditController 里这两处直接调 m_pProps->refresh()
    void paramsChanged();
    // 20260909 ZJH U1-e B 修复轮 1（I2）：区域会话「完成」**成功落盘并提交重训**那一刻额外发这一条。
    // 为什么不复用 paramsChanged：宿主收到它要做的事不一样——paramsChanged 只是"参数变了，重读一遍"，
    // 而这一条是"盘上的掩模/负区域换了、模型资产从此对不上参数了，请去把它重训出来"。训练链已经自己
    // 触发过一次本地运行，若把重训挂在 paramsChanged 上，训练那一路会跑两次。
    // strKindLabel = 「掩模」/「负区域」，供宿主拼提示（本类不认识宿主的提示行长什么样，只给事实）
    void regionSessionFinished(const QString& strKindLabel);

private:
    void refreshRegionOverlay();   // 按 m_session.tryAccumulated() 刷新视图的编辑区域叠加（算不出来只提示，不抛）
    void enterRoiUi();             // 冻结画面、亮出确定/取消、锁宿主界面、禁冻结键
    void finishRoiUi();            // 上面每一步的逆操作；beginRoiEdit 同步失败那条路径也会走到，必须幂等
    void unfreezeAfterRoi();       // 只解本流程加的那一次冻结（m_bRoiAutoFroze），用户自己按下的不替他解
    void hint(const QString& strText, bool bError);   // m_fnHint 的空指针守卫，四条链里到处要写提示区
    bool nodeHasReferenceImage(const QString& strStation, const QString& strNode) const;   // 20260917 ZJH 规格里有 refImage 的模板类节点（形状/灰度/形变匹配）
    QString templateFilePart() const;   // 20260930 ZJH 资产文件名里的模板名片段（".模板2"；单模板为空串）——参考图与掩模 / 负区域共用
    // 20261007 ZJH P2-5a 评审 M2：目标节点是按品种的 BV 粗定位——训练图 / 掩模按内容命名（<节点>.p<k>c<j>_<MD5 前 12>.ref.png），不原地覆盖、不递增训练计数
    bool bvContentNamed() const;
    // 20261007 ZJH P2-5a 评审 M2：按内容命名写一份资产：fnWrite 先写到同目录的临时文件，按文件内容的 MD5 前 12 位起正式名、改名过去；
    // 同名文件已在且内容相同就直接用（内容寻址：引用它的副本永远拿到同一份内容）。*pFileName 交回正式文件名（不含目录）。失败说原因。
    // 20261007 ZJH P2-5a 复审 Minor 6：同名而内容不同 = 坏文件，用临时文件原子替换它（MoveFileExW + MOVEFILE_REPLACE_EXISTING，不走先删再拷），替换失败如实报错
    bool writeContentNamed(const QString& strDir, const QString& strStem, const QString& strSuffix,
                           const std::function<void(const QString& strTmpPath)>& fnWrite, QString* pFileName, QString* pErr) const;
    QString writeGuard(const QString& strKey) const;  // 20261007 ZJH P2-5a 评审 M3：问写闸（没设 = 放行，空串）
    QWidget* dialogParent() const;                    // 20260909 ZJH 修复轮 1（I2）：九处 QMessageBox 的父窗口，钩子没设就是 nullptr

    vision::Solution&           m_solution;           // 20261031 ZJH 被编辑的方案，按引用借用
    const vision::ToolRegistry& m_registry;           // 20261031 ZJH 算子注册表，查参数规格用
    ISetupView&                 m_view;               // 20261031 ZJH 画面接口，宿主提供

    LockUiFn       m_fnLock;           // 20261031 ZJH 锁或解宿主界面的钩子，可空
    ApplyRoiFn     m_fnApplyRoi;       // 20261031 ZJH 提交 ROI 的钩子，可空
    HintFn         m_fnHint;           // 20261031 ZJH 写提示区的钩子，可空
    ParentWidgetFn m_fnParentWidget;   // 20260909 ZJH 修复轮 1（I2）：空 = 弹框仍走顶层窗口（原行为）
    WriteGuardFn   m_fnWriteGuard;     // 20261007 ZJH P2-5a 评审 M3：写闸（空 = 放行）

    QString m_strCurTemplate;   // 20260920 ZJH 多模板：当前选中的模板名；空串 = 单模板 = 参考图文件名逐字不变

    QString m_strTargetStation;   // 当前作用的工位……
    QString m_strTargetNode;      // …………与节点（原 FlowEditController 里读的是 m_pProps->station()/node()）

    // ---- ROI 编辑的进行中状态（三元组同生共死，见 onRoiEdited/onRoiEditCancelled 的注释） ----
    QString m_strRoiKey;                 // 正在编辑哪个参数键；空 = 没有进行中的 ROI 编辑
    QString m_strRoiStation;             // 20260904 ZJH 终审 C3(a)：发起编辑那一刻的工位……
    QString m_strRoiNode;                // …………与节点，提交按它们走，不按提交那一刻的选中态
    bool    m_bRoiAutoFroze = false;     // 20260904 ZJH Ruling 15 ②：这次冻结是本流程加的，收尾才该解
    bool    m_bRoiUiActive  = false;     // 真 = enterRoiUi 真的改过界面，finishRoiUi 才需要做那几步"成对"的还原

    // ---- 掩模/负区域编辑会话 + 检视模式的进行中状态 ----
    RegionEditSession m_session;         // active()==false 时没有进行中的区域会话
    HalconCpp::HImage m_hoSessionRef;    // 会话底图（算初始图形的中心/半径用）
    QString           m_strSessionShape;  // 「新图形」时选的形状，「加入」时按它转区域
    // 20260919 ZJH 「这一笔是加还是擦」。onRegionErase 置位 → endRoiEdit(true) 同步走到 onRoiEdited
    // 的会话分支 → 那里按它选模式并**立刻复位**。为什么用一个一次性标志而不是给 onRoiEdited 加参数：
    // 那个槽接的是视图的 roiEdited 信号（签名固定，且同一个槽还服务普通 ROI 编辑那条路），
    // 改签名要动三处接线与假视图；而这一整串是**同步**的，标志不会跨事件存活
    RegionEditSession::StrokeMode m_nextStroke = RegionEditSession::StrokeMode::Add;
};

}
