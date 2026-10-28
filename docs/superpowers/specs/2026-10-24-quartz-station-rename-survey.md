# 工位改名影响面摸底（P2-a5，设计 2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-5；10-24 19:07 只读核查，路径相对 src）

结论：没有现成的工位改名函数。设计 P2a-5（docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md:40-42/49/69-70）已列迁移项，装配工位建好后锁名。

## 一、按存放位置
- 流程文件：Station.h:49 / Solution.cpp:180（读入查重区分大小写）stations[].name；
  TriggerStationTool.cpp:21/48、Solution.cpp:738-780 触发工位节点参数 target（不是连线键 → 流程与每份配方里都有）；
  Solution.cpp:870-877 alignUserOf、AlignConfig.cpp:167 align.workstations[].positions[].station；
  AssemblyDef.cpp:335/360、AsmTrunk.h:103、AsmSlots.h:41、Station.cpp:49-53 装配段 positions[].station、extra.assemblyOwner / assemblyRecordOwner；
  AsmTrunk.cpp:382、AsmSlots.cpp:152（推导「装配工位名·位置名」），查找 PrecisionWiring.cpp:137、TemplateEntries.cpp:179、AsmAutoTune.cpp:25-26；
  Station.cpp:174、CalibWizardLogic.cpp:40 calibration 路径 <工位>.calib.json（文件名，改名后照用；下次标定写新名）；
  StationDef.strExecutor、LinkAssembler.cpp:192/419、SlaveAgent.cpp:37/128 主从按工位名路由（LinkMessage.cpp:264）；
  comm / io / link / acquisition / motion 段不含工位名。
- 配方文件：RecipeDoc.cpp:37/183/516 params["工位/节点"]（先例 StationEdit.cpp:129-167 purgeStationKeys）；
  RecipeManager.cpp:304-395 参数值里的资产路径 <前缀>/<工位>/…（含 JSON 串里的），relocate + walk 递归改写可照搬；
  RecipeDoc.cpp:274 配方 assetDir（每个前缀下各有 <工位>/）。
- 界面布局文件 <stem>.recipe.layout.json：LayoutSet.cpp:63、UiCatalog.cpp:24-27/253-261/367、UiDoc.cpp:590-623 控件 mapProps.station；旧格式 ScreenLayout.cpp:78 config.station。
- 全局设置（注册表）：main.cpp:2827 AppSettings::setScreenLayoutJson（内建方案的全局布局 JSON，含 station）。
- 盘上资产目录：NodeSetupController.cpp:160/838/846、TemplateBundle.cpp:195、PrecisionWiring.cpp:280（原名）<recipes>/<前缀>/<工位>/：模板、precision.json、金样；
  TemplateCandidate.cpp:126 templateFileSafe、TemplateVersions.cpp:59/139-142/183 safeSegment 版本库 <前缀>/<净化名>/versions/*.json，清单 entry =「工位/节点…」（TemplateEntries.cpp:127）与 files[].path；
  装配工位 AssemblyAssembler.cpp:88-90、AsmMachineWiring.cpp:135、main.cpp:2208 recipes/assembly/<asmSafeDirName>/。
- 整机 config/storage.json：StorageConfig.cpp:170-196/242、main.cpp:1208/1228/1233（persist.config / applyConfig）、StorageSettingsDialog.cpp:157-471 stations.<工位> 存图覆盖；内存一份；所有方案共用。
- 历史：RecordStore.cpp:253-259 SQLite runs.station；PersistPolicy.cpp:34/63 存图目录；RecentImages.h:24；审计。
- 只在内存：HistoryStore.cpp:81、SpcStore.cpp:27、DataVizModel.h:61、RailBar.h:75-85、RunWindow.h:735、PrecisionPageController.h:138、FlowEditController.h:566、PersistService 在途计数、SlaveAgent 流程版本表、LineResultHub、SolutionInterface.cpp:239（重装 + reloadStations 重建；SPC / 历史断两段）。
- 对外约定：CommPluginModel.cpp:797、TcpTextProtocol.h:253、SendResultParams.cpp:54（{station}）、HostCore.cpp:514-539。

## 二、必须迁移
1. StationDef.strName；别的工位触发 target（内存 + 同流程全部配方）；align positions[].station。
2. 同流程其它配方：键 旧名/节点 → 新名/节点；值里的资产路径与 target；逐份写盘 + 审计（purgeStationKeys + RecipeManager walk）。
3. 资产目录：各配方前缀下 <旧名>（原名与净化名可能两个目录）搬新名；版本清单 entry / files[].path 改写。不搬则版本历史断、新训练写新目录。
4. 同流程每份配方的 .layout.json 与全局布局 JSON 的 station。
5. storage.json stationOverrides：改盘 + persist.applyConfig。
6. 组合根照 StationEdit removeStationFromLine（产线闸 → 装配空闲 → 改方案 → 改兄弟配方 → 审计 → 重装 → reloadStations(新名)）；入口 SetupStationList.h:40-43 → RunWindow.cpp:172/946/1043 → RunWindow.h:139 StationEditUiHooks → main.cpp:2615-2647。

## 三、可以不动
数据库 runs.station、已存图目录、审计、告警、最近图片（历史按旧名）。

## 四、待定
- 改名预检误拒：触发问题身份键（Solution.cpp:742-780）、绑定问题文案（889-891）、开放项身份键（SolutionInterface.cpp:334）含工位名——改前那份要按旧名→新名映射再比。
- 名字校验不一致：'/' 只在界面拦（NewSolution.cpp:74），addStation 不拦；查重区分大小写（Solution.cpp:180/901），Windows 目录不分；净化后撞名；只改大小写时搬目录要两步。
- 装配工位与位置 / 记录工位：推导名 + 锁名 → 建议拒；对位导入 WS0-位置N 重导会按旧规则生成。
- 从机执行的工位：拒，还是跨机改名？
- storage.json 整机一份：别的方案同名工位会被带走。
- 对外约定变了：只提示还是留别名？
- 编辑器未应用草稿 / 预览态 / 弹出窗口：先拒还是换键？
- 节点改名先例只提醒不替改（裁定 B2）；工位改名要真改兄弟配方，取向不同需拍板。
