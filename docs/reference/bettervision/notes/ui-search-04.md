# ui-search-04 定位工具对话框（第 4 批）：模板库 / 相机图像参数 / 触发设置 / 图像预处理

本分片 4 个对话框（全部参与编译，无 dead 文件；文件内有大段注释掉的死代码单独标出）：

| 文件 | 行数 | 对话框 | 用途 |
|---|---|---|---|
| `VisionASM10/DlgSearchToolModelLibrary.cpp` | 1–3422 | `CDlgSearchToolModelLibrary`（IDD_DLG_SEARCH_TOOL_MODEL_LIBRARY） | 跨工位/跨产品的“定位工具模板库”：缩略图浏览、筛选、选中后把模板拷贝到当前产品的某个位置/候补 |
| `VisionASM10/DlgSysImgRoiParam.h/.cpp` | 1–204 / 1–2911 | `CDlgSysImgRoiParam`（IDD_SYS_IMGROI_PARAM，子窗口） | 系统设置-相机页：选位置、曝光/增益/Gamma、镜像/旋转、十字线、白平衡、触发、光源、预处理、实时采集/存图/手动测量 |
| `VisionASM10/DlgSysImgRoiTriggerSet.h/.cpp` | 1–45 / 1–119 | `CDlgSysImgRoiTriggerSet`（IDD_SYS_IMGROI_TRIGGER_SET） | 相机触发模式/触发源/触发沿/触发延时 |
| `VisionASM10/DlgSysImgRoiImgPreProcess.h/.cpp` | 1–48 / 1–200 | `CDlgSysImgRoiImgPreProcess`（IDD_SYS_IMGROI_PREPROCESS） | 采集图像形态学预处理参数 |

> 本分片**不涉及 PLC 协议**（无寄存器、无指令码）；涉及的是相机参数语义、图像变换管线、模板存储目录与拷贝规则。

## 覆盖清单

### DlgSearchToolModelLibrary.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `IMPLEMENT_DYNAMIC` | 13 | MFC 动态类宏 |
| `CDlgSearchToolModelLibrary::CDlgSearchToolModelLibrary` | 15–63 | 初始化：6 个通道勾选全 TRUE、页码 1、选中 -1、颜色、6 工位缓存表、来源(From)=eNoSearch/-1/-1 |
| `~CDlgSearchToolModelLibrary` | 65–91 | 释放图像、Gui、状态栏、图标、`m_pBaseSearchTool` |
| `ClearGuiDisplay` | 93–125 | 从 16 个 GuiDisplay 容器移除文字项并删除 Gui |
| `ClearcpImage` | 127–134 | Release 当前页缩略图 |
| `DoDataExchange` | 136–176 | DDX：16 个标签、6 个通道勾选、6 个预览文本、3 个下拉框、加载单个/全部单选 |
| `BEGIN_MESSAGE_MAP` | 179–203 | 单击/双击 Gui、翻页、OK、12 个勾选共用刷新、3 个下拉框、2 个单选 |
| `OnInitDialog` | 209–243 | 状态栏 {20,300,-1}、语言、exe 目录、InitDlgItem→LoadAllToolTrainImage→UpdateDlgData |
| `UpdateDialogLanguage` | 245–248 | 从语言包加载窗口文字 |
| `InitDlgItem` | 250–381 | 建 16 个缩略 Gui+1 个预览 Gui、标签配色、Gui 内文字；关联模板通道按平台默认；显示工位勾选；各工位初始产品选择 |
| `ClearModelLibraryVector` | 383–394 | 清空模板库向量（注释称无人调用） |
| `UpdateDlgData` | 396–485 | 页码回退、刷新当前页 16 幅图与标签 |
| `UpdateStatusBar` | 487–493 | 状态栏 3 段：图标/信息1/信息2 |
| `LoadAllToolTrainImage` | 495–556 | 遍历所有工位所有产品，收集模板“信息”（不载图） |
| `LoadSearchToolTrainImageInfo` | 558–1024 | 单产品：判定走缓存还是磁盘，按 6 类模板起线程收集 (产品,位置,候补,模式,工具类型,工位) |
| `LoadSearchToolTrainImageInfoThread` | 1026–1080 | 线程：遍历某位置所有候补，缓存有工具或磁盘有 Model.bmp 则登记 |
| `LoadSearchToolTrainImage` | 1083–1387 | 按页码 4 线程×4 幅加载缩略图（缓存取图或磁盘读 Model.bmp） |
| `LoadSearchToolTrainImageThread` | 1389–1426 | 线程：处理 4 个格子取训练图 |
| `OnGuiDisplayDblClk` | 1429–1454 | 双击预览区→以只读预览模式打开 `CDlgSearch` |
| `OnGuiDisplayClk` | 1457–1506 | 单击缩略图→记录选中、状态栏完整描述、刷新右侧预览 |
| `OnBnClickedBtnPreviousPage` | 1508–1600 | 上一页（含耗时统计、Sleep 50） |
| `OnBnClickedBtnNextPage` | 1602–1691 | 下一页 |
| `GetSelectImageIndex` | 1693–1700 | 预览序号→模板库序号 |
| `GetSelectPreviewImageIndex` | 1702–1705 | 返回预览序号 |
| `GetSelectedImage` | 1707–1716 | 返回选中缩略图（按当前页偏移取 m_vcpImage） |
| `GetSelectedPlatformIndex` | 1718–1726 | 选中模板的工位 |
| `GetSelectedProduceIndex` | 1728–1736 | 选中模板的产品序号 |
| `GetSelectedSearchToolMode` | 1738–1746 | 选中模板的 SearchMode |
| `GetSelectedSearchToolPosIndex` | 1748–1756 | 选中模板的位置 |
| `GetSelectedSearchToolCandidatePosIndex` | 1758–1766 | 选中模板的候补号 |
| `GetSelectedSearchToolType` | 1768–1776 | 选中模板的工具类型 |
| `GetSelectedSearchTool` | 1778–2016 | **核心**：取选中模板的工具对象（缓存指针或磁盘新建）+ 自拷贝保护 + 工具类型启用校验 + 带出模板曝光参数 |
| `GetImageContent` | 2021–2292 | 生成模板描述文本（完整/简略，三语） |
| `GetSearchToolType` | 2294–2364 | 工具类型枚举→显示名 |
| （注释掉的旧版 `GetSearchToolType`） | 2365–2576 | 死代码：旧工具类型全集名称表 |
| `OnBnClickedOk` | 2578–2652 | 确认：未选中问“是否依然确定”；选中问“是否拷贝当前模板[...]” |
| `OnBnClickedCheckUpdateDlgData` | 2655–2693 | 任一通道/工位勾选变化：重算预览、刷新 |
| `UpdateToolPreviewInfo` | 2696–2873 | 右侧“模板信息预览”6 项文字+大图 |
| `UpdatePreviewImageIndex` | 2876–2962 | 按工位/产品/通道筛选出预览序号表，重算页数 |
| `GetImagePlatformIndex` | 2965–2973 | 库序号→工位 |
| `GetImageProduceIndex` | 2975–2983 | 库序号→产品 |
| `GetImageSearchToolMode` | 2985–2993 | 库序号→SearchMode |
| `GetImageSearchToolPosIndex` | 2995–3003 | 库序号→位置 |
| `GetImageSearchToolCandidatePosIndex` | 3005–3013 | 库序号→候补 |
| `GetImageSearchToolType` | 3015–3023 | 库序号→工具类型 |
| `UpdateComboLoadPlatform` | 3025–3101 | 按勾选的工位填“工位”下拉框 |
| `UpdateComboLoadProduct` | 3103–3212 | 填大/小产品下拉框并按“加载全部”显隐 |
| `OnSelchangeCmbLoadProductPlatform` | 3214–3229 | 切换下拉工位 |
| `OnSelchangeCmbLoadProductFaProduct` | 3231–3286 | 切换大产品→小产品归 0、重算刷新 |
| `OnSelchangeCmbLoadProductChProduct` | 3288–3332 | 切换小产品→重算刷新 |
| `OnBnClickedRadioLoadAllproduct` | 3334–3399 | 加载单个/全部产品单选 |
| `CheckSearchToolIsValid` | 3401–3422 | 工具类型在**当前工位**“平台选项-定位工具设置”中是否勾选 |

### DlgSysImgRoiImgPreProcess.h / .cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `class CDlgSysImgRoiImgPreProcess`（.h） | h:7–47 | 成员：m_bUseImgPreProcess、m_eMorphType、m_eMorphStructType、m_nCustomCoreWidth/Height、软键盘 |
| `IMPLEMENT_DYNAMIC` | 11 | 宏 |
| 构造函数 | 13–22 | 缺省 FALSE/0/0/1/1 |
| 析构函数 | 24–26 | 空 |
| `DoDataExchange` | 28–38 | 勾选、两个下拉索引、核宽高 |
| `BEGIN_MESSAGE_MAP` | 41–49 | 勾选、两下拉、核宽高的获焦/失焦 |
| `InitDlgItem` | 54–90 | 填处理方式 8 项、结构元素 7 项 |
| `OnInitDialog` | 92–105 | 填下拉后 SetCurSel 回显 |
| `OnBnClickedCheckEnableImgpreprocess` | 108–112 | 手动取反启用标志 |
| `OnCbnSelchangeCmbMorphtype` | 115–120 | 记录处理方式索引 |
| `OnCbnSelchangeCmbMorphstructtype` | 123–127 | 记录结构元素索引 |
| `OnEnSetfocusEditCoreWidth` | 130–151 | 软键盘输入核宽 |
| `OnEnKillfocusEditCoreWidth` | 154–163 | 核宽下限钳到 1 |
| `OnEnSetfocusEditCoreHeight` | 166–187 | 软键盘输入核高（错调宽的失焦函数） |
| `OnEnKillfocusEditCoreHeight` | 190–199 | 核高下限钳到 1 |

### DlgSysImgRoiTriggerSet.h / .cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `class CDlgSysImgRoiTriggerSet`（.h） | h:6–44 | 成员：m_nTriggerMode/Source/Activate（int）、m_nTriggerDelayTime（**double**） |
| `IMPLEMENT_DYNAMIC` | 11 | 宏 |
| 构造函数 | 13–21 | 缺省 模式0、源0、沿2、延时1 |
| 析构函数 | 23–25 | 空 |
| `DoDataExchange` | 27–34 | 三组单选 + 延时编辑框 |
| `BEGIN_MESSAGE_MAP` | 37–42 | 延时获焦、三个模式单选共用一个处理 |
| `OnInitDialog` | 48–58 | 仅硬触发(索引2)时启用源/沿/延时控件 |
| `PreTranslateMessage` | 61–68 | 吞掉 Alt+F4 / Esc / Enter |
| `OnEnSetfocusEditTriggerDelaytime` | 71–87 | 整数软键盘 |
| `UpdateDialogLanguage` | 90–93 | 语言包 |
| `OnBnClickedRadioHardtrigger` | 95–101 | 模式切换后刷新启用状态 |
| `InitControlStatus` | 103–119 | 启/禁源、沿、延时控件 |

### DlgSysImgRoiParam.h / .cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `class CDlgSysImgRoiParam`（.h） | h:19–198 | 成员见“工作原理/控件表” |
| `EnableSysKeyboard` / `SetSysInfoStringsRef` / `SetParentWnd`（.h 内联） | h:113–115 | 设置器 |
| `ReSetPrevCameraIndex`（.h 内联） | h:183 | m_nPrevCameraIndex = m_nCameraIndex |
| 构造函数 | 25–80 | 缺省值（触发 0/0/2/1，曝光/增益/Gamma 文本 "0.00"，WB 1.0） |
| `InitDlgItem` | 83–300 | 位置单选显隐/启用、目标对象分机时重命名位置、进页面若未采集则**自动开采**、Gamma 控件、共享显示禁镜像、权限 |
| `UpdateBtnDisplay` | 304–345 | 采集/停止按钮文字与白平衡按钮启用 |
| `UpdateFramerateShutterGainDisplay` | 347–536 | 曝光/增益滑条量程与位置；触发设置按钮启用 |
| `UpdateDlgData` | 538–926 | TRUE：界面→CameraParam/ImageRoi；FALSE：配置→界面，并下发相机状态 |
| `SetVisionASMRef` | 928–954 | 接管/归还各位置显示窗与主窗口消息 |
| `GetVisionASMRef` | 956–959 | 取引用 |
| `SetCameraDisplay` | 961–964 | 设显示控件 |
| `UpdateDialogLanguage` | 966–1026 | 语言包（下方大段为注释掉的旧实现） |
| `IsCameraGrabing` | 1028–1035 | 当前位置是否在采集 |
| `DoDataExchange` | 1037–1069 | DDX 映射 |
| `BEGIN_MESSAGE_MAP` | 1072–1118 | 消息映射 |
| `WindowProc` | 1123–1177 | 处理刷新显示/状态栏/相机拔插消息 |
| `OnInitDialog` | 1179–1191 | 语言→InitDlgItem→UpdateDlgData(FALSE) |
| `OnBtnLiveGrab` | 1193–1267 | 连续采集/停止采集切换 |
| `OnBtnSaveImage` | 1269–1288 | 当前显示图另存 BMP |
| `OnCameraChange` | 1290–1357 | 切换位置：停旧、存旧十字线、开新、刷新、FitImage |
| （注释掉的 `OnVideoModeChange`） | 1359–1390 | 死代码：视频模式切换 |
| `OnRotationChange` | 1392–1408 | 旋转 0/90/180/270 立即生效 |
| `OnMirrorChange` | 1410–1434 | 水平/垂直镜像立即生效 |
| `OnHScroll` | 1436–1573 | 曝光/增益/Gamma 滑条立即下发；帧率分支为空 |
| `DestroyWindow` | 1575–1590 | 冻结全部相机、归还显示窗 |
| （注释掉的 StartX/StartY/CustomW/H 获焦失焦、`OnBtnSetCustom`） | 1592–1768 | 死代码：Format7 自定义 ROI 及对齐规则 |
| `PreTranslateMessage` | 1770–1778 | 吞 Alt+F4/Esc/Enter |
| `OnSetfocusEditCrossX` | 1781–1803 | 软键盘输入十字线 X |
| `OnSetfocusEditCrossY` | 1805–1827 | 软键盘输入十字线 Y |
| `OnKillfocusEditCrossX` | 1829–1853 | 校验数字→1 位小数→更新十字线与 ImageRoi |
| `OnKillfocusEditCrossY` | 1855–1879 | 同上 Y |
| `OnBtnSetCorssImageCenter` | 1881–1915 | 十字线置图像中心 (W/2,H/2) |
| `OnCheckCrossVisible` | 1918–1950 | 十字线显隐 |
| `IsStringNumerical` | 1953–1975 | 数字串校验 |
| `OnBnClickedButtonManualMeasure` | 1977–1993 | 打开手动测量对话框 |
| `OnBnClickedButtonShutterDown` | 1996–2037 | 曝光 −0.01 ms |
| `OnBnClickedButtonShutterUp` | 2040–2081 | 曝光 +0.01 ms |
| `OnBnClickedButtonGainDown` | 2084–2126 | 增益 −0.01 dB |
| `OnBnClickedButtonGainUp` | 2129–2171 | 增益 +0.01 dB |
| `OnBnClickedCheckGamma` | 2174–2226 | Gamma 启用勾选 |
| `OnBnClickedBtnAutoBalance` | 2229–2301 | 自动白平衡（锁鼠标） |
| `OnBnClickedBtnSetWhiteBalanceRatioDefault` | 2304–2359 | 白平衡恢复默认 |
| `ClipMouseCursor` | 2362–2380 | 把鼠标锁在 1×1 像素 / 解锁 |
| `SetGroupBoxStatus` | 2382–2452 | 按组框矩形批量启用/显隐子控件 |
| `UpdateDlgByAuthorize` | 2454–2512 | 按权限树刷新 5 类控件 |
| `OnBnClickedButtonTriggerModeSet` | 2514–2548 | 打开触发设置对话框，确认后写 CameraParam |
| `EnableWindowCameraOffLine` | 2550–2559 | 全部子控件启/禁 |
| `OnNMCustomdrawSliderShutter` | 2562–2567 | 空处理 |
| `OnBnClickedBtnLightCtrlSet` | 2570–2595 | 光源控制器设置 |
| `OnSetfocusEditShutterVal` | 2598–2621 | 带小数点软键盘输入曝光 |
| `OnKillfocusEditShutterVal` | 2624–2684 | 曝光编辑框→量化→下发 |
| `OnSetfocusEditGainVal` | 2687–2710 | 软键盘输入增益 |
| `OnKillfocusEditGainVal` | 2713–2782 | 增益编辑框→量化钳位→下发 |
| `OnSetfocusEditGammaVal` | 2785–2808 | 软键盘输入 Gamma |
| `OnKillfocusEditGammaVal` | 2811–2877 | Gamma 编辑框→量化钳位→下发 |
| `OnBnClickedBtnImgpreprocess` | 2880–2910 | 打开预处理对话框，确认后写 ImageRoi.m_ImgPreProcessParam |

## 工作原理

### 1. 模板库（CDlgSearchToolModelLibrary）

#### 1.1 数据模型：两级序号
- **模板库序号**（连续 0..m_nImageNum-1）：初始化时把所有工位、所有产品、6 类模板中“存在的”模板都登记成平行数组：`m_vnProductIndex / m_vnPos / m_vnCandidatePos / m_vNSearchMode / m_vToolType / m_vnPlatformIndex`（DlgSearchToolModelLibrary.cpp:719-724 等）。`m_nImageNum = m_vnProductIndex.size()`（:548）。
- **预览序号**：`m_vnPreviewImageIndex[k]` = 经过筛选后的第 k 个模板的库序号（:2876-2962）。
- 每页 16 幅（4×4），`m_vcpImage` 只存**当前页**的图（:1086, :1373）。页数 `MaxPage = ⌈N/16⌉`（:403, :2957）。第 p 页第 i 格的预览序号 = (p−1)·16+i（:453）。

#### 1.2 模板存储目录（磁盘读取路径，复刻存储兼容时必须一致）
- 产品目录名 `NNN = %03d(productIndex+1)`（:671）。
- 对位模板：`<exe目录><m_strPlatformDetailSavePath>\Jobs\NNN\{TargetModels|ObjectModels|VirtualObjectModels|CalibTargetModels|InspectModels}\Pos{i}_M{j}`（:673, :682, :740, :795, :875, :927, :1034）。
- 标定模板：`...\JobCalibs\NNN\CalibModels\Pos{i}_M0`（:672, :978, 候补数固定 1：:981）。
- 存在性判定：目录下 `Model.bmp` 存在（`_access(...,0)==0`，DlgSearchToolModelLibrary.h:68-78）；工具类型来自目录内 XML：`CBaseSearchTool::GetSearchToolTypeFromFile(dir)`（:1053）。
- i 为位置（0 基），j 为候补（0=基准，1..4 候补）。

#### 1.3 每类模板的位置数 × 候补数
| 模式（SearchMode 值） | 位置数来源 | 候补数 | 需要条件 |
|---|---|---|---|
| 目标 eTargetSearch=1 | `m_pAlignerParam->GetTargetMarkPatternNum()`（:687） | TARGETCANDIDATENUM=5 | 无（平台类型判断已注释） |
| 对象 eObjectSearch=3 | `GetObjectMarkPatternNum()`（:745） | OBJECTCANDIDATENUM=5 | 无 |
| 虚拟 eVirtualSearch=4 | `m_vvpAlnVirtualObjectSearchToolRepo.size()`，按 `m_nPositionNum` 分批（:798-862） | VIRTUALOBJECTCANDIDATENUM=1 | 无 |
| 关联 eCalibTargetSearch=5 | `GetCalibTargetMarkPatternNum()`（:877） | ALNCALIBTARGETCANDIDATENUM=5 | `m_bTargetObjectCamSeparate==TRUE`（:872） |
| 检测 eInspectSearch=6 | `GetInspectMarkPatternNum()`（:929） | INSPECTCANDIDATENUM=5 | 无（m_bInspectEnable 判断已注释） |
| 标定 eCalibSearch=0 | `m_nPositionNum`（:980） | 1 | 无 |
（宏值见 CBBInclude/vsAlignToolDef.h:21-30；MAXPOSNUM=10。）

#### 1.4 “缓存 vs 磁盘”判定（:583-667 与 :1167-1253 两处同一逻辑）
令 cur = 平台当前产品序号，n = 待加载产品：
- 若 `m_bLoadSingleProductSearchToolEnable`（只缓存单个产品）：n==cur → 缓存，否则磁盘。
- 否则若大小产品(`m_bProductFaChd`)且 `m_bLoadSingleProductSearchToolEnableFaChd`（只缓存当前大产品）：n 属于当前大产品的子产品集合 → 缓存，否则磁盘。
- 否则若大小产品：n==cur → 缓存，否则磁盘（注释：“根据系统初始化时的加载逻辑，仅加载当前产品”）。
- 否则（非大小产品、缓存全部产品）：一律缓存。
设计目的（:578-580 注释）：当前产品若用户删了模板但未保存，模板库应反映内存而非磁盘。

#### 1.5 加载线程
- 信息阶段：每个位置一个线程（最多 MAXPOSNUM=10），线程内遍历候补（:1032-1077）；缓存模式只看 `repo[i][j]!=NULL`，磁盘模式需 XML 类型能建出工具且 Model.bmp 存在。主线程 `WaitForMultipleObjects(..., SAVESEARCHTOOLTHREAD_WAITINGTIME=300000ms)`（vsBaseVisionAlign.h:117），超时则整类结果丢弃（:706-709）。
- 缩略图阶段：固定 4 线程、每线程 4 格（:1125-1354）。缓存模式直接 `GetPatternImage`，磁盘模式新建工具 `LoadModelTrainPatternImage(dir, img)`（:1393-1423），载完删除临时工具（:1376-1383）。

#### 1.6 筛选规则（UpdatePreviewImageIndex :2886-2955）
模板入选当且仅当：
1. 所在工位已加载（`m_bIsLoadPlatformTool`）；
2. 工位勾选框 `IDC_CHECK_SHOW_PLATFORM1+工位` 勾上（最多 6 个工位）；
3. 该工位 `m_vbLoadAllProduct==true`，或模板产品 == 该工位下拉选中的产品（大小产品时 `GetProductIndex(fa,chd)`）；
4. 模式对应的通道勾选（标定/目标/对象/虚拟/关联/检测 6 个）为真。
初值：6 个通道都勾；但平台 `m_bTargetObjectCamSeparate==FALSE` 时“关联”通道置否（:344-347）；只勾当前工位（:357-358）；各工位下拉初值 = `GetCurDlgProductIndex(fa,chi)`（:366-371）；加载全部产品默认否。

#### 1.7 选中与拷贝（GetSelectedSearchTool :1778-2016）
1. 由预览序号取库序号，定位工位/产品/位置 i/候补 j。
2. **自拷贝保护**（:1817-1821）：若 (i,j,模式) == 调用方传入的 (m_nPosIndexFrom, m_nCandidatePosFrom, m_nSearchModeFrom)，且工位 == 当前工位、产品 == 当前工位当前产品 → 返回 NULL（静默，调用方直接 S_FALSE）。
3. 先查产品缓存 repo[i][j]：有则先过 `CheckSearchToolIsValid`（工具类型在**目标工位**“平台选项-定位工具设置”里是否勾选，`m_mapDlgSearchToolInfo[type].second.second`，:3401-3422），通过则同时取出源模板的“模板级相机参数” `m_cameraParamEnable = GetEnableXxxSearchShutter(i,j)`、`m_cameraParamSet = GetXxxSearchShutter(i,j)`，返回**缓存工具指针**（不复制）；不通过弹框“%s在工位%d平台选项-定位工具设置中没有勾选，不执行拷贝”。
4. 缓存没有 → 也取模板曝光参数 → 从磁盘：读类型→同样校验→`CreateSearchTool`+`LoadModelFromFile(dir)`，返回对话框自有的 `m_pBaseSearchTool`（析构时删除）。
5. 标定模式不带出曝光参数（:1955-1978）。
调用方（如 DlgSysKindAlignTarget.cpp:839-956）流程：设置 `m_vpVisionASM / m_nCurPlatformIndex / From 三元组` → DoModal==IDOK → `GetSelectedSearchTool()` → 内存占用告警检查 → 磁盘占用检查（目标空位时超阈值拒绝）→ `SetRepoAlnTargetSearchTool(curProd,i,j,tool)` → 若系统选项 `m_bEnableSearchShutter` 则把 `m_cameraParamEnable/Set` 写到目标位置 → `GetSelectedImage` 刷新缩略图 → 标记产品模板已改 → 日志“将%s复制到产品%d位置%d候选%d”。

#### 1.8 文本格式（GetImageContent :2021-2292，简体中文分支）
- 简略（标签）：`工位{p+1}产品{n+1}` 或大小产品 `工位{p+1}产品{fa+1}-{chd+1}`，后接 `{类型}Pos{i+1}基准`（j==0）或 `{类型}Pos{i+1}_M{j}`。
- 完整（状态栏/确认框）：`{工具名} 工位{p+1} 产品序号:{..} 产品名称:{名或 父-子} {类型}模板 Pos{i+1}基准|Pos{i+1}_M{j}`。
- 类型字：对象/目标/检测/虚拟/关联/标定。右侧预览产品序号 `%0.3d` 或 `%0.3d-%0.3d`（:2744, :2750），位置文字 `位置{i+1}基准` / `位置{i+1}候补{j}`（:2850, :2866）。
- 本版工具类型名表（:2297-2359）：快速、模式、二维码标定、BaseRough 系列（Search/Second/Line/Corner/Circle/Rect/GrayInspect/BlobInspect/Combine/CornerCircle/GrayRect/SpeciPick/DMCodeRead/QRCodeRead），其余“未知类型”。

#### 1.9 其他界面常量
选中色 RGB(82,128,201)、常态 RGB(128,255,128)（:44-45）；Gui 内工具名文字位于 (2,2)，颜色 RGB(17,232,44)（:297-304）。下拉项格式 `%0.3d|名称`，解析取 `|` 左侧 −1（:3040, :3075-3077, :3219-3221）。双击预览图打开 `CDlgSearch` 并 `SetIsPreviewTool(true)`（只读，:1435-1440）。

### 2. 相机图像参数页（CDlgSysImgRoiParam）

#### 2.1 控件 ↔ 配置字段 ↔ 单位/量化
| 控件 | 成员 | 配置字段 | 单位/范围/量化 | 生效时机 |
|---|---|---|---|---|
| IDC_RADIO_CAMERA0..9 | m_nCameraIndex | —（**位置**序号 0..9） | 只显示 < PosNum 的；仅“相机首位置”可点（`IsCameraFirstPosIndex`，:104-122） | 切换即停旧开新 |
| IDC_SLIDER_SHUTTER / EDIT / ±0.01 | m_sliderShutter | CameraParam.m_dShutter | ms；步长 0.01；量程 [⌈min/0.01⌉, ⌊max/0.01⌋]；pos=(int)((v+0.005)/0.01)（:389-390） | 立即 `SetPosCameraShutter`+`UpdatePosCameraShutter` |
| IDC_SLIDER_GAIN / EDIT / ±0.01 | m_sliderGain | m_dGain | dB；同上量化（:461-462） | 立即 |
| IDC_CHECK_GAMMA + IDC_SLIDER_GAMMA / EDIT | m_bGammaEnable | ImageRoi.m_bGammaCorrectionEnable / m_dGamma | 0.0–10.0，步长 0.1；pos=(int)((g+0.05)/0.1)（:767-777） | 滑条立即写 ImageRoi |
| 水平/垂直镜像 | m_bHorizontalMirror/Vertical | m_bMirrorHoriz/Vert | BOOL | 立即；`m_bPlatformShareShow` 时禁用（:285-295） |
| 旋转单选 0/90/180/270 | m_nRotationIndex | m_nRotation | 0..3 | 立即 |
| 十字线 启用/X/Y/图像中心 | m_bCrossVisible, m_strCrossX/Y | m_bCrossVisible, m_dCrossX/Y | 像素，1 位小数 `%.01f`；缺省 (100,100) | 失焦/点击立即 |
| 白平衡 R/G/B（只读） | m_dWhiteBalanceRatioR/G/B | m_dWhiteBalanceRatioR/G/B | `%.2f` | 自动白平衡/恢复默认后回读 |
| 触发模式设置按钮 | m_nTriggerMode/Source/Activate/DelayTime | m_PTTriggerMode/Source/Activation/m_ulTriggerDelay | 见 §3 | 对话框 OK 即写配置 |
| 帧率/视频模式/自定义 ROI | m_sliderFramerate, m_nVideoMode, StartX/Y/W/H | m_dFrameRate, m_nVideoMode, m_nCustem* | 控件在资源中隐藏禁用 | 仅 UpdateDlgData(TRUE) 写回 |

- 曝光/增益量程：相机在线且能读到时用相机返回 min/max，否则用配置 `m_dShutterRangeMin/Max`（缺省 0.01/50 ms）、`m_dGainRangeMin/Max`（缺省 0/100 dB）（:416-426, :488-491；缺省值 vsVisionAlignDef.h:734-738）。**滑条位置始终取配置值** `camParam.m_dShutter`，不是相机当前值（:385）。
- 共享相机从机（`GetCameraShareType==eShareTar`）：曝光/增益/触发按钮禁用（:373-380, :513），自动白平衡禁用（:309-312）。取参数时从机的曝光/增益/触发/白平衡来自主机（vsBaseVisionAlign.cpp:32174-32199），写曝光/增益写到主机配置（:32411-32418）。
- 白平衡组仅彩色格式（Bayer BG8/GB8/RG8/GR8、RGBPacked）显示（:835-868）。

#### 2.2 编辑框量化（与滑条不同！）
- 曝光：`pos=(int)(v·100)` **截断**，只钳上限（:2663-2668），无下限钳位。
- 增益：`pos=(int)(v·100)` 截断，钳上下限（:2757-2766）。
- Gamma：`pos=(int)(g·10)` 截断，钳上下限（:2854-2863），只调 `SetPosCameraGamma`（仅改 m_vImageTransfer 的 Gamma，**不写 ImageRoi.m_dGamma**，vsBaseVisionAlign.cpp:32486-32496），真正持久化靠父窗口保存时 `UpdateDlgData(TRUE)` 读滑条（:585）。
- `IsStringNumerical` 结果被忽略：真/假两分支代码相同（:2632-2682 等），非法文本 atof→0。

#### 2.3 UpdateDlgData 双向
- TRUE（:545-593，父窗口保存/切页时调用，DlgSysEnvironSetting.cpp:1276, :1715）：读 CameraParam，覆盖 videomode、（模式 5 时自定义 ROI）、`m_dFrameRate = 帧率滑条·0.01`、`m_dShutter = 滑条·0.01`、`m_dGain = 滑条·0.01`、触发四项（`m_PTTriggerMode = m_nTriggerMode−1`）、白平衡 → `SetPosCameraParam`；读 ImageRoi，覆盖镜像/旋转/`m_dGamma=滑条·0.1`/Gamma 启用/十字线 → `SetPosImageROIParam`（预处理参数原样保留）。
- FALSE（:594-921）：配置→控件；**副作用**：`m_bSetTriggerModeToGrab=FALSE` 后 `UpdatePosCameraStatus(pos)`，即把配置里的曝光、增益（间隔 Sleep 50 ms）、彩色相机白平衡**下发到相机**，触发模式不下发（vsBaseVisionAlign.cpp:32888-32920）；触发回显 `m_nTriggerMode = (int)m_PTTriggerMode + 1`（:872）；绑定显示 `SetPosDisplay`；相机离线则禁用全部子控件，仅保留位置单选（:894-917）。

#### 2.4 采集与显示接管
- `SetVisionASMRef`（:928-954）：保存各位置原显示窗、置 NULL，并把本对话框设为 VisionASM 主窗口（相机消息路由到本页 WindowProc）；换引用或 `DestroyWindow`（:1575-1590，还会 `FreezeAllCameras`）时归还。
- 进入页面若当前位置未采集，`InitDlgItem` **自动 GrabPosCamera**（:236-256）。
- 切换位置（:1290-1357）：冻结旧位置相机、解绑显示、隐藏十字线；新位置若初始化成功且未采集则绑定显示并开采；切换前把旧位置十字线写回 ImageRoi（Pos 接口）；最后 `FitImage`。
- WindowProc（:1123-1177）：`WM_UPDATE_DISPLAY_IMAGE`→`UpdateDisplayImage(wParam)`；`WM_UPDATE_STATUSBAR_INFO`→父状态栏；`WM_CAMERA_REMOVAL`→清屏+刷新按钮；`WM_CAMERA_ARRIVAL`→刷新按钮。
- 存图：当前显示图 `SaveImage` 为 BMP（:1278-1284）。手动测量：`CDlgManualMeasure`（:1980-1990）。

#### 2.5 十字线
- 显示件是父窗口 `m_vpGuiCross[0]`，`SetCenterXYWidthHeight(x, y, 10000, 10000)`（:808, :1846）。
- 图像中心：`x = GetImageWidth()/2, y = GetImageHeight()/2`（:1891-1892）。
- 父窗口另可直接点图设置十字线（DlgSysEnvironSetting.cpp:951-961）。

#### 2.6 白平衡
- 自动白平衡（:2229-2301）：仅采集中可用；先 `ClipCursor` 把鼠标锁在当前点 1×1 像素（防误操作），调 `SetPosAutoBalance(pos)`，成功/失败都弹框并解锁；成功回读 CameraParam 的 R/G/B 显示并记日志“[R,G,B]由…到…”。
- 恢复默认：`SetPosCameraWhiteBalanceRatioDefault(pos)`（:2315）。

#### 2.7 光源（:2570-2595）
`CDlgLightCtrlSetting` 以 `m_pSystempOptionConfig->m_sysOptLightConfig` 初始化；OK → 写回 VisionASM 配置与父窗口 `m_SysOptionConfig.m_sysOptLightConfig`（**不立即存盘**，退出系统设置时决定）；Cancel → `CLightController::GetInstance().OpenConnect(原配置)` 恢复连接。

#### 2.8 权限（UpdateDlgByAuthorize :2454-2512）
`vsConfig->GetCheckedByItem(项, 权限树, ..., show, enable)`：`eCamremaAuthorize_ParamSet`→组框 IDC_STATIC_GRP_CAM_PARAM；`ShowSet`→显示设置组；`ColorSet`→白平衡组（且需彩色）；`OtherItem`→采集/存图/手动测量按钮（采集中存图/测量禁用）；`eOptionAuthorize_LightControl`→光源按钮。`SetGroupBoxStatus`（:2382-2452）对矩形完全落在组框内的子控件统一 Show/Enable，R/G/B 编辑框永不启用；触发按钮另需 `m_bEnableCameraTriggerModeSet`。

#### 2.9 位置按钮改名（目标/对象相机分离时）
`m_bTargetObjectCamSeparate && m_nPositionNum∈{2,4,6,8,10}`：若 `m_bTargetInDifferentComputer`（目标在另一台控制器）则按钮 k 显示“位置 ((k+N/2) mod N)+1”，即前半显示后半编号；否则按顺序（:127-219）。`UpdateDlgData(FALSE)` 的同一逻辑缺 N=10 分支（:625-690）。

#### 2.10 持久化 XML 键（写在 vsBaseVisionAlign.cpp，供兼容参考）
- 相机：`FrameRate, WhiteBalanceRatioR/G/B, Shutter, CalibTargetShutter, Gain, ShutterMax, ShutterMin, GainMax, GainMin, PTTriggerMode, PTTriggerActivation, PTTriggerSource, ulTriggerDelay`（:5405-5457）。
- 显示（每位置 `CamDisp/CamDisp{i}`）：`MH, MV, R, GammaCorrectionEnable, Gamma, CrossVisible, CrossX, CrossY, UsePreProcessParam, MorphType, MorphStructType, CustomCoreWidth, CustomCoreHeight`（:5531-5618）。

### 3. 触发设置（CDlgSysImgRoiTriggerSet）
- 采集模式单选（资源顺序）：0 非触发 / 1 软触发 / 2 硬触发。写入 `PTTriggerMode = 索引 − 1` ⇒ −1 ePTNotTrigger / 0 ePTSoftwareTrigger / 1 ePTHardwareTrigger（DlgSysImgRoiParam.cpp:2541；枚举 CBBInclude/vsGrabDef.h:179-184）。
- 触发源 Line0..Line4 → 0..4；触发信号：0 低电平 / 1 高电平 / 2 上升沿 / 3 下降沿 / 4 双沿（vsGrabDef.h:186-202）。
- 触发延时：单位**微秒**（vsVisionAlignDef.h:717），存 `unsigned long`；对话框里是 double、外层是 int（截断）。
- 缺省：非触发、Line0、上升沿、延时 1 µs（DlgSysImgRoiTriggerSet.cpp:15-18；vsVisionAlignDef.h:748-751）。
- 只有“硬触发”启用源/沿/延时控件（:53-54, :99-100）；软触发不需源与沿。
- 确认后只写配置 `SetPosCameraParam`（vsBaseVisionAlign.cpp:32224-32230→32142-32157，纯内存赋值），真正下发到相机在 `m_bSetTriggerModeToGrab` 为真的 `UpdateCameraTriggerMode` 路径（vsBaseVisionAlign.cpp:32894-32897, 34234）。

### 4. 图像预处理（CDlgSysImgRoiImgPreProcess）与运行管线
- 处理方式下拉（:58-86）：0 腐蚀 / 1 膨胀 / 2 开运算 / 3 闭运算 / 4 白帽 / 5 黑帽 / 6 梯度 / 7 中值滤波。运行时 0→`sfGrayErode`、1→`sfGrayDilate`…7→`sfMedian`（vsDisplayModule.cpp:236-262），与 SDK `MorphType{eMorphErode=0, eMorphDilate,...}`（Include/svGrayMorph.h:36-45）一致；**vsVisionAlignDef.h:631 注释写反（0-膨胀）**。
- 结构元素下拉：0 “1x3竖线” / 1 “3x1横线” / 2 45° / 3 135° / 4 3×3 菱形 / 5 3×3 正方形 / 6 自定义核。SDK 枚举 0=eHorizontalLine（“1X3横线”）、1=eVerticalLine（Include/svDef.h:242-250）——**界面 0/1 的文字与 SDK 注释相反**，存储值以 SDK 为准。
- 自定义核仅对腐蚀/膨胀有效：`struct==6 && type<2` 时构造 W×H 全 255 掩模图调 `sfFilterMorph`（vsDisplayModule.cpp:217-224）；否则 struct≥6 退回横线（:231-234）。中值滤波忽略结构元素。
- 核宽高下限 1（:160, :196），无上限。
- **管线顺序**（vcDisplayModule::GetDisplayImage，vsDisplayModule.cpp:162-266）：Gamma（就地改源图）→ Bayer 转 RGB24（若启用）→ 旋转+镜像 `sfRotateMirror2` → 预处理（仅 PixelSize==1 的灰度图，彩色直接跳过）。该函数在采集回调里生成每个位置的变换图 `m_vImageTemp2`（vsBaseVisionAlign.cpp:35051, 35059），共享相机从机直接取主机变换后的图（:35045），即预处理影响的是后续搜索/显示用图。
- 确认后写 `ImageRoi.m_ImgPreProcessParam` 并 `SetPosImageROIParam`（DlgSysImgRoiParam.cpp:2900-2909）；后者把整个 ImageRoi 复制给**同一相机的所有后续位置**，并更新旋转/镜像/Gamma/预处理到 m_vImageTransfer（vsBaseVisionAlign.cpp:32770-32844）。

## 接口与调用关系

本范围调用：
- `vcBaseVisionAlign`（vsBaseVisionAlign.cpp）：`GetTotalProuductData/GetTotalCalibData/GetSysPlatformInfo/GetPlatformOptionInfo/CreateSearchTool/GetDlgSearchToolData`；相机：`GetPosNum/IsCameraFirstPosIndex/GetPosCameraIndex/GetCameraShareType/IsPosCameraInitSuccess/IsPosCameraGrabbing/IsPosCameraOnlineStatus/IsCameraOnlineStatus/GrabPosCamera/FreezePosCamera/FreezeAllCameras/SetPosDisplay/GetPosDisplay/SetMainWnd/GetPosCameraParam/SetPosCameraParam/GetPosCameraShutter/GetPosCameraGain/SetPosCameraShutter/SetCameraShutter/UpdatePosCameraShutter/SetPosCameraGain/SetCameraGain/UpdatePosCameraGain/SetPosCameraGamma/GetPosImageROIParam/SetPosImageROIParam/GetImageROIParam/SetImageROIParam/GetPosCameraPixelFormat/UpdatePosCameraStatus/SetPosAutoBalance/SetPosCameraWhiteBalanceRatioDefault/UpdateDisplayImage/GetStatusBarInfo/GetCameraDisplay/GetVSconfig`。
- `CTotalProductData`：`GetCount/GetProductCountFa/GetProductCountChd/GetProductIndex/GetCurProductIndex/GetCurDlgProductIndex/GetDlgProductIndex/GetItem/GetItemPtr/GetProductNameFa/GetProductNameCh`；`CProductData::m_pAlignerParam->Get*MarkPatternNum / GetEnable*SearchShutter / Get*SearchShutter`。
- `CBaseSearchTool`：`GetSearchToolTypeFromFile/LoadModelFromFile/LoadModelTrainPatternImage/GetPatternImage/GetSearchToolType`。
- 子对话框：`CDlgSearch`（预览）、`CDlgManualMeasure`、`CDlgLightCtrlSetting`、`CLightController::OpenConnect`、`CDlgSysImgRoiTriggerSet`、`CDlgSysImgRoiImgPreProcess`、`CKeyBoard::ShowNumeralKeyBoard/ShowNumeralDotKeyBoard`、`g_opLogFile.SaveLogText(…,3)`。

谁调用本范围：
- `CDlgSearchToolModelLibrary`：DlgSysKindAlignTarget.cpp:839、DlgSysKindAlignObject.cpp、DlgSysKindAlignVirtualObject.cpp、DlgSysKindAlignCalibTarget.cpp、DlgSysKindAlignInspect.cpp、DlgSysKindCalibSetting.cpp（各模板格右键“从模板库获取定位工具”）。
- `CDlgSysImgRoiParam`：DlgSysEnvironSetting.h:102 成员，DlgSysEnvironSetting.cpp:326-331 创建，:1276/:1715 `UpdateDlgData(TRUE)` 保存，:1288-1292 换平台，:951-961 点图设十字线。
- 触发/预处理对话框仅由 `CDlgSysImgRoiParam` 打开（:2517, :2883）。

## 复刻要点

1. **触发模式编码**：界面索引 0/1/2 ↔ 存储值 −1/0/1；源 0..4 = Line0..Line4；沿 0..4 = 低/高/升/降/双；延时 µs，缺省 1；缺省沿=上升沿。XML 键 `PTTriggerMode/PTTriggerActivation/PTTriggerSource/ulTriggerDelay` 存整数。
2. **曝光 ms / 增益 dB / Gamma 无量纲**：曝光、增益分辨率 0.01，Gamma 0.1、范围 0–10、缺省 1.0；滑条四舍五入、编辑框截断——若要“数值一致”需原样复刻两种量化。
3. **旋转码** 0/1/2/3=0°/90°/180°/270°；镜像 H+V 同时 = eHorVerMirror。
4. **图像变换顺序**：Gamma → Bayer → 旋转镜像 → 灰度形态学预处理；预处理只对 8 位灰度；自定义核仅腐蚀/膨胀。存储值以 SDK 枚举为准（MorphType 0=腐蚀；结构元素 0=横线）。
5. **ImageRoi 按相机传播**：改某位置的显示参数会复制给同一相机的所有后续位置；从机相机的曝光/增益/触发/白平衡跟随主机。
6. **模板库目录与命名**：`Jobs\NNN\<类>Models\Pos{i}_M{j}\Model.bmp + XML`，`JobCalibs\NNN\CalibModels\Pos{i}_M0`；NNN=%03d(产品序号+1)；候补 0 叫“基准”。
7. **拷贝规则**：自拷贝保护；目标工位未启用的工具类型拒绝拷贝；可选带出模板级曝光参数（系统选项 `m_bEnableSearchShutter`）；磁盘/内存阈值告警时拒绝（调用方）。
8. 进入相机页即自动开始连续采集、离开冻结全部相机；页面刷新会把曝光/增益/白平衡重新下发相机。
9. 白平衡 R/G/B 不可手输，只能自动/恢复默认。

## 疑点与缺陷

1. **预处理文字与枚举不一致**：结构元素界面 0“1x3竖线”/1“3x1横线”，SDK 0=横线/1=竖线（DlgSysImgRoiImgPreProcess.cpp:59,63 vs Include/svDef.h:244-245）；vsVisionAlignDef.h:631 处理方式注释 0-膨胀 与运行（0=腐蚀）相反。
2. `OnEnSetfocusEditCoreHeight` 末尾调用的是 `OnEnKillfocusEditCoreWidth`（DlgSysImgRoiImgPreProcess.cpp:185），软键盘输入核高时不钳下限。
3. 曝光/增益 ±0.01 按钮用的是**相机索引**接口 `SetCameraShutter/SetCameraGain(m_nCameraIndex)`，而 m_nCameraIndex 是**位置**序号（DlgSysImgRoiParam.cpp:2017, :2061, :2106, :2151）；多位置共用相机时写错相机或越界失败。十字线失焦/图像中心同样用了相机索引版 `Get/SetImageROIParam`（:1848-1850, :1874-1876, :1897-1900）。
4. 编辑框 `IsStringNumerical` 真假分支相同（:2632/2657 等），非法输入→0；曝光编辑框无下限钳位，可下发 0 ms。增益/Gamma 失焦时静态标签单位误写“ms”（:2739, :2772, :2840, :2869）。
5. `UpdateDlgData(TRUE)` 把帧率写成 `帧率滑条·0.01`，而帧率滑条从未设置量程/位置（初始化代码已注释）→ 保存时 `m_dFrameRate` 被覆盖为 0（:563）。
6. 编辑框改 Gamma 只调 `SetPosCameraGamma`，不写 ImageRoi.m_dGamma（:2844, :2872）；靠后续 UpdateDlgData(TRUE) 读滑条才持久化。
7. `UpdateDlgData(FALSE)` 的位置改名缺 10 位置分支（:625-690），与 InitDlgItem 不一致。
8. 触发延时：对话框 double、外层 int、配置 unsigned long，负值会回绕成大数，无校验；软键盘为整数键盘。
9. 模板库 `m_vcpImage` 只 push 成功加载的图，某格加载失败后后续缩略图整体前移，与标签错位（DlgSearchToolModelLibrary.cpp:1371-1374, :459）。
10. `GetSelectedImage` 用 `m_nCurSelectImageIndex-(page-1)*16` 取当前页图（:1714），用户在第 1 页选中后翻页再点确定，取到的是错误图或越界；调用方确实在 DoModal 后调用它。
11. 边界检查普遍 off-by-one（`> size()` 应为 `>=`，如 :1695, :1709, :1780, :2023 `nImageIndex > m_nImageNum`、:1553）；-1 之所以没出事是因为 int 与 size_t 比较被提升为大无符号数。
12. `GetSelectedSearchTool` 标定分支用 `m_vnProductIndex[m_nCurSelectImageIndex]`（预览序号当库序号，:1975），应为 nImageIndex。
13. 虚拟模板分批加载时登记的位置是批内 i 而非 `i+nPatternNum*(批-1)`（:854），第二批起位置号错；且批数基于缓存 repo 尺寸，repo 为空时磁盘上的虚拟模板一个也不登记（:804-819）；`Modeli` 计算后未用（:822）。
14. 线程等待超时 5 分钟后直接返回，栈上线程参数随即析构，若线程仍在跑则悬空（:701-709 等）；`Modeli==0` 时 `WaitForMultipleObjects(0,…)` 返回 WAIT_FAILED（无害）。
15. 自拷贝命中时 `GetSelectedSearchTool` 静默返回 NULL，调用方无提示（:1817-1821 + DlgSysKindAlignTarget.cpp:854-857）。
16. 下拉框资源带 `CBS_SORT`，模板库用 `AddString` 依赖 `%03d|` 前缀排序与序号一致（>999 产品会乱序）；预处理下拉用 `InsertString` 不受排序影响。
17. 自动白平衡期间 `ClipCursor` 锁鼠标，若 `SetPosAutoBalance` 卡死则鼠标一直被锁（:2235-2265）。
18. `UpdateBtnDisplay` 用 `m_bEnableOtherSet` 控制白平衡按钮，而其他处用 `m_bEnableColorSet`（:326-327 vs :335-336），权限语义不一致。
