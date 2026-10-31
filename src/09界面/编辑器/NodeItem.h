#pragma once
// 20260907 ZJH U1-b Task 3（设计 §9）：节点画布的两个基本图元——PortItem 是卡片左右两侧的连接圆点，
// NodeItem 是 N1 卡片节点本体（标题条按算子类别着色、体内两行运行态文字）。两者都不持有模型：把用户手势
// 翻译成 FlowCanvasModel 调用是 FlowCanvas 的职责，本文件只负责"画"和"发信号"。这样切开之后，场景层可以
// 随时整体 rebuildScene() 重建全部图元而模型一个字节都不动，两侧的生命周期互不牵扯
#include "DisplayPack.h"
#include <QFont>
#include <QGraphicsEllipseItem>
#include <QGraphicsObject>
#include <QPainterPath>   // 20260914 ZJH M0-T5：shape() 的返回类型
#include <QString>

namespace quartz::ui {

class NodeItem;  // 20261031 ZJH 前置声明：端口要回指所属卡片

// 20260907 ZJH 连接端口：节点左右各一个的小圆点，用户从右（输出）端口按下拖出连线、在左（输入）端口松手成边。
// 做成 NodeItem 的子图元而不是在 NodeItem::paint 里画两个圆——子图元自带独立的命中测试与悬停事件，
// 「点到的是端口还是卡片体」这个判断交给 Qt 的场景图去做，比自己在 mousePressEvent 里算坐标区间可靠得多
class PortItem : public QGraphicsEllipseItem {
public:
    // 20260907 ZJH 常规直径 10、悬停放大到 14（设计给的手感值）：放大是给用户的"这里可以拖"提示，
    // 同时也真的把命中区域变大，拖到附近就能吸住，不必像素级对准
    static constexpr double kDiameter = 10.0;
    static constexpr double kHoverDiameter = 14.0;  // 20261031 ZJH 悬停时的直径，单位场景像素
    // 20260907 ZJH 自定义图元类型号：FlowCanvas 命中测试时用 qgraphicsitem_cast<PortItem*> 区分点到的
    // 是端口、卡片还是连线。用 type() 而非 dynamic_cast——Qt 场景图的标准做法，不依赖 RTTI 也更快
    enum { Type = UserType + 1 };

    PortItem(NodeItem* pNode, bool bOutput);           // 20261031 ZJH 建在卡片下当子图元，bOutput 为真是右侧输出端口
    int  type() const override { return Type; }        // 20261031 ZJH 返回自定义类型号，供 qgraphicsitem_cast 区分
    bool isOutput() const { return m_bOutput; }        // 真 = 右侧输出端口（连线的起点），假 = 左侧输入端口（终点）
    NodeItem* nodeItem() const { return m_pNode; }     // 所属卡片；连线两端要靠它反查节点名
    QPointF centerScenePos() const { return scenePos(); }   // 圆心的场景坐标：rect 以原点为中心，故 scenePos() 就是圆心

protected:
    void paint(QPainter* pPainter, const QStyleOptionGraphicsItem* pOption, QWidget* pWidget) override;  // 20261031 ZJH 自己画圆点，颜色从主题现取
    void hoverEnterEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 鼠标进入：放大
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 鼠标离开：复原

private:
    void setDiameter(double dDiameter);   // 20260907 ZJH 以原点为圆心重设外接矩形；setRect 内部会 prepareGeometryChange

    NodeItem* m_pNode = nullptr;   // 所属卡片（同时也是 QGraphicsItem 父项，生命周期由它管，本类不 delete）
    bool      m_bOutput = false;   // 输出/输入之分，构造后不变
};

// 20260907 ZJH N1 卡片节点。派生自 QGraphicsObject 而非 QGraphicsItem：本类要发 moved/renameRequested 两个信号，
// 必须是 QObject；QGraphicsObject 正是 Qt 为"既是图元又是 QObject"准备的现成基类，不必自己多重继承
class NodeItem : public QGraphicsObject {
    Q_OBJECT
public:
    // 20260907 ZJH 卡片尺寸（设计给定）：总高 = kHeadH + kBodyH = 68，宽 150。写成 static constexpr 而不是
    // 宏或成员变量——编译期常量，FlowCanvas 计算端口/落点偏移时可以直接引用同一份定义，不会两边各写一个魔数
    static constexpr int kNodeW = 150;
    static constexpr int kHeadH = 24;  // 20261031 ZJH 标题条高度，也是两个小热区的边长
    static constexpr int kBodyH = 44;  // 20261031 ZJH 体内两行文字区的高度
    enum { Type = UserType + 2 };      // 20261031 ZJH 卡片的自定义图元类型号，与端口、连线区分

    // 20260907 ZJH 运行态四档，决定边框颜色与体内第一行文字。与 RailBar::nodeColor() 同一套规则：
    // Timeout 单独给琥珀（超时是"没跑完"，既不是通过也不是判废），status==Ok && bOk 才给绿，其余一律红
    // 20260918 ZJH Skipped 追加（用户 09-18）：这一轮没跑。两种来源——节点被勾掉、或者这一轮是「只运行某一个」。
    // 边框给中性色（同未跑），因为它确实没跑；但体内文字要分清是哪一种，见 setBrief
    // 20260925 ZJH A5c：加两档。Failed = 根本没量出来（未找到 / 输入错 / 配置错 / 失败），红色**虚线**边框；
    // Aborted = 被叫停了（「已停止」），中性色——绝不画红，它不是判废。原先这两类都落进 Ng，
    // 卡片上写「NG」（量出来超差），同屏清单写「配置错」，两处对不上，处置也完全不同。
    // **追加在末尾**：既有取值的数值一个不动
    // 20260927 ZJH ④：Gate（条件节点跑成了）追加在末尾——放行 / 不放行是中性信息，不给绿也不给红（产品评审：
    // 条件不写 ok、bOk 恒真，按 Ok 画成绿色「OK」，关着的「是反面」会被读成「是反面」）
    enum class NodeState { Unrun, Ok, Ng, Timeout, Skipped, Failed, Aborted, Gate };

    // 20260909 ZJH U1-d Task 3：标题条最右侧那个 ▶「运行到此」热区，正方形、边长等于标题条高度。
    // 做成 static 而不是实例方法：命中判断（mousePressEvent/hoverMoveEvent）与绘制（paint）都要用同一块矩形，
    // 而它只由两个编译期常量决定，与具体哪张卡片无关；驱动程序/测试也能不构造图元就算出这块区域
    static QRectF runButtonRect() { return QRectF(kNodeW - kHeadH, 0.0, kHeadH, kHeadH); }

    // 20260918 ZJH 用户 09-18（参考 XXVision 的节点勾选）：标题条**最左侧**那个勾选框的热区，正方形、边长等于
    // 标题条高，与右侧的 ▶ 左右对称。放左侧而不是右侧：它是"这个节点算不算数"的开关，在阅读顺序上排在节点名之前；
    // 与 ▶ 分处两端也能避免误点（一个是"跑一次"，一个是"从此不跑"，误触代价完全不同）。
    // static 的理由同 runButtonRect()：绘制与命中判断共用同一块几何，且测试进程不必构造图元就能算出来
    static QRectF enableBoxRect() { return QRectF(0.0, 0.0, kHeadH, kHeadH); }

    // 20260914 ZJH M0-T5：卡片本体那块**圆角**矩形路径。做成 static 的理由与 runButtonRect() 同款——
    // 绘制（paint 填卡片底、裁标题条）与命中判断（shape）必须是同一块几何，而它只由编译期常量决定，
    // 与具体哪张卡片无关；顺带这样它就能在没有 QGuiApplication 的测试进程里被直接调用（构造一个真
    // NodeItem 需要读主题令牌、造 QFont、算 QFontMetricsF，那要求整个测试二进制升级成 QApplication，
    // 见 TestNodeItemHitZone.cpp 头注里对同一处权衡的记录），行为因而可被回归用例钉住
    static QPainterPath cardShape();

    NodeItem(const QString& strName, const QString& strType, QGraphicsItem* pParent = nullptr);  // 20261031 ZJH 名字与类型在构造时定下，同时建出两个端口

    int     type() const override { return Type; }  // 20261031 ZJH 返回卡片的类型号
    QString nodeName() const { return m_strName; }  // 20261031 ZJH 节点名，也是标题文字
    QString nodeType() const { return m_strType; }  // 20261031 ZJH 算子类型名
    // 20260909 ZJH U1-d Task 3：当前运行态档位（只读）。本地试跑之后要能在图元之外回答"这张卡片上色了没有"——
    // 一次性驱动程序按它断言「试跑后全部节点非 Unrun」「运行到此后只有前缀节点非 Unrun」。只读不改状态，
    // 不给外部开任何写入口（配色仍只能经 setBrief/clearBrief 变）
    NodeState state() const { return m_state; }
    void    setNodeName(const QString& strName);          // 重命名成功后由 FlowCanvas 调用，同步标题文字
    void    setBrief(const vision::NodeBrief& brief);     // 运行态着色 + 体内两行文字
    void    clearBrief();                                 // 回到灰「未跑」
    void    setCycleHighlight(bool bOn);                  // 成环被拒时红框闪一下（FlowCanvas 用 QTimer 800ms 后关掉）
    // 20260918 ZJH 用户 09-18 节点勾选：停用态。卡片整体压暗 + 标题条左侧的框里不画勾 + 体内第一行写「已停用」。
    // 只改外观，不碰任何交互（停用的节点照样能选中、能拖、能改参数——用户勾掉它多半正是为了先放一边）
    // 20260929 ZJH 规范审查 P0-7（第二部分 5.10「绝不重定义继承来的非虚函数」）：原名 setEnabled 与 QGraphicsItem::setEnabled(bool)
    // 签名相同、却是非虚函数——经 NodeItem* 调走的是这个（只改外观），经 QGraphicsItem* 调（如遍历 scene()->items()）
    // 会悄悄走 Qt 那个（禁止选中与拖动）。改名与 nodeEnabled() 配对，两个意思不再共用一个名字
    void    setNodeEnabled(bool bEnabled);
    bool    nodeEnabled() const { return m_bEnabled; }  // 20261031 ZJH 当前是否启用
    // 20260925 ZJH A3c：「本配方尚未设定这个节点」——参数是换型合成时补的规格缺省，从没人调过。
    // 卡片右上角挂一个琥珀色角标、tooltip 说清怎么消掉（改任一参数即确认）。只改外观
    void    setRecipeUnset(bool bUnset);
    // 20260927 ZJH ②：引用体检的结果（每条是一句给人看的话）。有错误画红角标，只有提醒画琥珀角标，悬停提示逐条列出
    void    setRefIssues(const QStringList& lstErrors, const QStringList& lstWarnings);
    // 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：这张卡片在逐个检测里的角色（画布按草稿流程算区，改参即刷）。
    // 区内节点卡片左缘画一条色带、第二行写「6 个 · 72.0 ms」；源卡片体内右上角挂「逐个 ×6」。bValid = 所在区体检没有错误（有错时色带改琥珀）
    enum class InstanceRole { None, Source, Member };
    void    setInstanceRole(InstanceRole role, bool bValid);  // 20261031 ZJH 设逐个检测里的角色，bValid 表示所在区体检没有错误
    // 20260907 ZJH 修复轮 1（I2/M9）：主题换了要重算字体与省略后的文字，不能只靠 QGraphicsItem::update()——
    // 那只重画不重排版，换主题后字号/字族变了，缓存下来的省略结果就按旧字体算，宽的字会溢出卡片。
    // FlowCanvas::repaintTheme() 对每个 NodeItem 调它，其余图元仍走普通 update()
    void    refreshTheme();
    PortItem* inputPort() const { return m_pPortIn; }  // 20261031 ZJH 左侧输入端口
    PortItem* outputPort() const { return m_pPortOut; }  // 20261031 ZJH 右侧输出端口

    QRectF boundingRect() const override;                // 20261031 ZJH 比卡片四周多留一圈，容下选中外框与抗锯齿
    // 20260914 ZJH M0-T5：命中区域 = 卡片本体那个**圆角**矩形。不重写的话基类 QGraphicsItem::shape() 返回的是
    // boundingRect()，而 boundingRect() 为了容下选中外框在四周各多留了 2px——于是卡片外那一圈 2px 的空白、
    // 连同四个圆角切掉的角落，全都是可点中的。后果不只是"点歪了也能选中"：卡片在画布上密排时，相邻两张卡
    // 的这圈余量会**互相重叠**，落在重叠区的那一下由 Z 序决定归谁，用户看着自己点的是 A 却选中了 B；橡皮筋
    // 框选与连线的碰撞检测走的也是 shape()，一并受影响。返回圆角路径让"点得中的"与"看得见的"重新对齐
    QPainterPath shape() const override;
    void   paint(QPainter* pPainter, const QStyleOptionGraphicsItem* pOption, QWidget* pWidget) override;  // 20261031 ZJH 画卡片全部内容

signals:
    // 20260907 ZJH 拖动过程中每变一次位置就发一次（itemChange 里）：FlowCanvas 接住后同步 model->moveNode
    // 并重算相连的连线路径。注意这个信号**不**代表"一次编辑完成"——真正的 modelChanged 要等鼠标释放才发，
    // 否则拖一次会触发几百次脏检查（FlowCanvasModel::dirty 是整份 Flow 序列化成 JSON 再比对，不便宜）
    void moved(const QString& strNode, const QPointF& ptPos);
    void renameRequested(const QString& strNode);   // 双击标题条：请求宿主弹出改名对话框（本类不认识对话框）
    // 20260919 ZJH 用户 09-19「制作模板的过程有点反人类了」：**双击卡片体** = 打开这个节点的设置窗口
    // （模板类节点会落在「建模」页）。此前从编辑器过去只有一条路——选中节点、在属性表里找到某个按钮再点它，
    // 而「我要给这个节点做模板」是画布上最自然的一个动作。本处的双击语义正是 09-07 那条注释预留下来的
    void setupRequested(const QString& strNode);
    // 20260909 ZJH U1-d Task 3：标题条右侧 ▶ 被按下。本信号**不带节点名**——同 renameRequested 那种带名字的
    // 写法比起来，这里的宿主（FlowCanvas::createNodeItem）建图元时本来就闭包捕获了名字，且名字可能被改，
    // 让画布用它自己那份（改名时同步更新的）映射去补名字，比图元每次自带一份更不容易走样
    void runRequested();
    // 20260918 ZJH 用户 09-18 节点勾选：标题条左侧的勾选框被点了，带**请求切换到的那个值**（当前值取反）。
    // 不带节点名的理由同 runRequested：宿主建卡片时闭包捕获了图元指针，名字从图元现问更不容易走样
    void enableToggleRequested(bool bEnabled);

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;  // 20261031 ZJH 位置变完后发 moved
    void     mouseDoubleClickEvent(QGraphicsSceneMouseEvent* pEvent) override;       // 20261031 ZJH 双击：运行键补跑、标题条改名、卡片体打开设置
    // 20260909 ZJH U1-d Task 3：▶ 热区的按下与悬停。mousePressEvent 必须自己重写——基类那一版会把按下当成
    // "选中 + 开始拖动"，点 ▶ 就会顺带改变选中（设计明确要求"点击不改变选中"）；hoverMoveEvent 只负责把光标
    // 换成手型，让用户看得出那一小块是可点的
    void     mousePressEvent(QGraphicsSceneMouseEvent* pEvent) override;
    // 20260909 ZJH 修复轮 1（I1）：只吃掉 press 是**挡不住**选中的。QGraphicsItem 的选中不发生在 press，
    // 而是推迟到 release——基类 mouseReleaseEvent 里判「左键、且按下点与松开点几乎没动」才 clearSelection +
    // setSelected(true)（这样拖动过程中才不会边拖边改选中）。press 被我们 accept 之后本图元成了鼠标捕获者，
    // release 照样送到这里、照样走基类那一支，选中还是被挪过来了。故必须成对重写 release
    void     mouseReleaseEvent(QGraphicsSceneMouseEvent* pEvent) override;
    void     hoverMoveEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 鼠标移动：进出小热区时换光标
    void     hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 鼠标离开卡片：复位光标

private:
    // 20260907 ZJH 修复轮 1（M9）：重算字体与三段省略后的文字并 update()。原来 paint() 每帧都新建两个 QFont、
    // 一个 QFontMetricsF 再跑三次 elidedText，设计 §11 的上百节点 × 20 fps 下这是纯浪费。改成只在
    // 内容真的变了（构造 / 改名 / setBrief 内容变化 / 换主题）时算一次，paint 只管画现成的字符串
    void      rebuildTextCache();

    void      updateToolTip();                  // 20260914 ZJH M0-T2：按节点名 + 失败原因重建 tooltip

    QString   m_strName;                        // 节点名（模型里的唯一键，也是标题条显示的文字）
    QString   m_strType;                        // 算子类型名，用来查 ToolCatalog 拿类别色
    QString   m_strLine1;                       // 体内第一行：未跑 / OK / NG / 超时
    // 20260914 ZJH M0-T2（U-07）：本节点上一次的失败原因，只进 tooltip 不进卡面——
    // 卡片就那么大，塞一句 HALCON 报文进去会把节点名挤没；鼠标停一下就能看到，是排障时才需要的信息。
    // 参与 setBrief 的增量守卫比较：只有原因变了也得刷新 tooltip，否则会停在上一轮的报文上
    QString   m_strError;
    QString   m_strLine2;                       // 体内第二行：耗时「12.3 ms」，未跑时为空
    NodeState m_state = NodeState::Unrun;       // 边框配色档位，随 setBrief/clearBrief 变
    bool      m_bEnabled = true;                // 20260918 ZJH 用户 09-18 节点勾选：假 = 卡片压暗、框里不画勾、体内写「已停用」
    bool      m_bRecipeUnset = false;   // 20260925 ZJH A3c：本配方尚未设定（规格缺省在跑）
    QStringList m_lstRefErrors;          // 20260927 ZJH ②：引用体检的错误（进应用前确认的那类）
    QStringList m_lstRefWarnings;        // 20260927 ZJH ②：引用体检的提醒
    InstanceRole m_instRole = InstanceRole::None;   // 20260928 ZJH ⑤b P3e：逐个检测里的角色
    bool         m_bInstValid = true;               // 20260928 ZJH ⑤b P3e：所在区体检没有错误
    int          m_nFound = -1;                     // 20260928 ZJH ⑤b P3e：源这一件找到几个（来自简报；-1 = 还不知道）
    qint64       m_nUs = 0;                         // 20260928 ZJH ⑤b P3e：上一份简报的耗时（换角色时按新角色重排第二行）
    int          m_nInstances = -1;                 // 20260928 ZJH ⑤b P3e：上一份简报的个数
    bool         m_bHasTime = false;                // 20260928 ZJH ⑤b P3e：第二行是不是耗时（跳过 / 条件读到值时不是）
    bool      m_bCycleHighlight = false;        // 真 = 正在闪红框（成环拒绝的视觉反馈）
    PortItem* m_pPortIn = nullptr;              // 左侧输入端口，构造时 new 成子图元，随本项一起析构
    PortItem* m_pPortOut = nullptr;             // 右侧输出端口，同上
    // 20260907 ZJH 以下五个是 rebuildTextCache() 的产物，paint() 只读不算：两个字体对象与三段已经按卡片
    // 可用宽度省略好的文字（标题中间省略，体内两行右侧省略）。m_strLine2Shown 为空表示"未跑"、第二行不画
    QFont     m_fontTitle;                      // 标题条字体（加粗，正文字号）
    QFont     m_fontBody;                       // 体内两行字体（比正文小 1pt，下限 7）
    QString   m_strTitleShown;                  // 省略后的标题文字
    QString   m_strLine1Shown;                  // 省略后的第一行
    QString   m_strLine2Shown;                  // 省略后的第二行（未跑时为空）
};

}
