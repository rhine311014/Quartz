#pragma once
// ============================================================================
// 20261024 ZJH P2-a5 工位改名的盘上那一层（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-13；
// 摸底 docs/superpowers/specs/2026-10-24-quartz-station-rename-survey.md）。
//   · 纯改写：资产路径（<前缀>/<工位>/…）、配方文件（键、值里的资产路径与触发目标）、界面布局（控件的 station）、模板版本清单（entry 与路径）；
//   · 盘上计划：要搬 / 拷的目录与要重写的文件先全部算好（读不了、目标已在都在这一步拒，盘上一个字节不动），
//     再依次执行，任何一步失败把已做的退回（文件写回原内容、目录搬回 / 拷出来的删掉）；执行成功交回「退回」，组合根后面存盘失败时还能整体退回。
// 组合根（StationEdit::renameStationOnLine）用它；main 与用例共用一份
// ============================================================================
#include "RecipeDoc.h"  // vision::RecipeDoc（连带 abi::ParamSet）
#include "Solution.h"   // vision::Solution

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace quartz::app {

// 20261024 ZJH 一次改名用到的名字
struct StationRenameNames {
    QString strOld;        // 原名
    QString strNew;        // 新名
    QString strOldSafe;    // 原名净化后（版本库目录按它：vision::versionStoreSegment）
    QString strNewSafe;    // 新名净化后
    QStringList lstPrefixes;   // 资产前缀（相对 recipes，如 assets、assets/φ12_大件；去重、长的在前，免得短前缀先吃掉长前缀的路径）
    // 20261024 ZJH 评审 6：受保护的根（任一配方——含别的流程——的资产目录，相对 recipes）。<前缀>/<名字> 正是某个根或它的上级时，
    // 那是一整棵配方资产树（配方「甲」的 assets/甲，工位也叫「甲」），不当工位目录搬、路径也不改
    QStringList lstProtected;
};

// 20261024 ZJH 算名字：净化名、前缀去重排序（空前缀不收）、受保护的根（去重）
StationRenameNames makeRenameNames(const QString& strOld, const QString& strNew, const QStringList& lstPrefixes, const QStringList& lstProtected = {});

// 20261024 ZJH 评审 6：相对 recipes 的这个目录是不是受保护的根或它的上级
bool isProtectedAssetDir(const QString& strRel, const StationRenameNames& names);

// 20261024 ZJH 一条相对 recipes 的路径：<前缀>/<原名>/… 或 <前缀>/<原净化名>/… 换成新的（只认整段；就是那个目录本身也换）；不是就原样。
// <前缀>/<那一段> 受保护（是一整棵配方资产树）时也原样
QString renamedAssetPath(const QString& strPath, const StationRenameNames& names);

// 20261024 ZJH JSON 值里递归换资产路径（字符串、数组、对象）；改过把 *pChanged 置真
QJsonValue renamedAssetPaths(const QJsonValue& v, const StationRenameNames& names, bool* pChanged);

// 20261024 ZJH 一个参数集里换资产路径——整个值是路径、结构化参数（QVariantMap）、值本身是一串 JSON（多模板清单）三种，
// 同「另存为新配方」拷资产的口径（RecipeManager::saveAsRecipe）。交回改了没有
bool renameAssetPathsIn(abi::ParamSet& params, const StationRenameNames& names);

// 20261024 ZJH 一份配方：键「原名/节点」→「新名/节点」；所有值里的资产路径；触发工位节点（按 solAfter——改名后的方案——里的节点类型认）的 target 原名 → 新名。
// 交回改了没有（没改不重写，不动时间戳）
bool renameStationInRecipe(vision::RecipeDoc& doc, const vision::Solution& solAfter, const StationRenameNames& names);

// 20261024 ZJH 界面布局 JSON：键 station 的值等于原名的换成新名（递归；控件的 mapProps.station、旧格式的 config.station 都是这个键）。交回改了没有
bool renameStationInLayout(QJsonObject& o, const StationRenameNames& names);

// 20261024 ZJH 模板版本清单：entry「原名/…」→「新名/…」，其余字符串里的资产路径照换（快照参数、files[].path）。交回改了没有
bool renameStationInManifest(QJsonObject& o, const StationRenameNames& names);

// 20261024 ZJH flows 目录里除 strCurrentFlow 之外的流程文件有没有叫 strStation 的工位（存图覆盖留不留旧键、资产目录搬还是拷）。读不了的流程文件算「有」（宁可多留）。
// 20261024 ZJH 评审 5：名字比较不分大小写（Windows 目录不分：别的流程的「line1」与本流程的「Line1」落在同一个目录）
bool otherFlowsHaveStation(const QString& strFlowDir, const QString& strCurrentFlow, const QString& strStation);

// 20261024 ZJH 盘上计划
struct RenameDiskPlan {
    // 20261031 ZJH 一步目录操作：搬、拷或收回源
    struct DirStep {
        QString strFrom;      // 绝对路径
        QString strTo;        // 绝对路径（上级目录不在时执行时先建）
        bool bCopy = false;   // 真 = 拷一份（别的方案也有同名工位、可能共用这个目录）；假 = 搬
        bool bFile = false;   // 20261024 ZJH 评审 8：真 = 搬 / 拷的是一个文件（标定文件）
        // 20261025 ZJH P2-b2 评审 1：真 = 收回源（目标已在、源里的东西目标里都有——撤销一次「拷出去的改名」时就是这样：
        // 别的流程也有旧名工位，当初拷到新名、旧的留着）。执行 = 删掉源；退回 = 从目标拷回来（版本清单按反方向改写回去）
        bool bDrop = false;
    };
    // 20261031 ZJH 一步文件改写：目录搬完后按新内容原子写
    struct FileStep {
        QString strPath;      // 绝对路径（目录搬完之后的位置）
        QByteArray baNew;     // 改后的内容
    };
    QVector<DirStep> vecDirs;     // 先做
    StationRenameNames dropNames;  // 20261025 ZJH P2-b2：收回源退回时把版本清单改写回源的名字用（新名 → 旧名）
    QVector<FileStep> vecFiles;   // 后做
    QStringList lstTouched;       // 给人看的：改了哪些（相对 recipes 的路径），审计与确认框用
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：其余相机的标定文件跟着改了名（键 = 相机名、值 = 新路径；没动的不在表里）
    QMap<QString, QString> mapNewCameraCalibrations;
    QString strNewCalibration;    // 20261024 ZJH 评审 8：标定文件跟着改了名——工位的 calibration 要换成它（空 = 没动）
};

// 20261024 ZJH 定计划：sib 里同一流程的其它配方（当前那份不碰参数——它在内存里、随存盘写）、每份配方（含当前那份）的布局文件、
// 各资产前缀下的工位目录（原名）与版本库目录（净化名，可能与原名不同：按角色分别搬，评审 1）、版本清单（按搬完之后的位置写）、
// 标定文件（工位的 calibration 正是 <原名>.calib.json 时跟着改名，评审 8）。别的方案也有同名工位（bCopyDirs）时共享前缀下拷而不搬。
// 目标已在（只改大小写的除外）、两处版本库合不到一起、配方 / 布局 / 清单读不了都拒（*pErr），盘上一个字节不动
struct RenamePlanInput {
    QStringList lstRecipePaths;     // 方案库里的配方文件（可以含别的流程的：读进来按 flow 分——同一流程的改写，别的流程的只用来认受保护的资产根）
    QString strFlow;                // 当前流程名
    QString strCurrentRecipePath;   // 当前这份配方（参数不碰；它的布局文件照改）
    QString strRecipeDir;           // <recipes>：资产前缀相对它
    QStringList lstPrefixes;        // 当前方案的资产前缀（assetPrefixOf）之外再给的前缀（可空）；配方各自的 assetDir 与「assets」自己加
    bool bCopyDirs = false;         // 共享前缀（「assets」与别的流程配方的资产目录）下的目录拷而不搬
    // 20261111 ZJH P4：其余相机此刻的标定文件（键 = 相机名、值 = 相对 recipes 的路径）；每台各自按 calibFileFor(工位, 相机) 的写法判跟不跟着改名
    QMap<QString, QString> mapCameraCalibrations;
    QString strPrimaryCamera;       // 20261111 ZJH P4 评审 S1：主相机（第一台）的名字——它的标定文件可能是带相机名的写法
    QString strCalibration;         // 20261024 ZJH 评审 8：改名工位此刻的 calibration（相对 recipes；空 = 没有标定文件）
};
// 20261031 ZJH 定计划：只读盘、不写盘，成功时回填计划与新旧名对照
bool planStationRename(const RenamePlanInput& in, const vision::Solution& solAfter, const QString& strOld, const QString& strNew,
                       RenameDiskPlan* pPlan, StationRenameNames* pNames, QString* pErr);

// 20261024 ZJH 执行计划：目录（搬 / 拷；只改大小写的分两步经临时名）→ 文件（原子写、留 .bak）。任何一步失败把已做的退回，交回假（*pErr 写原因）。
// 成功时 *pUndo（可空）是整体退回：组合根后面存盘失败时调它
bool applyStationRenamePlan(const RenameDiskPlan& plan, QString* pErr, std::function<void()>* pUndo);

}  // namespace quartz::app
