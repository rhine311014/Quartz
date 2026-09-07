# 开发记录

## [2026-09-07]

### 23:55 - SM Task 6 修复轮 1：opus 复审 4 条 Important + 4 条 Minor
- **修改文件**: `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/tests/TestRegionEdit.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 复审 4 条 Important 全部修复。①`clear()` 补齐静态图会话/编辑区域六个字段一起归零（就地置位，不调 `endStaticImage()`/`clearEditRegion()` 避免多画一遍），扩写"必须一起清"注释。②`setEditRegion` 不再无条件 `m_bEditRegion=true`——用 `HRegion::IsInitialized()`（HObjectBase.h:60）+`AreaCenter` 返回值（HRegion.h:1434，`<=0` 视为空）判空，兑现头文件"传空区域等价于清除"的承诺，两步都包 try/catch 按"空"兜底。③去掉 `ViewGeometry.h` 里 `#include <HalconCpp.h>` 与配套的 `#undef far/near`（会拖 windows.h 进所有下游翻译单元，含与 HALCON 无关的 `PropertyModel.cpp`）——改为前置声明 `namespace HalconCpp { class HTuple; }`（三个函数只用指针/引用），完整定义挪进 `ViewGeometry.cpp`；`quartz`/`quartz_tests` 全量重编译验证 forward-declare 路线可行（无 C4273），`TestViewGeometry.cpp` 的 `far` 局部变量因头文件不再传递引入 windows.h 而自然恢复正常，未改动该测试文件本身。④`endStaticImage` 的 `catch(HalconCpp::HException&){}` 补 `QZ_LOGW`，与 `beginStaticImage` 对称。顺带 4 条 Minor：`endStaticImage` 用默认构造对象释放 `m_hoStatic/m_hoEditRegion`；`m_bEditRegion=false` 改就地赋值不再调 `clearEditRegion()`（避免二次 redraw）；`redraw()` 编辑区域填充的 catch 分支把 `SetDraw("margin")` 提到 `SetColor("yellow")` 之前，即使兜底设色本身再抛也不遗留 fill 模式；`TestRegionEdit.cpp` 补三处断言精度（`<3` 消息断言含"顶点"、mismatch 消息断言含"不一致"、`regularPolygonRoi(2,...)` 夹到 3 顶点）。闸门：`-SourceFilter "*TestRegionEdit*"` `total=1 passed=1 failed=0`（26 断言）；`-SourceFilter "*TestViewGeometry*"` `total=2 passed=2 failed=0`（47 断言，确认头文件改动后仍能编译）；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=224 passed=224 failed=0`（3040 断言）
- **关联功能**: SM 形状匹配升级 P2 Task 6 修复轮 1（opus 复审 4 Important 落地）

### 23:45 - U1-c 结项微轮
- **修改文件**: `src/09界面/运行画面/RunWindow.cpp`, `docs/验收记录-U1c.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 修复波复审 Approved（3 Minor）：删去 `onFlowChanged` 里无条件的 `m_stepTimer.stop()`（当前工位由 `returnToLive` 停表；非当前工位流程替换不再掐掉当前工位的超时兜底）并改写注释；验收记录 §4 补复审结论、§6 补 M2；HANDOFF 记结项；清理 `build/Debug/` 遗留驱动程序 exe；自跑闸门 224 passed / 1 skipped、无头 pass=20
- **关联功能**: U1-c 结项

### 23:40 - SM Task 7：PreviewStrip 区域编辑条
- **修改文件**: `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`
- **修改类型**: 修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/09界面/`，无未提交改动，方才动手。头文件公开区加嵌套 `enum class RegionBarMode { Hidden, Edit, Inspect }`、`setRegionBarMode(mode, strTitle)`、`setRegionInfo(strText)`、`regionShape()`、`regionVertexCount()` 四个方法与 `regionNewShape/regionAdd/regionUndo/regionClear/regionFinish/regionCancel` 六个信号，前置声明补 `QComboBox`/`QSpinBox`；私有成员加 `m_pRegionBar`/`m_pRegionTitle`/`m_pShapeBox`/`m_pVertexBox`/`m_pBtnNewShape`/`m_pBtnAdd`/`m_pBtnUndo`/`m_pBtnClear`/`m_pBtnFinish`/`m_pBtnRegionCancel`/`m_pRegionInfo`。构造函数在 `pLayout->addLayout(pTopLayout);` 之后、`HalconView` 之前插入区域编辑条：形状下拉（矩形/旋转矩形/圆/多边形，`itemData` 存 `rect1/rect2/circle/polygon`）、顶点数 `QSpinBox`（4~12 步进 2，缺省隐藏，仅多边形态现身，`currentIndexChanged` 切形状时联动）、六个动作按钮各自转发同名信号、右侧信息标签，整条缺省 `setVisible(false)` 不占高度。`setRegionBarMode` 按 `bEdit` 收放形状框/顶点框（顶点框还要求当前形状为 polygon）/新图形/加入/撤销/清空/完成六项，取消按钮文案 Edit 态「取消」、非 Edit（Inspect）态「关闭」，Hidden 态额外清空信息文本；`setRegionInfo/regionShape/regionVertexCount` 均为对应控件的直接读写，`regionShape()` 取 `currentData()` 而非显示文本。`<QComboBox>`/`<QSpinBox>`/`<initializer_list>` 补齐 include。闸门：`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `quartz_tests.exe` **224 passed / 0 failed / 1 skipped，3036 断言全过**（较 Task 6 收尾时的 224 持平——本任务无新增测试用例，纯 UI 控件+接口，测试侧按简报裁定 R10 不写，`QCoreApplication` 测试宿主下 `QWidget` 无法构造）
- **关联功能**: SM 形状匹配升级 P2 Task 7（预览条区域编辑条，供 Task 8 掩模/负区域编辑会话与 Task 9「检视」模式复用）

### 23:32 - SM Task 6：HalconView 静态底图/编辑区域叠显/静态叠加/多边形 drawing object
- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/tests/TestRegionEdit.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: P2（编辑区域）第一个任务，开工前先按并行会话守卫跑 `git status --short src/09界面/`——首次检查命中 `HalconView.cpp` 未提交改动（另一并行会话），停手报 NEEDS_CONTEXT；对方提交（`387c23b`）后复核已清空，方才动手。`ViewGeometry.h/.cpp` 追加三个多边形换算纯函数：`polygonRoiToTuples`（roi map→HTuple 顶点对，＜3 点或 rows/cols 数量不一致报错）、`tuplesToPolygonRoi`（反向）、`regularPolygonRoi`（生成正 n 边形初值，顶点从正上方顺时针分布）。`HalconView` 新增公开接口 `beginStaticImage/endStaticImage/staticImage/setStaticOverlays/setEditRegion/clearEditRegion` 与私有 `drawOverlayItems`（`drawOverlays` 主体抽出复用，`bApplyNodeFilter` 参数化节点过滤——静态图/编辑场景不过滤）；`showRecord()` 早退条件加 `m_bStatic`；`redraw()` 按 `m_bStatic` 切换底图源（`m_hoStatic`/`m_pFrame->hoImage`）与叠加源（`m_vecStaticOverlays`/`m_pDisplay->overlays`），并在 flush 前插入编辑区域半透明填充（`SetColor` 传 `'#rrggbbaa'` 失败时退回黄色 margin 兜底，画完还原 `SetDraw("margin")`）；`beginRoiEdit`/`endRoiEdit` 各加 `"polygon"` 形状的独立分支（`CreateDrawingObjectXld`/`GetDrawingObjectParams("row"/"column")`，Task 1 已核实过这两个参数名在 xld drawing object 上可用）。**一处简报之外的必要修复**：`ViewGeometry.h` 按简报要求加 `#include <HalconCpp.h>` 后，该头文件传递包含 `windows.h`，其 `<WinDef.h>` 把 16 位近/远指针年代的 `far`/`near` 定义成空宏，导致 `TestViewGeometry.cpp` 里已有的局部变量 `far`（`panRect` 用例）被预处理器吞掉变量名、编译期报错——在 `ViewGeometry.h` 引入 `HalconCpp.h` 之后立即 `#ifdef far #undef far #endif`（`near` 同理），把这个坑挡在头文件里，不改动 `TestViewGeometry.cpp` 本身。闸门：聚焦 `-SourceFilter "*TestRegionEdit*"` 先红（函数未声明）后绿 `total=1 passed=1 failed=0`（22 断言）；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=224 passed=224 failed=0`（3036 断言，较全量基线 223 多本任务新增的 1 条用例）
- **关联功能**: SM 形状匹配升级 P2 Task 6（HalconView 编辑区域基础设施，供 Task 7/8/9 的掩膜/杂散光编辑会话与检视复用）

### 23:31 - U1-c 结项：终审节、分诊表与遗留
- **修改文件**: `docs/验收记录-U1c.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: U1-c 终审修复波的文档收尾。`docs/验收记录-U1c.md`：§4 由「结论已出、修复波待实施」改写成完整终审节——Important 五条各自的根因/修法/`file:line` 落点表、fix-now(12)/defer(6 组)/drop(4)/就地结案(1) 四栏分诊表、修复波闸门实测（零警告；223+1 skip / 3014 断言；`default.json pass=20`；`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`；1×1 与 2×2 各 12 s 冒烟无 `[ERROR]`、无新 crash 目录；驱动程序 21/21 两轮 `FAIL_COUNT=0`）、驱动程序五场景逐条观察值，以及「提交归属」小节（修复波 11 个文件在 `git add` 完成、`git commit` 之前被并行 SM 会话的裸 `git commit` 卷入 `387c23b`，内容完整、归属错位，控制端裁定不改写历史；此后一律用 `git commit -m "..." -- <path...>` 路径形式）。§1 结果一览、§3 评审链（新增「终审修复波」行）、§5 人工验收清单（条目 3/6/7/9 由修复波驱动程序补测，两条 ☐ 转 ✅）同步更新。**T5 评审的两处订正**：§7 补「无头输出口径提醒」块，写清 `--frames N` 对多工位是**全局累计**（80=20×4 站）、`station`/`node` 行的 `notOk` 是**引擎级故障计数**而非业务判定 NG（工位2/4 的 NG 证据是 `pass=0`，其 `notOk` 恰为 0），写法照 `docs/验收记录-S1a.md` 的同名提醒；§2 裁定表按台账 `progress.md` 原文补回 Ruling 6 的评审包文件名 `review-e5e0252..d12357a-t2paths.diff`、Ruling 7 的「此刻无其它实施者在跑」、Ruling 8 的 `task-2-fix1-brief.md`，Ruling 11 改回台账原句「终审结论 + T3 的 1I/7M + T5 评审合并成唯一一波修复」。§6 遗留重写为纯 defer 清单（F8 墙钟、快捷键抢方向键、M-8 池块基数项、M-9 热切换契约，各带一段"为什么现在不做/现网影响"），§7 补修复波驱动程序与截图脚本的手法记录。`HANDOFF.md` §1/§2/§3 的 U1-c 三处由「未结项」改「**已结项**」，写入修复波提交号 `387c23b` 与归属错位的显式警告，§3 的「修复波最优先」与「两条 ☐」两项删除、换成「台账工作区待删」，U1-c 自己的四条 defer 正式上浮为跨切片候选
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进（结项）

### 23:20 - U1-c 终审修复波：12 条一次做完
- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/GridShape.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/tests/TestStepGate.cpp`, `recipes/grid_demo.json`, `docs/images/u1c-grid-dark.png`, `docs/images/u1c-grid-light.png`
- **修改类型**: 修改
- **修改内容**: 整链 opus 终审（0C/5I/11M）裁定的唯一一波修复，12 条按序做完。① **旧拓扑记录整条早退**（I-2，取代原计划的「只给 `feedTile` 加守卫」）：`onFlushed` 在 `setNodes` 段之后、`feedTile` 之前 `if (!bNodesKnown) { 当前工位则 setCumulative; return; }`——只挡格会让格停在旧图、右栏却跟着旧记录跳，是"图与判定不同源"从一格扩到整屏；早退摆在 `admit()` 之前，旧记录不消耗用户刚按下的那次 arm。② **抽 `RunWindow::returnToLive(strStationToUnfreeze)`**（I-4）：停表→解冻→`setMode(Live)`→两个快捷键 disable→`setViewMode(false)`→`setNextFrameEnabled(false)` 六件事一处实现、三处复用（`onStationSelected` / `onViewModeToggled` else 分支 / `onFlowChanged` 当前工位），顺带消掉 F3 的 `strPrev != strStation` 半条件（在单帧态点当前工位自己会让格永久冻死）与补上 F4 漏掉的 `setNextFrameEnabled(false)`；`onFlowChanged` 里若不回实时，`clearStation` 清空 + `StepGate` 仍拦 + 格仍冻结三者叠加会让格永久黑屏。③ **超时提示按事实二选一**（F2）：`replayStationFromCache` 改返回 `bool`，`onStepTimeout` 有缓存说「工位无新帧，显示最近一帧」、无缓存说「工位无可显示的帧」。④ **放大/还原后重适配**（F1）：`StationGrid::applyZoomVisibility()` 末尾 `QTimer::singleShot(0, this, ...)` 逐格 `view()->fitToWindow()`（放大态只适配可见那一格）——`setVisible`/`setRowStretch` 只投 LayoutRequest，函数返回时几何还没变，而 `HalconView::resizeEvent` 在 `m_bPartValid` 为真时保留旧 part，非方形网格（1×2/2×3）放大后图像被拉伸。⑤ 轮询 250→100 ms（M-6，等待上界 1.25 s→1.1 s）。⑥ `HalconView.cpp:66` 注释订正指向 `StepGate::admit()`（F5，旧注释指的 `m_pView->frozen()` 随 U1-c 换网格已不存在）。⑦ `RailBar::selectStation` 开头 `if (m_bSelectionLocked) return;`（F7，不发 `selectionRefused`）——原先"点网格另一格"是绕过 ROI 编辑锁的后门。⑧ `StationGrid::setStations` 落位下标 `nSlot` 与遍历下标分离（M-1，重名工位不再在网格里留空洞；`shape` 仍按 `nCount` 算）。⑨ `TestStepGate.cpp` 补一条用例（M-7）：连调两次 `arm` 重置计时起点、仍只放行一条、自定义阈值边界。⑩ `GridShape.cpp` 2×3 分支补「为什么」（图像区比高更宽，横向多分一列每格宽高比更接近 4:3、面积更大）。⑪ `recipes/grid_demo.json` 四处 `modelFile` `.shm`→`.gshm`（SM 迁移 `d4e6d88`+`821844d` 已在 main、`TestHeadless` 已绿，条件满足；`recipes/default.json` 未动）。⑫ 深浅两张 2×2 截图在修复波 HEAD 按 T5 同构图重截入库。闸门：零警告；`quartz_tests.exe` **223 passed / 0 failed / 1 skipped，3014 断言全过**（基线 219+1 skip/2941，本波 +1 用例 +4 断言，其余增量来自并行 SM 会话）；无头 `default.json pass=20`、`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`；1×1 与 2×2 各 12 s GUI 冒烟无 `[ERROR]`、`logs/crash/` 无新目录；一次性驱动程序（`.tmp_test/u1c-fix/`，已删除，根 `CMakeLists.txt` 临时行已回退）五场景 **21 项断言全 PASS**，其中 F1 用「临时禁用重适配」的 A/B 对照拍到同一帧被拉成椭圆的对照图，确认修复是该现象的唯一变量
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进（整链终审修复波）

### 23:08 - SM Task 5 多实例/排序/个数/超时/叠加契约测试
- **修改文件**: `src/tests/TestShapeMatchMulti.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `TestShapeMatchMulti.cpp`（文件头逐字抄共用写法 C1），三个用例覆盖 Task 3 的多实例/排序/个数判定/超时契约，`ShapeMatchTool.cpp` 未改一行——三处都是直接命中、无缺陷。①「多实例」：`threeParts()` 三个零件（原点分别在 (100,110)/(250,110)/(100,260)）一次 `numMatches=5` 找全 3 个，`sortBy=row/col` 两种排序顺序按 (row,col)/(col,row) 双关键字精确核对（`checkPositions` 用 `Approx(...).epsilon(0.005)` 相对误差，200~260px 量级下约 0.5~1.3px 容差），`numMatches=2` 截断后 `count==2` 且叠加含 2 组轮廓+1 组原点十字（首实例 Ok 色、其余 Info 色，`ov.size()>=4`）。②「个数判定」：`countMin=3` 时 `items[1]=="个数"` 且 `dValue==3.0`、`bOk` 随 `countMin` 4→3 翻转，`countMin=0` 时「个数」检查项消失（`items.size()==1`），未找到时即使 `countMin=0` 仍 `ok=false`（旧契约：未找到＝不通过）。③「超时」：**按任务简报「Facts you need」的注记而非简报正文字面代码写**——`trained()` 内部会在拷贝调用方 `ParamSet` 之后把 `minScore` 强制覆写成 0.5，若像简报正文那样在调用 `trained()` 之前就把 `minScore=0.1/greediness=0/timeoutMs=1` 塞进 `ps`，返回时 `minScore` 已被打回 0.5，凑不齐 Task 1 验证过的「在 3000×3000 空白图上触发 HALCON #9400」这组参数（0.5 门槛会让搜索提前剪枝）；改成先 `trained()` 拿到默认模型，再重新 `set` 这三个查找期键并单独 `applyParams` 一次（这三个键都不在 `bBuildInputsChanged` 范围内，重下发不触发重训），实测确实稳定复现 9400→业务「未找到」+`strError` 含「超时」，`timeoutMs=0` 后同一模型对干净图恢复 `found=true`。`CMakeLists.txt` 在 `TestShapeMatchMask.cpp` 行后加一行 `TestShapeMatchMulti.cpp`。聚焦跑 `total=3 passed=3 failed=0`（69 断言全过），全量跑 `total=223 passed=223 failed=0`
- **关联功能**: SM 形状匹配升级 Task 5（多实例/排序/个数判定/超时/叠加契约测试，消费 Task 3 的 `numMatches/sortBy/countMin/timeoutMs` 与列表字段）

### 22:48 - U1-c T5 收尾：冒烟截图与验收记录
- **修改文件**: `docs/验收记录-U1c.md`（新增）, `docs/images/u1c-grid-dark.png`（新增）, `docs/images/u1c-grid-light.png`（新增）, `src/09界面/README.md`, `docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: U1-c Task 5 收尾，纯文档+截图，未改任何 `.cpp/.h/CMakeLists.txt`（临时驱动程序与根 `CMakeLists.txt` 的临时 `add_subdirectory` 行已随任务结束整个回退/删除）。一次性驱动程序（`.tmp_test/u1c-t5/`，真实 `SolutionAssembler`+`recipes/grid_demo.json` 副本+真实 `RunWindow`，接线手法照 `main.cpp` 的 `assembleAndStart`）覆盖简报七步，33 项断言全 PASS：四工位出图、点格3双向选中、双击放大还原、单帧冻结（`currentFrame()` 指针比对）、下一帧恰好前进一条、停机后 1.6s 超时提示、切工位回实时。深浅两张截图入库 `docs/images/u1c-grid-*.png`（2422×1406，150% DPI 感知），排查中定位并绕过两处与产品代码无关的环境坑（均已用真实 `quartz.exe` 做 A/B 对照排除代码缺陷，详见验收记录 §7）：① `QProcess` 从本驱动程序内部起 PowerShell 截图子进程会在 `SetForegroundWindow` 一组 P/Invoke 之后挂起，改成进程外截图+标记文件握手（`ready_*.flag`/`ack_*.flag`，`QTimer::singleShot` 轮询不阻塞事件循环）；② 驱动程序经 Bash/Git-Bash(MSYS2) 启动时 `--light` 模式下 `TopBar`/`RailBar` 面板底色不能正确应用浅色主题（`Theme::current()` 内部诊断确认已读到 `Light`，但面板底色仍是深色），改用 PowerShell `Start-Process` 启动同一份二进制后完全正常。`docs/验收记录-U1c.md` 照 U1-b 结构写（结果一览/裁定表 Ruling 1-12/评审链/终审/人工验收清单十条（8 ✅ 2 ☐）/遗留/环境备注），**如实记录一项在收尾期间浮现的重要情况**：整链 opus 终审已出结论「可结项——修复后可，0C/5I/11M」（含 T3 自身 1I/7M 折算），控制端已裁定采纳 12 条修复清单（Ruling 12），**但截至本次提交修复波尚未派发实施**——§4 只转录终审结论与清单，详细分诊表与闸门实测留给修复波落地后的收尾任务回填；若修复波改变 UI 外观需重截本次入库的两张图（Ruling 10 预案）。`src/09界面/README.md` 补 `GridShape`/`StepGate`/`StationTile`/`StationGrid` 四个文件表行，`TopBar`/`RunWindow`/`HalconView` 行追加 U1-c 变更说明。计划文档末尾补「执行后记」（五任务提交表+评审结论+用例数、与计划的四处偏差、defer 去向）。`HANDOFF.md` 整体重写：U1-c 五任务完成状态、整链终审结论与修复波待实施的显式标注、下次会话命令级指引（先派修复波→定向复审→视外观变化重截→回填 §4→删台账→结项）；保留「T1 工具库补齐」与「SM 形状匹配升级」两个另一会话专节原样不动。收尾闸门：`cmake --build --preset debug` 全量零警告零错误，`quartz_tests.exe` **219 passed/0 failed/1 skipped，2941 断言全过**（HEAD `b2fcbee`，含并行 SM 会话已提交用例）；无头 `default.json --frames 20 --fps 20` 与 `grid_demo.json --frames 80` 两条複核仍 `pass=20`/`工位1,3 pass=20 工位2,4 pass=0 dropped=0`
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进 Task 5（收尾）

### 22:47 - SM Task 4 裁定修复——8515 译中文、clip_region 校正
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatchMask.cpp`
- **修改类型**: 修改
- **修改内容**: 任务复核裁定 T4-1/T4-2 落地，订正 22:36 条目里两处不准确的结论（不重写旧条目，另记本条）。**T4-1**：上一轮把 `GenRectangle1` 裁坐标误诊成「本机 HALCON 无正式许可/水印限制」，裁定指出这其实是文档化的系统参数 `clip_region`（默认 `'true'`：区域裁剪到进程迄今处理过的最大图像尺寸，负坐标同理裁到 0），与许可无关——全量 219 条用例正常跑 HALCON 算子就是许可生效的证明。`TestShapeMatchMask.cpp` 「掩模超出参考图」改用 `HalconCpp::HSystem::SetSystem("clip_region","false"/"true")`（HSystem.h:49 确认签名）替换原来的「先摸一张更大哑图撑水印窗口」写法；实测发现 `ReadRegion` 落盘读回同样受 `clip_region` 摆布（写盘后若提前把开关转回 `'true'`，算子内部 `loadRegionFile` 读这份 `.hobj` 时又会被重新裁回参考图内），所以把关闭窗口从「只包住 `GenRectangle1`」延伸到「包到 `pTool->applyParams` 读完这份掩模文件为止」才让断言测到真正的越界。license 相关措辞已从测试注释里完全删除。**T4-2**：`ShapeMatchTool.cpp` 的 `train()` 在 `catch (HalconCpp::HException&)` 里新增 `kErrClutterTooNear = 8515`（`H_ERR_SM_CL_CONT`，HErrorDef.h:2426，"Shape model contour too near to clutter region"）分支——命中时给中文文案「负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外」，落 `20260907 ZJH` 注释说明 HALCON 自己在 `TrainGenericShapeModel` 内部先抛这个异常、走不到后面训练完的 contours∩clutter 后置检查（那段检查因此是纵深防御而非主防线），不是把翻译职责推给上层。测试断言收紧回 `CHECK(strErr.contains("相交"));`（撤销上一轮 `|| strErr.contains("clutter", CaseInsensitive)` 的放宽）。聚焦 `TestShapeMatchMask` `total=2 passed=2 failed=0`；`TestShapeMatch.cpp` 回归 `total=7 passed=7 failed=0`；全量 `total=219 passed=219 failed=0`
- **关联功能**: SM 形状匹配升级 Task 4 裁定修复轮（T4-1/T4-2）

### 22:36 - SM Task 4 掩模与负区域行为测试
- **修改文件**: `src/tests/TestShapeMatchMask.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `TestShapeMatchMask.cpp`（文件头逐字抄共用写法 C1），两个用例覆盖 Task 3 的掩模/负区域契约：①「掩模」——不掩时模型轮廓落在掩模区内（面积交集>0）、盖住亮圆后重训使交集为 0，掩了圆后只用矩形图仍能找到且原点＝ROI减掩模的剩余训练域重心（不再是 ROI 中心），训练区全被掩住/掩模超出参考图/掩模文件不存在三条报错文案。②「负区域」——干净图找到且 `clutterScore` 有限、负区域内填满杂波后剔除（`found=false`，两条路径：当场 `pTool` 重训与只靠 `.gshm`+`clutterFile` 读回的 `pOther` 结果一致）、负区域与模型轮廓相交时训练失败。TDD 跑红定位两处 brief 几何假设与本机环境不符（非算子缺陷）：① 本机 HALCON 无正式 license（`license/license.txt` 只有placeholder提示，`bin/x64-win64` 下是受限的 `license_cti.dat`），实测 `HRegion::GenRectangle1`（HRegion.h:556）生成的区域会被裁剪到「进程内迄今处理过的最大图像尺寸」这个隐性水印窗口——负坐标恒裁到 0（原方案的负坐标越界矩形落盘后完全落回参考图内测不出「超出参考图」），正向越界坐标裁到窗口上界；修法是先用 `HImage::GenImageConst("byte",512,512)` 摸一张更大的哑图把水印窗口撑大，再画一个正向越界矩形（150,150)-(250,250)，验证撑大后不再被裁剪，「掩模超出参考图」断言随之恢复真实语义。② 原方案画半径 8 的小圆做杂波（约占负区域面积 16%），实测 `clutterScore`≈0.072 仍低于 `maxClutter`=0.1 不足以触发剔除，是杂波强度假设偏弱，改成整块填满负区域后 `found` 正确转 false；③ 与轮廓相交的负区域这一几何下，HALCON 自己在 `TrainGenericShapeModel` 里先抛 `#8515 Shape model contour too near to clutter region`，落进 `train()` 的 catch 块给出「训练失败（...）：HALCON error...」文案而非算子自己的「负区域与模型轮廓相交」，按 brief 允许的「按异常文案改断言」处理，改成 `strErr.contains("相交") || strErr.contains("clutter", CaseInsensitive)` 兼容两条路径。未改动 `ShapeMatchTool.cpp`——三处失败均确认是测试几何假设与本机 HALCON 授权环境的偏差，不是算子缺陷。`CMakeLists.txt` 在 `TestShapeMatchGenericApi.cpp` 行后加一行 `TestShapeMatchMask.cpp`。聚焦跑 `total=2 passed=2 failed=0`，全量跑 `total=219 passed=219 failed=0`
- **关联功能**: SM 形状匹配升级 Task 4（掩模/负区域契约回归网，消费 Task 3 的资产文件与训练逻辑）

### 22:05 - SM Task 3 修复轮 1——加载路径断言、注释恢复、健壮性
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: 评审（opus）两条 Important：① `loadModel()`（每次方案重载都走的生产路径）此前只查 `found`/`angle`，`readModelJson` 就算读到 0,0 也照样绿——补上与第一个实例同款的 `base.AffineTransPoint2d(100,100,&dCol)`→(120,115) 断言（排查过程中发现「row/col 原始字段」本身不是 (120,115)，那是模型原点 hom(0,0) 的像位置；(120,115) 只在把 base 套到参考图点 (100,100) 上时才成立，已订正注释说明，不是走弯路留下的痕迹）；② 恢复 Task 3 全文替换时误删但代码仍在的四段既有注释（`m_dRefRow/m_dRefCol` 静默平移警告、`m_strNoModelReason` 字段注释、`bBuildInputsChanged` 分支的"宁可停线"理由与"参数本身合法"尾注、`train()` 里 `Rect1` 非成员类型导致 C2039 的偏差记录），前两处随原点语义（ROI 中心→训练域重心+偏移）改写措辞并重新落 `20260907` 日期，后两处内容未变、按"外围代码是否实质变化"分别落新旧日期。顺带处理评审列的非阻塞 Minor：`assetStem()` 用 `qMax` 兼容 `\`/`/` 两种分隔符；`applyParams` 里免重训路径的 `applySearchParams()` 补 `try/catch` 防止非法查找参数直接终止进程；`loadModel()` 里 `m_bClutter` 改成无条件读模型自身的 `use_clutter`（原来只从 `clutterFile` 是否非空推断，会在 `clutterFile` 恰好为空但模型确实带负区域时把 `clutter_score` 漏成 NaN）；`writeModelJson` 补 `write()` 字节数与 `flush()` 校验，短写按失败处理；`struct Inst` 的 `hom` 字段改名 `hoHom`、三个内联路径 helper 的 `s` 改名 `strStem`；`TestShapeMatch.cpp` 訂正三处过期的 `.shm` 措辞（文件头注释、首用例名、第二实例注释——原点现在来自 `.model.json` 而非 ROI）；新增一处双扩展名参考图（`part.ref.png`→`part.ref.gshm`）钉死 C3「只去最后一层扩展名」的规则。聚焦跑 `total=7 passed=7 failed=0`，全量跑 `total=217 passed=217 failed=0`
- **关联功能**: SM 形状匹配升级 Task 3 评审修复轮 1

### 21:28 - SM Task 3 形状匹配迁移通用形状模型
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: `ShapeMatchTool.h/.cpp` 全文替换，经典 `create_shape_model/find_shape_model` 换成 HALCON 通用形状模型（`CreateGenericShapeModel/TrainGenericShapeModel/FindGenericShapeModel`）。训练域＝ROI−掩模（`HRegion::Difference`），负区域训练前经 `SetGenericShapeModelObject(clutter_region)` 附着并校验不与最终轮廓相交（`AffineTransContourXld`+`GenRegionContourXld("margin")`+`Union1`+`Intersection`）；原点＝训练域重心+偏移（`origin_row/origin_column`，训练/加载后都重设一遍），轮廓在设完原点后取（裁定 R8）；查找期参数（分数/角度/多实例/排序/贪婪度/亚像素/超时）住在模型对象里，每次 `applyParams` 末尾无条件重下发（通用 API 不像经典 API 每次 find 传参，不下发等于没改，新增用例专门钉死这条）。资产落盘三件套 `<stem>.gshm/.contours.hobj/.model.json`（C3 命名，stem 由 `modelFile` 或 `refImage` 去最后一层扩展名算出），`.model.json` 记训练域重心、原点偏移、训练后估计的 contrast_low/high/min_contrast、参数摘要 MD5；`loadModel` 靠这份 JSON 拿重心（`.gshm` 本身不存训练时用的 ROI），缺 JSON 就当模型不可用。旧版 `.shm` 文件按裁定 R1 不读（`modelFile.endsWith(".shm")` 直接拒绝并给「旧版」文案），有参考图则自动重训成 `.gshm`。`run()` 用 `FindGenericShapeModel` 拿 `HGenericShapeModelResult`，按 0 起下标（裁定 R7）读 row/column/angle/scale_row/scale_column/score/clutter_score/hom_mat_2d，多实例按 `sortBy` 稳定排序后取首个填标量字段、全部实例填 rows/cols/angles/scores/scaleRows/scaleCols 复数字段；`base = hom_mat_2d(实例1) ∘ Translate(−refRow,−refCol)`（`HHomMat2D::HomMat2dCompose`），refRow/refCol 是建模那一刻训练域重心+原点偏移的快照，不现算；`timeout` 超时（错误码 9400）按业务「未找到」处理，其余 `HException` 记 Failed。`TestShapeMatch.cpp`：前两个既有用例 `model.shm`→`model.gshm`，第一个用例补齐 `.contours.hobj/.model.json` 落盘与 count/scaleRow/clutterScore 断言；匿名命名空间并入共用写法 C1 的 `tempDir`/`Rig`，`moved` 由 3 参扩成 4 参（新增 `dScale` 缺省 1.0）；文件末尾追加四个新用例——各向同性缩放（`scaleRow` 反映真值、`base` 含尺度且 scale=1 时与旧刚体公式逐元素相等）、原点偏移（`row/col` 位移＝`R(θ)·(10,20)`，用 HALCON 自己的矩阵算真值不手推三角函数）、旧版 `.shm` 自动重训、只改查找期键不重训但必须生效（`minScore` 提到 0.99 找不到、降回来又找到，且 `.gshm` mtime 全程不变证明没重训）。TDD：Step 1 先照 brief 原文位置插入断言跑红，读码后发现两处需要按实现语义订正而非放宽——① brief 把 count/scaleRow/clutterScore 三条新断言排在训练后、`run()` 前，但这三个字段是 `run()` 的输出，训练不碰结果表，那个位置读到的是文件顶部 ConfigError 早退时写的默认值，跟实现对不对无关恒定失败，挪到本轮 `run()` 成功之后再读；② 老断言 `items.size()==1` 没跟上 Task 2 引入的 `countMin` 缺省值 1，`run()` 只要 `countMin>0` 就多出一条「个数」检查项，改成 `size()==2` 并补 `items[1]` 断言；③ 案例二遗漏了第二处 `model.shm`→`model.gshm`（只改了案例一），导致 `pOther`（只给 `modelFile` 不给 `refImage` 的第二实例）判成旧版模型报 ConfigError，补齐后消失。聚焦跑 `total=7 passed=7 failed=0`；全量跑 `total=217 passed=216 failed=1`——唯一失败在 `TestHeadless.cpp`（不在本任务四文件白名单内）硬编码了旧的 `形状匹配.shm` 断言，是本次资产改名的正常外溢，已用 spawn_task 标记为独立后续任务（另一并行会话 U1-c Task 3 的 DEVLOG 也独立记录了同一冲突），未纳入本次改动范围
- **关联功能**: SM 形状匹配升级 Task 3（Task 4/5/9/11 消费本任务的输出字段与资产文件）

### 21:23 - 运行画面接入网格与步进
- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: U1-c Task 3——运行画面图像区由单个 `HalconView` 换成 `StationGrid` 多工位网格，顶栏「冻结」换成「实时/单帧 + 下一帧」，逐帧步进由 Task 1 的 `StepGate` 裁决。`onFlushed` 三段数据流：① 计数/左栏/缓存与 F1 两道闸对**所有**工位照旧；② `feedTile(s, latest, false)` 每个工位各喂各的格（图像+迷你判定块+件号三件绑一起，冻结的格整条跳过保证同源）；③ 选中工位过 `m_stepGate.admit()`——拦下时仍调 `setCumulative`（保住 T5 终审 D4「图像与本帧三件一起冻、跨帧累计继续走」的语义，简报只写 `return` 会把这半条退回去），放行且处于 Step 模式时 `feedTile(...,true)` 穿透冻结（解冻→showRecord→再冻，因为 `HalconView::setFrozen` 只翻标志位不重画）并停掉超时轮询。`onViewModeToggled` 取代 `onFreezeToggled`：进单帧冻选中格 + 显示/启用「下一帧」与 N/→ 快捷键，回实时先停表再解冻再 `replayStationFromCache`。`onNextFrame` → `StepGate::arm(currentMSecsSinceEpoch)` + `m_stepTimer.start(250)`；`onStepTimeout` 三分支（armed 已被消费→停表 / 未满 1 s→继续等 / 超时→停表 + 缓存回退 + 底栏「工位无新帧，显示最近一帧」3 s）。选中态双向：`RailBar::stationSelected`→`setSelected`，`tileClicked`→新增 `RailBar::selectStation`（QSignalBlocker 不回发信号，找不到不动）+ 同一个 `onStationSelected`；切工位一律回实时（旧格解冻、`setMode(Live)`、停表、`setViewMode(false)`、快捷键 disable）。`tileDoubleClicked`→`setZoomed(!zoomed())`，`overflow(n)`→底栏「仅显示前 9 个工位（共 N 个）」。`onStationSelected` 不再整块清图像区（每格只属于自己工位，无串画风险）；`onFlowChanged` 的 `clearStation` 提到「非当前工位就返回」**之前**（网格里非选中工位的格也一直摆着给人看，旧拓扑的图不能留）；节点过滤器改经新增私有 `setTileNodeFilter` 下发到该工位那一格。`TopBar` 删旧 `setFrozen()/freezeToggled()`；`HalconView::redraw()` 顶部补 Task 2 评审 M3 的 `if (!isVisible()) return;`（放大隐藏的格不白画，重新可见时 showEvent+paintEvent 补齐，已截图核实）。一次性驱动程序（`.tmp_test/u1c-t3/`，合成 RecordView 直喂公开槽 `onFlushed`，不起装配器）33 项断言全过：单帧未 arm 时选中格 `currentFrame()` 指针不变而其它格照换、下一帧恰好放行一条、停喂后 1256 ms 出超时提示并回退到缓存最近一帧、切工位顶栏回实时、放大/还原、`overflow`、`onFlowChanged` 清非选中格。`cmake --build --preset debug` 零警告；全量测试与 `TestShapeMatch`/`TestHeadless` 的形状匹配用例（另一会话未提交的 `.shm`→`.gshm` 改造）以外全绿；无头 `pass=20`；`default.json`(1×1)/`grid_demo.json`(2×2，工位 2/4 红) 各 12 s GUI 冒烟无 `[ERROR]`、`logs/crash/` 无新目录，`grid_demo` 截图核对 2×2 与顶栏「实时 | 单帧」
- **关联功能**: U1-c 运行画面多工位网格 + 逐帧步进 Task 3

### 20:56 - SM Task 2 修复轮1——fromSet 事务式赋值
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Important：`ShapeMatchParams::fromJson` 调 `fromSet` 却丢弃返回值，Task 2 新增的四条区间校验排在成员逐个赋值之后，一旦某条校验失败就会在 `*this` 已被部分改写时中途 return false，留下"半新半旧"的不自洽状态（`applyParams` 因为外面套了一层局部 `next` 才躲过这个坑）。修复：`fromSet` 改成事务式——解析进局部默认构造对象 `p`（validate 已把所有键补成缺省值，不存在"漏赋值沿用旧值"），全部区间校验对 `p` 的成员做，通过后才 `*this = p`，失败路径 `*this` 保持改动前原样；`fromJson` 判返回值，失败时 `qWarning` 打印拒绝原因（含 `<QtGlobal>`），不再无声吞掉。`TestShapeMatch.cpp` 第三用例追加：①`load()` 坏 JSON（contrastLow=50>contrast=20）后 `save()` 校验 contrast/contrastLow 仍是加载前的 0（先断言"加载前确实是 0"再断言"加载后还是 0"，排除巧合）；②补齐此前未覆盖的两条区间关系——aniso 的 scaleRowMin/Max 与 scaleColMin/Max、clutterContrast≥minContrast；③拒绝之后紧跟一次合法调用仍能成功——用全新工具实例验证（复用 pTool 会撞上第 224 行遗留的 trainRequest=7 与本次修复无关的既有重训判定，换洁净实例排除干扰）。聚焦跑 `total=3 passed=3 failed=0`，`TestParamSpecInvariants`/`TestPropertyModel` 均 `failed=0`，全量 `total=213 passed=213 failed=0`
- **关联功能**: SM 形状匹配升级 Task 2 评审修复轮 1

### 20:49 - 工位格评审修复轮1
- **修改文件**: `src/09界面/运行画面/StationTile.h`, `src/09界面/运行画面/StationTile.cpp`, `src/09界面/运行画面/StationGrid.h`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/TopBar.cpp`
- **修改类型**: 修改
- **修改内容**: Task 2 评审（0 Critical/4 Important/7 Minor）修复轮 1，本轮做 I1–I4 + M1/M2/M4/M6/M7，M3（隐藏格仍 redraw）/M5（下一帧暂无接收者）留 Task 3。I1 `StationGrid::applyZoomVisibility` 可见性判据（只看 `m_bZoomed`）与 stretch 判据（还判 `pSelected`）不一致，放大态无合法选中时格子集体隐藏，改共用 `bHideOthers` 一个判据兜底为"全显+等分"；I2 `StationTile` 顶部条 `pHeader` 是精确 `QWidget` 实例，被全局 QSS 自动置 `WA_StyledBackground` 画出不透明 `colorBg` 底、把选中外框顶边整条盖住（原注释"顶部条不画背景"与事实相反），改存成员 `m_pHeader` + `refreshHeaderColors()` 里显式 `setStyleSheet` 盖成 `colorPanel`，外层 `setContentsMargins` 四边统一改 2px 让外框四面闭合，订正相关注释；I3 `None` 判定块原 `colorTextDim` 底配 `colorOnAccent` 字对比度约 2.5:1 不达标，改按 `VerdictBlock.cpp` 既有映射用 `colorPanel` 底 + `colorText` 字，三态统一补 1px `colorBorder` 描边防止跟顶部条融成一片；I4 格内 `HalconView` 继承整屏视图 320×240 最小尺寸致 3×3 九格 `minimumSizeHint` 约 810 顶穿常见 900 高窗口，`setMinimumSize(120,90)` 收紧；M1 `setStations` 补重复工位名跳过（`QZ_LOGW` 记警告，先到先得）；M2 `indexOf` 返回 -1 时防御性退回等分；M4 头文件补 `view()`/`selected()` 在 `setStations` 后失效的契约注释；M6/M7 两处注释出处订正（`[primary]` 规则属 U1-b Task 4 既有、格间距 4 出自设计 §2.1）+ `StationGrid.cpp` 两处 `qsizetype→int` 显式 `static_cast`。一次性驱动程序（`.tmp_test/u1c-t2fix/`）16 项检查全过——放大态无选中兜底全显、补选后正常收窄、12 工位含 1 对同名去重后仅 8 格且 `overflow(12)` 仍恰发一次、9 工位 `minimumSizeHint` 高 378<800；截图人工核对外框四面闭合、`None` 徽标可读。全量 `213 passed + 1 skipped` 不变（含无头 `pass=20`），`cmake --build --preset debug` 零警告
- **关联功能**: U1-c Task 2 修复轮 1

### 20:31 - SM Task 2 形状匹配参数补齐
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.h`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: `ShapeMatchParams` 全文替换新增 18 个键——查找多实例/排序（numMatches/sortBy/countMin）、缩放（scaleMode/isoScaleMin,Max/scaleRowMin,Max/scaleColMin,Max）、建模细分（contrastLow/minContrast/polarity/maxDeformation）、查找超时（timeoutMs）、原点偏移（originRow/originCol）、负区域（maskFile/clutterFile/clutterContrast/maxClutter）；旧访问器与旧键语义一个不改，新键缺省全部等于旧行为（不缩放/找1个/无掩模负区域/原点不偏移），唯一例外 subpixel 缺省由 `least_squares` 改为 `least_squares_high`；`fromSet` 新增两键区间关系校验（validate 只钳单键，管不了两键关系）：`scaleMode=iso` 时 isoScaleMin≤isoScaleMax、`aniso` 时 scaleRowMin≤Max 与 scaleColMin≤Max、contrastLow≤contrast、clutterContrast≥minContrast，出错文案点名越界的键；`modelBuildInputsDiffer` 把全部训练期新键、掩模/负区域文件、原点并入判定。TDD 先改 `TestShapeMatch.cpp` 第三用例的分层计数（6/8/1→18/19/2）并追加两条区间校验断言跑红（`total=3 passed=2 failed=1`，6 处断言失败），再实现转绿。聚焦跑 `total=3 passed=3 failed=0`，`TestParamSpecInvariants` `total=1 passed=1 failed=0`（新键默认值全部落在声明的 varMin/varMax 内）。全量跑发现 `TestPropertyModel.cpp`（20260904，不在本任务改动范围）硬编码了 ShapeMatch 旧行数 15（6+8+1）与 `subpixel` 旧缺省 `least_squares`，随本次改动变红（`total=213 passed=211 failed=2`）——计划的任务间冲突预检未覆盖此文件，已用 spawn_task 标记为独立后续任务，未纳入本次改动范围（不在 Task 2 的四文件白名单内）
- **关联功能**: SM 形状匹配升级 Task 2（Task 3–5、Task 11 消费本任务新增访问器）

### 20:27 - 相机池块规则按网格持帧调整
- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/tests/TestSolutionAssembler.cpp`, `recipes/grid_demo.json`
- **修改类型**: 修改 / 新增
- **修改内容**: 池块数加数由 `+消费工位数` 改为 `+2×消费工位数+1`（网格每工位一格各持一帧 + 节流器每工位一槽 + 编辑器预览一帧，设计 §2.3），Sim 与插件两条分支、日志文案同步；TDD 先改断言（1 消费工位期望 5→7，新增 2 工位共用一台相机期望 9）跑失败（实测 5/6），再改规则转绿；新增四工位网格示例 `recipes/grid_demo.json`（Sim1 喂工位1/2、Sim2 喂工位3/4，工位2/4 找圆量程收窄到 100/200 必 NG）。无头核对：`--frames 80`（全局 target=20×4 站，绕开 Tally 全局计数口径）下工位1/3 `pass=20`、工位2/4 `runs=20 pass=0`（全 NG，`notOk=` 字段是引擎级故障计数与业务判定无关，非本任务改动范围，如实记录），四工位 `dropped=0 expired=0`，日志无 starv/池 相关警告；`default.json` 回归 `pass=20 result=ok` 不变。全量 213 passed + 1 skipped（基线 211+2 新增用例）
- **关联功能**: U1-c Task 4（运行画面多工位网格）

### 20:12 - SM Task 1 钉住通用形状模型 HALCON 行为
- **修改文件**: `src/tests/TestShapeMatchGenericApi.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 新增 4 条用例钉住后续任务依赖的 HALCON 26.05 通用形状模型行为：结果下标 0 起且 "all" 与下标一致、`hom_mat_2d` 六元组可仿射变换回图上位置、`contrast_low/high` 训练后读回是数（R3/R7）；写读 `.gshm` 保留 `clutter_region`/`origin_row`/`origin_column`，设原点后轮廓坐标随之偏移（V1/R8）；超时抛错误码 9400（V3/R4）；未附着窗口的 `HDrawingObject` 取 `GetDrawingObjectParams("row"/"column")` 本机版本实测不抛异常（用 try/catch 兜底降级为 WARN，未触发）。核实 brief 草稿一处笔误：`HTupleElementType` 枚举成员实际是 `eElementTypeString` 而非 `eTupleTypeString`（后者是另一个枚举 `HTupleType` 的成员，定义于 HTuple.h:34，`HTupleElementType` 定义于 HTupleElement.h:76），已按头文件订正。聚焦跑 `total=4 passed=4 failed=0`，全量跑 `total=212 passed=212 failed=0`
- **关联功能**: SM 形状匹配升级 Task 1（后续任务的行为前提）

### 20:02 - 工位格与网格控件、顶栏改造
- **修改文件**: `src/09界面/运行画面/StationTile.h`, `src/09界面/运行画面/StationTile.cpp`, `src/09界面/运行画面/StationGrid.h`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 新增 `StationTile`（顶部条 22px + 内嵌 HalconView + 选中外框，装 eventFilter 补 HalconView 原生窗口区域的点击/双击转发）与 `StationGrid`（按 `gridShape` 排格、`qDeleteAll` 重建；放大态额外调整行列 stretch 让选中格铺满整个网格区域，不只是隐藏其余格；`overflow` 超 9 个工位只发一次）；`TopBar` 原「冻结」单按钮换成「实时/单帧」`QButtonGroup` 互斥两段 + 「下一帧」（缺省隐藏，复用 QSS `[primary="true"]` 高亮选中段），旧 `setFrozen`/`freezeToggled` 保留并映射到新开关以维持 `RunWindow` 可编译（Task 3 删）；一次性驱动程序 25 项检查全过、两张截图核对布局/外框/判定块配色，12s GUI 冒烟截图核对顶栏「实时｜单帧」渲染正确，全量 208 passed + 1 skipped 不变
- **关联功能**: U1-c Task 2

### 19:45 - SM 形状匹配升级实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 12 个任务的实施计划（P1 算法核心 Task 1–5、P2 掩模与界面 Task 6–9、P3 评测与验收 Task 10–12），含全局约束 14 条、计划期裁定 R1–R10（`.gshm` 后缀、`maxClutter` 缺省 0.1、文档钉死的 V2/V3/V5、结果下标 0 起、轮廓设原点后取、界面测试边界）、共用写法 C1–C3 与逐任务测试代码；spec §5.1 资产表按 stem 规则订正为 `<节点>.ref.gshm / .ref.contours.hobj / .ref.model.json`
- **关联功能**: 形状匹配算子、编辑器、评测

### 19:17 - 网格排布与步进纯逻辑
- **修改文件**: `src/09界面/运行画面/GridShape.h`, `src/09界面/运行画面/GridShape.cpp`, `src/09界面/运行画面/StepGate.h`, `src/09界面/运行画面/StepGate.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestGridShape.cpp`, `src/tests/TestStepGate.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: `gridShape(n)` 工位数→行列映射（0/1→1×1、2→1×2、3–4→2×2、5–6→2×3、>6 封顶 3×3）；`StepGate` 逐帧步进状态机（Live 全放行、Step 按 arm 放行恰一条、1 s 超时回退一次、切模式清 armed）；TDD 先跑失败用例（缺头文件 C1083）再实现转绿；全量 208 passed + 1 skipped（基线 203 + 本任务 5）
- **关联功能**: U1-c Task 1

### 19:10 - U1-c 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`
- **修改类型**: 新增
- **修改内容**: 五任务：纯逻辑 gridShape/StepGate + 用例、StationTile/StationGrid 与顶栏两段开关、RunWindow 接入网格与步进、池块规则 +2N+1 与四工位示例方案、收尾（驱动程序冒烟七步、深浅截图、验收记录）
- **关联功能**: U1-c 计划

### 19:07 - U1-c 设计文档
- **修改文件**: `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`
- **修改类型**: 新增
- **修改内容**: 运行画面多工位网格平铺（StationGrid/StationTile、gridShape、点格与左栏双向选中、双击放大、池块规则 +2N+1）与实时/单帧逐帧步进（StepGate 状态机、顶栏两段开关 + 下一帧、1 s 超时回退最近一帧）；用户决策 D-U1c-1/2 与不做清单
- **关联功能**: U1-c 设计

### 19:06 - SM 形状匹配升级设计
- **修改文件**: `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`
- **修改类型**: 新增
- **修改内容**: 形状匹配算子对标 PatMax / 基恩士图形搜索的升级设计（用户已审阅通过）：迁移 HALCON 通用形状模型（A），掩模/负区域以 `.hobj` 节点资产 + 区域编辑会话（M1），`quartz.exe --eval` 经典 vs 通用评测（E1）；参数三层、多实例/原点/缩放/负区域/检视、旧方案与旧 `.shm` 兼容、P1/P2/P3 分阶段；HALCON 接口带头文件行号，六条待核实项各给两种做法
- **关联功能**: 形状匹配算子（`src/06检测工具/02形状匹配/`）、编辑器、评测
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户授权后 `git push origin main`（`2195e8e..5bbb402`，32 个提交，U1-a/U1-b 全部）；HANDOFF §2 记录推送、§6 删去「是否推送」待决项
- **关联功能**: 版本管理

### 11:29 - U1-b 结项微轮收尾
- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/ToolBox.h`, `HANDOFF.md`, `docs/验收记录-U1b.md`, `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`, `DEVLOG.md`
- **修改类型**: 修复（2 处逻辑）+ 修改（注释/文档订正，不新增用例）
- **修改内容**: 修复波复审（opus）留下 6 条 Minor，控制端裁定 ①②③④⑥ 五条在结项前顺手收掉（⑤ `main.cpp` I3 守卫文案对「方案本来就没有本机工位」这种起因的因果表述不成立，留 U1-c，见 `docs/验收记录-U1b.md` §4.4/§6）。**①**：`RunWindow::onFlushed` 里 `m_mapLatest[strStation]=latest` 原排在 F1 第二道闸（`bAllKnown` 判断「记录里的节点名是否都在当前方案流程里」）之前且无条件——被闸挡下的旧拓扑记录本体照样进缓存，`replayStationFromCache()` 直接用缓存 `setNodes` 不过闸，切工位/解冻时鬼影行复活；抽私有 `bool RunWindow::nodesKnown(strStation, pDisplay) const`（`pDisplay` 为空或节点全在当前方案流程里返回真），`onFlushed` 写缓存前与 `replayStationFromCache` 里 `setNodes` 前均过闸。**②**：`EditorWindow::applyTopology()` 的 `m_pCanvas->clearBriefs()` 原无条件执行，只挪卡片位置（`bNeedRebuild==false`，终审 I2/Ruling 20 分支）时运行侧没停机重建、旧判定结论仍成立，不该被误伤回灰；改成 `if (bNeedRebuild) m_pCanvas->clearBriefs();`（用 `bNeedRebuild` 而非「是否真的调了回调」，保住无回调场景——无头/冒烟/单元测试——的既有行为）。**③**：`FlowCanvas.cpp`（5 处）/`EditorWindow.cpp`（1 处）/`ToolBox.h`（1 处）注释里写死的函数行号（`restoreLockedSelection:252`、`deleteSelection:373`、`Theme.cpp:44-49` 等）早随后续编辑漂移失真，全部改成只写函数名/文件名，grep `:[0-9]{2,3}` 复核三文件已无残留。**④**：`EditorWindow.h` 类头段落与 `topologyApplied` 信号行尾注释仍写「replaceFlow + fnApplyTopology 都成功之后」，与 I2 落地后仅版面变化分支不等 `fnApplyTopology`、信号照样会发的实际行为不符；改写为「replaceFlow 成功、且需要重建时 fnApplyTopology 也成功之后（仅版面变化不重建也会发）」。**⑥**：`HANDOFF.md` §6 称「上次授权推送止于 `9d25a98`」，实测 `git rev-parse origin/main` 已是 `2195e8e`，本地领先 32 个提交（含本次结项微轮），据实改写。**文档同步**：计划执行后记「整链终审 + 修复波」行补终审 `11cfde9`/修复波 `f1919d4`/结项微轮三者，闸门数字统一成 203+1 skip/2652 断言；`docs/验收记录-U1b.md` 新增「4.4 修复波复审（opus）」小节（Approved，6 条 Minor 逐条列出问题/处置/落点），§6「defer 到 U1-c 完整清单」表补「组合根」一行记 Minor ⑤ 去向。**验证**：`cmake --build --preset debug` 全量重建零警告零错误；`quartz_tests.exe` **203 passed + 1 skipped、2652 断言全过**（与结项时数字一致，本轮未增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；改了 `onFlushed` 缓存过闸逻辑，另跑 12 秒 GUI 冒烟（`quartz.exe --solution recipes/default.json`）核实：本次运行段新增日志 31 行、`[ERROR]` 0 条（全文件仅有的 3 条 `[ERROR]` 时间戳均早于本次运行）、`logs/crash/` 无新目录。
- **关联功能**: U1-b 流程编辑器结项微轮

### 10:57 - U1-b 结项文档收口
- **修改文件**: `docs/验收记录-U1b.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改（纯文档，未改动任何 `.cpp`/`.h`/`CMakeLists.txt`）
- **修改内容**: 终审修复波（`f1919d4`）的文档提交，U1-b 切片就此结项。**验收记录 §2 两处转录订正**（T7 sonnet 评审的 0C/0I/2M，按台账 `progress.md` 原文补回）：Ruling 6 补回括注「成环时 `topoOrder` 返回空，差集会是全部节点」、Ruling 11 补回「避免并发构建与 DEVLOG 撞写」；Ruling 3 把 T3/T5 的升级理由从合并一句拆回两条独立分句（T3 opus：QGraphicsView 交互多、无用例护栏；T5 opus：ROI/训练链恢复与多状态收尾）。**§1 结果一览**：用例口径改成 203 + 1 skip / 2652 断言，并写清 U1-b 全切片累计 **+7** 用例（`TestSolutionReplaceFlow` ×2、`TestFlowCanvasModel` ×4、`triggerModeText` ×1）+ 本波 2 条 = **+9**，`TestSignalBridge` 那条属 U1-a 修复波轮 2 不计入；新增「终审修复波」一行；截图行补记浅色图按 Ruling 23 重截（同尺寸 2272×1406、同样接真装配器与真工位线程）。**§3 评审链**补 T7 行（sonnet Approved，两条 Minor 已订正）与「终审修复波」行，T5 行的「复审并行进行中」改成 Approved 并列出它留下的 6 条新 Minor 全部在本波修掉。**§4 终审节**从「待做」整节重写：结论「可结项——修复后可，0 C / 5 I / 12 M」+ §4.1 Important 五条与修法表（I1 `openStation` ROI 期闸、I2 `structureDirty` 坐标-only 不重建、I3 空容器启动守卫、I4 三处漏重绘、I5=F1 鬼影行）+ §4.2 fix now / defer / drop 三栏分诊表（Ruling 22/23）+ §4.3 闸门实测表（构建零警告、203+1 skip/2652 断言、无头 `pass=20`、GUI 冒烟 12 s 零 `[ERROR]` 且无新 crash 目录、四个一次性冒烟场景 28 项断言全绿的逐场景观察值、`recipes/` 全程干净）。**§6 遗留**：Minor 清单改成「保留原貌供追溯、去向以 §4.2 为准」，F1 从「尚未实施」改成「已实施 `f1919d4`」，T7 那段浅色主题发现补一条「终审补记（Ruling 23，已修）」说明技术推测被证实、修法为何选 widget 级 `alternate-background-color` 而不是推测里的 `::item:alternate`、以及用例怎么钉住它，末尾新增「defer 到 U1-c 的完整清单」表（工具箱 m1 / 画布三条 / 编辑器三条 / 应用级 m11 / m8 / U1-a 遗留 8 条并注明 `PropertyPanel` 订阅 `Theme::changed` 第一优先）。**§7 环境备注**新增三条：**持帧账**（运行画面 1 + 编辑器 1 + 节流器 1 + 队列 4 ≈ 7–8 块，对 `build()` 给的 13 块池；多相机/大图幅下 `nPoolStarved` 上涨先调 `poolBlocks`，界面三方各持一块都有理由）、注册表键位补记（本波用 `Theme::apply(Light)` 会把键写成 `light`，截完显式 `reg add /d dark` 复原并 `reg query` 复核）、本波一次性驱动程序与 T7 那版的三处差别（断言走程序内 `expect()` 计数当退出码 / 窗口堆分配永不 delete 加末尾 `std::_Exit()`——这正是 T7 记录的「收尾 `Q_ASSERT_X` 需要 `Stop-Process -Force`」的根治办法，本波实测两次挂死后改成这样此后每次干净退出 / 截图脚本窗口定位从「标题最长」改成「面积最大」并设 400×300 下限，因为 T7 那版在本波第一次运行时选中了一个零尺寸 Qt 辅助窗口导致 `bad rect`）。**HANDOFF.md**：§1 U1-b 改「已结项」并列出修复波提交号与逐条修复内容，用例数字更新，§2 补修复波两个提交、领先 origin 提交数 28→31，§3 把「整链终审待做」整条改成已完成（剩余动作只有删台账工作区）并把原「终审分诊清单」替换成六组 **U1-c 候选清单**，§4 计划文档那行注明「闸门数字仍停在 T7 时点、本波简报未把计划文档列入可改文件故刻意未动」，§5 下次会话步骤改成「查定向复审 → 删台账 → 派 U1-c 或先做 S2 真机验证」，§6 新增两条待确认决策（U1-b 已结项下一步做什么、m11 `WA_QuitOnClose` 取舍交产品）。
- **关联功能**: U1-b 流程编辑器结项

### 10:49 - U1-b 终审修复波
- **修改文件**: `src/07适配层/DisplayThrottle.h`, `src/07适配层/DisplayThrottle.cpp`, `src/10应用/main.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/FlowCanvasModel.h`, `src/09界面/编辑器/FlowCanvasModel.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/ToolBox.h`, `src/09界面/编辑器/ToolBox.cpp`, `src/09界面/编辑器/EditorToolBar.h`, `src/09界面/主题/Theme.cpp`, `src/01视觉内核/Solution.cpp`, `src/tests/TestDisplayThrottle.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestTheme.cpp`, `docs/images/u1b-editor-light.png`
- **修改类型**: 修复 + 接口新增 + 用例新增
- **修改内容**: 整链 opus 终审（0 Critical / 5 Important / 12 Minor）+ T7 发现的 U1-a 遗留，合并成唯一一波修复，简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/final-fix-brief.md` 十三项。**F1 鬼影行**：`DisplayThrottle` 新增 `dropStation(strStation)`——只清该工位 slot 的 `latest` 与脏标记，**绝不** `remove` 整个 slot（那会连 `counters` 产量/OK/NG 一起清零，违反 T6 已定的「流程变更不清零」取舍）；`main.cpp` 的 `setFlowChanged` 接线改成先 `throttle.dropStation(s)` 再 `window.onFlowChanged(s)`（`throttle` 声明在 `:169`，早于 `solution`，捕获安全）；`RunWindow::onFlushed` 加第二道闸——`latest.pDisplay->nodes` 里若有当前方案 `flow.node()` 查不到的名字就只更新计数、不调 `setNodes`，挡住「dropStation 之后、stopAll 之前旧工位线程又发一条」那条窄缝。**I1**：`EditorWindow::openStation` 首句补 ROI 编辑期闸（与 `closeEvent` 同款，`endRoiEdit(false)`——`HalconView::clear()` 不 detach drawing object，界面会停在"手柄看不见、下拉打不开、画布点不动"的半残状态），并对空工位名短路（原判据会弹主语是空串的「工位「」不在本机执行」）。**I2 坐标-only 不停机重建**：`FlowCanvasModel` 新增 `structureDirty()`（匿名 `stripPos()` 把两侧 JSON 每个节点的 `"pos"` 抠掉再比）；`applyTopology()` 用 `structureDirty() || m_bRebuildPending` 决定要不要调 `fnApplyTopology`——仅挪版面时 `replaceFlow` 已把新坐标写进方案（关窗照常存盘），运行侧无事可跟，省掉几百毫秒无帧；提示文案分「已应用并重建」/「已应用（仅版面）」/「已应用」（无回调的无头路径）三档。**I3**：`main.cpp` 的 `setRunControl` start lambda 加空容器守卫——`build()` 失败会 `resetContainers()`，而 `startAll()` 在空容器上恒返回真并置 `m_bStarted`，按钮从此显示「运行中」却一帧不来。**I4**：`FlowCanvas` 三处补 `viewport()->update()`（`rebuildScene` 覆盖全部 return 路径、`selectNode`、`dropEvent`）——`QSignalBlocker(scene())` 连 `QGraphicsScene::changed` 一起挡掉，屏蔽期间的增量脏区丢失，理由与 `restoreLockedSelection`/`deleteSelection` 已有的同款守卫一致。**F2**：`RailBar::clearCurrentNode()`（清 `m_strNode` + `clearSelection` + `setCurrentRow(-1)`，包 QSignalBlocker 不发信号），`RunWindow::onFlowChanged` 当前工位分支调用。**Minor**：m2 `retryRebuild` 成功分支与 `applyTopology` 失败分支各补两行面板刷新；m3 `noticeRebuildPending` 的弹框父窗口改 `isVisible() ? this : nullptr`；m4 `FlowCanvasModel.cpp` 删边循环 `int`→`qsizetype`；m5 `PreviewStrip` 标题标签补 `setTextFormat(Qt::PlainText)`；`Solution.cpp` 两处行尾注释补日期标签、`FlowCanvasModel.cpp` 六处「为什么」注释补标签 + 类头补线程约定、`FlowCanvas.cpp` 补 `<QFocusEvent>`、`PreviewStrip.cpp` 补 `<QVector>`、`ToolBox.cpp` 局部量 `dpr`→`dDpr` + 类头写明"不订阅 `Theme::changed` 是因为六个 `colorNode*` 两套令牌同值，改成不同值必须补订阅"、四处脱节注释订正（`EditorToolBar.h` 方案名 chip 的 setter 已存在、`FlowCanvas.cpp` 拒绝措辞其实与 `restoreLockedSelection` 不同且理应不同、`EditorWindow.cpp`「节点在方案里但草稿已删」的实际行为、`closeEvent` 应用失败路径 I5 之后已 `markApplied`）。**Ruling 23（T7 发现的 U1-a 遗留）**：浅色主题交替行底色近黑、右栏标签读不出来——根因是 QSS 一旦给 item view 设了 `background-color`，Qt 就不再回落到调色板 `AlternateBase`；`Theme.cpp` 的 QSS `QTableWidget, QTreeWidget, QListWidget` 段补 `alternate-background-color: %7`（占位追加在 `.arg` 链尾，已有 `%1`-`%6` 序号一个没动），`AlternateBase` 那句补注释说明两处同源。**用例 +2 +1 断言**：`TestDisplayThrottle.cpp`（A/B 两工位各投一条 → `dropStation("A")` → 只收到 B；A 再投一条后 `nRuns==2`，钉住计数不清零）、`TestFlowCanvasModel.cpp`（`markApplied` 后只 `moveNode` ⇒ `dirty()` 真 / `structureDirty()` 假，再 `addNode`/`removeNode` ⇒ 两者都真）、`TestTheme.cpp` 加 `CHECK(strQss.contains("alternate-background-color"))`。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **203 passed + 1 skipped、2652 断言全过**（基线 201+1/2633）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒本次运行段 0 条 `[ERROR]`、`logs/crash/` 无新目录。`.tmp_test/u1b-fix/` 一次性冒烟四场景 **28 项断言全绿、失败 0**：① 旧拓扑压一条待刷记录 → `replaceFlow` 删「OCR」→ 左栏 11→10 行且不含 OCR、被丢的那条不再刷出、旧拓扑迟到记录也不产生鬼影行、累计产量 2→4→5 全程不清零；② 只 `setPos` 移动「找圆」后点「应用到运行」，`fnApplyTopology` 调用次数 **0** 而方案坐标从 0 变成 137，随后 Delete 删一个节点再应用则调用次数变 **1**；③ 把工位触发改成 Comm 让 `build()` 必然失败（第一版试的"改成不存在的相机名"不管用——未知相机名会被 `CameraSpec::fromJson` 用默认值解析成一台 Sim 相机，`build()` 反而成功），容器被清空后守卫 lambda 返回 false 且文案与 `main.cpp` 逐字一致，对照组裸 `startAll()` 在空容器上确实恒返回真；④ 在画布视口装事件过滤器数 `QEvent::Paint`，`fitAll()` 后（`ensureVisible` 不会滚动）两次 `selectNode` 各触发一次新的 Paint。**截图**：浅色主题重截 `docs/images/u1b-editor-light.png`（同一驱动程序接上真装配器与真工位线程，节点卡片有 OK/耗时、预览条有真实刹车盘图与叠加，窗口尺寸调到与既有 `u1b-editor-dark.png` 同为 2272×1406），右栏九行参数标签与四个分组标题在浅色下全部可读，与修复前那张黑底黑字的旧图逐行对照确认；深色图选中框显示无变化，按简报不重截。冒烟前后 `recipes/` `git status` 全程干净；任务结束 `.tmp_test/u1b-fix/` 整目录删除、根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退。
- **关联功能**: U1-b 流程编辑器切片结项前最后一次代码改动

### 10:08 - U1-b T7 收尾
- **修改文件**: `docs/验收记录-U1b.md`（新增）, `docs/images/u1b-editor-dark.png`（新增）, `docs/images/u1b-editor-light.png`（新增）, `src/09界面/README.md`, `HANDOFF.md`, `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（末尾执行后记）
- **修改类型**: 新增 + 修改（纯文档 + 截图，未改动任何 `.cpp`/`.h`/`CMakeLists.txt`）
- **修改内容**: U1-b Task 7（收尾）。**截图**：一次性驱动程序 `.tmp_test/u1b-t7/smoke.cpp`（链 `quartz_ui` + 直接编 `SolutionAssembler.cpp`，同 `src/tests/CMakeLists.txt` 手法；根 `CMakeLists.txt` 临时加 `add_subdirectory` 一行，任务结束已回退）跑 `recipes/t1_demo.json` 副本（Ruling 18：不合成拖放，用含七个算子的既有方案代替"拖入卡尺"），`RunWindow`+`EditorWindow` 真实贯通运行 11 秒（真插件、真工位线程、真 HALCON 推理）。内部按固定时间轴：t=3000ms 选中「找圆」节点并展开属性面板，t=6500ms/9500ms 用 `Theme::instance().toggle()` 切浅色/切回深色，外部 PowerShell 按窗口标题出现时刻对齐这条时间轴在两个"稳定窗口期"各截一张 DPI 感知截图（`SetProcessDPIAware`+`EnumWindows`+`GetWindowRect`+`CopyFromScreen`，2272×1406 物理像素）——因窗口标题含中文，沿用既有教训不做中文子串匹配，改按"同 PID 下排除控制台宿主窗口类名后标题最长的可见窗口"定位编辑器窗口。**参数链运行时验证**（补 T6 评审 concern：`paramCommitted → refreshParams` 此前只经过编译期签名匹配）：驱动程序在编辑器里把「找圆」的 `minScore` 从 0.20 改成 0.40（`QDoubleSpinBox::setValue`+直接调用 `editingFinished()`），读运行画面只读参数页签同一行文字确认从 "0.20" 变成 "0.40"，`PARAM_VERIFY result=PASS`。**驱动程序自身两个踩坑**（均已修复，与被测生产代码无关）：① 参数验证第一版把只读面板的 `QTreeWidgetItem*` 缓存后跨 `refreshParams()`（内部整树重建）复用，读到悬空指针，改为每次都按显示名重新查找；② 遗漏了生产 `main.cpp` 里 `app.exec()` 返回后立即 `assembler.stopAll()` 那一步，导致收尾阶段 Qt 内部触发若干 `Q_ASSERT_X`（"class destructor may have already run"），补上后从 18 条降到 2 条，但进程仍需外部脚本 `Stop-Process -Force` 才能退出——已确认发生在两张截图与参数验证全部完成落盘之后，不影响已记录证据，受限时间未继续深挖，如实记录不冒充"进程正常退出"。**截图过程中意外发现一处与 U1-b 任务边界无关的既有缺陷**：`PropertyPanel.cpp:120`/`StatsPanel.cpp:23` 的 `setAlternatingRowColors(true)` 在浅色主题下交替行背景发黑（深色不受影响），`Theme.cpp` 的 `buildStyleSheet()` 未给 `QTreeWidget::item:alternate` 补样式；两个文件均未被 U1-b 任何任务修改，是 U1-a 就存在、此前从未在浅色主题下截过展开的属性面板而未被发现，本任务未做代码改动，只在验收记录 §6 与计划执行后记里如实记录供整链终审分诊。**验收记录** `docs/验收记录-U1b.md`：§1 结果一览（本任务实测 `quartz_tests.exe` 201+1 skip/2633 断言、`--headless --frames 20` pass=20，与台账基线一致无回归）、§2 裁定表（Ruling 1–18 全文转录）、§3 评审链（T1–T7 逐任务提交号与评审结论）、§4 终审（标注"待做"，T5 修复轮 1 复审与本任务按 Ruling 18 并行进行、结论未落盘，明确写出"若判定需轮 2 则截图重截"的风险）、§5 人工验收清单（设计 §9 末尾七条 + Global Constraints 五条硬性交接，共 12 行，7 行 ✅ 附证据/5 行 ☐ 附操作步骤——`拖节点`/`连线`两条只验了模型层用例、手势本身未验；`训练`链只有代码走查证据、运行时未验；其余均有强证据）、§6 遗留（U1-a defer 五项去向：⑧ 已因 `EditorWindow.cpp` 5 处消费解决、其余四项继续 defer；F1 固定项待终审修复波；T7 新发现）、§7 环境备注（DPI/注册表/截图方案/驱动程序技术要点存档）。**README** `src/09界面/README.md` 新增「编辑器/」子目录行 + 8 个组件的文件表（`FlowCanvasModel`/`NodeItem`/`WireItem`/`FlowCanvas`/`ToolBox`/`EditorToolBar`/`PreviewStrip`/`EditorWindow`）+ `运行画面/TriggerModeText.h` + `主题/DotIcon.h`（写之前先 Read 了 `DotIcon.h` 源码核对真实签名是 `dotIcon(const QColor&, qreal dpr)` 而非最初草拟的按直径传参，避免文档记错 API）。**HANDOFF.md** 整篇覆盖重写：U1-b T1–T7 全部完成、整链终审待做（BASE `8c0693d`）、终审分诊清单并入 T7 新发现、§5 下一步改成命令级、§6 待确认决策更新未推送提交数（27→28）；模板 §1–§6 结构与文末「T1 工具库补齐」节原样保留。**计划文档**末尾补「## 执行后记」：T1–T7 提交表、与计划的 6 处偏差（含本任务用既有方案代替拖入新节点、顺手补 T6 验证缺口、T3/T5 opus 评审投入得到印证、T5→T6 暴露的"代码路径存在但未被真实触发过"这类缺口、T5 findChild 改正式接口的投资在 T7 回本、T7 意外发现的浅色主题缺陷）、defer 项去向、闸门数字。**验证**：`cmake --preset vs2026` + `cmake --build --preset debug --target u1b_t7_smoke` 零警告零错误（驱动程序编译，非生产目标）；本任务实测 `quartz_tests.exe` 201 passed+1 skipped/2633 断言全过；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` `pass=20 result=ok`；`git status`/`git diff --stat -- recipes/` 全程干净，`recipes/*.json` 与 `build/Debug/recipes/default.json` 均未被触及。任务结束 `.tmp_test/u1b-t7/` 整目录删除、根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退。
- **关联功能**: U1-b 流程编辑器收尾；下一步是整链 opus 终审（见 HANDOFF.md §3/§5）

### 09:22 - 编辑器评审修复轮 1
- **修改文件**: `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/EditorToolBar.h`, `src/09界面/编辑器/EditorToolBar.cpp`, `src/09界面/编辑器/FlowCanvas.h`, `src/09界面/编辑器/FlowCanvas.cpp`
- **修改类型**: 修复 + 接口新增
- **修改内容**: opus 对 Task 5（`74b78fd`）复审结论 Needs fixes，0 Critical / 5 Important / 5 Minor，三处偏离接受（#3 需加保底），简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/task-5-fix1-brief.md`；本轮做 I1–I5、M1–M4，M5 记录不改。**I1**：`applyTopology()` 成功路径补 `m_pCanvas->clearBriefs()`——`FlowCanvas.h` 的契约原话就是「换工位 / 拓扑应用之后全部回灰」，重建后画布挂的是**上一份拓扑**跑出来的判定色，软触发工位可能很久不来下一条记录，那片旧颜色会一直冒充新拓扑的结论；`retryRebuild()` 成功路径同样补。**I2**：`onFlushed` 改成 `if (!m_pPreview->view()->roiEditing()) m_pPreview->showRecord(...)`——`PreviewStrip::showRecord` 会**先**调 `HalconView::setNodeFilter`，而它末尾无条件 `redraw()`、`redraw()` 不看冻结标志，帧为空时走 `ClearWindow + FlushBuffer`，等于每 100 ms 把挂着 drawing object 的窗口涂一次白，用户正在拖的手柄会闪成一片（S1-b 那版就是编辑期一笔不画）；画布 `applyBriefs` 照常（节点配色与 ROI 手柄不在同一个窗口上）。**I3（Ruling 13）**：三处 `findChild` 绕过整体删除，改为三个类各加正式公开方法——`PreviewStrip::setFreezeEnabled(bool)`（冻结键是自驱动的，宿主不接 `freezeToggled` 也拦不住它换帧）、`EditorToolBar::setStationEnabled(bool)`（内部记 `m_bStationUserEnabled` 并与「工位数 > 1」**取与**，调用方不必再自己存一份"原来可不可用"的记忆——那份记忆一旦中途 `setStations` 改了工位数就会拿着过期值去还原）与 `EditorToolBar::setCurrentStation(const QString&)`（QSignalBlocker，不发 `stationChanged`；`EditorWindow` 私有的 `syncStationBox()` 壳随之删除，三处调用点直调）、`FlowCanvas::selectNode(const QString&)`（`clearSelection` + 查 `m_mapNodes` + `setSelected` + `ensureVisible`，整段包 `QSignalBlocker(scene())` 末尾手工调一次 `onSelectionChanged()`——同 `deleteSelection` 修复轮 1 M1 的既有做法，避免先播一条 `nodeSelected("")` 让面板闪空表；锁定期按既有约定 `emit rejected` 拒绝）。`EditorWindow` 删 `m_pStationBox`/`m_pPreviewFreezeBtn`/`m_bStationBoxWasEnabled` 与整段 findChild，构造时补 `setSolutionName`（M3），`openStation` 在 `showNodeIfApplied` 之后补 `m_pCanvas->selectNode(node)`（此前画布上没有任何卡片高亮，右栏说的是一个节点、画面上看不出是哪个）；两条纯信号槽兜底保留并订正注释。**I4**：应用成功后的面板刷新加保底 `showNodeIfApplied(strSel.isEmpty() ? m_strPreviewNode : strSel)`——画布无选中时原实现会把面板与预览一起清掉。**I5（Ruling 15，方案 a 双标志位）**：`replaceFlow` 成功而 `fnApplyTopology` 失败时改为**如实** `m_model.markApplied()` + 新标志 `m_bRebuildPending = true`；原实现靠"硬把 dirty() 留成真"来充当提示，会让 `askDraft` 的「丢弃」变成一句假话（草稿与方案内容完全相同，丢无可丢、方案照样落盘）。按钮高亮改由新的 `refreshApplyPending()` 取 `dirty() || rebuildPending` 的或（`modelChanged` lambda、`loadStation` 末尾、应用成功/失败各路径统一走它）；`onApplyClicked` 在"草稿不脏但欠重建"时走新的 `retryRebuild()` 只重试 `fnApplyTopology`（不再空转一次 `replaceFlow` 把方案又置一次脏）；新的 `noticeRebuildPending(bool bLeavingStation)` 在关窗/换工位时弹**1 键信息框**而不是三选一，换工位清标志（它说的是"这个工位的运行没跟上"）、关窗不清（窗口只是隐藏，下次打开同一工位还能重试）；头文件类头注释补一段说明这是两个不同的事实、不是 dirty 的第二种说法。**Minor**：M1 `openStation` 的三选一加 `!m_strStation.isEmpty()` 条件（空模型的 `dirty()` 恒为真，否则会弹主语是空串的「工位「」…」）；M2 新增私有 `isLocalStation()`（与工位下拉同一份 `strExecutor=="local"` 判据，现问不缓存），传入非本机工位时只 `setHint` + `show()` 返回，不 `loadStation`；M3 见 I3；M4 `onRoiEdited` 目标不符分支补 `m_strPreviewNode = strNode`（只把面板掰回来、预览还停在别的节点上，比两处都不对更难发现）。M5（`onSaveClicked` 无条件写盘会在内建缺省方案下生成 `default.json`，与 `RunWindow` 一致）按裁定只在报告备案，不改。**验证**：`cmake --build --preset debug` 零警告零错误（四个 .cpp 全部 `touch` 后强制重编确认）；`quartz_tests.exe` **201 passed + 1 skipped、2633 断言全过**（本轮不增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`。`.tmp_test/u1b-t5fix/` 一次性冒烟（不合成拖放/右键，改拓扑一律 Delete 键；`close()` 前 `solution.clearDirty()` 确保不写盘）**39 项全绿、进程正常退出**，其中：`NodeItem` 无公开状态读接口，改用「把卡片 `paint()` 到离屏 `QImage` 取 MD5 指纹」验 I1——上色后指纹变、应用后回到未跑时的指纹、再来一条记录又变回上色指纹（证明不是"永久变灰"）；I2 用预览摘要标签验（编辑期喂一条带检查项的记录，摘要仍是「—」，退出编辑态后同一条记录把摘要刷成「冒烟项 42 OK」），同一条记录把节点判定翻成 NG 证明画布 `applyBriefs` 照常；I3 的取与规则在一个独立 `EditorToolBar` 上单验五种组合（单工位 + 外部允许仍禁用、禁用期间重建工位表不会偷偷打开等）；I5 注入恒失败回调后验到"不发 `topologyApplied`、按钮仍高亮、关窗弹的是 1 键信息框（按钮数实测 1）而非三选一、窗口正常关闭、未写盘、重开同一工位按钮仍高亮"，再换成功回调点一次验到"只调 1 次 `fnApplyTopology`、高亮消失、补发 `topologyApplied`、之后换工位不再弹信息框"。冒烟前后 `recipes/default.json` 与 `build/Debug/recipes/default.json` `diff` 一致。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退。
- **关联功能**: U1-b 流程编辑器 Task 5 修复轮 1（`PreviewStrip`/`EditorToolBar`/`FlowCanvas` 三个新公开方法同时供 Task 7 及以后复用）

### 09:03 - 组合根接入编辑器
- **修改文件**: `src/10应用/main.cpp`, `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`
- **修改类型**: 重构 + 新增
- **修改内容**: U1-b Task 6——把 Task 5 的 `EditorWindow` 接进组合根，这是整条「运行画面 ↔ 编辑器 ↔ 装配器」链路第一次真正贯通。**`assembleAndStart()`**：把原来串在 `main()` 里的「`build → bindSolution → setPublisher → setCameraLinkCallback → startAll`」五步抽成本文件 `static` 函数，五步相对顺序逐字不变；两种失败（build 失败 / startAll 失败）各自的报文前缀（「方案装配失败：」/「工位或相机启动失败：」）与日志 tag（`"assemble:"`/`"start:"`）原样保留、拼进返回的 `*pErr`，调用方一处 `QMessageBox::critical` 转发即可——原来两处失败本就共用退出码 4，不需要额外前缀去分辨是哪一步，纯粹是为了不丢失原有报文文案。抽出来不只是省重复：编辑器「应用到运行」每次点击都要重新走一遍这五步（`stopAll()` 不清空 `m_vecRunners`，只有 `build()` 会重建；重建出的是全新 `StationRunner`，`setPublisher`/`setCameraLinkCallback` 必须在新对象上重新挂一遍，`SolutionAssembler::setPublisher()` 是"遍历当前 runners 逐个设置"不是"记一个值自动继承"）。**main() 结构调整（偏离简报字面顺序，原因见下）**：`window`/`editor` 的构造与全部信号连线（含新增的 throttle→editor、`editFlowRequested`→打开编辑器、`paramCommitted`→`refreshParams`、`solution.setFlowChanged`→`onFlowChanged`）整体挪到 `assembleAndStart()` 调用之前——原 `main.cpp` 里 `startAll()` 本来就排在全部连线之后（先连后启动，避免相机线程产的头几帧在"信号已发出、还没人接"的空档里被 Qt 无声丢弃），现在装配三步并进了 `assembleAndStart()`，若仍在原来的位置调用它就会把 `startAll()` 一并提前到连线之前，重新引入这个丢帧窗口；结论与原代码一致，只是"装配"与"启动"现在是一次函数调用，插不进中间。`editor` 声明在 `window` 之后（先于 `window` 析构）。`setApplyTopology` 回调：`stopAll() → assembleAndStart(...)`；`setSoftTrigger`：`auto* pRunner = assembler.runner(strStation); return pRunner && pRunner->softTrigger();`。`window.setRunControl(...)` 仍然紧跟在 `assembleAndStart()` 成功之后调用（不变——它内部要现问一次运行态定按钮字样）。**`RunWindow` 新增四个方法**：`currentStation()/currentNode()`（转发 `RailBar`，供 main.cpp 打开编辑器时带上当前工位/节点）；`refreshParams()`（转发 `m_pProps->refresh()`）；`onFlowChanged(strStation)`——`m_mapLatest.remove(strStation)`；按 `Flow::topoOrder(pStation->flow, &err)`（不是直接读 `flow.nodes` 顺序——草稿被编辑器改过，数组物理顺序不再保证等于执行顺序，`onStationSelected`/构造函数那两处读的是"从 JSON 载入、从未被改过"的方案所以能直接读）重播种 `m_pRail->setNodeNames`；若是当前选中工位，額外清 `HalconView`/`CheckItemTable` 的按节点过滤（`setNodeFilter(QString())`，简报没列，见下方"偏离"）、`m_pView->clear()`、`m_pVerdict->setIdle()`（不是 `None`——此刻装配器技术上还没真停机，但停机重启就在同一次调用链的下一步，`Idle` 更贴近操作员马上会看到的事实）、`m_pChecks->setItems(空)`、`m_pProps->showNode(s,"")`、底栏提示「工位 %1 流程已更新」。**偏离简报**：① `onFlowChanged` 比简报字面多两行 `m_pView->setNodeFilter(QString())`/`m_pChecks->setNodeFilter(QString())`——这两个过滤器是"记一个节点名、此后每次刷新都按它过滤"的持久状态（`HalconView.cpp`/`CheckItemTable.cpp` 各自的 `m_strNodeFilter`），不会被 `clear()`/`setItems(空)` 顺带重置；若编辑前恰好选中了被删掉的那个节点，两个过滤器会一直卡在不存在的节点名上，重新出数据后过滤结果永远是空，界面像"卡住了"——`onStationSelected` 切工位时就是这么做的（同一文件同一份两行代码），此处同理需要，不加会是本任务引入的新缺陷；② `main()` 里 `window`/`editor` 构造与连线的物理位置相对简报示例整体前移（挪到 `assembleAndStart()` 之前），原因即上文"先连后启动"防丢帧，不是随意调整。**验证**：`cmake --build --preset debug` 零警告零错误（改前 `touch` 强制重编两次确认）；`quartz_tests.exe` 仍 **201 passed + 1 skipped**、2633 断言全过（本任务不增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`（`HeadlessRunner.cpp` 有自己独立的五步序列，未改动）；两次独立 12 秒 GUI 冒烟（`recipes/default.json`）新增日志各 31 行，零 `[ERROR]`、`logs/crash/` 无新目录。`.tmp_test/u1b-t6/` 一次性冒烟程序（链 `quartz_ui` + 直接编 `SolutionAssembler.cpp`，同 `src/tests/CMakeLists.txt` 手法）**20 项全绿**：运行画面「编辑流程」按钮→编辑器可见、画布选中「判定」节点发 `Delete` 键→节点消失、点「应用到运行」→`assembler.started()` 仍真+方案节点数 5→4+`onFlowChanged` 恰好 1 次+运行画面某个 `QListWidget` 计数随之从 5 降到 4、`editor.close()` 不弹框（模态框会卡住事件循环，`SMOKE_RESULT` 按时打印本身就是反证）、主题切换两次不崩、再跑 3 秒 `onFlushed` 到达数 6→24 仍在增长。**过程中两个踩坑（均已修复，记录在 `.tmp_test/u1b-t6/smoke.cpp` 的行内注释里，随目录一起删除，此处摘要留痕）**：a) 冒烟程序第一版把"3 秒窗口起点计数"存成内层 `QTimer::singleShot` lambda 的局部变量、被更内层的 lambda 按引用捕获，外层 lambda 返回后该局部变量的栈帧已回收，读到 MSVC 调试堆的悬空填充值 `-858993460`（0xCCCCCCCC）——改存到 `main()` 作用域的变量后消失，这是冒烟程序自身的 bug，不是被测代码的问题；b) `EditorWindow::closeEvent`（Task 5 既有代码，本任务未改）关窗时无条件检查 `Solution::isDirty()`（区别于草稿的 `m_model.dirty()`）并存盘，冒烟程序成功应用拓扑后这个标志被置真，`editor.close()` 于是把 4 节点版本存进了 `build/Debug/recipes/default.json`（源文件 `recipes/default.json` 全程 `git diff` 干净、未被触及）；发现后先用未改动的源文件复原了构建目录里的那份拷贝，再让冒烟程序在 `close()` 前调 `solution.clearDirty()` 避免复现，两次改动之后重跑确认干净。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退（`git status` 干净，只剩本条目列出的三个文件）。
- **关联功能**: U1-b 流程编辑器 Task 6（消费 Task 5 `EditorWindow`；至此运行画面-编辑器-装配器三层第一次真正贯通，U1-b 后续任务可在此基础上继续）

### 08:12 - 流程编辑器窗口组装
- **修改文件**: `src/09界面/编辑器/EditorWindow.h`（新增）, `src/09界面/编辑器/EditorWindow.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: U1-b Task 5——`EditorWindow : QMainWindow` 把 Task 2~4 的部件组装成 E1 版面，并恢复 U1-a 从运行画面移除的 ROI 在图编辑链与形状匹配训练链。**版面**：中央 `QWidget + QVBoxLayout`（不用 `setMenuWidget`，与 `RunWindow` 顶栏摆法保持同一种）装 `EditorToolBar`（固定高 44）+ 水平 `QSplitter{ ToolBox(200,最小160) | 竖向 QSplitter{ FlowCanvas(520) | PreviewStrip(220) } | PropertyPanel(360) }`，三份合计 1500 与 `resize(1500,900)` 严丝合缝（避开 `RunWindow` M1 那个"合计超窗宽被迫压缩某一栏"的坑），画布与中列均 `setCollapsible(false)`，`PropertyPanel` **不调** `setReadOnly(true)`（缺省即可编辑）。**草稿状态机**：`FlowCanvasModel` 是本地草稿、`Solution::flow` 是已应用那一份，两者只在「应用到运行」合流；`modelChanged → setApplyPending(dirty())`、`rejected → setHint(err,true)`、`nodeSelected → showNodeIfApplied()`（节点不在已应用方案里就只提示"先点应用"，不给一张会被误读成"这个算子没有参数"的空表）。工位切换/`openStation` 换工位/关窗三处共用同一个三键 `askDraft()`（应用/丢弃/取消，默认「应用」、Esc「取消」、「丢弃」挂 `DestructiveRole`），取消或应用失败一律 `syncStationBox()` 用 `QSignalBlocker` 把下拉退回原工位。**应用链**：`validate → replaceFlow → fnApplyTopology`，越过 `replaceFlow` 之后方案已改，回调失败的文案明说「方案已更新，运行重建失败：…」且**不** `markApplied`（按钮留高亮，用户能看见还有一件事没成）；成功后 `markApplied + setApplyPending(false) + showNodeIfApplied(当前选中) + emit topologyApplied`。**ROI 链**（逐条移植 `05ad4de` 的 `MainWindow::onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi`，Ruling 15 ①②③与终审 C3(a)(b) 原注释连同 20260904 日期一并保留）：三元组在 `beginRoiEdit` **之后**才钉住、`roiEditing()` 为假直接返回；`enterRoiUi/finishRoiUi` 成对收放（自动冻结记 `m_bRoiAutoFroze` 只解本流程加的那次、确定/取消现身、`setSelectionLocked(true)`、工位下拉与预览冻结键禁用、中列预览份额拉到总高一半并记原值），`finishRoiUi` 前三步无条件幂等、后三步由 `m_bRoiUiActive` 把关（`beginRoiEdit` 同步失败那条路径不能凭空"还原"一个没存过的下拉可用态）；`onRoiEdited` 先取三元组到局部再清成员，面板当前节点与钉住的不一致则 `QZ_LOGW` + `showNode` 回去再 `applyRoi`。**训练链**（移植 `onDrawerButton/trainCurrentNode`）：`key=="train"` 才分发，无帧礼貌拒绝，`Paths::ensureDir` 建 `recipes/assets/<工位>/`、`WriteImage("png",0,...)` 两段 catch，`setParam(refImage, 相对路径)` 再 `setParam(trainRequest, 旧值+1)`，成功 `refresh()` + 弹框（文案「窄栏」改「画布」），旧版 `showStickyHint` 换成 `EditorToolBar::setHint`。**偏离**：① 「试跑一帧」非软触发分支用 `triggerModeText()` 拼提示而不是写死「连续/硬触发」——第四种触发模式（通信）否则会收到一句与自己无关的话；② 应用成功后补一次 `showNodeIfApplied(selectedNode())`，避免"拖工具→选中→提示先应用→应用→面板还是空的"多此一举的一步；③ 关窗选「丢弃」立刻 `loadStation()` 重载而不是等下次 `openStation`——窗口只是隐藏，隐藏期间 `onFlushed` 仍会按草稿给节点上色，状态必须当场对上；④ 工位下拉与预览冻结键的禁用靠 `findChild` 取内部控件（Task 4 两个类没有对应的 `setXxxEnabled`），另配两条纯公开接口兜底（`onStationChanged` 顶部 `roiEditing()` 拒绝、`onFreezeToggled` 解冻回弹），findChild 将来失配也不会真的放行这两个入口。**验证**：`cmake --build --preset debug` 零警告零错误（`touch` 后强制重编确认）；`quartz_tests.exe` **201 passed + 1 skipped**、断言全过（连跑 3 遍稳定 2633；本任务不增用例、不改任何测试代码，个别运行会多 1 条断言，是既有的运行间浮动）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`。`.tmp_test/u1b-t5/` 一次性冒烟（不合成拖放/右键事件；"拖入工具"改用 Delete 键删节点制造草稿脏，同样走模型写路径且应用后方案节点数会变）**35 项全绿、进程正常退出**：三栏版面与两个分割器齐备、画布 5 节点且自动布局坐标为 (40,40)/(240,40)/(440,160) 各不相同、选中「形状匹配」后属性面板第二列 15 个可交互编辑器、改枚举触发 `paramCommitted("工位1","形状匹配","subpixel")`、ROI 请求后真进入编辑态且确定/取消现身+下拉禁用+冻结键禁用+预览份额 632/220→426/426、点「取消」后四项全部原样复原（含份额还原 632/220）、删节点后「应用到运行」高亮、应用后方案节点数 5→4 且高亮消失、`topologyApplied` 恰好 1 次、再删一个后关窗弹三键（自动点「丢弃」）并验到窗口隐藏/方案仍 4 节点/画布退回已应用那一份/自动存盘落到临时路径。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退（`git status` 干净）。
- **关联功能**: U1-b 流程编辑器 Task 5（Task 6 在 `main.cpp` 里创建本窗口并注入 `fnApplyTopology`/`fnSoftTrigger`）

### 07:43 - 画布评审修复轮 1
- **修改文件**: `src/09界面/编辑器/FlowCanvas.h`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/NodeItem.h`, `src/09界面/编辑器/NodeItem.cpp`, `src/09界面/编辑器/FlowCanvasModel.h`, `src/09界面/编辑器/FlowCanvasModel.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修复 + 用例新增
- **修改内容**: opus 对 Task 3（`492cab6`）复审结论 Needs fixes，1 Critical / 4 Important / 11 Minor，简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/task-3-fix1-brief.md`；本轮做 C1、I1–I4、M1–M9、M11，M10（`NodeItem::shape()` 圆角命中区）按裁定不做、留终审分诊。**C1（Critical，UAF/double free/画布卡死）**：拖线途中按右键，`itemAt` 会命中临时连线（z=3、`shape()` 10px 带），菜单「删除连线」把它 delete 掉却不置空 `m_pTempWire`；而模态菜单又吃掉了左键抬起、`finishTempWire` 永不执行，随后 `mouseMoveEvent` 只判指针非空不看 `buttons()`，对已释放对象 `setLooseEnd()`，再来一次 `cancelTempWire` 就是 double free；即使不点删除，也会留一条永远跟随光标的虚线并一路吞掉基类调用让平移/框选全失灵。三处堵：`contextMenuEvent` 首行无条件 `cancelTempWire()`；`deleteWire` 开头 `pWire == m_pTempWire` 时走正规回收并直接返回（临时线没有对应 FlowEdge，两端名字都是空串）；`mouseMoveEvent` 开头按 `buttons()` 自愈——临时连线与中键平移都以"键还按着"为前提，而抬起事件会因右键菜单/模态框/Alt-Tab/在窗口外松手而走丢。**I1**：新增 `focusOutEvent`，焦点一走就把空格平移、中键平移、临时连线三个瞬时态一起复位——否则 `keyReleaseEvent` 收不到，`m_bSpacePan` 永真、`dragMode` 卡在 `ScrollHandDrag`，`mousePressEvent` 里端口拉线那一支被 `!m_bSpacePan` 挡死，用户从此再也连不出线且无法自行恢复。**I2 + M9**：`setBrief`/`clearBrief` 先把 (状态, 第一行, 第二行) 算到局部量，与成员逐一比对，三项全同直接返回（`WireItem::setDownstreamNg` 早有同款守卫，节点侧当初漏了）；同时把两个 `QFont` 与三段省略后的文字缓存成成员，只在构造/改名/`setBrief` 内容变化/换主题时由 `rebuildTextCache()` 重算一次，`paint` 里不再新建字体、不再跑 `elidedText`——设计 §11 的上百节点 × 20 fps 下这是纯浪费；`repaintTheme()` 相应改为对 `NodeItem` 调新增的 `refreshTheme()`（换主题可能换字族/字号，只重画不重排版会让偏宽的字溢出卡片），其余图元仍走 `update()`。**I3**：`FlowCanvasModel` 新增 `setNodeParams(strName, params)`（节点不存在返回 false；逐键 `set` 保留目标节点原有的其它键；草稿阶段不做类型校验，把关留给 `Flow::validate` 与逐键 `setParam`），画布「粘贴参数」改调它，替掉原来 `const_cast` 掉 `flow()` 的 const 直接写 `m_flow` 那条违反"每个写动作都经模型"的旁路。**I4**：锁定期补拦「粘贴参数」（ROI 本身就是 `params` 里一个键，粘贴会覆盖正在编辑的框）与「自动布局」（会在 ROI 浮层底下把场景整体换掉）；并把评审 Minor 5 的更干净做法一并做了——`setSelectionLocked(true)` 直接切 `NoDrag`，从源头堵住框选，不再靠 `restoreLockedSelection` 事后退回、连发一串同文案 `rejected` 刷屏（新增私有 `restoreIdleDragMode()` 统一"当前该有的静止手势"，三个调用点共用）。**Minor**：M1 多选删除整段包 `QSignalBlocker(scene())`、末尾补一次 `viewport()->update()` 与手工 `onSelectionChanged()`，不再中途朝宿主发指向"马上也要被删掉的那个节点"的 `nodeSelected`；M2 连线落点就是起点那张卡片时静默返回（最常见触发是"在输出端口上按下又原地抬起"这一次普通点击，原来会毫无来由地弹一条「自环」）；M4 `Esc` 放弃正在拉的线（无临时线时不吃这个键，交回基类）；M5 `fitAll` 把缩放夹回 `[0.25, 1.0]` 两头都管，并改用 `setTransform` + `centerOn`（原来只夹上限、且 `resetTransform()` 顺手把居中也丢了，小图被顶到左上角；不能用 `scale()`——本视图变换锚点是 `AnchorUnderMouse`，程序化缩放会以鼠标当前位置为轴）；M6 `F`/`Delete`/`Space`/`Esc` 只在 `modifiers() == NoModifier` 时响应（`keyReleaseEvent` 刻意不查修饰键，否则"先按 Shift 再松空格"会让平移态永久卡住）；M7 三处行尾注释补到两空格；M8 中键平移光标改设在 `viewport()` 上（外层视图的光标会被视口盖住）。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **201 passed + 1 skipped**（较基线 200+1 净增 1 条 `setNodeParams` 用例），2633 断言全过；无头 `--frames 20 --fps 20` 仍 `result=ok`。`.tmp_test/u1b-t3fix/`（已整目录删除）一次性冒烟程序（按简报要求**不合成拖放事件**，右键菜单走键盘导航 Down×n + Enter——`QAction::trigger()` 只发信号、不会让 `QMenu::exec()` 退出，也就走不到 exec 之后的分派代码）四场景全绿：拖线途中右键时菜单内容是「适配全图/自动布局」（空白菜单，证明收线发生在 `itemAt` 之前）、菜单关闭后连线数回到基线 1、之后移动鼠标无跟随虚线且不崩、框选仍能选中「找圆」；失焦后 `dragMode` 由 1 复位为 2 且重新获得焦点后能正常拉线（模型边 1→2）；`setBrief` 首次 paint=1、同值再调 paint 仍=1（`scene.changed` 计数 2→2 未增）、只改耗时 paint=2、`clearBrief` paint=3、再 `clearBrief` 仍=3；锁定期 `dragMode=0(NoDrag)`，右键「粘贴参数」「自动布局」分别被拒且 `modelChanged` 增量为 0、「找圆」X 坐标 560 不变，解锁后同一项放行、`modelChanged` +1。另测 M2（端口原地点一下 `rejected` 为空）、M4（Esc 后临时线消失）、M5（`fitAll` 后缩放 1）、M6（Shift+Delete 不删节点）均如预期。

### 07:22 - 工具箱/顶栏/预览条三件
- **修改文件**: `src/09界面/编辑器/ToolBox.h`（新增）, `src/09界面/编辑器/ToolBox.cpp`（新增）, `src/09界面/编辑器/EditorToolBar.h`（新增）, `src/09界面/编辑器/EditorToolBar.cpp`（新增）, `src/09界面/编辑器/PreviewStrip.h`（新增）, `src/09界面/编辑器/PreviewStrip.cpp`（新增）, `src/09界面/运行画面/TriggerModeText.h`（新增）, `src/09界面/主题/DotIcon.h`（新增）, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/主题/Theme.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestToolCatalog.cpp`
- **修改类型**: 新增 + 重构抽取
- **修改内容**: U1-b Task 4——流程编辑器三个周边控件 + 两处共用头抽取。`ToolBox : QWidget`（对外基类按简报 Produces 精确匹配，内部私有 `ToolBoxTree : QTreeWidget` 才重写 `mimeData()/startDrag()`，MIME 复用 `FlowCanvas::kMimeToolType`、`Qt::CopyAction`）：按 `ToolCatalog::all()` 分组（线性归类不假设目录连续分段），一级类别可折叠、二级 `dotIcon(categoryColor)+strDisplay+Qt::UserRole=strType`，Template 缺省隐藏（`setHiddenTypesShown`），搜索框大小写不敏感过滤、类别全空一并隐藏。`EditorToolBar : QWidget`（同 TopBar 风格与分层）：工位下拉（单工位禁用、首项显式补发 `stationChanged`，同 RailBar 既有约定）、「应用到运行」高亮（`setProperty("primary",...)+style()->unpolish/polish`，`Theme.cpp` 按钮段 `.arg()` 链尾追加 `%10=colorOnAccent`、复用既有 `%8=colorPrimary`，不改 `%1-%9` 原编号）、提示区 5 秒自清 `QTimer`。`PreviewStrip : QWidget`：内嵌独立 `HalconView`（`view()` 借给 `EditorWindow` 做 ROI/训练）、`showRecord` 先过滤后画、摘要用 `checkItemRows` 取该节点「名 实测 判定」`·` 连接（无检查项「—」）、确定/取消只转发信号不自调 `endRoiEdit`、冻结按钮直接对自己的 view 生效同时仍发 `freezeToggled`。两处抽取：`TriggerModeText.h`（原 `RunWindow.cpp` 内 `triggerModeCn`，入参改直收 `TriggerMode`）、`主题/DotIcon.h`（原 `RailBar.cpp` 文件内 `dotIcon()`，inline 头文件后缓存全程序共享供 `ToolBox` 复用），两处调用点等价性以 GUI 截图逐像素目视核对确认无变化。**偏离**：`EditorToolBar`「方案名 chip」按版面摆出但未加 setter——Produces 接口与 Task 5 消费清单均未列，Task 5 窗口标题已显示方案名，先占位留待以后需要时补。**验证**：`cmake --build --preset debug` 零警告；`quartz_tests.exe` 200 passed + 1 skipped（较基线 199+1 净增 1 用例），2623 断言全过；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；12 秒 GUI 冒烟（`recipes/default.json`）新增日志 31 行零 `[ERROR]`、`logs/crash/` 无新目录，DPI 感知截图（2422×1406）与入库 `u1a-run-dark.png` 逐区域目视比对左栏圆点与顶栏「工位1 · 连续」像素级未变；`.tmp_test/u1b-t4/` 一次性冒烟程序验证三个新控件独立渲染行为（分类/隐藏/过滤计数、primary 高亮、摘要格式化、冻结按钮态）均符合预期，任务结束已整目录删除、根 `CMakeLists.txt` 临时引用行已回退。
- **关联功能**: U1-b 流程编辑器 Task 4（三控件供 Task 5 `EditorWindow` 组装消费；`ToolBox` 依赖 Task 3 `FlowCanvas::kMimeToolType`）

### 06:32 - 画布场景层：节点、连线、交互
- **修改文件**: `src/09界面/编辑器/NodeItem.h`（新增）, `src/09界面/编辑器/NodeItem.cpp`（新增）, `src/09界面/编辑器/WireItem.h`（新增）, `src/09界面/编辑器/WireItem.cpp`（新增）, `src/09界面/编辑器/FlowCanvas.h`（新增）, `src/09界面/编辑器/FlowCanvas.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: U1-b Task 3 流程编辑器画布的场景层，消费 Task 2 的纯模型 `FlowCanvasModel`，自身不存任何流程数据。`PortItem : QGraphicsEllipseItem`——卡片左右两侧直径 10 的连接圆点，外接矩形以原点为中心（`centerScenePos()` 直接退化成 `scenePos()`，连线端点取值不必再算半径偏移），悬停放大到 14 同时放大命中区，`paint()` 里现取令牌不缓存、不调基类（在 paint 里 `setPen/setBrush` 会触发 `update()` 无限重绘）。`NodeItem : QGraphicsObject`（要发信号故用 QObject 派生）——150×(24+44) 的 N1 卡片，圆角 6，标题条按 `ToolCatalog::categoryColor` 着色、文字 `colorOnAccent` 加粗并按 `QFontMetricsF` 中间省略，体内两行 `colorTextDim`（状态词 + 「12.3 ms」，格式与 `RailBar` 逐字对齐），1.5px 状态边框内缩半个笔宽、选中再画 2px `colorSelected` 外框、成环高亮 2px `colorNg` 压在最上；`setBrief` 判据与 `RailBar::nodeColor()` 同一套（Timeout→琥珀、`status==Ok && bOk`→绿、其余→红）；`itemChange(ItemPositionHasChanged)` 只发 `moved` 不做重活，双击标题条才发 `renameRequested`。`WireItem : QGraphicsPathItem`——三次贝塞尔，控制点水平伸出量 `max(60,|dx|)*0.5`、两端与端点同高保证水平进出；`shape()` 用 `QPainterPathStroker` 加宽到 10 才点得中，`boundingRect()` 改为按控制点框外扩 6（基类按 `pen().widthF()` 外扩，而本类画笔是 paint 里的局部对象、从不写回成员，基类拿到的永远是默认笔宽）；配色优先级 选中 > 下游 NG > 常态，下游 NG 排除 Timeout。`FlowCanvas : QGraphicsView`——`rebuildScene()` 先清空全部指向旧图元的成员再 `scene()->clear()`（整段 `QSignalBlocker`），重建后用 `m_mapBriefs` 复原运行态配色并尽量延续选中（节点没了才补发一条空 `nodeSelected`）；拖放认 MIME `application/x-quartz-tooltype`（常量公开给 Task 4 的 ToolBox 引用，避免两边各写一遍字面量）；从输出端口拖出临时虚线、松手命中输入端口或卡片体即调 `connect`，被拒时发 `rejected` 并对 `pCycleNodes` 闪 800 ms 红框，任何情况都先无条件收掉临时线；`Delete` 删选中节点（连带删边，先删线后删节点——`WireItem` 持有端口指针而端口是节点的子图元）与连线，用 `QSet` 剔重防二次 delete；滚轮先把目标绝对比例夹到 `[0.25,3]` 再换算相对倍率（直接夹相对倍率会在边界反复越界回弹）、`AnchorUnderMouse`；空格切 `ScrollHandDrag`、中键自己算滚动条逐帧差分平移（与按下点比会越拖越偏）；`drawBackground` 自绘底色 + 16px 网点（缩放 <0.5× 不画，宽度 0 的 cosmetic pen，一次 `drawPoints` 批量画）；节点拖动期间只同步坐标与连线，`modelChanged` 留到鼠标释放补发一条（`dirty()` 是整份 Flow 序列化比对，每像素触发会打爆）；锁定期把选中原地退回并额外拦下删除与改名。**验证**：`cmake --build --preset debug` 零警告零错误（强制重编三个 .cpp 后对整份构建日志 grep `warning`/`error` 计数均为 0）；`quartz_tests.exe` **199 passed + 1 skipped**（本任务不增用例，与基线一致），2618 断言全过；无头 `--frames 20 --fps 20` 仍 `result=ok`。界面类无自动化用例，另在 `.tmp_test/u1b-t3/`（任务结束已整目录删除）搭了一个链 `quartz_ui` 的一次性冒烟程序，用合成事件跑通 15 组观察：初始重建 3 节点/2 连线/6 端口、拖放建节点与去重命名（第二个卡尺→「卡尺 2」）、连线成功（拖拽中场景确有 1 条临时线）、成环拒绝（`连线会成环`，边数不变、临时线零残留）、自环拒绝、松在空白不提示、拖动 5 步只发 1 条 `modelChanged` 且模型坐标与图元坐标一致 (290,240)、缩放夹到 3/0.25、F 适配后复位 1、空格切换 dragMode 1↔2、锁定期改选被原地退回且 Delete 被拒、删节点连带删边、`rebuildScene` 保留选中且不发多余 `nodeSelected`、深浅两套主题各截一图（深色下 OK 绿框/NG 红框/超时琥珀框、NG 下游连线变红而超时下游保持蓝、成环红框与网点背景均如实呈现）。
- **关联功能**: U1-b 流程编辑器 Task 3（画布场景层，供 Task 5 `EditorWindow` 装配；Task 4 `ToolBox` 按 `FlowCanvas::kMimeToolType` 发拖放负载）

### 06:02 - U1-a 结项与 HANDOFF 刷新
- **修改文件**: `HANDOFF.md`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 修改
- **修改内容**: U1-a 修复波轮 2（`98cbeba`）复审 Approved，切片结项；HANDOFF 覆盖重写为「U1-a 结项、U1-b T1/T2 完成、T3 进行中」；顺手订正复审指出的两处测试注释笔误（`TestSignalBridge.cpp` 纪元闸用例 ① 的数字与 ② 的措辞），不动断言
- **关联功能**: U1-a 收口 / U1-b 执行

### 05:44 - U1-a 终审修复波轮 2：时延纪元闸、告警圆点、图标按 DPI、用例守卫、文档收口
- **修改文件**: `src/07适配层/SignalBridge.cpp`, `src/01视觉内核/abi/Frame.h`, `src/tests/TestSignalBridge.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/tests/TestViewGeometry.cpp`, `src/tests/TestTheme.cpp`, `docs/验收记录-U1a.md`, `HANDOFF.md`, `docs/images/u1a-run-dark.png`（重截）
- **修改类型**: 修复 + 用例新增 + 文档
- **修改内容**: opus 对上一波（`6dd7f14`）复审 14 项全对，仅 1 项阻塞（D10），控制端裁定轮 2 收口，简报 `.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/fix-round2-brief.md`。**必修 1（D10 阻塞项）**：`SignalBridge.cpp:35-36` 判定块端到端时延 `nLatencyUs` 补时钟纪元闸——`nDoneTsUs` 是 `foundation::nowUs()`（steady_clock），但 `nFrameTsUs` 在插件相机路径上是厂商时间戳（`HikCamera.cpp`→`PluginCamera.cpp:502`→`FrameBuilder.cpp:77`→`StationRunner.cpp:198`），`PluginCamera.cpp:513-520` 已裁定两者不同源、差值可正可负；改为 `nDelta=nDoneTsUs-nFrameTsUs` 后加双重闸门（`bHasFrame && nDelta>=0 && nDelta<60'000'000`），任一不满足落回既有的 0 占位，彻底解法（`FrameBuilder` 另存同源 `nowUs()` 采集时刻）留 U1-b/S2。**必修 2**：`Frame.h:15` 附近的 `nTsUs` 字段注释订正——原文声称「单调时钟微秒」对假相机/SimCamera 成立，插件相机存的是厂商时间戳，纪元不保证一致。**必修 3**：`TestSignalBridge.cpp` 新增一条用例钉住闸门四分支（正常放行 5000us / 超时无帧归零 / 负差值归零 / 超 60s 归零），四条子断言全过。**顺手 4**：`RailBar.cpp` 的 `paintAlarm()` 告警圆点原引 `colorNg`（红），但背景本身就是 `colorNg` 红底，红底红点不可见，改用 `colorOnAccent`（白）。**顺手 5**：`RailBar.cpp` 内一处描述"圆点用文本前缀「●」"的过期注释（Ruling 9 修复后已不成立）改写为指向 `dotIcon()`。**顺手 6**：`dotIcon()` 补 DPI 感知——原先固定画 12×12 物理像素的 `QPixmap`，150% 缩放下等效只有 8 逻辑像素大，改为接收调用方传入的 `dpr`（`RailBar` 五个方法各自用 `devicePixelRatioF()`），`QPixmap` 物理尺寸按 `qRound(12*dpr)` 放大、`setDevicePixelRatio(dpr)` 后仍用逻辑坐标 `drawEllipse(1,1,10,10)` 作画（Qt 标准高 DPI 图标写法），缓存键从 `QRgb` 扩成 `QPair<QRgb,int>`（dpr 量化到百分位）；`paintUnrun/paintNormal/paintAlarm` 三个 sink 与 `setStationState/setStationAlarm/setNodes/setNodeNames/repaintTheme` 五处调用点全部串起 `dpr` 参数。**顺手 7**：`RailBar.cpp` 与验收记录 Ruling 9 行措辞订正——"图标不受选中态改色"改为"只被约 30% 主色淡化（`QIcon::Selected`），不再被整体替换成文字色"（像素实测：选中行圆点 `RGB(23,114,90)` 恰好是 0.7×`colorOk`(15,122,58)+0.3×`colorPrimary`(43,95,168) 的精确混合，与订正后措辞逐位吻合）。**顺手 8**：`TestViewGeometry.cpp`/`TestTheme.cpp` 的 `QSettings` 临时作用域收尾从"函数体末尾手动两行"改成局部 RAII 守卫（`struct SettingsRestore{~SettingsRestore(){...}} guard;`），避免中途 `REQUIRE` 失败（doctest 抛异常）导致手动还原被跳过、污染同进程后续用例；`TestViewGeometry.cpp` 的局部 `QTemporaryDir` 同步提为文件级 `static`（同 `TestTheme.cpp` 既有写法）。**顺手 9**：验收记录 §5 第 4 条"同一帧同一组数值"改"同一组 NG 参数、另一次运行"（两张截图耗时 9ms/7ms 不同，本就不是同一帧，订正措辞）。**记录 10**：验收记录 §6 遗留补两条（冻结作用域未覆盖左栏节点行；`dotIcon()` 函数级静态 `QHash` 在 `QApplication` 析构之后才析构的理论风险，`aboutToQuit` 清空留 U1-b）。**记录 11**：验收记录 §4 补复审轮 1 结论与轮 2 提交指引（不写死 sha，防 `--amend` 之后与文档不符）；`HANDOFF.md` §1 同步补一句。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **199 passed + 1 skipped**（较基线 198 净增 1 用例），2618 断言全过；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒（`recipes/default.json`，深色），`stillRunningAfter12s=True`，`quartz.log` 新增 31 行均 `[INFO]`/`[WARN]`（既有示例图片尺寸警告，与本次改动无关）、零 `[ERROR]`，`logs/crash/` 无新目录。截图 `u1a-run-dark.png` 重截（2422×1406，同一套 DPI 感知手法），像素级 A/B 对比旧图（`git show HEAD` 取出）证实修复方向：非选中节点行圆点旧图沿一条扫描线峰值仅 `(16,115,57)`（未达 `colorOk` (15,122,58) 的 94%，全程无一像素完全饱和），新图同一扫描线有 6 像素连续精确等于 `(15,122,58)`，DPI 感知前"从未真正显示满目标色"、感知后"有稳定实心核心"的差异有量化证据；选中行圆点两图在测得扫描线上均能到达饱和（圆心附近本就不受边缘模糊影响，与理论一致，如实记录不夸大差异）。
- **关联功能**: U1-a 终审修复波收口（本切片最后一次代码改动，闸门通过后进入结项）

### 05:09 - FlowCanvasModel 画布纯模型与 colorOnAccent 令牌（U1-b Task 2）
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h`（新增）, `src/09界面/编辑器/FlowCanvasModel.cpp`（新增）, `src/09界面/主题/ThemeTokens.h`, `src/09界面/主题/Theme.cpp`, `src/09界面/运行画面/VerdictBlock.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestFlowCanvasModel.cpp`（新增）, `src/tests/TestTheme.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 + 修改
- **修改内容**: 新增流程编辑器画布的纯模型 `quartz::ui::FlowCanvasModel`（不依赖 QGraphicsScene，可离屏测）：`load` 载入草稿并记基线，节点数≥2 且全部坐标为 (0,0) 时先 `autoLayout()` 再记基线；`addNode` 名字用显示名去重（已占用依次追加" 2"/" 3"…），参数按 `ToolRegistry::paramSpecs(type)` 缺省值预填（`Button` 类型跳过）；`removeNode`/`renameNode`/`disconnect`/`moveNode` 各自处理"对象不存在"的安静失败或拒绝；`connect` 拒绝自环/重复连线，成环时（试加边后 `Flow::topoOrder` 节点数对不上）撤回该边并用模型自己独立复刻的 Kahn 剪枝（反复摘入度为 0 的节点，剩下的就是环上及其下游）算出 `pCycleNodes`——不解析 `topoOrder` 失败时的错误文案，也不用"全部节点减拓扑序"这个在成环时恒等于全部节点的错误算法；`autoLayout` 按拓扑深度分层（`depth=前驱 depth 最大值+1`，`dPosX=40+depth*200`，同层按拓扑序编 row，`dPosY=40+row*120`）；`dirty()` 用 `Flow::toJson()` 深比较，核实其确实序列化了 `pos.x/y`，坐标变化能被正确捕捉，未需要额外维护一份坐标基线。`ThemeTokens` 加 `colorOnAccent`（彩底之上的文字色，两套主题都 `#FFFFFF`），收拢 `Theme.cpp`（`QPalette::HighlightedText`、QSS 里 `QTabBar::tab:selected` 与三个 `::item:selected` 选择器新增 `%9`/`%6` 占位）、`VerdictBlock.cpp`（大字+小字两处）、`RailBar.cpp`（告警行）合计 6 处原来各自写的 `Qt::white`/`color: white` 字面量，视觉结果不变。TDD：先加三条 `FlowCanvasModel` 用例与 `TestTheme` 两条 `colorOnAccent` 断言，编译失败于 `TestFlowCanvasModel.cpp(3,10): error C1083` 缺 `FlowCanvasModel.h`、`TestTheme.cpp(37)` 两处 `error C2039` 缺 `colorOnAccent`（RED）；实现后全部转绿。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **198 passed + 1 skipped**（较基线 195 净增 3 用例），2613 断言全过（含新增 33 项 `FlowCanvasModel` 断言与 2 项 `colorOnAccent` 断言逐条核对）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒（`recipes/default.json`），`stillRunningAfter12s=True`（非自崩），`quartz.log` 新增 31 行均为 `[INFO]`/`[WARN]`（既有的示例图片尺寸不符警告，与本次改动无关）、零 `[ERROR]`，`logs/crash/` 全程无新目录。
- **关联功能**: U1-b 流程编辑器 Task 2（画布纯模型层，供 Task 3 `FlowCanvas` 场景层消费；`colorOnAccent` 收拢 U1-a 终审遗留的白字字面量）

### 04:50 - Solution::replaceFlow 整段替换工位流程（U1-b Task 1）
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/tests/TestSolutionReplaceFlow.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 给 `Solution` 加 `FlowChangedFn` 回调类型与 `replaceFlow(strStation, flow, registry, pErr)`——先查工位存在、再用 `Flow::validate` 带注册表校验结构与类型，通过才整段替换该工位的 `flow`、置脏并同步回调 `flowChanged(strStation)`；校验失败（成环/节点类型未登记/工位不存在）原方案一字节不动、不置脏、不回调。TDD 先写 `TestSolutionReplaceFlow.cpp` 两条用例确认编译因缺方法失败，再实现转绿。全量 `quartz_tests.exe` 195 passed + 1 skipped（较基线净增 2 用例），`cmake --build --preset debug` 零警告，无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`
- **关联功能**: U1-b 流程编辑器 Task 1（模型层，供后续编辑器窗口与组合根接入）

### 04:45 - U1-b 计划预检订正
- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`
- **修改类型**: 修改
- **修改内容**: 预检扫描核对 `ParamSet.h` 后把 Task 2/Task 3 两处 `params.insert` 订正为真实接口 `params.set`；Task 5 ROI 编辑补「预览份额拉到一半、收尾还原」（设计 §6.4）
- **关联功能**: U1-b 计划

### 04:43 - U1-b 流程编辑器实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`
- **修改类型**: 新增
- **修改内容**: 按 U1 设计 §6/§7/§9 写 U1-b 计划：7 个任务（`Solution::replaceFlow` + 回调、`FlowCanvasModel` 纯模型与 `colorOnAccent` 令牌、`FlowCanvas` 场景层、`ToolBox`/`EditorToolBar`/`PreviewStrip`、`EditorWindow` 组装含 ROI 编辑链与训练链恢复、组合根接线与运行画面联动、收尾）；Global Constraints 写入 U1-a 终审的五条硬性交接（参数编辑入口、ROI 在图编辑、训练链、只读参数页签刷新、关窗自动存）与「每个新控件深浅截图入库」
- **关联功能**: U1-b 流程编辑器（计划，未开始执行）

### 04:36 - U1-a 整链 opus 终审修复波：选中行/判定块对比度、运行态心跳、冻结同源、圆点图标、触发模式中文、用例补齐、文档收尾
- **修改文件**: 代码/用例/截图（提交 `6dd7f14`）——`src/09界面/主题/Theme.cpp`, `src/09界面/运行画面/{VerdictBlock,RailBar,CheckItemTable,PropertyPanel,RunWindow.h,RunWindow.cpp,StatusFooter.h,StatusFooter.cpp,StatsPanel,HalconView}.cpp`, `src/07适配层/{RecordView.h,SignalBridge.cpp}`, `src/tests/{TestCheckItemRows,TestTheme,TestViewGeometry}.cpp`, `docs/images/u1a-run-{dark,light,ng-dark}.png`（重截）+ `docs/images/u1a-run-ng-light.png`（新增）；文档（本次提交）——`docs/验收记录-U1a.md`, `src/09界面/README.md`, `docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`（补执行后记）, `HANDOFF.md`（覆盖重写）
- **修改类型**: 修复 + 用例新增 + 文档
- **修改内容**: opus 对 U1-a 分支（`e876b0c..1ad3a04`）做整链终审，结论 Ready with fixes（0 C / 6 I / 12 M），加控制端自查 2 项（RailBar 圆点选中态盖色 Ruling 9、检查项表/属性面板只读表未禁选中）与 T5 收尾文档评审 3 项，合并成唯一一波。**A（Ruling 9）**：`RailBar` 工位/节点圆点从「●」文字前缀改画 `Qt::DecorationRole` 图标——`QStyledItemDelegate` 画选中行只把 `ForegroundRole` 换 `HighlightedText`，`DecorationRole` 不受影响；新增文件内静态 `dotIcon(const QColor&)`（12×12 `QPixmap` 透明底+抗锯齿实心圆，按 `QRgb` 缓存到 `static QHash`），`paintUnrun/paintNormal/paintAlarm` 及 `setNodes()`/`repaintTheme()` 两处节点着色循环统一改用，文本去掉「● 」前缀，列表 `setIconSize(QSize(12,12))`。**B**：`CheckItemTable`/`PropertyPanel` 的只读表补 `setSelectionMode(NoSelection)`+`setFocusPolicy(NoFocus)`（同根因：选中底盖 NG/缺值行色；`PropertyPanel` 本身没有整行背景色可盖，但选中高亮从无 `itemSelectionChanged` 订阅、纯视觉噪音，两种模式下都关不影响列 1 编辑器交互）。**D1（I1）**：`Theme.cpp` 的 `QPalette::HighlightedText` 由 `colorText` 改 `QColor(Qt::white)`（浅色主题下选中行对比度约 2.4:1），`item:selected` QSS 规则加 `color:white` 双保险。**D2（I2）**：`VerdictBlock` 小字（件号/耗时）随大字同一个 `bColoredBg` 判据改白色。**D3（I3）**：`RunWindow` 构造函数新增 1 秒 `QTimer` 独立心跳，`if(m_fnIsRunning) m_pTopBar->setRunning(...)`——补上装配器自行停机、`onFlushed` 从此不再执行时顶栏运行态 chip 无法自纠的缺口。**D4（I4）**：冻结语义收紧为「本帧三件（判定块/检查项表/底栏件号与节拍）随图像冻住，底栏跨帧累计照常走」；`onFlushed` 在工位早退之后判冻结，为真只调新增的 `StatusFooter::setCumulative(nPass,nNotOk,nDropped)` 就 return；`TopBar::freezeToggled` 由直连 `HalconView::setFrozen` 改接 `RunWindow::onFreezeToggled`，解冻时调新抽出的 `replayStationFromCache()`（原 `onStationSelected` 缓存命中分支，两处共用）让图像与右栏一起追上最新缓存记录；`HalconView.cpp` 冻结注释改写新语义。**D5（I5，Ruling 11）**：不改 `RailBar`，左栏相机行缺口记入验收记录遗留。**D6（I6）**：`HANDOFF.md`/验收记录各补三句能力缺口（参数编辑入口不可达、`PropertyPanel::refresh()` 无人调用、`closeEvent` 自动存是死逻辑），U1-b Global Constraints 三条硬约束写入 HANDOFF §3。**D7（m1）**：`RunWindow.cpp` 文件内静态 `triggerModeCn()` 映射触发模式中文（连续/硬触发/软触发/通信），不改 `Station.h/.cpp` 持久化英文名。**D8（m2）**：`StatsPanel::setRowAlarm` 红改令牌 `colorNg`，深色主题下 `.lighter(170)` 提亮（填充色令牌直接当文字色对比度不够）。**D9（m4/m5/m6/m7）**：`TestCheckItemRows` 补 `bOk=true`+NaN 强制 NG（钉住 `GeoCalcTool.cpp:199-209`/`OcrTool.cpp:211-215` 依赖的交叉验证不变量）与 `formatRange` 双不限带非空单位不接单位两条用例；`TestTheme` 的 `QTemporaryDir` 提文件级 `static`，用例末尾补 `setDefaultFormat(NativeFormat)`+`setSettingsScope("Quartz","Quartz")` 还原；`TestViewGeometry` 显式 `apply(ThemeKind::Dark)` 后对 `darkTokens()` 具体值断言（同款临时 `QSettings` 作用域保护，避免污染真实注册表）。**D10（m3，Ruling 12）**：`RecordView` 新增 `nLatencyUs`（spec §5 定义 `nDoneTsUs-nFrameTsUs`），`SignalBridge.cpp` 填值时对 `bHasFrame=false` 的超时记录防御性归零（否则 `nDoneTsUs-0` 会算出约 10^15 us 的荒谬大数——简报字面公式未考虑这个边界，本处偏离并在报告里说明），`RunWindow`（`onFlushed` 与 `replayStationFromCache`）判定块两处改用它，底栏节拍仍用 `nTotalUs`。**D11（m8/m9/m10）**：README `ToolCatalog` 段落订正为「无生产消费者，仅 `TestToolCatalog` 覆盖」；`HalconView.cpp::resizeEvent` 的 `deviceExtent()` 提取成局部变量 `szDev`，与 `event()` 写法统一；U1-a 计划文档末尾补执行后记（任务提交表、5 条与计划的偏差、闸门数字）。**截图**：四张（深色/浅色 × OK/NG）用 `SetProcessDPIAware`+`EnumWindows`（按 PID，不按标题字符串）+`GetWindowRect`+`CopyFromScreen` 重截/新增，NG 方案 `.tmp_test/u1a-fix/ng.json`（Caliper `min/max` 推到 100/200，比只改窄 `max` 更稳——实测过窄改到 20/15 仍有 15 帧里 2 帧因真实测量值波动侥幸判 OK）；`System.Drawing.Bitmap` 像素直方图核对选中行圆点色随状态变化（不再沿用被 Ruling 9 污染的旧证据）。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **193 passed + 1 skipped，2561 断言全过**（较修复前 191+1/2555 净增 2 用例/6 断言）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟四次（深色 OK 满 12 秒兼正式冒烟 + 其余三次各 6 秒），`logs/quartz.log` 新增 124 行逐行核对无 `[ERROR]`，`logs/crash/` 全程无新目录（均以 `Stop-Process -Force` 结束，非自然退出，如实注明）。**文档**：验收记录新增「§4 终审（opus）」（Important I1–I6、Minor m1–m11 逐条一句话+处理、控制端自查 2 项、T5 收尾文档评审 3 项、D12 分诊表），§1 数字重填，§2 Ruling 5「代价若错」改「（台账未记）」，§3 T3 行补「3 遍稳定」，§5（原§4）人工验收清单第 2/4 条换新截图像素实测，§6（原§5）遗留增删，§7（原§6）环境备注更新；HANDOFF.md 覆盖重写（终审已做、U1-b 三条硬约束、发现另一会话已建 `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md` 但内容未核实）。全程只 `git add` 本任务实际改动的具体路径，两次提交前各 `git diff --staged --stat` 核对；`.tmp_test/u1a-fix/`（含截图脚本、NG 方案、crop 临时图）任务结束整体删除。
- **关联功能**: U1-a 界面重构收尾（选中态对比度、冻结/判定同源、运行态诚实性、判定块耗时语义、界面测试覆盖）

### 03:21 - U1-a Task 5：收尾——验收记录、README 核对、HANDOFF 覆盖重写
- **修改文件**: `docs/验收记录-U1a.md`（新增）, `src/09界面/README.md`, `HANDOFF.md`（覆盖重写）；新增 `docs/images/u1a-run-ng-dark.png`
- **修改类型**: 新增/修改（纯文档，未改任何 `.cpp/.h/CMakeLists`）
- **修改内容**: U1-a 切片收尾任务。**验收记录** `docs/验收记录-U1a.md`：结构照 `docs/验收记录-S2b.md`，含 §1 结果一览（本任务实测重跑 `quartz_tests.exe` 复核 191 passed/0 failed/1 skipped、2555 断言全过，与 T4 修复轮 1 落盘数字逐位一致；无头 `--frames 20 --fps 20` 复核 `pass=20 result=ok`）、§2 控制端裁定（Ruling 1–7，抄自台账 `progress.md`）、§3 评审链（T1–T3 sonnet Approved，T4 首轮 opus Needs fixes→13 项修复轮 1→sonnet 复审 Approved）、§4 十四条人工验收清单（8 ✅ 附截图/源码/像素统计证据，6 ☐ 附操作步骤留给用户）、§5 遗留（①–⑧ 与 M8 逐条抄录、Ruling 3 的 ROI/训练链迁移提醒）、§6 环境备注（注册表键位订正、并行会话纪律、NG 截图生成方法存档）。**NG 帧截图**：复制 `recipes/default.json` 到 `.tmp_test/u1a-t5/ng.json`（`recipes/default.json` 本身未改动），把 Caliper 节点 `max` 从 50 改窄到 20 使「宽度」检查项必然 NG，`quartz.exe --solution` 该临时方案启动 GUI，等约 12 秒后用 `SetProcessDPIAware`+`EnumWindows`（按已知 PID 匹配窗口，规避 Windows PowerShell 5.1 默认代码页读取 `.ps1` 里中文字面量可能被误读导致 `FindWindow` 按标题字符串匹配失败的坑——首次按标题匹配确认 `WINDOW_NOT_FOUND`，改按 PID 枚举后一次成功）+`GetWindowRect`+`CopyFromScreen` 截图，验证判定块红底白字「NG」、检查项表「宽度」行红底 NG（其余三行仍 OK）、左栏工位圆点与「卡尺」「判定」两个节点圆点同步转红后，存入 `docs/images/u1a-run-ng-dark.png`，`Stop-Process` 结束进程并删除 `.tmp_test/u1a-t5/`。判定块字号核验：源码 `ThemeTokens.h:23` `nVerdictFontPt=72`（架构 §10 下限）+ 截图像素量（`u1a-run-dark.png` 物理 2422×1406，「OK」字形边界框高 112 px，按 150% DPI 折算逻辑约 74 px，与 72pt 无衬线字体 cap-height 量级吻合）双重佐证。**README 核对**：`grep` 发现 `主题/` 子目录说明遗漏了 U1-a Task 2 新增的 `ToolCatalog.h/.cpp`（原文只列 `Theme.h/.cpp`、`ThemeTokens.h`，全文零处提及 `ToolCatalog`），补一段说明其静态目录表用途；其余组件表核对与实际目录（`RunWindow`/`ViewGeometry`/`HalconView`/`PropertyModel`/`PropertyPanel`/`RailBar`/`VerdictBlock`/`CheckItemTable`/`TopBar`/`StatusFooter`/`StatsPanel`）逐一一致，未再改动。**HANDOFF.md** 覆盖重写（非追加）：记 U1-a 五任务全部完成（提交号、评审结论）、验收记录路径、"尚无整链 opus 终审，是否补一轮待定"；下一步 U1-b 编辑器计划待写（`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`，Global Constraints 必须含"恢复 ROI 编辑与训练链"）；§3 真机验证三步、S3 前整理提交清单、S3 设计三条原样保留；文末「T1 工具库补齐」节原样保留。**注册表键位订正**（写入验收记录 §6，供以后任何读写 Quartz 注册表设置的脚本/文档参考）：`Theme.cpp` 用 `QSettings("Quartz","Quartz").setValue("ui/theme",...)` 写入，Qt 原生注册表后端把值名里的 `/` 当层级分隔符，实际落点 `HKCU\Software\Quartz\Quartz\ui` 子键下的 `theme` 值，不是 `Quartz\Quartz` 键下字面量 `"ui/theme"`；正确命令 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`（浅）/`/d dark /f`（深）。**验证**：全程未改动 `recipes/default.json`（`git status` 多次复核确认）；提交前 `git diff --staged --stat` 核对只含本任务实际改动的文件。
- **关联功能**: U1-a 切片收尾（验收记录、README 一致性、HANDOFF 交接）

### 02:41 - U1-a Task 4 评审修复轮 1：HALCON 物理像素开窗、五列表格、分割器配比、冻结切工位、chip 与截图重做
- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/CheckItemTable.cpp`, `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/StatusFooter.cpp`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/tests/TestGeoCalc.cpp`（仅改一处注释引用，该文件属 T1 工作流，未碰任何断言/用例逻辑）；重截 `docs/images/u1a-run-dark.png`, `docs/images/u1a-run-light.png`
- **修改类型**: 修复
- **修改内容**: opus 评审 18decf4（U1-a Task 4 RunWindow 五区重组）发现 13 处缺陷，本轮按序全部修复。**I1 HalconView 按物理像素开 HALCON 窗口**（根因，评审截图"图像只填 2/3、其余留白"的直接来源）：`HWindow` 构造（`ensureWindow()`）与 `SetWindowExtents`（`resizeEvent`）原样把 `width()/height()`（Qt 逻辑像素）传给按物理像素解释的 Win32 层，本机 150% 缩放下开出的 HALCON 窗口只有该有面积的 1/1.5；新增私有 `deviceExtent()`（`qRound(width()*devicePixelRatioF()), qRound(height()*devicePixelRatioF())`），两处开窗/改尺寸调用改用它；`wheelEvent`/`mouseMoveEvent` 里 `widgetToImage`/`dScale` 的分子分母一并换算成同一套物理像素基准（比例式本身 dpr 不变量下结果与改前等价，这里是为了不让分子分母以后被拆成两套单位）；新增 `bool event(QEvent*)` 处理 `QEvent::DevicePixelRatioChange`（跨屏拖动到不同缩放比例显示器时补一次 `SetWindowExtents`+`redraw()`，核实过 qtbase 源码这个事件不转发 `changeEvent()`，必须重载 `event()` 本身）；删除构造函数里从未真正画出来过的 `QPalette::Window` 兜底死代码（`WA_PaintOnScreen`+`paintEngine()==nullptr` 下 Qt 不会画它），`ensureWindow()` 里引用它的过期注释一并订正。**I2 CheckItemTable 五列只显示三列**：原来只有 `setStretchLastSection(true)`，其余四列吃 `QHeaderView` 默认 100px，五列合计 500 超过右栏可用宽度；改逐列 `setSectionResizeMode`（序号/实测/合格范围/判定 `ResizeToContents`，检查项 `Stretch`），关横向滚动条。**M1 分割器无拉伸因子且初始尺寸超窗**：`setSizes({180,1200,360})` 合计 1740 超过初始窗口宽度 1600，右栏被压到 330，是 I2 表格显示不全的外因之一；改 `{180,1060,360}`（=1600），补三个 `setStretchFactor`（RailBar/右栏 0，HalconView 1）与 `setCollapsible(1,false)`（图像区不可被拖没）。**I3 冻结中切工位「A 工位的图配 B 工位的判定」**：`TopBar` 新增 `setFrozen(bool)`（`QSignalBlocker` 挡 `toggled`，不回发 `freezeToggled`），`RunWindow::onStationSelected` 开头补 `if (m_pView->frozen()) { m_pView->setFrozen(false); m_pTopBar->setFrozen(false); }`，恢复 S1-b Ruling 14"窗口驱动按钮、按钮驱动视图"语义。**缺陷 3** 相机 chip 空文本占位改「相机 —」（`TopBar::refreshCameraChip`，与 `VerdictBlock`/`StatusFooter` 件号「—」同一套未知占位约定）。**M2** `RailBar::setNodeNames` 开头补 `m_vecLastNodes.clear()`（否则换工位后切主题会用旧工位同名节点的颜色/耗时重画刚播种的灰色新链条）。**M3** 删 `RunWindow::m_nTotal` 及 `onFlushed` 里只为它存在的局部变量 `nBefore`（`grep -rn m_nTotal src` 核实声明外只有一处自增、无第三处读取者，五区布局没有控件展示这个总数，系旧版状态栏基串搬迁时的遗留死状态）。**M4** `StatusFooter::setCounters` 件号 0 显示「件号 —」，与 `VerdictBlock` 同一约定（Frame.h "nPartNo==0=未知"）。**M5** `ViewGeometry::overlayColorName` 单一共享 `static QByteArray` 改按 Ok/Ng/Info 三个枚举值各一个独立静态缓冲（签名不变），消除"共享单缓冲区正确性依赖调用方自律"的隐患。**M6** `TopBar::setRunControlAvailable(false)` 同时隐藏运行态 chip（没有启停能力时不谎报"已停止"）。**M7** `RunWindow::onFlushed` 末尾补 `if (m_fnIsRunning) m_pTopBar->setRunning(m_fnIsRunning())`（装配器自行停止时顶栏 chip 跟着当前选中工位的下一条 flush 同步复位，不再永远停在"运行中"）。**M9** `TestGeoCalc.cpp` 一处注释引用的 `bRowFail = !item.bOk || bNanValue` 在 `CheckItemRows.cpp` 里从未存在过，改引用真实的 `row.strVerdict = (ci.bOk && !bMissing) ? "OK" : "NG"`（`bMissing = std::isnan(ci.dValue)`），只改注释文字，不碰该文件任何断言/逻辑。M8（版本号上屏）按评审结论不做。**订正上一条记录**：01:50 那条"关注点"一节把右栏/底栏空白归因于"沙箱虚拟显示适配器的合成/截屏交互限制"，经本轮排查是误诊——真实根因是（a）当时截图手段未做 DPI 感知，系统 150% 缩放下按物理:逻辑=1:1 截图天然只覆盖窗口逻辑尺寸对应的那部分物理区域；（b）HalconView 当时确实按逻辑像素开 HALCON 窗口（即本轮 I1 修复的问题），图像区域物理尺寸只有应有的 2/3——两者共同造成了当时截图里的大片空白，与虚拟显示适配器/沙箱环境无关，不需要评估 `QWidget::createWindowContainer` 之类的替代嵌入方式。**验证**：`quartz_ui`/`quartz`/`quartz_tests` 三个目标各自 `/t:Rebuild` 强制核对零警告零错误；全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变，本轮无新增自动化用例）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；DPI 感知截图（`SetProcessDPIAware()`+`GetWindowRect`+`CopyFromScreen`，深/浅各一张，物理尺寸 2422×1406）逐项核对：图像铺满中央区无白边、五列表头与四行数据全部可读、右栏判定块/页签与底栏四个 chip 齐全、相机 chip 显示「相机 —」、浅色主题下背景/chip/主题按钮字形（☀ 替换 ☾）均正确反转。截图过程中额外发现并纠正一处执行细节：本轮任务给的浅色截图步骤用 `reg add "HKCU\Software\Quartz\Quartz" /v "ui/theme" ...` 直接写字面值名 `"ui/theme"`，但 `Theme.cpp` 是用 `QSettings(...).setValue("ui/theme", ...)` 写入的——Qt 原生注册表后端把值名里的 `/` 当层级分隔符，实际落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下的 `theme` 值，不是 `Quartz\Quartz` 键下一个字面量叫 `"ui/theme"` 的值；按字面路径写会写到应用程序从不读取的位置，第一次浅色截图因此仍是深色（已发现即改用正确子键路径重截，两张图已核对确认深浅分别正确）。
- **关联功能**: U1-a Task 4 运行画面评审修复轮 1（收尾 U1-a 前的界面缺陷清零）

### 01:50 - U1-a Task 4：RunWindow 五区重组、去浮层、主题接线
- **修改文件**: `src/09界面/运行画面/RunWindow.h`（`git mv` 自 `MainWindow.h`）, `src/09界面/运行画面/RunWindow.cpp`（`git mv` 自 `MainWindow.cpp`）, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/09界面/运行画面/VerdictBlock.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/README.md`, `src/10应用/main.cpp`, `src/tests/TestViewGeometry.cpp`, `src/tests/TestGeoCalc.cpp`, `src/tests/CMakeLists.txt`, `src/07适配层/README.md`, `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/06检测工具/16OCR/OcrTool.cpp`, `src/03相机/AcquisitionWorker.h`；**删除**：`src/09界面/运行画面/PropertyDrawer.h/.cpp`, `src/09界面/运行画面/CheckItemPanel.h/.cpp`（`git rm`）；新增 `docs/images/u1a-run-dark.png`, `docs/images/u1a-run-light.png`
- **修改类型**: 重命名/重构/删除/新增
- **修改内容**: `MainWindow`（S1-b 浮层式）`git mv` 改名 `RunWindow`，改五区固定布局：`QVBoxLayout{ TopBar(高44); QSplitter(H){ RailBar(min140,初始180) | HalconView(拉伸) | 右栏{VerdictBlock(高160); QTabWidget{判定 CheckItemTable/统计 StatsPanel/参数 PropertyPanel(只读)}} }; StatusFooter(高32) }`，`setSizes({180,1200,360})`，标题「Quartz 运行画面」、初始 1600×900、不强制全屏。**删除**：`m_pDrawer/m_pStats` 浮层定位、四个浮动按钮、`layoutOverlayWidgets()`、`resizeEvent` 浮层摆位、`onDrawerButton`、`onViewClicked`；**ROI 在图编辑与训练链整体删除**（`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/trainCurrentNode`、两个确定/取消按钮、`m_bRoiAutoFroze`），迁 U1-b 流程编辑器，`RunWindow.h` 类头注释写明去向；`HalconView` 的 `beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 原样保留（`viewClicked` 信号也保留，只是本类不再订阅——U1-a 起没有可收起的悬浮抽屉）；旧版 `updateRunButton/runStateText/updateStatusBar/showStickyHint` 四个私有方法整体删除，职责下放 `TopBar::setRunning()`/`StatusFooter::setCounters()`/`showHint()` 自己维护；不调 `statusBar()`。**接线**：`onFlushed` 对所有工位无条件更新 `RailBar`/计数缓存，仅当前选中工位再更新 `VerdictBlock`（`bHasFrame?[bOk?Ok:Ng]:Ng`，`nPartNo=pFrame?pFrame->nPartNo:0`）/`CheckItemTable`/`HalconView::showRecord`/`StatusFooter::setCounters`——较旧版「每条 onFlushed 都无条件重刷状态栏」的写法在稳态下等价但省掉非选中工位的多余重绘；`onStationSelected` 从 `m_mapLatest/m_mapCounter` 重播四处或退到 None/清零初始态（不再有 Ruling 14 那套"冻结时切工位自动解冻"逻辑——控制端裁定 `freezeToggled` 单向驱动视图，`TopBar` 没有对外的冻结态设置口，此为已知的小残留：冻结中切到有缓存记录的工位画面暂不更新，直到手动解冻，`clear()` 分支不受影响）；`onNodeSelected` 只更新内容不强制切页签；`TopBar` 四个信号分别接 `onToggleRun`/`HalconView::setFrozen`（直连不经槽）/`Theme::instance().toggle()`（直连）/`editFlowRequested()`（信号转信号），`main.cpp` 暂接一个 lambda 转发到新增公开方法 `RunWindow::footerHint()`；`setRunControl/setStatsProvider/onCameraLinkChanged/onWatchdogAlarm` 保留原逻辑，运行态→`TopBar::setRunning`、相机链路→`TopBar::setCameraLink`+原 `RailBar::setStationAlarm`、看门狗/超时→`StatusFooter::showHint`；停止成功新增调 `VerdictBlock::setIdle()`（本类唯一调用点）。**主题接线**：`RailBar.cpp` 灰/绿/红/琥珀/红底白字五处颜色改令牌（`colorTextDim/colorOk/colorNg/colorSelected`，白字固定字面量同 `QTabBar:selected` 先例），拆出 `stationColor()/nodeColor()` 两个颜色计算函数供首次判定与新增的 `repaintTheme()`（订阅 `Theme::changed`）共用，新增 `m_vecLastNodes` 缓存供节点颜色重算；`setFixedWidth(150)`→`setMinimumWidth(140)`（定宽会顶死分割器初始 180 的诉求）。`HalconView.cpp` 构造函数背景改令牌 `colorImageBg`（原写死 `Qt::black`）+ 订阅 `Theme::changed` 实时更新 `QPalette`；`ensureWindow()` 开窗前调 `HalconCpp::HSystem::SetWindowAttr("background_color", colorImageBg)`（核实 HALCON 文档：`set_window_attr` 必须在 `open_window` 之前调用，对已开窗口不生效，故运行期切主题不会重新触发这一句清屏色，是 HALCON API 形状决定的已知限制）。`ViewGeometry::overlayColorName` 签名不变，实现改按 `tokens().colorOk/colorNg/colorAccent` 现算，用函数局部 `static QByteArray` 存 UTF-8 缓冲区返回 `constData()`（核实 `set_color` 官方文档确认 `#RRGGBB` 是合法颜色串）；`TestViewGeometry.cpp` 三条断言改成对 `Theme::instance().tokens()` 现比对，不再写死 `"green"/"red"/"cyan"`（避免受同进程其它用例切换全局主题单例影响）。`StatsPanel.cpp` 删悬浮期的 `setFixedWidth(360)`+不透明 `QPalette` 三行，作为「统计」页签子部件，`showEvent/hideEvent` 计时器逻辑不变。`VerdictBlock.cpp`（控制端裁定 6）：大字颜色改成底为 `colorOk/colorNg` 时固定 `Qt::white`、None/Idle 灰底才用 `colorText`（浅色主题 `colorText` 压彩底对比度不够）；小字 `nPartNo==0`（Frame.h 既有约定「0=未知」，超时记录没有帧）显示「件号 —」而非「件号 0」。`TopBar.h/.cpp`：`setSolutionName` 加第二参 `strTooltip`（挂「插件 已加载 N 跳过 M」，旧版状态栏基串与悬浮插件表在五区布局里没有容身之处，聚合成方案 chip 的 tooltip）；三处 chip（方案/工位/相机）补 `setTextFormat(Qt::PlainText)`（T3 评审 minor ⑥）。`main.cpp`：`#include "MainWindow.h"`→`"RunWindow.h"`，`QApplication app` 之后立即 `Theme::instance().applyFromSettings()`；`RunWindow window(...)` 替换构造与三处 connect 的类型限定。**清理**：`git rm PropertyDrawer.h/.cpp CheckItemPanel.h/.cpp`；`CheckItemPanel` 的 NaN 强制标红不变量已在 U1-a Task 2/3 迁至 `CheckItemRows.cpp`（`strVerdict=(bOk&&!bMissing)?OK:NG`，与旧 `bRowFail` 等价），`GeoCalcTool.cpp`/`OcrTool.cpp`/`TestGeoCalc.cpp` 三处引用旧路径的注释同步改指向新位置；`SolutionAssembler.cpp`/`TopBar.cpp`/`StatsPanel.h/.cpp`/`HalconView.h/.cpp`/`StatusFooter.h/.cpp`/`PropertyPanel.h/.cpp`/`PropertyModel.h`/`CheckItemTable.h/.cpp`/`AcquisitionWorker.h`/`tests/CMakeLists.txt`/两份 README 里遗留的 `MainWindow`/`PropertyDrawer`/`CheckItemPanel` 字面量引用（多为历史设计注释里的类名提及，非功能代码）全部改写或去标识符化，`grep -rn "MainWindow\|PropertyDrawer\|CheckItemPanel" src/` 清零（`QMainWindow` 属误报，予以保留）。**验证**：`quartz_ui`/`quartz`/`quartz_tests` 三个目标各自强制 `/t:Rebuild` 单独核对零警告零错误（`/W4 /permissive- /utf-8`），增量总装再跑一遍同样干净；全量 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变，本任务无新增自动化用例）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟两次（默认/深色、注册表 `HKCU\Software\Quartz\Quartz\ui`→`theme`=`light`）各 12 s 后 `CloseMainWindow()` 在 8 s 内正常退出、`logs/quartz.log` 新增内容无 `[ERROR]`、`logs/crash/` 无新目录；两张 `PrintWindow`（`PW_RENDERFULLCONTENT`）截图（深/浅）证实标题、TopBar 三个 chip（含触发模式）、RailBar 选中态与配色、HalconView 图像+叠加、主题切换（浅色下背景/chip 边框/文字色全部反转）均按预期渲染，入库 `docs/images/u1a-run-{dark,light}.png`。**关注点（未修复，记录留痕）**：本沙箱截图里右栏（判定块/页签）与底栏在窗口宽度较大时显示为空白——用 `QTimer::singleShot` 直接打印 Qt `geometry()` 证实分割器把空间分给了三个子部件且都 `visible=true`（如 `rightCol=1270,0 330x824`），排除布局逻辑错误；换三种截图 API（`CopyFromScreen`/`PrintWindow`/位移窗口后再截）结果一致，换用不含 `HalconView`（`WA_PaintOnScreen` 原生窗口）的纯色占位部件顶替后同一片区域改为可正常显示背景色（但自绘/QSS 复杂内容仍未验证到），怀疑是原生窗口与 `QSplitter` 兄弟部件混用在此沙箱虚拟显示适配器（`GameViewer Virtual Display Adapter`/`Sharing Monitor`）下的合成/截屏交互限制，而非本次改动引入的新缺陷（`HalconView.cpp` 除背景色令牌化外未动其原生开窗逻辑）；诊断代码已在提交前完整回退，不随本次改动进仓库。建议后续在真实物理显示器上人工复核一次五区是否完整可见，如复现则需评估 `HalconView` 改用 `QWidget::createWindowContainer` 等更稳妥的原生窗口嵌入方式（超出本任务改动范围，已通过任务队列另行登记跟进）
- **关联功能**: U1-a 运行画面五区重组与主题接线（U1-a 收尾前最后一块界面改动）

### 00:19 - U1-a Task 3：共享控件——PropertyPanel 抽取、VerdictBlock、CheckItemTable、TopBar、StatusFooter
- **修改文件**: `src/09界面/运行画面/PropertyPanel.h`（新增）, `src/09界面/运行画面/PropertyPanel.cpp`（新增）, `src/09界面/运行画面/VerdictBlock.h`（新增）, `src/09界面/运行画面/VerdictBlock.cpp`（新增）, `src/09界面/运行画面/CheckItemTable.h`（新增）, `src/09界面/运行画面/CheckItemTable.cpp`（新增）, `src/09界面/运行画面/TopBar.h`（新增）, `src/09界面/运行画面/TopBar.cpp`（新增）, `src/09界面/运行画面/StatusFooter.h`（新增）, `src/09界面/运行画面/StatusFooter.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 五个运行画面共享控件，供 Task 4 RunWindow 五区重组接线；`PropertyDrawer.h/.cpp`、`CheckItemPanel.h/.cpp` 本任务按简报要求保留不动（先建新的，Task 4 接线后再删），新旧并存都能编译。**`PropertyPanel`**：`PropertyDrawer` 的 `showNode/refresh/applyRoi/rebuild/makeEditor/commitFromEditor/showCorrections` 逐函数原样迁入（`diff` 核对除类名/注释措辞外零逻辑漂移），新增 `setReadOnly(bool)`：`rebuild()` 只读分支第二列建 `makeReadOnlyLabel()`（数值/文本原样、布尔「是/否」、Int/Double 按 suffix/decimals 与编辑器同口径、Enum 按值反查显示文字、Roi 复用 `roiSummaryText()`），Button 类型整行跳过（动作触发器只读态没有意义，不建假按钮）；`commitFromEditor` 顶部加 `if (m_bReadOnly) return`（唯一改方案入口的短路闸，堵住外部误调 `applyRoi` 的口子）；构造函数删掉抽屉特有的 `setFixedWidth(360)` + `QPalette` 不透明背景三行（Task 4 布局里本类嵌进右栏 `QTabWidget` 的「参数」页签，要跟着页签宽度走，写死宽度反而妨碍复用），改由 QSS 的 `QWidget` 基底规则统一上色；`showCorrections` 红/橙字改从 `Theme::instance().tokens()` 取 `colorNg`/`colorMissing`（原写死 `"red"`/`"darkorange"`）。**`VerdictBlock`**：`paintEvent` 自绘圆角色块（Ok→`colorOk`/Ng→`colorNg`/None 或 Idle→`colorPanel`，Idle 优先于 `m_verdict` 判断），居中大字「OK/NG/--」`QFont(strFontFamily, nVerdictFontPt, QFont::Black)` 配 `colorText`，下方小字「件号 N · 耗时 M ms」`colorText` 半透明（仅调 alpha 通道，RGB 仍来自令牌）、Idle 时改「已停止」；耗时 us→ms 整数截断，与 `MainWindow::updateStatusBar` 的「上轮 ms」同口径；`sizeHint()` 返回高 160；构造时订阅 `Theme::changed` 主动 `update()`（自绘颜色不受 QSS 驱动，必须手动触发重绘）。**`CheckItemTable`**：`QTableWidget` 五列固定表头「序号/检查项/实测/合格范围/判定」，数据全部经 `checkItemRows()`（Task 2）格式化，本类只管上色摆放；行高 28（`verticalHeader()->setDefaultSectionSize`），NG/缺值行背景 `colorNg`/`colorMissing` 按主题深浅取 alpha（Dark 90、Light 60）、文字统一显式 `colorText`（不依赖 QSS 默认色）、判定列居中；主题变化时订阅 `Theme::changed` 整表 `rebuild()`；与旧 `CheckItemPanel`（七列）并存互不影响。**`TopBar`**：`QHBoxLayout`（左右边距 12、间距 8），左组产品名 `QLabel#title`（叠一层本地样式表 `colorAccent`，不冲掉 QSS `#title` 规则给的字号/加粗——Qt 样式表按属性级联）+ 方案名/工位触发两个 `QLabel#chip`，一处弹簧，右组运行态 chip（`Qt::RichText` 局部给圆点字符上色 OK 绿/次文字色灰，其余文字走 `#chip` 默认色）+ 相机 chip（不 ok 时本地样式表 `colorNg`）+ 四个 `QPushButton`（启动/停止非 checkable、文字随 `m_bRunning` 切换；冻结 `setCheckable(true)`，`toggled(bool)` 直连转发 `freezeToggled`；编辑流程/主题按钮 `clicked` 转发各自信号，主题按钮点击只转发不调 `Theme::toggle()`，Task 4 接线）；`☾`/`☀` 按 `tokens().kind` 切换；构造时与之后每次 `Theme::changed` 都刷新标题色/运行态圆点/相机红字/主题字样这四处非纯 QSS 能覆盖的部分。**`StatusFooter`**：`QHBoxLayout` 四个 `QLabel#chip`（件号/本班 OK-NG/节拍/丢帧，节拍同样 us→ms 整数截断）+ 一处弹簧 + 不挂 `#chip` 的提示 `QLabel`；`showHint()` 迁自 `MainWindow::showStickyHint`，改用成员 `QTimer`（`setSingleShot(true)`）+ `timeout` 清空文字，`start(nMs)` 对已在跑的定时器先停后启即天然满足「再次调用重置计时」。**验证**：`quartz_ui`/`quartz_tests`/`quartz` 三个目标增量编译零警告零错误（`/W4 /permissive- /utf-8`，五个新 cpp 强制触碰重编过一遍确认非缓存结果）；全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变——本任务无自动化用例，`QWidget` 不能在测试进程离屏构造）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；`grep '#[0-9A-Fa-f]\|#'` 核对十个新文件除 `#include`/`#pragma`/`#chip`、`#title` 对象名注释外无颜色字面量；`Theme::changed` 三处订阅（VerdictBlock/CheckItemTable/TopBar）均以 `this` 为接收者，控件析构自动断开。
- **关联功能**: U1-a 共享控件（运行画面右栏「判定/参数」页签、顶栏、底栏，Task 4 RunWindow 重组的接线对象）

## [2026-09-06]

### 23:52 - U1-a Task 2：工具目录与检查项行生成（纯数据/纯函数，可测）
- **修改文件**: `src/09界面/主题/ToolCatalog.h`（新增）, `src/09界面/主题/ToolCatalog.cpp`（新增）, `src/09界面/运行画面/CheckItemRows.h`（新增）, `src/09界面/运行画面/CheckItemRows.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/TestToolCatalog.cpp`（新增）, `src/tests/TestCheckItemRows.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: TDD 落地两个纯数据/纯函数模块，供后续 RunWindow 工具箱与检查项表复用。`ToolCatalog`：函数内 `static const QVector<ToolInfo>` 静态目录表 13 条，类型名逐条核对自 `src/06检测工具` 各插件 `staticTypeName()`（该目录 17 个子目录中，像素转物理/PLC读/PLC写/存图 4 个不实现 `ITool`、不进 `ToolRegistry`，不在表内），声明顺序即「工具箱顺序」（采集→定位→测量→读码识别→判定→模板）；`info()` 未命中线性表则回退 `{strType, strType, Other, false}`；`categoryName`/`categoryColor` 两个 `switch` 覆盖全部 7 个 `ToolCategory` 值+兜底 `return`（消 `/W4` 不是所有路径都返回值），`Template` 没有独立节点色，映射到 `ThemeTokens::colorNodeOther`。`CheckItemRows`：`checkItemRows()` 按 `strNodeFilter` 过滤（空=全部）后重新连续编号；`std::isnan(dValue)` 判缺值→值列 `"—"`、状态 `Missing`；判定文本 `bOk && !Missing ? "OK" : "NG"`（缺值即使 `bOk` 误置 `true` 也强制 `NG`）；数值统一 `QString::number(d,'g',6)`，单位非空才接「空格+单位」。`formatRange()` 单独暴露：两边都 `CheckItem::unlimited()`（`|d|>=1e9` 哨兵）→ `"—"`（不接单位，没有数值可挂）；只不限下限→`"≤ max"`；只不限上限→`"≥ min"`；两边都有限→`"min ~ max"`，三种有数值的分支单位非空才追加。**TDD**：先加 `TestToolCatalog.cpp`/`TestCheckItemRows.cpp`（7 条用例，brief 原样）+ 登记 `src/tests/CMakeLists.txt`，此时未创建 `ToolCatalog.h`/`CheckItemRows.h`、未改 `09界面/CMakeLists.txt`，构建 RED（两处 `C1083` 找不到头文件）；创建两对头文件（接口按 brief 原样）+ 实现 + 登记 `09界面/CMakeLists.txt` 后 GREEN。**验证**：全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，较基线 184+1/2489 净增 7 用例 66 断言，与 brief 预期「+7」一致）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`，其 `tools:` 行打印的 13 个已注册类型名（`BarCode,Blob,Caliper,DataCode,FindCircle,FitLine,GeoCalc,Gray,ImageSource,Judge,Ocr,ShapeMatch,Template`）与 `ToolCatalog` 静态表逐一核对一致；`quartz_ui`/`quartz_tests` 增量重编译零警告零错误（`/W4 /permissive- /utf-8`）。自查：`grep '[個這為說買開關現學麼對從裡]'` 未在新文件命中繁体字（中途一次笔误「誤」已自查改回「误」）
- **关联功能**: U1-a 工具目录与检查项行生成（RunWindow 工具箱面板、五列检查项表的数据来源）

### 23:39 - U1-a Task 1：主题引擎（令牌表、QSS 生成、深浅切换与持久化）
- **修改文件**: `src/09界面/主题/ThemeTokens.h`（新增）, `src/09界面/主题/Theme.h`（新增）, `src/09界面/主题/Theme.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/TestTheme.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: TDD 落地令牌驱动主题引擎。`ThemeTokens` 结构体收全部界面颜色/尺寸令牌，`darkTokens()/lightTokens()` 按 U1 设计 §4 表填值（深浅两套仅节点类别色与主色 `#2B5FA8` 同值，其余不同）；`themeKindName/themeKindFromName` 做枚举↔字符串（`"dark"/"light"`）双向转换，后者忽略大小写、非法名返回 `false` 且不碰输出参数。`Theme` 单例（Meyers 单例，函数内 static）：`buildStyleSheet(t)` 纯静态函数逐段拼 QSS，覆盖 `QWidget`/`QMainWindow::separator`/`QPushButton` 四态/`QToolButton`/输入框三种+`QComboBox` 下拉/`QComboBox QAbstractItemView`/`QTabWidget::pane`+`QTabBar::tab`/`QTableWidget`+`QTreeWidget`+`QListWidget`+`QHeaderView::section`/`QScrollBar`（细窄无箭头）/`QToolTip`/`QSplitter::handle`/`QStatusBar`/`QMenu`/`QLabel#chip`/`QLabel#title`，所有颜色一律 `t.colorXxx.name()` 取值，唯一例外是 `QTabBar::tab:selected` 的 `color: white`（brief 明确「主色底白字」，`colorPrimary` 深浅同值，白字是两套主题下都可读的唯一写法，代码内有注释说明不是漏填令牌）。`apply(kind)` 写令牌后 `qobject_cast<QApplication*>(QCoreApplication::instance())` 判空——非空才 `setStyleSheet`+`setPalette`（12 个 QPalette 角色 + Disabled 组 3 个角色），空（测试/无头进程只有 `QCoreApplication`）则跳过、只更新令牌；随后不论有无 QApplication 都写 `QSettings(s_strOrg,s_strApp)` 键 `ui/theme` 并发 `changed` 信号。`applyFromSettings` 读同键，非法/缺失落 Dark；`toggle` 二选一互换；`setSettingsScope` 供测试切临时作用域不污染真实用户设置。`Q_DECLARE_METATYPE(ThemeTokens)` 放 `ThemeTokens.h` 末尾命名空间外。TDD：先加 `TestTheme.cpp`（4 用例，brief 原样）+ 登记 `CMakeLists.txt`，构建 RED（`Theme.h` 不存在，`C1083`）；实现后 GREEN，中途一次真实笔误（`QStringLiteral(kSettingsKeyTheme)` 对 `const char*` 变量而非字面量报 `C2146/C2059`，改 `QLatin1String` 修复）。全量 3 遍稳定 `184 passed 0 failed 1 skipped`（2489 断言，较基线 180+1/2425 净增 4 用例 64 断言）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；`quartz_ui`/`quartz_tests` 零警告（`/W4 /permissive- /utf-8`）。自查：`grep '#[0-9A-Fa-f]{6}'` 命中全部落在 `darkTokens()/lightTokens()` 两个函数内（令牌表本身），`buildStyleSheet` 及其余代码不含硬编码十六进制颜色
- **关联功能**: U1-a 主题引擎（U1 界面重构第一步）

### 23:20 - U1-a 主题与运行画面实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`
- **修改类型**: 新增
- **修改内容**: 五个任务：主题引擎（令牌表、QSS 生成纯函数、QSettings 持久化，4 条用例）、工具目录与检查项行生成（纯数据，7 条用例）、共享控件（PropertyPanel 抽取含只读、VerdictBlock、CheckItemTable、TopBar、StatusFooter）、RunWindow 五区重组与主题接线（MainWindow 改名、去浮层、ROI 编辑与训练链迁 U1-b、两张截图入库）、收尾验收记录。界面类无自动化用例（S1-b 裁定 4），能抽的逻辑全抽成纯函数测
- **关联功能**: U1-a

### 23:15 - U1 现代界面设计定稿
- **修改文件**: `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`
- **修改类型**: 新增
- **修改内容**: 用户提出界面偏向现代风格（参考基恩士 CV-X 与 LabVIEW）、深浅主题、先中文、算子参数要能改、要有流程图。四条终端决策 + 三屏浏览器样稿点选：运行画面 A 布局 + 左侧状态栏、编辑器 E1（画布为主、图像预览底部可拉高）、节点 N1（卡片、类别着色、贝塞尔）、深色缺省、运行画面独立全屏与编辑器另开窗口、「参数无法修改」定性为入口问题。设计：令牌驱动的主题引擎（QSS + QPalette + 自绘控件订阅）、`RunWindow` 五区布局（判定块 ≥72pt、五列检查项、右栏页签 判定/统计/参数）、`EditorWindow`（ToolBox / FlowCanvas / PropertyPanel / PreviewStrip）、`Solution::replaceFlow` 拓扑修改与「应用到运行」停机重建、UI 侧 `ToolCatalog`（13 个类型名按插件 `staticTypeName()` 核对）。分 U1-a 主题与运行画面、U1-b 编辑器两个计划；S3 通信顺延
- **关联功能**: U1 界面重构

### 01:00 - T1 终审修复波：GeoCalc NaN 叠加守卫、OCR 默认对齐读码、参数不变量测试与文档校正
- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`, `src/06检测工具/16OCR/OcrParams.h`, `src/06检测工具/16OCR/OcrParams.cpp`, `src/tests/TestOcr.cpp`, `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`, `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`, `src/06检测工具/12拟合直线/Plugin.cpp`, `src/tests/TestParamSpecInvariants.cpp`（新增）, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`, `docs/验收记录-T1.md`
- **修改类型**: 修改/新增
- **修改内容**: T1 终审「With fixes」一次性修复波（Ruling 37–40，控制方裁定台账见 `docs/验收记录-T1.md` §5）。**A（Important 1/Ruling 38）**：`GeoCalcTool.cpp` 匿名命名空间加 `finite(GeoElem)`/`finitePt(row,col)`，元素本体、distance/signed 连接线段、angle 弧线、intersect 十字四处叠加推送全部加 NaN 守卫——HALCON 26.05 `DispCircle(NaN)` 实测抛 `#3510`，`HalconView::redraw` 顶层 catch 之后 `FlushBuffer` 就不再上屏，NG 帧会冻结。RED：临时回退守卫，`TestGeoCalc.cpp` 新增的「坏线」overlay 有限性遍历断言报 4 处 `CHECK(std::isfinite(...))` 失败（`pt.x()/pt.y()` 均为 `false`），恢复守卫后 GREEN。**A（Minor 3/Ruling 40）**：`signed` 度量对 circle A 从只用圆心改成到圆周的带符号距离 `value=d−sign(d)·r`（`d==0` 时按 +1 处理退出 `−r`），与 `distance` 圆-线 `|d|−r` 同一套约定；点 `r=0` 退化不变。**A（Minor 4）**：`readOne()` 补 `QVariant` 数值类型检查，`QString`（含数值型字符串）判非数值走 `BadInput`，不再对 `"abc"` 静默 `toDouble()`得 0。**B（Important 2/Ruling 37）**：`OcrParams.cpp`/`.h` 的 `charCountMin` 默认从哨兵 `-1e9` 改 **1**（`varMin` 仍留 `-1e9`），与一维码/二维码 `countMin` 默认对齐；RED：临时改回旧默认，`TestOcr.cpp` 新增的「不设 charCountMin 走默认」空白图用例报 `CHECK_FALSE(ok)` 实际 `true`，恢复后 GREEN。**B（延后项⑫，必修）**：`TestOcr.cpp` 点阵主用例后补置信度正反两段（`confidenceMin=0.9→ok=false` 且置信度项 `bOk=false`；收紧回 `0.3→ok=true`）；RED 用注入故障验证（临时把 `bConfOk` 强制恒 `true`），两条新断言均报错，恢复后 GREEN。**B（Minor 6）**：`confidenceMin` 默认 `0.5→0.3` + `strTip` 说明「全字符最小值口径」，HALCON 自带点阵图两种字体实测最低置信度 0.437748/0.316585，默认 0.5 现场首次配置必撞 NG。**C（Minor 1）**：`BarCodeTool.cpp` 出图分支 `codeType` 声明时即回填 `m_params.codeType()`（`auto` 时就是字面 `"auto"`），不再在 `bOutside` 分支落空串，对齐 `DataCodeTool.cpp:95` 的口径；`TestBarCode.cpp` 出图用例补 `codeType=="Code 128"` 断言。**D（Minor 2）**：`BlobTool.cpp` 轮廓叠加色从恒 `Ok` 改成随 `bCountOk&&bAreaOk` 走（提前到 `!bOutside` 分支内算出两个判定布尔，供取色与最终 `bOk` 共用）；`TestBlob.cpp`「个数超上限→ok=false」用例补断言全部 3 条 Polyline 轮廓为 `Ng` 色、ROI 框仍 `Info` 色。**E（Minor 7）**：`12拟合直线/Plugin.cpp` 补齐与 `10斑点/Plugin.cpp` 逐字同款的 C2 三段说明注释（`QtGlobal` 用途、`QUARTZ_PLUGIN_NAME` 取名理由、`registerTool` 返回值不能丢），代码不变。**F（延后项⑤落地）**：新增 `src/tests/TestParamSpecInvariants.cpp`，`PluginHost::loadAll` 后用 `ToolRegistry::typeNames()` 遍历全部已登记算子（不写死清单，新增算子自动纳入覆盖），对每个 `Int`/`Double` `ParamSpec` 断言 `varDefault∈[varMin,varMax]`、哨兵值（`|varDefault|>=1e9`）对应边界钳死在哨兵本身（Ruling 18 两级 validate 钳制的回归防线），`Enum` 断言默认值在 `lstEnumValue` 表内且与 `lstEnumText` 等长；`CMakeLists.txt` 加一行（先重读磁盘，提交后复核）。**G（文档校正 Important 3 + ⑩⑪⑭）**：设计文档 7 处旧文本校正（出图预检改「只查中心」、删斑点「极性」、`measureLength2→measureWidth`、码制改「单选枚举」、OCR 分割滤除只写宽高、distance/垂距两行补齐圆-线组合与 Ruling 40 约定）；验收记录裁定计数「34条/5处」校正为「36条/6处（补 36 本身）」、本波后 40 条，转录 Ruling 37–40 原文入裁定清单，§2.7 提交链补 `ed6106f`+本波、九→十个上游节点、§8 表 OcrTool.cpp 行号按当前文件校正（114-115/195）、§3.2 补一句为何不选 `confidenceMin=0` 全幅方案（会一并豁免"一堆假字符"，Ruling 35 明确不豁免），新增「§11 终审结论与后续」列本波修了什么与留待 `refactor(tools)` 的项。README 核对无冲突，未改。**验证**：分文件 `TestGeoCalc`（2/128）、`TestOcr`（1/104）、`TestBarCode`（1/56）、`TestBlob`（1/54）、`TestParamSpecInvariants`（1/213）全部 `failed=0`；全量连跑 3 遍稳定 `180 passed 0 failed 1 skipped`（2425 断言）；无头 `quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 仍 `pass=10 notOk=0`（OCR 节点方案里显式 `charCountMin=0`，不受默认值改动影响，已核）；构建零警告零错误（`/W4`）
- **关联功能**: T1 检测算子库终审修复波（Ruling 37–40，收尾 With fixes 全部裁定）

### 00:40 - S2-b 收尾：复审结论回填与 S2 里程碑
- **修改文件**: `docs/验收记录-S2b.md`, `docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 终审修复波两轮复审结论回填（轮 1 opus 发现本波引入的状态未复位与日志节流双线程两条 Important，轮 2 `4f30873` 修复后 sonnet 复审通过）；计划后记补终审行；HANDOFF 标记 S2 完成（S2-a + S2-b），列出真机验证步骤、S3 前整理提交清单与 S3 入口。删除 S2-b 的 SDD 工作区。最终 179 跑 + 1 skip，零警告
- **关联功能**: S2 里程碑

### 00:28 - S2-b 修复波轮 2：统计状态复位、日志节流加锁、文案与注释
- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/10应用/SoakVerdict.cpp`, `src/tests/TestSoakVerdict.cpp`, `src/tests/TestCameraSupervisor.cpp`, `docs/验收记录-S2b.md`, `.superpowers/sdd/2026-09-05-quartz-s2b-supervisor-stats-soak/fix-wave-report.md`
- **修改类型**: 修改
- **修改内容**: opus 对昨晚（09-05）终审修复波（`54d8a55`/`b85fe54`）的复审：2 条 Important（本波引入的回归/漏洞）+ 6 条 minor，一次改完，一条新 commit。**I1（回归）**：`attachSupervisor()` 从不复位 `rt.strState`/`rt.nAttempt`——终审 C1 去掉 `isConnected()` 遮蔽后，`rt.strState` 只剩监视器跃迁回调与 `start()` 失败分支两处写；掉线→点「停止」（`Reconnecting` 留在 `m_mapRuntime`，旧监视器随 `stopAll()` 销毁不再发回调）→物理恢复→点「启动」（不重跑 `build()`，新监视器从"当前健康"起步、永不跃迁）这条路径下，`StatsPanel` 会永久显示「离线（重连中）」。修法：`attachSupervisor()` 开头（`start()` 之前）锁 `m_statsMutex` 把每台相机 `strState` 复位 `"Connected"`、`nAttempt` 复位 `0`，`start()` 失败分支（原有代码）仍在此基础上改写成 `"Offline"`。**I2**：`PluginCamera::log()` 的 `LogThrottle` 单线程前提不成立——`HikCamera.cpp:255`（`hikStopGrab` 等 `nInCallback` 归零超时 2000ms 后在**控制线程**打 level 3 Error）与 `HikCamera.cpp:164`（厂商回调线程打 level 2 Warn）可能并发调 `PluginCamera::log()`，`LogThrottle` 内部 `QHash` 的插入/查找无锁并发是数据竞争。修法：`PluginCamera` 加 `QMutex m_logMutex`，`log()` 的 Warn/Error 分支把 `shouldLog()` 调用限定在 `QMutexLocker` 临界区内，`QZ_LOGW`/`QZ_LOGE` 留在锁外。**Minor 六条**：M1（`startAll()` 取锁点仍无超时）按裁定不改代码，只加注释说明可接受原因；M2（`SoakVerdict.cpp` 判据④"总帧为 0"注释与实现不符）改注释为"已由判据②判失败，这里不重复"；M5（`TestSoakVerdict.cpp` 新用例缺失败原因断言）补 `CHECK(r.lstFailures.join(' ').contains("过期"))`；M6（`Offline`/`Reconnecting` 面板文案未区分）`StatsPanel.cpp` 按 `strState=="Offline"` 分支显示「离线（监视器未运行）」，`MainWindow.cpp` 因 `CameraLink` 枚举只有 `Connected`/`Reconnecting` 两个值、`onCameraLinkChanged()` 结构上收不到 `Offline` 通知，改在 `onToggleRun` 启动成功分支现问一次 `collectStats()` 主动挂 `RailBar` 告警；M7（验收记录与报告两处 `--soak 1` 证据数值不一致）本轮重跑一次（帧龄峰值 1462us），同一份输出贴进 `docs/验收记录-S2b.md` 与 `fix-wave-report.md` 两处；M8（`TestCameraSupervisor.cpp` 过期注释"默认 50 fps"）改为"方案下发 30 fps"。**验证**：全量 3 遍 `179 passed 0 failed 1 skipped`（用例数不变，本轮只在既有用例里加断言）；`TestCameraSupervisor`/`TestSoakVerdict` 单独复核 5/5、6/6；构建零警告零错误；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1` 重跑 `result=pass`、`EXIT=0`。
- **关联功能**: S2-b 相机监视与长跑，终审修复波轮 2（opus 复审后的第二轮修复）

## [2026-09-05]

### 23:55 - S2-b 终审修复波：统计不摸插件句柄、停机锁超时、告警清除、日志节流、判据④过期口径
- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/10应用/SoakVerdict.h`, `src/10应用/SoakVerdict.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/tests/TestSoakVerdict.cpp`, `src/tests/TestCameraSupervisor.cpp`, `docs/验收记录-S2b.md`
- **修改类型**: 修改
- **修改内容**: opus 终审（2 C / 5 I / 9 M）+ T6 自评（3 处文档文字问题）合并成的单一修复波，一次改完。**C1**：`collectStats()`（`SolutionAssembler.cpp`）不再调 `PluginCamera::isConnected()`——它转发插件句柄，与监视线程 `restartCamera()` 的 `close()/open()` 并发就是双线程同时摸同一个 SDK 句柄，真机上是未定义行为；`strState` 改只读监视器落盘的 `rt.strState`（唯一真相），`attachSupervisor()` 里 `m_pSupervisor->start()` 失败分支补上把每台相机 `rt.strState` 显式置 `"Offline"`（`RuntimeStats.h` 定义过这个值但此前从无产出点），顺带解决 I1（无帧判据掉线时界面与判据不一致）。**C2**：`stopAll()` 不再无超时地拿 `m_cameraCtrlMutex`——监视线程若在慢重连中被 `WorkerHost::stop()` 超时强杀，锁永远不释放，原实现会让 `stopAll()`（进而界面「停止」按钮）永久挂死；改 `tryLock(3000)`，拿不到只记一条 `QZ_LOGF` 并跳过停相机，工位停止（不占这把锁）照常执行。**I2**：`MainWindow::onToggleRun` 停止成功分支新增清全部工位告警——`CameraSupervisor` 随 `stopAll()` 销毁不会再有恢复回调，红「!」原来会永久残留；沿用 `onCameraLinkChanged` 的现问 provider 手法刷新 `m_mapCameraStations` 后逐个 `setStationAlarm(站, "")`。**I3**：`TestCameraSupervisor.cpp` 整链集成用例的方案 features 从 `Width:64,Height:48`（与假相机默认值相同，测不出重放）改成 `96×72`+`AcquisitionFrameRate:30`，断开期间扰动 `AcquisitionFrameRate` 为 `5`，重连后三项 `getFeature` 回读断言；配套给 `FakeCamera.cpp::fakeGetFeature` 加 `AcquisitionFrameRate` 读支持（此前只有 Width/Height/PixelFormat/Model/Serial/TriggerMode）。**I4**：`PluginCamera` 加实例级 `LogThrottle m_logThrottle{1'000'000}`（只被厂商回调这一条线程驱动，不加锁前提成立），`log()` 对 Warn/Error 级先过 `shouldLog(标签+消息文本, nLevel, nowUs(), &nSup)`，为真才真正记日志，`nSup>0` 时文案追加「（期间抑制 N 条）」，Debug/Info 不节流。**I5**：`SoakSample` 新增 `nQueueExpired`（累计，各工位 `nExpired` 之和；`nQueueDropped` 仍是 dropped+expired 之和，判据③不变），`HeadlessRunner` 采样填入并在 `soak` 行追加 `expired=`；`soakVerdict()` 判据④改为「帧龄峰值 < 上限 **且** 全程 `nQueueExpired` 增量/总帧数 < 0.1%」，摘要行同时印两个数；`TestSoakVerdict.cpp` 新增一条用例验证纯过期帧占比超标能独立判失败（不依赖帧龄同时越界）。**M1**：`startCameraLocked()` 的 `m_mapFanout[strCamera]` 从 `operator[]`（找不到键会静默插入空 vector，与 `collectStats()` 无锁遍历同一张表存在理论竞态）改 `find()` + 判空。**M2**：验收记录人工验收清单「60 条 `soak` 行」改「360 条（每 10 秒一条）」（60 分钟 ×60/10=360）。**M3**：`StatsPanel.cpp`/`MainWindow.cpp` 两处离线文案 `nAttempt` 改 `std::max(1, nAttempt)`——监视器启动失败直接置 Offline 时 `nAttempt` 是 0，原样显示「第 0 次」不通顺。**M8**：`collectStats()` 并发注释纠正「唯一调用方」的不准确措辞，如实列出三个调用点（界面定时器/链路回调槽/soak 循环）并说明为何互不并发。**T6 自评三处文档修正**：裁定表 Ruling 1 改回台账原文「终审 opus」；评审链 T2 行改「opus 需修 → 修复轮 1 → opus 复审通过」；§1/§7 贴入 `task-6-report.md` 首尾 `soak` 行与六行总表原文（不再只引用）；另加 `TestCameraSupervisor.cpp` 帧继续增长断言前的 `isEmpty()` 守卫（与前三处一致）。文档新增「终审」一节（§4）逐条记录 2C/5I/9M 一句话结论与处理去向（M4–M7/M9 台账未展开逐条文本，如实记录未展开、未选中处理，不在本波修复范围），「遗留」一节按终审复核结果更新（⑪ 确认安全移出列表，其余维持 defer）。**RED/GREEN 实测**：I5 判据④临时去掉 `bC4Expired` 一项后新用例正确报 `CHECK_FALSE( r.bPass ) is NOT correct!`（RED），恢复后 `TestSoakVerdict` 6/6 全过（GREEN）；I3 临时让 `PluginCamera::open()` 的 features 重放循环整体 `continue`（模拟重放失效）后 `Width`/`Height`/`AcquisitionFrameRate` 三处新断言全部报错（RED），恢复后 `TestCameraSupervisor` 5/5 全过（GREEN）。**回归**：全量连跑 3 遍稳定 `179 passed 0 failed 1 skipped`（较起点净增 1 条 I5 新用例，另有并行「工具库」会话自身增删用例导致的总数波动，与本波改动无关）；构建零警告零错误（`/W4 /permissive- /utf-8`）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1`（`recipes/soak_fake.json`）`result=pass`，`soak` 行与判据④摘要均已印出 `expired=`。执行期间两次撞上另一并行会话的 `MSBuild` 并发构建导致的瞬时 `LNK1104`/`BUILD FAILED`/`NO SUMMARY LINE`（该会话进程独立可见，非本进程逻辑问题），均重试后恢复正常，不影响最终结论。
- **关联功能**: S2-b 相机监视与长跑，终审修复波（收尾 S2-b 全部遗留的 2 Critical / 5 Important 与部分 Minor）

### 23:48 - OCR 修复轮 2（Ruling 35）：charCount==0 时置信度不适用，示例方案撤绕行
- **修改文件**: `src/06检测工具/16OCR/OcrTool.cpp`, `src/tests/TestOcr.cpp`, `recipes/t1_demo.json`, `docs/验收记录-T1.md`
- **修改类型**: 修改
- **修改内容**: 收尾任务（Task 8）的示例方案 `t1_demo.json` 把 OCR 配成 `charCountMin=0`（Ruling 31 合法演示口径：刹车盘图无字）后暴露判定缺陷——默认 `ignoreReject=true` 下无候选时 `confidence` 落 NaN，`CheckItem::inRange(NaN,...)` 恒 false，这条合法配置永远过不了，收尾实施者用 `ignoreReject=false`+`confidenceMin=0.0` 绕过去并如实标注。**Ruling 35 判定改法**：`bConfOk=(charCount==0)?true:inRange(confidence,confidenceMin,1e9)`（没有字符可谈置信度，交给字符数窗口判定，不适用不是失败；`confidence` 字段仍输出 NaN 不伪造）；`CheckItem` 置信度项在 `charCount==0` 时**不发**（不是发一条 `dValue=NaN,bOk=true` 的——`CheckItemPanel.cpp:70` 的 `bRowFail=!bOk||isnan(dValue)` 防御规则会把它标红，与整体 `ok=true` 打架）。**TDD**：先跑既有实现确认 RED（`TestOcr.cpp(228/235)`：`charCountMin=0` 时 `ok` 读到 `false`，且置信度 `CheckItem` 确实被发出——`bHasConfItem` 读到 `true`），修复后转 GREEN。测试新增：空白图 `charCountMin=0,confidenceMin=0.5` → `ok=true`、`items` 里无置信度项；同图 `charCountMin=1` → `ok=false`（窗口仍在起作用，替代此前隐式依赖调用顺序残留状态的写法）。**示例方案排查**：仅删除 `ignoreReject=false`/`confidenceMin=0.0` 绕行不足以让 `pass=10` 成立——刹车盘是亮金属盘体压纯黑背景，`polarity=dark` 全幅扫描下轮毂镂空/背景纹理会被切成 61~157 个"候选字符"，分类器给出的置信度普遍低于默认 0.5，`ok` 恒 false（`charCount!=0`，不落入新逻辑的豁免分支，这是应有行为）。用 `Read` 工具肉眼看图定位到修复点：把 OCR 的 `roi` 收窄到找圆量出的圆心 `(243.65,277.06)`（轮毂凸台，实心亮面，无镂空），20×20px 框逐张验证 10 张 `brake_disk_bike_01..10.png`（`--frames 10` 实际用到的子集，`SimCamera` 按文件名字典序回放）全部 `charCount==0`（早先尝试的纯黑背景角落不可靠：小 ROI 里的纯黑区经 `Threshold` 后会整块被圈成一个恰好等于 ROI 尺寸的实心色块，稳定"误判"成 1 个字符）。`t1_demo.json` 最终配置：`roi={r1:233.65,c1:267.06,r2:253.65,c2:287.06}`+`charCountMin=0`，`ignoreReject`/`confidenceMin` 均用默认。无头回归：`build/Debug/quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 连跑 3 次稳定 `pass=10 notOk=0 result=ok`（OCR 节点 `avgUs` 从 12174 降到 667，小 ROI 附带的耗时收益）。`docs/验收记录-T1.md` §3.1/§3.2/§3.3 同步重写、追加 Ruling 35/36（36：HALCON 偏差表以 9 项为准，之前口头提及的"10 项"把控制方自己对 `ReadOcrClassMlp` 的误判也计入了一条，实际就是表格第 8 条的说明文字，不重复计数）。`-SourceFilter "*TestOcr*"`：`total=1 passed=1 failed=0`（87 项断言）；全量连跑 3 遍稳定 `total=179 passed=179 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR）修复轮 2，评审 Ruling 35/36；T1 Task 8 示例方案联动修复

### 23:13 - T1 Task 8 收尾：示例方案、README 回填、全量对账、验收记录
- **修改文件**: `recipes/t1_demo.json`（新增）, `README.md`, `docs/验收记录-T1.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: T1（七个检测算子：斑点/浓淡检测/拟合直线/几何运算/一维码/二维码/OCR）收尾任务，不写算子代码。**示例方案** `recipes/t1_demo.json`：片源沿用 `default.json` 的 `${HALCONEXAMPLES}/images/brake_disk` 文件夹回放；链路「图像源→形状匹配→{斑点,浓淡检测,拟合直线,找圆→几何运算,一维码,二维码,OCR}→判定」，共 11 节点 16 条边。形状匹配/找圆两节点参数与 `default.json` 完全一致（仅 `modelFile` 换独立路径避免 `.shm` 缓存跨方案干扰）；斑点/浓淡检测的 ROI 落在轮毂安全区（这两个算子的 `count`/`value` 判定默认哨兵本就宽开，不受内容影响）；拟合直线的 `lineRoi` 取圆右侧切点（`row=243.65,col=476.66`），`phi=π/2`（**rect2 的 phi 是弧度不是度**，`TestBlob.cpp` 已钉死此约定），`len1=30/len2=25` 覆盖局部曲率（半径 199.6 处 ±30 行弦弧偏差仅约 2.3px，远小于 25px 搜索半宽）——实测该处存在陡峭灰度阶跃（约 194 级/5px），拟合稳定成功；几何运算读「找圆」(circle)/「拟合直线」(line)，`measure=distance`，限值维持哨兵默认（只求非 NaN）。**Ruling 31 演示口径**：一维码/二维码 `countMin=0`；OCR 因默认 `ignoreReject=true` 时若候选段全部被分类器判成拒识会导致 `charCount=0→confidence` 落回 NaN（`CheckItem::inRange` 对 NaN 恒 false，任何限值放宽都救不回），改为显式 `ignoreReject=false`（覆盖全部候选，非 NaN）+ `confidenceMin=0.0` + `charCountMin=0`，用 Python/PIL 预检确认刹车盘 10 张示例图在默认分割窗口下均有 14~74 个候选区域，规避该 NaN 陷阱。无头验证 `quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 连跑 3 次稳定：`runs=11 ok=10 pass=10 notOk=0 aborted=1`（`runs=11`/`aborted=1` 是既有运行时特性，`default.json` 同命令行复现相同模式），十一个节点（含全部七个新算子）逐一 `notOk=0`，退出码 0。**README 三处回填**：§②目录导览 `src/06检测工具/` 行补七个新算子名字+一句话说明；§③补 CMake 陷阱（`add_subdirectory` 后 configure 失败，补齐源文件不会自动重新 configure，需手动 `cmake --preset vs2026`，Task 5 发现）；§⑤交付切片表补 T1 行；顶部「当前状态」加一句 T1 完成并补 `docs/验收记录-T1.md` 链接。**全量对账**（`scripts/run_tests.ps1`，2026-09-05 23:01:56）：`RESULT total=178 passed=178 failed=0`（S0–S2 基线 170 + T1 本批 8 个 `TEST_CASE`）；T1 各文件分文件断言：`TestBlob` 1/49、`TestGray` 1/53、`TestFitLine` 1/53、`TestGeoCalc` 2/110、`TestBarCode` 1/55、`TestDataCode` 1/72、`TestOcr` 1/82，共 8 用例 474 断言，全部 `failed=0`。**验收记录** `docs/验收记录-T1.md`：七个算子逐个的提交 SHA 链/用例数/关键断言（含钉死码文 `"MVTec Software GmbH"`/`"T249A601\r\n1082"`、识别文本 `"0649H0306"`/`"06NWH0306W"`）与评审结论；转录控制方裁定 Ruling 1–34（含 5 处控制方自行判错后撤回或修正：14/15/18/23/26，原样保留不美化）；转录延后项①–⑨与 Ruling 7b；与 spec §5.1–§5.7 逐条对照表；HALCON C++ 绑定偏差累计清单（本批新增 9 处，含控制方自身对 `ReadOcrClassMlp/Cnn` 签名两次判断不充分的如实记录）；遗留与下一步（Deep OCR 留 S6、瑕疵/彩色/图像校正不在 T1、示例方案对读码算子只证「能跑」不证「能读」）。`.superpowers/sdd/2026-09-04-quartz-t1-tool-library/` 不入库、收尾后会删除，本记录是这些裁定在仓库内的唯一留痕
- **关联功能**: T1 检测算子库 Task 8（收尾，七个任务全部完成，T1 结项）

### 22:52 - S2-b Task 6 收尾：验收记录、假相机五分钟连跑、重连整链集成用例
- **修改文件**: `docs/验收记录-S2b.md`（新增）, `recipes/soak_fake.json`（新增）, `src/tests/TestCameraSupervisor.cpp`, `src/03相机/CameraSupervisor.cpp`, `src/03相机/README.md`, `src/09界面/README.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: S2-b 收尾任务（六任务全部完成后的验收记录 + 收尾集成验证），非新功能，验证 T1–T5 落地是否真的接得通。**整链集成用例**（`TestCameraSupervisor.cpp` 新增 1 条，用例数 177→178）：真 `SolutionAssembler`（`templateRegistry()`/`makeStation()` 帮手照抄 `TestSolutionAssembler.cpp` 同名手法，各 `.cpp` 匿名命名空间互不可见只能各留一份）+ 真 `CameraPluginHost` 加载 Fake 插件 + 真 `PluginCamera` + 装配器内部真监视线程（500 ms 巡检）——`startAll()` 起流后等 `nFrames>=3`，`dynamic_cast<PluginCamera*>` 后 `setFeature("Disconnect","1")`，轮询 `collectStats().cameras[0].strState=="Reconnecting"`（isConnected() 立即变假，不需等静默上限），`setFeature("Reconnect","1")`（brief 称"双保险"：真正恢复由监视器退避到点后自动 `restartCamera()` 驱动，`fakeOpen()` 也会置 `bConnected=true`），轮询 `strState=="Connected" && nReconnects>=1`（不能只看 `strState`——`collectStats()` 的 `bPluginDisconnected` 现查 `isConnected()`，可能在监视器真正走完一次 `fnRestart` 之前就提前显示 Connected），断言帧数继续增长，`stopAll()` 后核对状态回调序列首 `Reconnecting`、末 `Connected`。全程不调 `checkNow()`（`CameraSupervisor.h` 类注释明文：`start()` 之后调 `checkNow()` 与巡检线程并发是 UB）。**观测时间线**（临时插桩测过一次，提交前已移除）：t=54ms 起流达到 3 帧，t=54ms 发 Disconnect，t=509ms 观测到 Reconnecting，t=509ms 发 Reconnect，t=1522ms 观测到 Connected 且 nReconnects>=1（nFramesAtRecover=52），t=2023ms 帧数涨到 76，整条用例 2.05 s（预算 20 s）。3 遍稳定，5 条用例 42 项断言全过。**`CameraSupervisor.cpp` 过期注释改写**（台账 Ruling 7 分诊 ⑥）：`checkOne()` 里"nRef>0 这个 guard 顺带处理了两者都是 0（刚 add()、从没连过）的情况"这句已不成立——评审修复轮 1（I1）后 `add()` 无条件把 `nStartedGrabUs` 播种成调用那一刻的 `now()`，"两者都是 0"不可达，改写成"nRef>0 这个 guard 因此只剩防御意义"。**`recipes/soak_fake.json`**（新增）：`Cam1` = `Fake` 品牌、`poolBlocks=8`、`expectedFps=30`、`features{Width:640,Height:480,AcquisitionFrameRate:30}`，一个「假相机工位」Continuous 模式，图像源（`toGray:true`）→ 判定（不配规则）。`--soak 5` 假相机连跑：**首次尝试被并行会话的并发构建打断**（`quartz.exe` 已 `LoadLibrary` 加载的 `quartz_tool_ocr.dll` 被对方 MSVC 增量链接原地重写，进程在约 90–100 秒处无声终止，Windows 事件日志与 `logs/crash/` 均无记录，此前全部采样健康——按任务约束预案判定是"对方重编覆盖"而非本进程逻辑缺陷）；确认对方构建静置后重跑一次：跑满 300 秒、30 条 `soak` 采样、8944 帧、平均 fps≈29.8、result=pass、退出码 0，六条判据全 ✓（崩溃目录 0/0；池借不到 0/8944=0%；队列丢弃前后半段均 0；帧龄峰值 1793us/上限 500000us；RSS 45.18→45.29MB 增长 0.24%；看门狗 Alarm 末值 0）。**文档四份**：`docs/验收记录-S2b.md`（新增，结果一览/裁定表 Ruling 1–7/评审链 T1–T6/人工验收清单/遗留分诊，含 S2-a 复审遗留 M12/M6/I5/⑯ 的最终去向）；`src/03相机/README.md`（`CameraSupervisor` 状态改「S2-b 已落地」并补能力描述，`CameraPool` 改「未做，S3 前评估是否需要」）；`src/09界面/README.md`（补 `StatsPanel` 一行）；`HANDOFF.md`（改写为「S2 完成，待真机验证 + 终审，下一步 S3」）。全量回归：`quartz_tests.exe` 178 跑 + 1 skip，178 passed / 0 failed，2156 项断言全过，3 遍稳定（并行会话的 OCR 修复已提交 `95982ce`，与本任务改动零交集）；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`。构建零警告零错误（`/W4`）
- **关联功能**: S2-b 监视与长跑 Task 6（收尾：验收记录 + 假相机连跑 + 重连整链集成验证，S2-b 六任务全部完成）

### 22:40 - OCR 修复轮 1：默认剔除拒识段出 rejectCount，闭运算默认惰性
- **修改文件**: `src/06检测工具/16OCR/OcrParams.h`, `src/06检测工具/16OCR/OcrParams.cpp`, `src/06检测工具/16OCR/OcrTool.cpp`, `src/tests/TestOcr.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Ruling 32/33/34 两条 Important + 三条 Minor。**Ruling 32**：新增 Bool 参数 `ignoreReject`（默认 `true`）——追溯工具最核心用法是拿识别文本比对人类可读期望值，而 `chr(26)` 拒识占位符混进去会让比对永远失败（在自己的主用例上就复现）；`true` 时 `text`/`charCount` 剔除拒识段、`confidence` 的 min 不含拒识段，剔除数量出到新字段 `rejectCount`（诊断用，不接判定参数，YAGNI）；`false` 时保留原始行为（三者都含拒识段），`rejectCount` 仍输出（不受 `ignoreReject` 影响，两态语义与 `charCount` 同款：出图 NaN，扫了是真实值含 0）。`expectText`/`font`（DotPrint 显示文本追加提示）加 `strTip`。**Ruling 33**：`closeWidth`/`closeHeight` 默认从 7×7 改成 1×1（恒等闭运算）——7×7 对全部 8 种字体（其中 7 种连续印刷字体）无条件生效但从未验证过粘连风险，1×1 让默认状态对连续印刷字体零影响，点阵/喷码字体现场按需调 5~9（`strTip` 提示）；补一条 `closeWidth=closeHeight=1` 时 `charCount>30` 的区分力回归（对应 RED 阶段实测的 136 量级，锁进回归防止参数失效）。**Minor（Ruling 34）**：删除 `HALCONROOT/ocr/<name>` 绝对路径退路（裸文件名直接命中，退路是零覆盖死代码，删除后一并去掉 `PathExpand.h` 的 include）；`ReadOcrClassMlp/Cnn` 偏差注释改成统一前缀格式。**TDD**：改参数前先跑默认路径 `expectText="0649H0306"` 用例确认在旧实现下失败（RED：`TestOcr.cpp(113): CHECK(ok) is NOT correct`），实现后转 GREEN。实测重新钉死：默认路径 MLP `charCount=9`、`text="0649H0306"`、`rejectCount=3`、`confidence=0.437748`（与含拒识段时完全一样——本图置信度最低的字符本就不是被拒识的那几个）；CNN `charCount=10`、`text="06NWH0306W"`、`rejectCount=2`、`confidence=0.316585`；`ignoreReject=false` 路径的两条旧钉死断言（含 `chr(26)` 的原始文本、`charCount=12`）迁移保留未删除。`-SourceFilter "*TestOcr*"`：`total=1 passed=1 failed=0`；全量连跑 3 遍稳定 `total=178 passed=178 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR）修复轮 1，评审 Ruling 32/33/34

### 22:08 - OCR 算子：字符分割+MLP/CNN 字体识别，T1 七个检测算子收尾
- **修改文件**: `src/06检测工具/16OCR/OcrParams.h`（新增）, `src/06检测工具/16OCR/OcrParams.cpp`（新增）, `src/06检测工具/16OCR/OcrTool.h`（新增）, `src/06检测工具/16OCR/OcrTool.cpp`（新增）, `src/06检测工具/16OCR/Plugin.cpp`（新增）, `src/06检测工具/16OCR/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestOcr.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增第三个追溯类算子 `quartz_tool_ocr`（`Ocr`，`category()`「追溯」）：经典 OCR（字符分割 + HALCON 预训练字体识别），不做 Deep OCR（YAGNI，等 S6 落地后加 `engine` 参数平滑升级）。分割管线：`ReduceDomain(rect1 ROI)` → `Threshold`（`polarity=dark` 取 `[0,threshold]`、`bright` 取 `[threshold,255]`）→ `ClosingRectangle1(closeWidth,closeHeight)` → `Connection` → `SelectShape({"width","height"},"and",{wMin,hMin},{wMax,hMax})` → `SortRegion("character","true","row")`。按字体扩展名分派分类器（不做独立 `engine` 参数）：`.omc`→`HOCRMlp`+`DoOcrMultiClassMlp`，`.occ`→`HOCRCnn`+`DoOcrMultiClassCnn`，句柄按字体名缓存，读字体先试裸文件名、失败退到 `${HALCONROOT}/ocr/<name>`（实测裸名直接命中，退路代码留着未触发）。`text` 拼接各字符 `Class`；`confidence` 取全字符**最小值**（不取平均）；`charCount` 两态（分割不到字符=0，ROI 出图=NaN，与 `confidence` 同步两态）。**TDD**：RED 阶段不做闭运算直接 `Connection`，`dot_print_01.png` 点阵被切碎，`charCount` 实测 136（3×3 核，另一次量出 116），远超正常码文的量级；补 `ClosingRectangle1` 并把核大小暴露成参数 `closeWidth`/`closeHeight`（Field 层，1~50，计划外允许项）：7×7 收敛到 `charCount=12` 且与 9×9 结果一致，默认取更保守的 7×7。**踩坑**：`DoOcrMultiClassMlp/Cnn` 返回的 `Class` 对无法识别的字符不是空串，而是 `chr(26)`（HALCON 文档 `create_ocr_class_mlp.html` 原文："The rejection class is by convention an additional symbol chr(26)"）——`text` 字段原样保留该控制字符（不做静默过滤，保真优先），测试钉死实测值：`DotPrint_0-9A-Z_Rej.omc` 识别文本 `"06"+chr(26)+"49H"+chr(26)+"0306"+chr(26)`（confidence=0.437748），`Universal_0-9A-Z_Rej.occ`（CNN 交叉验证分支）识别文本 `"06NW"+chr(26)+"H"+chr(26)+"0306W"`（confidence=0.316585，2 个分隔符被误判成字母而非拒识，与 MLP 结果不同，证明两条分支各自真跑）。**brief 偏差记录**：控制方已核实块称 `HOCRMlp::ReadOcrClassMlp`/`HOCRCnn::ReadOcrClassCnn` 的成员函数写法在类 API 里不存在——实际直读 `HOCRMlp.h:141`/`HOCRCnn.h:139` 发现两个非静态成员重载确实存在，与已核实块表述有偏差；因两种写法都能正确工作、控制方裁定的构造函数+赋值写法更清晰，故遵照裁定实现，代码内留注释记录该偏差。四处 CMake 接线（自身目录/父目录/`tests/CMakeLists.txt`/`tests/plugins/CMakeLists.txt`）确认齐全。分文件 `TestOcr.cpp`：`total=1 passed=1 failed=0`（52 项断言）；全量连跑 3 遍稳定 `total=177 passed=177 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR，七个算子最后一个，S1 设计 §5.6）

### 21:54 - S2-b Task 5：`--soak` 无头连跑与六条判据（S2-b 全部完成）
- **修改文件**: `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/SoakVerdict.h`（新增）, `src/10应用/SoakVerdict.cpp`（新增）, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/TestSoakVerdict.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: `CommandLine` 新增 `--soak <分钟>`（int ≥1，否则 `bValid=false`），`CommandLineOptions.nSoakMinutes`/`HeadlessOptions.nSoakMinutes`（0=未给），`main.cpp` 聚合初始化补最后一个实参。新增纯函数 `soakVerdict(vecSamples, nMaxAgeLimitUs)`（`SoakVerdict.h/.cpp`）：六条判据——①`nCrashDirs` 末==首；②池借不到/总帧 <0.1%（总帧0判「没有帧」）；③队列丢弃后半段增量≤前半段×1.5（前半段0时后半段≤5）；④所有采样 `nMaxAgeUs`<上限；⑤RSS 从基准样本（`min(30,max(1,n/10))`）到末值增长<5%；⑥`nWatchdogAlarms` 末值==0；样本<2条判「样本不足」；`strSummary` 六行各带数值与✓/✗。`HeadlessRunner::run()` 新增 `opt.nSoakMinutes>0` 分支：装配/`startAll` 同既有路径，主循环每 1s 采 `collectStats()` 滚动本窗口最大帧龄、每 10s 落一条 `SoakSample`（RSS 用 `GetProcessMemoryInfo`，链 `psapi`；崩溃目录数 `QDir(logs/crash).entryList(...).size()`）并打一行 `soak t=... frames=... fps=... pool=.../.../.  q=.../.../. maxAgeMs=... rssMB=... wdAlarms=...` 后立即 `flush()`；到点 `stopAll` → `soakVerdict` → 打印总表 → `result=pass|fail` → 退出码 0/7。station/node 两行打印逻辑从原按帧数收敛路径抽成局部 lambda `printStationBlock`，两条路径共用（行为不变，已用既有 `TestHeadless.cpp` 精确字符串断言回归验证）。Tally 在 soak 模式下改用 `numeric_limits<quint64>::max()` 封顶（不按 `nFrames` 提前截断 node 级统计）。**TDD**：先加 `TestSoakVerdict.cpp` 五条用例注册进 `quartz_tests`（仿 `SolutionAssembler.cpp` 的路数，`SoakVerdict.cpp` 直接列进测试目标源文件），`cmake --preset` 因 `SoakVerdict.cpp` 不存在报 RED；实现后转 GREEN。**踩坑**：`QString::arg()` 不认 printf 的 `%%` 转义（单个 `%` 本就原样保留），最初写 `%3%%` 在 `--soak 1` 冒烟里印出双百分号 `0.0000%%`，改回单 `%` 修复。全量连跑 3 遍稳定 `177 passed 0 failed 1 skipped`（2110 项断言，较改动前 171 跑+1 skip 基线净增 5 个 soak 用例；过程中一度看到 1 条无关失败 `TestOcr.cpp:57 CHECK(dCharCountMlp<=30.0)`，`git status` 核实 `src/tests/TestOcr.cpp`/`src/06检测工具/16OCR/`/`src/06检测工具/CMakeLists.txt` 均为并行会话 OCR 任务未提交的在途文件，与本任务改动零交集，且该失败自身不可复现——后续连跑再未复现，判定为并行会话瞬时状态噪声）。无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1`（缺省 `recipes/default.json` 刹车盘方案，10 fps）实跑 60 秒：6 条 `soak` 行、`frames=605`、六条判据全 ✓、`result=pass`，退出码 0。构建零警告零错误（`/W4`）。S2-b 计划 Task 1–5 全部完成
- **关联功能**: S2-b 监视与长跑 Task 5（soak 连跑判据，S2-b 计划收尾）

### 21:22 - T1 Task 6 评审前补（Ruling 30）：反相图验 polarity 下发，stop_after_result_num 具名常量
- **修改文件**: `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/tests/TestDataCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审前裁定两条顾虑：① 修复无区分力用例——要补；② `stop_after_result_num=1000` 写死——判 Minor，不暴露参数（上限非判定阈值，YAGNI），但魔数须改具名常量。**Minor 处理**：把局部 `const Hlong kMaxSearchSymbols = 1000;` 提到文件级匿名命名空间，改 `constexpr`，注释集中到定义处（原依据不跟 countMax 挂钩的说明），`run()` 内只剩引用。**Important 处理（Ruling 30）**：原示例图 `ecc200_cpu_001.png` 是深底浅码，`polarity="any"` 与 `"dark_on_light"` 结果一样，测不出 brief 缺陷①（`any` 时跳过下发）的修复。在现有 TEST_CASE 里加一段：`HImage::InvertImage()`（`HImage.h` 确认无参成员函数返回 `HImage`）把图反相成浅底深码；`polarity="any"` 断言 `count>=1`、码文钉死值不变、`ok=true`；`polarity="dark_on_light"`（深底浅码专用）断言 `count==0`、`ok=false`——直接证明参数真的下发且生效；`polarity="light_on_dark"` 正向确认取值名对，`count>=1`。**RED**：临时把 `SetDataCode2dParam("polarity",...)` 改回 brief 原始的 `if (polarity != "any") ...` 跳过写法，重编重跑，`TestDataCode.cpp:71-73` 三处断言在反相图 `polarity="any"` 分支报错（`count: 0>=1` 失败、码文比对失败、`ok` 为 `false`——`standard` 档隐式默认落成 `dark_on_light`，在浅底深码图上读不到），与 diff 核对改动前后 `DataCodeTool.cpp` 逐字节相同确认已还原。GREEN 后 `-SourceFilter "*TestDataCode*"` 连跑 3 遍稳定 `RESULT total=1 passed=1 failed=0`（72 项断言，较修复前净增 14 项）；全量连跑 3 遍稳定 `RESULT total=171 passed=171 failed=0`（2047 项断言）
- **关联功能**: T1 工具库 Task 6 评审前修复轮 0（二维码 polarity 下发区分力用例、魔数具名化）

### 21:12 - T1 Task 6：二维码算子 quartz_tool_datacode，类型切换重建句柄
- **修改文件**: `src/06检测工具/15二维码/DataCodeParams.h`, `src/06检测工具/15二维码/DataCodeParams.cpp`, `src/06检测工具/15二维码/DataCodeTool.h`, `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/06检测工具/15二维码/Plugin.cpp`, `src/06检测工具/15二维码/CMakeLists.txt`, `src/06检测工具/CMakeLists.txt`, `src/tests/TestDataCode.cpp`, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增（含三处 CMakeLists 接线）
- **修改内容**: 新增第二个追溯类算子「二维码」（`HDataCode2D`）。输出字段与一维码逐一同名（`text`/`texts`/`codeType`/`count`+`ok`/`items`/`overlay`）。核心差异：`codeType`（符号类型）在 `CreateDataCode2dModel` 建模时定死，运行时改参数换不了，缓存 `m_strModelType` 与当前参数比对，不一致才重建句柄；`codeType` 没有 `auto`，输出直接回显参数（对着 `get_data_code_2d_results.html` 核实结果名里没有 `symbol_type`）。HALCON 签名先读 `HDataCode2D.h` 核实：`SetDataCode2dParam` 的 `char*` 重载只接字符串对，数值参数 `timeout` 走 `HTuple` 重载；`FindDataCode2d` 返回 `HXLDCont`（不是一维码的 `HRegion`），轮廓用 `GetContourXld`。发现并修正 brief 示意代码两处经文档/实测双重确认的缺陷：① `polarity="any"` 时跳过下发——`default_parameters` 复位后 standard 档的隐式默认是 `dark_on_light` 而非 `any`（`set_data_code_2d_param.html` 原文核实），照抄会导致面板显示与实际解码行为不一致，改为无条件下发；② `FindDataCode2d` 传空 `GenParamName/GenParamValue`——`find_data_code_2d.html`「Functionality of the symbol search」明确「不指定 `stop_after_result_num` 时找到第 1 个即停」，双码用例实测 RED（count 恒为 1），照抄会让 Step 2 自己要求的 `texts` 多码用例失真，改为显式传 `stop_after_result_num=1000`（与 countMax 判定阈值解耦，保证 `count` 反映物理真实数量而非被判定阈值提前截断）。测试完整转写自 `TestBarCode.cpp`，额外补类型切换重建句柄用例（切 QR Code 读 DataMatrix 图应得 0，切回后再读应 ≥1）与多码 `texts` 用例（`TileImagesOffset` 上下拼接）；钉死解码码文 `"T249A601\r\n1082"`（HALCON 自带 `ecc200_cpu_001.png`，中间是实测确认的 CR+LF）。RED：先漏 `lstEnumText`/`lstEnumValue` 类型不匹配致编译失败（C2679），修复后跑出 4 处断言失败（解码字符串占位符错误 + 多码 count=1 非 2），逐一定位修复后 GREEN。`-SourceFilter "*TestDataCode*"`：`RESULT total=1 passed=1 failed=0`（58 项断言）连跑 3 遍稳定；全量连跑 3 遍稳定 `RESULT total=171 passed=171 failed=0`（2033 项断言）
- **关联功能**: T1 工具库 Task 6（追溯类第二个算子，二维码识别）

### 21:02 - S2-b Task 4：StatsPanel 统计面板与相机离线/看门狗/超时界面标红
- **修改文件**: `src/09界面/运行画面/StatsPanel.h`（新增）, `src/09界面/运行画面/StatsPanel.cpp`（新增）, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/10应用/main.cpp`
- **修改类型**: 新增/修改
- **修改内容**: 新增浮动 `StatsPanel`（`quartz_ui`，浮层写法抄 `PropertyDrawer`：父为主窗口本身、`raise()`、初始 `hide()`，宽 360 高由 `MainWindow::layoutOverlayWidgets()` 按视图高一半封顶算，靠左下与右上角抽屉不重叠）：一棵两列「项|值」`QTreeWidget`，`分组(相机/队列/工位/看门狗) → 实例(每台相机/每工位/每worker一棵子树) → 指标叶子行` 三层。`setProvider(fn)` 注入 `std::function<vision::RuntimeStats()>`；`showEvent` 立即刷一次并起 1 秒 `QTimer`，`hideEvent` 停（不可见零开销）。刷新用 `findOrCreateChild` 按列 0 文字原地查找/新建（不 `clear()` 整树），新建子项 `setExpanded(true)`、已存在子项刷新时绝不碰展开状态——这是"保留展开状态+缺省全展开"的实现关键；`pruneStale` 倒序删掉这一轮数据里消失的旧实例，防幽灵行。相机顶层行与「状态」叶子行在 `strState != "Connected"` 时用 `QBrush(Qt::red)` 标红并显示「离线（重连中，第 N 次）」（brief 明文两行都要标红）；看门狗同款处理 worker 顶层行 + 「状态」叶子行（`state != Ok`）。相机 14 项指标（状态/型号/序列号/帧数/fps/丢包/池饿/SPSC丢/重连次数/池总/在用/峰值/借不到/块字节）、队列 6 项（推入/取出/丢弃/过期/峰值/最近帧龄ms）、工位 6 项（runs/pass/notOk/aborted/timeouts/平均ms）、看门狗 2 项（周期/状态）均严格对齐 brief 枚举，未额外加字段（如 `nFree`/`strBrand`/`nOk`）。provider 为空时只显示「未接统计源」占位行（决议）。`nBlockBytes` 是 `size_t`，`QString::number` 前显式 `static_cast<qulonglong>`（不赌 MSVC x64 下 size_t==qulonglong 这条平台巧合，CLAUDE.md 记录过 `std::min(int,qsizetype)` 同类歧义教训）。`RailBar::setStationAlarm(strStation, strText)`：新增 `m_mapAlarm`（工位→告警文本，空串清除）与 `m_mapLastOk`（工位→最近一次 bLastOk，供告警解除时复原颜色，不追溯黄色瞬时态——告警解除时那多半已时过境迁）；抽出 `paintNormal`/`paintAlarm` 两个唯一产出点（同 `paintUnrun` 的既有模式），`setStationState` 尾部先查 `m_mapAlarm` 非空则强制走 `paintAlarm`（告警优先级高于 bLastOk 判定色，即使告警期间又收到一条正常记录也不会被悄悄盖掉），`setStationAlarm` 自己既能画红底白字「!」也能在解除时立即用缓存复原（不等下一条 `onFlushed`——相机离线期间这个工位很可能根本没有新记录进来）；`setStations` 换方案时连带清空这两个新 map。**RailBar 现状核实**：工位点实际是 `QListWidget` 逐项文字+`setForeground`/`setToolTip`（不是 brief 猜测的 `paintEvent`/`QPainter`），标红改在 `paintAlarm`/`paintNormal` 里做，tooltip 沿用 `QListWidgetItem::setToolTip` 现成机制，未新增 `event(QEvent::ToolTip)`。`MainWindow`：新增 `setStatsProvider(fn)`（先转给 `m_pStats->setProvider`，再 `std::move` 存自己一份 `m_fnStats` 供 `onCameraLinkChanged` 现查 `cameraStations`——决议：面板未显示时也直接现调一次 provider，不依赖面板轮询节奏）；`onCameraLinkChanged`：断开时对 `cameraStations` 里该相机名下每个工位 `setStationAlarm(工位,"相机 X 离线（重连中，第 N 次）")`，恢复时清空 + `showStickyHint("相机 X 已恢复（第 M 次重连）")`；`onWatchdogAlarm`：`nState==Alarm`（转回 `foundation::Watchdog::State` 比较，不裸写数字）时 `showStickyHint("看门狗告警：<worker> 已静默 <ms> ms")`；`onFlushed` 里趁 `m_mapCounter` 的旧快照 `it` 还没被覆盖，先取出 `nTimeoutsBefore`，`counters.nTimeouts` 真涨了才弹一次「工位 X 软触发超时（累计 N）」sticky（不是每条 `onFlushed` ≤10次/秒都重复报）。新增「统计」浮动按钮，插在「属性」与「启动/停止」之间（与「属性」同属纯视图开关，不挤占「启停」刻意远离右边缘的既有安全考量），恒可见（不受 `setRunControl` 门控）；`layoutOverlayWidgets()` 四按钮公式随之整体右移一档。`main.cpp`：`window.setStatsProvider([&assembler]{return assembler.collectStats();})` 与两条 `AlarmBridge`→`MainWindow` 的 `connect`，放在 `window` 构造与既有两条 `connect` 之后、`startAll()`/`show()` 之前，`alarmBridge` 声明早于 `window`（既有声明顺序契约）没有生命周期风险。**分层自审**：`MainWindow.h`/`StatsPanel.h` 只 `#include "RuntimeStats.h"`（Task 1 特为界面设计的纯数据 DTO），不 `#include "SolutionAssembler.h"`，`quartz_ui` 未新增链接项（`RuntimeStats.h`/`Watchdog.h` 已经通过 `quartz_vision`→`quartz_abi`→`quartz_foundation` 的既有 PUBLIC 链接传递可见，`AlarmBridge.h` 早就在用同样的传递路径）。**无自动化用例**（QWidget/原生 HWindow 无法离屏构造，S1-b 裁定 4 同款）：闸门改为零警告 + 全量回归 + 两条界面冒烟 + 人工代码走查。构建 `quartz_tests`（连带 `quartz`/`quartz_ui`/全部工具插件）：完整构建日志 55 行，`grep -ci warning`=0、`grep -ci " error "`=0；`RailBar.obj`/`MainWindow.obj`/`StatsPanel.obj` 时间戳核实确系本次重编（并非 MSBuild 输出里没显示文件名就当没编译）。全量 `quartz_tests.exe`：`170 passed 0 failed 1 skipped`（本任务基线 170/0/1skip 完全不变）+ 新增 1 个 test case 失败，经 `git status`/`git log` 核实 `TestDataCode.cpp`/`06检测工具/15二维码/`/三个 `CMakeLists.txt` 均为并行会话（二维码任务）未提交的在途 TDD 改动，与本任务改动的文件（`RailBar*`/`MainWindow*`/`StatsPanel*`/`main.cpp`/`09界面/CMakeLists.txt`）零交集，失败断言内容（`ecc200_cpu_001` 解码/`count`）与统计面板/告警标红无关，判定为无关噪声不予处理。冒烟前 `find build/Debug -name "*.shm" -delete` 清形状匹配缓存。**冒烟 1**（PowerShell `Start-Process` 缺省方案 + `Start-Sleep 12` + `CloseMainWindow()`）：`ExitCode=0`，日志窗口 21:00:24–21:00:36 共 32 行、`grep ERROR`=0（仅 SimCamera 尺寸不符的既有 WARN），`logs/crash/` 内容前后一致（仍 0 个子目录）。**冒烟 2**（`--solution recipes/hik.json`，真机序列号未接）：`ExitCode=4`，日志 `[ERROR] assemble: 相机 Cam1 打不开：未枚举到任何海康相机`（预期内的装配失败提示，非崩溃信号）+ `CloseMainWindow()` 成功关掉 `QMessageBox::critical` 弹窗（`MainWindowTitle='Quartz'` 即弹窗本身，`assembler.build()` 失败发生在 `MainWindow` 构造之前）、`logs/crash/` 同样 0 个新子目录，进程未崩溃，符合"预期装配失败提示但进程不崩"
- **关联功能**: S2-b 监视与长跑 Task 4（统计面板 + 相机离线/看门狗告警/软触发超时界面标红，S2-b 收尾）

### 20:43 - T1 Task 5 修复轮 1（评审 Important + Ruling 29）：auto 码制用例、码文比对哨兵上限
- **修改文件**: `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅、Approved，五处 HALCON 签名逐条核实正确，双码用例与 count 的 0/NaN 两态判有效；一条 Important 一条 Minor（并入 Ruling 29）要修。**Important**：实现真的查了 `GetBarCodeResult(0,"decoded_types")`，但没有一条用例把 `codeType` 设成 `"auto"`——两处 `codeType=="Code 128"` 断言都是在参数本身已是 `"Code 128"` 时跑的，实现退化成「原样回显参数值」也照样全绿，对 decoded_types 路径零区分力。补一段：`ps.set("codeType","auto")` 后 `run()`，断言 `count>=1`、`text=="MVTec Software GmbH"`、`codeType` 精确等于 `"Code 128"`（真检出的类型，不是 `"auto"`）。**RED**：临时把 `BarCodeTool.cpp` 里 `decoded_types` 查询那几行换成直接回填 `m_params.codeType()`（模拟退化实现），重编重跑，新断言在 `TestBarCode.cpp:65` 报 `CHECK(codeType=="Code 128")` 失败（读到的是 `"auto"`），确认测试真的有区分力；随后从改动前的备份整体还原 `BarCodeTool.cpp`，恢复正确实现。**Minor（Ruling 29）**：`expectText` 的 `CheckItem` 原来 `dMin=dMax=1`，面板显示成「1.000 / 1.000–1.000」，不可读，且 Task 6 二维码要照抄这段。改成 `dMin=1.0, dMax=1e9`（走既有哨兵约定，`CheckItem::unlimited(1e9)` 为真，面板上限显示「—」），整行读作「码文比对 1.000 ≥1 ✓」；就地留注释说明为什么不用 `dMin=dMax=1`。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（55 项断言，较修复前 49 项净增 6 项）；全量连跑 3 遍稳定 `RESULT total=170 passed=170 failed=0`（1975 项断言）
- **关联功能**: T1 工具库补齐 Task 5 评审修复轮 1（Important：auto 码制覆盖；Ruling 29：码文比对 CheckItem 编码，Task 6 二维码沿用）

### 20:27 - T1 Task 5 评审前补（Ruling 28）：texts 多码用例
- **修改文件**: `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审前控制方裁定 Task 5 报告里的 concern 1（`texts` 复数字段无专门测试）要补，因为 `texts` 是下一个任务「二维码」要照抄的契约字段。示例图只有单码，用 `HImage::ConcatObj` 把 `code12801.png` 接成 2 元素图像元组，再用 `TileImagesOffset` 上下拼接（第二张贴在「第一张高度+20px 间隔」处，避免两个符号的静区粘连）造一张 771×1554 的双码图。**HALCON 偏差（实测确认）**：`Row1`/`Col1`/`Row2`/`Col2` 传单元素 `HTuple(-1)` 想让它广播到两张图，报 `HALCON error #1403: Wrong number of values of control parameter 3`——`tile_images_offset` 不像大多数算子那样把标量参数自动广播到多个输入对象，长度必须与 `Images` 的对象数一一对应，改成两个 `-1` 的 2 元素 `HTuple` 后解除。新增断言：整幅 ROI 覆盖双码图、`countMin=countMax=2` 时 `count==2`（精确）、`texts` 长度 2 且两条都钉死 `"MVTec Software GmbH"`、`text`（首个）与 `codeType` 口径不变、`ok=true`；反向 `countMax=1` 时 `count` 仍是 2 但 `ok=false`，证明个数判定确实在起作用。用例结束复位 `table`/`ps` 回单码图状态，避免影响后续的基准系平移用例（该用例靠读取符号轮廓质心定位）。**RED 实况**：先写断言直接跑，命中的是测试自己构造图像时的 HALCON 异常（#1403，上述广播假设错误），不是 `BarCodeTool.cpp` 的缺陷——doctest 报"THREW exception: unknown exception"（`HException` 不是 `std::exception` 子类，未加 try/catch 时该异常穿透显示为"unknown"），加临时 try/catch 打印 `ErrorMessage()` 定位到具体是哪个参数错。修正测试的 `HTuple` 构造后一次性转 GREEN——`count`/`texts`/`ok`/`countMax` 判定这几条路径在 `BarCodeTool.cpp` 里本来就已经按元组语义正确实现（`htDecoded.Length()`/逐元素 `.S()`/`CheckItem::inRange`），如实记录为「实现已覆盖，本用例是回归守护，不是缺陷修复」，未改动 `BarCodeTool.cpp`/`BarCodeParams.cpp` 一行代码。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，较修复前 34 项新增 15 项）；全量连跑 3 遍稳定 `RESULT total=170 passed=170 failed=0`（1969 项断言）
- **关联功能**: T1 工具库补齐 Task 5 评审前修复（Ruling 28，concern 1 闭环）

### 20:13 - T1 Task 5：一维码算子 quartz_tool_barcode（首个追溯类算子）
- **修改文件**: `src/06检测工具/14一维码/BarCodeParams.h`（新增）, `src/06检测工具/14一维码/BarCodeParams.cpp`（新增）, `src/06检测工具/14一维码/BarCodeTool.h`（新增）, `src/06检测工具/14一维码/BarCodeTool.cpp`（新增）, `src/06检测工具/14一维码/Plugin.cpp`（新增）, `src/06检测工具/14一维码/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestBarCode.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `BarCode`（`staticTypeName`="BarCode"，显示名「一维码」，`category()`="追溯"——七个算子里第一个非「测量/检测」类，为下一个任务「二维码」定字段名与判定写法范例）。ROI 只有 `rect1` 一种形状（条码框轴对齐，条码本身可斜由 `find_bar_code` 自己找方向），照 C4 `placeRoi()` 的 `else` 分支折成 rect2 再过基准系，不搭三形状切换。`HBarCode` 句柄缓存在成员（`m_model`/`m_bModelReady`），参数每轮 `SetBarCodeParam` 热下发。**写代码前逐个核对 HALCON 头文件，发现 brief 三处偏差**：① `FindBarCode` 返回值（`SymbolRegions`）是 `HRegion`，不是 brief 原稿写的 `HXLDCont`（`HBarCode.h` 三个重载与 `find_bar_code.html` 文档双重确认），轮廓要用 `HRegion::GetRegionContour`（同 `BlobTool` 处理连通域的手法），不是 `HXLDCont::GetContourXld`；② `SetBarCodeParam` 数值标量只有 `(const char*, double)` 一个重载，没有独立的 `Hlong` 重载，`'timeout'`/`'element_size_min'` 都走这个 `double` 重载，brief 建议的 `static_cast<Hlong>` 只是多绕一圈转回 double，改成直接 `static_cast<double>`；③ `DecodedDataStrings` 出参用 `HTuple*`（不是 `HString*` 的单值重载）——`codeType` 允许一次读出多个码，`HString*` 那个重载只接受单值结果，多码场景运行期会报错。`codeType=auto` 时的实际码制：`GetBarCodeResult` 的 `ResultName` 确认支持 `'decoded_types'`（`get_bar_code_result.html` 文档核实，专为 autodiscrimination 场景设计），比回填参数值更有信息量，取候选号 0（首个符号，与 `text` 只取首个码文口径一致）。`count` 语义按纪律分三档：读到码=真实个数（含 1）、读不到码/超时=真实值 0（不是 NaN）、ROI 出图=NaN（没扫，`bOutside` 分支直接跳过 `HBarCode` 调用）；`expectText` 非空时加「码文比对」`CheckItem`（`dValue` 1/0 表示相等与否，`dMin=dMax=1`）。三档状态语义：读不到码/超时→`Ok`+`ok=false`（业务 NG）；ROI 出图→`Ok`+NaN+`ok=false`；无输入图→`BadInput`；HALCON 异常→`Failed`（`catch` 里 `m_bModelReady=false`）。**TDD**：Step1 只建头文件+三个 CMakeLists 接线（不建 .cpp），`cmake --build` 真实触发 CMake configure 报 `Cannot find source file: BarCodeParams.cpp`，确认 RED；建齐 5 个源文件后转 GREEN，但首次 `registry.create("BarCode")` 返回空——排查发现 CMake 早先那次失败 configure 残留了一个只含 moc 编译项、不含真实 5 个源文件的半成品 `quartz_tool_barcode.vcxproj`（因为 `14一维码/CMakeLists.txt` 本身内容自始至终没变过，CMake 增量检查看不出"该重新 configure"），DLL 编出来但导出表是空的（`dumpbin -exports` 验证 0 个导出）；`touch` 该文件强制 `cmake --preset vs2026` 重新 configure 后 `quartz_tool_barcode.dll` 正确导出 `quartzToolAbi`/`quartzRegisterTools` 两个符号，问题解除。**测试强化**：非空断言升级为精确值——HALCON 自带 `code12801.png` 实测解码文本钉死 `"MVTec Software GmbH"`、`codeType` 钉死 `"Code 128"`。**补测**（brief Step2 字面用例未覆盖、按继承纪律补上）：① 基准系平移用例——从已解出符号轮廓算出条码真实质心与包围盒，构造一个偏移 (300,300) 的窄 ROI 配合同幅度 `HomMat2dTranslate` 推回条码上，解码仍成功且码文比对钉死，证明 `hoBase` 真正落到 `placeRoi()` 里；反向巨大平移 (9000,9000) 把 ROI 推出图外，验证 `count` 此时真正是 NaN（区别于"读不到码"的 0）、`ok=false`、`overlay` 仍画 ROI 框。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（34 项断言）；全量连跑 3 遍 `RESULT total=170/170/169 passed=... failed=0`（total 因并行 S2-b 会话同时改测试文件而波动，`failed=0` 稳定）。构建期间两次撞到与 S2-b 并行编译的文件锁（`PDB`/`tlog` 被占用），按纪律重试一次即通过
- **关联功能**: T1 工具库补齐 Task 5（一维码，为 Task 6 二维码打字段名与判定写法样板）

### 20:10 - S2-b Task 3：告警桥 AlarmBridge、软触发超时节流、看门狗回调接线
- **修改文件**: `src/07适配层/AlarmBridge.h`（新增）, `src/07适配层/AlarmBridge.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestAlarmBridge.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `quartz::ui::AlarmBridge`（`07适配层`，编进 `quartz_ui` 静态库）：看门狗巡检线程与 `CameraSupervisor` 监视线程的回调都不在主线程，界面对象只能在主线程碰，桥挂在主线程，`postWatchdog`/`postCameraLink` 任意线程调用，内部 `QMetaObject::invokeMethod(this, lambda, Qt::QueuedConnection)` 把全部参数按值捕获后投递、真正 `emit` 时已经在主线程；未用 `Q_DECLARE_METATYPE`/`qRegisterMetaType`（lambda 投递不经元类型系统）；lambda 显式列 `this`（不用 `[=]` 隐式捕获——C++20 起隐式捕获 `this` 已弃用，`/W4` 会警告，撞零警告线）。`StationRunner` 新增成员 `LogThrottle m_timeoutThrottle{1000*1000}`（1 s 窗口，不加锁——`publishTimeout()`/`runOne()` 均只在工作线程调用，与 `LogThrottle`「不加锁」的单线程契约一致，同 `CameraSupervisor::m_logThrottle` 是同一道理）：`publishTimeout()` 把原来无条件的英文 `QZ_LOGW` 换成节流版（键=`"timeout:"+工位名`，状态码固定 1），文案改成中文「工位 X 软触发超时（timeoutMs=..，累计 N 次，期间抑制 M 条）」；`runOne()` 发布前调 `m_timeoutThrottle.noteOk(...)`，之前坏过才报一条「已恢复」，连续/硬触发工位与一直正常的软触发工位每帧这一下都是廉价查表返回 false，不刷屏。`main.cpp`：`alarmBridge` 声明在 `bridge`/`throttle` 之后、`assembler` 之前（同一条声明顺序即生命周期契约：逆序析构时 `assembler` 先死，`alarmBridge` 后死），紧接着 `Watchdog::instance().setCallback(...)` 接上（`start()` 已在前面调过），`Alarm` 态额外补一条 `QZ_LOGE`；`assembler.setPublisher()` 之后接 `assembler.setCameraLinkCallback(...)` 转发到 `alarmBridge.postCameraLink`；退出段 `assembler.stopAll()` 之后、`shutdownFoundation()`（内部才真正 `Watchdog::instance().stop()` join 巡检线程）之前显式 `setCallback(nullptr)`，不依赖两行代码挨得近这种脆弱假设。`HeadlessRunner.cpp` 同一纪律：`std::atomic<int> nAlarms` 在 `Watchdog::start()` 之后登记回调（`Alarm` 计数+`QZ_LOGE`），结束段 `watchdogAlarms=N` 打在 `log dropped=` 之前，最终 `shutdownFoundation()` 之前 `setCallback(nullptr)`。CMake：`quartz_ui` 源文件组加 `AlarmBridge.h/.cpp`（`quartz_vision` 的 PUBLIC include/link 已经把 `Watchdog.h`/`CameraSupervisor.h` 的目录与 `quartz_foundation` 传递过来，不需要额外链接）；`src/tests/CMakeLists.txt` 补 `find_package(Qt6 REQUIRED COMPONENTS Test)`（顶层只找了 Core/Gui/Widgets，`QSignalSpy` 需要 `Qt6::Test`，只在测试目标要）、链接 `Qt6::Test`、POST_BUILD 拷 `Qt6Test.dll`（同 `Qt6Core.dll` 的理由）。**TDD**：先加 `TestAlarmBridge.cpp` 两条用例（brief 给定原文）接入构建但不建 `AlarmBridge.h`，构建失败 `C1083 无法打开包括文件 AlarmBridge.h`，确认 RED；实现后转 GREEN，`--source-file=*TestAlarmBridge*` 单独跑 2/2 passed（含 `QThread`→`QueuedConnection`→主线程 `QSignalSpy` 收到的真实跨线程投递，`spyWd[0][1]==2`即`Alarm`、`spyCam[0][1]==false`即 `Reconnecting`；`LogThrottle` 20 次超时仅 1 次真正记录、19 次抑制）。全量 3 遍稳定 `170 passed 0 failed 1 skipped`（较基线 168 多 2，为本任务贡献；其间一次穿插的 `TestBarCode.cpp` 失败是并行会话正在改的一维码工具中途状态，与本任务无关，之后三次连跑已确认稳定复现为 0 failed）。无头 `--frames 20 --fps 20`：`pass=20`、新增输出行 `watchdogAlarms=0`、`result=ok`、退出码 0。全程零警告（`quartz_tests`/`quartz` 两个目标的编译日志里唯一出现的是既有环境级 `LNK4099`「未找到 PDB」，对全部旧 .obj 一视同仁，与本次改动无关）
- **关联功能**: S2-b 监视与长跑 Task 3（告警出口：看门狗回调、软触发超时报警、AlarmBridge；窗口槽接线留给 Task 4）

### 19:41 - S2-b Task 2 评审修复轮 1：巡检可中止、起流时刻播种、跨插件时钟统一、回调加锁
- **修改文件**: `src/03相机/CameraSupervisor.h`, `src/03相机/CameraSupervisor.cpp`, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.cpp`, `src/tests/TestCameraSupervisor.cpp`
- **修改类型**: 修改
- **修改内容**: opus 评审 Task 2（1 Critical/4 Important/5 minor），逐条修复。**C1（Critical）**：`checkAll()` 原来一轮内对所有到期相机挨个调 `fnRestart`，真实相机重启 4~6 s，两台以上单轮就可能拖过 `stop()` 的 10 s 超时预算，超时后 `WorkerHost` 强制 `terminate()` 巡检线程，而 `fnRestart` 这时正持着装配器的 `m_cameraCtrlMutex`——线程被强杀等于这把锁永久锁死，`stopAll()` 此后每次调用都会卡死。修法：新增 `std::atomic<bool> m_bAborting`，`stop()` 在停宿主之前先置真、`start()` 时清；`checkAll` 循环每台之间查一次、`checkOne` 真正调 `fnRestart` 之前再查一次，为真立即放弃；`checkAll` 新增"本轮最多真正调用一次 `fnRestart`"的名额（`bool* pRoundBudgetUsed` 传给 `checkOne`），其余到期相机原样留到下一轮不改状态——把单轮最坏耗时从"N 台相机重启耗时之和"压到"一次重启"，`stop()` 的 join 最坏只用等一次在途重启。**I1**：`add()` 原来不播种 `nStartedGrabUs`（留 0），导致"开流成功但从未真正出帧"的相机（如触发模式配错、真机默认硬触发）永远测不出静默判据——`nRef=max(fnLastFrameUs()=0,nStartedGrabUs=0)=0` 让 `nRef>0` 这个 guard 永久短路掉整条判据。改成 `add()` 里播种成调用那一刻的 `now()`；新增测试钩子 `seedStartedGrabForTests()`，第三条用例改用它把播种时刻拨到 `now-10s`，让稍后设的 `nLast=now-5s` 能在 `max()` 里胜出。**I2**：`PluginCamera::onFrame()` 原来把 `m_nLastFrameUs` 存成 `pFrame->nTsUs`（海康插件按厂商 `nHostTimeStamp×1000` 换算），与 `CameraSupervisor::checkOne()` 用来做差的 `foundation::nowUs()`（`steady_clock`）不是同一时钟纪元——纪元偏差会让判据要么永远不触发（真断线判不出来），要么把健康相机判成永久静默、卡进重连死循环（假插件用 `nowUs()` 所以这条 bug 之前测不出来）。改成 `onFrame()` 直接存 `foundation::nowUs()`（主机到达时刻，与判据同源），厂商时间戳继续只留在 `RawFrame::nTsUs`（不同用途，不受影响）。**I3**：`SolutionAssembler::m_fnCameraLink` 原来无锁读写（`setCameraLinkCallback()` 写、监视线程转发 lambda 读），`std::function` 的拷贝赋值不是原子操作，是 UB。改成 `setCameraLinkCallback()` 与转发点都经 `m_statsMutex`（锁内拷一份、锁外调用，避免外部回调反过来卡自己）；头文件注释同步改写，删掉原来"约定不并发"那段站不住的口头保证。**I4**：原来只在每轮 tick 开头 `beat()` 一次，一轮如果卡在慢速 `fnRestart` 里会让 `camsup` 被看门狗判 Warn/Alarm——`checkAll` 新增 `fnBeat` 回调参数，`Worker` 传 `[this]{beat();}`，每台相机之间都喂一次；`checkNow()` 传空（调用线程没有 `WorkerBase` 可喂）。**M1**：`checkNow()` 声明处补"仅供测试，不得在 `start()` 之后调用"的警告（并发调 `checkOne` 会双重重启、撞无锁的 `LogThrottle`）。**M2**：`checkAll` 不再共用进入时的单一 `nNowUs`，改成每台相机现采一次 `foundation::nowUs()`。M3/M4/M5 按控制端裁定不动。TDD：改动前后用同一份四条用例回归（未新增用例，`checkNow` 均为单线程调用不受 C1 的中止/名额逻辑影响，仍走原有断言路径），零警告零错误；全量 3 遍 `167 passed 0 failed 1 skipped` 不变；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`
- **关联功能**: S2-b 监视与长跑 Task 2 评审修复轮 1（opus 评审 C1/I1-I4/M1-M2）

### 19:30 - T1 Task 4 修复轮 2：intersect 的 value 改为交点个数
- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`
- **修改类型**: 修改
- **修改内容**: 修复轮 1 报告里记的顾虑（`CheckItemPanel.cpp:66-70` 的 `bRowFail = !item.bOk || bNanValue`）被控制方核实属实——那是有意的安全网（"NaN 永远不能显示绿"，即使上游漏判界面也不把量不出来的行画成合格），不该为 `intersect` 削弱它，要改的是 `intersect` 自己（**Ruling 26**，修正 Ruling 23 的后半段）。`intersect` 的 `value` 从"恒为 NaN"改成"交点个数"：求到交点 `value=1.0`（line×line 只有 0/1 个交点），平行或上游 NaN 时仍是 NaN（不变）。选 1.0 而不是继续 0.0 的原因是"交点个数"这个语义站得住、不会被误读成一次真实的零值测量；选 1.0 而不是 NaN 的原因是满足 `CheckItemPanel` 的不变量——`ok=true` 时 `value` 不能是 NaN，否则面板会把成功的交点显示成"不合格"。`ok` 依然只看 `lineIntersection()` 的返回值，不经过 `inRange`；`valueMin`/`valueMax` 依然不参与 `intersect` 的判定；`CheckItem.strName` 从「交点」改成「交点个数」（跟数字对得上）。`CheckItemPanel.cpp` 本身未改动（不在本任务范围，且那条 NaN 强制标红规则是对的）。**TDD**：先把测试断言改成 `Approx(1.0)`、临时注释掉代码里的 `dValue=1.0` 赋值制造 RED——实测 `TestGeoCalc.cpp(124)`/`(197)` 两处 `CHECK(nan==Approx(1))` 失败；恢复赋值后转 GREEN。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（110 项断言，数量不变，只是断言内容换了）；全量连跑 3 遍 `RESULT total=167 passed=167 failed=0`；`quartz_tool_geocalc` 独立清空中间产物（`GeoCalcTool.obj`/`GeoCalcParams.obj`/DLL）重编零警告
- **关联功能**: T1 工具库补齐 Task 4（几何运算）评审修复轮 2

### 19:19 - T1 Task 4 修复轮 1：intersect 判定解耦、NaN 落无解分支、圆圆改带符号距离
- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/06检测工具/13几何运算/GeoCalcParams.cpp`, `src/tests/TestGeoCalc.cpp`
- **修改类型**: 修改
- **修改内容**: 评审三条 Important 的修复轮。**Important 1**（Ruling 22）：`lineIntersection` 的平行判据 `abs(dCross)<1e-9` 对 NaN 恒假，NaN 输入会落进「非平行」分支解出 NaN 的 row/col，但 `dValue` 曾被无条件设成 0.0，`inRange(0,...)` 为真，`ok` 被错判 true——上游拟合失败的 NG 被静默吃成合格。改成 fail-closed 写法 `if (!(abs(dCross)>=1e-9)) return false;`，NaN 参与 `>=` 恒假、取反恒真，自然落进「无解」分支返回 false，不加 `std::isnan` 特判。**Important 2**（Ruling 23，撤销此前 Ruling 19 的 value=0.0 权宜）：`intersect` 是点度量没有标量，`value` 改成恒为 NaN（成功也是 NaN），`ok` 直接取 `lineIntersection()` 的返回值，不再经过 `inRange`，`valueMin`/`valueMax` 对 `intersect` 完全不参与判定（两个参数的 `strTip` 补充说明这一点）；`CheckItem` 名从「度量」改成「交点」，`dMin`/`dMax` 固定哨兵 `∓1e9`（界面按 `unlimited()` 显示"不限"，不会把用户填的无关数字晃给操作员看）。修复前用户只要把 `valueMin` 设成任意正数，`intersect` 就永远 NG 且无提示。**Important 3**（Ruling 24）：`distance` 的点/圆×点/圆分支曾套 `std::abs(hypot(中心距)-rA-rB)`，与 brief"可为负表示相交"的说法自相矛盾，且有实害——两个重叠 5 的孔会显示成间隙 +5，假合格。去掉外层 abs 改带符号：点点仍非负（hypot 本身非负）、点圆退化成"到圆周的带符号距离"（负=点在圆内）、圆圆负值=两圆重叠；圆-线分支的内层 `abs(垂距)-r` 不变（垂距已用符号区分线的两侧，abs 只是丢掉"哪一侧"，圆圆的 hypot 没有"哪一侧"可丢，两者 abs 用法互不冲突，注释里写明原因）。**Minor**：`signedDistToLine` 注释补正负号约定的具体例子（线 (150,0)→(150,200) 沿 +col，点 (100,100) 在行进方向左侧得 +50，点 (200,100) 在右侧得 -50）；`distance`/`angle`/`signed`/`concentric` 四种非 `intersect` 路径各补 `CHECK(isnan(row))`/`CHECK(isnan(col))` 断言，把此前只靠代码结构隐性保证的"row/col 恒 NaN"钉成显式断言。**TDD**：先在两个既有 `TEST_CASE` 里加全部新断言跑 RED（用旧代码验证 6 处失败：NaN线+intersect 的 `value`/`ok` 误判、intersect 与 valueMin=1.0 耦合误判、重叠圆 `-5` 读成 `+5`、点在圆内 `-15` 读成 `+15`），实际输出六条 `ERROR`（如 `CHECK(false)`、`CHECK(5==Approx(-5))`），随后应用三处修复转 GREEN；顺带更新了上一轮遗留的一条过期断言（`intersect` 成功 value 曾断言 `Approx(0.0)`，随 Important 2 改成 `isnan`）。确认判定算子 `JudgeTool.cpp` 汇总时读的是上游节点自己的 `.ok` 标量字段（`table.scalar(node+".ok")`），不重算 `inRange(dValue,...)`——Important 2 的方案成立。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（110 项断言）；全量连跑 3 遍 `RESULT total=167 passed=167 failed=0`（1912 项断言）；`quartz_tool_geocalc` 独立清空中间产物重编零警告
- **关联功能**: T1 工具库补齐 Task 4（几何运算）评审修复轮 1

### 19:18 - S2-b Task 2：CameraSupervisor 掉线重连 + Task 1 三处 minor
- **修改文件**: `src/03相机/CameraSupervisor.h`（新增）, `src/03相机/CameraSupervisor.cpp`（新增）, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestCameraSupervisor.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/03相机/插件/海康/HikCamera.cpp`, `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `CameraSupervisor`（`src/03相机/`，只认回调，不认识 `ICamera`/装配器）：状态机 Connected⇄Reconnecting，判据 `bDown=!fnIsConnected()||(nSilenceLimitUs>0 && nRef>0 && nNow-nRef>nSilenceLimitUs)`（`nRef=max(fnLastFrameUs(),nStartedGrabUs)`，起步空窗用起流时刻兜底）；退避表 1/2/4/8/10 s 封顶；重试锁外调 `fnRestart`（可能耗时数秒，绝不持 `m_mutex`）；失败走 `LogThrottle`（键=相机名）节流 Warn，成功/掉线两条边各一条不节流的 Info/Warn + 状态回调。`checkNow()`/`Worker`（照抄 `SimCamera::SimWorker`，`QTimer` 在 `onStarted` 建）的定时器回调共用一个私有 `checkAll()`（brief 头文件片段之外新增，纯实现细节，不改公开接口）；另加了 brief 没列的私有成员 `LogThrottle m_logThrottle`（节流状态必须跨调用保留，只能是实例成员）。`CameraSupervisor::stop()` 把 `WorkerHost::stop()` 超时从默认 3 s 手动放宽到 10 s（与退避封顶同量级）：定时器一次 tick 可能正卡在 `fnRestart` 里，3 s 太容易撞上——超时会强制 terminate 线程，而 `fnRestart` 这时正持着装配器的 `m_cameraCtrlMutex`，线程被强杀等于这把锁永久锁死，比多等几秒严重得多。装配层新增私有 `attachSupervisor()`：`startAll()` 成功后建 `CameraSupervisor`，逐相机 `add()`（`fnIsConnected`/`fnLastFrameUs` 对 `PluginCamera` 走 `dynamic_cast` 取真值，Sim 恒真/恒返回 `nowUs()`；`nSilenceLimitUs` 仅 Continuous 工位算，fps 按 `spec.dExpectedFps→features.AcquisitionFrameRate→兜底5fps`，兜底时打一条 Info），状态回调转 `setCameraState()` 再转发新增的公开 `setCameraLinkCallback()`（Task 3 AlarmBridge 用）。**死锁审计**：`stopAll()` 改成先在锁外 `m_pSupervisor->stop()+reset()`、再拿 `m_cameraCtrlMutex` 停相机——监视线程的 `fnRestart` 最终要拿这把锁，若本函数先拿锁再 join 监视线程，两边互等即死锁；顺带堵掉"相机被正常停止的过程中监视器误判掉线抢着重连"的窗口。`startAll()` 尾部 `m_bStarted=true` 之后才挂监视器，中间失败态不会被监视器看见。折叠 Task 1 评审三条 minor：①`collectStats()` 头注释补"不与自身并发调用；采样在锁外、push 在锁内，两个并发调用方会让滑窗点乱序"；②`build()` open 成功后 `getFeature("Model")` 填 `CameraRuntime.strModel`（失败留空），`collectStats()` 插件分支读它填 `strModel`（Sim 仍硬编码 "SimCamera"）——海康插件语义名映射表原来没有 "Model"，补了一行 `{"Model","DeviceModelName"}`（否则会同名透传去问一个不存在的厂商节点，五种 Get 接口全失败）；③两处「相机 %1 不存在」提成私有静态 `cameraNotFound()`。设计文档 §5.4 措辞同步改："三者都取不到时兜底按 5 fps 计算（与看门狗周期同源），并写一条 Info 日志"（原文是"判据整体失效 + Warn"）。TDD：先加 brief 给定的四条用例 + `CameraSupervisor.cpp` 桩实现（全部返回默认值/空操作），构建通过、跑出 3 条断言失败 + 1 条 `REQUIRE` 失败的真实 RED；换成真实状态机实现后转 GREEN。全量 3 遍稳定 `167 passed 0 failed 1 skipped`（较基线 163 多 4，与并行 T1 会话把 TestGeoCalc 修完后的结果重合，非本任务贡献）；无头 `--frames 20 --fps 20` 直接跑二进制确认 `pass=20 result=ok`，日志里能看到 `相机 Sim1 未配置帧率...掉线判据兜底按 5 fps 计算静默上限` 这条 Info（`attachSupervisor()` 的兜底分支真被走到）。`quartz_cam_hik` 插件 DLL 单独重编确认别名表改动生效（`quartz_tests` 不依赖这个目标，默认构建不会自动重编它）。全程零警告
- **关联功能**: S2-b 监视与长跑 Task 2（相机掉线重连，为 Task 3 告警桥/Task 4 StatsPanel 打地基）

### 18:41 - T1 Task 4 评审前修复：distance 补「圆-线」
- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`, `docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`
- **修改类型**: 修改
- **修改内容**: 实施者按 brief 度量表把 `distance` 的「圆-线」组合判成 `BadInput`，属正确读取——但那张表是控制方的疏漏（列了点点/点线/点圆/线线/圆圆，唯独漏圆线），而「孔到边的距离」是产线最常测的量之一（Ruling 20）。补为 `|点线垂距(圆心,线)| − r`，可为负表示边穿过圆（与圆圆的 `|dist(心,心)−r1−r2|` 同一套约定）。实现上把点-线与圆-线**合并成同一条公式**：点视为半径 0 的圆天然退化，不为对齐度量表的分类去拆分支——度量表是给用户看的能力清单，代码按数学结构组织。A/B 顺序无关（按谁是线取出 line/circleLike）。用例：原「圆线 → BadInput」断言替换为圆A(100,100,r=20)到行 150 水平线距离 = 50−20 = **30**、A/B 对调仍 30、点A 退化情形仍 50，全部手算精确值。分文件 68/68 断言，全量 163/163 ×3，零警告。计划文档同步：度量表补圆-线、七处 `git add` 示例统一补上 `src/tests/plugins/CMakeLists.txt`（Ruling 21，与 Ruling 5/12 同源的第三处遗漏）。原实施代理在跑回归时被流看门狗判停并随旧会话失效，本条由控制方核实 diff 后代为记录提交
- **关联功能**: T1 工具库补齐 Task 4（几何运算）

### 03:51 - T1 Task 4：几何运算算子 quartz_tool_geocalc
- **修改文件**: `src/06检测工具/13几何运算/GeoCalcParams.h`（新增）, `src/06检测工具/13几何运算/GeoCalcParams.cpp`（新增）, `src/06检测工具/13几何运算/GeoCalcTool.h`（新增）, `src/06检测工具/13几何运算/GeoCalcTool.cpp`（新增）, `src/06检测工具/13几何运算/Plugin.cpp`（新增）, `src/06检测工具/13几何运算/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestGeoCalc.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 新算子 `GeoCalc`（显示名「几何运算」，`category()`「测量」），全计划里唯一不吃图、不碰 HALCON 的算子——只从 `ResultTable` 读上游「找圆」（`row/col/radius`）与「拟合直线」（`row1/col1/row2/col2`）的既有输出做纯数学计算，`run()` 骨架按 brief 删掉了 `hasImage` 检查、也没有 `try/catch`（没有 HALCON 调用，没有异常来源）。参数：`nodeA/kindA/nodeB/kindB/measure` 五个 Text/Enum，`valueMin/valueMax` 一对哨兵 Double（`varMin=-1e9`/`varMax=1e9` 与哨兵值本身相等，未重蹈 Task 3 的两级 validate 钳制坑）。五种度量：`distance`（按 A/B 类型组合分派五种合法情形——点点/点线/点圆/线线/圆圆，统一用「中心距减两半径绝对值」覆盖点点/点圆/圆圆三种、点视为半径 0 的圆天然退化；圆-线组合度量表未定义，判 BadInput）、`angle`（线线，方向向量 `|cos|` 的 acos，值域天然 `[0°,90°]`）、`intersect`（线线，叉积解二元一次方程，`|cross|<1e-9` 判平行无解）、`signed`（点/圆到线的带符号垂距，不取绝对值）、`concentric`（点/圆到点/圆的两心距离，不减半径）。三档错误路径：键不存在→`BadInput`（`readOne` 返回 false 带 `strKey` 入错误信息）；键在值 NaN→算术自然传播成 `Ok`+NG（不为 NaN 单独写分支）；平行线无交点→`Ok`+`value/row/col` 全 NaN+NG。类型不匹配→`BadInput`，`strError` 写清「度量 X 要求 A 为 Y、B 为 Z，实得 P/Q」。**发现 brief 未定义之处并自行决策**：`intersect` 度量成功时 `value` 字段该是什么值 brief 未说明（只说明平行时"全 NaN"），若照抄骨架里通用的 `bOk=inRange(dValue,...)` 而不赋值，会导致交点求到了却永远判 NG——选择成功时取 `0.0`（"求解无偏差"），已在代码与报告里写明推理链。叠加：线画两端点连线、圆画 Circle、点画小十字（两段折线），`distance/signed` 再画一条连接线段（点/圆用中心、线用垂足），`intersect` 在交点画十字，`angle` 在两线交点处画一段小圆弧近似夹角（`OverlayKind` 没有 Arc，折线逼近，平行时没有锚点则跳过不画）。**TDD**：先加 brief 给定的逐字测试用例（`TestGeoCalc.cpp`），刻意不接线 `06检测工具/CMakeLists.txt`与`tests/plugins/CMakeLists.txt` 制造 RED——`REQUIRE(pTool)` 因插件 DLL 不存在而失败；接线后一次 GREEN（32/32 断言）。**自审补测**：给定用例只覆盖了 `value`/`row`/`col` 三个数值输出字段的部分组合与一种类型不匹配（`angle` 的点-线），另加一条独立 `TEST_CASE`（不改动给定用例）补齐：`signed` 的正负号（水平线两侧各手算 ±50）、`intersect` 成功时的 `value` 字段（0.0）与平行时 `value`/`col` 也要是 NaN、`distance` 的线线（手算 `-150/√2`）与圆圆（手算 `|100-20-15|=65`）两种数值组合、`concentric`/`signed`/`distance`(圆线) 三处未覆盖的类型不匹配，全部解析算出精确值，无一处抄运行结果当阈值。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（93 项断言）；全量连跑 3 遍 `RESULT total=163 passed=163 failed=0`（1838 项断言，158→163 符合 S2-a/S2-b 并行推高的预期，仅断言 `failed=0`）；`quartz_tool_geocalc` 独立干净重编（先清空中间产物目录）零警告零错误。四处接线（自身目录、父目录、`tests/CMakeLists.txt`、`tests/plugins/CMakeLists.txt`）提交前重读磁盘、`git diff --staged --stat` 复核，确认与并行的 S2-b 改动互不覆盖
- **关联功能**: T1 工具库 Task 4（几何运算，纯数学、零 HALCON 依赖）

### 03:37 - S2-b Task 1：RuntimeStats 与装配器的相机启停拆分
- **修改文件**: `src/01视觉内核/RuntimeStats.h`（新增）, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/tests/TestRuntimeStats.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/重构
- **修改内容**: 新增 `RuntimeStats.h`（`CameraStats`/`RuntimeStats` 两个聚合结构，按 brief 原样）。装配器把 `startAll()` 里「按工位触发模式下发 `triggerFeatureSequence` → `startGrab`」那一段原样拆成 `startCameraLocked(strCamera,pErr)`，供新增的 `startCamera/stopCamera/restartCamera/startAll` 共用；新增相机控制锁 `m_cameraCtrlMutex`（护 `startCamera/stopCamera/restartCamera/startAll/stopAll` 的相机控制段，`*Locked` 私有实现避免递归锁）与统计锁 `m_statsMutex`（只护 `CameraRuntime` 的 `strState/nAttempt/nReconnects` 三字段与 `vecFpsWindow`，`collectStats()` 绝不因相机控制被卡住）。新增私有 `CameraRuntime`（`spec`/`bIsSim` 在 `build()` 写一次终身只读，不需要加锁）与 `std::map<QString,CameraRuntime> m_mapRuntime`，`build()` 里与 `m_mapCameras` 同步填入。`collectStats()`：`PluginCamera` 走 `dynamic_cast` 取 `stats()/isConnected()`（`pool()` 是 `ICamera` 接口本身的虚函数不必转型），`SimCamera` 走 `framesProduced()/poolStats()`；fps 滑窗——每次采样点先入窗、清掉超过 10 秒的旧点，再用剩余窗口最早/最新两点算速率，只有一个点时 0。`restartCamera`：锁内 `stopGrab→close→open(Sim 传相机名/插件传 spec.strSerial)→startCameraLocked`。`setCameraState` 只写状态三字段，护 `m_statsMutex`，留给 S2-b Task 2 的监视器回调用；`stopAll()` 顶部留一行 Task 2「停监视器」占位注释。TDD：先加三条用例（brief 原文，均补 `PluginHost::loadAll` 头——`makeDefault()` 带模板节点，不加载工具插件装配会因未知算子类型失败），建到 RED（`RuntimeStats`/`collectStats`/`startCamera`/`stopCamera` 未声明的一串 C2039/C2065），实现后一次编译暴露一处真实 bug——`SolutionAssembler.h` 全文本无 `using namespace quartz::vision;`（.cpp 有），`vision::` 前缀在头文件里是硬约束不是风格，`RuntimeStats collectStats()` 裸写直接 C3646/C2059 编译失败；改成 `vision::RuntimeStats collectStats()` 后转 GREEN。全量 3 遍 `161 passed 0 failed 1 skipped`（1777 项断言，较基线 158+1 多 3，符合预期）；`-tc` 单独对新增 3 条用例各再跑 5 遍额外稳定性验证，全绿。两次独立编译（`quartz`/`quartz_tests`，含 main.cpp/HeadlessRunner.cpp/TestSolutionAssembler.cpp/TestTriggerWiring.cpp 因头文件改动触发的重编）均零警告零错误。无头冒烟 `--frames 20 --fps 20` `pass=20 result=ok`。自审：`startAll`/`stopAll` 新旧行为逐项等价（失败路径的清理范围、station-then-camera 停止顺序、`m_bStarted` 语义均未变）；两把锁的临界区互不嵌套（`m_cameraCtrlMutex` 一侧代码从不碰 `m_statsMutex`，反之亦然），不存在 AB-BA 死锁路径。`restartCamera` 本任务无自动化用例直接覆盖（三条给定用例只测 `startCamera/stopCamera`，`restartCamera` 留给 Task 2 的重连场景验证），已人工核对与 `build()` 两条分支的 `open()` 参数完全一致
- **关联功能**: S2-b 监视与长跑 Task 1（RuntimeStats 聚合 + 相机级启停拆分，为 Task 2 CameraSupervisor 的掉线重连打地基）

### 03:40 - S2-b 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`
- **修改类型**: 新增
- **修改内容**: 六个任务：RuntimeStats 与装配器相机级启停拆分（重连复用）、CameraSupervisor（只认回调、退避 1/2/4/8/10 s、连续模式才用无帧判据）、告警桥与软触发超时节流日志、StatsPanel 与工位标红、`--soak` 连跑与六条判据的纯函数、收尾。自检钉死两处含糊（makeDefault 形状、LogThrottle 构造）并修掉一条空断言（Watchdog::stateOf 对未登记名字也返回 Ok，改查快照）
- **关联功能**: S2-b 监视与长跑（设计 §5.4/§7/§8/§10）

### 03:16 - T1 Task 3 修复轮 2：angleTol 的 varMax 撞两级 validate 钳制暗坑
- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审复核了修复轮 1 的 `angularDiffDeg` 全区间验算与跨环绕点用例，均确认无误；沿着自查那条线追出修复轮 1 参数表自带的一处坑——`angleTol` 的 `varDefault=1e9`（哨兵）配 `varMax=90`（"物理合理范围"），两者不相等，破坏了全仓库既有哨兵参数（`BlobParams.areaMax`、`FindCircleParams.diameterMax`、`CaliperParams`、`GrayParams`）的惯例（`varDefault` 与 `varMax` 一律相等）。读 `ParamSet.cpp:12-62` 逐行核实两级钳制的真实路径：`FlowEngine::instantiate()` 第一次 `validate()` 时 `angleTol` 键缺省，走第 21 行的缺省分支原样填入未裁剪的 `1e9`；紧接着 `applyParams()`→`fromSet()` 内部第二次 `validate()` 时键已存在，落进第 36-44 行的 Double 钳制分支，`1e9>varMax(90)` 被静默钳成 `90.0`——`FlowEngine::applyParams()` 热更新路径同构地重复一次。判定结果不受影响（`angularDiffDeg` 值域本就是 `[0,90]`，`dDiff<=90` 恒真，与"不限"效果等价，此前的功能等价性判断成立），但两个真实副作用：① `item.dMax` 存的是 90 而非 1e9，`CheckItem::unlimited(90)` 返回 false，界面会把「不限」显示成一个看似真实存在的具体限值 `90.000`；② 持久化快照（1e9）与运行期生效值（90）不一致，违背 `FlowEngine.cpp:114` 注释「save 出去的是生效值」的设计承诺。**修复**：一行改动，`angleTol` 的 `varMax` 从 `90.0` 改成 `1e9`，加注释写明哨兵参数的 `varMax` 必须等于哨兵值、否则会被两级 `validate()` 静默改写，`angularDiffDeg` 值域天然封顶在 90、放宽声明上界不影响任何判定。**补回归用例**：`TestFitLine.cpp` 新增一段，直接模拟 `FlowEngine` 第一次 `validate()` 之后的状态（`angleTol` 键已存在、值是未裁剪的 `1e9`）喂给 `applyParams()`，跑 `run()` 后断言 `CheckItem::unlimited(items[0].dMax)`。**RED 证据**（改 varMax 之前）：先写好回归断言、不动 `FitLineParams.cpp`，重建 `quartz_tests` 后跑 `-SourceFilter "*TestFitLine*"`，精确命中新断言失败：`E:\DevelopmentTools\Quartz\src\tests\TestFitLine.cpp(196): ERROR: CHECK( CheckItem::unlimited(itemsSentinel[0].dMax) ) is NOT correct! values: CHECK( false )`（52 项其余断言不受影响）；改 `varMax` 后重建，GREEN（53 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（53 项断言，49→53）；全量连跑 3 遍 `RESULT total=158 passed=158 failed=0`（1756 项断言），稳定；`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。提交前重读两个共享 CMakeLists（本轮未编辑），grep 确认 `TestFitLine.cpp`/`quartz_tool_fitline` 两行仍在场，未被并行会话（S2-b 实施计划、S2-a 收尾同时在写）覆盖
- **关联功能**: T1 工具库补齐 Task 3 评审修复轮 2（哨兵参数 varMax 惯例修正，两级 validate 级联暗坑已用源码逐行核实并写回归用例守住）

### 03:12 - S2-a 收尾：复审一行修复与验收记录
- **修改文件**: `src/03相机/PluginCamera.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`, `docs/验收记录-S2a.md`, `HANDOFF.md`
- **修改类型**: 修改/新增
- **修改内容**: 终审修复波（5f48a40）经 opus 复审通过，唯一 Important 由控制端修：`PluginCamera::stopGrab/close` 改为无条件 `unregisterWorker`——onFrame 先置标志后登记，控制线程在两步之间切 TriggerMode 会留下标志为假的僵尸登记，按标志清理清不掉（对未登记名字 unregister 是空操作）。同步收窄假插件 M9 注释、更新装配层两段过时的「覆盖 features」因果说明、设计 §11 指针改 S2a。新增 `docs/验收记录-S2a.md`：12 条裁定、八任务评审链、终审 0 C / 5 I / 12 M 的分诊、真机人工验收九步（含冒烟前先删 `.shm` 缓存）。**真机验证未完成**：相机网口自 09-04 傍晚起物理断开，链路恢复后按验收记录 §5 逐条走。158 跑 + 1 skip，零警告
- **关联功能**: S2-a 相机链路收尾

### 02:59 - T1 Task 3 修复轮 1：角度判据换成参考角+容差，补 NaN 覆盖
- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.h`, `src/06检测工具/12拟合直线/FitLineParams.cpp`, `src/06检测工具/12拟合直线/FitLineTool.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审修复轮 1，两条。**Important**：`phi` 归一到 `[-90,90]` 后用 `abi::CheckItem::inRange`（线性区间，在 abi 里不可改）判定，在环绕点必然留盲区——90.3° 折成 -89.7°，`[85,95]` 这种窗口会把物理上几乎垂直的边挡在外面。改判据类型：`angleMin`/`angleMax` 换成 `angleRef`（参考角，Judge/判定/Double/默认 0/varMin=-90/varMax=90/后缀 `°`/`nDecimals=3`）+ `angleTol`（角度容差，默认 1e9/varMin=0/varMax=90——钳到 90 与「不限」效果等价，因为 `angularDiffDeg` 值域本就是 `[0,90]`；默认值 1e9 走 `ParamSet::validate()` 键缺省时原样填入不裁剪的分支，不受 varMax 影响）。新增 `angularDiffDeg(dA,dB)`（`FitLineTool.cpp` 匿名命名空间）：`fmod(|dA-dB|,180)` 落进 `[0,180)` 再折到 `[0,90]`，NaN 原样传播。`run()` 里 `bOk` 改为 `!isnan(dDiff) && (angleTol()>=1e9 || dDiff<=angleTol())`；`CheckItem` 的 `dValue` 改填角差（不是绝对角度）、`dMin=0`、`dMax=angleTol()`——现场看到的是「偏离参考角多少度」。**Minor（并入本轮）**：出图预检与拟合失败两条 NG 分支原来只断言 `phi` 是 NaN，未验 `row1/col1/row2/col2/length`，与 Global Constraint 8「拟合失败时四个端点、phi、length 全 NaN」不符，两条分支各补五条 NaN 断言。`TestFitLine.cpp` 全部既有 `angleMin`/`angleMax` 用法同步改写成等价 `angleRef`/`angleTol`。**新增跨环绕点用例**（Important 项要求的 RED 证据）：物理边缘方向角设到 95°（`HRegion::GenRectangle2` 画半平面），`FitLineTool.cpp` 内 atan2 拟合出原始角度 95°，`if(dPhiDeg>90)dPhiDeg-=180` 折成 -85°，参考角 `angleRef=90`（真实垂直方向），模 180° 角差 5°，容差 10° 内判合格。**踩坑记录**：第一版用 90.3°（只比 90° 多 0.3°），横向像素位移 `180×0.3°/π≈0.63px` 在 200×200 图上被光栅化直接吃掉，实测拟合出 `phi=90.0`（不是预期的折算值 -89.7°）——0.3° 级别的偏转在这个分辨率/量测点数下不可分辨；换成 95°（横向位移 ≈10.5px，远超光栅化噪声）后稳定复现。**RED 证据**（旧判据下失败）：临时把 `run()` 里的 `bOk` 换回 `abi::CheckItem::inRange(dPhiDeg,85.0,95.0)`，重建后精确命中 4 条 `ok` 断言失败（含跨环绕点用例那条：`table.scalar("拟合线.ok")` 处 `values: CHECK( false )`，-85 确实不在 `[85,95]` 里），其余 45 项断言不受影响；改回 `angularDiffDeg` 判据，GREEN（49 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，35→49）；全量连跑 3 遍 `RESULT total=158 passed=158 failed=0`（1752 项断言），稳定；`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。提交前重读磁盘上 `src/tests/CMakeLists.txt`/`src/tests/plugins/CMakeLists.txt` 两个共享文件（本轮未编辑，只复核），grep 确认 `TestFitLine.cpp`/`quartz_tool_fitline` 两行仍在场，未被并行会话（S2-a 终审修复波，同时在改大量相机文件）覆盖
- **关联功能**: T1 工具库补齐 Task 3 评审修复轮 1（Important 角度判据类型换正、Minor NaN 覆盖补齐，均已修复并验证）

### 02:47 - S2-a 终审修复波：停机等待、触发模式看门狗、往返用例、池块规则与清单回退
- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`、`src/03相机/PluginCamera.h`、`src/03相机/PluginCamera.cpp`、`src/03相机/CameraPluginHost.h`、`src/03相机/CameraPluginHost.cpp`、`src/03相机/CameraSpec.h`、`src/03相机/CameraSpec.cpp`、`src/03相机/CameraAbi.h`、`src/03相机/AcquisitionWorker.h`、`src/03相机/FrameQueue.h`、`src/03相机/插件/假相机/FakeCamera.cpp`、`src/10应用/SolutionAssembler.cpp`、`src/01视觉内核/StationRunner.h`、`src/tests/TestPluginCamera.cpp`、`src/tests/TestAcquisitionWorker.cpp`、`src/tests/TestSolutionAssembler.cpp`、`src/tests/TestCameraPluginHost.cpp`、`src/tests/TestHikCamera.cpp`、`docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 修改（单波 11 项，opus 全分支终审 + 控制端裁定）
- **修改内容**: **I1** `hikStopGrab` 幂等门原来连自旋等待一起挡掉——`PluginCamera::stopGrab` 先调一次、`close()`→`hikClose` 无条件再调一次时 `bGrabbing` 已假直接 return，若第一次 2000ms 没等够，第二次不会再给机会，`DestroyHandle` 可能在回调仍在途时执行；改用 `exchange` 只挡重复调 SDK，自旋等待无条件执行。**I2** 触发模式下看门狗误登记（S2 设计 §5.4 明文硬触发/软触发不能用无帧判掉线）：`m_bCbThreadReady` 拆成 `m_bCbGuardInstalled`（CrashGuard，无条件首帧装）与 `m_bCbWatchdogRegistered`（仅连续模式登记）；`TriggerMode` 切换时清后者待重判；周期公式改 `max(3×1000/fps,3000)`，fps 取 `dExpectedFps`→`features.AcquisitionFrameRate`→兜底 5fps，废弃原 `max(200,3000/fps)`/2000ms 缺省。**I3** 插件路径 `buildFrame` 往返此前零覆盖，补一条零拷贝+扇出共享指针+池块归还的端到端用例（纯覆盖补齐，无生产代码改动）。**I4/㉑/M1** 插件相机池块数改成与 Sim 分支同一条规则 `(bExplicit?spec.nPoolBlocks:派生值)+nConsumers`（去掉 `std::max`），差值来自消费工位数时 `QZ_LOGI` 一行；`FrameQueue.h` 决策注释纠正"队列容量与池块数"的混淆表述；设计 §13 风险表补一句单工位 9 块的实际值。**I5/⑦** 清单缺失/损坏时保持品牌无关（按系统默认搜索顺序 `LoadLibrary`，不为任何品牌内置回退目录），`LoadLibrary` 失败码 126/193 时报文追加诊断提示；设计 §11 测试表措辞同步；补一条"只拷 DLL 不拷清单仍加载成功"的用例。**M4** `TestHikCamera.cpp` 无 MVS SDK 机器上原会硬失败，改软跳过。**⑩/M7** `CameraAbi.h::acquireBlock` 补写超上限的契约说明；`PluginCamera::open()` 的 features 下发循环跳过 `TriggerMode`/`TriggerSource`/`TriggerActivation` 三键，避免与装配层稍后统一下发的顺序冲突撞 `TriggerMode=Off` 时 `TriggerActivation` 不可访问（0x80000106）。**M5**（⑥⑧⑲）三处一行修复：`CameraSpec::fromJson` 补 `pOut` 判空；`CameraPluginHost` 双符号缺失时列出全部缺失符号名（原来三目表达式只报一个）；`SolutionAssembler` 空宿主报文点名相机与品牌。**M6** `CameraPluginHost` 补次版本门槛（插件次版本不得高于宿主）。**M9** `FakeCamera.cpp` 补 `TriggerMode` 也须在 startGrab 前切换的注释。**文档清扫**：grep 出的 9 处「S2 设计 §3」误标里 7 处确系误标（应为 §5.1/§5.2/§5.3/§9/§1 D-S2-4/§4，另 2 处经核实是正确引用未动）；`FakeCamera.cpp` 验收记录文档名改 `S2a`；`DEVLOG.md` Task 4 条目"补齐两处 `pVt->close` 回滚"改"三处"（核实确有三处）；`StationRunner.h` 补相机侧线程契约窄于工位契约的指针。TDD：I2/I4 分别用 `git stash` 临时还原生产代码验证 RED（I4: `13==5` 撞旧 `std::max` 公式；I2: 触发模式误登记 `CHECK_FALSE(bFound)` 撞 `true`、周期 `2000>=3000` 撞旧缺省档），`stash pop` 还原后转 GREEN；I3/I5 是覆盖补齐或成功路径新增，无生产代码改动，未做人为破坏性 RED。构建零警告零错误（`grep -ic warning/error` 均为 0）；`quartz_tests.exe` 全量 3 遍稳定 `158 passed 0 failed 1 skipped`（1738 项断言全过；较任务预期的 157 多 1，因并行 T1 会话同工作树期间又提交一条用例，非本波贡献，已在报告注明）；无头冒烟 `--frames 20 --fps 20` `pass=20 result=ok`。
- **关联功能**: S2-a 相机链路终审后修复波，详见 `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/fix-wave-report.md`

### 02:31 - T1 Task 3 自审补漏：ROI 出图预检分支零覆盖
- **修改文件**: `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 提交后自审代码发现：`FitLineTool::run()` 的 `centerOutsideImage`/`bOutside` 出图预检分支（brief 的 run() 骨架明确写了这段，与斑点/浓淡同款 C3 helper）在 brief 给的 Step2 用例里完全没被触发过（brief 的用例只测了平移落在图内的情形），照 `TestBlob.cpp`/`TestGray.cpp` 同款「基准系平移 (9000,9000)」手法补一段：断言状态仍 `Ok`（业务 NG 不是设备故障）、`phi` 为 NaN、`ok` 为 false、overlay 至少 1 项（ROI 框照画）。断言数 31→35。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（35 项断言）；全量连跑 3 遍 `failed=0`（total 154→156→157，因并行会话 S2-a 同时在提交，符合 Global Constraint 8 只断言 failed=0 的要求）。`quartz_tests` 零警告零错误
- **关联功能**: T1 工具库补齐 Task 3 自审修复（提交 373fa0f 后发现的覆盖缺口，未改动 `FitLineTool.cpp`/`FitLineParams.cpp` 任何一行，纯粹补测试覆盖）

### 02:26 - T1 Task 3：拟合直线算子 quartz_tool_fitline
- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.h`（新增）, `src/06检测工具/12拟合直线/FitLineParams.cpp`（新增）, `src/06检测工具/12拟合直线/FitLineTool.h`（新增）, `src/06检测工具/12拟合直线/FitLineTool.cpp`（新增）, `src/06检测工具/12拟合直线/Plugin.cpp`（新增）, `src/06检测工具/12拟合直线/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestFitLine.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第三个——拟合直线（metrology 直线量测，产出 `FitLine.row1/col1/row2/col2`（线段两端点，任务 4 几何运算读「线」元素的约定键）/`phi`（度）/`length`/`ok`/`items`/`overlay`）。本任务最大的技术陷阱——`add_metrology_object_line_measure` 的两个 `MeasureLength` 与卡尺 `HMeasure` 语义相反——动手前先读了 `HMetrologyModel.h` 确认 C++ 签名（`AddMetrologyObjectLineMeasure(RowBegin,ColumnBegin,RowEnd,ColumnEnd,MeasureLength1,MeasureLength2,MeasureSigma,MeasureThreshold,GenParamName,GenParamValue)`，与 brief 一致），又额外查了 HALCON 官方算子文档 `doc_en_US/html/reference/operators/add_metrology_object_line_measure.html` 逐字确认语义：`MeasureLength1`="Half length of the measure regions **perpendicular** to the boundary"、`MeasureLength2`="Half length of the measure regions **tangential** to the boundary"——**brief 给的映射（`MeasureLength1=lineRoi.len2` 垂直半宽、`MeasureLength2=measureWidth` 切向半宽）与官方文档逐字一致，核对通过，不是凭 brief 断言直接抄**，按原映射实现。本工具 ROI 只有 rect2 一种形状（brief 明确不用 C4），`placeLine()` 是与前两个任务 `placeRoi()` 完全独立的一份代码（不复用）。metrology 模型缓存写法（按图幅重建、每轮 `ClearMetrologyObject("all")`）与 `HTuple` 逐个 `Append` 手法逐字照抄 `FindCircleTool.cpp`。HALCON 签名逐一查头文件确认：`HRegion::GenRectangle1(Row1,Column1,Row2,Column2)`/`GenRectangle2(Row,Column,Phi,Length1,Length2)` 与既有代码同款；`HHomMat2D::AffineTransPoint2d`/`HomMat2dToAffinePar`/`HomMat2dRotate`/`HomMat2dTranslate`/`HomMat2dIdentity` 与 `HMetrologyModel::CreateMetrologyModel`/`SetMetrologyModelImageSize`/`ClearMetrologyObject`/`ApplyMetrologyModel`/`GetMetrologyObjectResult`/`GetMetrologyObjectMeasures` 逐一核对，均与 `FindCircleTool.cpp` 已验收写法一致，未发现新偏差。**追加覆盖（任务下发方明确要求，brief 原始用例只测了平移）**：基准系带旋转的用例（全项目第三条，前两条见 `TestBlob.cpp` 修复轮 3 / `TestGray.cpp`）——判据是解析预测值而非实测抄的数：ROI 中心 (100,100) 取作旋转轴心（`AffineTransPoint2d` 后中心不动，nominal `roi.dPhi=0`，故 `p.dPhi` 理论上精确等于 `rotationOf(hoRot)`）；物理边缘不用现成图片平移/旋转来凑，而是用 `HRegion::GenRectangle2(centerRow,centerCol,dTheta,300,300)` 直接在图像坐标系画一个方向角为 `dTheta`（30°）、近边恰好过 (100,100) 的超大半平面矩形（中心沿垂直单位向量 (cosθ,sinθ) 偏移半宽 300，该向量与 `FitLineTool.cpp` 内 `dAx=Len1·cosφ,dAy=-Len1·sinφ` 代数一致推出）；`FitLineTool.cpp` 内 `atan2(-(dR2-dR1),dC2-dC1)` 对由 `p.dPhi` 生成的两个端点回代，代数化简后精确等于 `p.dPhi`（`dR2-dR1=-2·Len1·sinφ,dC2-dC1=2·Len1·cosφ`，`atan2` 化简为 `φ`），故拟合出的 `phi` 应精确等于 `dThetaDeg`，不是近似估计。gen_rectangle2 与 hom_mat2d_rotate 的 Phi 是否同一套坐标约定另查了 HALCON 官方文档 `affine_trans_region.html`（"row corresponds to x, column corresponds to y...this assures rotations are performed in the correct direction"）与 `gen_rectangle2.html`（"orientation...angle between the horizontal axis and the edge, mathematically positive"），两者共用同一套全局约定，不是本文件自行假设。TDD：先用 `-SourceFilter "*TestFitLine*"` 复现 RED——临时注释掉 `src/06检测工具/CMakeLists.txt` 的 `add_subdirectory(12拟合直线)` 与 `src/tests/plugins/CMakeLists.txt` 的对应 `add_dependencies`（插件不存在），`quartz_tests` 编译通过但运行 `REQUIRE(pTool)` FATAL ERROR（`values: REQUIRE( 0000000000000000 )`），符合预期；恢复两处接线、实现 `FitLineTool.cpp`/`FitLineParams.cpp` 后 GREEN（31 项断言全过）。**符号翻转验证**（旋转覆盖专项）：把 `placeLine()` 里 `p.dPhi = roi.dPhi + rotationOf(hoBase)` 临时改成减号重建，精确命中旋转段的 3 条新增断言失败（`phi`: `nan == Approx(30)`、`length`: `nan > 100`、`ok`: `false`），其余 28 项断言（含此前所有平移/角度限值/BadInput/load-save 用例）照常通过——证明符号错误只会精确破坏旋转覆盖那一段，不是巧合通过的弱测试；改回加号，GREEN（31 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（31 项断言）；全量 `RESULT total=154 passed=154 failed=0`（1697 项断言，153→154），连跑 3 遍稳定，`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。两处共享 CMakeLists（`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`）编辑前重新从磁盘读取当前内容、提交前 `git diff` 复核自己那两行与相机链路/斑点/浓淡各行均在场，`git status` 确认未误碰并行会话正在改的 `src/03相机/PluginCamera.h`、`src/03相机/插件/海康/HikCamera.cpp`、`docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`、`docs/验收记录-S2a.md`（均不在本次 `git add` 名单内）。
- **关联功能**: T1 工具库补齐 Task 3（消费 Task 1/2 定稿的三形状 ROI 写法思路但本工具单形状不复用 C4；`row1/col1/row2/col2` 字段名是任务 4 几何运算读「线」元素的约定键，为下一任务打基础）

### 02:03 - T1 Task 2 评审修复轮 2：撤回「均值路线数学不可能」的错误论证，只改注释
- **修改文件**: `src/tests/TestGray.cpp`
- **修改类型**: 修改（仅注释，代码逻辑与断言一行未动）
- **修改内容**: 复审推翻修复轮 1 报告里「mean 路线数学上不可能同时满足 mean≥150 与符号翻转零重叠」的论证——论证依赖一个从未言明也没验证的前提「要拿到高均值就必须让 ROI 装下整个圆」（`len1≥d+r`、`len2≥r`），这一步不必要。复审给出可复算反例：改用一条薄条横切圆的赤道（不要求圆被 ROI 宽度方向完全装下），重叠面积近似 `4r·len2`、ROI 面积 `4(d+r)·len2`，比值 `≈r/(d+r)` 与 `len2` 无关，`d→r` 时趋近 0.5（`mean→150`）。具体反例 `r=20,θ=45°,d=26,len1=46,len2=3`：本次用 Python 数值积分独立复核（先用全包含情形验证积分器给出 `π·r²=1256.637` 校验通过），得 `overlap≈239.10, roi_area=552, ratio≈0.4331, mean≈143.31`（与复审给出的 143.42 一致，小数点后误差在可接受范围），翻转情形垂直偏移 `d·sin90°=26>len2+r=23`、精确零重叠——结论成立，缺口 43 满足「≥40」。修复轮 1 附带的穷举脚本（`task-2-report.md:149-166`）问题定位：脚本把 `len2=r` 硬编码成常量、`ratio` 公式直接假设整圆面积，穷举的只是「整圆装下」这一个子族内的 θ 与安全余量，从未覆盖薄条这类不满足 `len2≥r` 的情形，不是完整参数空间——教训是「声称穷举核验过」之前要先确认被固定的量是不是恰好就是结论所依赖的前提，这次是任务方自己独立验证时重复了同一个隐含前提，与实现者无关。
判据本身（`min`/`max`/`range` 而非 `mean`）维持不变，但支撑理由改写：不再说「mean 不可行」（这是错的），改说「mean 需要圆缺面积闭式解才能算出期望值，断言里没人愿意验算，min/max/range 是精确离散值、差距 100 点、免疫栅格化、读代码即可验算，权衡后选它」。`TestGray.cpp` 里被否证的约 28 行注释块（`len1≥d+r` 推导、「两目标数学上互斥」结论、`algebraic 上限 126.18`、穷举脚本那句）全部删除，压缩成约 12 行：保留「正确时必命中」（局部坐标不变量 `(60,0)`，`60<65` 且 `0<25`）与「翻转时零重叠」（垂直偏移 `51.96>45`）两段真正支撑当前实现正确性的推导，加一句离散判据的选择理由，注明反例出处（本 DEVLOG 条目）。几何参数、断言、`GrayTool.cpp` 一行未改。验证：`-SourceFilter "*TestGray*"` 仍 `total=1 passed=1 failed=0`（53 项断言，assertion 数未变，因为只是注释）；全量 `total=153 passed=153 failed=0`（1666 项断言）。未重做符号翻转 RED——上一轮（修复轮 1）已做过且断言未变，逻辑也未变，复核意义不大。
- **关联功能**: T1 工具库补齐 Task 2 评审修复轮 2（撤回错误数学论证，注释瘦身，判据本身经两轮评审确认是合理选择）

### 01:41 - S2-a Task 8（收尾）：真机方案、§16 决策回填、README/DEVLOG 收尾、端到端冒烟
- **修改文件**: `recipes/hik.json`（新增）, `src/03相机/README.md`, `src/01视觉内核/StationRunner.h`, `src/03相机/FrameQueue.h`, `src/03相机/插件/假相机/FakeCamera.cpp`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 新增/修改
- **修改内容**: S2-a 相机链路第 8（最后一）个任务，不改任何 `.cpp` 业务逻辑，只收尾文档与真机方案。**更正：09-04 22:34「AcquisitionWorker 评审修复轮 1」条目写了『`CameraAbi.h` 单生产者注释同步』，该注释实际在首次提交 7f6f42b 已加入（`git log --follow -- CameraAbi.h` 只有 c8cc47b 与 7f6f42b 两次改动，7f6f42b 之后再无提交碰过这个文件），22:34 那轮修复只改了 `PluginCamera.h` 一处线程契约注释，`CameraAbi.h` 没有被那一轮触碰。**`recipes/hik.json`：单相机 `Cam1`（`brand=Hik`、`serial=DA4634385`、`poolBlocks=8`、`features` 四项 `PixelFormat/ExposureTime/Gain/PacketSize`），一个「真机工位」`Continuous` 触发、`queue` 用 S2 缺省档（4/DropOldest/500ms），流程只挂 `图像源`（`toGray:true`）与 `判定`（`useNodes:""`，不配规则只汇总上游 `.ok`，读过 `JudgeParams`/`ParamSet::validate` 确认缺键即填缺省、不会因为空规则报错）两个节点，不挂形状匹配（真机模板需现场示教）。写完用 `--frames 1` 验证：`solution=海康真机验收 stations=1`、`station 真机工位 ... nodes=2` 之后在 `assemble failed: 相机 Cam1 打不开：未枚举到任何海康相机` 这一步失败——证明文件结构/JSON 本身是对的，失败点确实是"没有相机"而不是"方案文件写错"。**§16 回填遇到一处文档指向偏差，已按证据修正**：brief 与任务指令都写"S1 设计文档 §16"、并指向 `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`，但 `grep -n "^## " ` 那份文件只有 §0–§10（止于"10. 风险"），全文没有 §16；用 grep 扫 `docs/superpowers/specs/*.md` 定位到真正的"留给用户写的四处决策"§16 其实在 `2026-09-02-quartz-architecture-design.md`（第 685 行），四条决策里第 1 条"相机超时"、第 2 条"帧队列默认容量与帧龄上限"与 `StationRunner.h`/`FrameQueue.h` 里"设计文档 §16 第 1/2 条"的占位注释逐字对应；S2 设计文档自己在 §15"与 S1 §16 的关系"也是这样引用的（现象与代码注释、S2 设计文档三方相互印证，不是我单方面猜测）。因此把两行"已决：见 2026-09-04 S2 设计 §1 D-S2-x"补在了架构文档的真实 §16 处（该文件不在原定 `git add` 名单里，本次一并加入并在提交信息里说明），`2026-09-03` 的 S1 工具设计文档保持不动——它没有 §16，全文档也没有讨论过软触发超时/帧队列容量这两个话题，找不到合适的落点，硬加一段会是无来源的臆造内容。`StationRunner.h`/`FrameQueue.h` 两处决策块：保留 `kSoftTriggerTimeoutPolicy=0` 与 `kDefaultFrameQueueCapacity=4`/`kDefaultFrameMaxAgeMs=500` 两个值不变（S2-a 沿途各任务已经在按这两个值实现），把"请用户在此写 5 到 10 行"占位改写成决策正文并加 `20260905 ZJH` 与 `S2 设计 §1 D-S2-2`/`D-S2-4` 的引用：前者说明"产 NG 记录并报警"里"报警"的职责边界在 S2-b（本文件只管如实记一条超时），以及策略 1/2 为什么不做（沿用上一帧会让同一工件判两次、重发会顶节拍抖动）；后者说明 4 块/500ms 是按 12MP 真机单帧 11.65MB（4×11.65≈93MB/相机）与"够吸收一次 GC 级卡顿、旧帧对操作员已无意义"两条理由选定，不是拍脑袋的占位值。`src/03相机/README.md`：给表格加"状态"列，`CameraAbi.h`/`CameraPluginHost`/`CameraSpec`/`PluginCamera`/`AcquisitionWorker`/`插件/假相机`/`插件/海康` 七项标"S2-a 已落地"（`CameraSpec.h/.cpp`、`PluginCamera.h/.cpp`、`插件/假相机/` 三行原表里完全缺失，本次新增），`CameraPool`/新增行 `CameraSupervisor` 标"S2-b（未开始）"并在表下加一句说明这两个文件当前还不存在、只是占位记录设计意图。**并入两条 deferred minor（进度台账 Task 8 行）**：① `FakeCamera.cpp` 补 `#include <cstdlib>`（`setFeature` 里 `std::atoi`/`std::atof` 解析 `Width`/`Height`/`AcquisitionFrameRate` 三个数值特征，此前全靠 `<string>` 传递包含才编得过，换 STL 实现可能就传不过去了，显式补上）；② 就是本条目开头那句更正。**端到端冒烟三条**（完整命令与逐字输出见任务报告 `task-8-report.md`）：①`quartz.exe --headless --solution recipes/default.json` 不加 `--frames` 时按默认值收 50 条记录，`pass=50 notOk=0`（零回归，比预期的 20 更干净）；额外用 Task 6 记录过的 `--frames 20 --fps 20` 变体复现出精确的 `pass=20`，与 09-04 23:23 条目、HANDOFF 记录的历史读数吻合，两条命令的输出都贴在报告里，不藏差异；②真机：网口连续两次复核仍是 `MediaConnectionState=Disconnected`，按规则记"链路断开，未执行"，`recipes/hik.json --frames 30` 的确切命令已写入 HANDOFF 第 3 节等链路恢复后跑；③界面：`Start-Process build/Debug/quartz.exe --solution recipes/hik.json` 起后 12 秒仍 `stillRunningAfter12s=True`（没有自己崩掉），`Stop-Process -Force` 收尾；`logs/quartz.log` 新增的 14 行里只有一条 `[ERROR] ... assemble: 相机 Cam1 打不开：未枚举到任何海康相机`（预期内的装配失败提示，不是崩溃痕迹），`grep -Ei "FATAL|exception|crash|access violation"` 零命中，`logs/crash/` 目录内容前后一致（仍空，无新增子目录）。全量回归：改动前后各跑 3 遍 `quartz_tests.exe`，`RESULT` 稳定在 `153 passed + 1 skipped`（1666 项断言，0 failed），用例数未减少；`cmake --build --preset debug`（默认全目标，含 `quartz`/`quartz_tests`/两个相机插件/八个工具插件）改动前后各编两次，`grep -ic warning`/`grep -ic error` 均为 0，零警告零错误。自审：两处决策注释都在开头点了"为什么"（报警职责边界/节拍抖动 vs 内存/GC 卡顿/操作员感知），`hik.json` 逐字段核对过 `CameraSpec::fromJson`（brand/serial/poolBlocks 范围 [1,64]/features 值转字符串规则）与 `Station.cpp`/`Solution.cpp` 的 JSON schema，与 S2 设计 §9 的相机段示例、`default.json` 的文件级结构一致；未改动任何 `.cpp` 业务逻辑（`FakeCamera.cpp` 仅加一行 include）
- **关联功能**: S2-a 相机链路 Task 8（收尾任务，消费 Task 1–7 全部产物）；S2-a 八个任务至此全部完成，下一步是 opus 终审全分支（进度台账 `progress.md` 有完整记录），终审后才进入 S2-b

### 01:25 - T1 Task 2 评审修复轮 1：旋转用例判据从经验阈值改成解析预测
- **修改文件**: `src/tests/TestGray.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅、零 Critical、零 Minor，唯一一条 Important——旋转用例判据 `mean > 110.0` 是跑出来再拍的经验常数，且离下界失效值 100 只有 10、离实测正确值 113.2 只有 3.2，余量不对称（对比 Task 1 `count==2` 这种离散精确值）。评审建议方向是让正确情形均值推到 150+、缺口做到 ≥40、走「圆完全落在 ROI 内」的解析公式。数学核验后发现：对「ROI 中心=旋转轴心、窄长臂伸向偏心目标」这类专门测 `phi` 符号的几何，「均值≥150」与「符号翻转时零重叠」两个目标互斥——均值高需要圆几乎撑满 ROI（面积比大），但 ROI 中心钉死在旋转轴心时，容纳距轴心 d 处的整个圆需要 `len1≥d+r`、`len2≥r`，臂越短面积比才越高；符号翻转要保证零重叠需要 `d·sin(2θ)>len2+r`，臂越短这条越难满足，两者对 d 的要求方向相反。穷举脚本核验（θ∈[1°,89°]、安全余量 M∈[1.0,1.3]）确认理论上限是 `mean=100+100·π/12≈126.18`（θ=45°、M=1.0 取得），连 40 的缺口都做不到，更别说 150。改用 `min`/`max`/`range` 三个统计量替代 `mean` 作为判据：这三者只反映「ROI 内出现过哪些像素值」，不看重叠比例，只要 ROI 沾到亮斑哪怕一个像素，`max` 就精确是 200、`range` 就精确是 100（不需要解「圆被矩形斜切」的面积公式），符号翻转、零重叠时 `min=max=100`、`range=0`——差距精确 100 点，远超 40。正确性推导：ROI nominal 参数 `row=100,col=100,phi=0,len1=65,len2=25`，亮斑 nominal 位置 `(100,160)`，在 ROI 自身局部坐标系里亮斑中心局部坐标是（沿轴 60，垂直 0）；`hoRot` 是刚体变换，保持相对位置关系不变，只要 `placeRoi()` 对 ROI 方向与亮斑实际位置用同一个 `hoRot`，亮斑相对 ROI 局部坐标就必然还是 (60,0)，与 theta 无关；`60<65=len1` 且 `0<25=len2`，亮斑圆心严格落在矩形内，ROI 面积 6500 远大于圆面积 ≈1257，矩形内必然还剩大片纯背景——`min=100/max=200/range=100` 是解析推出来的，不是量出来再抄的。几何参数（pivot、theta=30°、d=60、r=20、len1=65、len2=25）与「三形状真的调过 run()」那三条用例都未改动（后者用共享 `grayImage()` 而非本节的 `imgRot`，期望值不受影响）。RED 证据：把 `GrayTool.cpp` 的 `placeRoi()` 里 `p.dPhi += rotationOf(hoBase)` 临时改成 `-=`，重建后 `-SourceFilter "*TestGray*"` 精确命中 `max`/`range` 两条断言失败（`values: CHECK( 100 == Approx( 200 ) )`、`CHECK( 0 == Approx( 100 ) )`，与解析预测的「零重叠」值分毫不差），`min` 因背景本就存在未受影响仍通过；改回 `+=`，GREEN（53 项断言全过）。分文件 `RESULT total=1 passed=1 failed=0`；全量 `RESULT total=153 passed=153 failed=0`（1666 项断言），连跑 3 遍稳定；`quartz_tool_gray`/`quartz_tests` 清空目标目录后重编零警告零错误
- **关联功能**: T1 工具库补齐 Task 2 评审修复轮 1（Important 唯一项，几何设计的数学可行性边界已用穷举脚本核验并写入报告 `task-2-report.md`）

### 01:12 - S2-a Task 7 评审修复轮 1（1 Critical / 1 Important / 5 minor）
- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`
- **修改类型**: 修改
- **修改内容**: 真机链路仍断（以太网口 Disconnected），本轮只靠构建 + 现有用例 + 推理验证，真机复核留到链路恢复。**C1（Critical）**：原来的正确性押在"`MV_CC_StopGrabbing` 返回时在途回调已经跑完"，但 `MvCameraControl.h:638-653` remarks 没有这个承诺，`hikClose/hikDestroy` 与回调线程之间实际没有真正的同步点。改成不依赖它的写法：`HikCam` 的 `bGrabbing`/新增 `nInCallback` 都改 `std::atomic`；新增 `InCallbackGuard`（RAII，进 `hikImageCallback` 函数体即 `fetch_add(1)`，任何路径退出都 `fetch_sub(1)`）；回调入口**先**构造 guard**再**检查 `bGrabbing`（顺序不能反，反了就有"检查过了、stop 已经数完、这边才加计数"的窗口）；`hikStartGrab` 在 `MV_CC_StartGrabbing` 真正成功后才置 `bGrabbing=true`；`hikStopGrab` 改三步：①`bGrabbing=false`（回调据此自己放弃新来的帧）→ ②`MV_CC_StopGrabbing`（现在只用来让 SDK 不再发起新回调，不再指望它替我们等在途收尾）→ ③有界自旋等 `nInCallback` 归零（每次 `sleep_for(1ms)`，上限 2000ms；超时记 `log(3,"callback still in flight after StopGrabbing")` 并照常往下走，不能无限等）。`hikClose` 无条件先经 `hikStopGrab`，`DestroyHandle` 之前必经这条路径。**I1（陷阱③四字段）**：原来只读了 `chSerialNumber`/`chModelName`，`chUserDefinedName`/`chManufacturerName` 为读而读。抽出 `HikDevIdent`/`identOf()`（M1 DRY，GigE/USB3 分支只在这一处出现，`hikEnumerate`/`hikOpen` 都调它）：`hikOpen(szSerial)` 改为先按序列号匹配、找不到再按用户自定义名匹配（现场常在 MVS 客户端给相机起别名，比序列号好维护），找不到时错误文本列出"序列号/用户名"两列；open 成功后打一行 Info 日志"厂商 型号 序列号 用户名 IP"（GigE 拆 `nCurrentIp` 四段点分十进制，USB3 写死 "usb"），四个字段全部经 `fixedArrToStr`。**minor**：M2 给 `hikEnumerate`/`hikOpen`/`hikSetFeature`/`hikGetFeature` 各包一层 `try/catch(...)`（构造 `std::string` 理论上可能抛 `bad_alloc`），`hikEnumerate` 异常返回 `-1`，`hikOpen`/`hikSetFeature` 异常写 `pErr="exception"` 返回 9，`hikGetFeature`（无 `pErr`）异常返回 9；M3 在 `hikOpen` 幂等短路处补注释说明语义边界；M4 `hikGetFeature` 的 `MV_CC_GetStringValue` 结果（`MVCC_STRINGVALUE::chCurValue[256]`）与顺手发现的同款问题（`MVCC_ENUMENTRY::chSymbolic[64]`）都改用 `fixedArrToStr` 先取安全 `std::string` 再拷，不再裸传给 `quartzCamCopyStr`；M5（注释密度）不动。用例未改（`TestHikCamera.cpp` 两条用例保持原样，真机跑不了不强求）。零警告（clean 编译两次）；全量回归：过程中一度撞到并行会话构建活动导致 `quartz_cam_fake.dll` 从产物目录消失（只剩 `.json`），与本任务改动无关，`cmake --build --preset debug`（默认全目标）重新同步后连跑 3 遍稳定绿——当前基线 153 执行 + 1 skip（1664 断言），较修复前的 152+1 多出的 1 条是并行会话（T1 Task 2 浓淡检测）新增，非本任务引入。新提交（未 amend）：`fix(camera): 评审修复轮 1——回调线程同步、陷阱③四字段真用途`。
- **关联功能**: S2-a 相机链路 Task 7 评审修复轮 1；task-7-report.md 已追加修复摘要（含新的陷阱③四字段表、C1 同步时序说明）

### 00:47 - T1 Task 2：浓淡检测算子 quartz_tool_gray
- **修改文件**: `src/06检测工具/11浓淡检测/GrayParams.h`（新增）, `src/06检测工具/11浓淡检测/GrayParams.cpp`（新增）, `src/06检测工具/11浓淡检测/GrayTool.h`（新增）, `src/06检测工具/11浓淡检测/GrayTool.cpp`（新增）, `src/06检测工具/11浓淡检测/Plugin.cpp`（新增）, `src/06检测工具/11浓淡检测/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestGray.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第二个——浓淡检测（ROI 内灰度统计，产出 `Gray.value`/`mean`/`deviation`/`min`/`max`/`range`/`ok`/`items`/`overlay`，`statistic` 选中的那个同时写进 `value`，判定只认这一个键）。ROI 四件套（`ShapeRoi`/`PlacedRoi`/`placeRoi()`/`roiRegion()`）与出图预检 `centerOutsideImage()` 逐字照抄任务 1 `BlobTool.cpp`/`BlobParams.h` 定稿版本（三形状各持自己的中心，不共享 `dRow`/`dCol`）。HALCON 签名逐一查头文件确认：`HRegion::Intensity(const HImage&, HTuple*) const` 与 brief 假设一致（返回值给 Mean、出参给 Deviation）；**`HRegion::MinMaxGray` 与 brief 假设不同**——brief 写的是 `htMin = reg.MinMaxGray(img, percent, &htMax, &htRange)`（误以为 Min 由返回值给出），`HRegion.h:1536` 实际签名是 `void MinMaxGray(const HImage&, const HTuple&, HTuple* Min, HTuple* Max, HTuple* Range) const`——void，Min/Max/Range 三个全部是出参指针，按 brief 写法编不过，已按头文件改写并在 `GrayTool.cpp` 留偏差注释；`HHomMat2D::HomMat2dToAffinePar`/`AffineTransPoint2d`/`HomMat2dRotate`/`HomMat2dTranslate`/`HomMat2dIdentity` 与 `HRegion::GenRectangle2`/`GenCircle`/`GetRegionContour`/`SelectObj` 逐一核对与既有 `BlobTool.cpp` 同款、无新偏差。测试覆盖除 brief 给定内容外，按任务下发方要求继承斑点三轮评审定下的标准补了三段：①circle 与 rect2 也真的调过 `run()`（brief 原始用例只验过 rect1）；②基准系带旋转的用例（全项目第二条，绕 ROI 中心=旋转轴心的窄长 rect2 去够一个随同一个 `hoRot` 变换到位的亮斑，`p.dPhi += rotationOf(hoBase)` 的符号一旦手抄错会掉回纯背景基线，实测均值 113.2 与该基线 100 区分明显，阈值按实测定在 110 而非拍脑袋估的 130）；③切形状不冲掉另一形状已调好的框的回归（C4 明确要求「这条要有回归用例守住」，rect2 中心调到 A→切 circle 调圆心到 B→切回 rect2 断言中心仍是 A）。TDD：Step 1 先落一版只做「接线不做计算」的骨架（`GrayParams` 的 `specs()`/`fromSet` 等只返回默认值不解析、`GrayTool::run()` 只置 NaN 默认值和校验输入图），编译通过、插件正常注册，`TestGray.cpp` 跑出真实 RED——`items.size()==0` 触发 `REQUIRE` 提前终止，`mean`/`deviation`/`range`/`value` 全部停在 NaN（`RESULT total=1 passed=0 failed=1`）；Step 4/5 补齐 `GrayParams.cpp`/`GrayTool.cpp` 真实逻辑后 GREEN。分文件 `-SourceFilter "*TestGray*"`：`RESULT total=1 passed=1 failed=0`（51 项断言）；全量 `RESULT total=153 passed=153 failed=0`（1664 项断言），连跑 3 遍稳定，零警告。两处共享 CMakeLists（`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`）编辑前重新从磁盘读取当前内容、提交前 grep 复核自己那行与斑点/相机链路已有各行均在场，未与并行会话（S2-a）产生写冲突
- **关联功能**: T1 工具库补齐 Task 2（消费 Task 1 `BlobTool.cpp` 定稿的 ROI 四件套写法；为 Task 3 拟合直线复用同一套 `placeRoi()`/`roiRegion()` 立第二个参照样板）

### 00:30 - S2-a Task 7：海康插件 quartz_cam_hik.dll
- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`（新增）, `src/03相机/插件/海康/CMakeLists.txt`（新增）, `src/03相机/插件/海康/quartz_cam_hik.json`（新增）, `CMakeLists.txt`, `src/tests/TestHikCamera.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 本切片唯一碰真相机的任务。静态链 `E:/DevelopmentTools/HIKMV/MVS/Development` 的 `MvCameraControl.lib`，结构与假插件 `FakeCamera.cpp` 一一对应（每 vtable 函数一实现、`g_vtable`、两个 `extern "C"` 导出）。全部 API 签名先 grep SDK 头确认再写（`MvCameraControl.h`/`CameraParams.h`/`PixelType.h`），未凭记忆写。五条陷阱逐条落地并在代码里点名：①`MV_CC_Initialize` 用 `std::call_once` 只调一次、绝不 `MV_CC_Finalize`（`HikCamera.cpp:26-31`，`hikEnumerate`/`hikCreate` 处再各点名一次）；②`hikOpen` 到成功返回为止不下发任何触发/曝光/像素格式默认值，全部交宿主 `setFeature`（`:264-266`）；③`fixedArrToStr(p,sizeof(field))` 扫到 `'\0'` 或上界即停，`chSerialNumber`/`chModelName`（GigE 与 USB3 两种 `SpecialInfo` 分支）全部走它，绝不裸 `reinterpret_cast`（`:36-41` 定义，`hikEnumerate`/`hikOpen` 内四处调用点）；④别名表 `ExposureTimeUs`/`ExposureTime` 并存指向同一厂商节点，写前先关 `ExposureAuto`/`GainAuto`（失败忽略），`setFeature` 按 枚举→浮点→整型→布尔→字符串 顺序试到第一个 `MV_OK`（`:47-58` 别名表，`:278-281` Auto=Off）；⑤运行时目录清单第一项就是本机 MVS x64 运行时真实路径（`quartz_cam_hik.json:4`），`SetDllDirectoryW` 仍是宿主 `CameraPluginHost` 现有代码，本任务未改宿主一行。取流走 `MV_CC_RegisterImageCallBackEx`（不是探测程序用过的 `MV_CC_GetImageBuffer` 轮询），回调 `hikImageCallback` 只做 `acquireBlock`→校验 `nBytes>=nFrameLen` 且 `nFrameLen==nWidth*nHeight`→`memcpy`→填 `QuartzRawFrameC`→`onFrame` 这三件事，块不够大 `releaseBlock`+`log(2,..)`，回调内零 SDK 控制调用、零异常、零阻塞。`nHostTimeStamp` 单位 SDK 头注释未标注 ms/us，按海康官方文档口径（毫秒）×1000 转微秒，代码注释写明这是按文档口径的假设（本轮因真机不可达未能用帧间隔实测复核，见下）。`startGrab` 前守卫 `PixelFormat==Mono8`，不是则拒绝并报「S2 只支持 Mono8，当前 X」。TDD：先加「海康插件可加载且函数表齐全」用例（不需要真相机，默认必跑）+ 真机用例骨架，临时注释掉顶层 `add_subdirectory(海康)` 复现 RED（`-sf="*TestHikCamera*" --no-skip`：2 个用例都 FATAL ERROR 在 `REQUIRE(pVt != nullptr)`，因为 DLL 不存在），取消注释、实现插件，GREEN（同一过滤器：1 passed / 1 skipped，跳过项是真机用例）。`quartz_cam_hik.dll` 两次独立 clean 编译零警告/零错误（`/W4 /permissive- /utf-8`）；SDK 头在本文件内触发的 C4201（`MV_CC_DEVICE_INFO::SpecialInfo` 匿名 union）只用 `#pragma warning(push/disable(4201)/pop)` 包住 `#include <MvCameraControl.h>` 那 3 行。全量回归 `quartz_tests`：151→153 条（152 跑 + 1 skip），1613 项断言，连续 4 次全绿稳定（其间一次因与另一并行会话共享 `build/` 目录撞了瞬时文件锁——`quartz_tool_imagesource`/`quartz_tool_judge` 报 `C1083 Permission denied`/`LNK1104`，与本任务代码无关，立即重试即净；另有一次 `quartz_cam_fake.dll`/`quartz_tool_blob.dll` 疑似被并行会话的构建动作波及导致 `TestBlob.cpp` 单次断言失败，同样重试后即净，均非本任务改动引入）。**真机验证受阻**：`.tmp_test/`（另一会话在用，未新建自己的子目录，因为没跑到需要脚本的那一步）之外没留手动脚本；`-tc="真机*"` 在本机因命令行参数经系统 ANSI 代码页转码、与源码 `/utf-8` 编译进二进制的 UTF-8 用例名字节对不上，实测一律匹配 0 个用例（Bash 与 PowerShell 均复现），改用 `TEST_CASE(... * doctest::test_suite("hik_real"))` + `-ts=hik_real --no-skip`（ASCII，不受代码页影响）规避，已用该命令验证插件不存在时的 RED。但**尝试实际执行真机用例时相机不可达**：`ping 192.168.99.253` 100% 丢包，`Get-NetAdapter` 确认承载该网段静态 IP（192.168.99.250/24）的以太网口 `MediaConnectState=Disconnected`（`OperationalStatusDownMediaDisconnected=True`）——网线/对端物理链路断开，非本插件代码缺陷，也不是「被 MVS 客户端占用」（那种情况会连上但 `MV_CC_OpenDevice` 拒绝，这里是链路层直接不通）。已按“无相机也要过”的用例（`海康插件可加载且函数表齐全`）验证 ABI 对齐；`nHostTimeStamp` 单位假设与真机 20+ 帧的宽高/帧数/丢包实测均未能完成，回报 DONE_WITH_CONCERNS，详见任务报告 `task-7-report.md`。自审补一处防御：`hikOpen` 原来对已经持有真实 `pHandle` 的实例再次 open() 会不经 close() 直接重新 CreateHandle，覆盖旧句柄造成 SDK 句柄泄漏（假插件没有这个风险，它没有真操作系统资源）；补 `if (p->pHandle) return 0;` 幂等短路，重新验证零警告、全量 3 次稳定绿。
- **关联功能**: S2-a 相机链路 Task 7（消费 Task 1 `CameraAbi.h`、Task 2 `CameraPluginHost`；真机验证留待网络链路恢复后补跑，跑法已在报告里写清）

### 00:24 - T1 Task 1 修复轮 3：补基准系旋转覆盖（全项目首条）
- **修改文件**: `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 复审判定修复轮 1/2 全部 ADDRESSED、无新破坏，phi 符号也经独立推算确认是真验证（φ=-π/4 可由项目约定 `(cos φ, -sin φ)` 与两斑对角线独立导出，区分力余量 len1=45 对所需 38.28）。复审顺带发现一个全项目缺口并判定本轮补掉：`placeRoi()` 的 `p.dPhi += rotationOf(hoBase)` 这一行是 Task 2 `placeRoi()`/Task 3 `placeLine()` 都会照抄的样板，但全项目至今没有一条用例给基准系加过旋转——卡尺、找圆、斑点此前都只测过 `HomMat2dTranslate`，位置补正的旋转分量零覆盖，正是现场「零件一平移能跟上、一旋转 ROI 就跑偏」的来源。在现有唯一 `TEST_CASE` 里（无输入图 BadInput 检查之后、修复轮 1 的切形状持久化回归之前）补一段：绕 `(100,100)` 旋转 `θ=30°`（非对称角度，不取 45°/90° 这种符号错了也可能碰巧对上的角）构造刚体基准系 `hoRot`；两个大斑的实际位置直接用同一个 `hoRot.AffineTransPoint2d()` 变换参考帧坐标 `(80,80)`/`(120,120)` 算出来，不手推三角函数摆坐标——这样测试的正确性只取决于 `rotationOf(hoBase)` 与 `AffineTransPoint2d` 对同一个 `hoBase` 内部自洽，不依赖猜对 `HomMat2dRotate(Phi,Px,Py)` 的参数顺序/符号约定（旋转中心取 `(100,100)`，行列相等，Px/Py 顺序错了也无影响）；`roiRect2` 沿用修复轮 2 已验证的 `phi=-π/4`、`len1=45`/`len2=15` 窄长矩形，`ctx.hoBase = hoRot`，断言 `count==2`——只有 `+=` 符号正确、ROI 真的跟着基准系转了，窄框才能罩住旋转后的两个斑。TDD：本轮要求的 RED 证据是把 `placeRoi()` 里的 `+=` 临时改成 `-=`（本地改动，`git diff --stat` 确认改完立即复原、未提交）：重建 `quartz_tool_blob`，`TestBlob.cpp:149` 精确命中 `CHECK(count==2.0)` 失败（`values: CHECK( 0 == Approx( 2 ) )`），其余 48 项断言全过——证明这条用例确实对符号错误敏感，不是巧合通过的弱测试；改回 `+=`，GREEN。`-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，46→49 新增 3 条）；全量 `RESULT total=152 passed=152 failed=0`（1613 项断言，含并行线新增的 `TestHikCamera.cpp` 1 条用例，1 项 skipped 判定是对方门控真实硬件的用例、与本任务无关），连跑 3 遍稳定，零警告。过程中撞过两次 MSVC 增量构建的瞬时文件锁（`C1083`/`LNK1168`，与并行编译的另一进程竞争 `.obj`/`.dll` 句柄），重跑一次即过，非代码问题
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 3（复审发现的缺口，全项目第一条覆盖旋转位置补正的用例，为 Task 2/3 立样板）

### 00:09 - T1 Task 1 修复轮 2：中心出图预检去死代码 + circle/rect2 检测覆盖 + areaMax NaN
- **修改文件**: `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅ + Task quality Approved，本轮修三条 brief 自带的缺陷（均非实现判断失误）。**Important 1**：`rectOutsideImage` 中心检查通过后 `dRow∈[0,dHeight)`，四角包围盒的 `dR2<0.0 || dR1>=dHeight || dC2<0.0 || dC1>=dWidth` 四个比较恒假（矩形与圆都必然包含自己的中心，「中心在图内」已蕴含「ROI 与图必有交集」），是死代码。删掉包围盒计算，函数改名 `centerOutsideImage`（原名声称查矩形、实际只查中心，名字要对齐行为），签名从 `(dRow,dCol,dPhi,dLen1,dLen2,dWidth,dHeight)` 精简成 `(dRow,dCol,dWidth,dHeight)`，调用点同步；`CaliperTool.cpp` 里同款死代码按裁定不动（已验收代码，清理超出本任务范围）。**Important 2**：`TestBlob.cpp` 原来只用 `shape=rect1` 调过 `run()`，`roiRegion()` 的 `GenCircle` 分支与 `GenRectangle2` 带非零 `phi` 的调用从未被断言覆盖过。补两段：circle ROI（圆心 (100,100) 半径 50，覆盖两个大斑，断言 `count==2`、`areaSum` 与 rect1 那次一致）；rect2 且 `phi=-π/4`（`len1=45`/`len2=15` 的窄长矩形，两个大斑的连线正好落在这条对角线上，`phi` 符号一旦搞反两个斑一个都框不住）。`phi` 的符号没有手推三角函数猜——写了一次性诊断程序（`.tmp_test/phi_probe`，已删除未提交）直接用 `HRegion::GenRectangle2` + `TestRegionPoint`/`Difference`+`AreaCenter` 实测：`phi=+π/4` 两个斑一个都框不住，`phi=-π/4` 两个斑整盘都落在框内（Difference 后面积为 0），锁定 `-π/4` 才是能通过的、有区分力的取值。**Minor 3**：`dAreaMax = 0.0` 在循环前初始化，零个斑时循环不执行，`dAreaMax` 留在 0——同一分支里 `dMaxRow`/`dMaxCol` 靠 `nMax` 停在 -1 正确留了 NaN，`dAreaMax` 没跟上同一条契约（Global Constraint 4：无数据→NaN），补 `else { dAreaMax = dNaN; }`；`dAreaSum` 不受影响，零个斑的总面积确实是 0。补一条断言：`areaMin` 设成 1e6（单个大斑面积≈314，远小于 1e6）全部斑被滤掉，断言 `count==0`、`areaSum==0`、`areaMax` 是 NaN。TDD：Important 1/2 是新增覆盖既有正确代码路径（无回归可复现，用 `git show HEAD:` 只读切回修复轮 1 版本的 `BlobTool.cpp` 实测确认：改名前后行为一致，circle/rect2 断言在两版上都通过——证明这两条真的是「补覆盖」不是「修 bug」）；Minor 3 是真实行为修复，同样手法切回旧版复现 RED——`CHECK(std::isnan(...areaMax...))` 在 `TestBlob.cpp:90` 精确命中失败（`values: CHECK( false )`），其余 45 项断言（含新增的 circle/rect2 覆盖）在旧版上照样全过，换回修复后的 `BlobTool.cpp`，GREEN。`-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（46 项断言，33→46 新增 13 条）；全量 `RESULT total=151 passed=151 failed=0`（1607 项断言），连跑 3 遍稳定，零警告
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 2（Important 1/2、Minor 3 均为 brief 自带缺陷，非实现判断失误；评审同时确认逐个头文件核对 HALCON 签名的做法）

## [2026-09-04]

### 23:29 - T1 Task 1 修复轮 1：ShapeRoi 三形状中心不再共享
- **修改文件**: `src/06检测工具/10斑点/BlobParams.h`, `src/06检测工具/10斑点/BlobParams.cpp`, `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 修复评审 Concern 2（`ShapeRoi` 让 rect2 与 circle 共用一对 `dRow`/`dCol`，导致 `toJson()` 把当前形状的中心同时写进 `roiRect2` 与 `roiCircle` 两处，用户「调好圆再切回矩形」时矩形中心被冲掉）。`ShapeRoi` 拆成三组独立字段：`dRow2`/`dCol2`（rect2 中心）、`dRowC`/`dColC`（circle 中心与半径），rect1 的 `dR1/dC1/dR2/dC2` 不变。`placeRoi()` 按形状取对应那组。`fromSet()` 删掉原来「只有 shape==circle 才读 roiCircle 中心」的条件分支与「rect2 在前、circle 在后」的顺序 hack，改成三组无条件全读——字段不共享之后就没有顺序依赖了。`toJson()` 对应改成 `roiRect2` 写 `dRow2/dCol2`、`roiCircle` 写 `dRowC/dColC`，各写各的。回归用例加进 `TestBlob.cpp` 现有的唯一 `TEST_CASE`（未新开用例）：`shape=rect2` 中心调到 A(300,400) 存一次 → 切 `shape=circle` 圆心调到 B(55,66) 存一次 → 切回 `shape=rect2`（`roiRect2` 仍传 A）存第三次，断言存出来的 `roiRect2` 中心仍是 A、`roiCircle` 圆心仍是 B——单次 `load(save())` 恒等测不出这个 bug，因为它全程只用一个 shape。TDD：用 `git show HEAD:<path>` 只读取出修复前（commit b3dd03d）的 `BlobParams.h/.cpp`/`BlobTool.cpp` 内容临时换上（未用任何丢弃工作区改动的 git 命令，全程本地备份可复原），跑新用例复现 RED——`oSavedCircle.row/col` 读到 300/400（rect2 的中心）而不是期望的 55/66，与 Concern 2 描述的现象精确吻合；换回修复后的三个文件，GREEN。验证期间发现 `quartz_tests` 因并行会话（S2-a Task 6）当时尚未完成的 `SolutionAssembler.h/.cpp` WIP 而整体链接失败（与本次改动无关），为了不触碰对方文件，临时搭了一个隔离脚手架（新增又已删除的 `.tmp_test/verify_blob`：独立 `add_executable` 只链 `quartz_vision`，不经 `quartz_ui`/`quartz`/`SolutionAssembler.cpp`），据此完成上面的 RED/GREEN 验证；对方随后在 23:23 完成收尾，之后改用真正的 `quartz_tests` 复核一遍：分文件 `-SourceFilter "*TestBlob*"` `RESULT total=1 passed=1 failed=0`（33 项断言）；全量 `RESULT total=151 passed=151 failed=0`（1594 项断言，含对方新增的 `TestTriggerWiring.cpp` 4 条用例），连跑 3 遍稳定，零警告
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 1（Concern 2 裁定）；`.tmp_test/verify_blob` 已按规则整体删除，未提交

### 23:23 - S2-a Task 6：装配层按品牌分发相机并下发四种触发
- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestTriggerWiring.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: `SolutionAssembler` 从写死 `SimCamera` 改成按 `CameraSpec::isSim()` 分发：`build()` 里每台相机先 `CameraSpec::fromJson` 解析（不管是不是第一次引用都重新解析一遍，纯函数重复计算不是重复副作用，换来 `strTriggerLine` 在每个引用它的工位处都能就地拿到，不必另开一张「相机名→触发线」表），`isSim()` 为真走原 `SimCamera` 路径（S1 行为一字不改：目录存在性检查、六个模拟相机键的读取全部照抄改造前逐键读 `camJson` 而不是读 `spec` 同名字段——`CameraSpec::fromJson` 对这几个键的缺省值来自结构体自身硬编码，不认识调用方传入的 `camTemplate`，两者当前恰好同值只是巧合不是约定，不能依赖），否则问 `CameraPluginHost::vtableOf(spec.strBrand)` 要函数表建 `PluginCamera`，找不到品牌报「找不到品牌 X 的相机插件，已加载的品牌：A, B」（宿主为空报「未加载相机插件宿主」）。池块数：控制端裁定 8——Sim 路径公式原样保留，插件路径取 `max(spec.nPoolBlocks, 队列容量×2+4+消费工位数)` 再写回 `spec.nPoolBlocks`。新增静态纯函数 `triggerFeatureSequence(TriggerMode, strTriggerLine)`（按 brief 原样：Continuous→仅关 TriggerMode；Hardware→On/Source/Activation 三条且顺序硬约束——TriggerActivation 在 TriggerMode=Off 时真机实测 0x80000106 不可访问；Software/Comm→On + Source=Software 两条同源）。`startAll()` 在每台相机 `startGrab()` 之前按其工位的触发模式下发这套序列（排在相机段 `features` 之后——`features` 在 `PluginCamera::open()` 内已下发，这一组要能覆盖用户手写的 `TriggerMode`），任一条 `setFeature` 失败即 `stopAll()` 并报出相机名与特征名。发现并处理一处若不处理会导致 S1 回放启动失败的坑：`SimCamera::setFeature` 不认识 `TriggerSource`/`TriggerActivation`（未知特征名直接返回 false），全量下发给模拟相机会在第二条就把 `startAll()` 拖垮；按 `pCamRaw->brand()=="Sim"` 分支，模拟相机只发序列第一条（`TriggerMode` 本身），插件相机（真机／假插件）四条全发。`build()` 里原来 Software 工位自己 `setFeature("TriggerMode","On")` 的一行删掉——统一挪进 `startAll()` 的新分发，不重复下发；`pRunner->setTriggerFn(...)` 绑定逻辑保留，类型改 `ICamera*`。`m_mapCameras` 值类型改 `std::unique_ptr<vision::ICamera>`，`camera()` 返回类型跟着改；全仓库 grep 确认除 `SolutionAssembler.cpp` 自身外没有别处调用 `.camera(...)`，无需联动改测试调用点。`FanoutTarget` 结构体多存一份 `strTriggerLine`（相机级属性，随扇出条目走，`startAll()` 直接取，不必另开表）。构造函数加第二参 `const CameraPluginHost* pCamHost = nullptr`（缺省空指针，只测 Sim 路径的既有调用方不受影响）。`main.cpp`/`HeadlessRunner.cpp` 均在工具插件加载之后新建 `CameraPluginHost`（声明顺序早于装配器，写进各自的「声明顺序即生命周期契约」注释）、`loadAll(Paths::pluginsCameras())`、逐条 record 写日志（成功 Info/失败 Warn），构造装配器时传 `&camHost`；`HeadlessRunner.cpp` 额外把加载结果打进 `out`（`cameraPlugins:`/`cameraPlugin` 两类行，格式对齐既有 `plugins:`/`plugin` 工具插件那段）。TDD：`TestTriggerWiring.cpp` 四条用例照 brief 原样，先加进 `CMakeLists.txt` 构建复现 RED（`error C2039/C3861: triggerFeatureSequence 不是成员/找不到标识符`），实现后 GREEN。`TestSolutionAssembler.cpp` 未改——全仓库没有既有 `.camera()` 调用点需要联动 `dynamic_cast`。用例数 147→151（起点已计入并行 T1 Task1 的 `TestBlob.cpp`），1594 项断言全过，零警告（`quartz_tests`/`quartz` 全量重编两次核验），连跑 3 遍稳定。无头回归 `quartz.exe --headless --frames 20 --fps 20 --solution recipes/default.json` 排查记：首次直接跑 `build/Debug` 命中一份 09:59 遗留的陈旧 `recipes/assets/工位1/形状匹配.shm` 缓存模型（与今天多轮不相关调试残留），`pass` 从 20 掉到 11／28，删掉缓存文件重跑后模型现场重训，`pass=20` 复现，确认与本任务代码改动无关，纯粹是共享构建目录的陈旧产物。协作纪律：`src/tests/CMakeLists.txt` 编辑期间与并行会话（T1 斑点算子）撞了一次写——`TestTriggerWiring.cpp` 那行先被写入又被对方基于旧读的整份提交悄悄冲掉，直接 grep 磁盘发现后原样补回并二次用 grep（非 Read 缓存）确认落盘，未影响对方的 `TestBlob.cpp` 条目
- **关联功能**: S2-a 相机链路 Task 6（消费 Task 2 `CameraPluginHost`、Task 3 `CameraSpec`、Task 4/5 `PluginCamera`；为 Task 7/8 打通真机相机的装配入口）

### 23:08 - T1 Task 1：斑点算子 quartz_tool_blob
- **修改文件**: `src/06检测工具/10斑点/BlobParams.h`（新增）, `src/06检测工具/10斑点/BlobParams.cpp`（新增）, `src/06检测工具/10斑点/BlobTool.h`（新增）, `src/06检测工具/10斑点/BlobTool.cpp`（新增）, `src/06检测工具/10斑点/Plugin.cpp`（新增）, `src/06检测工具/10斑点/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestBlob.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第一个——斑点检测（ROI 内阈值分割 + 连通域 + 面积筛选，产出 `Blob.count`/`areaSum`/`areaMax`/`row`/`col`/`ok`/`items`/`overlay`）。落地本任务的核心样式「三形状 ROI（rect1/rect2/circle）按 `shape` + `strDependKey`/`lstShowWhen` 切换显示」，供任务 2（浓淡检测）照抄。裁定并执行任务下发方的矛盾修正：brief 原有 `polarity`（斑点极性）参数与「run() 不为它写分支」自相矛盾，**完全删除** `polarity`——不进 `specs()`、`BlobParams` 不留成员、`fromSet`/`toJson` 都不读写；灰度区间只由 `grayMin`/`grayMax` 决定。HALCON 签名逐一查头文件确认（未发现新偏差，全部与 `FindCircleTool.cpp`/`TestFindCircle.cpp` 已验收写法一致）：`HRegion::AreaCenter(HTuple*,HTuple*)`、`SelectObj(Hlong)`（对象数组从 1 起）、`GetRegionContour(HTuple*,HTuple*)` 均为 void/出参形式；`GenRectangle2`/`GenCircle` 是成员函数原地改写；`HImage::PaintRegion`/`ScaleImage`/`ReduceDomain`/`Threshold` 与 `HHomMat2D::AffineTransPoint2d`/`HomMat2dToAffinePar` 与既有代码同款。额外发现并补齐 brief 文件清单外的一处必要挂钩：`src/tests/plugins/CMakeLists.txt` 缺 `add_dependencies(quartz_tests quartz_tool_blob)` 会导致单独 `--target quartz_tests` 不会自动重建新插件 DLL（与仓库里每一个既有算子插件的挂钩方式一致，findcircle/caliper/imagesource 等均已挂），照既有模式补上。TDD：先按 brief 写 `TestBlob.cpp`（合成三圆——两个半径 10、一个半径 3——验证计数、总面积≈2×π×10²、面积筛选剔小斑、随 `hoBase` 平移、ROI 出图判业务 NG 但状态仍 Ok、无输入图 BadInput、`load(save())` 恒等），实际把 `BlobParams.cpp`/`BlobTool.cpp` 挪出目录后跑 `cmake --preset vs2026` 复现 RED——CMake generate 阶段报 `Cannot find source file: BlobParams.cpp`（10斑点 还未实现），符合 brief 预期的两种 RED 之一；恢复实现后 GREEN。分文件 `-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（26 项断言全过）；全量回归 `RESULT total=147 passed=147 failed=0`（1571 项断言），连跑 3 遍稳定；触发文件重编未见任何 warning/error（零警告）
- **关联功能**: T1 工具库补齐 Task 1（与 S2-a 相机链路并行，零文件重叠；未触碰 `src/03相机/`）

### 22:34 - AcquisitionWorker 评审修复轮 1（C1/I2/I3/M4/M5/M6）
- **修改文件**: `src/03相机/AcquisitionWorker.h`, `src/03相机/AcquisitionWorker.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/tests/TestAcquisitionWorker.cpp`
- **修改类型**: 修改
- **修改内容**: Task 5 评审结论「需修（1 Critical / 2 Important / 若干 minor）」的修复轮 1。**C1（Critical）**：`AcquisitionWorker` 的排空循环原来只有 `while (m_pOwner->popRaw(&raw))`，处理器吞吐低于相机帧率时循环一直不返回 `exec()`，`WorkerHost::stop()` 排队的 `onStopping`/`quit` 派发不到，3 秒后被 `TerminateThread` 强杀——杀在 `handler` 里正持着块就永久漏出。改成 `while (!stopRequested() && m_pOwner->popRaw(&raw))`（`WorkerHost.h:16` 既有契约），循环内每帧调 `beatIfDue()`（新私有方法，`QElapsedTimer` 节流到至多 200ms 真正碰一次看门狗锁，同时解决 **M5**：原来 1ms 定时器每 tick 都无条件 `beat()`，与 SDK 回调线程抢同一把 Watchdog 全局锁）。TDD 先在未修代码上加回归用例「过载时 stopGrab 仍能干净停下」（池 8 块、handler 每帧 `msleep(500)`、预跑 600ms 后计时 `stopGrab()`）跑出 RED：耗时 3003ms（撞满 3000ms 超时）、`nUsed==1`（一块永久泄漏）；修复后 GREEN：整条用例仅耗时约 1.0s（含 600ms 预跑），`stopGrab()` 本身远小于 500ms。**I2（Important）**：`m_bGrabbing` 原来在函数入口就 CAS 置真，早于 `vtable->startGrab`，`softTrigger()` 单一工位线程按 `m_bGrabbing` 放行会打在插件尚未真正 startGrab 的句柄上。改用独立哨兵 `m_bStarting` 做防重入 CAS，`m_bGrabbing` 只在 `vtable->startGrab` 返回 0 之后才置真（回滚路径不置）；同时补一条本没被审到但同源的漏洞——`m_bStarting` 只挡"同时两个 startGrab"，挡不住"已在采集中又调一次"，补 `if (m_bGrabbing.load())` 二次拒绝，否则会重新起第二个 AcquisitionWorker 覆盖 `m_pHost`，短暂窗口内两条采集线程同时 `popRaw`。`PluginCamera.h` 线程契约补一句 softTrigger 不得与 startGrab/stopGrab 交叠，`CameraAbi.h` 单生产者注释同步。**I3（Important）**：`vtable->startGrab` 失败的回滚原来只停 worker 不排空，插件可能已部分启动吐出一两帧，漏到下一会话。抽出私有 `drainSpscToPool()`（stopGrab 正常路径、startGrab 回滚、close 兜底三处共用），回滚路径加上调用；`startGrab` 注释补充"返回 false 不代表 handler 一次没被调用过"。**M4**：`AcquisitionWorker` 构造函数加 `Q_ASSERT(pOwner)`，回调里 `pool()` 不再判空（open 成功后终身非空，与 `m_pOwner` 不判空同一道理）。**M6**：删除 `PluginCamera::m_handler` 成员（只存不读，AcquisitionWorker 持独立副本），`startGrab`/`stopGrab` 对应清理。**M8**：`WorkerHost::start()` 失败分支不可达，按裁定不动。新增回归用例 2「停止取流后再次取流，第二会话照常出帧」验证加固①（闩锁复位后新回调线程可重新登记）在两次完整 start/stop 循环下仍成立。用例数 144→146，1545 项断言全过，零警告（全量重编覆盖所有受影响文件），连跑 5 遍全绿稳定
- **关联功能**: S2-a 相机链路 Task 5 评审修复（控制端裁定 1 Critical / 2 Important / 若干 minor，均已修复）

### 22:53 - T1 实施计划 + 设计三处修正
- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`（新增）, `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`
- **修改类型**: 新增/修改
- **修改内容**: 写 T1 实施计划，八个任务 62 个步骤约 1690 行，每任务一个完整 TDD 循环（写失败用例 → 确认失败 → 实现 → 确认通过 → 全量回归 → DEVLOG → 提交）。共用写法抽成 C1–C9 一次写全（目录与 CMake、Plugin.cpp、三个匿名命名空间辅助函数、三形状 ROI 归一、Params/Tool/run 骨架、测试骨架、收尾五步），七个任务不再重复样板。写计划期间读代码推翻了设计文档的三处假设，已回改 spec：① **找圆已经是 metrology 圆拟合**（`AddMetrologyObjectCircleMeasure`，输出 row/col/radius/diameter），故「几何拟合」缩为**拟合直线** `quartz_tool_fitline`，圆不重做，ROI 只剩 rect2 一种形状不需要多形状切换；② metrology 模型要**缓存**（按图幅重建 + 每轮 `ClearMetrologyObject("all")`），照抄找圆已验收写法，原稿「每次 run() 重建」是更差的方案；③ ResultTable 的键分隔符是**点号** `节点.字段`（`TestFindCircle.cpp:43` 实测），原稿写成斜杠。计划里立了三条硬约束：HALCON C++ 签名必须先读头文件确认再写（仓库已记 4 处绑定偏差，并点名 `add_metrology_object_line_measure` 的两个 length 与卡尺 `HMeasure` 语义相反、写反了在合成图上「看起来还能出结果」）；测试计数分文件断言、全量只断言 `failed=0`（S2-a 并行推高全局用例数，两条线都断言 total 必然互判错，到收尾任务才合账）；`git add` 只列具体路径禁止通配（陷阱 12）。读码与 OCR 用 HALCON 自带示例图 `code12801.png`/`ecc200_cpu_001.png`/`dot_print_01.png`，经 `abi::expandEnv` 解 `${HALCONEXAMPLES}`，图缺失响亮失败不静默跳过，且要求跑通后把实测码文钉成精确断言
- **关联功能**: T1 工具库补齐（与 S2-a 相机链路并行，零文件重叠）

### 22:26 - T1 工具库补齐设计（基恩士 VS 对标）
- **修改文件**: `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`（新增）
- **修改类型**: 新增
- **修改内容**: 抓取基恩士中国 B 站账号（mid=3546585923324529）全部 152 条投稿并聚类，发现 48 条（约三分之一）集中在「VS 视觉软件本身怎么用」，重点是工具库、调参闭环、换型、统计四件工程化的事。对标拆出 T1 工具库补齐 / T2 调参闭环 / T3 产线运维 / T4 AI 闭环四个子项，本次只深挖 T1。核对现状：Quartz 实际只有 5 个算子（图像源、形状匹配、卡尺、找圆、判定），`05像素转物理`/`07PLC读`/`08PLC写`/`09存图` 是空占位目录未进父 CMakeLists；「位置补正」已是 ABI 内建机制（`ToolContext::hoBase` + `FlowEngine.cpp:74` 注入），不必补工具。读 `ParamSpec.h` 得到决定设计形状的硬约束：无数组/可重复参数，故 `HMetrologyModel` 的多对象量测模型在当前 ABI 下表达不出来 → 定为「一工具一 ROI 一几何元素」，多元素靠 DAG 串接，T1 全程不扩 ABI（这是与 S2-a 并行的前提）。定稿七个算子 DLL：斑点、浓淡检测、几何拟合、几何运算、一维码、二维码、OCR，并规定七条共同不变量（ROI 经 `hoBase` 变换、出图预检按业务 NG 而非 Failed、HALCON 异常转 `Failed`、进 `run()` 先置默认输出等）。几何运算按 `kind` 读约定字段名（点 `row/col`、圆 `+radius`、线 `row1/col1/row2/col2`），与既有找圆/形状匹配的字段命名天然一致，零改动即可接线。HALCON 侧可行性已实测：`HBarCode`、`HDataCode2D`、`HMetrologyModel`、`HOCRMlp`/`HOCRCnn` 及 Document/DotPrint/Industrial/OCRA/OCRB/Pharma/SEMI/Universal 预训练字体齐备，无需第三方依赖。测试策略解决并行计数冲突：每任务只断言自己文件的用例数（`-SourceFilter`），全量只断言 `failed=0` 不断言 total，全局总数收尾时对账一次
- **关联功能**: T1 工具库补齐（与 S2-a 相机链路并行，零文件重叠）

### 21:50 - 采集线程 AcquisitionWorker + Task 4 评审七条加固
- **修改文件**: `src/03相机/AcquisitionWorker.h`（新增）, `src/03相机/AcquisitionWorker.cpp`（新增）, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/CameraAbi.h`, `src/tests/TestAcquisitionWorker.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: S2-a Task 5——新增 `AcquisitionWorker : foundation::WorkerBase`（独立 .h/.cpp，非 `PluginCamera` 私有嵌套类：只用 `popRaw`/`pool()` 两个公开接口，不必 friend），形状抄 `SimCamera::SimWorker`：`onStarted()` 里 new 1ms `Qt::PreciseTimer`，定时器回调先 `beat()` 再 `while (m_pOwner->popRaw(&raw))` 一次性排空——handler 非空交给它（块所有权转移），为空则直接 `pool()->release()` 归还，不能只 pop 不还。`PluginCamera::startGrab`：新增 `m_bGrabbing` 的 CAS 守卫（Task 4 没有——Task 5 起了真消费者线程后，重复 startGrab 会起两个 AcquisitionWorker 同时 popRaw，双消费者会撞坏 SpscRingQueue 单消费者假设、同一块被双重归还，属于自查补充）→ 存 handler → **handler 非空才**建 `WorkerHost(AcquisitionWorker, 2000ms)` 并 `start()` → 最后才 `vtable->startGrab`（顺序反了帧会白丢在 SPSC 里没人取）；`vtable->startGrab` 失败时新增回滚——若已起了采集线程必须停掉，否则 `m_bGrabbing` 退回 false 后没人能再 stop 它。`stopGrab`：`vtable->stopGrab`（断源，join 厂商线程）→ 锁内挪出 `m_pHost`、锁外 `stop(3000)`（Terminated 记 `QZ_LOGE` 仍继续）→ 排空 SPSC 归还残留块 → 复位 `m_bCbThreadReady` 闩锁并 `unregisterWorker`。`close()` 代码不变（排空/注销降级为兜底，stopGrab 已经做过一遍）。并入 Task 4 评审七条加固：①`stopGrab` 复位一次性闩锁+看门狗注销（不然 `startGrab→stopGrab→startGrab` 不经 close 时第二条厂商回调线程永远装不上 CrashGuard）②`CameraAbi.h`/`PluginCamera.h` 写明宿主 SPSC 单生产者约束，`softTrigger` 线程契约收窄为「控制线程或单一工位线程，不得与 TriggerMode 切换并发」③`ICamera::pool()` 注释改「从未成功 open 过返回空指针；close 之后仍非空」④`onFrame` 看门狗名缓存进构造函数算好的 `m_strWatchdogName` 成员，不再每帧拼 QString⑤`stopGrab` 也排空 SPSC（不留到 close）⑥`PluginCamera` 显式删除拷贝构造/赋值（`m_hostApi.pUser=this`，拷贝即悬垂）⑦`popRaw` 头文件注释写明单消费者约束（采集线程运行期间独占，控制线程只在两条线程都 join 后才可调）。TDD：`TestAcquisitionWorker.cpp` 三条用例照 brief（`foundation::BlockPoolStats` 同 Task 4 手法补 `quartz::` 限定），构建通过但 2/3 用例运行期 RED（handler 从未被调用，`nSeen` 停在 0）；实现后 GREEN，用例数 141→144，1535 项断言全过，零警告（全量重编含所有受影响文件），连跑 5 遍全绿稳定
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 5/8；七条加固对应 Task 4 评审 Ruling 9 的 I1/I2/M1/M2/M4/M5/M8）

### 21:02 - PluginCamera 骨架：池、宿主回调与 SPSC
- **修改文件**: `src/03相机/ICamera.h`, `src/03相机/SimCamera.h`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/tests/TestPluginCamera.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 4——`ICamera` 加纯虚 `pool()`（未 open 返回空指针，装配层日后按接口取池保活，不必向下转型），`SimCamera::pool()` 补 `override`。新增 `PluginCamera : ICamera`：一个包装类服务所有品牌插件相机，持有 vtable、插件实例句柄、块池、`QuartzCameraHostApi`，厂商回调线程里只做「反查块→组 RawFrame→推 SPSC」，不构 HImage（留给 Task 5 的采集线程，避开 HALCON 全局锁）。`open()` 五步顺序按硬约束实现：①填 `m_hostApi` ②`vtable->open`（失败原样交出 `pErr`、不建池）③先按 `spec.mapFeatures` 逐条下发（单条失败只 Warn）④再问 `payloadSize()` 与「直接问插件的当前 Width×Height」取大者⑤建池（首次 `make_shared`+`init`+`BlockPoolRegistry::add`，复用时校验够大，不够拒绝并报两个尺寸提示重建对象——同 S1-a 终审 C2）；③在④前的理由写进注释（features 可能改 Width/Height，先建池后改分辨率会让每帧静默撞「块不够大」被丢，现象是「相机在跑但一帧不上屏」）。自查补一处：④/⑤在②成功之后失败时，原实现会漏调 `pVt->close` 回滚插件侧的打开状态，导致 `isConnected()`（直接转发插件）与 `m_bOpen`（我方状态）互相矛盾、重试 `open()` 会对已开句柄二次 open（真 SDK 未定义），补齐三处 `pVt->close` 回滚。`onFrame` 用 `std::atomic<bool>` CAS 保证首帧才装 `CrashGuard::installForCurrentThread()` 并 `Watchdog::registerWorker("cam:"+名字, 周期)`，此后每帧 `beat`（SDK 回调线程不是 WorkerHost 线程，MSVC 的 `set_terminate` 按线程生效，不装则逃逸异常直接 `__fastfail`）；`push` 失败必须先归还块再计 `nSpscDropped`，否则块永久漏在外面。`close()`：`stopGrab()`→`vtable->close`→排空 SPSC 归还残留块→注销看门狗，幂等（可重复调用，析构会再调一次）。SPSC 容量 `max(16, 2×nPoolBlocks)`。看门狗周期 `dExpectedFps>0 ? max(200,3000/fps) : 2000` 毫秒（S2-b 再调）。TDD：先加 6 条用例到 `TestPluginCamera.cpp`（内含一处 brief 原文的命名空间小问题——`foundation::BlockPoolStats` 在非 `quartz::vision` 命名空间体内不解析，仿 `TestSimCamera.cpp` 既有写法改全限定名 `quartz::foundation::`），接入 `CMakeLists.txt`，构建到 C1083 找不到 `PluginCamera.h`（RED），再实现到全绿（GREEN），用例数 135→141，1524 项断言全过，零警告；3 遍稳定性复跑（含自查修复后再跑 3 遍）全部 141/141 通过
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 4/8）

### 11:50 - 相机段解析 CameraSpec
- **修改文件**: `src/03相机/CameraSpec.h`, `src/03相机/CameraSpec.cpp`, `src/tests/TestCameraSpec.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 3——把方案 `cameras` 段松散的 `QJsonObject` 解析成强类型 `CameraSpec`，供装配层（Task 6）按 `brand` 分发。`brand`/`serial`/`triggerLine` 给了非字符串类型直接拒绝、不静默转换；`poolBlocks` 校验 `[1,64]`（越界或非数值统一用 `toInt(-1)` 哨兵落进同一条边界检查）；`expectedFps` 同理用 `toDouble(-1.0)` 哨兵统一处理非数值与负数；`features` 必须是对象，值按字符串/布尔/数字分别转换（数字用 `QString::number(d,'g',15)` 避免指数写法与多余小数位），嵌套对象/数组点名到 `features.<键>`；S1 模拟相机六键（`folder/fps/loop/startIndex/width/height`）按 `SolutionAssembler::build()`（约 78-84 行）现有读法逐键对齐，键名、缺省值、Qt 内建的宽松类型转换语义都不变，`isSim()` 判据（`strBrand` 空或忽略大小写等于 `Sim`）与 brief 一致。TDD：先加 `TestCameraSpec.cpp` 接入 `src/tests/CMakeLists.txt`，构建到 C1083 找不到 `CameraSpec.h`（RED），再实现头文件/`.cpp`、接入 `src/01视觉内核/CMakeLists.txt` 的 `quartz_vision` 源列表，到全绿（GREEN），用例数 130→135，1491 项断言全过，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3 D-S2-4，Task 3/8）

### 11:38 - 相机插件宿主改用宽字符 DLL 目录 API
- **修改文件**: `src/03相机/CameraPluginHost.cpp`
- **修改类型**: 修改
- **修改内容**: T2 评审指出计划自带的缺陷：`SetDllDirectoryA(toLocal8Bit())` 按进程 ANSI 代码页转码，路径含代码页外字符会被静默弄坏成另一个目录，之后 LoadLibrary 失败会被误诊成「找不到 DLL」。改为 `SetDllDirectoryW(strDir.utf16())`，QString 内部就是 UTF-16 零转换直通；还原路径同步改 W 版。控制端自改自验：增量重编零警告、130/130
- **关联功能**: S2-a Task 2 评审修复

### 11:17 - 相机插件宿主 CameraPluginHost
- **修改文件**: `src/03相机/CameraPluginHost.h`, `src/03相机/CameraPluginHost.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestCameraPluginHost.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 2——扫目录按文件名排序、同名 `.json` 清单展开 `runtimeDirs`（缺失/损坏按空处理，写 Debug 日志）、`SetDllDirectoryA`→`LoadLibraryW`（还原走 RAII 守卫 `DllDirectoryGuard`，覆盖多条返回路径）、SEH 隔离在无 C++ 对象的独立函数 `loadLibrarySeh`（同 `PluginHost.cpp` 手法，避免 MSVC C2712）、`GetProcAddress` 取两个导出符号、只比主版本号、核 `nStructSize`、按品牌登记进 `m_mapByBrand`；**绝不 FreeLibrary**（加载失败、以及版本/函数表核验不过两种情形都不例外），类注释写明三条线程/生命周期约束（原因是海康 `MV_CC_EnumDevices` 陷阱）。TDD：先加 `TestCameraPluginHost.cpp`（含用 `quartz_abi.dll` 顶替「非插件 DLL」的第 4 例）接入 `src/tests/CMakeLists.txt`，构建到 C1083 找不到 `CameraPluginHost.h`（RED），再实现头文件/`.cpp`、接入 `src/01视觉内核/CMakeLists.txt` 的 `quartz_vision` 源列表，到全绿（GREEN），用例数 126→130，1465 项断言全过，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 2/8）

### 10:48 - 相机 C-ABI、插件宏与假相机插件
- **修改文件**: `src/03相机/CameraAbi.h`, `cmake/QuartzCameraPlugin.cmake`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/03相机/插件/假相机/CMakeLists.txt`, `src/03相机/插件/假相机/quartz_cam_fake.json`, `src/tests/TestCameraAbi.cpp`, `src/tests/CMakeLists.txt`, `CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 1——相机插件的 C 边界：`CameraAbi.h` 四个类型（`QuartzRawFrameC`/`QuartzCameraHostApi`/`QuartzCameraVTable`/`quartzCamCopyStr`）加两个导出符号，只比一个版本号不比字段指纹，与工具插件（`quartz_abi`）的严格 C++ 指纹刻意相反；`quartz_add_camera_plugin` CMake 宏产物落 `plugins/cameras/`、无 lib 前缀、不链 `quartz_abi`（避免把 Qt/HALCON 拖进相机插件）；假相机插件（渐变帧产帧线程 + `FailNext`/`Disconnect`/`Reconnect` 三个测试钩子）与同目录清单 `quartz_cam_fake.json` 验证整条链可编译可加载。TDD：先把 `TestCameraAbi.cpp` 加入测试源列表构建到 C1083 找不到 `CameraAbi.h`（RED），再补齐头文件/宏/插件到全绿（GREEN），用例数 123→126，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3/§11，Task 1/8）

### 10:44 - S2-a 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s2a-camera-chain.md`
- **修改类型**: 新增
- **修改内容**: 八个任务：C-ABI 与假相机插件、插件宿主、相机段解析、PluginCamera 池与 SPSC、采集线程、装配层品牌分发与四种触发下发、海康插件、真机方案与收尾。用例数从 123 走到 148。自检抓到四处并就地修正：① `features` 里可能带 Width/Height/PixelFormat，下发必须排在 `payloadSize` 定池之前，否则池按旧尺寸建好、之后每帧都撞「块不够大」被丢，现象是「相机在跑但一帧不上屏」极难反查；② `HeadlessRunner.cpp:97` 也建一个 SolutionAssembler，不给它相机宿主则真机方案在无头模式必失败，而 Task 8 的验收正要用无头跑真机；③ `--frames` 是既有开关（CommandLine.cpp:23），去掉计划里的含糊兜底；④ 设计 §11 表里的 TestStationConflict 已由 TestSolutionAssembler.cpp:73 覆盖，改为「不新增、只保证不破坏」
- **关联功能**: S2-a 相机链路

### 10:20 - S2 设计定稿：真相机、四种触发、统计与看门狗
- **修改文件**: `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 新增
- **修改内容**: 先用一次性探测程序实测真机拿基线（MV-CU120-10GM，4024x3036 Mono8，单帧 11.65 MB，千兆网 9.17 fps 零丢包，触发源 Software/Line0/Line2/Counter0，TriggerActivation 只在 TriggerMode=On 时可访问），再据实写设计。四条用户决策落文档 §1：硬触发无真实信号故验收降级为「配置生效且无信号不出帧」、软触发超时产 NG 记录并报警、掉线自动重连加界面标红、池 8 块队列 4 帧龄 500ms（同时回填 S1 §16 两条遗留）。设计要点：相机插件走 C-ABI 单版本号（主版本相等即加载，与工具插件的严格指纹相反），一个 `PluginCamera` 包装类服务所有品牌，厂商回调线程只做取块 memcpy 推 SPSC 三件事，`AcquisitionWorker` 才构 HImage（避开 HALCON 全局锁）；新建假相机插件让整条链在无相机的机器上可测；海康五条已知陷阱逐条落地。自检修掉四处歧义（结构体大小判定、帧周期来源、队列增长判据、fps 窗口），并按 S1-a/S1-b 的先例把切片分成 S2-a 相机链路与 S2-b 监视长跑
- **关联功能**: S2 切片（架构文档 §14）

### 09:52 - 补重绘响应与清屏，加工位启停控制
- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/10应用/SolutionAssembler.h`
- **修改类型**: 修改
- **修改内容**: 人工验收三条缺陷——① 残影/「刷不过来」两处根因各修一处：`HalconView` 新增 `paintEvent` 重载并在里面 `redraw()`（`WA_PaintOnScreen` + `paintEngine()==nullptr` 把绘制责任整个交给本类，Qt 不替它补画，原来只有「新记录到达」与 resize 两条路径会重画，遮挡后露出/最小化还原/工位停止后画面就定格），`redraw()` 的有帧分支开头补 `ClearWindow()`（图像 letterbox 摆放，`DispObj` 只盖图像那一块，四周留白带留着上一帧的旧内容，缩放改宽高比时旧边条被留在新露出来的地方——清屏必须在 `applyPart()`/`DispObj` 之前且与它们同处一段缓冲序列内，末尾仍只 flush 一次才不闪），`resizeEvent` 的 else 拆两支（还没来过帧时 `fitToWindow()` 会提前返回一笔不画，补 `redraw()` 走无帧分支涂黑）；② 新增「启动/停止」浮动按钮，`MainWindow` 不持装配器指针，改由 `setRunControl(fnStart, fnStop, fnIsRunning)` 注入三个回调，main.cpp 用 lambda 接到 `assembler.startAll/stopAll/started()`（新增 `SolutionAssembler::started()`），按钮字样与状态栏都按「现问」的运行态刷新，失败弹 `QMessageBox::warning`，停止后**不清视图**（保留最后一帧）；③ 状态栏加「运行中 / 已停止」，与按钮同源。`app.exec()` 之后的 `stopAll()` 保留，复核其幂等（两处 `exchange(false)` 守卫）
- **关联功能**: 运行画面（S1 设计 §6.1/§6.2）；自动化基线 123 保持

### 08:00 - S1-b 计划执行后记回写
- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划追加「执行后记」（提交清单、逐任务评审、计划自身六处缺陷与裁定、终审 C1–C3/I1–I5 与修复结论、未被自动化覆盖的范围）；HANDOFF 删去执行中行
- **关联功能**: S1-b 收尾

### 07:53 - ROI 二次编辑与收尾解冻
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 15 三项——① `onRoiEditRequested` 把「记住工位/节点/键」与自动冻结一并移到 `beginRoiEdit` 之后的 `roiEditing()` 块内（`beginRoiEdit` 首句会同步取消上一次编辑并清空这三个字段，先赋值会被自己清掉，编辑期再点一次「在图上编辑」时「确定」会静默丢框）；② 新增 `m_bRoiAutoFroze` 标志与 `unfreezeAfterRoi()`，`onRoiEdited`/`onRoiEditCancelled` 各调一次，把本流程自动加的冻结还回去并同步按钮态（用户自己先按下的冻结不动），避免 ROI 结束后整块画面连叠加一起冻死；③ sticky 状态栏提示改配单次 `QTimer` 成员自清（新提示 `start()` 重启计时，不叠回调），工位停止发布记录后陈旧提示不再永久挂着
- **关联功能**: 运行画面（S1 设计 §6.1，Ruling 15）

### 07:36 - 切工位自动解除冻结
- **修改文件**: `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 14——`onStationSelected` 开头若视图处于冻结态则 `setFrozen(false)` 并同步取消「冻结」按钮的选中态。终审 C2 的清空 + I3 的「冻结期间 showRecord 直接返回」合在一起会造成陷阱：冻结中切到无缓存记录的工位，画面被清空后永远等不到新底图，而按钮远在右上角，用户不会把两件事联系起来；切工位是「给我看别的」的明确动作，必须压过之前的冻结
- **关联功能**: 运行画面（S1 设计 §6.1，Ruling 14）

### 07:33 - 终审修复波 C：持帧账与人工验收清单
- **修改文件**: `src/07适配层/README.md`, `docs/验收记录-S1b.md`
- **修改类型**: 修改
- **修改内容**: 终审 I2 与清单补强——① 持帧表把界面侧的 1 行拆成 `MainWindow::m_mapLatest`（工位数 × 1）与 `HalconView::m_pFrame`（1，冻结期间钉住）两行，注明多数时刻窗口缓存与节流器指向同一块、只在 flush 间隙才是两块，并补一段池块余量核对（缺省方案 12/13 够用；一台相机喂多个工位时公式本身就不够，按裁定不改公式只记录）；② 验收记录重写人工验收清单（新增第 0 步浮层可见性、第 9~15 步双工位切换/两把卡尺 ROI/冻结盯 3 秒/焦点穿越脏标记/拖手柄闪烁/窗口缩放/`--solution` 存回原文件，第 3 条去掉不可能出现的钳制提示、第 6 条按弹框行为改写、第 7 条加 `%TEMP%` 核对），新增「终审（opus）与修复波」一节列 C1–C3/I1–I5 与提交号，遗留 Minor 补终审分诊表与新记 M1–M13，自动化基线改 123；③ 顺手清掉 `%TEMP%` 里 6 个陈旧 `quartz_*` 构建日志（终审 M10）
- **关联功能**: S1-b 终审修复波收尾（文档）

### 07:24 - 终审修复波 B：交互正确性
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/PropertyDrawer.cpp`, `src/09界面/运行画面/PropertyModel.h`, `src/09界面/运行画面/PropertyModel.cpp`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: 终审 I1/I3/I4/I5——① I1 训练结果改弹框反馈（成功 `QMessageBox::information` 点名参考图绝对路径并说明建模在下一轮由工位线程执行，失败仍弹 warning），状态栏那句改挂 `showStickyHint` 才活得过下一次 `updateStatusBar`；② I3 `showRecord` 冻结期间直接返回，底图与显示包一起冻住，叠加图元不再跟新帧跑到零件外面（计数与检查项表由 MainWindow 另走一路照常刷新）；③ I4 `endRoiEdit(true)` 换算出空 ROI 时当取消处理（发 `roiEditCancelled` + 一条带形状名的 Warn），不把空表提交进方案；④ I5 提交前先比值，无变化不走内核、不置脏——比较规则 `sameAsRowValue` 放进 `PropertyModel`（纯逻辑，新增一条 doctest 用例钉住七种 ParamType 的归一化比较），抽屉 `commitFromEditor` 调它
- **关联功能**: 运行画面（S1 设计 §6.1–6.4，终审 I1/I3/I4/I5）；自动化基线 122 → 123

### 07:15 - 终审修复波 A：数据安全与选中一致性
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 C1/C2/C3——① C1 关窗自动存改存回方案实际加载的那个文件（`MainWindow` 新增构造参数 `strSolutionPath`，main.cpp 传它自己算的加载路径；空串=内建缺省方案仍存 `defaultPath()`），原实现无条件写 `defaultPath()` 会同时丢掉 `--solution` 方案的改动并覆盖 `default.json`；② C2 `onStationSelected` 补 else 分支，缓存未命中时调新增的 `HalconView::clear()`（清帧/显示包/图幅/可视矩形并涂黑窗口）+ `CheckItemPanel::setItems({})`，不再让新工位显示上一个工位的图与检查项；③ C3 记住 ROI 编辑发起时的工位/节点/键，`onRoiEdited` 按记住的目标提交（必要时先把抽屉指回该节点，仍走 applyRoi 单一通路），并新增 `RailBar::setSelectionLocked` 在编辑期间拒绝窄栏切换（原地退回选中行 + `selectionRefused` 信号 + 状态栏可持续提示 `showStickyHint`）
- **关联功能**: 运行画面（S1 设计 §6.1–6.5，终审 C1/C2/C3）

### 06:47 - S1-b 收尾：验收记录与文档同步
- **修改文件**: `docs/验收记录-S1b.md`, `README.md`, `HANDOFF.md`, `src/09界面/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-b 验收记录（122 项、人工验收 8 条、遗留 minor 与控制端裁定）；README 状态改 S1 完成、RESULT 行改 122、目录导览补运行画面组件、切片表 S1-b 标完成；HANDOFF 删去进行中行并重定向下次步骤；src/09界面/README.md 补运行画面组件表；DEVLOG 本条目
- **关联功能**: S1-b 收尾（文档）

### 06:37 - 重选工位回填节点颜色
- **修改文件**: `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 Ruling 12 评审修复——`onStationSelected` 播种全灰链条后，若该工位有 `m_mapLatest` 缓存记录，追加一次 `RailBar::setNodes` 用缓存的 `pDisplay->nodes` 回填真实颜色（合并语义只覆盖已知节点，其余仍灰）；此前重选一个回放已放完、不会再来 `onFlushed` 的工位会一直显示假的全灰窄栏
- **关联功能**: 运行画面（S1 设计 §6.1，Task 6 评审 Minor①）

### 06:20 - ROI确定取消+窄栏显式播种
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 Ruling 11 预评审修复——① ROI 编辑加专职「确定/取消」浮动按钮（贴图像底部居中，仅编辑期间可见），分别调 endRoiEdit(true/false)，「属性 ☰」恢复单一开合抽屉职责；② RailBar 新增显式 setNodeNames(station, names) 播种入口替换 setNodes 两次调用的取巧写法，「未跑」灰色文字/配色抽成 paintUnrun 私有辅助函数供两条路径共用
- **关联功能**: 运行画面（S1 设计 §6.1，Task 6 pre-review fix）

### 05:58 - S1-b Task 6：运行画面装配与训练链
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: B2 布局装配（窄栏/图像/悬浮抽屉/底部检查项/状态栏）、工位与节点选中联动（叠加过滤 + 属性表换节点 + 检查项过滤）、ROI 在图上编辑前自动冻结、训练链（当前帧存参考图 → refImage + trainRequest 两次提交）、关窗自动存方案、窗口改持 Solution& 与 ToolRegistry&
- **关联功能**: 运行画面（S1 设计 §6.1–6.5）

### 05:22 - 窄栏节点行改合并更新
- **修改文件**: `src/09界面/运行画面/RailBar.cpp`
- **修改类型**: 修改
- **修改内容**: `RailBar::setNodes` 由整批清空重建改为合并更新——本轮报告里缺席的节点保留原位置并置灰「未跑」，不再因中止/超时的报告变短；新节点追加到末尾，已有节点相对顺序不变（Ruling 10 预评审修复）
- **关联功能**: 运行画面（S1 设计 §6.1，Task 5 预评审修复）

### 05:09 - S1-b Task 5：工位节点栏与检查项面板
- **修改文件**: `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/CheckItemPanel.h`, `src/09界面/运行画面/CheckItemPanel.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 左侧窄栏（工位/节点两段圆点，颜色取 bOk 而非只看 status，选中发信号）；底部检查项表（七列、限值不限显示破折号、不合格整行标红、按节点过滤、行数不变时只改文本）
- **关联功能**: 运行画面（S1 设计 §6.1）

### 04:24 - S1-b Task 4：属性抽屉
- **修改文件**: `src/09界面/运行画面/PropertyDrawer.h`, `src/09界面/运行画面/PropertyDrawer.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 右侧悬浮抽屉：按「层›分组」建树、只展开现场层、六种 ParamType 各自的编辑器（含 Roi 摘要 + 在图上编辑、Button 发信号）、编辑完成才提交、修正回显与拒绝原因、依赖键变化重建
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）

### 03:51 - S1-b Task 3：属性表模型
- **修改文件**: `src/09界面/运行画面/PropertyModel.h`, `src/09界面/运行画面/PropertyModel.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 参数规格 + 节点当前值 → 行模型（层/分组/编辑器类型/范围/枚举/Roi 形状），依赖键可见性（依赖键不存在时显示），提交唯一走 Solution::setParam 并回读生效值；两个用例
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）

### 03:46 - resize 补异常防护
- **修改文件**: `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: Task 2 质量复核修复波（spec ✅，quality 一项 Important + 两项 Minor）。①`resizeEvent` 里 `SetWindowExtents` 是全文件唯一没包 try/catch 的裸 HALCON 调用——控件 resize/reparent/销毁前后正是原生句柄最容易失效的时机，异常穿过 Qt 事件循环会直接崩进程，现按文件里既有的 `catch (HalconCpp::HException&)` 写法把它与它喂给的 `SetPart`/`redraw` 分支一起包住，只记一条 Warn 不重新抛出；②`fitToWindow()` 原来只判图幅（`m_nImgW/H`）为 0，没判控件自身 `width()/height()` 为 0——控件还没铺开时若恰好收到首帧，会把 `m_bPartValid` 错误置真且套用全零矩形，补上控件尺寸这半句判断，仍在同一处提前返回；③`drawOverlays()` 原来在四种图元的有效性判断之前就统一 `SetColor`，跳过的图元（点数不够的 Polyline/Rect）白白设一次色，改成 `SetColor` 挪到每个分支各自的有效性判断之后
- **关联功能**: 运行画面（S1 设计 §6.1，Task 2 质量复核修复波）

### 03:26 - S1-b Task 2：HALCON 图像视图
- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 原生子窗口（WA_PaintOnScreen/WA_NativeWindow）承载 HWindow（`SetWindowParam("flush","false")` 关自动刷新防闪）、显示帧与按节点过滤的叠加图元（Polyline/Rect 用 DispPolygon 转置行列并手动闭合、Circle 用 DispCircle、Text 锚点取自 `pts[0]` 而非 dRow/dCol——Overlay.h 注释核实）、以鼠标为锚缩放/拖拽平移/双击适配、冻结只停换图不停叠加、drawing object 非阻塞画 ROI 并按形状取 HALCON 参数名（rect1: row1/column1/row2/column2；rect2: row/column/phi/length1/length2；circle: row/column/radius，本机 get_drawing_object_params 参考文档 + `.tmp_test/` 一次性探针编译运行三形状全部往返核对一致后已删除）回传按 ViewGeometry 形状约定组好的 JSON。实现期发现头文件原定的单一 `m_ptDragFrom` 字段与 `panRect` 的相对位移语义冲突——mouseMoveEvent 必须逐帧更新它才能正确增量平移，但这样 mouseReleaseEvent 再拿它判"点击 vs 拖拽"必然误判（松手前最后一帧位置天然紧贴松手点，长距离拖拽收尾也会被判成点击、误发 `viewClicked()` 收起属性抽屉），加一个新私有字段 `m_ptPressPos` 钉住按下点专供点击判定，`m_ptDragFrom` 专供逐帧增量，两者分工在头文件与实现里都写明原因
- **关联功能**: 运行画面（S1 设计 §6.1）

### 02:41 - S1-b Task 1：视图几何与 ROI 换算
- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestViewGeometry.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetPart 矩形的适配/以鼠标为锚缩放（带上下限）/平移（带兜底）、屏幕到图像坐标、语义色到 HALCON 颜色名、ROI JSON 与 drawing object 参数互转（缺键报错不静默补 0）；两个用例。TDD 红灯阶段实测暴露方案参考代码本身两处 bug 并已修正：① `panRect` 远距离平移的兜底夹的是矩形中心，原夹取范围（中心 ±1 倍图幅）过松，能把视图整体推到图像外面去，改为把中心直接夹在图像 `[0,nImgW]x[0,nImgH]` 内；② `roiToDrawingParams` 原来遇到第一个缺键就报错返回，测试用例里 circle 同时缺 col 与 radius 两个键，只报第一个（col）过不了断言，改成先收集全部缺键再一次性报出，对手写坏的 ROI 更有用。另有测试文件自身两处期望值把 pillarbox/letterbox 的留白方向写反了（fitRect 两个子用例：视图比图像更扁时应是行不留白、列留白，即两侧留黑边，如 4:3 片子放进 16:9 银幕；原断言写反成行留白），已按物理定义订正断言与其内联注释，未改动实现（实现本身是对的）；其余测试逐字照抄方案未改动
- **关联功能**: 运行画面（S1 设计 §6.1）

### 02:35 - S1-b 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md`
- **修改类型**: 新增
- **修改内容**: S1-b 运行画面计划七个任务（视图几何与 ROI 换算、HalconView、属性表模型、属性抽屉、窄栏与检查项面板、MainWindow 装配与训练链、收尾），逻辑与外壳分离：纯函数与模型类写自动化用例（118 → 122），QWidget 外壳靠零警告构建 + 全量绿 + 带超时的界面冒烟把关
- **关联功能**: S1-b 计划

### 01:40 - S1-a 计划执行后记回写
- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md`, `docs/验收记录-S1a.md`
- **修改类型**: 修改
- **修改内容**: 计划正文同步修复波中可逐字对应的 7 处改动并追加「执行后记」（提交清单、计划自身四处缺陷与裁定、终审 C1/C2/I1–I5 与修复结论）；验收记录补一条定向复审的次级观察（重训失败时 ConfigError 文案不准）
- **关联功能**: S1-a 收尾

### 01:17 - S1-a 终审修复波记录与状态同步
- **修改文件**: `docs/验收记录-S1a.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: 验收记录新增「终审（opus）与修复波」一节（C1/C2/I1–I5 逐条处置 + 提交号），修正验收表第 3/4/5/7/8/9 行的判定措辞（原判提前/错误的原因逐条写明，第 7 行即终审 I5 点名的那条），基线更新为 RESULT total=118，遗留 Minor 补终审分诊后的最终状态表（T3-①④、T5-① 已修；T3-②③⑤、T5-③、T7、T8-①② 延后并写明理由），记录 Ruling 9（卡尺边坐标置 NaN）经终审核实前提不成立已**撤回**，无头实测数据换成修复波后的重测并补 node 行 `notOk=` 的口径提醒；新增「S1-b 必须知道」八条（叠加坐标约定、ROI 编辑器的 base 设计洞、显示包内容含新增 `NodeBrief::bOk`、持帧账与池公式、桥在途上限的界面契约、节流器取数接口缺口、`RecordView` 缺三个标量、形状匹配参考原点契约）；spec §5.2 同步 `NodeBrief::bOk` 与工位结果新口径；`MainWindow::refreshRow` 尾注改写现状（节流器已落地，原注释是误导性的，Task 5 遗留 ①）
- **关联功能**: S1-a 终审修复波收尾

### 01:10 - 终审 I1–I4：工位判定、卡尺出界、节点判定位、池公式与桥在途上限
- **修改文件**: `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/StationRunner.cpp`, `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/07适配层/RecordView.h`, `src/07适配层/README.md`, `src/tests/TestStationRunner.cpp`, `src/tests/TestCaliper.cpp`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: I1 工位结果改 `!bAborted && bAll && (有判定 ? 判定ok : true)`——有判定节点时不再把故障维度整个丢掉（判定只看得见它跑那一刻表里的 ok，排在它后面的故障节点原来一律隐形，真故障能被报成合格）；I2 卡尺量测框加出图预检（四角包围盒与图无交集、或中心出图），命中即 `value=NaN`、`ok=false`、状态 Ok 并照常画框，不再撞 HALCON #3022 被记成 Failed（找圆已核：圆心出图时 metrology 返回空 → NaN，行为本就正确，不改）；I3 `NodeBrief` 加 `bOk`，`runOne` 把已算出的节点判定位一并存进显示包（S1-b RailBar 分「NG」与「合格」）；I4 池块公式回到 spec §5.1「(方案显式 poolBlocks，否则 队列容量×2+4) + 消费该相机的工位数」，`SignalBridge` 加原子在途计数与 `kMaxInFlight=4` 上限——超限的记录只丢 `pFrame`、计数与显示包照发，桥不再是无界持帧方；持帧账与「bHasFrame 真也可能 pFrame 空」的界面契约写进 07适配层 README 与 RecordView 注释；三条回归用例（RED 均已实证）
- **关联功能**: 视觉内核 / 检测工具 / 适配层 / 装配（S1 设计 §5.1–§5.3，终审 I1–I4 / Ruling 13、15）

### 01:05 - 终审 C2：回放换图幅的池守卫与 Folder 特征用例
- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: `open()` 在 `init` 之前加池块守卫——池已 init 且块小于新图幅所需字节时直接失败并同时点名块大小与新图幅（原来直接跳过 init，随后 `produceFromFolder` 会往旧尺寸块里 memcpy 新图幅，是堆越界写）；`produceFromFolder` 的 memcpy 前再查一次块容量作为第二道防线（归还块 + 一条 Warn + 本轮不出帧）；类注释写明「一个相机对象只服务一种图幅，换图幅要重建对象」（Ruling 5 补充）；删除未用的 `#include <QFileInfo>`（Task 3 遗留 ①）；新增 Folder 特征用例（换同图幅目录生效、坏路径拒绝并报路径、换大图幅被守卫拦下，Task 3 遗留 ④）
- **关联功能**: 相机 / SimCamera 文件夹回放（S1 设计 §4.1，终审 C2 / Ruling 14）

### 00:52 - 终审 C1：形状匹配基准原点随模型走
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.h`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: `modelInputsDiffer` 拆成 `modelSourceDiffers`（refImage/modelFile/trainRequest）与 `modelBuildInputsDiffer`（modelRoi 四角/numLevels/contrast）；建模输入变了绝不 `loadModel` 旧 .shm——有参考图当场重训，无参考图作废模型并让 `run()` 报 ConfigError 点名「模型区域已改」；新增 `m_dRefRow/m_dRefCol` 参考原点快照，`train()` 取真正建模用的 ROI、`loadModel()` 取当前 ROI（.shm 与 modelRoi 同行同止的契约写进注释），`run()` 的 base 只用快照；新增回归用例（RED 实证：旧实现列方向静默偏移 5 px）
- **关联功能**: 检测工具 / 形状匹配（S1 设计 §3.2，终审 C1 / Ruling 13）

### 00:09 - S1-a 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S1a.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/07适配层/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-a 验收记录（114 项全绿、干净重编零警告、一项人工、无头实测数据）；设计文档 §1 决策 1 与 §7.2 人工验收 2 改 brake_disk 实际构成（11 张 bike_*、9 张 part_* 跳过）；README 状态、RESULT 行、缺省方案说明、切片表 S1 拆 S1-a/S1-b；HANDOFF 指向 S1-b 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S1-a 收尾

### 00:00 - S1-a Task 9 复审修复：找圆参数回到计划值
- **修改文件**: `recipes/default.json`
- **修改类型**: 修改
- **修改内容**: 复审发现找圆节点 `measureLength1`（15）、`numMeasures`（60）偏离任务说明的计划值（20/40）且报告未披露；核查系初次写探针程序时的未经论证取值，非实测驱动的调参决策，判定为遗留疏漏。回退到计划值 20/40，重新构建并跑通无头端到端（`pass=20`）与全量测试（114/114）确认不受影响，故保留回退值
- **关联功能**: 方案与装配（S1 设计 §3.4，Task 9 复审 fix round 1）

## [2026-09-03]

### 23:39 - S1-a Task 9：方案相机段与缺省方案端到端
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CMakeLists.txt`, `recipes/default.json`, `.gitignore`, `README.md`, `src/tests/TestSolution.cpp`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 cameras 段（相机名 → 回放目录/帧率/循环等）；装配器按方案配 SimCamera，目录不存在退回合成图；缺省方案 brake_disk 五算子链入库并随构建拷到 recipes/；无头 brake_disk 端到端用例（HALCONEXAMPLES 缺失跳过）；README pass= 说明
- **关联功能**: 方案与装配（S1 设计 §3.6、§4.1、§7.1）

### 22:40 - S1-a Task 8：卡尺与找圆算子
- **修改文件**: `src/06检测工具/03卡尺/*`, `src/06检测工具/04找圆/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestCaliper.cpp`, `src/tests/TestFindCircle.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 卡尺 DLL（rect2 ROI 随基准系、measure_pairs 首/末/最宽、限值、边线叠加、量不到 NaN 不通过）；找圆 DLL（metrology 圆量测、模型缓存、圆心随基准系、拟合圆与量测点叠加）；两个用例
- **关联功能**: 检测工具（S1 设计 §3.3、§3.4）

### 21:35 - S1-a Task 7：形状匹配算子
- **修改文件**: `src/06检测工具/02形状匹配/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 形状匹配 DLL：参数三层分组、ROI rect1、参考图 + 训练计数建模并写 .shm、无 .shm 时训练、位姿/分数/found、base 基准系、模型轮廓叠加抽稀；两个用例（合成零件平移旋转、持久化、无模型 ConfigError、坏路径不崩）
- **关联功能**: 检测工具（S1 设计 §3.2）

### 21:05 - S1-a Task 6：图像源与判定算子
- **修改文件**: `src/06检测工具/01图像源/*`, `src/06检测工具/06判定/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestImageSource.cpp`, `src/tests/TestJudge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 图像源 DLL（帧 → image/width/height，转灰度可选，无帧 BadInput）；判定 DLL（useNodes AND + 四槽规则差/比、限值哨兵、缺字段 NaN 不通过，items 只含规则项）；三个用例
- **关联功能**: 检测工具（S1 设计 §3.1、§3.5）

### 20:25 - S1-a Task 5：桥传整条记录与节流器
- **修改文件**: `src/07适配层/RecordView.h`, `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/07适配层/DisplayThrottle.h`, `src/07适配层/DisplayThrottle.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`, `src/tests/TestDisplayThrottle.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: RecordView（标量 + 帧与显示包指针）经桥 queued 到主线程；DisplayThrottle 每工位留最新一条、计数累加、100 ms 刷一次；工位行改吃节流器输出，「通过」改为判定口径；两个用例
- **关联功能**: 适配层与界面（S1 设计 §5.3）

### 20:04 - S1-a Task 4：记录持帧与显示包
- **修改文件**: `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestStationRunner.cpp`, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: RunRecord 带帧（pFrame）、工位结果（bOk）与显示包（节点状态/检查项/叠加）；runOne 按拓扑序打包，判定节点优先否则 AND；StationStats.nPass 与无头 pass=；相机池按工位数加块；模板算子写 ok/items/overlay 作范例；测试 Collector 存前放帧
- **关联功能**: 视觉内核（S1 设计 §5.1–5.2）

### 19:33 - S1-a Task 3：SimCamera 文件夹回放
- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameBuilder.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: strFolder/bLoop/nStartIndex 与 Folder/Loop/StartIndex 特征；open 扫目录自然序、第一张定图幅；产帧线程逐张 read_image → 灰度 → 池块，尺寸不符跳过只警告一次，不循环放完只停产帧；RawFrame.nPartNo 单调递增进 Frame；一个用例
- **关联功能**: 相机（S1 设计 §4.1）

### 19:05 - S1-a Task 2：节拍预算与日志节流
- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/abi/RunContext.h`, `src/01视觉内核/abi/ToolContext.h`, `src/01视觉内核/LogThrottle.h`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestFlowEngine.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: StationDef.budgetMs（JSON 可选，缺省 0）→ runOne 填 nDeadlineUs，模板算子睡眠循环查 deadlinePassed 返回 Timeout；LogThrottle 让 FlowEngine 对非 Ok 节点同键同状态 5 s 只记一条并在恢复时记一条；两个用例
- **关联功能**: 视觉内核（S1 设计 §4.2）

### 18:46 - S1-a Task 1：abi 检查项/叠加/路径助手
- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/abi/Overlay.h`, `src/01视觉内核/abi/PathExpand.h`, `src/01视觉内核/abi/ParamSpec.h`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 结果表键名常量、CheckItem/OverlayItem 及其 QVariantMap 往返、${ENV} 展开与相对 recipes 路径解析；Roi 形状约定写进 ParamSpec.h 注释；两个用例；abi 保持 v2
- **关联功能**: 视觉内核 abi（S1 设计 §2）

### 18:35 - S1-a 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-a 计划十个任务（abi 助手、节拍预算与日志节流、SimCamera 文件夹回放、记录持帧与显示包、桥与节流器、图像源/判定、形状匹配、卡尺/找圆、方案相机段与 brake_disk 缺省方案端到端、收尾），测试 99 → 114；设计文档两处 ImageView 改 HalconView
- **关联功能**: S1-a 计划
### 18:20 - S1 显示改为 HALCON 窗口
- **修改文件**: `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`
- **修改类型**: 修改
- **修改内容**: 同机基准（640×512：一次拷贝+QGraphicsView 0.93 ms vs HWindow 1.6 ms；5 MP：2.5 ms vs 1.3 ms）后用户选 HWindow：记录持帧（RunRecord.pFrame）、DisplayPack 只含图元/检查项/节点状态、HalconView 承载 HWindow、ROI 用 drawing object、去掉 ImageConvert 与快照接口；架构文档 §3 图与 §5.1、§12 目录相应修订
- **关联功能**: S1 设计

### 17:35 - S1 设计文档
- **修改文件**: `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`
- **修改类型**: 新增
- **修改内容**: S1 设计：结果表键名表与检查项/叠加模型（abi 保持 v2，header-only 助手）、五个算子 DLL 参数与输出、SimCamera 文件夹回放与内核小补（budgetMs、日志节流）、DisplayPack/RunRecord/SignalBridge/DisplayThrottle、运行画面 B2 与属性表/ROI 编辑器、测试与人工验收、切分 S1-a/S1-b；记录本次用户六项决策
- **关联功能**: S1 设计

### 15:53 - HANDOFF 删去收尾进行中行
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: S0-b3 收尾已完成（执行后记与裁定已回写、工作区删除），删去第 3 节的进行中行并更新保存时间
- **关联功能**: S0-b3 收尾

### 15:50 - S0-b3 计划执行后记回写
- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s0b3-flow-station-solution-headless.md`, `docs/验收记录-S0b3.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划正文同步执行期裁定 6–15 与终审修复波的代码改动（能逐字对应的 hunk），追加「执行后记」（提交清单、计划缺陷、终审与定向复审结论）；验收记录补裁定 17–22；HANDOFF 删去收尾进行中行
- **关联功能**: S0-b3 收尾

### 15:45 - 复审残留：声明顺序与守卫
- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/tests/TestSolution.cpp`
- **修改类型**: 修改
- **修改内容**: 定向复审残留四条——① I4 引入的生命周期倒置：`bindSolution` 把裸捕获装配器 this 的回调存进 `Solution`，装配器必须比方案后死，故把 `SolutionAssembler` 的声明提到 `Solution` 之前（界面：桥 → 装配器 → 方案 → 窗口；无头：tally → 装配器 → 方案），两处各写明顺序理由；② `SolutionAssembler.h` 里自相矛盾的契约文字改成唯一成立的那个方向（本类不保存 Solution 引用，只要求装配器比 solution 活得久）；③ poisoned 守卫补全 `setPublisher`/`setTriggerFn`（否则一个中毒工位能把装配层的逐工位换回调挂死），头文件契约同步列出；④ 终审 M11：`TestSolution` 三个临时 `.json` 改用 `FileGuard` 作用域守卫（与 `TestHeadless` 的 `RootGuard` 同思路），中途 REQUIRE 失败也不会在 `%TEMP%` 留残留。零警告，99 项全绿
- **关联功能**: S0-b3 终审修复波定向复审残留

### 15:25 - 终审修复波记录与状态同步
- **修改文件**: `docs/验收记录-S0b3.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`
- **修改类型**: 修改
- **修改内容**: 验收记录基线改 99、行 4/6 证据补 TestSolutionAssembler，新增「终审（opus）与修复波」逐条对照表（C1/I1–I7/M1/M3/M4/M5/M9/M12 + 建议 4，各带提交号）与「S1 计划输入（终审建议）」（ResultTable 键名表、applyParams 廉价契约、RunRecord 重字段 shared_ptr、Software 触发端到端用例、非 Ok 节点日志节流、中毒工位的处置策略），遗留 Minor 追加 M2/M6/M7/M10 节流/M11 并注明 M8 已处理；README 状态行与 RESULT 行改 99；内核 README 写下命名例外（与 JSON 键一一对应的 DTO 公开成员沿用键名，私有成员一律 `m_`+类型前缀）；HANDOFF 完成行改 99 并附三个修复波提交号、收尾行改「已提交待定向复审」、下次会话步骤加「读 S1 计划输入」
- **关联功能**: S0-b3 终审修复波收尾（修复波 D）

### 15:21 - 界面报错、热更新接线、共用相机
- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/Solution.h`, `src/07适配层/SignalBridge.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestSolutionAssembler.cpp`, `README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 I1——界面路径的 `build()`/`startAll()` 失败不再只写一行日志，改为弹框报原因并 `return 4`（与无头同码，README 退出码 4 补「界面模式弹框报同一条」）；I2——`SignalBridge`/`Tally` 声明到 `SolutionAssembler` 之前，靠逆序析构保证「工位先停、回调目标后死」，`SignalBridge.h` 补生命周期契约；I4——新增 `SolutionAssembler::bindSolution()` 接上 §5.6 热更新链的中间一跳（方案 setParam → 工位 setParam → 下一轮生效），界面与无头都调，`Solution.h` 的契约文字改成指向它；I6——`build()` 末尾检出「同一台相机被触发模式不同的工位共用」并拒绝，报文用 `triggerModeName` 点名相机与两个工位，`startAll()` 里那段长注释相应收敛；M3——崩溃上下文改读方案定下来后写好的静态串（处理器里不分配内存），不再是 "gui, empty solution"；M10——`refreshRow` 改 `constFind`，未知工位直接返回不再静默插空计数（节流留 S1 的 DisplayThrottle）。新增 `TestSolutionAssembler.cpp`（1 个用例 2 个 SUBCASE：热更新链端到端 + 共用相机冲突），把 `SolutionAssembler.cpp` 编进 `quartz_tests`；99 项全绿
- **关联功能**: 应用装配与界面（S0-b3 终审修复波 C）

### 15:14 - 单锁改参、心跳可配、超时统计
- **修改文件**: `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/abi/RunContext.h`, `src/01视觉内核/abi/ToolContext.h`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 I3——`StationRunner::setParam` 的读镜像—改键—校验—写回整段收进同一把 `m_mutex`，并发改同一节点的不同键不再互相覆盖（`validate` 是纯计算，锁内跑无死锁风险）；I5——`StationDef` 加工位级可选键 `heartbeatMs`（默认 2000，<100 拒绝并说明理由），`start()` 按它建 `WorkerHost`，改掉「每 ≤50 ms 喂一次」的错误注释（喂狗间隔等于一轮流程耗时，周期短于节拍会持续误报把真报警淹掉）；M1——超时记录不再计入 `nRuns`（只计 `nTimeouts`，`nAvgUs` 是真跑轮次的均值）、`source` 按工位触发模式如实写；M4——`WorkerHost::start()` 失败时回滚 `m_pQueue->stop()` 与 `m_pFlow.reset()`，不留半启动；M5——`FlowEngine::run` 两处查表改 `at()`（越界抛异常被自身 catch 转 Failed，不再默认插入空 unique_ptr 后空指针解引用），`FlowInstance` 注明 `flow` 是快照、改结构必须重新 instantiate；M9——删掉已成死代码的 `Collector::last()`；M12——「未登记 / 没有参数」按 `registry.has()` 分开报，`save()` 查 `flush()` 与 `close()` 后的错误状态、失败不清脏标记；M2/M7 补注释（`nDeadlineUs` 无生产写入方、`restart()` 有意保留在途帧）；终审建议 4——`m_bPoisoned`：`stop()` 拿到 `Terminated` 即置位，此后 `start`/`setParam`/`softTrigger` 报「工位已被强制终止，需重启进程」，`stats()` 不取锁返回全零，把永久死锁换成能查的错误。98 项全绿（断言 826 → 832）
- **关联功能**: 视觉内核工位线程与方案（S0-b3 终审修复波 B）

### 15:07 - Frame 成员顺序保证保活
- **修改文件**: `src/01视觉内核/abi/Frame.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/README.md`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 C1——`pKeepAlive` 移到 `hoImage` 之前声明：成员逆序析构，池排在后面就会先死，`~Frame()` 里 arena 被 `delete[]` 之后 HALCON 才拿悬空 pData 调 `clearProc`，另一个活池的 arena 复用到这段地址时 `owns()` 会误判并把别人正在用的块二次借出；`kAbiVersion` 保持 2（v2 未推送、无第三方插件编过），`ToolPluginAbi.h` 的 v2 说明补一行布局意图，`Frame.h` 与内核 README 写明「顺序有意义」与算子拷 HImage 出去要持池的契约；终审 I7——保活用例主线程改轮询锁内置位的 `atomic<bool>`，不再裸读 `shared_ptr`。干净重编（插件 DLL 内嵌 Frame 布局）零警告，98 项全绿
- **关联功能**: abi v2 帧与池生命周期（S0-b3 终审修复波 A）

### 14:37 - 补齐两目录 README 标记
- **修改文件**: `src/01视觉内核/README.md`, `src/07适配层/README.md`
- **修改类型**: 修改
- **修改内容**: 01视觉内核 CalibTable 标 S5；07适配层 SignalBridge 标已落地（S0-b3），ImageConvert/DisplayThrottle 标 S1
- **关联功能**: S0-b3 收尾

### 14:33 - S0-b3 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b3.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/07适配层/README.md`, `src/09界面/README.md`, `src/10应用/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b3 验收记录（98 项全绿、干净重编零警告、两项人工/待决）；README 状态、RESULT 行、无头 --solution 与 recipes/ 说明；HANDOFF 指向 S1 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S0-b3 收尾

### 14:14 - S0-b3 Task 7：SignalBridge 与运行画面工位列表
- **修改文件**: `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 内核到界面的唯一通道 SignalBridge（发布回调拷字段后 queued 到主线程发信号）；运行画面左侧工位列表显示运行/通过/未通过/停止/超时/丢帧/上轮耗时；GUI 路径装配方案（--solution → recipes/default.json → 缺省方案）并起工位与模拟相机，关窗先停工位再停底座；98 项全绿
- **关联功能**: 适配层与界面（设计文档 §14 S0/S1 过渡、07适配层 README）

### 14:01 - 无头计数封顶、扇出帧源随触发
- **修改文件**: `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/SolutionAssembler.h`
- **修改类型**: 修改
- **修改内容**: Ruling 14——`Tally` 加 `nTarget`（构造时定死），`add()` 里到达目标后直接短路不再计数，`records=` 与逐节点聚合从此恒等于 target，不再因为轮询周期与工位发布并发而偶发多算（复现过 9 跑 2 次 `records=11 target=10`）；station 统计行边上补注释说明 `runs=`/`pushed=`/`popped=` 走的是 `StationRunner::stats()`/队列自己的统计、不经 `Tally` 封顶、允许比 target 大。Ruling 15——扇出条目从裸 `StationRunner*` 换成 `{pRunner, source}`，`source` 在 `build()` 里按该工位 `def().trigger` 算好存下，`startAll()` 逐帧只读不重算，相机产的帧不再无脑标 `Continuous`；一台相机扇出给多个触发模式不同的工位时（同一个 `Frame` 对象共享、池块只能被 `clearProc` 归还一次，不能按目标各建一份）取第一个目标的标签，注释说明与 `build()` 里"一工位多相机软触发戳第一台"的 v1 取舍同思路；过滤跑十遍稳定 4/4，全量 97/97
- **关联功能**: 应用与无头模式（S0-b3 Task 6 复审修复 round 1）

### 13:38 - Task 6 预审修复：build() 失败清空容器
- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 13——`build()` 任一失败分支（Comm 触发拒绝、相机打不开）都必须把 `m_mapCameras`/`m_vecRunners`/`m_mapFanout` 三个容器清空回到「从未 build 过」的空状态，否则某工位多台相机、前面打开成功后面失败时，失败工位的局部 `pRunner` 被析构，`m_mapFanout` 里指向它的裸指针悬空；改用一个作用域退出守卫（模板 `ScopeGuard`，零 `std::function` 类型擦除开销）代替逐个失败分支手写清空，成功路径末尾 `dismiss()`，新增私有 `resetContainers()` 供开局清空与失败回滚共用；未加测试用例（97 项不变），逐字节手工验证 Comm 拒绝分支退出码 4、进程干净退出
- **关联功能**: 应用与无头模式（S0-b3 Task 6 预审修复）

### 13:24 - S0-b3 Task 6：方案装配与无头跑方案
- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `README.md`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案装配器（相机按名去重、帧扇出到多工位、软触发工位接相机、先起工位后起相机、先停相机后停工位、HALCON 线程预算）；无头模式改为跑方案（--solution → recipes/default.json → 内建空方案），累计记录数达标即停，打印工位统计与每节点平均耗时，退出码 6 = 方案加载失败；四个真进程用例；97 项全绿
- **关联功能**: 应用与无头模式（设计文档 §14 S0「无头跑空方案」、§9）

### 13:02 - S0-b3 Task 5：Solution 方案与热更新
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSolution.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 JSON（version/name/stations/comm/assets，四层未知键保留，工位重名拒绝）、load/save（建目录、缩进、清脏）、setParam 热更新入口（按 ParamSpec 校验修正回显、拒绝时方案不动、paramChanged 回调、脏标记）、缺省方案与空方案；96 项全绿
- **关联功能**: 视觉内核（设计文档 §5.6、§13）

### 12:47 - 修复工位并发与重启重放
- **修改文件**: `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: review 发现 2 项重要 + 2 项次要问题（Ruling 7/8/9），一次性修完：① softTrigger() 并发 TOCTOU，`m_bWaitingFrame` 由「读后写」改成 `compare_exchange_strong` 原子抢位，截止时间先于抢位写入；② start()/stop() 缺生命周期互斥，新增 `m_lifecycleMutex` 串行化两者全程（含 join），更新线程契约注释；③ 热更新参数在 stop()+start() 重启后丢失，start() 里在重新实例化后、重建镜像前把上一轮镜像回放到新实例（FlowEngine::applyParams 会把值写回快照，镜像重建自动带上）；④ 头文件里一处指向不存在方法的注释改指向 `publishTimeout`。重启测试用例扩到覆盖热更新回放；92 项全绿
- **关联功能**: 视觉内核（设计文档 §5.5、§5.6）

### 12:25 - S0-b3 Task 4 修复：热更新用例读第 5 条记录
- **修改文件**: `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: 用例原本 stop() 后读最后一条记录，可能拿到被协作中止的在途帧（Aborted，耗时不足 30 ms）；改为读等到的第 5 条并断言其状态 Ok、有帧、耗时 ≥ 30 ms
- **关联功能**: 视觉内核测试（设计文档 §5.5）

### 12:18 - S0-b3 Task 4：Station、RunRecord 与 StationRunner
- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 工位定义 JSON（触发、队列、流程、未知键）；运行记录与发布回调；工位线程（组合 WorkerHost + 帧队列，singleShot 链式循环，HALCON 线程预算，Continuous/Hardware 帧到即跑，Software 软触发带超时等帧并发布无帧记录，热更新调用线程校验回显、工作线程两轮之间应用，统计与增量均值）；§16 第 1 条落点；零警告，91/92 绿——1 项（热更新用例读 `col.last()`）在本机稳定复现失败，已诊断为测试自身等待窗口竞态（产帧 20ms 快于 30ms 处理，`waitCount(5)` 达标后相机仍在产帧，`stopGrab/stop` 之间多跑出的一帧被 stop 中途协作中止，`last()` 读到这条截断记录而非期望的第 5 条），非 StationRunner 实现缺陷；按裁定未改测试阈值，详见 task-4-report.md
- **关联功能**: 视觉内核（设计文档 §5.5、§9、§16 第 1 条）

### 11:55 - S0-b3 Task 3：FlowEngine
- **修改文件**: `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlowEngine.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 流程实例化（校验、拓扑序、逐节点创建与参数校验应用）、串行执行报告（节点状态/耗时/序号、失败不中断、停止短路 Aborted、截止 Timeout、算子异常转 Failed）、基准坐标系取前驱的 base、applyParams 热更新入口回显修正；内建 SpyTool 测试；88 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4、§2 原则 3/4/7）

### 11:38 - S0-b3 Task 2：Flow 数据模型
- **修改文件**: `src/01视觉内核/Flow.h`, `src/01视觉内核/Flow.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlow.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: DAG 数据模型：节点（名、类型、参数、位置、未知键保留）与连线；JSON 往返恒等；validate 查名字唯一、边端点、自环、成环、类型已登记；Kahn 拓扑序同层按名字稳定；前驱查询；84 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4）

### 11:22 - S0-b3 Task 1：abi v2
- **修改文件**: `src/01视觉内核/abi/`（ToolStatus.h Frame.h RunContext.h ToolContext.h ITool.h ToolPluginAbi.h）, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/TestTemplatePlugin.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: kAbiVersion 升 2：ToolStatus 追加 Aborted；Frame 加 pKeepAlive 持池，池登记表改弱引用自动剔除，相机可先于帧析构；RunContext 加工位名/运行序号/截止时间并写死「改结构即升版本」，ToolContext 由 RunContext 构造并加节点序号与 deadlinePassed；applyParams 契约改为收已校验值集；注册表加 paramSpecs 缓存与 has；PluginHost 写明主线程与不热卸载；模板算子停止返回 Aborted；80 项全绿
- **关联功能**: 契约 v2（设计文档 §5.1–5.4、§5.7；验收记录 S0b2 待决事项 2–7）

### 10:56 - S0-b3 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s0b3-flow-station-solution-headless.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b3 计划（8 任务，测试 79 → 99）：abi v2（Aborted、帧持池、上下文冻结、注册表 ParamSpec 缓存）、Flow、FlowEngine、Station/RunRecord/StationRunner（§16 第 1 条落点）、Solution 与热更新、方案装配与无头跑方案（--solution、退出码 6）、SignalBridge 与运行画面工位列表、收尾；对 S0b2 待决事项 2–7 逐条作答；HANDOFF 同步
- **关联功能**: S0-b3 计划（设计文档 §5.4–5.6、§9、§14、§16）

### 02:49 - S0-b2 终审复审收尾：残余记录
- **修改文件**: `docs/验收记录-S0b2.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 验收记录提交行补上 Task 8、终审修复三提交与收尾提交，记录时间更新，遗留补 26–27（两条测试 REQUIRE 失败时的清理缺口）；HANDOFF 的 S0-b2 完成行改为 79 项并注明修复波。范围内复审结论：全部落实、可合并
- **关联功能**: S0-b2 收尾

### 02:40 - S0-b2 终审收尾：计划后记
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 修改
- **修改内容**: 计划末尾追加「执行后记」：终审修复三提交（7f41c34/dc0a370/f38cdeb）各改了什么、代码块不再回写的约定、正式推迟到 S1/S0-b3 的事项（裁定 12、13）
- **关联功能**: S0-b2 收尾

### 02:34 - S0-b2 终审修复 C：三个新用例与验收记录同步
- **修改文件**: `src/tests/TestSimCamera.cpp`, `src/tests/TestHeadless.cpp`, `src/tests/TestParamSet.cpp`, `docs/验收记录-S0b2.md`, `README.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: I2 用例「FrameBuilder: 块太小拒绝并归还」（64 字节块声称 64×48，报 block too small 且 nUsed 归零）；I6 用例「SimCamera: 特征读写与软触发」（Fps=0 与未知特征拒绝、曝光往返、触发模式下 100 ms 零帧、软触发 5 次产 5 帧、取流中改 Fps 拒绝、停流后触发返回 false）；M10 用例「Headless: 带模板插件的根目录跑通并列出算子」（真进程 loaded=1 skipped=0、tools: Template、result=ok、退出码 0）；I4 在枚举拒绝用例后断言 io 一个键都没被改；验收记录补基线 79、验收项 14–16、终审修复表（I1–I8 与 M1/M7/M9/M10/M11/M12 各带提交 SHA）、遗留 19–25、「待 S1 / 待 S0-b3 计划决定」与裁定 11–14；README 状态与 RESULT 行改 79；HANDOFF 加一条「S0-b3 计划前先读待办清单」
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 02:29 - S0-b2 终审修复 B：启动校验、命令行、脚本判据、文档纠错
- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `scripts/run_tests.ps1`, `README.md`, `src/03相机/README.md`, `src/10应用/README.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 修改
- **修改内容**: I5 宿主侧：无头与界面两条路都在 CrashGuard::install 之后比对 abi 指纹，不符即报「abi fingerprint mismatch」并以 5 退出，退出码写进 HeadlessRunner.h 与 README；M9 main 只用 argv 做「造哪个 application」的粗判，真正解析改用 QCoreApplication::arguments()；I7 run_tests.ps1 新增 -SourceFilter（映射 doctest -sf）且 total=0 时打印 NO TESTS MATCHED 并以 4 退出；README ③ 说明 -Filter（仅 ASCII）与 -SourceFilter（中文用例名）的分工并刷新产物清单（M11）；I8 三处失实的 README 行改为如实描述（SimCamera 合成图案、文件夹回放待 S1；HeadlessRunner 无 recipe 参数；testroot 行补 build/<配置>/ 前缀且不含模板）；M11 §16 第 2 条标注从 FrameBuilder 行挪到 FrameQueue 行；M12 计划文本补 strncpy_s 数组重载等价说明
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 02:24 - S0-b2 终审修复 A：登记账目、块守卫、锁与自指纹
- **修改文件**: `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.cpp`, `src/01视觉内核/abi/ParamSet.cpp`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/ToolPluginAbi.cpp`, `src/03相机/FrameBuilder.cpp`, `src/03相机/ICamera.h`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/06检测工具/00模板/Plugin.cpp`, `src/tests/plugins/fakegood/Plugin.cpp`, `src/tests/plugins/fakebad/Plugin.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: I1 宿主按类型名快照算差值，登记 0 个记为未加载、异常时回滚已登记项（ToolRegistry 新增 unregisterTool），模板与 fakegood 插件不再吞掉 registerTool 失败；I2 buildFrame 交指针给 GenImage1Extern 前核对块字节数，不足即报错归还；I3 m_pHost 读写进 m_mutex、startGrab 改 compare_exchange 并在失败时复原、stopGrab 锁外 stop、softTrigger 锁内取指针锁外投递，ICamera.h 写明线程契约；I4 validate 在副本上校验、成功才整体赋回，入口清 pErr，修正条目攒在局部；I5 abi 导出非 inline 的 abiSelfFingerprint；M1 指纹名字有界读（qstrnlen）并纠正误导注释；M7 三个插件的指纹名改用 QUARTZ_PLUGIN_NAME
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 01:56 - S0-b2 收尾修正：README 无头退出码说明
- **修改文件**: `README.md`
- **修改类型**: 修改
- **修改内容**: 无头模式退出码说明改为与代码一致（0 正常、1 参数错、2 HALCON 自检失败、3 等帧超时、4 相机失败）
- **关联功能**: S0-b2 收尾

### 01:50 - S0-b2 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b2.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/02引擎/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/09界面/README.md`, `src/10应用/README.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b2 验收记录（76 项全绿、干净重编零警告、两项人工验收、遗留 Minor 18 条、控制端裁定 10 条）；README 状态、HALCON 环境要求、无头模式用法、RESULT 行改 76、插件目录导览；HANDOFF 指向 S0-b3；各目录 README 标记已落地件与挪动（IInferenceEngine 进 abi）；计划文本同步执行期裁定
- **关联功能**: S0-b2 收尾

### 01:36 - S0-b2 Task 7：空运行画面与 GUI 路径
- **修改文件**: `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `CMakeLists.txt`, `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: quartz_ui 静态库与空运行画面（工位列表占位、中央说明、插件面板列出加载结论与原因、状态栏版本与计数）；GUI 路径与无头模式同一启动顺序，关窗后 shutdownFoundation；人工验收：模板插件已加载、指纹不符插件已跳过并写明字段；76 项回归全绿
- **关联功能**: 界面（设计文档 §14 S0「空运行画面能起」）

### 01:17 - S0-b2 Task 6：quartz.exe 与无头模式
- **修改文件**: `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 命令行解析（不退出进程）；无头模式按「崩溃守卫 → 日志 → 看门狗 → HALCON 自检 → 插件 → 模拟相机与帧队列 → 消费桩 → 统计 → 反序停机」跑通并打印六个队列数与池统计；Qt DLL 与平台插件拷到 exe 旁；两个真进程测试；76 项全绿
- **关联功能**: 应用与无头模式（设计文档 §2 原则 1、§14 S0）

### 01:03 - S0-b2 Task 5 修复：SimCamera 帧率字段加锁
- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: m_cfg.dFps 的写（setFeature）与读（getFeature/startGrab）不在同一把锁下，是数据竞争；setFeature/getFeature 整函数持 m_mutex，startGrab 锁内取一次；TriggerMode/Fps 不再写进 m_mapFeatures（getFeature 从不读它们）
- **关联功能**: 相机（设计文档 §7.1）

### 00:43 - S0-b2 Task 5：HalconEngine、相机接口、帧队列、模拟相机
- **修改文件**: `src/02引擎/HalconEngine.h`, `src/02引擎/HalconEngine.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameQueue.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: HALCON 进程内一次自检与版本串、Hlong 哨兵；ICamera 与 RawFrame；帧队列默认容量与帧龄（§16 第 2 条落点）；池块经 GenImage1Extern 变 HImage、释放回调归池；SimCamera 工作线程按帧率产帧、触发模式、池空计丢帧；74 项全绿
- **关联功能**: 引擎与相机（设计文档 §6.1、§7.1、§2 原则 2）

### 00:25 - S0-b2 Task 4：空算子模板插件
- **修改文件**: `src/06检测工具/CMakeLists.txt`, `src/06检测工具/00模板/`（CMakeLists.txt TemplateParams.h/.cpp TemplateTool.h/.cpp Plugin.cpp）, `CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 第一个真插件 quartz_tool_template.dll：参数声明与映射、算子（分片睡眠可中断、HALCON 调用 try/catch、自描述输出）、两个导出函数；经真目录 plugins/tools 加载并跑通；69 项全绿
- **关联功能**: 检测工具插件（设计文档 §5.7、§12）

### 00:07 - S0-b2 Task 3：注册表、插件宿主与测试插件
- **修改文件**: `cmake/QuartzToolPlugin.cmake`, `CMakeLists.txt`, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/01视觉内核/PluginHost.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/plugins/`（CMakeLists.txt、fakegood/、fakebad/）, `src/tests/CMakeLists.txt`, `src/tests/TestPluginHost.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: ToolRegistry（重名拒绝、锁外构造）；PluginHost（按名排序、SEH 下 LoadLibrary、逐字段指纹校验并写明原因、注册函数异常兜底、常驻绝不卸载、同文件不重复）；quartz_add_tool_plugin CMake 函数；fakegood/fakebad 两个测试插件落 testroot；66 项全绿
- **关联功能**: 插件宿主（设计文档 §5.7）

## [2026-09-02]

### 23:38 - S0-b2 Task 2：abi 契约头文件
- **修改文件**: `src/01视觉内核/abi/`（Frame.h ToolStatus.h ParamSpec.h ParamSet.h/.cpp FieldDesc.h ResultTable.h/.cpp RunContext.h ToolContext.h ITool.h IToolRegistry.h IInferenceEngine.h ICommAccess.h ICalibView.h CMakeLists.txt）, `src/tests/CMakeLists.txt`, `src/tests/TestParamSet.cpp`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增
- **修改内容**: 主程序与算子共用的契约：不可变帧、状态码、参数静态声明与校验值集（钳制、缺省、奇数、枚举拒绝、JSON 往返）、输出自描述、结果表（标量/坐标系/图像/点云槽位）、运行上下文、算子接口、注册接口、推理引擎接口、通信与标定只读接口；61 项全绿
- **关联功能**: 视觉内核契约（设计文档 §5.1–5.4、§5.7、§6.2）

### 23:27 - S0-b2 Task 1 修复：Paths 编进 abi
- **修改文件**: `src/00工程底座/Paths.h`, `src/00工程底座/CMakeLists.txt`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestClockPaths.cpp`
- **修改类型**: 修改
- **修改内容**: Paths 的根目录是进程唯一状态，留在静态库会被 DLL 与 exe 各链一份、setRoot 改不到 DLL 里 Logger/CrashGuard 读的那份；Paths.cpp 改由 quartz_abi.dll 编译并导出静态方法，测试补跨边界断言（setRoot 后 CrashGuard::crashDir 随之变）
- **关联功能**: 分层落地（设计文档 §3 回写）

### 23:02 - S0-b2 Task 1：HALCON 接入与 quartz_abi.dll 骨架
- **修改文件**: `CMakeLists.txt`, `CMakePresets.json`, `src/00工程底座/FoundationExport.h`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/Foundation.h`, `src/00工程底座/Logger.h`, `src/00工程底座/Watchdog.h`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/WorkerHost.h`, `src/01视觉内核/abi/AbiExport.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/ToolPluginAbi.cpp`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestAbi.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 顶层 CMake 导入 HALCON（HALCON_ROOT 配置期校验 include/halconcpp/HalconCpp.h 与 lib/x64-win64/halconcppxl.lib）与 Qt Widgets/Gui，新增 halcon::cppxl 接口目标；进程唯一件（Logger/Watchdog/CrashGuard/WorkerHost/Foundation）源码改由 quartz_abi.dll 编译并经 QUARTZ_FOUNDATION_API 导出（WorkerBase 因 Q_OBJECT 用类级导出 + C4251 压制块，其余方法级导出），静态库 quartz_foundation 只留值语义件；控制器裁定 2 补 logLevelName 导出（测试直接调用，方案清单漏列）；插件指纹结构 ToolPluginAbi、makeFingerprint、fingerprintDiff（quartz_abi.dll 骨架首个真实内容）；测试改链 quartz_abi，新增 TestAbi.cpp。构建期发现并修复两处：① quartz_foundation 仍在源文件列表里放 WorkerHost.h 供 IDE 分组，AUTOMOC 在该目标（未定义 QUARTZ_ABI_BUILD，WorkerBase 为 dllimport）里重新生成 moc 撞 C2491，加 SKIP_AUTOMOC 源文件属性定点关闭；② std::strncpy 触发 C4996，改 strncpy_s + _TRUNCATE 保持截断且补 '\0' 的原语义。55 项全绿零警告，三遍复跑一致
- **关联功能**: 分层落地（设计文档 §3 回写、§5.7、§17）

### 22:34 - S0-b2 实施计划
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b2 计划（8 任务，测试 53 → 76）：HALCON 接入与 quartz_abi.dll 骨架、进程唯一件迁入 abi、契约头文件、ToolRegistry/PluginHost 与测试插件、模板算子、HalconEngine/ICamera/FrameQueue/FrameBuilder/SimCamera、quartz.exe 无头模式、空运行画面、收尾；Flow/Station/Solution 与「无头跑空方案」移交 S0-b3；HANDOFF 同步
- **关联功能**: S0-b2 计划（设计文档 §3 回写后、§5、§7.1、§14）

### 21:39 - 终审四条回写 spec
- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `HANDOFF.md`, `docs/验收记录-S0b1.md`, `.gitignore`
- **修改类型**: 修改
- **修改内容**: spec §3 依赖表把 foundation 拆成值语义件与进程唯一件，Logger/Watchdog/CrashGuard 的实例访问器改由 quartz_abi.dll 导出；§4.4 写明工作线程入口自动装 terminate 处理器、Terminated 之后进程视为已死、宿主一次性与 invoke 契约；§4.5 写明 MSVC set_terminate 每线程语义、钩子清单、堆损坏 __fastfail 只能外部守护兜底、崩溃线程限时取锁；§9 停止协议改为排队投递 quit 并固定停机顺序与单例泄漏；§10 进程级一行同步。HANDOFF 勾掉回写待办；验收记录注明已回写；.gitignore 忽略 Playwright 抓取目录
- **关联功能**: 架构设计（S0-b1 终审回写）

### 21:31 - S0-b1 终审复审收尾：残余记录与时间纠正
- **修改文件**: `DEVLOG.md`, `docs/验收记录-S0b1.md`
- **修改类型**: 修改
- **修改内容**: 终审修复三条目的时间按实际提交时间纠正（21:11 / 21:14 / 21:18），恢复最新在上；验收记录补复审提出的三条遗留（DEVLOG 时间、invoke 守卫改动、worker 自行退出时的析构窗口）。范围内复审结论：全部修复、可合并，53 项全绿零警告
- **关联功能**: 工程底座 S0-b1 收尾

### 21:24 - S0-b1 终审收尾：计划后记与提交号补齐
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`, `docs/验收记录-S0b1.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划末尾追加「执行后记」说明终审修复三提交与未回写代码块的约定；验收记录与 HANDOFF 里第三提交的占位改为 6b1541f，Important 计数改为 6 条（I1 留待 S0-b2）
- **关联功能**: 工程底座 S0-b1 收尾

### 21:18 - S0-b1 终审修复 C：计时余量、并发压测与文档同步
- **修改文件**: `src/tests/TestWatchdog.cpp`, `src/tests/TestLogger.cpp`, `src/tests/TestCrashGuard.cpp`, `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `README.md`, `docs/验收记录-S0b1.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 M2：看门狗计时用例周期改 100 ms、睡 450/800 ms，三处阈值相关数字一致调整，余量从 15 ms 放宽到 150/250 ms。终审 M8：Recorder 声明提到 DogFixture 之前，回调捕获的引用不再先于回调清除而悬空。终审 M7：新增「Logger: 多线程并发投递，账目平衡」，8 线程 × 2000 行，断言写出行数 + droppedCount == 16000 且无空行。终审 M4：Logger.h/.cpp、CrashGuard.h/.cpp、TestLogger.cpp、TestCrashGuard.cpp 的独立注释补齐 20260902 ZJH 前缀。文档：README 状态与 RESULT 行改 53 并写明停机顺序；验收记录补第 10/11 项、新增「终审修复」表与「待回写 spec」四条、遗留第 6 条标记已修、补遗留 14–16；HANDOFF 加 spec 回写待办。53 项全绿，零警告
- **关联功能**: 工程底座 S0-b1 终审收尾

### 21:14 - S0-b1 终审修复 B：日志启停互斥、滚动失败退化、宿主指针锁
- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 I2：Logger 加独立 m_lifeMutex 串行化 start/stop（不与 m_mutex 合并，stop 持锁 join 写线程而写线程要 m_mutex），resetForTests 保持先 stop 再取 m_mutex 的串行顺序。终审 I6：rotate() 判 rename(base.log→.1.log) 返回值，失败改以 Truncate 重开当前文件保住磁盘上限，qWarning 只报一次并置 m_bRotateBroken，坏着时每 100 次超限写才重试；openCurrent 失败计数经 openFailureCount() 暴露。终审 I5：WorkerHost 加只护指针的 m_ptrMutex，invoke 在锁内查指针并投递、worker() 锁内读、stop 开头锁内取走并清空指针（绝不跨 wait 持有），头文件写明 stop 开始后 invoke 返回 false、worker 返回 nullptr。终审 M1：worker 自行退出时 stop 也注销看门狗、清指针并置 usedUp，不再留下幽灵 worker。52 项全绿，零警告
- **关联功能**: 工程底座（设计文档 §4.4 §4.5）

### 21:11 - S0-b1 终审修复 A：崩溃守卫每线程处理器与线程顶层兜底
- **修改文件**: `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/00工程底座/Foundation.h`, `src/00工程底座/Foundation.cpp`, `src/tests/TestMain.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 C1：MSVC 的 std::set_terminate 是每线程的，加 CrashGuard::installForCurrentThread()（无条件、幂等），日志写线程、看门狗巡检线程、WorkerHost 工作线程入口各装一次，处理器开头未 install 即 abort；遗言原因附上异常 what()；头文件契约改正（UEF 进程级、terminate 每线程）。终审 I3：写线程 sink 派发、巡检线程循环体、看门狗回调各加顶层 try/catch（写线程只计数不记日志，避免自激），WorkerHost 改用重写 run() 的 HostThread 子类，捕获后记 Fatal、flush 再 rethrow。终审 I4：Logger/Watchdog 单例与崩溃配置改故意泄漏，新增 shutdownFoundation()（看门狗 → 日志），TestMain 跑完 doctest 后调用；新增 thread-throw 子进程模式与用例，累计 52 项通过
- **关联功能**: 工程底座（设计文档 §2 原则 7、§4.4、§4.5）

### 20:27 - S0-b1 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b1.md`, `README.md`, `HANDOFF.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b1 验收记录（51 项全绿、干净重编零警告）；README 状态与 RESULT 行改 51；HANDOFF 指向 S0-b2；计划文本同步执行期裁定
- **关联功能**: 工程底座 S0-b1 收尾

### 20:16 - S0-b1 Task 4 修复：崩溃路径限时取锁与安装守卫
- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 修改
- **修改内容**: 崩溃线程读日志环形缓冲与看门狗快照改为 200 ms 限时 tryLock（trySnapshot/tryRingSnapshot），崩溃线程自己持锁时不再挂死；configure/install 串行化并在 install 后冻结配置，install 幂等；dump 写失败删空文件，测试断言 .dmp 大小 > 0；测试临时目录 RAII 清理；注释如实描述堆使用
- **关联功能**: 工程底座（设计文档 §4.4 §10）

### 19:46 - S0-b1 Task 4：崩溃守卫 CrashGuard
- **修改文件**: `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestMain.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetUnhandledExceptionFilter 与 std::set_terminate 落到同一处：时间戳目录里先写 minidump（DbgHelp，带间接引用内存与线程信息）再写遗言（原因、时间、上下文、看门狗快照、最后 200 行日志）；关系统错误弹框（补 SEM_NOOPENFILEERRORBOX，见任务报告偏差记录）；TestMain 加 --crash-child 子进程模式；新增 3 项测试（1 进程内 2 真崩子进程），累计 51 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 19:33 - S0-b1 Task 3 修复：WorkerHost 启停锁、终止泄漏、一次性
- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/tests/TestWorkerHost.cpp`
- **修改类型**: 修改
- **修改内容**: start/stop 加独立生命周期互斥 m_lifeMutex，m_bStarted 改原子；被 terminate 的 worker 不会再执行 deleteLater，改为故意弃置并清空指针（不代它 delete，析构可能等死线程的锁）；宿主一次性，stop 后 start 由 m_bUsedUp 拒绝；测试补断言
- **关联功能**: 工程底座（设计文档 §4.4 §9）

### 18:57 - S0-b1 Task 3：线程宿主 WorkerHost
- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWorkerHost.cpp`
- **修改类型**: 新增
- **修改内容**: WorkerBase（onStarted/onStopping 在工作线程执行、stopRequested、beat 喂狗）与 WorkerHost（moveToThread、started→onStarted、finished→deleteLater、stop 队列投递 onStopping 后 quit/wait/超时 terminate 记 Fatal、心跳登记与注销、invoke 队列投递）；按方案初版编码后过滤测试跑出 1 项真实失败（onStopping 从未执行），定位为 stop() 紧接着在调用线程直接 m_thread.quit() 会立刻置工作线程事件循环 interrupt 标志，循环醒来先查该标志就退出，根本不派发排在后面、已投递的 onStopping 事件；修复为把 quit 也投进同一 worker 对象的队列，借助同一 receiver 排队任务的 FIFO 顺序保证 onStopping 先跑完，quit 改由工作线程自己发起不再跟谁抢；新增 6 项测试（含强制终止 1 项，稳定性另跑 5 遍验证），累计 48 项通过
- **关联功能**: 工程底座（设计文档 §4.4）

### 18:44 - S0-b1 Task 2 修复：Watchdog 启停竞争
- **修改文件**: `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/tests/TestWatchdog.cpp`
- **修改类型**: 修改
- **修改内容**: start/stop 对 m_bRunning 先查再改无锁，并发 start 会给仍在跑的 std::thread 赋值而 terminate；加独立生命周期互斥 m_lifeMutex 串行化启停；补齐 13 处尾注的日期前缀；setCallback 注明回调里不能 stop
- **关联功能**: 工程底座（设计文档 §4.4）

### 18:29 - S0-b1 Task 2：线程心跳看门狗 Watchdog
- **修改文件**: `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWatchdog.cpp`
- **修改类型**: 新增
- **修改内容**: 登记期望周期、beat、监视线程分片睡巡检、沉默 3 倍 Warn 10 倍 Alarm 只升不降、beat 恢复 Ok、状态变化记日志并锁外回调、快照；新增 5 项测试，累计 42 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 18:20 - S0-b1 Task 1 修复：flush 屏障误报与换队列竞争
- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/tests/TestLogger.cpp`
- **修改类型**: 修改
- **修改内容**: flush 屏障条目被 DropOldest 挤掉时 promise 销毁、future 假就绪，改为就绪后 get() 捕获 broken_promise 返回 false；队列改 shared_ptr 经互斥访问器取引用，setQueueCapacity 加锁换队列并把旧队列条目计入丢弃；测试断言同步
- **关联功能**: 工程底座（设计文档 §4.5）

### 18:01 - S0-b1 Task 1：异步分级日志 Logger
- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/ObjectPool.h`, `src/00工程底座/ByteBlockPool.h`, `src/tests/CMakeLists.txt`, `src/tests/TestLogger.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 六级日志、定宽格式、环形缓冲/滚动文件/审计三种 sink、BoundedQueue 异步写线程、flush 屏障、DropOldest 计数、QZ_LOG 宏；顺手补齐 preheat/init 两处注释前缀（遗留 Minor 24）；新增 8 项测试，累计 37 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 17:55 - S0-b1 实施计划：日志、看门狗、线程宿主、崩溃守卫
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`
- **修改类型**: 新增
- **修改内容**: S0-b 拆成两份计划；本份 5 个任务含完整代码与测试：Logger（三种 sink、BoundedQueue 异步写线程、flush 屏障）、Watchdog（3 倍 Warn 10 倍 Alarm、巡检线程、回调）、WorkerHost（moveToThread、finished→deleteLater、超时 terminate）、CrashGuard（DbgHelp minidump、遗言、--crash-child 子进程真崩测试）、收尾文档；测试 29 到 51 项；顺手处理 S0-a 遗留 Minor 第 24 条。DbgHelp 已核实在 E:\Windows Kits\10\Lib\10.0.26100.0
- **关联功能**: 工程底座（设计文档 §4.4、§4.5）

### 17:30 - 配置远程仓库与行尾规则
- **修改文件**: `.gitattributes`
- **修改类型**: 新增
- **修改内容**: GitHub 私有仓库 rhine311014/Quartz 设为 origin，main 跟踪 origin/main（未推送，由用户推送）；`.gitattributes` 仓库内统一 LF，ps1/bat/cmd 保持 CRLF，图片与模板文件标为 binary
- **关联功能**: 仓库配置

### 17:11 - S0-a 收尾：残余 Minor 记录与计数同步
- **修改文件**: `docs/验收记录-S0a.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 验收记录追加终审修复波复审的三条残余 Minor（第 22 到 24 条，已裁定不再开修复波）；HANDOFF 测试计数 24 改 29；整树全量跑 `scripts/run_tests.ps1` 得 RESULT total=29 passed=29 failed=0
- **关联功能**: 工程底座 S0-a 收尾

### 16:49 - S0-a 终审修复波
- **修改文件**: `src/00工程底座/BoundedQueue.h`, `src/00工程底座/ObjectPool.h`, `src/00工程底座/ByteBlockPool.h`, `src/00工程底座/ByteBlockPool.cpp`, `src/00工程底座/SpscRingQueue.h`, `src/00工程底座/Paths.h`, `src/00工程底座/Foundation.cpp`, `src/tests/TestBoundedQueue.cpp`, `src/tests/TestObjectPool.cpp`, `src/tests/TestByteBlockPool.cpp`, `src/tests/TestSpscRingQueue.cpp`, `src/tests/TestClockPaths.cpp`, `src/tests/TestSmoke.cpp`, `scripts/run_tests.ps1`, `README.md`, `docs/验收记录-S0a.md`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`
- **修改类型**: 修改
- **修改内容**: clear() 唤醒阻塞生产者并计丢弃；stop() 关闭语义（push 拒绝、pop 取完再 false）；reset 抛异常仍归还；~ObjectPool 告警；fromData 像素指针反查块；生命周期与不可移动前置条件注释；超时瞬间有帧不报假超时；roundUpPow2 上界；版本号单一真值；脚本恢复工作目录；新增 5 项测试，累计 29 项通过
- **关联功能**: 工程底座 S0-a 终审

### 16:12 - S0-a 计划原文按执行裁定修正
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md`
- **修改类型**: 修改
- **修改内容**: 四处与已落地代码对齐：SPSC 并发测试断言改为丢弃计数等于重试次数并加监视线程；SpscRingQueue::size() 改为先读读指针再读写指针并钳到容量；TestSpscRingQueue 补 `<atomic>` 与 `<QtGlobal>`；run_tests.ps1 改用 $exeArgs、去掉 2>&1、取首行再匹配汇总
- **关联功能**: 工程底座 S0-a（执行账本 Ruling 6/7/8/9）

### 15:32 - S0-a Task 7：跑测试脚本、验收记录与文档收尾
- **修改文件**: `scripts/run_tests.ps1`, `docs/验收记录-S0a.md`, `README.md`, `HANDOFF.md`, `CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: run_tests.ps1 编译并跑 doctest、按汇总行解析条数并以失败数为退出码；S0-a 验收记录（24 项全绿，含遗留 Minor 清单）；README 状态改为 S0-a 完成并新增「怎么编与怎么跑测试」一节；HANDOFF 指向 S0-b；顶层 CMakeLists.txt 设 CMAKE_RUNTIME_OUTPUT_DIRECTORY 让 exe 与 DLL 统一落到 build/<配置>/（VS 生成器默认把子目录 target 放到 build/src/<子目录>/<配置>/，脚本与计划约定的路径依赖此项）
- **关联功能**: 工程底座 S0-a 收尾

### 15:19 - S0-a Task 6：固定块内存池与 RAII 守卫
- **修改文件**: `src/00工程底座/ByteBlockPool.h`, `src/00工程底座/ByteBlockPool.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestByteBlockPool.cpp`
- **修改类型**: 新增
- **修改内容**: 一次性 _aligned_malloc 连续区并清零、块大小取整到 64 的倍数、空闲索引栈后进先出、归还三重校验拒绝外来与重复归还、不自动扩容、统计含峰值与失败次数；ByteBlockGuard 离开作用域自动归还；新增 5 项测试，累计 24 项通过
- **关联功能**: 工程底座（设计文档 §4.3，博主课时 2）

### 15:07 - S0-a Task 5：对象池与 RAII 句柄
- **修改文件**: `src/00工程底座/ObjectPool.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestObjectPool.cpp`
- **修改类型**: 新增
- **修改内容**: ObjectPool<T> 模板：工厂创建、空闲栈后进先出、preheat 预热、归还时 reset、拒绝外来与重复归还、峰值与失败计数、不自动扩容；PoolHandle 离开作用域自动归还；新增 6 项测试，累计 19 项通过
- **关联功能**: 工程底座（设计文档 §4.3）

### 14:51 - S0-a Task 4：有界阻塞队列
- **修改文件**: `src/00工程底座/BoundedQueue.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestBoundedQueue.cpp`
- **修改类型**: 新增
- **修改内容**: QMutex 加 QWaitCondition 的有界队列：DropOldest/DropNewest/Block 三种满队列策略、帧龄上限过期清除、推入/取出/丢弃/过期/峰值/帧龄六项统计、stop 唤醒、pop 超时用 QDeadlineTimer；新增 6 项测试，累计 13 项通过
- **关联功能**: 工程底座（设计文档 §4.1）

### 14:43 - S0-a Task 3 修复：size() 钳到容量
- **修改文件**: `src/00工程底座/SpscRingQueue.h`
- **修改类型**: 修改
- **修改内容**: 两次原子读不是同一瞬间的快照，先读 read 只能保证差值不为负，两次读之间消费者取走再生产者补上会让差值超过容量；size() 结果再钳到容量，注释写明只供显示的近似语义；并发监视线程测试连续三次通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:39 - S0-a Task 3 修复：size() 并发回绕
- **修改文件**: `src/00工程底座/SpscRingQueue.h`, `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 修改
- **修改内容**: size() 改为先读读指针再读写指针，利用「写指针任何时刻不小于读指针」的不变量避免并发下差值回绕；并发测试加第三个监视线程验证 size() 不超过容量
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:22 - S0-a Task 3 修复：并发测试的丢弃计数断言
- **修改文件**: `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 修改
- **修改内容**: 生产者重试时每次失败的 push 按契约计一次丢弃，原断言 `droppedCount()==0` 与契约矛盾；改为断言丢弃计数等于生产者实际重试次数，连续三次运行稳定通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:19 - S0-a Task 3：SPSC 无锁环形队列
- **修改文件**: `src/00工程底座/SpscRingQueue.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 新增
- **修改内容**: 单生产者单消费者无锁环形队列：容量向上取整为 2 的幂、读写索引各占一条缓存行、acquire/release 内存序、满即返回 false 并计数；C4324 只在该类范围内关闭；新增 4 项测试，累计 7 项通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:11 - S0-a Task 2：单调时钟与运行期路径
- **修改文件**: `src/00工程底座/Clock.h`, `src/00工程底座/Paths.h`, `src/00工程底座/Paths.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestClockPaths.cpp`
- **修改类型**: 新增
- **修改内容**: nowUs() 单调微秒时钟；Paths 根目录派生 config/logs/recipes/plugins 子目录，测试可改根，ensureDir 建目录；新增 2 项测试，累计 3 项通过
- **关联功能**: 工程底座（设计文档 §4）

### 14:07 - S0-a Task 1：CMake 骨架与 doctest 测试框架
- **修改文件**: `CMakeLists.txt`, `CMakePresets.json`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/Foundation.h`, `src/00工程底座/Foundation.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestMain.cpp`, `src/tests/TestSmoke.cpp`
- **修改类型**: 新增
- **修改内容**: 顶层 CMake（C++20、三个统一宏、MSVC 选项、Qt6::Core）、vs2026/debug/release/unit 四个 preset、quartz_foundation 静态库、quartz_tests 可执行（doctest，POST_BUILD 拷 Qt6Core DLL）、冒烟测试 1 项通过
- **关联功能**: 工程底座骨架（提交 8626ec1）

### 13:46 - S0-a 实施计划：骨架、队列与池
- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md`
- **修改类型**: 新增
- **修改内容**: 7 个任务、逐步骤含完整代码与测试：CMake 骨架与 doctest 框架、Clock 与 Paths、SpscRingQueue、BoundedQueue、ObjectPool、ByteBlockPool（固定块内存池）、跑测试脚本与验收记录。执行前置：vcpkg 安装 doctest（需联网，待用户同意）、git init 与提交授权。WorkerHost、Logger、Watchdog、CrashGuard 归 S0-b 计划
- **关联功能**: 工程底座（设计文档 §4）

### 13:35 - 相机与检测工具改为动态库
- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `README.md`, `src/01视觉内核/README.md`, `src/06检测工具/README.md`, `src/03相机/README.md`
- **修改类型**: 修改
- **修改内容**: 决策 D9：每个算子一个 DLL，运行时从 `plugins/tools/` 加载，改一个算子只编它自己；新增 `quartz_abi.dll` 装跨 DLL 契约，`quartz_vision` 改为普通静态库；新增 §5.7 工具插件 ABI（指纹、注册反转、加载流程、虚表规则、主从插件清单比对）；S0 与 S1 切片内容同步调整；「算子插件」从 v1 不做移为 v1 必做，热替换明确不做
- **关联功能**: 插件架构

### 13:25 - 项目立项与架构设计文档
- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `README.md`, `HANDOFF.md`, `DEVLOG.md`, `.gitignore`, `src/*/README.md`（11 个源码目录各一份）
- **修改类型**: 新增
- **修改内容**: 建立编号中文目录树（00工程底座 到 10应用 加 tests）；落盘架构设计全文：按博主「先瞳编码」三阶段分层，HALCON 为核、OpenCV 辅助，内核 DAG，工位工具链列表加属性表，主从架构，容错三层，交付切片 S0 到 S7，四处留给用户的决策；每个源码目录写明放什么文件。**仓库尚无任何代码，未 git init。**
- **关联功能**: 项目立项（决策 D1 到 D8 见设计文档 §1.3）
