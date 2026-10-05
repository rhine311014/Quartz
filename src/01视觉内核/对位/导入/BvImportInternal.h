#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器的内部分工（只给 导入/ 下的几个 .cpp 用，不是公共接口）。
//   BvImportSystem.cpp       Config.xml（系统级）与平台表（UserCustomPlatformInfo / DefaultPlatformInfo / 内置 M2 表）
//   BvImportWorkstation.cpp  WS<g>/WorkStationConfig.xml：平台本体、中间平台、位置、通信（含协议号映射）、平台选项
//   BvImportJobs.cpp         Jobs.xml、Job.xml、Camera.xml、SearchData.xml、模板目录
//   BvImportCalib.cpp        JobCalibs.xml、JobCalib.xml、CalibMoveImagePos.xml
//   BvConfigImporter.cpp     编排、通道合并、整体自检、不支持项裁决、落盘对换
// ============================================================================
#include "BvConfigImporter.h"   // 公共类型：选项、结果、模板记录
#include "BvXmlTree.h"          // BvXmlNode / BvXmlIn
#include <QJsonObject>          // 原样保留与通道草稿
#include <QString>              // 路径与报错
#include <QStringList>          // 不支持项标识、显示名
#include <QVector>              // 平台表

namespace quartz::align::bvimport {

// 20261005 ZJH 一次导入的上下文
struct Ctx {
    QString strRoot;                          // 20261005 ZJH VSConfig 目录（绝对、规范化）
    const BvImportOptions* pOpt = nullptr;    // 20261005 ZJH 导入选项
    BvImportReport* pReport = nullptr;        // 20261005 ZJH 报告

    // 20261005 ZJH 相对路径 → 绝对路径
    QString abs(const QString& strRel) const;
};

// 20261005 ZJH 系统级（Config.xml）读到的东西
struct SystemInfo {
    AlignSystemConfig sys;                 // 20261005 ZJH 进 align.system 的部分（倍率、发送延时、品种数、CheckModeOnly、原样保留）
    int nCurSystem = 0;                    // 20261005 ZJH CurSystemIndex（越界时 BV 静默按 0，平台表那里处理）
    bool bCustomNameEnable = false;        // 20261005 ZJH PlatformCustomNameEnable：启用工位自定义名
    QStringList lstCustomNames;            // 20261005 ZJH PlatformCustomName1..6（下标 = 系统内工位序号）
};

// 20261005 ZJH 平台表的一行（一个 BV 工位的拓扑；SysPlatformInfo 里 P1 用到的键 + 其余原样）
struct PlatformRow {
    int nInSystem = 0;              // 20261005 ZJH 系统内序号 j（Platform<j>）
    int nGlobal = 0;                // 20261005 ZJH 全局序号 g = 系统偏移 + j（工位目录 WS<g>，07 §2.5）
    QString strName;                // 20261005 ZJH PlatformName（样例为空，显示名另取 Config.xml 的自定义名）
    int nMidType = 0;               // 20261005 ZJH MidPlatformType（物理中间平台，0..14）
    int nPosNum = 2;                // 20261005 ZJH PosNum（结构缺省 2）
    int nCamNum = 1;                // 20261005 ZJH CamNum（结构缺省 1）
    int nCamPlatType = 0;           // 20261005 ZJH CamPlatformType（0 SepFix…）
    bool bShareCam = false;         // 20261005 ZJH ShareCamSystem
    int nTargetMove = 0;            // 20261005 ZJH AlignerTargetMoveType（结构缺省 0 不随平台）
    bool bSeparate = false;         // 20261005 ZJH TargetObjectCamSeparate
    bool bExtEnable = false;        // 20261005 ZJH EnableMultiCalibExtension
    int nExtNum = 0;                // 20261005 ZJH MultiCalibExtensionMaxNum
    bool bFaChd = false;            // 20261005 ZJH EnableProductFaChd：大小品种
    bool bMultiComm = false;        // 20261005 ZJH EnableMultiComm：第二通信口
    bool bShareComm = false;        // 20261005 ZJH ShareCommEnable：与同组工位共用一个通信口（一条连接）
    int nShareCommIndex = -1;       // 20261005 ZJH ShareCommIndex：共享组编号（同组相同即可，结构缺省 −1）
    QString strWhere;               // 20261005 ZJH 出处（file#path，报告用）
    QJsonObject raw;                // 20261005 ZJH 没用到的键原样（进工位 extra["bvPlatformTable"]）
    QStringList lstUnsupported;     // 20261005 ZJH 这一行里 P1 不支持的开关（BV 键名）

    // 20261005 ZJH 生效的多标定扩展数（启用才算，S-CFG-15 的槽数 = N ×（1 + 扩展数））
    int extensionNum() const { return bExtEnable ? nExtNum : 0; }
    // 20261005 ZJH 工位目录相对路径 WS<g>
    QString wsDir() const { return QStringLiteral("WS%1").arg(nGlobal); }
};

// 20261005 ZJH 读 Config.xml。缺文件 = 不是 VSConfig 目录（报错）
bool readSystemConfig(Ctx& ctx, SystemInfo* pOut, QString* pErr);
// 20261005 ZJH 读当前系统的平台表（UserCustomPlatformInfo.xml → DefaultPlatformInfo.xml → 内置 M2 表，07 §4.5）
bool readPlatformTable(Ctx& ctx, const SystemInfo& sys, QVector<PlatformRow>* pOut, QString* pErr);

// 20261005 ZJH 一个工位的 PLC 通道草稿（方案 comm 段里一条通道的传输与帧；同端点的在编排层合并）
struct ChannelDraft {
    bool bValid = false;           // 20261005 ZJH 协议号能映射（P1 支持）才有通道
    QJsonObject transport;         // 20261005 ZJH transport 子对象（tcpClient / serial / udp）
    QJsonObject protocol;          // 20261005 ZJH protocol 子对象（pcLinkBv / mc3e）
    QString strAddrPrefix;         // 20261005 ZJH 地址区前缀（DM / EM / D）
    QString strDescribe;           // 20261005 ZJH 一句话描述（报告用，如「tcpClient 127.0.0.1:40001，pcLinkBv，DM」）

    // 20261005 ZJH 合并用的签名（同签名 = 同一 PLC 端点）
    QString signature() const;
};

// 20261005 ZJH 读 WS<g>/WorkStationConfig.xml，填好工位结构配置（名字、平台、位置、通信、选项）与通道草稿
bool readWorkstation(Ctx& ctx, const SystemInfo& sys, const PlatformRow& row, AlignWorkstationConfig* pWs, ChannelDraft* pChannel,
                     QString* pErr);

// 20261005 ZJH 标定总表（JobCalibs.xml）读到的东西
struct CalibTableInfo {
    int nCount = 0;           // 20261005 ZJH JobCalibNum
    int nCurrent = 0;         // 20261005 ZJH CurIndex
    QStringList lstNames;     // 20261005 ZJH 每个标定方案的名字（下标 = 方案号；ChdJobCalibName）
};
// 20261005 ZJH 读 JobCalibs/JobCalibs.xml（必需；BV 读不到会静默重建，X-15）
bool readCalibTable(Ctx& ctx, const PlatformRow& row, CalibTableInfo* pOut, QString* pErr);
// 20261005 ZJH 读 JobCalibs/NNN/JobCalib.xml（+ CalibMoveImagePos.xml、标定模板目录）成一份标定记录
bool readCalibRecord(Ctx& ctx, const PlatformRow& row, const AlignWorkstationConfig& ws, int nIndex, const QString& strName,
                     AlignCalibRecord* pOut, QVector<BvTemplateRef>* pTemplates, QString* pErr);

// 20261005 ZJH 读一个工位的全部运行数据（品种表、每品种 Job / Camera / SearchData / 模板、标定），按 BV 启动规则补齐品种数；
// 顺带把模板目录里出现过的候补号填进位置映射的 Mark 引用（*pWs 的 vecPositions）
bool readStoreData(Ctx& ctx, const SystemInfo& sys, const PlatformRow& row, AlignWorkstationConfig* pWs, AlignStoreData* pData,
                   QVector<BvTemplateRef>* pTemplates, QString* pErr);

// 20261005 ZJH 扫一个品种 / 标定目录下的模板子目录（<类>Models/Pos<k>_M<j>/Model.xml），记录到 *pTemplates 并返回本目录的记录。
// lstKinds：要扫的模板类目录名（TargetModels…）与对应类名成对出现（目录名, 类名, 目录名, 类名…）
QVector<BvTemplateRef> scanTemplates(Ctx& ctx, const PlatformRow& row, int nIndex, const QString& strDirRel, const QStringList& lstKinds,
                                     QVector<BvTemplateRef>* pTemplates);

// 20261005 ZJH 记一条「不支持」：报告里点名，标识追加进 *pCodes（写进对应层 extra["bvUnsupported"]）
void flagUnsupported(Ctx& ctx, const QString& strWhere, const QString& strCode, const QString& strMessage, QStringList* pCodes);
// 20261005 ZJH 记一条「已保留、P1 不执行」
void flagMarked(Ctx& ctx, const QString& strWhere, const QString& strCode, const QString& strMessage);
// 20261005 ZJH 把不支持项标识写进 extra["bvUnsupported"]（去重、保持顺序；空表不写）
void writeUnsupportedCodes(QJsonObject* pExtra, const QStringList& lstCodes);

}  // namespace quartz::align::bvimport
