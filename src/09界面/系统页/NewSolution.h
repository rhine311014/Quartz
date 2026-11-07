#pragma once
// ============================================================================
// 20261023 ZJH P2-a2 新建方案（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2、§2 P2a-6）。
// 「新建方案」框交来方案名、第一个配方名与工位表：先在内存里搭一份方案（检测行 Solution::addStation、对位行 createAssemblyStation），
// 再落成两级文件（flows/<方案>.flow.json + <配方>.recipe.json，不写老的单文件格式）。
// 运行窗口随后 rescan（配方号扫描时写死，ADR 0028）+ openPath 切过去；本模块不碰运行时、不重装。
// 20261024 ZJH 从 10应用 挪到这里：「新建方案」框（NewSolutionDialog）要调它，界面层调不到可执行程序里的代码。
// ============================================================================
#include "AsmCreate.h"     // 20261107 ZJH S1 assembly::AsmAlignMode：对位行的对位方式
#include "AssemblyDef.h"   // assembly::AsmPosition（对位行的拍照位置表）
#include "RecipeDoc.h"     // vision::RecipeDoc（writeNewSolutionWith 的配方写法）
#include "Solution.h"      // vision::Solution

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace quartz::ui {

// 20261023 ZJH 工位表的一行
struct NewStationRow {
    bool bAlign = false;        // 真 = 对位工位（装配工位），假 = 检测工位
    QString strName;            // 工位名
    QStringList lstCameras;     // 相机（至少一台；检测：20261026 ZJH P2-c1 起每台都拍、一次触发凑齐每台一帧；对位：拍照位置按点轮流分给它们）
    // 20261107 ZJH S1（用户 11-07「我的产品上有两个 mark 这样都做不了」）：对位的「对位方式 + Mark 数」替代原来的拍照位置数——
    // 缺省（主控 11-07 定）对治具上的固定 Mark、2 个 Mark（原缺省 4 个位置 = 两点目标 / 对象，同一张表）；对基准 + 1 = 原来的上料定位
    assembly::AsmAlignMode eAlignMode = assembly::AsmAlignMode::Fixture;
    int nMarks = 2;             // 对位：Mark 数（1–asmAlignMaxMarks；一个 Mark = 一个点）
    // 20261103 ZJH P5（原型 stationDialog）：对位的工艺模板（guide 引导对位 / place 贴装 / pick 只拾取；空 = 引导对位）与运控平台（xyd / uvw / dxy / robot；空 = XYθ）
    QString strTemplate;
    QString strPlatform;
    // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：这一行的图像来源（camera / folder / file；
    // 空 = 按新建方案框整表那一项）与路径。检测行写进它的每个图像源，对位行写进它名下每个位置工位的图像源
    QString strImageSource;
    QString strImageFile;
};

// 20261023 ZJH 「新建方案」框交来的全部
struct NewSolutionSpec {
    QString strSolution;              // 方案名（= 流程名 = 流程文件名，不许含文件名里不许有的字符）
    QString strRecipe;                // 第一个配方名
    QVector<NewStationRow> vecRows;   // 工位表（至少一行）
    // 20261102 ZJH P4-2：检测工位图像源的来源（"camera" / "folder" / "file"；空 = 相机，同算子缺省）与路径（相机来源不写）
    QString strImageSource;   // 20261102 ZJH 来源：camera / folder / file（空 = 相机）
    QString strImageFile;     // 20261102 ZJH 路径：图片文件夹 = 目录，单张图片 = 文件（相机来源不用）
};

// 20261023 ZJH 工位表 → 内存方案。oCameraCatalog = 相机目录（本机认得的相机：当前方案的 cameras 段、设备窗口发现的）：用到的相机连品牌 / 序列号一起抄，
// 目录里没有的名字记成模拟相机（品牌 Sim——装配工位要求相机在方案里，没有现场也能先跑）。对位行的运动输出一律模拟（新方案还没有通信段）。
// 任一行拒了整份不成，*pErr 写第几行、为什么；整表搭完再查一遍共用相机的触发冲突（与行的先后无关）。
// 试搭不记审计（20261024 ZJH 评审 A-2：拒了不留假记录）；成功 *pOut 是一份干净（不脏）的方案
bool buildNewSolution(const NewSolutionSpec& spec, const QJsonObject& oCameraCatalog, vision::Solution* pOut, QString* pErr);

// 20261024 ZJH P2-a3：「新建方案」框的每一行与左栏「＋ 加工位」共用的检查与搭法
QStringList cleanCameraNames(const QStringList& lstCameras);   // 20261024 ZJH 相机名去首尾空白、去空名、去重（保持先后）
// 20261104 ZJH P5-5 新检测工位的每个图像源带上来源与路径（folder / file；空或 camera 不写 = 算子缺省相机采集）——新建方案框与加工位框共用
void applyImageSource(vision::StationDef* pStation, const QString& strSource, const QString& strFile);
// 20261026 ZJH P2-c4：新建方案 / 加工位的相机格里一次填多台——按顿号、逗号、分号（中英文）切开，再按 cleanCameraNames 清。
// 评审 I4：整格（去首尾空白）正好是目录里的一个名字时不切（手改 / 导入的方案里相机名可能带这些字符：切开会静默变成两台模拟相机）
QStringList splitCameraNames(const QString& strText, const QStringList& lstKnown = {});
QString newStationRowProblem(const NewStationRow& row);         // 20261024 ZJH 一行的问题（名字带「/」、没相机、对位方式没选 / Mark 数越界）；没有交回空（空名、重名由方案查）
// 20261024 ZJH 对位行的装配定义：缺省 + 拍照位置表、运动输出模拟；20261103 ZJH P5 再按工艺模板与运控平台换（空 = 缺省；上料定位只认引导对位）。
// 20261107 ZJH S1：位置表按「对位方式 + Mark 数」生成（assembly::asmAlignPositions：点按 lstCameras 轮流分）——对基准建成上料定位那一套（引导对位、开环、不复检）；
// 工艺模板照旧：只拾取不论方式都照拾取建（目标 / 对象行收起、加料行），贴装对对治具 / 对另一件生效；方式 / N 不合规矩时位置表空（调用方先过 newStationRowProblem）
assembly::AssemblyDef newAlignDef(assembly::AsmAlignMode eMode, int nMarks, const QStringList& lstCameras, const QString& strTemplate = QString(),
                                  const QString& strPlatform = QString());

// 20261023 ZJH 落盘：<配方目录>/flows/<方案名>.flow.json + <配方目录>/<配方名>.recipe.json。配方目录要已经在；两份都不许覆盖已有文件（先都查过再写），
// 配方那份写不成就把刚写的流程文件删掉（不留半套）。成功记一条审计「新建方案/<方案名>」，*pRecipePath 交回配方文件路径
bool writeNewSolution(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, QString* pRecipePath, QString* pErr);

// 20261024 ZJH 评审 A-7：同 writeNewSolution，只是配方那份交给 fnSaveRecipe 写——用例拿它造「流程写成了、配方写不成」核回滚（产品代码走上面那个）
using RecipeSaveFn = std::function<bool(const vision::RecipeDoc& doc, const QString& strPath, QString* pErr)>;
bool writeNewSolutionWith(const vision::Solution& sol, const QString& strRecipeDir, const QString& strRecipe, const RecipeSaveFn& fnSaveRecipe,
                          QString* pRecipePath, QString* pErr);

// 20261024 ZJH 「新建方案」框的缺省名字：strPrefix + N（N 从 1 起），取第一个不在 lstTaken 里的（如「工位1」已有就给「工位2」）
QString nextFreeName(const QString& strPrefix, const QStringList& lstTaken);

// 20261024 ZJH 对位行按点分相机（原型「按点分配空闲相机」）：nPoints 个点各要一台——先挑相机目录里没被别的行占的（lstKnown 按顺序），
// 不够再按 strPrefix + N 起新名字（避开 lstKnown 与 lstTaken；新名字落成模拟相机）。建好后在拍照位置表里逐行改
QStringList autoAlignCameras(int nPoints, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix);

// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：检测行的相机 = 相机格里填的（可填多台，切法同 splitCameraNames）按台数 nCount 补齐——
// 补的先挑目录里空着的（不在 lstTaken、不与格里重名），不够再起 strPrefix + N 的新名字（同 autoAlignCameras）。格里填的比台数多时按格里的
QStringList inspectionCamerasOf(const QString& strText, int nCount, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix);

// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 14）：
// 「新建方案」框检测行的相机小签 → 这一行的相机（与 lstSlots 一一对应、先后不变）。写了名字的小签原样（去首尾空白）；
// 空串 = 「空着（之后再接）」：起 strPrefix + N 的新名字，避开相机目录 lstKnown、lstTaken（各行明写的与前面行起好的）、本行的其余小签与本行先起的——
// 新名字不在目录里，buildNewSolution 把它建成模拟相机，建好后在图像源里接真相机
QStringList slotCamerasOf(const QStringList& lstSlots, const QStringList& lstKnown, const QStringList& lstTaken, const QString& strPrefix);

}  // namespace quartz::ui
