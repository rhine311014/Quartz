# alignlib-01 对位算法库：XYD 对位基础 / UVW 运动学 / FVAL 虚拟对位 / 参数结构（第 1 部分）

范围（全部逐行读完）：`vsAlignTool10/` 下 `stdafx.h`(39) `stdafx.cpp`(7) `targetver.h`(8) `vsAlign10.h`(27) `vsAlign10.cpp`(63) `vsAlignBase.cpp`(383) `vsAlignTool_FVAL.cpp`(1447) `vsAlignToolDef.cpp`(502) `vsAlignToolParam.cpp`(6640) `vsUVW.cpp`(1030)，合计约 10 150 行。
编码：全部是 UTF-8 带 BOM；`vsUVW.cpp` 的中文注释是「UTF-8 被当 GBK 再存一次」的双重乱码，已经用 `encode('gbk')→decode('utf-8')` 尽量还原到 `notes/_tmp/vsUVW_fixed.cpp`，行号与原文件一致，代码本身都是 ASCII，不受影响。
本分片只含算法库里的「基础件」：真正的 1v1..5v5 求解（`GetAlginOffset*`）、标定走位主流程、精度判定都在 `vsBaseAlignTool.cpp` / `vsXYDAlignTool.cpp`（其它分片）；下文凡是引用它们的地方都标了文件:行号，方便对照。

## 覆盖清单

### 工程骨架（stdafx / targetver / vsAlign10）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `VC_EXTRALEAN`、`_ATL_CSTRING_EXPLICIT_CONSTRUCTORS` 宏 | stdafx.h:7-13 | MFC 预编译头标准宏；包含 afxwin/afxext/afxole/afxdb/afxdao/afxcmn |
| `#include <SDKDDKVer.h>` | targetver.h:8 | 取最高 Windows SDK 版本 |
| stdafx.cpp | 1-7 | 只包含 stdafx.h，生成 PCH |
| `class CvsAlign10App : CWinApp` | vsAlign10.h:17-27 | DLL 的 MFC 应用对象声明 |
| `BEGIN_MESSAGE_MAP(CvsAlign10App, CWinApp)` | vsAlign10.cpp:38-39 | 空消息映射 |
| `CvsAlign10App::CvsAlign10App` | vsAlign10.cpp:44-48 | 空构造 |
| 全局 `theApp` | vsAlign10.cpp:53 | 唯一 MFC 应用实例 |
| `CvsAlign10App::InitInstance` | vsAlign10.cpp:58-63 | 调基类后返回 TRUE |

### vsAlignBase.cpp（几何/标定基础函数，全局函数）
| 函数 | 起止行 | 作用 |
|---|---|---|
| `swap(double&,double&)` | 7-12 | 交换两数（供求逆用） |
| `MatrixInvert(double A[4][4], int n)` | 15-93 | 全主元 Gauss-Jordan 原地求逆，n≤4；奇异返回 0 |
| `vf2MatrixProject` | 97-105 | 2×2 矩阵乘 2 维向量 |
| `vfGetTransformRotateShiftPoint` | 109-121 | 绕给定中心旋转后再平移 |
| `vfGetTransformShiftAlongRotateAnglePoint` | 124-133 | 沿某角度方向平移（把局部位移旋到全局） |
| `vfCalibBenchMarkPlatformPos`（2×2 矩阵版） | 139-186 | 由一次 D 旋转前后 Mark 图像坐标求基准 Mark 相对旋转中心的平台坐标 |
| `vfCalibBenchMarkPlatformPos`（H 矩阵版） | 190-237 | 同上，图像→平台换成 3×3 单应 |
| `vfGetCalibRefineBenchMarkMoveOffset` | 239-252 | 求精：转 D 时 XY 需跟随的补偿量 (I−R)P |
| `vfCalibRefineBenchMarkPlatformPos` | 256-283 | 求精：由 ±θ 两次观测修正基准 Mark 平台坐标 |
| `AngleOffsetCalculate` | 287-326 | 对角补偿：对象/目标矩形对角线夹角 |
| `XYOffsetCalculate` | 329-350 | 对角补偿：按边距 F1/F2 求 XY 居中偏移 |
| `AngleDiagonalCalculate` | 353-383 | 对角补偿：对象对角线方向角 |

### vsAlignToolDef.cpp（平台类型工厂 / UVW 包装）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| `THIS_FILE` / `new DEBUG_NEW`（调试宏） | 7-11 | MFC 调试内存跟踪 |
| `CPlatformX1X2YInfo::ConvertX1X2YPltfmPosToXYDPltfmPos` | 24-41 | 用平台参数构造 `CX1X2Y`，轴值→XYD |
| `CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos` | 49-66 | XYD→X1X2Y 轴值 |
| `CPlatformXY1Y2Info::ConvertXY1Y2PltfmPosToXYDPltfmPos` | 75-93 | Y1Y2X 轴值→XYD |
| `CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos` | 102-121 | XYD→Y1Y2X 轴值 |
| `CPlatformX1X2Y1Y2Info::ConvertX1X2Y1Y2PltfmPosToXYDPltfmPos` | 127-146 | 四轴→XYD |
| `CPlatformX1X2Y1Y2Info::ConvertXYDPltfmPosToX1X2Y1Y2PltfmPos` | 148-167 | XYD→四轴 |
| `CreatePlatformAxisPos(PlatformType)` | 170-242 | 按平台类型 new 对应轴位置对象（7/8 不支持→NULL） |
| `CreateClonePlatformAxisPos(const CPlatformAxisPos*)` | 245-319 | 按运行时类型深拷贝；NULL 入→NULL 出 |
| `PlatformAxisPosIsEqual` | 321-402 | 类型相同且各轴值 `==` |
| 注释掉的 `AngleOffsetCalculate/XYOffsetCalculate/AngleDiagonalCalculate` | 404-503 | 死代码，与 vsAlignBase.cpp 287-383 相同 |

### vsUVW.cpp（UVW 三轴/四轴平台正逆解）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 注释掉的旧版 `CX1X2Y::ConvertXYDPltfmPosToX1X2YPltfmPos` / `CPlatformX1X2YInfo::...` | 8-124 | 死代码（含「右旋 90°」旧模型） |
| `CX1X2Y::ConvertXYDToX1X2Y` | 127-193 | 逆解：XYD→X1、X2、Y 三轴（移动/固定滑块两种） |
| 注释掉的旧版 X1X2Y 正解两份 | 196-364 | 死代码 |
| `CX1X2Y::ConvertX1X2YToXYD` | 366-472 | 正解：X1、X2、Y→XYD（解二次方程） |
| 注释掉的旧版 XY1Y2 正解 | 475-580 | 死代码 |
| `CXY1Y2::ConvertXY1Y2ToXYD` | 585-685 | 正解：Y1、Y2、X→XYD |
| 注释掉的旧版 XY1Y2 逆解 | 689-758 | 死代码 |
| `CXY1Y2::ConvertXYDToXY1Y2` | 764-826 | 逆解：XYD→Y1、Y2、X |
| `CX1X2Y1Y2::ConvertX1X2Y1Y2ToXYD` | 829-935 | 正解：四轴→XYD（只用 X1、X2、Y1） |
| `CX1X2Y1Y2::ConvertXYDToX1X2Y1Y2` | 937-1030 | 逆解：XYD→X1、X2、Y1、Y2 |

### vsAlignTool_FVAL.cpp（vcBaseAlignTool 的 FVAL / 折弯虚拟 Mark 部分）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| `vcBaseAlignTool::SetFVALProcessAlign` | 17-20 | 置 `m_bFVALProcess`，使 `ExecuteAlign` 改走 FVAL |
| `vcBaseAlignTool::SetBendInspectTransmitAlign` | 22-25 | 置 `m_bBendInspectTransmitAlign` |
| `vcBaseAlignTool::GetObjectMarkPlatformPos_Aligned` | 27-38 | 读出「对位后对象平台坐标」数组 |
| `vcBaseAlignTool::SetObjectMarkPlatformPos_Aligned` | 40-51 | 写入对位后对象平台坐标（同时写折弯检测副本） |
| `vcBaseAlignTool::SetBendInspectObjectVirtualMarkOffset` | 54-65 | 写折弯检测用虚拟 Mark 局部偏移 |
| `vcBaseAlignTool::ExecuteAlign_FVAL` | 67-606 | FVAL 虚拟连续对位主计算 |
| `vcBaseAlignTool::ConvertCurPlatformPosToImagePos_FVAL` | 609-750 | 平台坐标→当前图像坐标（2×2 或 H 逆） |
| `vcBaseAlignTool::AlignToolLogRecord_MarkRecord` | 752-811 | 写 `D:\VisionASMLog\Virtual-RealMarkCalculateInfo%d.txt` |
| `vcBaseAlignTool::RecordVirtualMarkAndRealMarkInfo` | 814-907 | 虚拟/实际 Mark 偏差写 CSV |
| `vcBaseAlignTool::SaveCSVMarkRecord` | 909-958 | `CreateFile` 追加写文件 |
| `vcBaseAlignTool::CalculateObjectToVirtualMarkOffset_NoVirtualSearch` | 961-1045 | 不搜虚拟 Mark，直接采用手输局部偏移 |
| `vcBaseAlignTool::ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem` | 1047-1247 | 在实时对象 Mark 局部坐标系里求虚拟 Mark 偏移 |
| `vcBaseAlignTool::ExecuteCoordinateCompensation_FVAL` | 1249-1314 | FVAL 专用补偿（只支持 Mark 坐标系） |
| `vcBaseAlignTool::MarkCoordOffsetRotationObjectPlatformPos_FVAL` | 1317-1372 | 绕产品中心旋转补偿 |
| `vcBaseAlignTool::MarkCoordOffsetXYObjectPltfmPt_FVAL` | 1375-1447 | 沿产品角度方向平移补偿 |

### vsAlignToolParam.cpp（参数/数据类，307 个函数体，Set/Get 成对合并一行）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| `CProductSizeInfo::CProductSizeInfo`() | 13-23 | 产品尺寸 L1/W1/L2/W2、F1/F2 清零，m_bOffsetXYEnable=false |
| `CProductOffsetInfo::CProductOffsetInfo`() | 27-36 | 补偿方向取反 / XY 对调开关全 FALSE |
| `CProductPositionVirtualInfo::CProductPositionVirtualInfo`() | 39-45 | 对象/目标位置虚拟模式全关、模式 0 |
| `CAlignCheckInfo::CAlignCheckInfo`() | 47-119 | 距离/角度检查缺省 0.01，开关 FALSE，检查模式 0 |
| `CCalibrateParam::CCalibrateParam`() | 125-149 | 标定走位缺省（0.2/0.2/0.5°、求精 0.5°×3、延时 100ms） |
| `CCalibrateParam::~CCalibrateParam`() | 151-154 | 析构，释放动态成员 |
| `CCalibrateParam::CCalibrateParam`(const CCalibrateParam& lCP) | 156-176 | 拷贝构造（深拷贝） |
| `CCalibrateParam::operator=`(const CCalibrateParam& lCP) | 178-204 | 深赋值 |
| `CCalibrateParam::operator==`(const CCalibrateParam& lCP) | 206-236 | 相等比较 |
| `CCalibrateParam::operator!=`(const CCalibrateParam& lCP) | 238-241 | 取反 == |
| `CCalibrateParam::SetPlatformCalibMovement` / `CCalibrateParam::GetPlatformCalibMovement` | 287-290 / 292-295 | 设置/读取：平台标定走位量 X/Y(mm)/D(°) |
| `CCalibrateParam::SetCameraCalibMovement` / `CCalibrateParam::GetCameraCalibMovement` | 297-300 / 302-305 | 设置/读取：相机轴标定走位量 |
| `CCalibrateParam::SetPlatformCalibRefineMoveD` / `CCalibrateParam::GetPlatformCalibRefineMoveD` | 318-321 / 323-326 | 设置/读取：求精 D 角（°） |
| `CCalibrateParam::SetPlatformCalibRefineTime` / `CCalibrateParam::GetPlatformCalibRefineTime` | 328-331 / 333-336 | 设置/读取：求精次数 |
| `CCalibrateParam::SetSearchDelayTime` / `CCalibrateParam::GetSearchDelayTime` | 338-341 / 343-346 | 设置/读取：搜索延时 ms |
| `CCalibrateParam::SetCalibMarkPatternMode` / `CCalibrateParam::GetCalibMarkPatternMode` | 348-351 / 353-356 | 设置/读取：标定模式（模板/二维码/靶标/手动） |
| `CCalibratedInfo::CCalibratedInfo`() | 362-399 | H/H1/H2/H3 置单位阵，指针 NULL，无效 |
| `CCalibratedInfo::CCalibratedInfo`(PlatformType ePlatformType, Ca…) | 401-438 | 带参构造：按数量/平台类型分配成员 |
| `CCalibratedInfo::CCalibratedInfo`(const CCalibratedInfo& lCInfo) | 440-505 | 拷贝构造（深拷贝） |
| `CCalibratedInfo::operator=`(const CCalibratedInfo& lCInfo) | 507-594 | 深赋值 |
| `CCalibratedInfo::operator==`(const CCalibratedInfo& calibIn…) | 596-637 | 相等比较 |
| `CCalibratedInfo::operator!=`(const CCalibratedInfo& calibIn…) | 639-642 | 取反 == |
| `CCalibratedInfo::~CCalibratedInfo`() | 644-665 | 析构，释放动态成员 |
| `CCalibratedInfo::SetValid`(BOOL bValid) | 1078-1081 | 设置：标定信息有效标志 |
| `CCalibratedInfo::ToString`(CString & Str) | 1083-1087 | 格式化 h0..h8(%.6f) 与基准平台坐标 |
| `CCalibratedInfo::IsValid`() | 1089-1092 | 读取：标定信息有效标志 |
| `CCalibratedInfo::SetPlatformTransferMatrix` / `CCalibratedInfo::GetPlatformTransferMatrix` | 1094-1097 / 1099-1102 | 设置/读取：2×2 图像→平台矩阵 |
| `CCalibratedInfo::SetPlatformTransferH`(const double h[9]) | 1104-1111 | 设置：9 点 H 矩阵（Get 时 h==NULL 返回 false） |
| `CCalibratedInfo::SetPlatformTransferH1`(const double h[9]) | 1113-1120 | 设置：全局二维码 H1：图像→靶标 |
| `CCalibratedInfo::SetPlatformTransferH2`(const double h[9]) | 1122-1129 | 设置：全局二维码 H2：靶标→平台 |
| `CCalibratedInfo::SetPlatformTransferH3`(const double h[9]) | 1131-1138 | 设置：高低平面像素映射 H3 |
| `CCalibratedInfo::GetPlatformTransferH`(double h[9]) | 1140-1153 | 读取：9 点 H 矩阵（Get 时 h==NULL 返回 false） |
| `CCalibratedInfo::GetPlatformTransferH1`(double h[9]) | 1155-1168 | 读取：全局二维码 H1：图像→靶标 |
| `CCalibratedInfo::GetPlatformTransferH2`(double h[9]) | 1170-1183 | 读取：全局二维码 H2：靶标→平台 |
| `CCalibratedInfo::GetPlatformTransferH3`(double h[9]) | 1186-1199 | 读取：高低平面像素映射 H3 |
| `CCalibratedInfo::SetMarkPlatformCoordPos` / `CCalibratedInfo::GetMarkPlatformCoordPos` | 1202-1205 / 1207-1210 | 设置/读取：基准 Mark 相对旋转中心的平台坐标 |
| `CCalibratedInfo::SetMarkPlatformCoordPosRefineOffset` / `CCalibratedInfo::GetMarkPlatformCoordPosRefineOffset` | 1212-1215 / 1217-1220 | 设置/读取：求精前后平台坐标差 |
| `CCalibratedInfo::SetMarkPlatformCoordPosRefineOffsetH1` / `CCalibratedInfo::GetMarkPlatformCoordPosRefineOffsetH1` | 1222-1225 / 1227-1230 | 设置/读取：H1 误差 |
| `CCalibratedInfo::SetMarkPlatformCoordPosRefineOffsetH2` / `CCalibratedInfo::GetMarkPlatformCoordPosRefineOffsetH2` | 1232-1235 / 1237-1240 | 设置/读取：H2 误差 |
| `CCalibratedInfo::SetMarkImgCoordPos` / `CCalibratedInfo::GetMarkImgCoordPos` | 1242-1245 / 1247-1250 | 设置/读取：基准 Mark 图像坐标 |
| `CCalibratedInfo::GetCamPlatformAxisPos`() | 1272-1275 | 读取：标定基准处相机平台轴位置（按类型 new，不含 UVW 类） |
| `CCalibratedInfo::GetCamAxisPlatformAxisPos`() | 1277-1280 | 读取：相机轴所在平台轴位置（按类型 new） |
| `CCalibratedInfo::SetTargetMarkImgCoordPos` / `CCalibratedInfo::GetTargetMarkImgCoordPos` | 1282-1289 / 1291-1305 | 设置/读取：12 个走位点的目标 Mark 图像坐标 |
| `CCalibratedInfo::SetObjectMarkImgCoordPos` / `CCalibratedInfo::GetObjectMarkImgCoordPos` | 1307-1314 / 1316-1330 | 设置/读取：12 个走位点的对象 Mark 图像坐标 |
| `CCalibratedInfo::SetCalibBoardMarkImgCoordPos` / `CCalibratedInfo::GetCalibBoardMarkImgCoordPos` | 1332-1339 / 1341-1355 | 设置/读取：靶标关联 2 点图像坐标 |
| `CCalibratedInfo::SetCalibBoardMarkBoardCoordPos` / `CCalibratedInfo::GetCalibBoardMarkBoardCoordPos` | 1357-1364 / 1366-1380 | 设置/读取：靶标关联 2 点物理坐标 |
| `CCalibratedInfo::SetCalibBoardSize` / `CCalibratedInfo::GetCalibBoardSize` | 1382-1385 / 1387-1391 | 设置/读取：靶标矩形框尺寸 |
| `CCalibratedInfo::SetCameraToGlueOffset` / `CCalibratedInfo::GetCameraToGlueOffset` | 1395-1398 / 1401-1404 | 设置/读取：相机与点胶头位置关系 |
| `CCalibratedInfo::SetPlatformAxisPos` / `CCalibratedInfo::GetPlatformAxisPos` | 1406-1466 / 1468-1471 | 设置/读取：标定基准处平台轴位置（克隆保存） |
| `CCalibratedInfo::SetCamPlatformAxisPos`(CPlatformAxisPos* pAxisPos) | 1473-1524 | 设置：标定基准处相机平台轴位置（按类型 new，不含 UVW 类） |
| `CCalibratedInfo::SetCamAxisPlatformAxisPos`(CPlatformAxisPos* pAxisPos) | 1526-1577 | 设置：相机轴所在平台轴位置（按类型 new） |
| `CCalibratedInfo::SetCamPlatformTransferMatrix` / `CCalibratedInfo::GetCamPlatformTransferMatrix` | 1579-1582 / 1584-1587 | 设置/读取：相机坐标→平台矩阵 |
| `CWeldInfo::CWeldInfo`() | 1888-1900 | 焊接缺省：关、运动量系数(1,1,1)、补偿系数(1,1,0) |
| `CBenchTargetMarkPickInfo::CBenchTargetMarkPickInfo`() | 1906-1910 | 空构造 |
| `CBenchTargetMarkPickInfo::CBenchTargetMarkPickInfo`(const CBenchTargetMarkPickInfo…) | 1912-1959 | 拷贝构造（深拷贝） |
| `CBenchTargetMarkPickInfo::CBenchTargetMarkPickInfo`(int nMarkNum, PlatformType ePl…) | 1961-2002 | 带参构造：按数量/平台类型分配成员 |
| `CBenchTargetMarkPickInfo::operator=`(const CBenchTargetMarkPickInfo…) | 2004-2086 | 深赋值 |
| `CBenchTargetMarkPickInfo::~CBenchTargetMarkPickInfo`() | 2088-2131 | 析构，释放动态成员 |
| `CBenchTargetMarkPickInfo::SetMarkNum` / `CBenchTargetMarkPickInfo::GetMarkNum` | 2578-2612 / 2614-2617 | 设置/读取：Mark 数（resize 各数组） |
| `CBenchTargetMarkPickInfo::SetMarkImageCoordPos` / `CBenchTargetMarkPickInfo::GetMarkImageCoordPos` | 2619-2632 / 2634-2646 | 设置/读取：基准修正点图像坐标（nPos∈[0,4)） |
| `CBenchTargetMarkPickInfo::SetMarkPlatformCoordPos` / `CBenchTargetMarkPickInfo::GetMarkPlatformCoordPos` | 2648-2660 / 2662-2674 | 设置/读取：基准修正点平台坐标（nPos∈[0,4)） |
| `CBenchTargetMarkPickInfo::SetPickPlatformOffset` / `CBenchTargetMarkPickInfo::GetPickPlatformOffset` | 2676-2688 / 2690-2702 | 设置/读取：标准对象 Mark 与拾取旋转中心偏差 |
| `CBenchTargetMarkPickInfo::SetFixPlatformPos`(std::vector< CPlatformAxisPos*…) | 2704-2732 | 设置：基准修复时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::SetFixPlatformPos`(int nIndex, CPlatformAxisPos* …) | 2734-2768 | 设置：基准修复时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::SetPickPlatformPos`(std::vector< CPlatformAxisPos*…) | 2770-2798 | 设置：拾取时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::SetPickPlatformPos`(int nIndex, CPlatformAxisPos* …) | 2800-2834 | 设置：拾取时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::GetFixPlatformPos`(int nPos) | 2982-2985 | 读取：基准修复时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::GetFixPlatformPos`(int nIndex,int nPos) | 2986-2993 | 读取：基准修复时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::GetPickPlatformPos`(int nPos) | 3138-3146 | 读取：拾取时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::GetPickPlatformPos`(int nIndex,int nPos) | 3148-3161 | 读取：拾取时平台轴绝对位置 |
| `CBenchTargetMarkPickInfo::SetFixCamPlatformPos` / `CBenchTargetMarkPickInfo::GetFixCamPlatformPos` | 3164-3205 / 3208-3219 | 设置/读取：基准修复时相机轴位置（仅 XY/X/Y） |
| `CBenchTargetMarkPickInfo::SetPickInfoValid`(int nMarkIndex, int nAngleInde…) | 3221-3230 | 设置：某 Mark 某角度拾取信息有效位 |
| `CBenchTargetMarkPickInfo::GetPickInfoValidate`(int nMarkIndex, int nAngleInde…) | 3232-3243 | 读取：某 Mark 某角度拾取信息有效位 |
| `CBendInfo::CBendInfo`() | 3251-3296 | 折弯缺省（精度判定模式 2、移动上限 0.01） |
| `CAlignerParam::CAlignerParam`() | 3305-3500 | 对位参数全部缺省值（见工作原理 §11） |
| `CAlignerParam::CAlignerParam`(const CAlignerParam& lPTInfo) | 3502-3692 | 拷贝构造（深拷贝） |
| `CAlignerParam::~CAlignerParam`() | 3694-3730 | 析构，释放动态成员 |
| `CAlignerParam::operator=`(const CAlignerParam& lPTInfo) | 3732-3931 | 深赋值 |
| `CAlignerParam::SetAlignerPrecision` / `CAlignerParam::GetAlignerPrecision` | 3933-3936 / 3938-3941 | 设置/读取：对位精度阈值 X/Y/D |
| `CAlignerParam::SetAlignerMaxTime` / `CAlignerParam::GetAlignerMaxTime` | 3943-3946 / 3948-3951 | 设置/读取：最大对位次数 |
| `CAlignerParam::SetAlignerPrecisionType` / `CAlignerParam::GetAlignerPrecisionType` | 3953-3956 / 3958-3961 | 设置/读取：精度判定类型（0=产品偏差） |
| `CAlignerParam::SetSearchDelayTime` / `CAlignerParam::GetSearchDelayTime` | 3964-3967 / 3969-3972 | 设置/读取：搜索延时 ms |
| `CAlignerParam::SetObjectSearchDelayTime` / `CAlignerParam::GetObjectSearchDelayTime` | 3976-3979 / 3981-3984 | 设置/读取：对象搜索延时 ms |
| `CAlignerParam::SetObjectSearchDelayTime2` / `CAlignerParam::GetObjectSearchDelayTime2` | 3987-3990 / 3992-3995 | 设置/读取：对象搜索延时 2 ms |
| `CAlignerParam::SetEnableObjectSearchDelayTime2` / `CAlignerParam::GetEnableObjectSearchDelayTime2` | 3997-4000 / 4002-4005 | 设置/读取：是否启用对象延时 2 |
| `CAlignerParam::SetAligner2Vs2Type` / `CAlignerParam::GetAligner2Vs2Type` | 4008-4011 / 4013-4016 | 设置/读取：2v2 对位模式（9 种） |
| `CAlignerParam::SetAligner3Vs3Type` / `CAlignerParam::GetAligner3Vs3Type` | 4020-4023 / 4025-4028 | 设置/读取：3v3 对位模式（4 种） |
| `CAlignerParam::SetAligner4Vs4Type` / `CAlignerParam::GetAligner4Vs4Type` | 4031-4034 / 4036-4039 | 设置/读取：4v4 对位模式（13 种） |
| `CAlignerParam::SetAligner5Vs5Type` / `CAlignerParam::GetAligner5Vs5Type` | 4042-4045 / 4047-4050 | 设置/读取：5v5 对位模式（6 种） |
| `CAlignerParam::SetAlignerMoveType`(AlignerMoveType type) | 4066-4069 | 设置：对位自由度 XYD/XY/XD/YD/X/Y/D |
| `CAlignerParam::SetAlignerWeight` / `CAlignerParam::GetAlignerWeight` | 4072-4075 / 4076-4079 | 设置/读取：权重系数 |
| `CAlignerParam::SetAlignerCirclePos` / `CAlignerParam::GetAlignerCirclePos` | 4081-4084 / 4086-4089 | 设置/读取：圆位置索引 |
| `CAlignerParam::GetAlignerMoveType`() | 4092-4095 | 读取：对位自由度 XYD/XY/XD/YD/X/Y/D |
| `CAlignerParam::SetAlignAngleVecticalMode` / `CAlignerParam::GetAlignAngleVecticalMode` | 4109-4112 / 4115-4118 | 设置/读取：目标/对象角度垂直模式 |
| `CAlignerParam::EnableEightShapeAlign`(BOOL bEnable) | 4121-4124 | 设置：八字对位开关 |
| `CAlignerParam::GetEnableEightShapeAlign`() | 4125-4128 | 读取：八字对位开关 |
| `CAlignerParam::EnableMulMarkMode` / `CAlignerParam::GetMulMarkMode` | 4130-4133 / 4134-4137 | 设置/读取：多 Mark 模式（同搜索结果不同位置） |
| `CAlignerParam::SetEightShapeAlignMode` / `CAlignerParam::GetEightShapeAlignMode` | 4138-4141 / 4142-4145 | 设置/读取：八字对位模式 |
| `CAlignerParam::SetEightShapeAngle` / `CAlignerParam::GetEightShapeAngle` | 4147-4150 / 4151-4154 | 设置/读取：八字角度 |
| `CAlignerParam::EnableAlnOffsetReverseX`(BOOL bEnable) | 4156-4159 | 设置：输出 X 取反开关 |
| `CAlignerParam::EnableAlnOffsetReverseY`(BOOL bEnable) | 4160-4163 | 设置：输出 Y 取反开关 |
| `CAlignerParam::EnableAlnOffsetReverseD`(BOOL bEnable) | 4164-4167 | 设置：输出 D 取反开关 |
| `CAlignerParam::GetEnableAlnOffsetReverseX`() | 4169-4172 | 读取：输出 X 取反开关 |
| `CAlignerParam::GetEnableAlnOffsetReverseY`() | 4173-4176 | 读取：输出 Y 取反开关 |
| `CAlignerParam::GetEnableAlnOffsetReverseD`() | 4177-4180 | 读取：输出 D 取反开关 |
| `CAlignerParam::EnableAlnTargetFixOffset`(BOOL bEnable) | 4182-4185 | 设置：目标固定补偿（25 组，越界返回零/false） |
| `CAlignerParam::GetEnableAlnTargetFixOffset`() | 4186-4189 | 读取：目标固定补偿（25 组，越界返回零/false） |
| `CAlignerParam::SetTargetOffsetType` / `CAlignerParam::GetTargetOffsetType` | 4191-4194 / 4196-4199 | 设置/读取：目标固定补偿类型 |
| `CAlignerParam::SetAlnTargetFixOffset` / `CAlignerParam::GetAlnTargetFixOffset` | 4202-4211 / 4214-4223 | 设置/读取：目标固定补偿（25 组，越界返回零/false） |
| `CAlignerParam::GetCurTargetFixOffset`() | 4224-4228 | 读取：当前索引的目标固定补偿 |
| `CAlignerParam::EnableAlnTargetOffset`(BOOL bEnable) | 4231-4234 | 设置：多次对位目标补偿开关 |
| `CAlignerParam::GetEnableAlnTargetOffset`() | 4235-4238 | 读取：多次对位目标补偿开关 |
| `CAlignerParam::GetAlnTargetOffsetX` / `CAlignerParam::SetAlnTargetOffsetX` | 4239-4242 / 4243-4246 | 读取：目标补偿 X |
| `CAlignerParam::GetAlnTargetOffsetY` / `CAlignerParam::SetAlnTargetOffsetY` | 4247-4250 / 4251-4254 | 读取：目标补偿 Y |
| `CAlignerParam::EnableAlnSendTargetOffsetToPLC`(BOOL bEnable) | 4255-4258 | 设置：是否把目标偏移发给 PLC |
| `CAlignerParam::GetEnableAlnSendTargetOffsetToPLC`() | 4259-4262 | 读取：是否把目标偏移发给 PLC |
| `CAlignerParam::SetAlignerOffsetCoordType` / `CAlignerParam::GetAlignerOffsetCoordType` | 4264-4267 / 4269-4272 | 设置/读取：补偿坐标系（Mark/平台/混合/对角） |
| `CAlignerParam::SetAlignerOffset` / `CAlignerParam::GetAlignerOffset` | 4274-4278 / 4280-4284 | 设置/读取：对位补偿（无参=当前索引；带索引越界返回零/false） |
| `CAlignerParam::SetAlignerOffsetTip` / `CAlignerParam::GetAlignerOffsetTip` | 4287-4296 / 4298-4306 | 设置/读取：补偿备注（越界返回 "------"） |
| `CAlignerParam::SetAlignerBaseOffset` / `CAlignerParam::GetAlignerBaseOffset` | 4309-4312 / 4314-4317 | 设置/读取：基础补偿 |
| `CAlignerParam::SetAlignerOffsetNum` / `CAlignerParam::GetAlignerOffsetNum` | 4321-4332 / 4333-4336 | 设置/读取：补偿表长度（≤0 拒绝） |
| `CAlignerParam::SetAlignerOffset` / `CAlignerParam::GetAlignerOffset` | 4338-4347 / 4350-4359 | 设置/读取：对位补偿（无参=当前索引；带索引越界返回零/false） |
| `CAlignerParam::SetCurAlignerOffsetIndex` / `CAlignerParam::GetCurAlignerOffsetIndex` | 4362-4371 / 4373-4376 | 设置/读取：当前补偿索引（-1 实际被无符号比较拒绝） |
| `CAlignerParam::SetCurAlignerTarFixOffsetIndex` / `CAlignerParam::GetCurAlignerTarFixOffsetIndex` | 4378-4387 / 4388-4391 | 设置/读取：当前目标固定补偿索引 |
| `CAlignerParam::SetAlignerBenchOffsetNum` / `CAlignerParam::GetAlignerBenchOffsetNum` | 4394-4405 / 4406-4409 | 设置/读取：基准补偿表长度 |
| `CAlignerParam::SetAlignerBenchOffset` / `CAlignerParam::GetAlignerBenchOffset` | 4411-4420 / 4423-4432 | 设置/读取：基准补偿（无参=当前索引） |
| `CAlignerParam::SetCurAlignerBenchOffsetIndex` / `CAlignerParam::GetCurAlignerBenchOffsetIndex` | 4435-4444 / 4446-4449 | 设置/读取：当前基准补偿索引 |
| `CAlignerParam::GetAlignerBenchOffset`() | 4451-4454 | 读取：基准补偿（无参=当前索引） |
| `CAlignerParam::SetTargetMarkPatternNum` / `CAlignerParam::GetTargetMarkPatternNum` | 4489-4502 / 4504-4508 | 设置/读取：目标模板数（<0 忽略） |
| `CAlignerParam::SetTargetCandidateEnable` / `CAlignerParam::GetTargetCandidateEnable` | 4540-4543 / 4545-4548 | 设置/读取：目标候补搜索开关 |
| `CAlignerParam::SetTargetCandidateSyncEnable` / `CAlignerParam::GetTargetCandidateSyncEnable` | 4551-4554 / 4556-4559 | 设置/读取：目标候补成对搜索开关 |
| `CAlignerParam::SetTargetCandidateOffsetEnable` / `CAlignerParam::GetTargetCandidateOffsetEnable` | 4608-4617 / 4619-4627 | 设置/读取：目标第 n 候补有效位 |
| `CAlignerParam::SetObjectCandidateEnable` / `CAlignerParam::GetObjectCandidateEnable` | 4680-4683 / 4685-4688 | 设置/读取：对象候补搜索开关 |
| `CAlignerParam::SetObjectCandidateSyncEnable` / `CAlignerParam::GetObjectCandidateSyncEnable` | 4691-4694 / 4696-4699 | 设置/读取：对象候补成对搜索开关 |
| `CAlignerParam::SetObjectCandidateOffsetEnable` / `CAlignerParam::GetObjectCandidateOffsetEnable` | 4749-4758 / 4760-4768 | 设置/读取：对象第 n 候补有效位 |
| `CAlignerParam::SetBenchTargetMarkPickEnable` / `CAlignerParam::GetBenchTargetMarkPickEnable` | 4805-4808 / 4810-4813 | 设置/读取：拾取基准开关 |
| `CAlignerParam::SetBenchTargetMarkPickInfo` / `CAlignerParam::GetBenchTargetMarkPickInfo` | 4815-4829 / 4831-4834 | 设置/读取：拾取基准信息（Set 深拷贝，Get 返回指针） |
| `CAlignerParam::SetObjectMarkPatternNum` / `CAlignerParam::GetObjectMarkPatternNum` | 4836-4849 / 4851-4855 | 设置/读取：对象模板数 |
| `CAlignerParam::SetVirtualObjectMarkEnable` / `CAlignerParam::GetVirtualObjectMarkEnable` | 4884-4887 / 4889-4892 | 设置/读取：虚拟对象 Mark 开关 |
| `CAlignerParam::SetVirtualObjectMarkPatternNum` / `CAlignerParam::GetVirtualObjectMarkPatternNum` | 4894-4903 / 4905-4909 | 设置/读取：虚拟 Mark 数（Get 按偏移数组长度回写） |
| `CAlignerParam::SetVirtualObjectMarkOffset` / `CAlignerParam::GetVirtualObjectMarkOffset` | 4938-4950 / 4952-4964 | 设置/读取：虚拟 Mark 偏移 |
| `CAlignerParam::SetCalibTargetMarkEnable` / `CAlignerParam::GetCalibTargetMarkEnable` | 4996-4999 / 5001-5004 | 设置/读取：关联标定 Mark 开关 |
| `CAlignerParam::SetCalibTargetMarkPatternMode` / `CAlignerParam::GetCalibTargetMarkPatternMode` | 5008-5011 / 5012-5015 | 设置/读取：关联标定模板类型 |
| `CAlignerParam::SetCalibTargetDMCodeOutLineEnable`(BOOL bEnable) | 5017-5020 | 设置：二维码关联剔除外点开关 |
| `CAlignerParam::SetCalibTargetDMCodeOutLinePercent`(double dVal) | 5022-5025 | 设置：二维码关联剔除比例 |
| `CAlignerParam::SetCalibTargetMarkPatternNum` / `CAlignerParam::GetCalibTargetMarkPatternNum` | 5027-5035 / 5037-5041 | 设置/读取：关联标定模板数 |
| `CAlignerParam::SetInspectCandidateEnable` / `CAlignerParam::GetInspectCandidateEnable` | 5093-5096 / 5098-5101 | 设置/读取：检测候补开关 |
| `CAlignerParam::SetInspectCandidateSyncEnable` / `CAlignerParam::GetInspectCandidateSyncEnable` | 5104-5107 / 5109-5112 | 设置/读取：检测候补成对开关 |
| `CAlignerParam::SetInspectMarkPatternNum` / `CAlignerParam::GetInspectMarkPatternNum` | 5116-5124 / 5126-5130 | 设置/读取：检测模板数 |
| `CAlignerParam::SetInspectCandidateOffsetEnable` / `CAlignerParam::GetInspectCandidateOffsetEnable` | 5185-5194 / 5196-5204 | 设置/读取：检测第 n 候补有效位 |
| `CAlignerParam::SetProductSizeInfo` / `CAlignerParam::GetProductSizeInfo` | 5219-5222 / 5224-5227 | 设置/读取：对角补偿用产品尺寸 |
| `CAlignerParam::SetPositionModeInfo` / `CAlignerParam::GetPositionModeInfo` | 5231-5234 / 5236-5239 | 设置/读取：拍照位置模式（对角 0/1） |
| `CAlignerParam::SetProductOffsetInfo` / `CAlignerParam::GetProductOffsetInfo` | 5242-5245 / 5247-5250 | 设置/读取：补偿方向取反/XY 对调设置 |
| `CAlignerParam::SetObjectSearchShutter` / `CAlignerParam::GetObjectSearchShutter` | 5355-5370 / 5372-5386 | 设置/读取：对象[模板][候补]相机参数 |
| `CAlignerParam::SetTargetSearchShutter` / `CAlignerParam::GetTargetSearchShutter` | 5388-5403 / 5405-5419 | 设置/读取：目标[模板][候补]相机参数 |
| `CAlignerParam::SetCalibTargetSearchShutter` / `CAlignerParam::GetCalibTargetSearchShutter` | 5422-5437 / 5439-5453 | 设置/读取：关联标定[模板][候补]相机参数 |
| `CAlignerParam::SetVirtualObjectSearchShutter` / `CAlignerParam::GetVirtualObjectSearchShutter` | 5456-5471 / 5473-5487 | 设置/读取：虚拟对象[模板][候补]相机参数 |
| `CAlignerParam::SetInspectSearchShutter` / `CAlignerParam::GetInspectSearchShutter` | 5490-5505 / 5507-5521 | 设置/读取：检测[模板][候补]相机参数 |
| `CAlignerParam::SetEnableObjectSearchShutter` / `CAlignerParam::GetEnableObjectSearchShutter` | 5526-5541 / 5543-5557 | 设置/读取：对象相机参数启用位 |
| `CAlignerParam::SetEnableTargetSearchShutter` / `CAlignerParam::GetEnableTargetSearchShutter` | 5561-5576 / 5578-5592 | 设置/读取：目标相机参数启用位 |
| `CAlignerParam::SetEnableCalibTargetSearchShutter` / `CAlignerParam::GetEnableCalibTargetSearchShutter` | 5596-5611 / 5613-5627 | 设置/读取：关联标定相机参数启用位 |
| `CAlignerParam::SetEnableVirtualObjectSearchShutter` / `CAlignerParam::GetEnableVirtualObjectSearchShutter` | 5632-5647 / 5649-5663 | 设置/读取：虚拟对象相机参数启用位 |
| `CAlignerParam::SetEnableInspectSearchShutter` / `CAlignerParam::GetEnableInspectSearchShutter` | 5666-5681 / 5683-5697 | 设置/读取：检测相机参数启用位 |
| `CAlignerParam::SetEnableMutiTarget` / `CAlignerParam::GetEnableMutiTarget` | 5699-5702 / 5703-5706 | 设置/读取：多目标开关 |
| `CAlignerParam::SetAlignCheckInfo` / `CAlignerParam::GetAlignCheckInfo` | 5720-5723 / 5725-5728 | 设置/读取：对位检查信息（越界读返回第 0 个） |
| `CAlignerParam::SetAlignCheckInfo` / `CAlignerParam::GetAlignCheckInfo` | 5730-5738 / 5740-5750 | 设置/读取：对位检查信息（越界读返回第 0 个） |
| `CAlignerParam::SetMultiCalibExtensionMaxNum`(int nMultiCalibExtensionMaxNum) | 5752-5758 | 设置：扩展产品数，同步 resize 检查信息与点胶数组 |
| `CAlignerParam::SetWeldInfo` / `CAlignerParam::GetWeldInfo` | 5772-5775 / 5777-5780 | 设置/读取：焊接参数 |
| `CAlignerParam::SetProductPositionVirtualInfo` / `CAlignerParam::GetProductPositionVirtualInfo` | 5783-5786 / 5788-5791 | 设置/读取：产品虚拟位置信息 |
| `CAlignerParam::SetBendInfo` / `CAlignerParam::GetBendInfo` | 5805-5808 / 5810-5813 | 设置/读取：折弯参数 |
| `CAlignerParam::SetAlignOffsetByArea` / `CAlignerParam::GetAlignOffsetByArea` | 5815-5818 / 5820-5823 | 设置/读取：按区域补偿参数 |
| `CAlignerParam::SetGlueTeachInfoEnable` / `CAlignerParam::GetGlueTeachInfoEnable` | 5824-5827 / 5829-5832 | 设置/读取：点胶示教开关 |
| `CAlignerParam::SetObjectMultiMarkMode` / `CAlignerParam::GetObjectMultiMarkMode` | 5834-5837 / 5839-5842 | 设置/读取：对象多角点模式 |
| `CAlignerParam::SetTargetMultiMarkMode` / `CAlignerParam::GetTargetMultiMarkMode` | 5844-5847 / 5849-5852 | 设置/读取：目标多角点模式 |
| `CAlignerParam::SetOnlineOffset` / `CAlignerParam::GetOnlineOffset` | 5856-5859 / 5861-5864 | 设置/读取：实时补偿参数 |
| `CAlignerParam::SetOnlineOffsetEnable` / `CAlignerParam::GetOnlineOffsetEnable` | 5866-5869 / 5871-5874 | 设置/读取：实时补偿开关 |
| `CAlignerParam::SetGlueTeachInfo` / `CAlignerParam::GetGlueTeachInfo` | 5901-5920 / 5922-5930 | 设置/读取：第 nExIndex 份点胶示教（Set 深拷贝） |
| `CGlueTeachInfo::CGlueTeachInfo`(void) | 5937-5943 | 定位 Mark 2、点胶点 0、无效 |
| `CGlueTeachInfo::CGlueTeachInfo`(int nMarkGlueNum,int nMarkNum,…) | 5945-5965 | 带参构造：按数量/平台类型分配成员 |
| `CGlueTeachInfo::CGlueTeachInfo`(const CGlueTeachInfo& lBTMFInf…) | 5967-5992 | 拷贝构造（深拷贝） |
| `CGlueTeachInfo::operator=`(const CGlueTeachInfo& lBTMFInf…) | 5994-6036 | 深赋值 |
| `CGlueTeachInfo::~CGlueTeachInfo`(void) | 6102-6126 | 析构，释放动态成员 |
| `CGlueTeachInfo::operator==`(const CGlueTeachInfo& lCP) | 6283-6286 | 相等比较 |
| `CGlueTeachInfo::operator!=`(const CGlueTeachInfo& lCP) | 6288-6291 | 取反 == |
| `CGlueTeachInfo::SetGlueTeachMarkNum` / `CGlueTeachInfo::GetGlueTeachMarkNum` | 6294-6307 / 6309-6312 | 设置/读取：点胶点数（≤0 忽略） |
| `CGlueTeachInfo::SetGlueBenchMarkNum` / `CGlueTeachInfo::GetGlueBenchMarkNum` | 6316-6345 / 6347-6350 | 设置/读取：定位 Mark 数 |
| `CGlueTeachInfo::SetGlueTeachMarkImageCoordPos` / `CGlueTeachInfo::GetGlueTeachMarkImageCoordPos` | 6354-6366 / 6368-6380 | 设置/读取：定位 Mark 示教图像坐标 |
| `CGlueTeachInfo::SetGlueTeachMarkPlatformCoordPos` / `CGlueTeachInfo::GetGlueTeachMarkPlatformCoordPos` | 6382-6394 / 6397-6409 | 设置/读取：定位 Mark 示教平台坐标 |
| `CGlueTeachInfo::SetGlueTeachMarkAxisPos` / `CGlueTeachInfo::GetGlueTeachMarkAxisPos` | 6411-6438 / 6511-6518 | 设置/读取：示教时平台轴位置 |
| `CGlueTeachInfo::SetGlueTeachPosOffset` / `CGlueTeachInfo::GetGlueTeachPosOffset` | 6520-6532 / 6534-6546 | 设置/读取：点胶点偏移 |
| `CGlueTeachInfo::SetGlueTeachPlatformPosAngle` / `CGlueTeachInfo::GetGlueTeachPlatformPosAngle` | 6548-6560 / 6562-6573 | 设置/读取：点胶点角度 |
| `CGlueTeachInfo::SetGlueTeachPlatformAbsCoordPos` / `CGlueTeachInfo::GetGlueTeachPlatformAbsCoordPos` | 6575-6587 / 6589-6601 | 设置/读取：点胶点绝对平台坐标 |
| `CGlueTeachInfo::SetGlueTeachPlatformRelCoordPos` / `CGlueTeachInfo::GetGlueTeachPlatformRelCoordPos` | 6603-6615 / 6617-6629 | 设置/读取：点胶点相对坐标 |
| `CGlueTeachInfo::SetCameraToGlueOffset` / `CGlueTeachInfo::GetCameraToGlueOffset` | 6631-6634 / 6637-6640 | 设置/读取：相机与点胶头位置关系 |
| 宏 `THIS_FILE` / `new DEBUG_NEW` | 5-9 | MFC 调试宏 |
| 注释掉的旧版 CCalibratedInfo 构造/拷贝/赋值/比较 | 667-1076, 1589-1869 | 死代码（逐类型 switch 版，已被 CreateClonePlatformAxisPos 取代） |
| 注释掉的 `CPCBInfo`、`CBenchTargetMarkFixInfo` 存取、各 PatternID 存取、6v6 类型、候补补偿值数组、PosPatInfo、PCB/折弯检测范围存取 | 1876-1882, 2133-2576, 2838-2978, 2996-3136, 4052-4063, 4457-4535, 4563-4605, 4630-4674, 4703-4744, 4772-4801, 4857-4936, 4966-4993, 5043-5091, 5134-5181, 5207-5215, 5253-5351, 5708-5717, 5760-5769, 5793-5802, 5876-5897, 6038-6100, 6128-6281, 6440-6509 | 死代码 |

## 工作原理

### 1. 符号与坐标约定（全库通用）
- 角度一律「度」，类型 `scDegree`；`cos(scDegree)` 等是库内重载（svAngle.h）。`SignedNormMod180()` 是 **const、返回新值** 的函数，规范到 [−90°,90°)（Include/svAngle.h:96）。
- 「平台标准方向」（库对外）：X 向右为正、Y 向下为正、D 顺时针为正（左手系）；「算法方向」：X 右、Y 上、逆时针（右手系）。UVW 计算入口统一做 `x=X0, y=−Y0, θ=−D0`，出口再反变换（vsUVW.cpp:134-136, 409-411）。
- 轴方向开关 `eDirectNegative=−1 / eDirectPositive=1`（vsAlignToolDef.h:364-365）：凡是「轴读数差 → 平台位移」都先按开关取反（vsAlignTool_FVAL.cpp:359-369, 655-656）。UVW 用独立枚举 `eUVWAxisDirectNegative=−1`（vsUVW.h:15）。
- 平台类型枚举（vsAlignToolDef.h:318-337）：0 XYD，1 X1X2Y，2 XY1Y2，3 XY，4 YX1X2PD，5 YDPX1X2，6 DXY，7 XD，8 YD，9 XDPY，10 XDPY1，11 XYPD，12 X，13 Y，14 X1X2Y1Y2。工厂对 7、8 返回 NULL（vsAlignToolDef.cpp:205-209）。
- 标定类型：`ePlatformCalib5Point=0`（2×2 矩阵）/`ePlatformCalib9Point=1`（3×3 H）（vsAlignToolDef.h:36-37）。
- 常量：`MAXPOSNUM=10`、`ALIGNOFFSETNUM=25`、`ALIGNBENCHOFFSETNUM=25`、`TARGET/OBJECT/INSPECTCANDIDATENUM=5`（vsAlignToolDef.h:21-30），`CALIBMOVEPOSNUM=12`、`CALIBBOARDMARKPOSNUM=2`（vsAlignToolParam.h:94-95），`BENCH_FIX_POSNUM=4`（vsAlignToolParam.h:932），`MaxAuxiliaryPosNum=4`（每个 `CCoordPos` 带 4 个辅助点，vsAlignToolDef.h:57）。
- `CCoordPos::Offset(dx,dy)` 主点和 4 个辅助点一起平移（vsAlignToolDef.h:212-222）。

### 2. 基础几何（vsAlignBase.cpp）
- `MatrixInvert`（15-93）：全主元 Gauss-Jordan。每步在剩余子阵找 |a| 最大元（记 IS/JS），`d+1.0==1.0` 视为奇异返回 0（即 |pivot| ≲ 1.1e−16，绝对阈值，36-37）；行列交换、`a_kk←1/a_kk`、行缩放、消元、列取负；最后按 k 逆序把行/列换回（81-90）。调用方用它解「两次平移求 2×2 矩阵」的 4×4 线性方程（vsBaseAlignTool.cpp:6090-6110、6497、7862 等）。
- `vf2MatrixProject`（97-105）：$v' = M v$。
- `vfGetTransformRotateShiftPoint`（109-121）：$p' = R(\theta)(p-c) + c + (d_x,d_y)$，$R(\theta)=\begin{pmatrix}\cos\theta&-\sin\theta\\ \sin\theta&\cos\theta\end{pmatrix}$，c 缺省 (0,0)。
- `vfGetTransformShiftAlongRotateAnglePoint`（124-133）：$p' = p + R(\alpha)(d_x,d_y)$，即把在「以 α 为 X 轴的局部系」里给出的位移转到全局。

### 3. 标定：基准 Mark 相对旋转中心的平台坐标
定义：平台坐标系原点 = 旋转中心；`m_cpMarkPlatformCoordPos` = 标定基准位置下「相机里基准像点」相对旋转中心的平台坐标；`m_cpMarkImgCoordPos` = 该像点；`m_PlatformTranferMatrix` M（2×2）或 `m_PlatformTranferH` h（9 元素）把「图像差」映到「平台位移」。

`vfCalibBenchMarkPlatformPos`（2×2 版，139-186）。输入：旋转前 Mark 像 $p_s$、D 旋转 Δθ 后像 $p_r$、基准像 $p_b$：
$$T = R(\Delta\theta)-I=\begin{pmatrix}\cos\Delta\theta-1&-\sin\Delta\theta\\ \sin\Delta\theta&\cos\Delta\theta-1\end{pmatrix},\quad d_s=M(p_s-p_b),\ d_r=M(p_r-p_b)$$
$$P_{start}=T^{-1}(d_r-d_s),\qquad P_{bench}=P_{start}-d_s$$
原理：Mark 随平台绕原点转 Δθ，平台位移 $=R P - P = T P$；`T.Inverse` 失败（Δθ=0 时 det=2(1−cosΔθ)=0）返回 FALSE（158-161）。
H 版（190-237）：$d_\ast=H(p_\ast-p_b)$（`sfHomographyProject`，库在 svHomography 二进制里，按常规 $x'=(h_0x+h_1y+h_2)/(h_6x+h_7y+h_8)$ 理解），另加 $d_0=H(0,0)$：
$$P_{bench}=T^{-1}(d_r-d_s)+d_0-d_s$$
（因为 H 带平移，`H(Δp)−H(0)` 才是位移；223-234）。
调用方式（vsBaseAlignTool.cpp:5915-5947 等）：走位 12 点里 `[0]` 是起点=基准，`[9]` 是 +Δθ、`[10]` 是 −Δθ，分别用 +Δθ、−Δθ 各求一次，**两结果取平均**写入 `SetMarkPlatformCoordPos`；Δθ = `m_dPlatformCalibMovement.m_dAngle`（缺省 0.5°）。

### 4. 标定求精（旋转中心修正）
- `vfGetCalibRefineBenchMarkMoveOffset`（239-252）：已知当前估计 $P$，转 D=θ 时让 Mark 留在原地所需 XY：$(\Delta x,\Delta y)=P-R(\theta)P=(I-R(\theta))P$，ΔD=θ。调用方再按轴方向取反后发给平台（vsBaseAlignTool.cpp:16784-16790）。
- `vfCalibRefineBenchMarkPlatformPos`（256-283）：按上式分别做 +θ、−θ（含 XY 跟随）后测得 Mark 平台坐标 $Q_+$、$Q_-$，旧估计 $P_F$：
$$e=\frac{(-(Q_- - Q_+)_y,\ (Q_- - Q_+)_x)}{2|\sin\theta|},\qquad P_{new}=P_F+e$$
推导：真值 $P_t=P_F+e$，跟随后观测 $=P_t+(R(\pm\theta)-I)e$，两式相减 $Q_- - Q_+=(R(-\theta)-R(\theta))e=2\sin\theta\,(e_y,-e_x)$。θ 取 `m_dPlatformCalibRefineMoveD`（缺省 0.5°），重复次数 `m_nPlatformCalibRefineTime`（缺省 3，注释说明「不是移动次数」，vsAlignToolParam.h:60-61）。

### 5. 平台坐标 → 当前图像坐标（`ConvertCurPlatformPosToImagePos_FVAL`，609-750）
只针对「折弯前预对位、两位置对象目标不分离」（608 行注释）。步骤：
1. 校验 `nIndex∈[0,m_iMarkNum)`、标定信息非空；9 点标定还要求 `IsValid`（612-624）。
2. 轴平移 $\Delta=(X_{cur}-X_{bench},\,Y_{cur}-Y_{bench})$，按 X/Y 方向开关取反（652-656）；按 `GetMidPlatformType()` 清零：XDPY/XDPY1 → ΔY=0；XYPD/XY/X/Y → ΔX=ΔY=0（658-683）。**D 轴不参与**。
3. $P'_{bench}=P_{bench}-\Delta$（平台平移对基准 Mark 平台坐标的影响方向相反，692-694）。
4. $d=P_{in}-P'_{bench}$；像素偏差 $\delta=M^{-1}d$（712-719），若 9 点标定则改为 $\delta=\mathrm{sfHomographyInverseProject}(d,h)$（724-733）。
5. 输出 $p=p_{bench}+\delta$（741-742）。M 不可逆时先返回失败（714-717），哪怕走的是 H 分支。

### 6. UVW 运动学（vsUVW.cpp + 包装 vsAlignToolDef.cpp:24-167）
包装层：从 `CPlatformX1X2YInfo` 等取三个轴方向、三个连接点位置 `m_X1Pos/m_X2Pos/m_YPos`（平台坐标 mm）、滑块类型 `m_nPlatformUVWSliderType`，构造 `CX1X2Y` 后调用。记 $(x,y,\theta)$ 为算法方向下的平台位姿（θ 弧度 = D'/180×**3.14159265**），连接点 $a=(a_x,a_y)$，$s=\sin\theta,\ c=\cos\theta,\ t=\tan\theta,\ k=1/\cos\theta-1$。旋转中心 `ptOri` 写死 (0,0)，所有 const 项为 0。

**逆解（XYD→轴）**：
| 平台 | 移动滑块 `eUVWShiftSlider=1` | 固定滑块 `eUVWFixedSlider=0`（default） |
|---|---|---|
| X1X2Y（127-193） | $X_i=(c-1)a_{ix}-s\,a_{iy}+x$；$Y=s\,a_{Yx}+(c-1)a_{Yy}+y$ | $X_i=k\,a_{ix}-t\,a_{iy}+t\,y+x$；$Y=t\,a_{Yx}+k\,a_{Yy}-t\,x+y$ |
| XY1Y2（764-826） | $X=(c-1)a_{Xx}-s\,a_{Xy}+x$；$Y_i=s\,a_{ix}+(c-1)a_{iy}+y$ | $X=k\,a_{Xx}-t\,a_{Xy}+t\,y+x$；$Y_i=t\,a_{ix}+k\,a_{iy}-t\,x+y$ |
| X1X2Y1Y2（937-1030） | X1、X2 同 X 轴式；Y1、Y2 同 Y 轴式 | 同左（固定滑块式） |
最后各轴若方向为负则取反（158-160、185-187 等）。移动滑块式就是连接点在 $p\mapsto Rp+t$ 下沿轴方向的位移分量。

**正解（轴→XYD）**，先按方向开关把输入取反：
- X1X2Y 移动滑块（370-413）：$A=X_1-X_2+B,\ B=a_{1x}-a_{2x},\ C=a_{1y}-a_{2y}$（由 $X_1-X_2=(c-1)B-sC$ 得 $A=cB-sC$）。$|B|>\varepsilon$：$\Delta=A^2C^2-(A^2-B^2)(B^2+C^2)$，Δ<0 **直接 return（输出不写）**，$s=\frac{-AC\mp\sqrt\Delta}{B^2+C^2}$ 取 |s| 小者；否则 $s=-A/C$。$c=\cos(\arcsin s)$，$x=X_1-(c-1)a_{1x}+s\,a_{1y}$，$y=Y-s\,a_{Yx}-(c-1)a_{Yy}$，$D=\arcsin s\cdot180/3.14159265$。
- X1X2Y 固定滑块（415-469）：A、B、C 同上（$A=B/\cos\theta-tC$）。若 $||B|-|C||<\varepsilon$：$t=(B^2-A^2)/(2AC)$；否则 Δ 初值 0，$|B|>\varepsilon$ 时 $\Delta=A^2C^2-(B^2-C^2)(B^2-A^2)$，Δ<0 return，$t=\frac{AC\mp\sqrt\Delta}{B^2-C^2}$ 取 |t| 小者。$c=\cos(\arctan t),k=1/c-1$，$C_1=X_1-k a_{1x}+t a_{1y}$，$C_2=Y-t a_{Yx}-k a_{Yy}$，$x=(C_1-tC_2)c^2$，$y=C_2+t x$，$D=\arctan t\cdot180/3.14159265$。
- XY1Y2（585-685）：角色对调，$A=Y_1-Y_2+C$，$B=a_{1x}-a_{2x}$，$C=a_{1y}-a_{2y}$。移动：$|C|>\varepsilon$ 时 $\Delta=A^2B^2-(A^2-C^2)(B^2+C^2)$，$s=\frac{AB\mp\sqrt\Delta}{B^2+C^2}$；否则 $s=A/B$；$x=X-(c-1)a_{Xx}+s a_{Xy}$，$y=Y_1-s a_{1x}-(c-1)a_{1y}$。固定：$||B|-|C||<\varepsilon$ 时 $t=(A^2-C^2)/(2AB)$，否则 $\Delta=A^2B^2-(A^2-C^2)(B^2-C^2)$（仅 |C|>ε 计算），$t=\frac{AB\mp\sqrt\Delta}{B^2-C^2}$；$C_1=X-k a_{Xx}+t a_{Xy}$，$C_2=Y_1-t a_{1x}-k a_{1y}$，后同。
- X1X2Y1Y2 正解（829-935）= X1X2Y 公式，把 Y 换成 Y1；**Y2 完全不参与**（也不做方向取反）。
- 出口统一 $X_0=x,\ Y_0=-y,\ D_0=-D$（409-411、465-467 等）。

### 7. 对角补偿（20160510，vsAlignBase.cpp:286-383）
- 产品矩形：对象 L1×W1，目标 L2×W2；`nPosMode`（0/1，越界或任一尺寸 ≤0 返回 false）。模式 0 对角线 $(-L/2,-W/2)\to(L/2,W/2)$，模式 1 $(L/2,-W/2)\to(-L/2,W/2)$。
- `AngleOffsetCalculate`：`sfAngleLine2Line(对象对角线, 目标对角线)` 得夹角（意图规范到 [−90,90)，但见缺陷 1）。
- `XYOffsetCalculate`：$\Delta x=\frac{(L_2-L_1-F_1)-F_1}{2}=\frac{L_2-L_1}{2}-F_1$，$\Delta y=\frac{W_2-W_1}{2}-F_2$；nPosMode 只做校验。
- `AngleDiagonalCalculate`：对象对角线方向角 `GetRotation()` 规范到 [−90°,90°)。
- 调用：vsBaseAlignTool.cpp:30407、32812-32973；界面 DlgOffsetCalculate.cpp:240-290。

### 8. FVAL 虚拟连续对位（`ExecuteAlign_FVAL`，67-606）
协议：PLC 指令串 `"FVAL"`（CommProtocolProcess.h:71），指令值 `eCmdValAutoAlignFVAL=35`（:451）、`eVCmdFVAL=35`（:549）；含义「虚拟自动对准（连续对准）」。入口：收到 FVAL 后 `SetFVALProcessAlign(true)` → `OnlineAlignExFVAL` → `SetFVALProcessAlign(false)`（vsXYDVisionAlign.cpp:3556-3560）；`ExecuteAlign` 见 `m_bFVALProcess` 即转本函数（vsBaseAlignTool.cpp:33110-33113）。
「对象」不靠本次搜索，而是用存储的 `m_ObjectMarkPlatformPos_Aligned`（上次 FVAL 结果，或跨工位从 PLC 读入，见 §10）。流程：
1. 校验：`m_vAlignerCalibInfos[i + m_iMarkNum·m_nAlignnExProductIndex]` 为 NULL → 错 −1，无效 → −2；目标搜索未全部 OK → −4（72-92）。
2. 轴位置：对象/目标轴位置强转 `CPlatformXYDAxisPos*`；目标数组不足 m_iMarkNum 时补 NULL（121-135）。
3. 对象（仅 `nAlnIndex==0`）：$O_i=$ Aligned$_i$；若 `!m_bInnerAlignBench && IsExecuteCoordinateCompensation()`，用 `ExecuteCoordinateCompensation(Aligned, m_VirtualMarkPlatformPos, fixed)` 替换（常规补偿，vsBaseAlignTool.cpp:32648），失败 −7（174-207）。`nAlnIndex>0` 时直接用 Aligned，不再补偿（282-296）。
4. 目标：`GetTargetMarkPlatformPosForAlign()`（vsBaseAlignTool.cpp:18156），任一不 OK → −8（300-305）。
5. 目标轴修正（332-429），令 $s_x,s_y$ 为 X/Y 方向符号：
   - `eTargetMoveByPlatform`：$\Delta x=s_x(X^{obj}_i-X^{tar}_i)$，$\Delta y=s_y(Y^{obj}_i-Y^{tar}_i)$；否则用对象数组 **最后一个** 轴位置：$\Delta x=s_x(X^{obj}_{last}-X^{tar}_i)$…
   - 按平台类型覆盖：XDPY/XDPY1 → Δy=0；XYPD/X/Y → 全 0；XY → 仅当「单相机 && Mark 数≠1 && 未启焊接」时取 $-s_x(X^{obj}_{last}-X^{tar}_i)$、$-s_y(\dots)$，否则 0；其余（XYD 等）若该位置标定模式为 `eCalibManualUseDmCode(3)`/`eCalibManualUseBoard(4)` → 0。
   - $T_i \leftarrow T_i-(\Delta x,\Delta y)$（主点+辅助点）。
6. 目标补偿（功能应用 3，432-441）：`m_bCheckAlnTargetOffsetEnable && !m_bInnerAlignBench` 且偏移非 0：所有 $T_i \leftarrow T_i-(\text{AlnTargetOffsetX},\text{AlnTargetOffsetY})$。
7. 求解：`m_PlatformOffset`、`m_ProductOffset` 清零后 `GetAlginOffset(O,T,product,platform,O_aligned,T_aligned)`（vsBaseAlignTool.cpp:40302），失败 −10（546-555）。各种 1v1..5v5 / 几何 / 最优化 / 权重模式都在那里实现，本函数不感知。
8. 回写（571-595）：先把旧 Aligned 存为 `vVirtualMarkPos`；再令 Aligned$_i$ = $O^{aligned}_i-(\text{PlatformOffset}.x,\ \text{PlatformOffset}.y)$、`m_vbOK=true`（**角度不扣**）。这样下一轮（nAlnIndex+1，平台按 PlatformOffset 走完后）对象位置已跟着平台平移。
9. `RecordVirtualMarkAndRealMarkInfo(vVirtualMarkPos, 目标数组)`：CSV `D:\VisionASMLog\Virtual-RealMark{平台号}.csv`，首次建表头 `Date,Time,VirtualMark0..,RealMark0..,MarkOffset0..`；行内容 `YYYY.MM.DD,HH:MM:SS:mmm,` + `(x，y)`（**全角逗号**，%.3f）。RealMark 取目标坐标的 **辅助点 1**（注释：「CRealMark 的辅助点1为实际的对象平台坐标」，816 行）；偏差 = 虚拟 − 实际。文字日志 `Virtual-RealMarkCalculateInfo%d.txt`，大于 5 000 000 字节即删（806-809）。
日志：`AlignToolLogRecord` 逐步写，`AlignToolLogRecordProduct` 写一整行汇总（含 2 点时 L/角度，4 点时 01/23/02/13 四条边，241-279、462-509）。

错误码 `m_nAlignErrNum`：−1 标定空，−2 标定无效，−3 对象搜索未全 OK，−4 目标搜索未全 OK，−5 对象平台坐标失败，−7 补偿失败，−8 目标平台坐标失败，−10 求解失败。

### 9. FVAL 补偿合成（「反补偿」，1249-1447）
`ExecuteCoordinateCompensation_FVAL`：$b$ = 基础补偿 `m_AlignerBaseOffset`，$o$ = 当前补偿 `GetAlignerOffset()`（当前索引）。任一分量 |·|>1e−6 才补偿；只支持 `eMarkCoord`，其它坐标系类型直接返回 FALSE（调用方记 −7）。顺序：先旋转后平移。
- 旋转（1317-1372）：$(c_p,\alpha_p)$=`GetProductPosAngle(对象)`（vsBaseAlignTool.cpp:28938，按点数选 1v1..5v5 定义产品中心与角度）。$\varphi=-(o_D+b_D)$；若 `m_bInnerAlignBench` 改为 $\varphi=$ `GetAlignerBenchOffset().m_dAngle`（不取负）；若 `m_bEnableProductOffsetDDirection` 再取反。每个主点、辅助点：$p'=R(\varphi)(p-c_p)+c_p$。
- 平移（1375-1447）：在旋转后的点上重算 $(c_p,\alpha_p)$。$d=(-(o_x+b_x),\ -(o_y+b_y))$；X/Y 方向开关各自取反；`m_bEnableProductOffsetXSetting` 时 dx、dy 对调；$p'=p+R(\alpha_p)\,d$。
- 与常规补偿相比是 **负号**，用途是把 FVAL 对位时加进去的补偿「抵消」掉（1103 行注释）。

### 10. 折弯检测：虚拟 Mark 在实时对象坐标系中的偏移
- `ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem`（1047-1247）：校验同上（−1/−2/−3）；实时对象平台坐标 `GetObjectMarkPlatformPosForAlign()`，失败 −5；虚拟点 = Aligned 经 `ExecuteCoordinateCompensation_FVAL`（失败 −7）。只支持 2 个 Mark。局部系：原点 = 实时对象 Mark i，X 轴方向 $\beta=\angle(M_1-M_0)$（度），Y 轴 β+90°。把虚拟点 V 投影到两条轴：长度 $|proj-M_i|$，符号按 **全局** dx<0（Lx）、dy<0（Ly）取负；输出 (Lx, Ly)。调用：vsXYDVisionAlign_Ex.cpp:5444，结果写 PLC；读回后 `SetBendInspectObjectVirtualMarkOffset`（:5565）。
- `CalculateObjectToVirtualMarkOffset_NoVirtualSearch`（961-1045）：校验标定、对象搜索全 OK 且数量 = m_iMarkNum、所有对象轴 D 一致（差 >1e−6 失败）、手输数量 = m_iMarkNum、仅 2 Mark；算出 β 只记日志，输出直接等于手输局部偏移。调用 vsBaseVisionAlign.cpp:38523。
- 跨工位传递：写模式（0）用 `GetObjectMarkPlatformPos_Aligned` 取出后写 PLC；读模式（1）从 PLC 解析后 `SetObjectMarkPlatformPos_Aligned`（vsXYDVisionAlign_Ex.cpp:4826-4935；协议打包 CommProtocolXYDFast.cpp:30019-30168）。`SetObjectMarkPlatformPos_Aligned` 同时写 `_ForBendInspect` 副本，只覆盖 min(已有长度, 输入长度) 个（40-51）。

### 11. 参数结构缺省值（持久化键不在本范围，序列化在 VisionASM10 侧）
| 结构 | 字段 = 缺省（文件:行） |
|---|---|
| CCalibrateParam | 平台走位 X=0.2 mm，Y=0.2 mm，D=0.5°；相机走位 0.2/0.2；求精 D=0.5°；求精次数 3；搜索延时 100 ms；畸变校正关、棋盘格 1×1、外围点 false、强度 16；模式 `eTraditionalCalib(0)`（130-147）。模式枚举：0 模板、1 二维码、2 全局二维码靶标、3/4 手动二维码/手动靶标（vsAlignToolParam.h:20-29） |
| CCalibratedInfo | H/H1/H2/H3=单位阵；求精差值 0；靶标尺寸 (1,1)；无效（362-399）。H1：图像→靶标，H2：靶标→平台，H3：高低平面像素映射（vsAlignToolParam.h:186-189） |
| CAlignerParam | 精度 (0.01,0.01,0.01)；最大对位次数 1；精度类型 0=产品偏差；各延时 0；2v2=`MainPos_Center`、3v3/4v4/5v5=`MainPos_Optimize`；权重 0.8；圆位置 0；移动类型 `eAlignerMove_XYD`；垂直对位 FALSE、模式 2；补偿坐标系 `eMarkCoord`；补偿表 25 组、备注 "------"、当前索引 0；基准补偿 25 组；目标补偿关；多扩展产品 0（检查信息 1 份）；候补启用位各 5 个 false；关联标定 `eSinglePatternSingleMark`、二维码剔除比例 0.05；目标固定补偿 25 组；相机参数表 10×5；拾取关、八字对位关、点胶关、实时补偿关（3305-3500） |
| CAlignCheckInfo | 所有距离/角度/阈值 0.01，开关全 FALSE，`m_nCheckMode` 0=输入模式、1=检测模式（47-119） |
| CBendInfo | 各开关 FALSE；`m_dBendImageRadio`=1.0；`m_nPrecisionJudgeMode`=2；轴移动上限 0.01（3251-3296） |
| CWeldInfo | 关；运动量系数 (1,1,1)；补偿系数 (1,1,0)；目标搜索次数/搜索基准/角度基准 0（1888-1900） |
| CGlueTeachInfo | 定位 Mark 2、点胶点 0、无效（5937-5943） |
对位移动类型枚举 0 XYD、1 XY、2 XD、3 YD、4 X、5 Y、6 D（vsAlignToolParam.h:397-406）；补偿坐标系 0 Mark、1 平台、2 Mark平台混合、3/4 对角（:426-433）；2v2 九种（:817-832），3v3 四种，4v4 十三种，5v5 六种（:839-886）。

## 接口与调用关系
- 本范围调用：`sfHomographyProject/InverseProject`（Include/svHomography.h:38-42）、`sfAngleLine2Line`（svMeasure.h:16）、`scLine::GetRotation/Project`（svLine.h:77,89）、`vcBaseAlignTool::GetAlginOffset`（vsBaseAlignTool.cpp:40302）、`ExecuteCoordinateCompensation`（:32648）、`IsExecuteCoordinateCompensation`（:32632）、`GetTargetMarkPlatformPosForAlign`（:18156）、`GetObjectMarkPlatformPosForAlign`（:21387）、`GetObjectMarkPlatformPosEX`（:24021）、`GetProductPosAngle`（:28938）、`GetMidPlatformType`（:771）、`GetCamNum`（:760）。
- 调用本范围：`vfCalibBenchMarkPlatformPos`（vsBaseAlignTool.cpp:5928/5936/6146/6154/6722…7940，vsXYDAlignTool.cpp:2534/2542）；`MatrixInvert`（vsBaseAlignTool.cpp:6103/6497/7862/8306/8826/9692/10585/12709，vsXYDAlignTool.cpp:2946）；求精两函数（vsBaseAlignTool.cpp:16784/16849/17026）；对角补偿（vsBaseAlignTool.cpp:30407/32812/32862/32921/32973，DlgOffsetCalculate.cpp:240/281/290）；`ExecuteAlign_FVAL`（vsBaseAlignTool.cpp:33113）；FVAL 开关与 Aligned 读写（vsXYDVisionAlign.cpp:3556/3560，vsXYDVisionAlign_Ex.cpp:2115/2122/3670/4838/4935/5444/5565）；UVW 包装（CommProtocolXYDFast.cpp、CommProtocolXYDFast_LianDe.cpp、DlgCalibCheckByFixedTargetAligner.cpp、DlgCalibCheckBySize.cpp、vsBaseVisionAlign.cpp）。

## 复刻要点
1. 角度单位度、坐标单位 mm；UVW 内部 π 用 **3.14159265**（不是 M_PI），正逆解都用它（vsUVW.cpp:144、406 等），要做到逐位一致必须照抄。
2. UVW 入/出口的符号翻转：入口 $y=-Y_0,\ \theta=-D_0$，出口 $Y_0=-y,\ D_0=-D$；轴方向为负时在逆解出口、正解入口各翻一次。
3. 正解两个根取 **绝对值较小** 的那个；Δ<0 时 **不写输出**（调用方拿到的是传入引用原值），复刻时要么保持此行为要么显式报错并记录差异。
4. X1X2Y1Y2 正解忽略 Y2；固定滑块退化判据是 $||B|-|C||<$DBL_EPSILON。
5. 基准 Mark 平台坐标 = ±Δθ 两次结果的算术平均；求精公式分母用 $2|\sin\theta|$。
6. 平台→图像换算只修正 XY 平移、不修正 D；XDPY/XDPY1 只修 X，XY/XYPD/X/Y 不修。
7. FVAL 目标轴修正的分支表（§8 第 5 步）和「非随平台移动时用对象最后一个轴位置」必须原样；回写 Aligned 时只扣平台 XY 偏移、不扣角度。
8. FVAL 补偿是 **负向**：$-(o+b)$，内部基准模式只用基准补偿的 D 且不取负；平移沿产品角度方向（`GetProductPosAngle` 重新在旋转后点上求）。
9. 错误码 −1/−2/−3/−4/−5/−7/−8/−10 的含义与触发顺序要一致（上层把它们映射到 PLC 结果码，属其它分片）。
10. 补偿表、基准补偿表、目标固定补偿表各 25 组；相机参数表 10 位置×5 候补；`CCoordPos` 每点 4 个辅助点，补偿/平移要连辅助点一起动。
11. CSV 记录格式（全角逗号、`%.3f`、日期 `YYYY.MM.DD`、时间 `HH:MM:SS:mmm`）如需兼容现场工具也要照抄。

## 疑点与缺陷
1. **`AngleOffsetCalculate` 没有规范化**：`angleOffset.SignedNormMod180();` 丢弃了返回值（vsAlignBase.cpp:323；该函数是 const 返回新值，svAngle.h:96）。对比 `AngleDiagonalCalculate` 正确地赋值（380）。复刻若「修正」会改变数值，需与现场核对。
2. `vfCalibRefineBenchMarkPlatformPos` 分母用 `fabs(sin)`：若求精角为负，修正方向反了（275-276）。
3. `ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem` 的投影符号用全局 dx/dy 判断（1228、1233），当 β 不在 (−90°,90°) 附近时符号错误；正确做法是与轴单位向量点积。
4. `ExecuteAlign_FVAL` 目标轴数组不足时 resize 出 NULL，随后 `->m_dPosX` 解引用（132-135 → 334）会崩；Mark 数 >10 时 `pt[MAXPOSNUM]` 越界。
5. 补偿在 for-i 循环里对整组重复计算 m 次，且失败判断在赋值之后（193-201、1121-1129）；无害但浪费。
6. `ConvertCurPlatformPosToImagePos_FVAL` 9 点分支仍先要求 2×2 矩阵可逆（714-717）。H 分支把平台位移直接当点做逆投影，与 `vfCalibBenchMarkPlatformPos`(H 版) 先减 $H(0)$ 的做法不对称，若 H 含平移会差一个常量。
7. `MarkCoordOffsetRotationObjectPlatformPos_FVAL` / `...XY..._FVAL` 的输出 `pos` 在循环外声明，`m_dAngle` 从不赋值（恒 0），原角度丢失（1343-1368、1418-1443）。
8. `RecordVirtualMarkAndRealMarkInfo` 数量不符时写的是空串而非错误信息（831）。`SetBendInspectObjectVirtualMarkOffset` 同一句写两遍（60-61）。
9. `ExecuteCoordinateCompensation_FVAL` 取了 `ProductSizeInfo`、`nPositionModeInfo` 但没用（1263-1264）；只支持 `eMarkCoord`。
10. `CalculateObjectToVirtualMarkOffset_NoVirtualSearch` 只在标定指针非空时检查有效性（965-971），空指针被跳过；β 算了没用。
11. `SetCurAlignerOffsetIndex(-1)` / `SetCurAlignerBenchOffsetIndex(-1)` 意图允许 −1，但 `nIndex > size()-1` 是无符号比较，−1 被转成最大值而被拒（4364、4437）；所有 `nIndex > v.size()-1` 写法在空数组时也失效。
12. `CAlignerParam::operator=` 漏拷 `m_AlignPosSet` 与 `m_nCurAlignerTarFixOffsetIndex`（3732-3931，对比拷贝构造 3559/3582/3663）。`SetAlignerPrecisionType(BOOL)` 参数类型与 int 字段不符。
13. `CCalibratedInfo` 拷贝/赋值/比较都漏 `m_cpCameraToGlueOffset`（440-637）；`PlatformAxisPosIsEqual` 不判 NULL，默认构造的两个 `CCalibratedInfo` 比较会崩（vsAlignToolDef.cpp:325）。`SetCamPlatformAxisPos` 的 switch 不含 X1X2Y/XY1Y2/X1X2Y1Y2（1489-1523）。
14. `CGlueTeachInfo` 拷贝构造克隆的是自己刚 resize 出的 NULL（5983），轴位置全丢；`operator==` 恒 TRUE（6283-6286），改动永远检测不到。
15. `CBenchTargetMarkPickInfo::SetMarkNum`、`CGlueTeachInfo::SetGlueBenchMarkNum` 的扩容循环是死代码（resize 后 size==nNum，循环不执行，新槽保持 NULL，2605-2611、6337-6343）；`SetPickPlatformPos(int,..,nPos)` 判 `nPos > BENCH_FIX_POSNUM` 少了等号，nPos=4 越界（2807）；`GetFixPlatformPos(int nPos)`、`SetFixPlatformPos/SetPickPlatformPos(vector,nPos)` 不校验 nPos（2704-2798、2982-2985）。`m_vCalibratedInfo` 公有成员不参与拷贝。
16. `SetMultiCalibExtensionMaxNum` 缩小时直接 resize 点胶指针数组，未 delete 被截掉的对象（5757）。
17. UVW 固定滑块退化分支 $t=(B^2-A^2)/(2AC)$ 在 A=0 或 C=0 时除零；正解 Δ<0 时静默返回不写输出（vsUVW.cpp:390-393、444-447）。
18. 魔数：1e−6 判零（FVAL 多处）、`d+1.0==1.0` 求逆阈值、5 000 000 字节日志上限、日志路径硬编码 `D:\VisionASMLog`。
19. vsUVW.cpp 存在大量注释掉的旧模型（「右旋 90°」安装方式，8-124、196-364、475-580、689-758），与现行公式不同，复刻以现行代码为准。
