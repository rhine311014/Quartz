#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5a：按品种编辑模板的纯逻辑层（不含 QWidget，测试进程里直接驱动）。
//
// 背景：位置工位里的「BV 粗定位」节点装着全部品种的模板（参数 products：品种下标 → 模板 0 + 候补 1..4，P1-7 / D-102），
// 原来只能经 BV 导入写入。本层让调机态主界面能按品种、按模板槽就地改它们（BV 06 §7 模板设置对话框的 Quartz 形态）。
//
// 做法（与「多模板清单」TemplateList 同一个套路，差异登记表 P2-5a 节）：
//   · 节点的**顶层模板参数**（refImage / modelRoi / searchRoi / toolType / fine …，画布与试跑用的那一套，D-102）当**编辑缓冲**：
//     界面上现成的框选条、就地训练、掩模会话、属性面板全都只认顶层键，一个都不用重写；
//   · 节点级参数 editSlot 记「缓冲此刻属于哪一份」（"品种下标/槽号"）；没记过 = 缺省目标（对位当前品种的模板 0）；
//   · 每次改动之后把缓冲**写回** products 里的那一份（mirror），节点按品种模板文本的变化只让变了的那一份懒训练缓存失效；
//   · 换目标 = 先写回、再把新那一份**载入**缓冲（只写不同的键）；缓冲与它记的那一份对不上时**按品种模板重载缓冲，绝不反向**——
//     品种模板是产线真正在用的，缓冲只是画布上的副本，反向写会把一份对不上号的内容盖进产线。
// 不分品种的节点（products 空：手工搭的位置工位）只有一个目标「顶层模板 0」，缓冲就是它本身，不写回。
// 20261007 ZJH P2-5a 评审订正：
//   · C1 写回目标只认 editSlot 记的那一份（writeTarget）：缓冲一按某份对齐（syncFlat / loadTarget）就记账；没记过账 mirror 拒写——
//     原来没记账时现算「对位当前品种的模板 0」当写回目标，PLC 一切品种就把这份缓冲整套写进别的品种；
//   · M1 载入缓冲的十几个键与记账合成一次 Solution::setParams（工位只入队一份参数、审计一条「编辑目标切到 …」）；
//   · M4 不分品种的节点「新建」给运行数据品种表里的全部品种各拷一份顶层模板集。
//
// 分层：界面层不认识 06检测工具/00公共（TestSourceRules）。模板级键的缺省、跨键校验、精定位 JSON 的规范化由组合根注入
// （BvTemplateHooks，实现在 10应用/BvTemplateWiring，直接用插件同一份 header-only 模型），本层只做数据搬运与决策。
// 写方案一律走 Solution::setParam（校验 / 钳位 / 热更新 / 审计同一条路），本层不发信号——宿主写完自己刷新面板、通知别处。
// ============================================================================
#include <QJsonObject>   // 一份模板 / 品种模板集 / 精定位配置
#include <QJsonValue>    // 精定位单个值
#include <QMap>          // 品种下标 → 模板集
#include <QString>       // 文字
#include <QStringList>   // 键表
#include <QVariant>      // 参数值
#include <QVariantMap>   // 一份模板参数
#include <QVector>       // 选择项 / 精定位行
#include <functional>    // 钩子

namespace quartz::vision {
class Solution;       // 20261007 ZJH 方案（读节点参数、setParam 写回）
class ToolRegistry;   // 20261007 ZJH 注册表（参数规格）
}
namespace quartz::align {
class AlignDataStore;   // 20261007 ZJH 对位运行数据（品种名、当前品种）
}

namespace quartz::ui {

// 20261007 ZJH 节点类型名与几个键名（与插件 BvRoughLocateTool / BvRoughLocateParams 逐字相同；TestBvTemplateEdit 有一条用例对着插件规格核）
QString bvRoughLocateType();   // 20261007 ZJH "BvRoughLocate"
QString bvKeyProducts();       // 20261007 ZJH "products"：品种模板
QString bvKeyEditSlot();       // 20261007 ZJH "editSlot"：编辑缓冲属于哪一份
QString bvKeyFine();           // 20261007 ZJH "fine"：精定位 JSON 文本
QString bvKeyToolType();       // 20261007 ZJH "toolType"：工具类型（101 / 102 / 103 / 104 / 105 / 302）
QString bvKeyCandidates();     // 20261007 ZJH "candidates"：品种模板集里候补 1..4 的数组键

// 20261007 ZJH 组合根注入的钩子（任何一个为空：对应功能如实说「做不了」，不崩）
struct BvTemplateHooks {
    // 20261007 ZJH 模板级全部键的 BV 新建缺省（= bv::templateToParams(BvRoughTemplate())，与插件规格缺省逐键相同）
    std::function<QVariantMap()> fnDefaultTemplate;
    // 20261007 ZJH 一份模板参数（单键已校验、缺键已填缺省）的跨键校验（bv::templateFromParams：训练角上下限、训练框大小、精定位逐项…），
    // 不过时 *pErr 点名键
    std::function<bool(const QVariantMap& tpl, QString* pErr)> fnCheckTemplate;
    // 20261007 ZJH 精定位文本 → 该工具类型用得到的全部键（缺键取缺省；空文本 = 新建缺省 defaultFine）。101 交回空对象。不合法时点名
    std::function<bool(int nToolType, const QString& strFine, QJsonObject* pOut, QString* pErr)> fnNormalizeFine;
    // 20261007 ZJH BV 工位名 → 运行数据（品种名、当前品种）。没有给空指针
    std::function<quartz::align::AlignDataStore*(const QString& strWorkstation)> fnStore;
    // 20261007 ZJH P2-5a 评审 m1：改了模板之后这个位置在品种 nProduct 下还出不出得了对位方式要的辅助点（组合根包 align::alignAuxMaskAt 与
    // bv::auxCapabilityOfNodeParams，与装配期核对同一套）。nodeParams = 节点参数有效值（含刚写回的品种模板）；bObjectSide = 节点是对象侧。
    // 交回空串 = 不缺（或不知道）；否则一句点名缺什么的话。可空 = 不提示
    std::function<QString(const QJsonObject& alignSegment, const QString& strWorkstation, int nPos, bool bObjectSide, int nProduct,
                          const QVariantMap& nodeParams)> fnAuxShortfall;
    // 20261007 ZJH P2-5a 评审 m9：BV 工位的对位引擎此刻在不在执行一条指令（FAAL 多轮、FCLB 一步……）。可空 = 按不忙
    std::function<bool(const QString& strWorkstation)> fnEngineBusy;
    // 20261007 ZJH P2 收口 M4：位置级取图变换的八个节点键（rotation / mirror / bayer / preProcess / morphType / morphStruct / customCoreWidth /
    // customCoreHeight，= bv::transferToParams 的键）。可空 = 不同步
    std::function<QStringList()> fnTransferKeys;
    // 20261007 ZJH P2 收口 m1：节点参数里的取图变换会不会改动图像（组合根 bvTransferActive）。可空 = 按不改动
    std::function<bool(const QVariantMap& nodeParams)> fnTransferActive;
};

// 20261007 ZJH P2-5a 评审 M6：一份模板（品种 k 的槽 j）在产线取图时的相机参数（BV 模板级曝光，Job.xml All{Target,Object}SearchShutter）。
// 只在 BV 工位开了「按模板切曝光」（EnableSearchShutter）时产线才按它切（引擎 captureAndSearch ②）
struct BvSlotCamera {
    bool   bKnown = false;          // 20261007 ZJH 查到了（节点映射在 BV 工位的目标 / 对象上、运行数据装好、表里有这个位置）
    bool   bSearchShutter = false;  // 20261007 ZJH 这个 BV 工位开了按模板切曝光
    bool   bShutter = false;        // 20261007 ZJH 这一份开了模板级曝光
    double dShutterMs = 0.0;        // 20261007 ZJH 曝光（ms）
    bool   bGain = false;           // 20261007 ZJH 这一份开了模板级增益
    double dGain = 0.0;             // 20261007 ZJH 增益
    bool   bGamma = false;          // 20261007 ZJH 这一份开了模板级 Gamma（软件变换）
    double dGamma = 1.0;            // 20261007 ZJH Gamma
};

// 20261007 ZJH 一个编辑目标：哪个品种的哪个模板槽
struct BvSlotRef {
    int nProduct = -1;   // 20261007 ZJH 品种下标（0 起）；−1 = 顶层（不分品种的节点）
    int nSlot = 0;       // 20261007 ZJH 0 = 模板 0（基准），1..4 = 候补
};
bool operator==(const BvSlotRef& a, const BvSlotRef& b);   // 20261007 ZJH 两项都相同
bool operator!=(const BvSlotRef& a, const BvSlotRef& b);   // 20261007 ZJH 有一项不同

QString bvSlotText(const BvSlotRef& r);                      // 20261007 ZJH editSlot 的值："品种下标/槽号"（顶层 "-1/0"）
bool bvSlotFromText(const QString& strText, BvSlotRef* pOut);  // 20261007 ZJH 解析 editSlot；格式不对 / 越界返回假
QString bvSlotFileTag(const BvSlotRef& r);                   // 20261007 ZJH 训练图 / 掩模文件名里的片段 "p<品种>c<槽>"；顶层空串（老文件名一字不变）
QString bvSlotLabel(int nSlot);                              // 20261007 ZJH 「模板 0」/「候补 k」

// ---- 20261007 ZJH 品种模板（参数 products）的读写：键 = 品种下标的规范十进制，值 = 模板 0 的键 + candidates 数组 ----
using BvProductSets = QMap<int, QJsonObject>;
bool bvParseProducts(const QString& strText, BvProductSets* pOut, QString* pErr);   // 20261007 ZJH 空串 = 空表；不是对象 / 键不是下标点名
QString bvProductsText(const BvProductSets& sets);                                  // 20261007 ZJH 紧凑 JSON；空表 = 空串（节点按「不分品种」）
bool bvSlotConfigured(const BvProductSets& sets, const BvSlotRef& r);               // 20261007 ZJH 品种在、模板 0 恒配置；候补看是不是对象
QJsonObject bvSlotTemplate(const BvProductSets& sets, const BvSlotRef& r);          // 20261007 ZJH 那一份的模板级键（不含 candidates）；没配置空对象
// 20261007 ZJH 把一份模板写进去：槽 0 可以写给还没有的品种（= 新建这个品种，候补为空）；候补要求品种已在。失败点名
bool bvSetSlotTemplate(BvProductSets* pSets, const BvSlotRef& r, const QJsonObject& tpl, QString* pErr);
bool bvClearSlot(BvProductSets* pSets, const BvSlotRef& r, QString* pErr);          // 20261007 ZJH 候补置空（模板 0 不能清）

// ---- 20261007 ZJH 精定位 JSON 的路径读写与给人看的行（路径形如 "lines[0].caliperNum"、"corner.angleCheck"）----
QJsonValue bvJsonAt(const QJsonObject& o, const QString& strPath);                  // 20261007 ZJH 取；路径不在交回 Undefined
bool bvJsonSet(QJsonObject* pObj, const QString& strPath, const QJsonValue& value);  // 20261007 ZJH 写（路径必须已在：只改值、不长新键）
QString bvFineLabel(const QString& strKey);                                         // 20261007 ZJH 键 → 中文标签（不认识的原样）
// 20261007 ZJH 精定位编辑器的一行：组（对象 / 数组项）或叶子（数 / 布尔 / 布尔数组）
struct BvFineRow {
    QString    strPath;          // 20261007 ZJH 完整路径
    QString    strLabel;         // 20261007 ZJH 给人看的名字（「找线 1」「卡尺数」…）
    int        nDepth = 0;       // 20261007 ZJH 缩进层级
    bool       bGroup = false;   // 20261007 ZJH 真 = 组行（没有值）
    QJsonValue value;            // 20261007 ZJH 叶子的值
};
QVector<BvFineRow> bvFineRows(const QJsonObject& fine);                             // 20261007 ZJH 按键名固定顺序摊平（同一份输入恒得同一顺序）
// 20261007 ZJH 用户在一格里敲的文字 → 与原值同类型的 JSON 值（数 / 布尔 / 布尔数组 "1 0 1"）；认不出返回假并说原因
bool bvFineParseCell(const QJsonValue& original, const QString& strText, QJsonValue* pOut, QString* pErr);
QString bvFineCellText(const QJsonValue& value);                                    // 20261007 ZJH 一格的显示文字（与 bvFineParseCell 互逆）

// ============================================================================
// 20261007 ZJH 编辑器：把上面的纯函数接到方案上（读节点参数、setParam 写回）。不持有界面状态——「此刻编辑哪一份」记在节点的 editSlot 里，
// 方案存盘它跟着存（按配方），换型 / 重开程序都接得上
// ============================================================================
class BvTemplateEditor {
public:
    BvTemplateEditor(vision::Solution& solution, const vision::ToolRegistry& registry);
    void setHooks(BvTemplateHooks hooks) { m_hooks = std::move(hooks); }   // 20261007 ZJH 组合根注入
    bool hooksReady() const;                                                // 20261007 ZJH 缺省模板与跨键校验两个必需钩子都在

    bool isBvNode(const QString& strStation, const QString& strNode) const;     // 20261007 ZJH 节点在方案里且是 BV 粗定位
    bool perProduct(const QString& strStation, const QString& strNode) const;   // 20261007 ZJH 品种模板非空（按品种）
    QStringList templateKeys() const;                                            // 20261007 ZJH 模板级键（钩子给的缺省模板的键；没钩子空表）
    bool isTemplateKey(const QString& strKey) const;                             // 20261007 ZJH 是不是模板级键
    // 20261007 ZJH 顶层模板级键的有效值（写过的用写的，没写过用规格缺省），只含模板级键
    QVariantMap flatTemplate(const QString& strStation, const QString& strNode) const;
    BvProductSets productSets(const QString& strStation, const QString& strNode, QString* pErr = nullptr) const;   // 20261007 ZJH 解析品种模板
    BvSlotRef recordedTarget(const QString& strStation, const QString& strNode) const;   // 20261007 ZJH editSlot 记的（没记 / 坏了 = {−2, 0}）
    BvSlotRef defaultTarget(const QString& strStation, const QString& strNode) const;    // 20261007 ZJH 对位当前品种有模板就是它的模板 0，否则下标最小的品种
    BvSlotRef currentTarget(const QString& strStation, const QString& strNode) const;    // 20261007 ZJH 记的有效就用它，否则缺省目标（只给显示：下拉停在哪）
    // 20261007 ZJH P2-5a 评审 C1：**写回目标** = 缓冲载入的那一份（editSlot 记的、且那一份还在）。按品种的节点没记过账交回假——
    // 此时缓冲不属于任何一份，mirror 拒写（绝不现算「对位当前品种」当目标：PLC 切了品种，目标就漂到别的品种上、把这份内容整套盖过去）
    bool writeTarget(const QString& strStation, const QString& strNode, BvSlotRef* pOut) const;
    QString workstationOf(const QString& strStation, const QString& strNode) const;      // 20261007 ZJH 对位配置里映射了这个节点的 BV 工位（没有空串）
    // 20261007 ZJH P2-5a 评审 M6 / m1：节点映射在哪个 BV 工位的哪个位置、哪一类 Mark（"target" / "object" / "calib" / "virtualObject"）。没映射交回假
    bool positionOf(const QString& strStation, const QString& strNode, QString* pWs, int* pPos, QString* pKind) const;
    int alignCurrentProduct(const QString& strStation, const QString& strNode) const;     // 20261007 ZJH 那个 BV 工位的当前品种（不知道 −1）
    // 20261007 ZJH P2-5a 评审 M4：对位运行数据品种表里的全部品种下标（0..N−1；没有运行数据空表）
    QVector<int> alignProducts(const QString& strStation, const QString& strNode) const;

    // 20261007 ZJH 品种下拉的一项
    struct ProductChoice {
        int     nProduct = 0;           // 20261007 ZJH 品种下标
        QString strLabel;               // 20261007 ZJH 「品种 3（名称）」，当前品种带「· 当前」
        bool    bHasTemplates = false;  // 20261007 ZJH 这个节点里有没有它的模板
        bool    bCurrent = false;       // 20261007 ZJH 是不是对位当前品种
    };
    QVector<ProductChoice> productChoices(const QString& strStation, const QString& strNode) const;

    // ---- 写（都走 Solution::setParam / setParams；失败时 *pErr 说原因、方案按已写的为准）----
    // 20261007 ZJH 缓冲与当前目标那一份对齐：对不上就按品种模板重载缓冲（只写不同的键，绝不反向）。*pReloaded = 真的写过。
    // 20261007 ZJH P2-5a 评审 C1：对齐之后**记账**（editSlot = 载入的那一份），之后的写回只认它；重载的键与记账合成一次批量写（评审 M1）。
    // pDropped（可空）交回被重载盖掉的缓冲键（别处改了缓冲却没写回的改动，评审 m3：条上要说一句）
    bool syncFlat(const QString& strStation, const QString& strNode, bool* pReloaded, QString* pErr, QStringList* pDropped = nullptr);
    // 20261007 ZJH 换编辑目标：先把缓冲写回原目标（记过账才写），再载入新目标（没配置的槽拒绝，先 createSlot），记 editSlot。
    // 缓冲里有写不回去的坏值（别处直改的、跨键不合法）时照样换过去——坏值从没进过产线，丢掉它；*pNote 说一句丢了什么。
    // 20261007 ZJH P2-5a 复审 Minor 3：pDropped（可空）交回被这次换目标盖掉的、没写回的缓冲键（写回被拒的坏值、没记账时改的），条上点名
    bool selectTarget(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr, QString* pNote = nullptr,
                      QStringList* pDropped = nullptr);
    // 20261007 ZJH 缓冲写回写回目标（writeTarget）：没变不写（*pWrote 假）；不合法不写、点名（产线那份不被坏值盖掉）；
    // 按品种的节点没记过账（不知道缓冲属于哪一份）拒写、*pErr 说「先在条上选品种 / 槽」
    bool mirror(const QString& strStation, const QString& strNode, bool* pWrote, QString* pErr);
    enum class NewFrom {
        CopyCurrent,   // 20261007 ZJH 拷：新品种 = 拷当前目标所在品种的整套；新候补 = 拷本品种的模板 0
        Default,       // 20261007 ZJH 缺省：BV 新建缺省（工具类型沿用当前这一份，精定位空 = 该类型 defaultFine），没有训练图
    };
    // 20261007 ZJH 新建一份（品种还没有模板 → 新品种；候补没配置 → 新候补），建好即选中它。
    // 20261007 ZJH P2-5a 评审 M4：不分品种的节点（品种模板空）转成按品种时，给对位运行数据品种表里的**全部**品种各拷一份顶层模板集
    //（r 那个品种按 from；别的品种拷顶层——转换前它们用的就是顶层，转换后不能变成未训练）；没有运行数据只建 r 那一个
    bool createSlot(const QString& strStation, const QString& strNode, const BvSlotRef& r, NewFrom from, QString* pErr);
    // 20261007 ZJH P2-5a 评审 M4：「新建」会把不分品种的节点转成按品种时，要为哪些品种生成模板（就地二次确认点名用）；已经按品种 = 空表
    QVector<int> productsForConvert(const QString& strStation, const QString& strNode, int nRequested) const;
    // 20261007 ZJH 清掉一个候补（模板 0 不能清）。正在编辑它就退回本品种的模板 0
    bool clearSlot(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr);
    // 20261007 ZJH 删掉一个品种的整套模板（这个位置在该品种下就没有模板了：拍照报未训练，BV 同样无效）。正在编辑它就退回缺省目标
    bool removeProduct(const QString& strStation, const QString& strNode, int nProduct, QString* pErr);
    // 20261007 ZJH P2-5b 评审 m6：把一个品种的整套模板换成一份**没训练**的占位（模板 0 沿用原来的参数、训练图与掩模文件清空、候补全清）——
    // 节点仍按品种（品种模板非空），该品种拍照报未训练。PLC 的 FPEP 清掉节点里唯一的品种模板时用它（删光会让节点退回不分品种、被清的品种反而找得到 Mark）。
    // 正在编辑它就按占位重载缓冲（品种 nProduct 的模板 0）
    bool resetProductUntrained(const QString& strStation, const QString& strNode, int nProduct, QString* pErr);
    // 20261007 ZJH P2-5b PLC 的 FPCP 复制品种（BV ProductCopy 逐个复制模板库）：品种 nDst 的整套模板换成 nSrc 的（模板 0 + 候补，训练图同一份文件）。
    // 先把手上的缓冲改动写回；缓冲正载着 nDst 的某一份时按新内容重载（那一份没了退回 nDst 的模板 0）。nSrc 没有模板返回假；nSrc == nDst 直接成功
    bool copyProduct(const QString& strStation, const QString& strNode, int nSrc, int nDst, QString* pErr);
    // 20261007 ZJH 提交闸：把顶层模板级键 strKey 改成 value 之后这份模板还合不合法（单键枚举 + 跨键）。空串 = 放行；不是模板级键一律放行
    QString checkFlatEdit(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value) const;

    // ---- 精定位 ----
    // 20261007 ZJH 当前缓冲的精定位配置（全键，缺省已填）；*pToolType 交回工具类型。101 交回假（没有精定位段）
    bool fineObject(const QString& strStation, const QString& strNode, QJsonObject* pOut, int* pToolType, QString* pErr) const;
    // 20261007 ZJH 改精定位的一个值：校验 → 写 fine → 写回品种模板（bMirror 假 = 只写缓冲，写回由调用方安排：对位指令进行中要推迟，评审 m9）
    bool setFineValue(const QString& strStation, const QString& strNode, const QString& strPath, const QJsonValue& value, QString* pErr, bool bMirror = true);

    // ---- 20261007 ZJH P2-5a 评审 M6：一份模板的相机参数与调机态工作图的取图变换参数 ----
    BvSlotCamera slotCamera(const QString& strStation, const QString& strNode, const BvSlotRef& r) const;   // 20261007 ZJH 查不到 bKnown 假
    // 20261007 ZJH 调机态把相机原图变换成工作图用的节点参数（写过的 + 规格缺省）：写回目标那一份开了模板级 Gamma、且工位开了按模板切曝光时，
    // gamma 换成那一份的值（产线拍这一份时用的就是它，训练图要与之同口径）；其余照节点
    QVariantMap workImageParams(const QString& strStation, const QString& strNode) const;
    // 20261007 ZJH 写回目标那一份开了模板级曝光 / 增益时的提醒（「该模板在产线按曝光 X / 增益 Y 取图……」）；没开空串。
    // 20261007 ZJH P2-5a 复审 Minor 8：开了模板级 Gamma 时再说一句口径差异（训练按这一份自己的 Gamma、产线按指令起始候补的 Gamma 并跨指令沿用，D-209）
    QString cameraHint(const QString& strStation, const QString& strNode) const;
    // 20261007 ZJH P2-5a 评审 m1：写回目标那一份的品种在这个位置还缺不缺对位方式要的辅助点（钩子没接 / 不缺空串）
    QString auxWarning(const QString& strStation, const QString& strNode) const;
    // 20261007 ZJH P2-5a 评审 m9：这个节点所在 BV 工位的对位引擎在执行指令
    bool engineBusy(const QString& strStation, const QString& strNode) const;
    // 20261007 ZJH P2-5a 评审 M3：模板设置窗口（不是主界面「BV 模板」条）里这个键能不能改：按品种的 BV 节点，模板级键与 products / editSlot
    // 以及训练 / 掩模按钮一律只读——那个窗口没有 R-119 取图变换、也不知道缓冲属于哪一份。交回不能改的原因（空 = 能改）。
    // 20261007 ZJH P2 收口 m1：取图变换生效（fnTransferActive）的 BV 节点，不分品种也锁训练 / 掩模（训练图要在变换后的图上做）
    QString setupWindowLockReason(const QString& strStation, const QString& strNode, const QString& strKey) const;
    // 20261007 ZJH P2 收口 M4（D-214）：取图变换是位置级的——节点 strNode 的变换键 strKey（空 = 八个都看）改了之后，把它的有效值同步到同一位置工位里
    // 对位配置登记的其余 BV 粗定位节点（目标 / 对象 / 标定 / 虚拟对象；每个节点一次批量 setParams，只写不同的键）。
    // 不是变换键、节点没映射在对位配置里、钩子没接：什么都不做返回真。*pSynced 交回同步了的节点名；写失败返回假并点名
    bool syncTransfer(const QString& strStation, const QString& strNode, const QString& strKey, QStringList* pSynced, QString* pErr);

private:
    QVariant effectiveParam(const QString& strStation, const QString& strNode, const QString& strKey) const;   // 20261007 ZJH 写过 / 缺省
    // 20261007 ZJH 一份模板（JSON / 参数表）→ 规范化的模板参数（缺键填缺省、单键钳位、枚举越表拒绝）
    bool normalizeTemplate(const QVariantMap& raw, QVariantMap* pOut, QString* pErr) const;
    bool checkTemplate(const QVariantMap& tpl, QString* pErr) const;    // 20261007 ZJH 单键 + 跨键
    // 20261007 ZJH 一份模板与缓冲不同的键（规范化之后比；要写进缓冲的值）。规范化失败返回假
    bool flatDiff(const QString& strStation, const QString& strNode, const QVariantMap& tpl, QVariantMap* pDiff, QString* pErr) const;
    // 20261007 ZJH 把目标 r 载入缓冲并记 editSlot：只写不同的键，与记账合成**一次批量写**（评审 M1：工位只入队一份参数；评审 M5：审计一条
    // 「编辑目标切到 …」）。不先写回：调用方已经写回过、或刚改过品种模板、原目标已不在。pWrote（可空）= 真的写过；pDropped（可空）= 被盖掉的缓冲键
    bool loadTarget(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr, bool* pWrote = nullptr, QStringList* pDropped = nullptr);
    // 20261007 ZJH 记过账才写回（换目标 / 新建 / 清候补之前用：没记过账的缓冲不属于任何一份，没有可写回的）
    bool mirrorIfRecorded(const QString& strStation, const QString& strNode, QString* pErr);
    bool writeParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr);   // 20261007 ZJH setParam 的薄壳
    bool writeProducts(const QString& strStation, const QString& strNode, const BvProductSets& sets, QString* pErr);   // 20261007 ZJH 写 products
    QString slotName(const BvSlotRef& r) const;   // 20261007 ZJH 报错里的「品种 3 · 候补 1」

    vision::Solution&           m_solution;   // 20261007 ZJH 方案（写回）
    const vision::ToolRegistry& m_registry;   // 20261007 ZJH 注册表（规格）
    BvTemplateHooks             m_hooks;      // 20261007 ZJH 组合根注入
};

// 20261007 ZJH 两份模板参数逐键相同（数按值比，805 与 805.0 相同；区域按四个角；精定位文本去首尾空白比）。只看 lstKeys 里的键
bool bvSameTemplate(const QVariantMap& a, const QVariantMap& b, const QStringList& lstKeys);

// ---- 20261007 ZJH 「改模板」入口（BV UI-24 视图右键改模板的 Quartz 形态）：一个 BV 工位里每个位置映射了哪些 Mark 节点 ----
struct BvTemplateEntry {
    int     nPosition = 0;   // 20261007 ZJH 位置号（0 起）
    QString strKind;         // 20261007 ZJH 「目标」「对象」「标定」「虚拟对象」
    QString strStation;      // 20261007 ZJH Quartz 工位
    QString strNode;         // 20261007 ZJH 定位节点
};
// 20261007 ZJH 方案 align 段里 BV 工位 strWorkstation 的全部入口（按位置号、目标 / 对象 / 标定 / 虚拟对象的顺序；没映射的不列）
QVector<BvTemplateEntry> bvTemplateEntries(const QJsonObject& alignSegment, const QString& strWorkstation);
QString bvTemplateEntryLabel(const BvTemplateEntry& e);   // 20261007 ZJH 菜单上的一行：「位置 1 · 目标（节点名）」

// ---- 20261007 ZJH P2-5a 评审 Minor：「BV 模板」条与「改模板」入口的几处判断与话术（纯函数，测试进程里直接核）----
// 20261007 ZJH m5：「改模板」入口两道权限都过了才切调机态。bInSetup = 已在调机态（不问进调机）；fnRequireEnterSetup / fnRequireEditParams
// 按顺序问（会弹登录框提权），前一道不过不问后一道。返回真 = 都过了，调用方这时才切调机态（取消登录不应停在调机态）
bool bvTemplateEditGate(bool bInSetup, const std::function<bool()>& fnRequireEnterSetup, const std::function<bool()>& fnRequireEditParams);
// 20261007 ZJH m11 / m6：「删除本品种模板」第一下的确认话——「品种 N」放句首（状态行窄，省略号吃掉的是句尾）；bLast = 这是最后一个品种的模板，
// 如实说删掉之后节点不分品种、下面这套参数成了所有品种共用的模板
QString bvRemoveProductAsk(int nProduct, bool bLast);
// 20261007 ZJH m11：「清掉这个候补」第一下的确认话（「品种 N」放句首）
QString bvClearSlotAsk(int nProduct, int nSlot);
// 20261007 ZJH 评审 M4：不分品种的节点点「新建」第一下的确认话——点名「将为品种 1…N 生成按品种模板」。
// 20261007 ZJH P2-5a 复审 Minor 7：区分「拷当前」（bCopy 真：全部品种各拷一份现在这套）与「BV 缺省」（bCopy 假：nRequested 那个品种改用 BV 新建缺省、
// 没有训练图，句首点名「品种 k 改用 BV 缺省、产线拍它会报未训练」）。nRequested < 0 按拷当前说
QString bvConvertAsk(const QVector<int>& vecProducts, bool bCopy = true, int nRequested = -1);

}  // namespace quartz::ui
