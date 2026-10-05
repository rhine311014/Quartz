# process-vsBaseVisionAlign-04 视觉对位基类：曝光/触发/采图握手、关联标定执行、对位库薄封装、产品切换与模板仓库（第 4/6 段，L33710–44804）

> 源文件 `VisionASM10/vsBaseVisionAlign.cpp`（UTF-8 BOM）。本笔记中未注明文件名的 `L行号` 都指这个文件。
> 分片起点 33710 落在 `SetCameraShutterByProduct` 函数末尾，所以从它的开头 33702 读起；终点 44804 落在 `ExecuteAlnObjectSearch` 中间，读到它结束的 44843 为止。
> **本段没有任何 PLC 报文解析或回写代码。** 它是 `vsXYDVisionAlign*.cpp` 里各条指令处理函数调用的底层动作库，负责曝光切换、触发、采图握手、搜索握手、标定执行、对位库封装、产品切换和模板仓库。每个动作被哪条指令用到，见“接口与调用关系”一节。

## 覆盖清单

下表中所有函数都属于类 `vcBaseVisionAlign`。同名的重载函数合成一行，起止行用分号分开。

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| vcBaseVisionAlign::SetCameraShutterByProduct | 33702–33711 | 把产品参数里五类搜索的曝光、增益、Gamma 表快照到成员 m_vvd*SearchShutter |
| vcBaseVisionAlign::SwitchToSearchShutter | 33713–33752 | 先冻结采集，Sleep 10ms，设曝光，再恢复采集（标定、二维码用） |
| vcBaseVisionAlign::SwitchToTargetSearchShutter | 33754–33838 | 目标搜索：按 (位置, 候选) 切换曝光、增益、Gamma |
| vcBaseVisionAlign::SwitchToObjectSearchShutter | 33840–33922 | 同上，对象搜索 |
| vcBaseVisionAlign::SwitchToCalibTargetSearchShutter | 33924–34008 | 同上，关联（标定目标）搜索 |
| vcBaseVisionAlign::SwitchToVirtualObjectSearchShutter | 34010–34093 | 同上，虚拟对象搜索 |
| vcBaseVisionAlign::SwitchToDmCodeSearchShutter | 34095–34112 | 先延时 DelayTime2，再用二维码标定参数里的曝光 |
| vcBaseVisionAlign::SwitchToInspectSearchShutter | 34114–34198 | 同上，检测搜索 |
| vcBaseVisionAlign::SetCameraTriggerMode（全部相机 / 单相机+bGrab） | 34200–34259；34261–34330 | 切换采集模式（连续 / 软触发 / 硬触发），之后重设曝光和增益 |
| vcBaseVisionAlign::UpdateCameraTriggerMode | 34332–34398 | 按配置里的 m_PTTriggerMode 重新下发触发模式 |
| vcBaseVisionAlign::SetCameraTriggerParam | 34401–34430 | 只写配置（模式、沿、源、延时）；共享目标相机写到源平台 |
| vcBaseVisionAlign::SendSoftTrigger | 34432–34457 | 仅当相机当前处于软触发模式时发一次软触发 |
| vcBaseVisionAlign::GrabAllCameras | 34460–34487 | 所有未在采集的相机开始连续采集 |
| vcBaseVisionAlign::FreezeAllCameras | 34490–34523 | 冻结所有非共享目标相机 |
| vcBaseVisionAlign::GrabCamera | 34526–34550 | 单相机开始采集 |
| vcBaseVisionAlign::SetShareCameraOnLine | 34556–34585 | 共享源相机的在线状态同步到各目标平台 |
| vcBaseVisionAlign::FreezeCamera | 34588–34610 | 单相机冻结 |
| vcBaseVisionAlign::SnapCamera | 34613–34637 | 正在采集时先冻结并 Sleep 10ms，再单帧 Snap(TRUE) |
| vcBaseVisionAlign::AutoBalance | 34639–34670 | 自动白平衡，并把比例写回配置 |
| vcBaseVisionAlign::SetCameraWhiteBalanceRatioDefault | 34673–34704 | 恢复默认白平衡比例 |
| vcBaseVisionAlign::IsCameraInitSuccess | 34706–34714 | 相机是否在线 |
| vcBaseVisionAlign::IsCameraGrabbing | 34717–34725 | 相机是否在采集 |
| vcBaseVisionAlign::GrabPosCamera / vcBaseVisionAlign::FreezePosCamera / vcBaseVisionAlign::SnapPosCamera | 34730–34734；34737–34741；34744–34748 | 位置序号先换算成相机序号，再调对应的相机函数 |
| vcBaseVisionAlign::SetPosAutoBalance / vcBaseVisionAlign::SetPosCameraWhiteBalanceRatioDefault | 34751–34755；34758–34762 | 同上，白平衡 |
| vcBaseVisionAlign::IsPosCameraInitSuccess / vcBaseVisionAlign::IsPosCameraGrabbing | 34766–34770；34773–34777 | 同上，状态查询 |
| vcBaseVisionAlign::GrabImageFinishedCallback | 34785–34924 | 相机 SDK 的取图回调：维护在线状态，按像素格式构图，调 ImageProcess，再分发给共享目标平台 |
| vcBaseVisionAlign::ImageProcess | 34926–35525 | 每帧的状态机：定位取帧或抽帧显示，按位置做图像变换并复用 |
| vcBaseVisionAlign::GetTransferredImage | 35526–35529 | 返回某位置变换后的图 m_vImageTemp2 |
| vcBaseVisionAlign::IsShareCamTransferSame | 35530–35586 | 判断共享目标相机与源相机的旋转、镜像、Gamma、预处理是否一致 |
| vcBaseVisionAlign::UpdateShareCamTransferSame（全部 / 单个） | 35587–35594；35595–35599 | 刷新 m_vbShareCamTransferSame |
| vcBaseVisionAlign::IsCamTransferSame | 35600–35640 | 同一相机下两个位置的变换是否一致 |
| vcBaseVisionAlign::GetSameTransferPosIndex | 35642–35661 | 在本帧已变换过的位置里找一个变换相同的，用来复用 |
| vcBaseVisionAlign::SetCameraCallback / vcBaseVisionAlign::GetCameraCallback | 35663–35681；35684–35703 | 登记或取回回调所有者对象 |
| vcBaseVisionAlign::SetCameraDisplay / vcBaseVisionAlign::GetCameraDisplay | 35706–35721；35724–35733 | 设置或获取位置的显示控件 |
| vcBaseVisionAlign::SetPosDisplay / vcBaseVisionAlign::GetPosDisplay | 35737–35750；35753–35762 | 同上；GetPosDisplay 越界时置 eCmdParamIsError |
| vcBaseVisionAlign::SetPosSearchToolDisplay | 35765–35833 | 给六类模板仓库中该位置的全部工具设置显示控件 |
| vcBaseVisionAlign::PostMessageUpdateDisplayImage | 35841–35855 | 发 WM_UPDATE_DISPLAY_IMAGE 消息 |
| vcBaseVisionAlign::UpdateDisplayImage | 35860–35916 | 主线程把 m_vImageInput 送进显示控件；第一次显示时做适应窗口 |
| vcBaseVisionAlign::SnapSearchImage | 35918–36130 | **定位取图握手**：置开始标志，等事件，处理超时和掉线 |
| vcBaseVisionAlign::IsSysMemoryUsedRateWarning / vcBaseVisionAlign::IsDiskUsedRateWarning | 36134–36141；36143–36150 | 转调系统状态对象 |
| vcBaseVisionAlign::ExecuteAlnCalibTargetAutoSearch | 36152–36632 | FCBP 关联自动搜索，按四种模板模式写入标定 Mark 槽 |
| vcBaseVisionAlign::SetCalibrateTargetMarkGuiPos | 36634–36712 | 在界面上画关联结果十字 |
| vcBaseVisionAlign::ExecuteAlnCalibTargetDmCodeSearch | 36713–36756 | 二维码靶标解码 |
| vcBaseVisionAlign::UnInitAlignTool（无参 / 带参） | 36758–36765；36772–36779 | 删除对位工具 m_pAlignerTool |
| vcBaseVisionAlign::InitAlignTool | 36767–36770 | 基类空实现，返回 FALSE |
| vcBaseVisionAlign::SetCalibPlatformPos | 36782–36790 | 转调 AlignTool，设置标定基准轴位 |
| vcBaseVisionAlign::GetCalibPlatformAxisMovePos（nMarkType / vcBaseVisionAlign::nPos+nMarkType） | 36793–36802；36805–36882 | 取标定时平台要走的各个轴位（区分拾取平台类型） |
| vcBaseVisionAlign::GetCalibCenterPlatformAxisMovePos | 36885–36902 | 取旋转中心标定的移动轴位 |
| vcBaseVisionAlign::ExecuteCalibrateTarget | 36906–37168 | **FCBP P1=2 关联计算** |
| vcBaseVisionAlign::ExecuteCalibrateDmCodeBoard | 37170–37183 | 转调 AlignTool 的二维码板标定 |
| vcBaseVisionAlign::ExecuteCalibrateDmCode（求交集 / 外给角点） | 37186–37315；37316–37374 | 求两个位置二维码角点的交集，再做关联映射 |
| vcBaseVisionAlign::ExecuteCalibrate（2 参 / 3 参 nMarkType） | 37376–37391；37490–37509 | 登记移动位搜索结果，再执行标定 |
| vcBaseVisionAlign::ExecuteCalibrateWholeDmcodeBoardBoardToPlatFCBS | 37394–37447 | XYPD 平台：全局二维码靶标的靶标坐标到平台坐标 |
| vcBaseVisionAlign::ExecuteCalibrateWholeDmcodeBoardBoardToPlat | 37450–37488 | 同上，非 XYPD 版 |
| vcBaseVisionAlign::ExecuteCopyCalibrateData | 37512–37564 | 把标定结果从源位置拷到同组其他位置，并存盘 |
| vcBaseVisionAlign::ExecuteCalibrateFCBS | 37566–37633 | FCBS/FCLB 标定：mark 0/1 只登记，其他值执行计算 |
| vcBaseVisionAlign::ExecuteCalibrateBoard | 37673–37729 | 普通靶标的关联映射标定 |
| vcBaseVisionAlign::SetCalibCamPlatformPos | 37733–37744 | 设置各相机平台的标定基准 |
| vcBaseVisionAlign::GetAllCalibratedInfo | 37806–37818 | 从 AlignTool 取出全部标定结果 |
| vcBaseVisionAlign::SetSameCalibrateInfo | 37820–37829 | 转调 AlignTool，把源位置的标定复制到 vnPos |
| vcBaseVisionAlign::SetCurCalibratedInfo | 37837–37864 | 把标定结果设入 AlignTool，并调 SaveCalibMoveImagePosInfo |
| vcBaseVisionAlign::SetTargetPlatformPos（单个 / 向量） | 37867–37875；37877–37885 | 设置目标拍照时的平台轴位 |
| vcBaseVisionAlign::SetTempMutiTargetPlatformPos | 37888–37910 | 多目标模式下缓存轴位到 [m_nMutiTargetCurIndex][pos] |
| vcBaseVisionAlign::SetTargetCamPlatformPos（向量 / 向量+nCamPos / 单个） | 37913–37929；37931–37951；38110–38121 | 设置目标相机轴位 |
| vcBaseVisionAlign::SetTargetMarkSearchResults | 37953–37961 | 目标 Mark 图像结果送入 AlignTool |
| vcBaseVisionAlign::SetObjectPlatformPos（向量 / 单个） | 37964–37972；37973–37981 | 设置对象拍照时的平台轴位 |
| vcBaseVisionAlign::SetObjectCamPlatformPos（向量 / 单个） | 37983–37999；38000–38012 | 设置对象相机轴位 |
| vcBaseVisionAlign::SetObjectCamAxisPlatformAxisPos | 38013–38025 | 设置对象相机轴的平台轴位 |
| vcBaseVisionAlign::SetObjectCamPlatformPos_MultiEx | 38026–38062 | 扩展缓存 [ex][pos]，开启扩展时同时设入 AlignTool |
| vcBaseVisionAlign::SetObjectCamAxisPlatformAxisPos_MultiEx | 38063–38099 | 同上 |
| vcBaseVisionAlign::SetObjectInfoToAlignTool_MultiEx | 38101–38108 | 把扩展槽 ex 的对象轴位和 Mark 送入 AlignTool |
| vcBaseVisionAlign::SetTargetCamAxisPlatformAxisPos | 38122–38133 | 设置目标相机轴的平台轴位 |
| vcBaseVisionAlign::SetTargetCamPlatformPos_MultiEx / vcBaseVisionAlign::SetTargetCamAxisPlatformAxisPos_MultiEx | 38134–38170；38171–38207 | 目标侧扩展缓存 |
| vcBaseVisionAlign::SetTargetInfoToAlignTool_MultiEx | 38209–38217 | 把扩展槽 ex 的目标轴位和 Mark 送入 AlignTool |
| vcBaseVisionAlign::SetObjectMarkSearchResults | 38220–38228 | 对象 Mark 结果送入 AlignTool |
| vcBaseVisionAlign::SetTempTargetPlatformAxisPos_MultiEx / vcBaseVisionAlign::SetTempObjectPlatformAxisPos_MultiEx | 38232–38337；38340–38447 | 拍照轴位缓存到 m_vvp*PlatformAxisPos_MultiEx[ex][pos] |
| vcBaseVisionAlign::SetVirtualPlatformPos（单 / 带序号） | 38451–38459；38462–38470 | 设置虚拟对象轴位 |
| vcBaseVisionAlign::SetVirtualCamPlatformPos / vcBaseVisionAlign::SetVirtualMarkSearchResults | 38473–38488；38491–38499 | 设置虚拟对象相机轴位、虚拟 Mark 结果 |
| vcBaseVisionAlign::CalculateObjectToVirtualMarkOffset / vcBaseVisionAlign::CalculateObjectToVirtualMarkOffset_NoVitualSearch | 38502–38512；38514–38524 | 先设 ex 序号，再算对象到虚拟 Mark 的偏移 |
| vcBaseVisionAlign::SetObjectMarkToVirtualMarkOffset | 38527–38535 | 设置对象到虚拟 Mark 的偏移 |
| vcBaseVisionAlign::SetAlignExProductIndex / vcBaseVisionAlign::GetAlignExProductIndex | 38559–38567；38569–38577 | 设置或读取扩展产品序号（AlignTool 为空时读返回 0） |
| vcBaseVisionAlign::ExecuteAlign | 38580–38588 | 转调 AlignTool->ExecuteAlign(nAlnIndex, bInspect) |
| vcBaseVisionAlign::IsWeightAlign / vcBaseVisionAlign::GetProductBaseAndWeightPosInfo | 38590–38598；38600–38610 | 加权对位查询 |
| vcBaseVisionAlign::CaculateTargetFixOffset | 38612–38621 | 目标固定补偿；AlignTool 为空时置 eAlignToolIsNull |
| vcBaseVisionAlign::PostMessageUpdateAlignerProcessInfo / vcBaseVisionAlign::PostMessageUpdateAlignerProcessInfodResult | 38636–38648；38650–38664 | 更新对位过程信息；Result 版的 lParam = MAKELONG(ex, bPick) |
| vcBaseVisionAlign::ShowPlatformMovmentInGUi | 38667–38716 | 在位置 1 的画面上显示 X/Y/D 运动量 |
| vcBaseVisionAlign::GetAlignerProcessInfo | 38718–38727 | 拾取平台且 ex 有效时取 m_vAlignerProcessInfo[ex] |
| vcBaseVisionAlign::PostMessageUpdateAlignerTargetSizeInfo / vcBaseVisionAlign::GetAlignerTargetSizeInfo | 38730–38738；38741–38744 | 目标距离信息 |
| vcBaseVisionAlign::PostMessageUpdateAlignerObjectSizeInfo / vcBaseVisionAlign::GetAlignerObjectSizeInfo | 38746–38754；38756–38759 | 对象距离信息 |
| vcBaseVisionAlign::PostMessageUpdateAlignerTargetStdSizeInfo / vcBaseVisionAlign::GetAlignerTargetStdSizeInfo | 38762–38770；38773–38794 | 目标标准距离，取 GetAlignCheckInfo(ex) |
| vcBaseVisionAlign::PostMessageUpdateAlignerObjectStdSizeInfo / vcBaseVisionAlign::GetAlignerObjectStdSizeInfo | 38797–38805；38808–38829 | 对象标准距离，同上 |
| vcBaseVisionAlign::PostMessageUpdateAlignerTargetAngleInfo / vcBaseVisionAlign::GetAlignerTargetAngleInfo | 38833–38841；38844–38847 | 目标角度信息 |
| vcBaseVisionAlign::PostMessageUpdateAlignerObjectAngleInfo / vcBaseVisionAlign::GetAlignerObjectAngleInfo | 38850–38858；38861–38864 | 对象角度信息 |
| vcBaseVisionAlign::PostMessageUpdateAlignerTargetStdAngleInfo / vcBaseVisionAlign::GetAlignerTargetStdAngleInfo | 38869–38877；38879–38901 | 目标标准角度，取 GetAlignCheckInfo(ex) |
| vcBaseVisionAlign::PostMessageUpdateAlignerObjectStdAngleInfo / vcBaseVisionAlign::GetAlignerObjectStdAngleInfo | 38903–38911；38913–38935 | 对象标准角度，同上 |
| vcBaseVisionAlign::PostMessageUpdateAlignerWarningInfo / vcBaseVisionAlign::GetWarningInfo / vcBaseVisionAlign::ClearWarningInfo | 38938–38945；38946–38951；38952–38957 | 报警队列（m_csResourceWarning 加锁） |
| vcBaseVisionAlign::PostMessageUpdateStatusBarInfo / vcBaseVisionAlign::SetStatusBarInfo / vcBaseVisionAlign::GetStatusBarInfo | 38961–38969；38971–38978；38981–38988 | 状态栏（m_csResource 加锁） |
| vcBaseVisionAlign::PostMessageUpdateCommCommandInfo / vcBaseVisionAlign::PostMessageUpdateCurProductAlignInfo / vcBaseVisionAlign::PostMessageUpdateAlignPrecisionInfo / vcBaseVisionAlign::PostMessageUpdateAlignOffsetInfo | 38991–38999；39011–39019；39021–39029；39032–39040 | 各类界面刷新消息 |
| vcBaseVisionAlign::SuspendWorkThread | 39046–39178 | 停止运行：挂起通信、工作、搜索、存图、VDB、曝光各线程 |
| vcBaseVisionAlign::ResumeWorkThread | 39181–39320 | 恢复运行，循环 Resume 直到挂起计数归零 |
| vcBaseVisionAlign::IsAlignPrecisionFinished | 39322–39330 | 转调 AlignTool |
| vcBaseVisionAlign::IsBendingAlignFinished | 39332–39361 | 折弯对位的结束判定（三种模式） |
| vcBaseVisionAlign::IsAlignFinished / vcBaseVisionAlign::IsAlignSucceed | 39364–39372；39375–39383 | 对位是否结束 / 是否成功 |
| vcBaseVisionAlign::GetAlignPlatformMovementResults / vcBaseVisionAlign::GetAlignPlatformMovementResults_ForBendAlign | 39386–39396；39398–39408 | 平台目标绝对轴位，拷到成员 m_AlignPlatformMovementAxisPos |
| vcBaseVisionAlign::GetAdjustAlignPlatformMovementResults | 39411–39419 | 按比例系数调整后的运动结果 |
| vcBaseVisionAlign::GetAlignProductOffset / vcBaseVisionAlign::GetAlignProductOffsetXYPD / vcBaseVisionAlign::GetAlignPlatformOffset / vcBaseVisionAlign::GetAlignPlatformPosOffset / vcBaseVisionAlign::GetAlignFitPlatformOffset / vcBaseVisionAlign::GetAlignPlatformPickRevise | 39422–39496 | 各类偏差查询（全部转调 AlignTool） |
| vcBaseVisionAlign::GetAlignCameraMovementResults | 39499–39509 | 相机独立安装时，下次定位前相机要走到的位置 |
| vcBaseVisionAlign::SaveCalibratedInfoToCurProduct | 39512–39569 | 标定结果写入 TotalCalibData[当前产品]，存盘，再回灌 AlignTool |
| vcBaseVisionAlign::SearchMark | 39719–39866 | **搜索握手**：置开始标志，等搜索线程事件，汇总结果 |
| vcBaseVisionAlign::CameraExposureThread | 39870–39895 | 每个位置一个曝光线程的入口 |
| vcBaseVisionAlign::CameraExposureProcess | 39897–40148 | 曝光线程主循环，按类型调 SwitchTo*Shutter |
| vcBaseVisionAlign::CameraExposureSetting | 40151–40284 | **曝光切换握手** |
| vcBaseVisionAlign::SetCurProductIndex | 40310–40443 | 切换产品：释放旧模板，存盘，更新工具和点胶路径 |
| vcBaseVisionAlign::SetCurProductVirtualAln | 40445–40474 | FVAS：设置虚拟对象 Mark 开关并存盘 |
| vcBaseVisionAlign::SetCurCalibDataIndex | 40477–40557 | 切换标定数据 |
| vcBaseVisionAlign::SetCurCalibDataAndProductIndex | 40559–40703 | FSPC：同时切换标定和产品 |
| vcBaseVisionAlign::ProductEmpty | 40705–40750 | FPEP：清空产品和标定目录 |
| vcBaseVisionAlign::ProductCopy | 40752–41039 | FPCP：复制产品、五类模板、标定模板和 XML |
| vcBaseVisionAlign::ProductNew | 41041–41125 | 函数体全部注释掉，直接返回 TRUE |
| vcBaseVisionAlign::CopyXMLDataFile / vcBaseVisionAlign::CopyCalibXMLDataFile | 41128–41185；41187–41242 | 拷贝 SearchData.xml、Camera.xml / CalibMoveImagePos.xml |
| vcBaseVisionAlign::CreateSearchTool / vcBaseVisionAlign::CloneSearchTool | 41245–41358；41360–41488 | 定位工具工厂和深拷贝（15 种类型） |
| vcBaseVisionAlign::SearchProcessLogRecord / vcBaseVisionAlign::AlignLogRecord / vcBaseVisionAlign::AlignXmlLog | 41490–41580；41583–41642；41644–41678 | 文本日志（XmlLog 被 if(0) 关闭） |
| vcBaseVisionAlign::GetRepoAlnObjectSearchTool（当前产品 / 指定产品两个重载） | 41680–41718；42021–42045 | 取对象模板 repo[pos][pat] |
| vcBaseVisionAlign::InitAlnObjectSearchToolRepository | 41720–41864 | 对象模板仓库：每个位置一个线程并行加载 |
| vcBaseVisionAlign::SaveAlnObjectSearchToolRepository | 41867–41938 | 对象模板仓库：每个位置一个线程并行保存 |
| vcBaseVisionAlign::UninitAlnObjectSearchToolRepository | 41943–41978 | 对象模板仓库：DeleteObjectSearchTools |
| vcBaseVisionAlign::SetRepoAlnObjectSearchTool | 41980–42019 | 删除旧工具后深拷新工具（新工具为 NULL 时直接返回 FALSE） |
| vcBaseVisionAlign::AddRepoAlnObjectSearchTool | 42047–42070 | push_back(NULL) 后调 Set |
| vcBaseVisionAlign::DeleteRepoAlnObjectSearchTool | 42072–42105 | delete 后置 NULL（不 erase） |
| vcBaseVisionAlign::GetRepoAlnObjectSearchToolCount | 42107–42128 | 返回该位置的候选数 |
| vcBaseVisionAlign::InitAlnVirtualObjectSearchToolRepository | 42133–42269 | 虚拟对象模板仓库：加载 |
| vcBaseVisionAlign::SaveAlnVirtualObjectSearchToolRepository | 42272–42343 | 虚拟对象模板仓库：保存 |
| vcBaseVisionAlign::UninitAlnVirtualObjectSearchToolRepository | 42348–42383 | 虚拟对象模板仓库：销毁 |
| vcBaseVisionAlign::SetRepoAlnVirtualObjectSearchTool | 42385–42424 | 同对象版 Set |
| vcBaseVisionAlign::GetRepoAlnVirtualObjectSearchTool（指定产品 / 当前产品两个重载） | 42426–42450；42453–42479 | 取虚拟对象模板 |
| vcBaseVisionAlign::AddRepoAlnVirtualObjectSearchTool | 42481–42504 | 追加 |
| vcBaseVisionAlign::DeleteRepoAlnVirtualObjectSearchTool | 42506–42539 | 删除 |
| vcBaseVisionAlign::ProductSearchToolLoadState | 42541–42570 | 六类模板中任意一类已加载就返回 TRUE |
| vcBaseVisionAlign::GetRepoAlnVirtualObjectSearchToolCount | 42572–42593 | 计数 |
| vcBaseVisionAlign::InitAlnTargetSearchToolRepository | 42597–42740 | 目标模板仓库：加载 |
| vcBaseVisionAlign::SaveAlnTargetSearchToolRepository | 42744–42816 | 目标模板仓库：保存 |
| vcBaseVisionAlign::UninitAlnTargetSearchToolRepository | 42819–42854 | 目标模板仓库：销毁 |
| vcBaseVisionAlign::SetRepoAlnTargetSearchTool | 42856–42895 | 同对象版 Set |
| vcBaseVisionAlign::GetRepoAlnTargetSearchTool（指定产品 / 当前产品两个重载） | 42897–42925；42927–42953 | 取目标模板；指定产品版出错时置 1002/2001/5000 |
| vcBaseVisionAlign::AddRepoAlnTargetSearchTool | 42955–42978 | 追加 |
| vcBaseVisionAlign::DeleteRepoAlnTargetSearchTool | 42980–43013 | 删除 |
| vcBaseVisionAlign::GetRepoAlnTargetSearchToolCount | 43015–43036 | 计数 |
| vcBaseVisionAlign::InitAlnCalibTargetSearchToolRepository | 43039–43134 | 关联模板仓库：加载 |
| vcBaseVisionAlign::SaveAlnCalibTargetSearchToolRepository | 43138–43188 | 关联模板仓库：保存 |
| vcBaseVisionAlign::UninitAlnCalibTargetSearchToolRepository | 43194–43229 | 关联模板仓库：销毁 |
| vcBaseVisionAlign::SetRepoAlnCalibTargetSearchTool | 43231–43270 | 同对象版 Set |
| vcBaseVisionAlign::GetRepoAlnCalibTargetSearchTool（指定产品 / 当前产品两个重载） | 43272–43296；43298–43324 | 取关联模板 |
| vcBaseVisionAlign::AddRepoAlnCalibTargetSearchTool | 43326–43349 | 追加 |
| vcBaseVisionAlign::DeleteRepoAlnCalibTargetSearchTool | 43351–43384 | 删除 |
| vcBaseVisionAlign::GetRepoAlnCalibTargetSearchToolCount | 43386–43407 | 计数 |
| vcBaseVisionAlign::InitCalibObjectSearchToolRepository | 43413–43515 | 标定模板仓库（JobCalibs 目录）：加载 |
| vcBaseVisionAlign::SaveCalibObjectSearchToolRepository | 43519–43569 | 标定模板仓库：保存 |
| vcBaseVisionAlign::UninitCalibObjectSearchToolRepository | 43573–43608 | 标定模板仓库：销毁 |
| vcBaseVisionAlign::SetRepoCalibObjectSearchTool | 43610–43649 | 同对象版 Set |
| vcBaseVisionAlign::GetRepoCalibObjectSearchTool（指定标定 / 当前标定两个重载） | 43651–43675；43677–43701 | 取标定模板 |
| vcBaseVisionAlign::AddRepoCalibObjectSearchTool | 43703–43726 | 追加 |
| vcBaseVisionAlign::DeleteRepoCalibObjectSearchTool | 43728–43761 | 删除 |
| vcBaseVisionAlign::GetRepoCalibObjectSearchToolCount | 43763–43784 | 计数 |
| vcBaseVisionAlign::InitAlnInspectSearchToolRepository | 43789–43886 | 检测模板仓库：加载 |
| vcBaseVisionAlign::SaveAlnInspectSearchToolRepository | 43889–43939 | 检测模板仓库：保存 |
| vcBaseVisionAlign::UninitAlnInspectSearchToolRepository | 43942–43959 | 检测模板仓库：销毁 |
| vcBaseVisionAlign::AddRepoAlnInspectSearchTool | 43961–43983 | 追加 |
| vcBaseVisionAlign::DeleteRepoAlnInspectSearchTool | 43985–44017 | 删除 |
| vcBaseVisionAlign::SetRepoAlnInspectSearchTool | 44019–44057 | 同对象版 Set |
| vcBaseVisionAlign::GetRepoAlnInspectSearchTool（指定产品 / 当前产品两个重载） | 44059–44083；44085–44111 | 取检测模板 |
| vcBaseVisionAlign::GetRepoAlnInspectSearchToolCount | 44113–44133 | 计数 |
| vcBaseVisionAlign::ExecuteCalibTargetSearch / vcBaseVisionAlign::GetCalibTargetSearchResult | 44136–44163；44166–44181 | 用标定模板搜索，取结果 |
| vcBaseVisionAlign::GetAlnTargetSearchCandidatePatShutterEnable / vcBaseVisionAlign::GetAlnTargetSearchCandidatePatEnable | 44183–44200；44204–44220 | 目标候选模板的曝光开关、候选开关 |
| vcBaseVisionAlign::ExecuteAlnTargetSearch | 44224–44326 | 执行目标搜索（与模板保存互斥） |
| vcBaseVisionAlign::GetAlnTargetSearchResult / vcBaseVisionAlign::GetAlnTargetSearchResults / vcBaseVisionAlign::GetAlnTargetSearchResultNumber | 44329–44344；44347–44368；44372–44387 | 目标搜索结果 |
| vcBaseVisionAlign::ExecuteAlnCalibTargetSearch | 44390–44430 | 关联模板搜索 |
| vcBaseVisionAlign::GetAlnInspectSearchCandidatePatEnable / vcBaseVisionAlign::ExecuteAlnInspectSearch | 44433–44449；44452–44535 | 检测候选开关、检测搜索 |
| vcBaseVisionAlign::GetAlnCalibTargetSearchResult / vcBaseVisionAlign::GetAlnInspectSearchResult / vcBaseVisionAlign::GetAlnInspectSearchResults | 44538–44553；44556–44587；44590–44632 | 关联和检测的搜索结果 |
| vcBaseVisionAlign::ExecuteAlnCrossBenchSearch | 44634–44702 | 十字基准（虚拟目标）：直接返回图像中心或边缘中点 |
| vcBaseVisionAlign::GetAlnObjectSearchCandidatePatShutterEnable / vcBaseVisionAlign::GetAlnObjectSearchCandidatePatEnable | 44704–44721；44724–44740 | 对象候选的曝光开关、候选开关 |
| vcBaseVisionAlign::ExecuteAlnObjectSearch | 44744–44843 | 执行对象搜索（与模板保存互斥） |

**整块注释掉的死代码（未参与编译）**：ExecuteCalibrateBenchMarkRgisterPlace / ExecuteCalibrateBenchMarkRgister 37635–37669；GetCalibCamPlatformMovePos、SetCalibCameraMoveSearchResult、ExecuteCamPlatformCalibrate×2 37747–37803；SetAlignReservedIndex / SetAlignBenchOffsetIndex 38537–38556；ExecuteAlignExHLLayer（叠片）38623–38632；PostMessageUpdateViewLayOut 39001–39009；旧版 SearchMark 39571–39716；SetCurProductName 40286–40308；SetTemp*_MultiEx 内的“组合码 99–103（全部/前一半/后一半/奇数组/偶数组）”38241–38308、38350–38417。

**本段引用的宏（定义在别处）**：

| 宏 | 值 | 定义位置 |
|---|---|---|
| INITSEARCHTOOLTHREAD_WAITINGTIME | 300000 ms | vsBaseVisionAlign.h:116 |
| SAVESEARCHTOOLTHREAD_WAITINGTIME | 300000 ms | vsBaseVisionAlign.h:117 |
| WAIT_THREAD_SUSPEND_TIME | 10000 ms | vsBaseVisionAlign.h:121 |
| MAXPOSNUM | 10 | CBBInclude/vsAlignToolDef.h:21 |
| TARGETCANDIDATENUM / OBJECTCANDIDATENUM | 5 / 5 | vsAlignToolDef.h:24–25 |
| CALIBOBJECTCANDIDATENUM / VIRTUALOBJECTCANDIDATENUM | 1 / 1 | vsAlignToolDef.h:26–27 |
| ALNCALIBTARGETCANDIDATENUM / INSPECTCANDIDATENUM | 5 / 5 | vsAlignToolDef.h:29–30 |
| MAX_GUI_EXTRA_TEXT_NUMS | 5 | VisionAlignGui.h:7 |

## 工作原理

### 0. 本段在指令流水线中的位置
一条“拍照搜索”类指令（以 FTGT 为例，见 vsXYDVisionAlign.cpp）在本段里依次调用这些动作：

1. **只有** `optionInfo.m_bEnableSearchShutter` 为真时才调 `CameraExposureSetting(vnPos, eTargetSearchCameraExposure)`（14430）。这一步失败只记日志，流程继续。
2. 记录拍照时的轴位：`SetTargetPlatformPos(axis,pos)`、`SetTempTargetPlatformAxisPos_MultiEx(axis,pos)`、`SetTempMutiTargetPlatformPos(axis,pos)`（14502–14531）。
3. `SnapSearchImage(vnPos)`（14607）。失败时报“采集失败”并返回。
4. `SearchMark(vnPos, eTargetSearch…)`（14637 起）。启用候选模板时可能调多次。
5. `SetTargetMarkSearchResults(m_mpTargetMarkImagePos)`（14889）。

对位指令 FACO（34110–34112）和 FAAL（57466–57468）按这个顺序调用：`SetAlignExProductIndex(ex)` → `SetObjectInfoToAlignTool_MultiEx()` → `SetTargetInfoToAlignTool_MultiEx()` → `ExecuteAlign(i)` → `GetAlignPlatformMovementResults()` → `IsAlignPrecisionFinished()` / `IsAlignFinished(i+1)` / `IsAlignSucceed()`。

“下发目标轴位、等 PLC 回到位再拍”的逻辑不在本段，在指令层。本段只提供“置轴位”和“拍一帧”这两个原子动作。

### 1. 搜索曝光切换（按 位置 × 候选模板）
- **参数来源**：开关从当前产品的 `m_pAlignerParam->GetEnable{Target|Object|CalibTarget|VirtualObject|Inspect}SearchShutter(pos,cand)` 读取，结构为 `{m_bShutterEnable, m_bGainEnable, m_bGammaEnable}`，每次实时读。数值则来自成员缓存 `m_vvd*SearchShutter[pos][cand].{m_dShutter,m_dGain,m_dGamma}`，这份缓存只在 `SetCameraShutterByProduct` 时从产品快照（L33704–33708）。
- **计算规则**（以目标搜索为例，L33754–33838）：cand<0 时按 0 处理。
  - 曝光 = 开关开 ? 表值 : `CameraParam.m_dShutter`
  - 增益 = 开关开 ? 表值 : `CameraParam.m_dGain`
  - Gamma 是**软件 Gamma**，写到 `m_vImageTransfer[pos].SetGammaPara(开关开 ? 表值 : ImageRoi[cam].m_dGamma)`，不下发给相机。
  - 任一步 SDK 调用失败都返回 FALSE。
- **注意时序差异**：这五个 SwitchTo*SearchShutter **不冻结相机**，在采集过程中直接改参数。只有 `SwitchToSearchShutter`（L33713）会先 Freeze，Sleep 10ms，设曝光，再 Grab。
- **二维码**（L34095）：先 `Sleep(GetObjectSearchDelayTime2())`；若 `m_vDMcodeCalib[pos].m_dShutter ≥ 0.001` 则调 `SwitchToSearchShutter`，否则返回 FALSE。

### 2. 曝光线程与 CameraExposureSetting 握手
- **每个位置的状态**：`m_vsmSearchCameraExposureType[pos]`、`m_vpCameraExposureObject[pos]->m_nPatIndex`（候选序号）、`m_vbCameraExposureStart/End[pos]`、`m_vhCameraExposureEndEvent[pos]`。
- **CameraExposureSetting**（L40151–40284）的步骤：
  1. 校验参数：两个向量非空且等长、nCandIndex≥0、各位置未越界。不通过就置 `eCameraExposureSetParamErr`(3010) 并返回 FALSE。
  2. 写入类型和候选序号，End=FALSE，ResetEvent。
  3. 对全部位置置 Start=TRUE。
  4. 进入等待循环，每轮依次检查：`m_bStopNow` 为真就 break；全部相机在线（`IsPosCameraInitSuccess`），否则 break；`WaitForMultipleObjects(全部, 90ms)` 成功就结束。
  5. **没有总超时**（8 s 那段已注释，L40246–40250）。掉线时置 `eCameraOffline`(3002) 并附上掉线位置列表。
- **CameraExposureProcess**（L39897–40148）：
  - 线程一直循环，直到 `m_vbExitCameraExposureThread[pos]` 为真。挂起标志跟随 `m_bSuspendWorkThread[0]`；挂起时每 1ms 空转一次。
  - 看到 Start 为真后清掉 Start，然后按类型分派：Target/Object/Virtual/Inspect 用 (pos,cand) 调 SwitchTo*；CalibTarget **忽略 cand**，只传 pos，默认 cand=0（L40006）；DmCode 调 SwitchToDmCodeSearchShutter。
  - 分派完置 End=TRUE 并 SetEvent。
  - 若开启 `m_bEnableCameraOffLineLog`，往 `<exe>\VSLog\CameraSwitchShutterLog.txt` 写一行“工位%d-目标位置%d曝光切换状态%d,”加耗时。
  - 类型为 `eNoSearchCameraExposure` 时**什么也不做，也不 SetEvent**（L39923）。

### 3. 触发模式与采集控制
- **SetCameraTriggerMode**（L34200 / L34261）：跳过 `eShareTar` 相机。若相机正在采集，先 FreezeCamera。
  - 超时：连续模式 `ulLimitTime=2000`，软触发或硬触发为 `INFINITE`。
  - 调 `SetTriggerMode(mode, 超时, m_PTTriggerSource, m_PTTriggerActivation, m_ulTriggerDelay)`。
  - **切换后相机会复位曝光和增益**，所以要用 CameraParam 里的 `m_dShutter/m_dGain` 重新设一遍。
  - 最后恢复采集。单相机版只有 `bGrab` 为真时才恢复。
- **FCLB** 的用法：标定开始时把相机设为 `ePTNotTrigger`（连续），结束后恢复配置里的模式（vsXYDVisionAlign.cpp:7744 / 7986）。
- **SendSoftTrigger**：只有 `GetTriggerMode()==ePTSoftwareTrigger` 时才发软触发，否则返回 FALSE。

### 4. 采集回调与 ImageProcess 状态机
- **回调**（L34785）：
  - 用 `CCameraCallbackObject{m_pOwner, m_nCamIndex}` 确定是哪个平台、哪台相机。
  - 只有在**未启用** `m_bEnableCameraTriggerModeSet` 时，才用回调状态更新 `m_vPTCameraIsOnLine[cam]`（这是为修复硬触发下长时间无回调被误判掉线）。状态由 OK 变为非 OK 时，写 `VSLog\CameraOfflineLog.txt`。
  - 状态不是 ePTGrabOK 时直接丢帧。
  - 像素格式：`ePTGrey8` 一律构造成 Gray8 缓冲；若相机格式是 Bayer，后续在变换里去马赛克。另支持 RGB24 和 RGBA32。
  - 若本相机是共享源，同一帧再交给每个目标平台的 `ImageProcess(目标相机号, 图)` 处理。
- **ImageProcess(cam)**（L34926–35525）：
  - **重入保护**：只有 `m_vbImageProcessFinished[cam]` 为真时才处理，处理期间置 FALSE，处理完置回 TRUE。这个标志不加锁；在它为 FALSE 期间到达的帧直接丢弃。
  - 遍历所有 `m_vPosInfo[i].m_nCamIndex==cam` 的位置 pos：
    1. 设置 Bayer 开关和类型。类型直接用 `epBayerType(eFormat)` 强转。
    2. 帧计数 `m_vnSnapSearchImageIndex[pos]` 在 1..`m_nDisplayIndex` 之间循环（L35004–35009）。
    3. **定位帧**（`m_vbSnapSearchImageStart[pos]` 为真）：先做变换得到 m_vImageTemp2[pos]。然后在 `m_vcsResource[pos]` 锁内拷到 `m_vImageInput[pos]`，并调 `AlignerTool->SetImageSize`。因为 `m_vnSnapSearchImageStartIndex` 全工程只被置为 0，所以总是用当前帧：Start=FALSE，`m_vImageSearch[pos]=m_vImageInput[pos]`，End=TRUE，`SetEvent(m_vhSnapSearchImageEndEvent[pos])`。
    4. **非定位帧**：只有计数等于 `m_nDisplayIndex`，并且（`m_nDisplayMode==0` 或未启用单帧模式）时，才做变换并显示。也就是每 m_nDisplayIndex 帧显示一帧。
  - **变换复用规则**（定位帧和显示帧相同）：
    - 若 pos 是该相机的第一个位置，或第一个位置本帧还没变换过，就自己做 `GetDisplayImage`（旋转、镜像、Gamma、Bayer、预处理），耗时记为“镜像旋转耗时”。
    - 其余位置：开启 `m_PlatformOptionInfo.m_bEnableSearchShutter`（每个模板有自己的 Gamma）时，先找本帧已变换、且 `IsCamTransferSame` 的位置来复用，找不到才自己变换；没开启时直接拷第一个位置的结果。
    - 共享目标相机：若 `m_vbShareCamTransferSame[cam]` 为真，且源平台本帧已变换完（`m_vbShareSrcCamTransferFinished`），就直接取源平台的变换结果。
  - 只要处理过定位帧，结束时 Sleep(1) 让出 CPU。
  - 显示消息：`m_nShowMode==1`（按相机显示）且启用单帧模式时，只刷新列表里第一个位置；其余情况全部刷新。搜索对话框正在显示该位置时，额外发一条 DlgSearch 刷新。
- **IsShareCamTransferSame** 的判定：水平/垂直镜像、旋转、Gamma 开关相同，|Δγ|≤0.001，并且预处理参数相等。
- **IsCamTransferSame** 的判定：两个位置分属不同相机时直接返回 TRUE；预处理参数不等返回 FALSE；两边 Gamma 都没开返回 TRUE；否则要求开关相同且 |Δγ|≤0.001。

### 5. SnapSearchImage（定位取图握手，L35918–36130）
1. 准备：对每个 pos 置 `m_vnSnapSearchImageStartIndex=0`、`End=FALSE`，并 ResetEvent。同一个事件句柄会同时写进成员数组 `m_phPosEvent` 和局部数组 `TempPosEvent`；等待只用局部数组，这是 20230713 为两个通信线程并发而做的修复。
2. 置 Start=TRUE。**取到的是这之后到达的第一帧回调**：连续采集时它可能是置标志之前就已开始曝光的帧；触发模式下则等触发到来。
3. 等待循环：
   - `m_bStopNow` 为真时返回 FALSE。
   - 检查全部相机在线，否则 break。
   - `WaitForMultipleObjects(n, TempPosEvent, TRUE, 100ms)`。
   - **超时阈值**：T = max(T1, T2)。只要有一个位置的 `ImageRoi.m_bGammaCorrectionEnable` 为真，T1=5000，否则 1000；只要有一个位置所在相机 `m_PTTriggerMode==ePTHardwareTrigger`，T2=30000，否则 1000（单位 ms，L36037–36067）。软触发不放宽，按 1 s。
4. 若 `m_nDisplayMode==1`（单帧显示），对 End 为真的位置刷新显示。
5. 错误处理：超时置 `eCameraGrabTimeOut`(3001)，并附上 End 为假的位置列表；掉线置 `eCameraOffline`(3002)。

### 6. SearchMark（搜索握手，L39719–39866）
- 参数为空或两个向量长度不等时，置 `eSearchParamErr`(2031)。
- 对每个 pos 写入 `m_vsmSearchMode[pos]`，置 End、Finished 为 FALSE，ResetEvent(`m_vhSearchEndEvent[pos]`)，再置 `m_vbSearchStart[pos]=TRUE`。实际搜索由 SearchThread/SearchProcess 完成（L44975 起，在第 5 段）。
- 等待：`WaitForMultipleObjects(..,120ms)` 循环，**没有超时**，只能被 `m_bStopNow` 打断，此时返回 FALSE。
- 结果 = 所有位置 `m_vbSearchSucceed[pos]` 的逻辑与。有失败位置时置 `eSearchToolSearchFailed`(2032) 并附上位置列表。DEBUG 编译下会写 `D:\VisionASMLog\MarkStatusLog_Pos%d.txt`。

### 7. FCBP 关联自动搜索：ExecuteAlnCalibTargetAutoSearch（L36152）
FCBP 的参数含义（vsXYDVisionAlign.cpp:1600–1663）：P1 是类型（0=关联搜索，1=取关联基准轴位，2=计算）；P2 是第 n 个靶标（从 1 开始）；P3 是移动位置序号，减 1 后存入 `m_nCalibTargetMovePosIndex`；启用多标定扩展时 P4 是扩展序号，减 1 后使用。

这个函数由 SearchProcess 调用（L45878）。步骤如下：
- 先把 `m_vmmCalibTargetType[0..1][*]` 全部置成当前的模板模式。
- 检查搜索图像，无效就只刷新界面并返回 FALSE。
- 关联模板开关 `GetCalibTargetMarkEnable()` 为假时，置 `eCalibTargetMarkEnable`(6008)，提示“请开启关联模板”，返回 FALSE。

| 模式 | 搜索方式 | 写入 `m_vpmpCalibMarkImagePos[move]` 的 pos 槽 |
|---|---|---|
| eSinglePatternSingleMark | 模板组 0 搜一次 | 只写 move=`m_nCalibTargetMovePosIndex` 槽（越界返回 FALSE），值为主结果 (x,y,θ) |
| eDoublePatternSingleMark | move=0,1 各用模板组 move 搜一次 | 槽 move ← 主结果 |
| eSinglePatternMultiMark | 模板组 0，每轮 move 循环都重搜一次 | 槽 0 ← 主结果；槽 1 ← 辅助点 0（`m_vdAuxiliaryPosX/Y/Angle[0]`） |
| eSinglePatternGuanlian4Point | 模板组 0 | 槽 move ← 主结果加辅助点（move0 取 aux0、aux1；move1 取 aux2、aux3） |

- 后三种模式还要求 `m_bValidCalibTargetSearchTool` 为真。
- 搜索失败时调 `ExcuteCalibManualSearch(pos, move[, 4 点模式另加参数 2])` 手动补点。手动也失败，就把该槽写成 (0,0,0) 并标记 OK=FALSE，返回 FALSE。
- 成功时记录 `m_vmmPreCalibTargetType[move][pos]=模式`。
- **全部成功后会 Sleep(1000)**，注释说是修复“偶尔 GUI 不显示”。随后画十字。
- 画十字时，只有 Type 与 PreType 相同的槽才画：move0 为红色、45°，move1 为蓝色、0°，长 100×100，线宽 2（L36634–36712）。

### 8. FCBP 关联计算：ExecuteCalibrateTarget（P1=2，L36906–37168）
记 N=`GetPosNum()`，H=N/2，ex=扩展序号。

- **前置检查**
  - ex 校验：启用扩展时要求 ex ≤ `m_nMultiCalibExtensionMaxNum`，未启用时要求 ex==0，否则置 `eCmdParamIsError`(5000)。
  - 基准轴：除非 `optionInfo.m_bTarObjCamSepNoAxisCalib` 为真，否则要求 `m_bGetAutoCalibrateBaseAxisSucceed` 为真（由 FCBP P1=1 设置），否则置 `eGetAutoCalibrateBaseAxisFailed`(6007)。
- **二维码模式**（`eDmCodeCalib`）
  - 要求所有 `m_vDmCodeCalibTool` 的 `IsSearchValid()` 为真，否则置 `eCalibTargetSearchToolInvalid`(2014)。
  - 对 i∈[0,H)：XYPD 平台调 `ExecuteCalibrateDmCode(i+ex·N, i+H+ex·N)`；其他平台参数对调，调 `(i+H+ex·N, i+ex·N)`。
- **普通模式**
  - 要求 `m_vpmpCalibMarkImagePos.size()≥2`，且每个 move 槽、每个位置都已 OK，否则置 `eGetObjectTargetPosSearchErr`(6009)。
  - 对 i∈[0,H)：XYPD 平台调 `ExecuteCalibrateFCBS(槽, i+ex·N, 2)`；其他平台调 `ExecuteCalibrate(槽, i+H+ex·N)`。后者先 `SetCalibPlatformMoveSearchResult(槽, idx%N)`，再 `AlignTool->ExecuteCalibrate(idx)`。
- **汇总**：全部 i 成功才算成功。成功时依次调 `GetAllCalibratedInfo` → `SetCurCalibratedInfo` → `SaveCalibratedInfoToCurProduct`，置 eOK 并显示耗时。状态栏按目标位置号 i+1+H 显示“目标位置%d标定成功/失败”。
- **ExecuteCalibrateDmCode**（L37186）：先用 `m_vDmCodeCalibTool[rem].RelatedTo(tool[remBase])` 求两张图里共同的二维码角点（交集结果写进各自的 `m_vImgDecodecornersResult`），再调 `AlignTool->ExecuteCalibrateDmCode(calib, 角点calib, 角点base)`。注意 calib 序号带 ex 偏移，而工具下标取 %N。交集日志写到 `D:\VisionASMLog\工位%d_品种%03d_CorrelationLog.txt`，品种号用 `GetCurCalibIndex()+1`；启用大小品种时文件名改为“大品种%03d_小品种%03d”。

### 9. FCBS/FCLB 标定执行
- **ExecuteCalibrateFCBS**（L37566）：
  - 拾取平台且为 ShareXY：markType 为 0 或 1 时，只调 `SetCalibPlatformMoveSearchResult(p, mark, idx%N)` 和 `SaveCalibMoveImagePosInfo()`，然后返回 TRUE（只登记、不计算）。其他 markType 先存盘，再调 `AlignTool->ExecuteCalibrateFCBS(idx, mark)`，失败置 `eCalibExecuteFailed`(6004)。
  - 其他平台必须是 XYPD，否则置 `eInitializationPlatformtypeErr`(6006)。mark 0/1 同样只登记；其他值时若 p 非空先登记，再存盘、计算。
  - 指令层 FCBS 允许 markType 为 0/1/2/5（vsXYDVisionAlign.cpp:10231）。markType=2 时传空向量（10281–10292），表示“只计算”。
- **ExecuteCalibrateWholeDmcodeBoardBoardToPlatFCBS**（L37394）：仅 XYPD。登记方式同上，但**登记后无论 mark 是几都执行** `ExecuteCalibrateWholeDmCodeBoardBoardToPlat`。非 FCBS 版（L37450）只在拾取 ShareXY 时用三参登记。
- **GetCalibPlatformAxisMovePos(pos,mark)**（L36805）按平台类型分派：
  - 拾取 SepFix：调 `GetCalibPlatformMovePos(pos,mark)`。
  - ShareXY：mark0 调 `GetCalibPlatformPickMovePos`，mark1 调 `GetCalibCenterPlatformPickMovePos`，其他返回空。
  - ShareXYD：调 `GetCalibPlatformPickMovePos_XYD`。
  - 非拾取：调 `GetCalibPlatformMovePos(pos,mark)`。

### 10. 标定拷贝与持久化
- **ExecuteCopyCalibrateData(nType, ex)**（L37512）：只有 `m_bAutoCopyCalibData` 为真时才执行，否则返回 FALSE。源位置和覆盖范围如下：

| 布局 | nType | 源位置 | 覆盖区间（不含源） |
|---|---|---|---|
| 目标对象相机分离 | 1（对象） | ex·N | (ex·N, ex·N+N/2) |
| 目标对象相机分离 | 2（目标） | ex·N+N/2 | (ex·N+N/2, ex·N+N) |
| 非分离 | 任意 | ex·N | (ex·N, ex·N+N) |

  拷贝后依次调 `SetSameCalibrateInfo` → `SetCurCalibratedInfo` → `SaveCalibratedInfoToCurProduct`。
- **SaveCalibratedInfoToCurProduct**（L39512）：
  - 下标用**当前产品序号**，不是标定序号。
  - 把非空的 `vCalibratedInfo[i]` 深拷到 `TotalCalibData[idx].m_vpCalibratedInfo[i]`，调 `SaveCalibDataInfo(idx)` 存盘，再把它回灌给 AlignTool。
  - 错误码：没有产品时置 2001，序号越界置 2000，标定数据为空置 2003。

### 11. 对位工具薄封装与跨指令缓存（关键状态）
- **扩展槽缓存**：`m_vvp{Target,Object}PlatformAxisPos_MultiEx[ex][pos]`，以及 `…CamAxisPos_MultiEx`、`…CamAxisPlatformAxisPos_MultiEx`。
  - 每次写入都先 delete 旧值，再 `new CPlatformXYDAxisPos(*src)` 深拷，**强制当作 XYD 类型**。
  - 启用扩展时 ex 取 AlignTool 当前的 `GetAlignExProductIndex()`，未启用时 ex 固定为 0。
  - Cam 两个变体在启用扩展时还会同步写进 AlignTool。
- **跨指令的流转**：拍照指令（FTGT/FOBJ 等）把轴位写进当前 ex 槽，Mark 结果写进 `m_vmp{Target,Object}MarkImagePos_MultiEx[ex]`（在别段）。对位指令先 `SetAlignExProductIndex(ex)`，再用 `Set{Object,Target}InfoToAlignTool_MultiEx()` 把该槽装进 AlignTool。只有启用扩展时才装，未启用时直接用 Set*PlatformPos 里已设好的值。
- **多目标**（`m_bEnableMutiTarget`）：轴位缓存在 `m_vpMutiTargetPlatformAxisPos[m_nMutiTargetCurIndex][pos]`，FACO 中按当前序号取回（vsXYDVisionAlign.cpp:34204–34209）。
- **GetAlignPlatformMovementResults(bUseOffset)**：把 AlignTool 返回的结果强转为 XYD 后拷进成员 `m_AlignPlatformMovementAxisPos`，返回它的地址，内容是**平台要去的绝对轴位**。`_ForBendAlign` 多传一个平台偏移；`GetAdjust…(rx,ry,rd)` 按比例调整，供 FSOL 和 FWEL 使用。
- **界面显示运动量**：只有 `m_bGUIShowPlatformMovement` 为真时，才在位置 1 的附加文本第 1–3 行（=5−3−1+it）用红色显示“X:%.3fmm”“Y:%.3fmm”“D:%.3f°”。

### 12. 对位结束判定
- `IsAlignFinished(n, bMul)`、`IsAlignPrecisionFinished(n)`、`IsAlignSucceed()` 都直接转调 AlignTool，这里不含计算。
- **IsBendingAlignFinished(n, mode, bBend, bMul)**（L39332）先取两个量：A=`AlignTool->IsAlignFinished(n,bMul)`，T=`IsAlignTimeFinished(n)`。再按 mode 判定：

| mode | 判定式 |
|---|---|
| 0 | A |
| 1 | bBend ∨ T |
| 2 | (A ∧ bBend) ∨ T |
| 其他 | A |

  mode 来自 `BendInfo.m_nPrecisionJudgeMode`，bBend 是折弯检测结果（vsXYDVisionAlign_Ex.cpp:3038/4279，FAAL_BendAlign_Ex、FVAL）。

### 13. 工作线程挂起与恢复
- **Suspend**（L39046）的步骤：
  1. 置 `m_bStopNow=TRUE`，调 `StopReceiveComm(0)`、`StopReceiveComm(1)`，置 `m_bSuspendWorkThread[0/1]=TRUE`。
  2. 等两个工作线程的 `m_bCurThreadWorkFinished` 都为真，最多等 10 s。
  3. 对搜索、存图、VDB、曝光这几类线程，逐个最多等 1000×10ms 让它报告“已安全挂起”，然后强制 SuspendThread。
  4. 置 `m_bStopNow=FALSE`。若开启按时刻存数据，再挂起删目录线程。
- **Resume**（L39181）：
  1. 恢复通信接收，Finished 置 TRUE，Suspend 置 FALSE。
  2. 依次 Resume 工作线程 0（启用多通信时还有工作线程 1）、搜索、存图、VDB、曝光线程。
  3. 若 `ResumeThread` 返回的旧挂起计数大于 1，就**循环 Resume 所有线程**（20250106 修复：多次停止后再运行会不响应 PLC）。

### 14. 产品切换、清空、复制
- **SetCurProductIndex**（L40310）：
  - 序号越界或没有产品时置 2000/2001 并返回；与当前产品相同时直接返回 TRUE。
  - 若 `m_bLoadSingleProductSearchToolEnable`，先发消息码 7 删除旧产品的模板；若启用大小品种且只加载单个大品种，删除其他大品种下所有小品种的模板。消息经主线程 `SendMessageTimeout`，超时 200 ms，超时即返回 FALSE。码 1–6 是空操作，见 L49965。
  - 然后切换序号，隐藏对象和目标十字，`SaveTotalProductDataInfo(FALSE)`，`UpdateCurVisionASMTool(TRUE,TRUE)`，`InitCurVisionGluePath()`。
- **SetCurCalibDataIndex**：同样的流程，删除用码 8，存 TotalCalib。
- **SetCurCalibDataAndProductIndex**（FSPC）：先释放标定（码 8）再释放产品（码 7），切换两个序号，然后存盘、更新工具、加载点胶路径。
- **SetCurProductVirtualAln**（FVAS）：调 `SetVirtualObjectMarkEnable(b)` 后 `SaveProductDataInfo`。
- **ProductEmpty**（FPEP）：
  1. 清空 `<exe><PlatformDetailSavePath>\Jobs\%03d`（序号 = 产品序号+1），重建 `ObjectModels` 和 `TargetModels`。
  2. 小品种名改为“------”，存盘，ClearItem，`SaveJobCameraInfo`。
  3. 清空 `JobCalibs\%03d`，重建 `CalibModels`，存盘，ClearItem。
- **ProductCopy**（FPCP）：
  1. 删除目标产品已加载的模板（码 7），`CopyItem`，再把目标产品的五类模板 Reset。
  2. 源产品不是当前产品时，先 Init 源仓库。
  3. 逐格 `Set(dst, Get(src))` 复制目标、对象、虚拟、检测模板；关联模板只在目标对象相机分离时复制。每类复制完 Save 并置 Inited。
  4. 按单产品加载策略释放非当前产品的模板，`CopyXMLDataFile`。
  5. 标定部分同理：`CopyItem` 后复制 `CalibModels`（位置数×1），`CopyCalibXMLDataFile`，最后存产品和标定。

### 15. 模板仓库（六类）

| 仓库 | 维度（位置/模式 × 候选） | 目录 | 已加载标志 |
|---|---|---|---|
| 目标 | GetTargetMarkPatternNum × 5 | Jobs\NNN\TargetModels | m_bAlnTargetSearchToolInited |
| 对象 | GetObjectMarkPatternNum × 5 | Jobs\NNN\ObjectModels | m_bAlnObjectSearchToolInited |
| 虚拟对象 | GetObjectMarkPatternNum × 1 | Jobs\NNN\VirtualObjectModels | m_bAlnVirtualObjectSearchToolInited |
| 关联 | GetCalibTargetMarkPatternNum × 5 | Jobs\NNN\CalibTargetModels | m_bAlnCalibTargetSearchToolInited |
| 检测 | GetInspectMarkPatternNum × 5 | Jobs\NNN\InspectModels | m_bAlnInspectSearchToolInited |
| 标定 | m_nPositionNum × 1 | JobCalibs\NNN\CalibModels | m_bCalibObjectSearchToolInited |

- **Init**：已加载就直接返回 TRUE。否则先 Uninit，resize 容器，**每个位置开一个线程**跑 `InitSearchToolRepositoryThread`，句柄存在长度为 MAXPOSNUM=10 的栈数组里。`WaitForMultipleObjects` 最多等 300 s；超时就 TerminateThread 全部线程并返回 FALSE。全部完成后，把每个线程参数里加载成功的工具指针搬进仓库。
- **Save**：同样每个位置一个线程跑 `SaveSearchToolRepositoryThread`，最多等 300 s，所有线程都成功才算成功。
- **Set**：工具指针为 NULL 时**直接返回 FALSE，不删除旧工具**；否则 delete 旧工具，再用 `CloneSearchTool` 深拷。
- **Add**：push_back(NULL) 后调 Set。
- **Delete**：只 delete 并置 NULL，不 erase。
- **Count**：返回该位置的 size；出错时返回 0。
- **定位工具类型**（CreateSearchTool/CloneSearchTool）：BaseRough{Search, Corner, GrayRect, Rect, GrayInspect, BlobInspect, Line, SpeciPick（拾取专用）, Circle, Combine, CornerCircle, DMCodeRead, QRCodeRead}、Quick、Pattern、DmCodeCalibrate。

### 16. 搜索执行与结果读取
- **ExecuteAln{Target,Object}Search(pos,pat)**：
  - pat==0 且该位置的模板正在保存（`m_bIsUse_TargetSave` / `m_bIsUse_ObjectSave`）时直接返回 FALSE。
  - 搜索期间置 `m_bIsUse_*Search[pos]=TRUE`。
  - 工具取当前产品 repo[pos][pat]，对 `m_vImageSearch[pos]` 调 `Search`。
  - 目标版失败时置 2032，**成功时置 eOK，会覆盖之前的错误码**。
- **ExecuteAlnCalibTargetSearch / ExecuteAlnInspectSearch / ExecuteCalibTargetSearch** 是同一结构的简化版，不设标志，也不置错误码。
- **结果读取**：单数版一律取 `GetResult(0)`；复数版取 0..`GetResultNum()-1`。
- **检测结果的特殊规则**：pat ≥ 4 时，从 pat=5 递减到 0 扫描。单数版取第一个非空工具，即序号最大的那个候选；复数版**累加所有**非空候选的结果。
- **ExecuteAlnCrossBenchSearch**（L44634，十字基准虚拟目标，由 SetDefaultCrossBenchTargetSearchMarkPos 调用）：
  - 默认结果为 (W/2, H/2)，θ=0，score=1。
  - 单相机且产品开启焊接 `GetWeldInfo().m_bEnableWeld`（FWEL）时：bZeroAngle 为真，pos0=(0,H/2)、pos1=(W,H/2)；为假，pos0=(W/2,0)、pos1=(W/2,H)。

### 17. 日志
- `SearchProcessLogRecord` 在 `m_bCommunication` 为真时写 `D:\VisionASMLog\CameraFixMarkInfo\WS%d\CameraFixMarkInfoPos%d.txt`。
- `AlignLogRecord` 写 `D:\VisionASMLog\AlignInfo%d.txt`。
- 时间戳格式为 `[MM_DD_HH_MM_SS_mmm]`。
- 每次写完调 `VCRemoveFile`：文件超过 5,000,000 字节就删除（L118–125）。

### 18. 本段置的内部错误码（VisionAlignErrCode.h）
0 eOK；1006 eAlignToolIsNull；2000/2001/2003/2005/2007/2014/2018 产品与标定相关；2031 eSearchParamErr；2032 eSearchToolSearchFailed；3001 eCameraGrabTimeOut；3002 eCameraOffline；3010/3011 曝光；5000 eCmdParamIsError；6004 eCalibExecuteFailed；6006 平台类型错误；6007 基准轴；6008 关联模板未开；6009 未取到对象目标位置。

这些是**内部码**。它们怎样映射成 PLC 结果码，在指令层的 Report*（例如 ReportCalibResultFCBS），不在本段。

## 接口与调用关系
- **本段调用的外部对象**：
  - 对位库 `m_pAlignerTool`（vcBaseAlignTool）的 SetCalibPlatformMoveSearchResult、ExecuteCalibrate、ExecuteCalibrateFCBS、ExecuteCalibrateDmCode、ExecuteCalibrateBoardEX、ExecuteCalibrateWholeDmCodeBoardBoardToPlat、SetSameCalibrateInfo、GetCalibratedInfo、SetProductCalibratedInfo、Set{Target,Object,Virtual}PlatformPos/CameraPos/MarkSearchResults、ExecuteAlign、IsAlignFinished、IsAlignTimeFinished、GetAlignPlatformMovementResults*、SetAlignExProductIndex 等。
  - 相机 `scPTGrab2` 的 Freeze、Grab、Snap、SetCurShutter、SetCurGain、SetTriggerMode、SendSoftTrigger、AutoBalance。
  - `m_vImageTransfer[pos]` 的 GetDisplayImage、SetGammaPara、SetBayerFilter*。
  - `m_vDmCodeCalibTool[]` 的 SearchDmCode、RelatedTo。
  - 本类其他段的函数：ExcuteCalibManualSearch、SaveCalibMoveImagePosInfo、SaveCalibDataInfo、SaveProductDataInfo、SaveTotal*DataInfo、UpdateCurVisionASMTool、InitCurVisionGluePath、SendMessageTimeOutUpdateChangeProductSetDisplay（L49965）、SearchProcess（L44995，会调本段的 ExecuteAln*Search、ExecuteAlnCalibTargetAutoSearch、ExecuteAlnCrossBenchSearch）。
- **调用本段的指令处理函数**（vsXYDVisionAlign.cpp，另有 _Ex 和 _Liande 两个变体）：

| 本段函数 | 调用它的指令处理函数 |
|---|---|
| CameraExposureSetting / SnapSearchImage / SearchMark | 所有拍照指令（FTGT、FOBJ、FTGC 等） |
| SetTempMutiTargetPlatformPos | FTGT、FTGC、FGTP、FGTW、FBPF_Ex |
| ExecuteCalibrateFCBS | FCBS |
| ExecuteCalibrateTarget | FCBP |
| ExecuteCopyCalibrateData | FCBS、FCLB（单相机及 WholeDmCode 版） |
| SetCameraTriggerMode | FCLB、FCBP、Suspend/Resume |
| IsAlignPrecisionFinished / IsWeightAlign / GetAlignPlatformPickRevise | FACO |
| GetAlignFitPlatformOffset | FAAC |
| IsBendingAlignFinished / _ForBendAlign | FAAL_BendAlign_Ex、FVAL |
| GetAdjustAlignPlatformMovementResults | FSOL、FWEL |
| SetCurCalibDataAndProductIndex | FSPC |
| ProductEmpty | FPEP、FPCP |
| ProductCopy / ProductNew / SetCurProductIndex / SetCurCalibDataIndex | FPCP |
| SetCurProductVirtualAln | FVAS |
| ExecuteAlnCrossBenchSearch | SetDefaultCrossBenchTargetSearchMarkPos |
| CaculateTargetFixOffset | CaculateTarFixOffset |

  标定对话框（DlgCalibTarget*/DlgCalibObject*）也调用 ExecuteCopyCalibrateData、ExecuteCalibrateBoard 和 SwitchToSearchShutter。

## 复刻要点
1. **拍照的语义**：先置“要取一帧”的标志，再取这之后到达的第一帧回调。必须先变换（旋转、镜像、Gamma、Bayer、预处理）再搜索。等待超时按 max(Gamma?5000:1000, 硬触发?30000:1000) ms 计算，每 100 ms 轮询一次。超时报 3001，并带上未到图的位置。
2. **曝光切换的先后**：先切曝光，再记轴位，再取图。切换时不停采集，所以第一帧可能还是旧曝光。Quartz 若要逐帧确定性，可以加一帧丢弃，但对 PLC 的时序必须保持“曝光切换失败不致命”。
3. **按 (位置, 候选) 取曝光、增益、Gamma**：开关关闭时退回相机默认值和 ImageRoi 的 Gamma。Gamma 是软件 Gamma，不是相机参数。
4. **切换触发模式之后必须重设曝光和增益**；触发模式下取图超时设为无限。
5. **FCBP 状态机**：P1=0 搜索；P1=1 取基准轴，结果锁存在 m_bGetAutoCalibrateBaseAxisSucceed，之后不会复位；P1=2 计算，前置条件是 move0 和 move1 两组、全部位置都已 OK。位置下标规则：XYPD 平台 calib=i+ex·N、base=i+H+ex·N；其他平台两者对调（二维码模式）或 calib=i+H+ex·N（普通模式）。
6. **FCBS 的 markType**：0/1 只登记图像结果、立即返回 TRUE；2（或其他值）才计算。计算成功后，若开启自动拷贝，按第 10 节的表拷贝并存盘。
7. **扩展槽**：拍照轴位和 Mark 按 ex 槽缓存，对位前用 SetAlignExProductIndex 选槽装载。未启用扩展时槽固定为 0。
8. **折弯精度判定**按第 12 节的三种模式原样实现。
9. **产品切换**用当前产品序号同时作为标定序号；存盘目录 Jobs\NNN、JobCalibs\NNN，NNN = 序号+1，三位补零。
10. **十字基准**目标点为图像中心；焊接单相机时为左右或上下边缘中点。

## 疑点与缺陷
1. **ProductCopy 的虚拟对象模板复制失效**（L40860）：`GetRepoAlnVirtualObjectSearchTool(...)` 的返回值没有赋给 `pVirtualObjSearchTool`，它一直是 NULL，Set 立刻返回 FALSE。结果目标产品的虚拟模板在内存中被 Reset 掉后又被 Save 回磁盘，等于**清空**了目标产品的虚拟模板。
2. **CameraExposureSetting 没有超时**（8 s 那段已注释）。曝光线程在 `eNoSearchCameraExposure` 分支不 SetEvent（L39923），传入这个类型就会一直等，直到停止或掉线。此外 `m_bStopNow` 退出时返回 FALSE，但错误码仍是 eOK。
3. **SnapSearchImage 掉线分支下标错**（L36118）：`vbOnline` 的长度是 nPosNum，却用 `vbOnline[vnPosIndex[i]]` 取值，会越界或取错元素。
4. **ImageProcess 的边界检查**（L34929）用了 `nIndex > size()`，应为 `>=`。重入标志 `m_vbImageProcessFinished` 不加锁。SnapSearchImage 的日志里按 pos 下标读这个数组，而 ImageProcess 按相机下标写，两边口径不一致。
5. **ExecuteCopyCalibrateData** 在目标对象相机分离且 nType 不是 1/2 时，nSrc 和 nEnd 未初始化（L37521–37535）。
6. **ExecuteCalibrateTarget** 在 PosNum<2 时 `bCalibSucceed` 为空，`.at(0)` 会抛异常。另外 `m_bGetAutoCalibrateBaseAxisSucceed` 成功后从不复位（L37008、L37125 两处复位已注释），换产品后还能沿用旧的基准轴。
7. **SetTargetCamPlatformPos(vec, nCamPos)**（L37937）的条件写反了：只有 nCamPos > size 时才继续执行。
8. **GetAlignPlatformMovementResults** 不论平台类型，一律强转为 `CPlatformXYDAxisPos`（L39394）。它返回的是成员地址，多线程下会被覆盖。AlignTool 为空时还 `return FALSE` 充当指针。
9. **SaveCalibratedInfoToCurProduct 和 ExecuteCalibTargetSearch** 把产品序号当作标定序号用（L39526、L44140）。这默认两者永远一一对应，但 SetCurCalibDataIndex 允许两者不一致。
10. **SetCurCalibDataAndProductIndex**：标定序号等于目标值时直接返回 TRUE（L40583），即使产品序号不同也不切换产品。
11. **GetAlnInspectSearchResult(s)** 从 pat=INSPECTCANDIDATENUM（5）开始扫，这个下标本身越界，靠函数内的边界检查返回 NULL。单数版只取一个候选，复数版累加全部候选，两者口径不一致。
12. **ExecuteAlnCalibTargetAutoSearch** 成功路径固定 `Sleep(1000)`，会拖慢 FCBP 搜索。SinglePatternMultiMark 和 4 点模式在 move 循环里把同一模板搜了两次。
13. 错误码 6004 `eCalibExecuteFailed` 的英文描述误写为 “Platform Move Is Over Flow”（VisionAlignErrCode.h:353）。
14. **PostMessageUpdateAlignerWarningInfo** 判断的是 `m_pMainRunWnd` 是否为空，实际却向 `m_pOperatingInfoShowWnd` 发消息（L38940–38944），后者可能为空。
15. **SwitchTo*SearchShutter** 不检查 `GetPosCameraIndex` 是否返回 −1，就直接 `m_vpCamera[idx]`。CalibTarget 曝光线程总是取候选 0。
16. **仓库 Init/Save 的线程句柄**放在长度为 MAXPOSNUM(10) 的栈数组里，模板组数超过 10 时会溢出。Init 超时后 TerminateThread 可能泄漏资源。
17. **ProductCopy** 没有判空就写 `pDstProduct->…Inited` 和 `pDstCalib->…`。`ProductNew` 是空实现，却返回 TRUE。
