# comm-01 通信：协议头 / 指令表 / 寄存器基类 / CBB 通信类头（第 1 组）

> 文件缩写：`CPP.h`=VisionASM10/CommProtocolProcess.h，`CPP.cpp`=VisionASM10/CommProtocolProcess.cpp，`XYD.h`=VisionASM10/CommProtocolXYDFast.h，`XYD.cpp`=VisionASM10/CommProtocolXYDFast.cpp（实现，属 comm-CommProtocolXYDFast-01..06），`RegBase.h`=CBBInclude/CommProRegBase.h，`RegDef.h`=CBBInclude/CommProRegDef.h，`RAD.h`=VisionASM10/RegisterAddressDef.h（属 comm-02），`CmdRemark.xml`=Bin/x64/Language/CmdRemark.xml。
> 本分片全部文件已逐行读完。GBK 头文件（Delta×3、MitsFX MC1E、ModbusRTU、Omron×3、Siemens×2、Yask、YokoBinary）已转码到 `_tmp/comm01/` 后阅读。
> 关键前提：**所有 `CCommProRegXXX` 类只有头文件，实现封装在二进制 `Bin/x64/vsComm10.dll`（导入库 `CBBLib/x64/vsComm10.lib`），源码树里没有任何 `.cpp`**。帧级字节格式只能从运行日志与厂商协议规范反推（见「工作原理 §8 实证帧」）。

## 覆盖清单

### VisionASM10/CmdRemarkRes.h / .cpp
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| struct `_tagCmdRemark`(CmdRemark) | h:4-13 | 一条指令说明：指令名 + 中英文 P1/P2/备注 |
| class `CCmdRemarkRes` | h:15-30 | 五个 vector：拍照/标定/对位计算/功能/对位参数指令说明 |
| `CCmdRemarkRes::CCmdRemarkRes` | cpp:5-16 | 取 exe 目录拼 `\Language\CmdRemark.xml` 并 LoadRes |
| `CCmdRemarkRes::~CCmdRemarkRes` | cpp:19-21 | 空 |
| `CCmdRemarkRes::LoadRes` | cpp:23-142 | 解析 `<Command>` 下 5 个分组，每个子元素 tag=指令名、属性=说明 |

### CBBInclude/CommProRegBase.h
| 定义 | 起止行 | 作用 |
|---|---|---|
| 宏 `EXPORT_TEMPLATE_WRITE_REG` | 11-12 | 显式实例化 `PackWriteRegInfo_Template<Type>` 并导出 |
| 宏 `EXPORT_TEMPLATE_ANALYZE_REG` | 14-15 | 显式实例化 `AnalyzeAswReadReg_Template<Type>` 并导出 |
| struct `tagRegDataType`(RegDataType) + ctor | 21-33（ctor 27-32） | 寄存器区类型：序号/显示名/协议值 |
| enum `tagDataWordType` | 36-44 | 寄存器交互数据类型：Int16/Int32/Float/Double/Char |
| union `tagDataTypeConvert` + ctor | 46-62（ctor 57-60） | 同一内存按 int32/int64/int16/float/double/uchar 解释（ctor 置 u_Int64=1） |
| class `CCommProRegBase`（仅声明） | 64-158 | 寄存器协议基类：打包/解析读写帧、寄存器区选择、握手 |

### CBBInclude/CommProRegDef.h
| 定义 | 起止行 | 作用 |
|---|---|---|
| 宏 `VS_COMM_API` | 9-13 | dllexport/dllimport |
| enum `enumProtocolType`(ProtocolType) | 16-57 | **现行**协议类型整数值（持久化到配置） |
| 旧版 ProtocolType（整段注释） | 60-136 | 历史值，含 Omron/Delta/Siemens/Yaskawa 等 |
| enum `enumExProtocolType` | 139-148 | 扩展协议 0..5（全项目未使用） |

### CBBInclude 各 PLC 协议类头（全部 `: public CCommProRegBase`，仅声明）
| 类 | 文件:行 | 额外接口 |
|---|---|---|
| `CCommProRegCCLink` | CommProRegCCLink.h:6-37 | 无 |
| `CCommProRegDeltaModbusSerialAscii` | CommProRegDeltaModbusSerialAscii.h:19-50 | 无 |
| `CCommProRegDeltaModbusSerialRtu` | CommProRegDeltaModbusSerialRtu.h:19-67 | IO 线圈读写 6 个 |
| `CCommProRegDeltaModbusSocketTcp` | CommProRegDeltaModbusSocketTcp.h:19-67 | IO 线圈读写 6 个 |
| `CCommProRegFuJiSPHSocket` | CommProRegFuJiSPHSocket.h:17-49 | 无 |
| `CCommProRegKeyenceSerialAscii` | CommProRegKeyenceSerialAscii.h:19-51 | 无 |
| `CCommProRegKeyenceSerialPCLink` | CommProRegKeyenceSerialPCLink.h:23-55 | 无（区 DM/EM） |
| `CCommProRegKeyenceSocketAscii` | CommProRegKeyenceSocketAscii.h:19-51 | 无 |
| `CCommProRegKeyenceSocketBinary` | CommProRegKeyenceSocketBinary.h:19-51 | 无 |
| `CCommProRegKeyenceSocketPCLink` | CommProRegKeyenceSocketPCLink.h:25-72 | 覆写受保护的 _Int/_Double/_Float/_Char 打包解析 + PackReadRegInfo_Double |
| `CCommProRegMitsFXSerialAscii` | CommProRegMitsFXSerialAscii.h:19-51 | 无 |
| `CCommProRegMitsFXSocketBinaryMC1E` | CommProRegMitsFXSocketBinaryMC1E.h:19-51 | 无（死类） |
| `CCommProRegMitsQSerialAscii` | CommProRegMitsQSerialAscii.h:19-51 | 无 |
| `CCommProRegMitsQSocketAscii` | CommProRegMitsQSocketAscii.h:19-51 | 无 |
| `CCommProRegMitsQSocketBinary` | CommProRegMitsQSocketBinary.h:19-67 | 同 KeyenceSocketPCLink 的类型化覆写 |
| `CCommProRegModbusSerialAscii` | CommProRegModbusSerialAscii.h:19-50 | 无 |
| `CCommProRegModbusSerialRtu` | CommProRegModbusSerialRtu.h:19-67 | IO 线圈读写 6 个（死类） |
| `CCommProRegModbusSocketTcp` | CommProRegModbusSocketTcp.h:19-51 | 无 |
| `CCommProRegOmronSerialHostLink` | CommProRegOmronSerialHostLink.h:19-51 | 无（死类） |
| `CCommProRegOmronSocketCIP` | CommProRegOmronSocketCIP.h:19-90 | 按标签名读写 WORD/DWORD/BOOL/REAL/LREAL/STRING、会话句柄、注册/注销（死类） |
| `CCommProRegOmronSocketFins` | CommProRegOmronSocketFins.h:24-61 | 握手打包/解析（死类） |
| `CCommProRegPanaSerialMewtocol` | CommProRegPanaSerialMewtocol.h:19-50 | 无 |
| `CCommProRegSiemensModbusSerialRtu` | CommProRegSiemensModbusSerialRtu.h:19-67 | IO 线圈读写（死类） |
| `CCommProRegSiemensModbusSocketTcp` | CommProRegSiemensModbusSocketTcp.h:19-67 | IO 线圈读写（死类） |
| `CCommProRegYask` | CommProRegYask.h:7-12 | 空类（死类） |
| `CCommProRegYokoSocketAscii` | CommProRegYokoSocketAscii.h:18-49 | 无 |
| `CCommProRegYokoSocketBinary` | CommProRegYokoSocketBinary.h:17-48 | 无（死类） |

### VisionASM10/CommProtocolProcess.h
| 定义 | 起止行 | 作用 |
|---|---|---|
| struct `tagCommProtocolParam` + ctor | 17-38（ctor 19-28） | 整数化倍率、定长/变长、超时、重发次数 |
| 宏 `COMM_CMD_STRING_Fxxx`（含 MNPS/MPSB/MMVA/MMVR、GRAB、FPRD、FBPF） | 41-121 | 指令 4 字符串 |
| 宏 `COMM_CMD_STRING_Vxxx`（整段注释） | 125-199 | 旧 V 前缀指令名 |
| 宏 `COMM_CMD_STRING_VISIONxxx` | 202-286 | VISION 别名 = F 指令（同值） |
| enum `enumSysWorkCmdType` | 289-403 | 内部分发用指令类型（-1..81，不上线） |
| enum `enumSysWorkCmdValue`（双字指令值） | 410-505 | 双字模式寄存器里的指令码 |
| enum `enumVSysWorkCmdValue`（单字指令值） | 512-600 | 单字模式寄存器里的指令码 |
| enum `enumExSysWorkCmdValue`（联得双字） | 606-617 | 联得定制指令码 |
| enum `enumCmdAnsweredStatus` | 620-629 | 内部应答状态 0..5 |
| enum `enumVisionStatus` | 632-639 | 写给 PLC 的视觉状态 0..4 |
| enum `enumCmdParamOrderType` | 642-646 | 轴参数顺序 XYD/YXD |
| struct `tagCommCimDataSend`(CommCimDataSend) | 649-943 | CIM 上传开关与绝对地址 |
| `tagCommCimDataSend::tagCommCimDataSend` | 669-692 | 默认全关，地址 5000..5700 步长 100 |
| `tagCommCimDataSend::operator=` | 694-721 | 逐字段拷贝 |
| `tagCommCimDataSend::SaveModelToFile` | 723-830 | 按固定顺序 Find/Add 元素写 XML |
| `tagCommCimDataSend::LoadModelFromFile` | 832-941 | 同序读 XML |
| class `CCommProtocol`（声明） | 946-1064 | 协议基类：参数、平台、协议类型、寄存器基址、QR/AOI/CIM 地址 |

### VisionASM10/CommProtocolProcess.cpp
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| `CCommProtocol::CCommProtocol` | 21-42 | 缺省：Fast 无协议、XYD 顺序、双字、基址 0 |
| `CCommProtocol::~CCommProtocol` | 44-59 | 释放中间平台与 `m_pCommProRegBase` |
| `SetCommProtocolParam` / `GetCommProtocolParam` | 62-65 / 67-70 | 存取 CommProtocolParam |
| `SetSystemOptionConfig` / `GetSystemOptionConfig` | 74-77 / 79-82 | 存取系统选项副本 |
| `SetMidPlatformInfo` | 86-131 | 按平台类型深拷贝 XYD/XY1Y2/X1X2Y/X1X2Y1Y2，未知按 XYD |
| `GetMidPlatformInfo` | 132-135 | 返回指针 |
| `SetPlatformIndex` / `GetPlatformIndex` | 138-141 / 143-146 | 平台序号 |
| `SetPLCBaseRegAddr` / `GetPLCBaseRegAddr` | 149-152 / 154-157 | PLC 寄存器基址 |
| `SetPLCTempBaseRegAddr` / `GetPLCTempBaseRegAddr` | 160-163 / 165-168 | 临时寄存器基址 |
| `SetPLCRegType` / `GetPLCRegType` | 170-173 / 175-178 | 单字/双字模式 |
| `SetPLCRegDataTypeIndex` | 181-191 | 存序号并下发给 RegBase |
| `GetPLCRegDataTypeIndex` | 193-204 | PLC 协议时以 RegBase 为准 |
| `SetProtocolType` / `GetProtocolType` | 207-210 / 211-214 | 基类仅赋值（XYDFast 覆写） |
| `SetExProtocolType` / `GetExProtocolType`（注释） | 217-225 | 死代码 |
| `IsPlcProtocolType` | 227-230 | 基类恒 FALSE（XYDFast 覆写为 `>10`） |
| `SetServerCommInfo` | 232-263 | 深拷贝串口/网口参数并转交 RegBase |
| `SetLocalCommInfo` | 265-295 | 同上（本地端），判空写错指针 |
| `GetServerCommInfo` / `GetLocalCommInfo` | 297-320 / 323-346 | 类型一致时回拷 |
| `SetCmdParamOrderType` / `GetCmdParamOrderType` | 348-351 / 353-356 | XYD/YXD |
| 多标定/多目标开关（注释） | 358-378 | 死代码 |
| `SetQrDataRegAddr` / `GetQrDataRegAddr` | 381-384 / 387-390 | 二维码寄存器地址 |
| `SetQrDataRegAddrNum` / `GetQrDataRegAddrNum` | 394-397 / 400-403 | 二维码寄存器个数（双字时为双字个数） |
| `SetQrDataHightLowerChange` / `Get…` | 406-409 / 411-414 | 二维码高低字节交换 |
| `SetAOIDataRegAddr` / `GetAOIDataRegAddr` | 417-420 / 423-426 | 在线补偿数据地址 |
| `SetCimDataRegAddr` / `GetCimDataRegAddr` | 428-431 / 434-437 | CIM 地址整体存取 |
| `AnalyzeAswDrivePlatformMoveToAbsPos`（注释） | 441-463 | 旧串口 `&TARnn\` 应答解析，死代码 |
| `AnalyzeAswGetCamPlatformAbsPos`（注释） | 466-505 | 旧 `&TCG…nn\` 解析，12 字符/轴，÷10000 |
| `AnalyzeAswDriveCamPlatformMoveToAbsPos`（注释） | 508-530 | 旧 `&TCRnn\` |
| `PackDriveCamPlatformMoveToAbsPos`（注释） | 534-594 | 旧 `&TCR` + 每轴 `±%011.0lf`(×10000) |
| `CCommProtocol::IsStringNumerical` | 596-629 | 判定字符串是否为数（允许 ± . E） |

### VisionASM10/CommProtocolXYDFast.h
| 定义 | 起止行 | 作用 |
|---|---|---|
| `tagRGSTParam`（注释） | 18-56 | 联得基准注册，死代码 |
| `FBPFParam`/`FCCI_LDParam`/`FACO_LDParam`/`FCHB_LDParam`/`SNAPParam`/`CALBParam`/`RSETParam`/`FPRDParam` | 62-95/99-116/118-139/142-163/166-208/211-235/237-251/254-268 | 定制指令参数（ctor 分别在 78/107/128/152/186/223/243/260） |
| `MNPSParam`/`MPSBParam`/`MMVAParam`/`MMVRParam` | 273-300/303-327/330-357/360-387 | 运动指令（ctor 286/314/343/373） |
| `FCLBParam`/`FCBSParam`/`FCPRParam`/`FCBPParam`/`FDRPParam`/`FDRSParam`/`FGTHParam`/`FCARParam` | 393-418/421-447/450-475/478-509/512-533/536-560/563-585/588-617 | 标定关联（ctor 406/434/462/493/522/548/574/602） |
| `FTGTParam`/`FTGCParam`/`FTGGParam`/`FGTCParam`/`FCNOParam` | 622-654/657-689/692-709/712-733/736-761 | 目标拍照（ctor 637/672/700/722/748） |
| `FOBJParam`/`FOBCParam`/`FOBGParam`/`FGAPParam`/`FCNTParam`/`FTOCParam` | 767-800/803-838/841-858/861-889/892-917/921-956 | 对象拍照（ctor 782/820/849/875/904/938） |
| `FACOParam`/`FALGParam`/`FAALParam`/`FVALParam`/`FAACParam`/`FXYAParam`/`FAHLParam` | 965-991/994-1020/1023-1059/1062-1098/1101-1136/1139-1177/1180-1223 | 对位（ctor 977/1006/1040/1079/1118/1157/1201） |
| `FABOParam`/`FAAOParam`（注释） | 1226-1241/1245-1273 | 死代码 |
| `FMCOParam`/`FALPParam`/`FWELParam`/`FSOLParam`/`FGLUParam` | 1276-1296/1299-1331/1334-1361/1364-1391/1394-1417 | 对位/拾取/焊接/点胶（ctor 1286/1314/1347/1377/1405） |
| `FRSTParam`/`FCHKParam`/`FCHBParam`/`FCHCParam`/`FINSParam` | 1422-1436/1439-1455/1458-1479/1482-1503/1506-1526 | 功能（ctor 1428/1446/1468/1492/1515） |
| `FBISParam`（注释） | 1529-1560 | 死代码 |
| `FQRCParam`/`FQRIParam`/`FSPEParam`/`FWLDParam`/`FWDRParam`/`FGOWParam`/`FGTWParam`/`FAFOParam`/`FGTPParam`/`FCPIParam` | 1563-1574/1577-1596/1600-1624/1627-1646/1649-1668/1671-1699/1702-1755/1758-1794/1797-1854/1857-1877 | 功能（ctor 1568/1586/1611/1636/1658/1684/1728/1775/1825/1867） |
| `FSPCParam`/`FGSPParam`/`FSSVParam`/`FGALParam`/`FALLParam`/`FGACParam`/`FALCParam`/`FGOFParam`/`FOFSParam`/`FGPOParam`/`FVASParam`/`FPEPParam`/`FPCPParam`/`FPRNParam`/`FCCIParam`/`FVPCParam` | 1883-1900/1903-1920/1923-1940/1943-1962/1965-1989/1992-2006/2009-2025/2028-2047/2050-2076/2079-2109/2112-2128/2131-2151/2154-2177/2180-2202/2205-2222/2225-2242 | 对位参数（ctor 1891/1911/1931/1952/1976/1998/2016/2037/2063/2096/2120/2140/2165/2191/2213/2233） |
| class `CCommProtocolXYDFast`（声明） | 2246-2894 | 全部指令参数实例 + 无协议/寄存器打包解析接口 |
| 成员区：参数实例 | 2256-2348 | 每条指令一个 `m_XXXParam` |
| 通用：当前轴位、Convert* | 2353-2360 | 字符串/整数 → 平台轴位 |
| 无协议接口（AnalyzeCommand/PackParam/PackRe…） | 2368-2495 | 字符串协议打包 |
| struct `PlatformAxisPackResult` + ctor | 2507-2514（ctor 2511-2513） | 打包后轴数据 vector + 轴数 3/4 |
| `PackPlatformAxisData`/`CreateCommProPlc`/`PackPlcParam`×2 | 2522-2530 | 寄存器打包公共逻辑（protected） |
| 寄存器接口（PackPlc…/PackRePlc…/Analyze…Plc…） | 2534-2781 | 读指令块、写触发、各指令回复 |
| 其它：协议类型、握手、翻译日志、字转换、联得、CIM | 2786-2893 | 见下文 |

## 工作原理

### 1. 分层结构
- `CCommProtocol`（CPP.h:946）只保存「怎么通信」的配置：协议类型、单/双字、寄存器基址、轴参数顺序、整数化倍率、中间平台信息、QR/AOI/CIM/跨工位地址；并持有 `CCommProRegBase* m_pCommProRegBase`（CPP.h:1034）。
- `CCommProtocolXYDFast`（XYD.h:2246）在其上加上每条指令的参数结构实例和打包/解析函数；`vcBaseVisionAlign` 持有 `m_CommObj[0..1].m_XYDCommProtocol`（vsBaseVisionAlign.cpp:30009-30093），即**每工位最多两路通信**。
- `CCommProRegBase`（RegBase.h:64）定义「把 N 个寄存器值打包成一帧 CString / 把应答 CString 解析成值」的纯编解码接口，**不做 I/O**；I/O 由 vsComm 的串口/网口对象完成（comm-03）。

### 2. 协议类型（RegDef.h:16-57）与实际可用性
现行整数值（会被写进配置 `m_CommParamInfo[i].m_eProtocolType`，复刻必须保持数值）：

| 值 | 名称 | 工厂映射（XYD.cpp:7358-7639） |
|---|---|---|
| -1 | eProUnknown | — |
| 0 | eProCmdFast 通用无协议 | 字符串：头 STX(0x02)、尾 ETX(0x03)、分隔空格（XYD.cpp:159-163） |
| 1 | eProCmdVS | 走默认分支，同 STX/ETX |
| 2 | eProCmdYamaha | 字符串：头 `S`、尾 `E`、空格（XYD.cpp:253-257） |
| 3/4/5 | Epson/预留 | 默认分支 |
| 10 | eProRegBase | 分界：`IsPlcProtocolType()` = 值 > 10（XYD.cpp:537-545） |
| 11 | Modbus 串口 ASCII | CCommProRegModbusSerialAscii |
| 13 | Modbus TCP | CCommProRegModbusSocketTcp |
| 21 / 22 | 松下 Mewtocol 串口 / 网口 | **两者都用** CCommProRegPanaSerialMewtocol |
| 31 | 三菱 Q 串口 MC 格式4 ASCII | CCommProRegMitsQSerialAscii |
| 33 / 35 | 三菱 Q 3E ASCII TCP / UDP | 都用 CCommProRegMitsQSocketAscii |
| 34 / 36 | 三菱 Q 3E 二进制 TCP / UDP | 都用 CCommProRegMitsQSocketBinary |
| 41 | 三菱 FX 串口 ASCII | CCommProRegMitsFXSerialAscii |
| 51 | 横河 PC-Link 以太网 ASCII | CCommProRegYokoSocketAscii |
| 61 | 基恩士 KV 串口 ASCII | CCommProRegKeyenceSerialAscii |
| 62 | 基恩士 KV 串口上位链路 | CCommProRegKeyenceSerialPCLink |
| 63 / 64 | 基恩士 KV 用 MC 3E ASCII / 二进制 | CCommProRegKeyenceSocketAscii / …Binary |
| 65 | 基恩士 KV 网口上位链路 | CCommProRegKeyenceSocketPCLink |
| 71 | 富士 SPH | CCommProRegFuJiSPHSocket |
| 81 | CCLink | **工厂无 case → 返回 FALSE** |

Omron(HostLink/Fins/CIP)、Delta、Siemens Modbus、Modbus RTU、FX MC1E、横河二进制、安川在工厂中全部被注释（XYD.cpp:7373-7383, 7453-7464, 7476-7497, 7570-7626），且现行枚举里没有它们的值 → 对应头文件是死类。

`SetProtocolType` 的分支（XYD.cpp:155-534）：Fast → Yamaha → `CreateCommProPlc` 成功（PLC，同样设 STX/ETX）→ 默认（STX/ETX）。三条字符串分支给每个参数结构的 `m_strCmd` 赋 F 前缀指令名（与 `COMM_CMD_STRING_VISIONxxx` 同值，CPP.h:202-286）。

### 3. 寄存器编解码基类（RegBase.h）
- **字长约定**：带 `BOOL bDWORD` 的重载（RegBase.h:99-106）中 TRUE=每个 int 占 2 个连续寄存器（32 位），FALSE=每个 int 占 1 个 16 位寄存器；无 bDWORD 的 `PackWriteRegInfo(…, vector<int>)`（RegBase.h:85）由双字模式使用（XYD.cpp:13431、20249），日志证实其按双字写（见 §8）。
- **地址区选择**：`m_vRegDataTypes`/`m_nCurRegDataTypeIndex`（RegBase.h:124-125），由配置 `m_nRegDataTypeIndex` 经 `SetPLCRegDataTypeIndex`（CPP.cpp:181-191）及工厂末尾（XYD.cpp:7633-7636）下发。各头文件注释给出 DLL 内置表：

| 类 | 序号:显示名→协议值 |
|---|---|
| MitsQSerialAscii / KeyenceSocketAscii | 0:D→`D*` |
| MitsQSocketAscii / OmronHostLink | 0:D→`ADRTYPE1`（宏，DLL 内定义） |
| MitsQSocketBinary / MitsFX MC1E | 0:D→`A8` |
| KeyenceSerialPCLink / KeyenceSocketPCLink | 0:DM→`DM`，1:EM→`EM` |
| KeyenceSerialAscii / MitsFXSerialAscii / Pana / Yoko×2 | 0:D→`D` |
| Modbus×3 / Delta×3 / Siemens×2 / KeyenceSocketBinary / FujiSPH | 0:D→空串 |
| OmronFins | 0:DM→`82`(0x82)，1:EM→`98`(0x98) |
| OmronCIP | 0:DM→`82` |

- **新类型化接口（2025-06）**：`DataWordType`（RegBase.h:36-44）：Int16=单寄存器、Int32/Float=双寄存器、Double=四寄存器、Char=单寄存器 2 字符。模板 `PackWriteRegInfo_Template` / `AnalyzeAswReadReg_Template`（RegBase.h:110-117）分派到受保护的 `_Int/_Double/_Float/_Char`（RegBase.h:130-141）；只有 MitsQSocketBinary、KeyenceSocketPCLink 覆写了这些（各自头文件）。实际调用点只在 CIM 上传（CommProtocolXYDFast_LianDe.cpp:6181/6236 用 eDataInt16，6298 用 eDataChar）。
- `DataTypeConvert`（RegBase.h:46-62）：x86 小端，`u_float[0]` 的低 16 位 = `u_Int16[0]`。CIM 浮点上传就是：float → 拆 `[低字, 高字]` → 再补 1 个 0 间隔寄存器（LianDe.cpp:6162-6177）。
- 握手接口 `PackShakeHandsRegInfo/AnalyzeShakeHandsReg`（RegBase.h:151-153）注释自称「兼容旧接口，应无实际作用」；`PackPlcShakeHands` 只是转调（XYD.cpp:43983-44000）。OmronFins/CIP 才有真握手（Fins 节点握手、CIP 注册会话 + 会话句柄 + 注销，CommProRegOmronSocketCIP.h:77-87），但都是死类。
- Modbus RTU/TCP 系头文件的 IO 接口：写单线圈 `PackWriteIORegInfo(addr,bOpen)`、读 1 个/N 个线圈（如 CommProRegModbusSerialRtu.h:53-66）——当前工厂只启用 ModbusSerialAscii/ModbusSocketTcp，这两个类没有 IO 接口。

### 4. 双字 / 单字两套寄存器协议（RAD.h + XYD.cpp 佐证）
`m_bRegType`（CPP.h:1037，缺省 TRUE CPP.cpp:32，配置项 `m_CommParamInfo[i].m_bRegiterType` vsBaseVisionAlign.cpp:30017）切换两套完全不同的布局：

| 项 | 双字模式（TRUE） | 单字模式（FALSE） |
|---|---|---|
| 指令码枚举 | `SysWorkCmdValue`（CPP.h:410-505） | `SysVWorkCmdValue`（CPP.h:512-600） |
| PLC→视觉指令块 | 基址+0 起：触发(0)、指令(2)、P1..P5(4..12)，每项 2 寄存器 | 基址+0 起：触发(0)、指令(1)、P1..P4(2..5)，每项 1 寄存器 |
| 读块长度 `GetReadDataNum` | 7 个双字；轴随指令读时 10（追加当前 X/Y/D @14/16/18） | 6 个单字；轴随指令时 12（追加 X/Y/D 各 2 字 @6..11） |
| 视觉→PLC 回复块 | 基址+50 触发、+52 指令、+54..+62 P1..P5 | 基址+20 触发、+21 指令、+22..+25 P1..P4 |
| 视觉下发目标轴 | 基址+64/66/68（X/Y/D） | 基址+26/28/30（仍是 32 位，见下） |
| 结果码 | 成功 0、失败 -1（XYD.cpp:20246） | 成功 1、失败 2（XYD.cpp:20304, 20329） |
| 触发值 | 1=已触发，0=未触发（RAD.h:274-280） | 同 |

轴位置一律 32 位：解析 `AnalyzePlcDoubleWordSysWorkCmdReceived` 取 `vnReceivedData[nDataNum-3..-1]`（XYD.cpp:10609-10613）；单字模式靠 `WordToDoubleWord(低字,高字)`（XYD.cpp:45708-45719）拼；下发靠 `DoubleWordToWord`（XYD.cpp:45741-45753）拆。2026-01-30 重构后的 MMVA 打包在单字模式也强制按双字写轴（XYD.cpp:16452 起，16498 传 `true`）。

`AnalyzePlcSysWorkCmdReceived` 按 `m_bRegType` 二选一（XYD.cpp:13384-13395）。读到触发=0 直接返回「未触发」（XYD.cpp:10584-10588）。参数实际个数 `m_nPType`：轴随指令时 = `m_nPNum`，否则 = `m_nPNum-3`（XYD.cpp:10603/10627）。

### 5. 指令表（字符串 / 双字值 / 单字值 / 参数布局）
字段名后缀：`P`=PLC 下发参数（`int` 或 `double`），`nP`=整型扩展参数（与 double 轴位同号时区分用），`VP`=视觉发出参数。轴位置 double 由整数按倍率换算（§6）。PNum = 参数最大个数。

**运动（视觉主动发起，PLC 应答）**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| MNPS | 2 | 9（名 eVCmdFNPS） | 273 | 4 | PLC 回 P1=R1（-1 异常/0 正常），P2/P3=X/Y(1e-4 mm)，P4=θ(1e-5°)；VPNum=0 |
| MPSB | 66 | 75 | 303 | 4 | 同 MNPS，读备用轴位寄存器（m_nP1/m_dP2..4） |
| MMVA | 3 | 10 | 330 | 1 | 视觉写 VP1..VP3=X/Y/θ 绝对目标；PLC 回 P1=R1 |
| MMVR | 4 | 11 | 360 | 1 | 同上，相对量 |

**标定 / 关联**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| FCLB | 10 | 5 | 393 | 5 | P1 Mark 类型（0 目标/1 对象，通常 1），P2 位置/相机号 1~4，P3..P5 轴 |
| FCBS | 11 | 21 | 421 | 5 | 同 FCLB（分步） |
| FCPR | 13 | 79 | 450 | 4 | P1 位置 1~8，P2 0 记基准/1 标定计算/2 记当前，P3/P4 X/Y |
| FCBP | 90 | 90 | 478 | 7 | P1 0 搜二维码/1 取基准轴/2 关联计算，P2 位置 1~8，P3 关联移动序号，nP4 扩展，P4..P6 轴 |
| FDRP | 64 | 74 | 512 | 2 | P1 1~4 → 0/90/180/270° 基准拾取，P2 扩展 |
| FDRS | 203 | 203 | 536 | 4 | P1 1 拍照/2 取基准轴/3 计算，P2 位置（5=全部），P3 角度序号，P4 扩展 |
| FGTH | 202 | 202 | 563 | 3 | P1 位置，P2 候补，P3 扩展 |
| FCAR | 101 | 101 | 588 | 6 | P1 0 全/1 对象/2 目标，P2 0 基准/1 实时，P3..P6 X,Y,X2,Y2 |

**目标 / 对象拍照**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| FTGT | 20 | 6 | 622 | 7 | P1 Mark 1~4（5=连续），P2..P4 轴，nP2 检测/多目标序号，nP3 扩展(1..n+1)，nP4 拍后对位 |
| FTGC | 21 | 17 | 657 | 8 | P1 Mark，P2 起始候补 1~5，P3..P5 轴，nP3/nP4/nP5 同上 |
| FTGG | 23 | 33 | 692 | 1 | P1 Mark → 回图像坐标 |
| FGTC | 63 | 69 | 712 | 2 | P1 Mark，P2 模板 → 回相对图像中心偏差 |
| FCNO | 83 | 83 | 736 | 4 | P1 Mark，P2..P4 轴（对象置图像中心） |
| FOBJ | 25 | 7 | 767 | 7 | 同 FTGT（对象） |
| FOBC | 26 | 18 | 803 | 8 | 同 FTGC（对象） |
| FOBG | 28 | 36 | 841 | 1 | P1 Mark |
| FGAP | 24 | 16 | 861 | 2 | P1 Mark，P2 模板 |
| FCNT | 51 | 15 | 892 | 4 | P1 Mark，P2..P4 轴（目标置图像中心） |
| FTOC | 99 | 99 | 921 | 7 | P1 Mark，P2 起始候补，P3 扩展(预留)，P4 拍后对位(预留)，P5..P7 轴 |

**对位计算**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| FACO | 30 | 13 | 965 | 3 | P1 补偿序号，nP2 多目标序号/下料补偿，nP3 扩展/目标固定补偿序号 |
| FALG | 31 | 14 | 994 | 3 | 同 FACO（回绝对轴位） |
| FAAL | 32 | 8 | 1023 | 6 | P1、nP2、nP3 同上，P2..P4 轴 |
| FVAL | 35 | 35 | 1062 | 6 | 同 FAAL（虚拟） |
| FAAC | 33 | 19 | 1101 | 7 | P1 补偿，P2 起始候补，nP3，nP4，P3..P5 轴 |
| FXYA | 37 | 23 | 1139 | 7 | 同 FAAC，P2=0 表示不用候补 |
| FAHL | 34 | 45 | 1180 | 6 | 同 FAAL；**解析与分发均已注释，死指令** |
| FABO / FAAO | 36 / 52 | 48 / 62 | 注释 | — | 只剩枚举值 |
| FMCO | 94 | 94 | 1276 | 1 | P1 目标补偿个数 |
| FALP | 38 | 29 | 1299 | 5 | P1 补偿，nP2 扩展，P2..P4 轴 |
| FWEL | 60 | 70 | 1334 | 5 | P1 补偿，P2 候补，P3..P5 轴 |
| FSOL | 96 | 96 | 1364 | 5 | 同 FWEL |
| FGLU | 201 | 201 | 1394 | 1(!) | P1 补偿序号，P2 扩展，P3 对位补偿序号 |
| FBPF | 301 | 301 | 62 | 7 | P1 起始候补 1~5，P2 模式 0 仅拍/1 拍+对位/2 拍+检测/3 全做，P3 补偿 1~25，P4 扩展，dPos1..3 轴 |

**功能**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| FRST | 1 | 1 | 1422 | 0 | 复位 |
| FCHK | 50 | 31 | 1439 | 1 | P1 辅助号（注释：收 FCHK 10，回 FCHK CY，CPP.h:466） |
| FCHB | 57 | 32 | 1458 | 2 | P1 Mark，P2 起始候补 |
| FCHC | 65 | 73 | 1482 | 3 | P1 Mark，P2 起始候补，P3 终止候补(缺省 5) |
| FINS | 86 | 86 | 1506 | 2 | P1 目标/对象，P2 位置 |
| FQRC | 85 | 85 | 1563 | — | 无参数字段 |
| FQRI | 97 | 97 | 1577 | 2 | P1 位置，P2 候补 |
| FSPE | 68 | 77 | 1600 | 3 | P1 0 目标/1 对象，P2 相机位置，P3 候补模板 |
| FWLD | 53 | 38 | 1627 | 2 | P1 0 目标/1 对象，P2 Mark 1~4 |
| FWDR | 61 | 71 | 1649 | 2 | 同 FWLD，P2=5 用全部 Mark 算一个 R |
| FGOW | 62 | 72 | 1671 | 5 | P1 Mark，P2 候补，P3..P5 轴 |
| FGTW | 91 | 91 | 1702 | 7 | P1 Mark，P2 候补，nP3，nP4，P3..P5 轴 |
| FAFO | 92 | 92 | 1758 | 7 | P1 0 目标码/1 对象码/2 计算，P2 位置，P3 目标固定补偿号，nP4 扩展，P4..P6 轴 |
| FGTP | 93 | 93 | 1797 | 7 | 同 FGTW（回图像坐标） |
| FCPI | 81 | 81 | 1857 | 1 | P1 平台号（切换主界面工位显示） |

**对位参数**
| 指令 | 双字 | 单字 | 结构:行 | PNum | 布局 |
|---|---|---|---|---|---|
| FSPC | 5 | 4 | 1883 | 2 | P1 产品号 1~250，P2 辅助号(=1) |
| FGSP | 6 | 20 | 1903 | 0 | 回当前产品号 |
| FSSV | 7 | 58 | 1923 | 2 | P1 0=当前/1~250，P2 辅助 |
| FGAL | 14 | 39 | 1943 | 1 | P1 0 对准精度/1 最终精度 |
| FALL | 15 | 40 | 1965 | 4 | P1 同上，P2..P4 X/Y/θ |
| FGAC | 16 | 41 | 1992 | 0 | 回最大对位次数 |
| FALC | 17 | 42 | 2009 | 1 | P1 1~10 |
| FGOF | 18 | 50 | 2028 | 1 | P1 补偿序号 |
| FOFS | 19 | 51 | 2050 | 4 | P1 补偿序号，P2/P3 X/Y(1e-4 mm)，P4 θ(1e-5°) |
| FGPO | 67 | 76 | 2079 | 0 | 视觉回 VP1..VP3 |
| FVAS | 58 | 68 | 2112 | 1 | P1 0 关/1 开虚拟 Mark |
| FPEP | 87 | 87 | 2131 | 2 | P1 大品种，P2 小品种 |
| FPCP | 88 | 88 | 2154 | 4 | 源大/小、目的大/小 |
| FPRN | 89 | 89 | 2180 | 3 | P1 大，P2 小，P3 名字串长度（名字另读） |
| FCCI | 200 | 200 | 2205 | 2 | P1 源位置，P2 目的位置 |
| FVPC | 95 | 95 | 2225 | 2 | P1 对象虚拟点模式 0~4，P2 目标 0~4 |

**联得定制（`SysExWorkCmdValue`，CPP.h:606-617；单双字同值，由 `AnalyzePlcDoubleWordSysWorkCmdReceived_LianDe` 解析）**：GRAB(SNAP)=1（P1 位置、P2 1 对象/2 目标、P3..P5 轴、nP3 取料方式，PNum 8）；标定 CALB=3（PNum 2）；FSPC=5；FRST=9；FACO=11（P1 补偿）；FPRD=12（PLC 触发读并保存实时轴位）；FCHB=13；FCCI=14。与标准表数值重叠（如 1=FRST），两套解析器互斥。

两张值表内部各自无重复值（已脚本核对：双字 71 项、单字 69 项）。

### 6. 整数化、取整、字序
- 倍率：`CommProtocolParam` 缺省 X=4、Y=4、D=5、通用 `m_nCommUnitExp`=0（CPP.h:19-28）。运行时由 `vsBaseVisionAlign.cpp:32127-32136` 用工位 `commOptionInfo`（或系统选项 `m_nCommXYUnitExp`/`m_nCommDUnitExp`，X 与 Y 同值）覆盖；**`m_nCommUnitExp` 从不被覆盖，恒 0**。
- PLC 方向写值 `PackPlcParam(double)`：v' = v·10^exp，**四舍五入远离零**：v'≥0 取 ⌊v'+0.5⌋，否则取 ⌈v'−0.5⌉（截断向零）（XYD.cpp:7336-7355）。整型版只乘不舍入（XYD.cpp:7322-7334）。
- PLC 方向读值：x = n / 10^exp（XYD.cpp:7078-7095，`ConvertToPlatformXYDAxisPos(vector<int>)`）。例：X=5 mm → 50000；θ=0.1° → 10000。
- 字符串协议 `PackParam(double)`：DataLenType=1 时正数 `+%010.0lf`、负数 `%011.0lf`（含号共 11 字符），=0 时 `+%.0lf` / `%.0lf`；|v|<DBL_EPSILON 归 +0（XYD.cpp:3821-3861）。注意 printf `%.0f` 是按精确十进制值的「偶数舍入」，与 PLC 路径的远离零不同。
- 参数顺序 `eCPOrderYXD` 时收到的前两轴互换：X 取 [1]、Y 取 [0]（XYD.cpp:7078-7087）。
- 双字拼接：低 16 位在前（低地址），即小端字序（XYD.cpp:45708-45753）。

### 7. 状态与杂项枚举
- `CmdAnsweredStatus`（CPP.h:620-629）：0 成功、1 通信错误/超时、2 参数错、3 指令错（名/起止符/长度）、4 定位错误、5 其他。仅内部使用。
- `VisionStatus`（CPP.h:632-639）：写 PLC `RREG_VISION_STATUS`（基址+48，双字）的值：1 已连接、2 断开、3 退出软件、4 关机；0 为联得交替心跳。
- `CommProtocolParam` 超时 30、重发 3（CPP.h:26-27，与 SystemOptionConfig.cpp:154-155 一致；单位在串口层，见 comm-03）。DataLenType 0=实际长度、1=固定长度。

### 8. 实证帧与握手时序（运行日志佐证，详细统计见 runtime-logs）
**基恩士上位链路（基址 100，双字模式，Bin/x64/VSLog/WS0/AlignProcess/OriginalCommInfo.txt 首行起）**
```
RDS DM00100.H 0014          → 0001 0000 000A 0000 0001 0000 0001 0000 0000 ...
WRS DM00100.H 0002 0000 0000 → OK
```
读 14 个字（7 双字），十六进制 `.H` 格式，每个双字「低字 高字」：触发=1、指令=0x0A(10=FCLB)、P1=1、P2=1。负数例：`WRS DM00264.H 0006 3880 0001 C780 FFFE 0000 0000` = X=80000、Y=-80000、θ=0。

**三菱 MC 3E 二进制（基址 200，同文件 01_30_16_28 段）**
```
500000FFFF03000C00100001040000C80000A80E00
D00000FFFF03001E000000 0100 0000 1A00 0000 0500 0000 0100 0000 ...
```
请求：副头 5000、网络 00、PC FF、IO 03FF、站 00、长度 0x000C、监视定时器 0x0010、指令 0x0401（批量读）、子指令 0000（字）、软元件号 0x0000C8=200、代码 A8(D)、点数 0x000E=14。应答：副头 D000、长度 0x001E、结束码 0000、28 字节数据 → 触发 1、指令 26(FOBC)、P1=5、P2=1…。写：指令 0x1401，例 `500000FFFF03001000100001140000C80000A8020000000000`（长度 0x0010，写 D200 起 2 字 = 双字 0，清 PLC 触发）；`…FA0000A8020001000000` 写 D250=1（视觉触发），`…FC0000A8020003000000` 写 D252=3（MMVA）。

**FCLB + MMVA 时序（双字，基址 100，RegisterCommInfo.txt 首段）**
1. 视觉轮询读基址+0 共 7 双字；PLC 触发=1、指令=10、P1、P2。
2. 视觉写基址+0 = 0（清 PLC 触发，作为「已收到」）。
3. 视觉读基址+14 共 3 双字（当前 X/Y/D，即 MNPS 寄存器版）。
4. 视觉写基址+64 起 3 双字目标轴位（50000、-50000、0…），**再**写基址+52 指令=3(MMVA)，**最后**写基址+50 触发=1（三次独立写，触发最后）。
5. 视觉继续轮询基址+0；PLC 到位后置 触发=1、指令=3、P1=R1=0。视觉读后写基址+0=0。视觉不自己清基址+50（由 PLC 清）。
6. 重复 4–5 走完标定点；结束写基址+52 起 2 双字 [10, 结果]（0 成功 / -1 失败），再写基址+50=1。
本日志中从写视觉触发到下一条「读到 PLC 完成」记录间隔约 0.4–0.5 s（未触发的轮询读似乎不记日志，轮询周期需在 runtime-logs / XYD.cpp 中核实）。

## 接口与调用关系
- 本范围调用：`vcXMLConfigurator`（svXMLConfigurator.h，CmdRemarkRes.cpp:25；CommCimDataSend Save/Load）；`CPlatformXYDInfo` 等平台信息类拷贝构造（CPP.cpp:105-127）；`vcSerialCommInfo`/`vcSocketCommInfo`（vsSerialComm.h / vsSocketComm.h，CPP.cpp:251-258）；`CCommProRegBase::SetServerCommInfo/SetLocalCommInfo/SetCurRegDataTypeIndex/GetCurRegDataTypeIndex`（vsComm10.dll）。
- 调用本范围：
  - `CCmdRemarkRes` → `CDlgManualTriggerCmd`（DlgManualTriggerCmd.cpp:280-331 填列表/下拉；:219 把首字母 V 换成 F 后作为指令发送）。
  - `CCommProtocol` 的 Set* → `vcBaseVisionAlign`（vsBaseVisionAlign.cpp:30009-30093 初始化两路；30551-30626 用通信参数 `m_lRegAddress`/`m_lTempRegAddress` 覆盖基址；32135-32136 SetCommProtocolParam）。
  - 指令值、参数结构 → `CCommProtocolXYDFast` 全部打包/解析（XYD.cpp，6 个分片）与 `CommProtocolXYDFast_LianDe.cpp`（comm-02）；分发在 `vsXYDVisionAlign.cpp`（按 `SysWorkCmdType` switch）。
  - `IsStringNumerical` 另有同名独立实现于 DLGBendSetting.cpp:160（不是调用本函数）。

## 复刻要点
1. **数值必须一字不差**：ProtocolType 整数（含 22→松下串口类、35/36 复用 TCP 类）；双字指令码表与单字指令码表两套；联得表；结果码双字 0/-1、单字 1/2；触发 1/0；VisionStatus 1..4。
2. **寄存器布局**：所有地址 = 基址 + 偏移（偏移是十进制字符串宏，用 `atoi`）。双字模式指令块 7（或 10）双字，单字模式 6（或 12）字；回复块双字在 +50、单字在 +20；MMVA 目标轴在 +64（单字模式 +26），**轴位置始终 32 位**、低字在前。
3. **握手**：PLC 置触发 → 视觉读块 → 视觉立即写 0 清 PLC 触发 → 执行 → 视觉按「数据 → 指令码/结果 → 触发=1」顺序分次写；视觉不清自己的触发位。MMVA 是视觉作为主站「下发目标→等 PLC 回 MMVA 应答（R1=0）→再拍」，正好满足用户要求的「下发轴位、等到位再拍」。
4. **整数化**：X/Y ×10^4，θ ×10^5（倍率可配，X=Y）；写 PLC 用远离零的四舍五入；YXD 顺序只交换前两轴。
5. **字符串协议**（非 PLC）：STX/ETX + 空格；雅马哈 `S`/`E`；数字带显式 `+`；定长模式 11 字符。
6. **帧层**：DLL 无源码，需按厂商规范重写并用抓包/日志逐字节对照。已证实：基恩士上位链路 `RDS/WRS DMnnnnn.H count words...`、应答 `OK`；MC 3E 二进制 网络 00/PC FF/IO 03FF/站 00/定时器 0x0010/字单位子指令 0。
7. **CIM 上传**：地址是**绝对地址**（不加基址），缺省 5000/5100/…/5700；浮点按 [低字, 高字, 0 间隔]；产品号按双字整型；版本号每寄存器 2 字符（字内字节序在 DLL，待抓包）。XML 键名见 CPP.h:725-828。
8. 指令参数个数可变：`m_nPType` 记录实际个数，缺省 -1；轴随指令读时轴位来自读块尾部 3 个值。

## 疑点与缺陷
1. **大量协议类是死代码**：Omron×3、Delta×3、Siemens×2、ModbusRTU、FX MC1E、横河二进制、安川在工厂中被注释、现行枚举无值；CCLink=81 在枚举里却无工厂分支。若配置里出现这些值，`SetProtocolType` 落到默认字符串分支，但 `IsPlcProtocolType()` 仍为 TRUE、`m_pCommProRegBase` 为 NULL → 所有寄存器打包返回 FALSE（XYD.cpp:537-545, 7627-7630）。
2. **枚举改值的兼容风险**：旧枚举 71=安川、91=富士（RegDef.h:111,118），现行 71=富士（RegDef.h:53）。老配置文件迁移会错配。
3. 单字模式旧版 MMVA 曾按 16 位写 3 个轴（日志 `WRS DM00164.H 0003 …`、RegisterCommInfo 中 23 次「164-166 单字」），50000 这类值必截断；2026-01-30 以 `#if 1` 换成新实现（XYD.cpp:16452/16619）。复刻时按新行为（32 位）。
4. `CCommProtocol::SetLocalCommInfo` 判空写成 `m_pServerCommInfo`（CPP.cpp:277），可泄漏旧本地参数；析构不释放 `m_pServerCommInfo/m_pLocalCommInfo`（CPP.cpp:44-59）；类含裸指针却用默认拷贝，若被拷贝会二次释放。
5. 构造函数未初始化 `m_bEnableRWObj/m_nObjMode/m_nObjAddr/m_bReadCamAxis/m_nReadCamAxisAddr`（CPP.h:1050-1055），依赖 vsBaseVisionAlign.cpp:30028-30033 之后赋值。
6. 有 `m_nPType` 字段却不在 ctor 里初始化的结构（脚本核对）：FCLB、FCBS、FDRP、FDRS、FCHB、FCHC、FGOW、FCHB_LD、CALB；FSPE 反常地初值 3（XYD.h:1617）；FPRN ctor 写两次 P2、P3 未初始化（XYD.h:2198-2200）；FGLU 有 3 个参数但 `m_nPNum=1`（XYD.h:1410）。
7. 注释与语义不符：MMVA/MMVR/FGPO 的 VP2/VP3 注释都写「X 方向」（XYD.h:339-341 等）；FALL 的 θ 单位写成 1/10000 mm（XYD.h:1975）；`eCmdValFGTP` 注释写成 FCPI（CPP.h:481）；FCPI 的 P1 注释「检测补偿序号」与用途「平台号」不符（XYD.h:1864）；`COMM_CMD_STRING_FCNO` 注释写 FCNT（CPP.h:59）；单字枚举名 `eVCmdFNPS` 对应 MNPS；`CommProtocolParam` Y 倍率注释写「X」（CPP.h:32）；`m_bRegType` 注释「单字节/双字节」实为单字/双字。
8. `IsStringNumerical`（CPP.cpp:596-629）：接受 `"+"`、`"-"`、`"."`、`"1.2.3"`；指数后的符号只认大写 `E`（`1e-3` 判为非数）。
9. `tagDataTypeConvert` ctor 置 `u_Int64=1` 无意义；`u_chars[4]` 只覆盖前 4 字节（RegBase.h:55-60）。`tagCommCimDataSend` ctor 两次赋 `m_bEnableXYDPrecisionSend`（CPP.h:674/677）；Save/Load 依赖元素顺序的 FindElem，顺序错位会重复 AddElem。
10. `CmdRemark.xml` 是无 BOM、无 XML 声明的 UTF-8；`VSPE`、`VWLD` 两行属性串损坏（`EnParam2=" PosIndex"" EnParam2="EnRemark=…`），严格 XML 解析器会失败，vcXMLConfigurator 容忍。指令名用 V 前缀，发送时改 F。
11. FAHL 有值（34/45）有结构，但解析（XYD.cpp:9507 起）和分发（vsXYDVisionAlign.cpp:3911 起）都被注释 → PLC 发 FAHL 不会被识别。
12. `CmdRemarkRes` 构造里 `strrchr(...)[0]=0` 若路径无反斜杠会空指针写（CmdRemarkRes.cpp:11），实际 Windows 路径不会触发。
13. MitsFX MC1E 头注释的 D 代码写 `A8`（3E 帧的代码），1E 帧 D 应为 0x4420——死类，仅记录。
