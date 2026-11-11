#pragma once
// 20260920 ZJH 多模板清单的**纯逻辑层**（用户 09-20「把多模板一起做进来」）。
//
// 背景：轮廓匹配的 `templates` 参数是一串 JSON 数组，一个节点挂几份模板。算子侧
// （ShapeMatchParams::templateList）已经会读它了，但现场要在属性表里**手敲 JSON** ——
// 对一条 HMI 线来说那等于这个功能不存在。本层是给界面用的读写与校验，不含任何 QWidget，
// TestTemplateList.cpp 离屏钉住每一条规则。
//
// 20260920 ZJH 为什么界面这边要再写一份解析，而不是复用算子的 ShapeMatchParams：
// 那个类住在**算子插件**里（src/06检测工具/02形状匹配），界面不链接它，也不该为了读一串 JSON
// 去把插件拖进来。代价是两份实现必须对同一套键名负责——所以键名在本文件集中成具名常量，
// 且 TestTemplateList.cpp 里有一条用例逐字比对算子侧认的那六个键，改了一边另一边会红。
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <functional>   // 20261111 ZJH S3c：取名回调

namespace quartz::ui {

// 20260920 ZJH 一份模板。字段与算子侧 ShapeMatchParams::TemplateEntry 一一对应——
// 那边多一个 Rect1 是算子自己的几何类型，界面这边用 QVariantMap 表示 ROI（与 modelRoi 参数同构，
// 直接能塞回 setParam，不必来回转一道）
struct TemplateItem {
    QString     strName;          // 模板名。它是 HALCON 的 model_identifier，必须非空且两两不同
    bool        bOn = true;       // 勾选 = 参与训练与查找。缺键按 true（手写 JSON 少打一个键不该让模板静默消失）
    QString     strRefImage;      // 这一份的参考图。资产主干名按它推，所以两份不能指同一张
    QVariantMap roiModel;         // 模型区 {r1,c1,r2,c2}
    QString     strMaskFile;      // 掩模（可选）
    QString     strClutterFile;   // 负区域（可选）
    // 20261011 ZJH Q2c-T1：这一份的原点十字（参考图坐标，算子侧 TemplateEntry 的 bHasOrigin / dOriginRow / dOriginCol）。
    // 键在才算设过——(0,0) 是参考图左上角，是合法位置，不能拿「值为 0」当没设
    bool        bHasOrigin = false;   // 设过原点
    double      dOriginRow = 0.0;     // 原点行（像素）
    double      dOriginCol = 0.0;     // 原点列（像素）
};

// 20260920 ZJH 键名集中成函数而不是散落的字面量：写错一个字母要在编译期就显形，
// 不能变成运行期「界面看着填了、算子读不到」。与 ModelSetup.h 里 keyRefImage() 那套同一种处理
QString keyTemplates();     // "templates"：整串 JSON 住在这个参数键上

// ---- 读 ----
// 20260920 ZJH 把参数里那串 JSON 翻成条目表。**空串 = 单模板 = 空表**（不是错误）。
// 解析失败（不是数组、JSON 有语法错）返回空表并把原因写进 pErr——界面据此提示而不是静默清空，
// 「打开一个手敲坏了的方案，清单显示为空，保存后用户的模板就真没了」是这里最该防的事
QVector<TemplateItem> parseTemplates(const QString& strJson, QString* pErr = nullptr);

// ---- 写 ----
// 20260920 ZJH 序列化必须**规范且稳定**：同一份条目表任何时候都得到逐字相同的串，
// 且 serialize(parse(x)) 对本层产出的 x 逐字恒等。理由是算子侧 modelBuildInputsDiffer 比的是
// **整串**——序列化不稳定的话，光是打开一次建模页、什么都不改，也会被判「建模输入变了」。
// 做法：键顺序固定（name/on/refImage/modelRoi/maskFile/clutterFile），空的可选键**不写**，
// Compact 输出（不带缩进与换行）
QString serializeTemplates(const QVector<TemplateItem>& vecItems);

// ---- 新建一份时的名字 ----
// 20260920 ZJH 在现有清单里挑一个没被占用的名字：strBase、strBase2、strBase3……
// 从 2 开始而不是 1：第一份就叫「模板」而不是「模板1」，两份时是「模板」「模板2」。
// 名字唯一是 HALCON 的硬要求（标识重复会在查找时抛异常），所以这件事不能交给用户自觉
// 20261111 ZJH S3c（评审 N2）：fnTaken 非空时，它说「已被占」的名字也跳过（盘上还留着该名字的版本清单——新模板不能接手别人的历史）；
// 与清单里某一份落在同一个版本文件（名字净化后、不分大小写相同）的名字同样跳过
QString uniqueName(const QVector<TemplateItem>& vecItems, const QString& strBase, const std::function<bool(const QString&)>& fnTaken = nullptr);

// ---- 校验 ----
// 20260920 ZJH 与算子侧 ShapeMatchParams::fromSet 的跨键校验**同一套规则**，提前到界面这一层：
//   · 名字非空、两两不同（HALCON 标识的硬要求）
//   · 名字不能是 "all" / "best"（HALCON MatchSelector 的保留词，用作标识会在查找时被当成选择器）
//   · 参考图**主干名**两两不同（资产按主干名落盘，撞名会三份资产互相覆盖）
//   · 表为空时返回 true —— 空表的含义是「回到单模板」，由调用方把参数写成空串，不是错误
// 提前校验的意义不在于多一道保险，而在于**报错的位置**：让用户在点「确定」时就看到
// 「模板名重复」，而不是保存之后在流程里看到一句 HALCON 英文异常
bool validateList(const QVector<TemplateItem>& vecItems, QString* pErr);

// 20260920 ZJH 参考图路径 → 资产主干名（去掉最后一个扩展名）。与算子侧 assetStemOf 同一套规则：
// 两边口径一偏，界面放行的清单到了算子那里会被拒，用户看到两句互相矛盾的话
QString assetStemOfRef(const QString& strRefImage);

// ---- 20260920 ZJH 清单的两条**决策**。放在这一层而不是窗口里，是因为它们是判断、不是摆控件：
// 住在 QWidget 里就只能靠起一个 GUI 进程来验，而本项目的测试进程是 QCoreApplication
// （构造任何 QWidget 会当场 abort）。抽出来之后两条都能离屏钉死，窗口只剩 Qt 管道。----

// 把「当前正在编辑的那一份」（平键里的内容）写回第 nIndex 份。
// nIndex 越界或清单为空时**原样返回** —— 调用方在每次刷新时都会走这条路，
// 越界不是异常情况而是常态（清单可能刚被删短），不该在这里报错或崩
QVector<TemplateItem> mirrorFlatInto(const QVector<TemplateItem>& vecItems, int nIndex, const TemplateItem& flat);

// 20260925 ZJH **平键（编辑缓冲）此刻属于清单里的哪一份**。换目标节点（开窗、节点栏切换）时必须先按它
// 重定「正在编辑第几份」，然后才允许任何一次镜像——镜像是无条件的（每次刷新都把平键写回当前那份），
// 当前那份一旦认错，平键里别人的参考图与模型区就会盖掉它。
// 09-25 实测事故：用户的轮廓匹配挂着「模板」（停用）与「模板2」（启用），平键是最后编辑的模板2；
// 窗口的下标从 0 开始、开窗从不重定，于是**一打开**就把模板2 的参考图与模型区抄进了「模板」，
// 两份参考图主干相同 → 算子拒收 → 整个工位起不来；关窗时「脏则存」把它写进了配方。
// 判据：四个编辑字段全等的第一份；没有全等的，退一步按参考图认（参考图主干两两不同是清单的硬约束，
// 参考图能唯一认出一份——例如模型区在别处被改过）；都认不出返回 -1（调用方应按清单重载平键，
// 不能反过来：多模板时跑的是清单，平键只是缓冲）
int flatOwnerIndex(const QVector<TemplateItem>& vecItems, const TemplateItem& flat);

// 「新增」一份。两条规则都必须在这里，不能交给调用方自觉：
//   · 清单**原本为空**（单模板节点）时，先把 flat 收成第一份 —— 否则一个已经建好模的节点
//     点一下「新增」，清单里只剩那个空白的新模板，原来那份模型就从清单里消失了
//     （多模板模式下算子只读清单），用户的感受是"我点了新增，原来的模板没了"；
//   · 新的那一份**不带参考图** —— 抄一份现成的路径过来就是两份撞同一个资产主干名，
//     三份资产互相覆盖，而且正好被 validateList 拦下。留空，等用户画区域时再存一张新的。
// roiDefault 是算子规格里的模型区缺省（调用方从 ParamSpec 取），给新的那份当初值
QVector<TemplateItem> addTemplate(const QVector<TemplateItem>& vecItems, const TemplateItem& flat,
                                  const QVariantMap& roiDefault, const std::function<bool(const QString&)>& fnTaken = nullptr);

// ---- 20260930 ZJH 主界面就地改模板（用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」）----
// 调机态主界面不开「模板设置」窗口就训练 / 改掩模 / 框模型区。多模板时算子只读清单、平键只是编辑缓冲，
// 窗口每次刷新都把平键镜像回「当前那一份」，主界面没有这一步——不补的话，主界面上的改动写进平键就不生效，
// 训练还会存成不带模板名的参考图，下次开窗认不出是哪一份、被按清单重载掉（改动静默丢失）。
// 所以主界面每次动手前先问「这次改的是清单里哪一份」，动完再把平键镜像回那一份

// 主界面这一次要改的是哪一份模板
struct InlineTemplateTarget {
    bool    bMulti = false;   // 真 = 清单非空（多模板），改完要镜像回清单；假 = 单模板，平键就是算子读的那份
    int     nIndex = -1;      // 平键属于第几份；单模板或认不出时为 -1
    QString strName;          // 那一份的名字（参考图 / 掩模文件名要带上它，各存各的）；单模板为空串
    QString strWhyNot;        // 非空 = 不能在主界面改（清单坏了 / 平键认不出是哪一份），原因给人看
};
// strTemplatesJson = 节点的 templates 参数原文；flat = 此刻的平键（参考图 / 模型区 / 掩模 / 负区域）。
// 认的规则与窗口开窗时同一个 flatOwnerIndex；认不出**不猜**——猜错了就把这份的改动写进别的模板
InlineTemplateTarget inlineTemplateTarget(const QString& strTemplatesJson, const TemplateItem& flat);

// 把平键镜像回第 nIndex 份，得到新的 templates 原文。返回真 = 清单确实变了（*pNewJson 是要写的新串）；
// 假 = 没变 / 下标越界 / 原文解析不了，调用方什么都不写。比较的是**规范化之后**的两串：
// 手敲的 JSON 与本层序列化的写法不同，逐字比会把「什么都没改」判成改了，白白置脏、触发一次重训判定
bool mirrorFlatJson(const QString& strOldJson, int nIndex, const TemplateItem& flat, QString* pNewJson);

}   // namespace quartz::ui
