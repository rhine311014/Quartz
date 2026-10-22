# A · 窗口层级审核报告

> 审核对象：`E:\DevelopmentTools\Quartz\.claude\worktrees\q16-tools`（分支 worktree-q16-tools，HEAD bde6a79，含 Q17 工具面板化）
> 审核方式：只读。逐个 Grep `exec()` / `open()` / `show()` / `QMessageBox::` / `QFileDialog::` / `QInputDialog::` / `QColorDialog::` / `new Q*Dialog` / `: public QDialog` / `Qt::Window` / `QMainWindow`，再顺调用链到按钮。
> 层级定义：主窗口 RunWindow = 第 1 级；从主窗口弹出 = 第 2 级；依此类推。**按用户眼睛看到的叠放层数计**（例如口令框父窗口传的是主窗口，但弹出时下面还压着两层模态框，就按第 4 级算）。
> 使用频率是我按功能性质做的**判断**（常用 = 每班 / 每次调机都会碰；中 = 换型、新品导入、调相机时碰；偶尔 = 每月级），不是统计数据。
> 改动量：小 = 1–2 个文件、约 100 行以内；中 = 3–5 个文件、100–400 行；大 = 6 个文件以上或 400 行以上。

---

## 0. 深链总表

| # | 功能 | 最深 | 路径（每级的打开点） | 使用频率 | 压平建议 | 改动量 |
|---|---|---|---|---|---|---|
| 1 | 配方对比后把参数写进其它配方 | **5** | 主窗口 →「配方…」配方管理 `RunWindow.cpp:825` →「与正在跑的对比」`RecipeDiffDialog` `RunWindow.cpp:1098` →「把勾选的 A 值写入其它配方…」`RecipePushDialog` `RunWindow.cpp:1121` → 结果框 `RecipePushDialog.cpp:109` | 偶尔 | 配方管理改两栏（左列表｜右对比结果），推送目标做成右栏底部勾选条，结果写状态行，不再弹框 | 中-大 |
| 2 | 配方另存为 / 重命名 / 保护 / 对比要口令 | 3（另存为后再问一次也是 3） | 主 → 配方管理 → `QInputDialog` `RunWindow.cpp:983/1026`、问切换 `:1006`、口令框 `ProtectionDialogs.cpp:17`（经 `RunWindow.cpp:876` 连弹 2–3 个、经 `:1077` 1 个）、失败框 `:957/972/989/1032/1056/1073` | 中（新品导入、换型前） | 列表项就地改名（行内编辑框），另存为改成列表顶部一行输入框 +「另存」；保护做成折叠区（口令两栏就地填）；「要切过去吗」改成行内横幅按钮 | 中 |
| 3 | 存储与存图（导出检测记录、改数据根、清理确认） | **4** | 主 →「系统设置」`SettingsDialog` `main.cpp:1215` →「存储与存图…」`StorageSettingsDialog` `main.cpp:1216→1182` → 文件框 `StorageSettingsDialog.cpp:101/309` / 确认框 `:338/:495/:505` | 中低（质量部门导数据、扩盘） | 系统设置改成页签对话框（常规｜存储与存图｜用户｜日志与诊断），存储做成其中一页；底栏「存图」格直达这一页 | 中 |
| 4 | 用户管理（加人、改角色、重置口令） | **4**（另有第 3 级登录框） | 主 → 系统设置 → [非管理员时登录框 `main.cpp:1219→1307`] →「用户管理…」`UserManagerDialog` `main.cpp:1220` →「添加…」小框 `UserManagerDialog.cpp:23` / 改角色 `:131` / 重置口令 `:147` | 偶尔 | 用户页：表格上方一行内联「用户名 / 角色 / 口令 / 添加」，角色列直接是下拉，重置口令在右侧就地填 | 小-中 |
| 5 | 查看日志 | 3 | 主 → 系统设置 →「查看日志…」`LogViewerDialog` `main.cpp:1226` | 偶尔 | 并进系统设置的「日志与诊断」页（`LogViewerDialog.cpp` 只有 27 行） | 小 |
| 6 | 模板设置窗口里的定限 / 定公差 / 标准形状建模 / 选字段 / 多键选择 / 换图 / 模板包 | 3 | 主 →「模板设置」/ 左栏双击 / 图集双击 → `NodeSetupWindow` `main.cpp:1019`、`:781` →「按图集」`JudgePage.cpp:154`、「±」定公差 `JudgePage.cpp:221`、「用标准形状建模（Mark 点）」`NodeSetupWindow.cpp:2178`、规则页「插入字段」`NodeSetupWindow.cpp:270→FieldPickerDialog.cpp:30`、设定页「选…」/多键 `PropertyPanel.cpp:128`、换图 `NodeSetupWindow.cpp:995`、存/装模板 `:2125/:2142`、改名模板 `:1895` | **常用**（生产态改模板、调机定上下限） | 退役节点设置窗口：入口改走已有的就地模板页 / 调机工作区；判定页两个小框改成行内；只在这个窗口里有的页（规则 / 穴位 / 输出 / 模板包）挪进工具工作区说明栏 | 大（可分 3 段） |
| 7 | 设备窗口里的绑工位 / 导入采集序列 / 通讯选文件 / 删实例 | 3 | 主 →「设备」`DeviceWindow` `main.cpp:1759` → `QInputDialog::getItem` `DeviceWindow.cpp:640`、导入 `:1538` → 覆盖确认 `:1541`、重装失败 `:1676`、通讯页选文件 `CommPage.cpp:702-703`、删实例 `CommPage.cpp:996` | 中（调相机、加相机） | 设备窗口改成调机态子页（同模板制作 / 精度体检 / 界面设计）；绑工位改成相机行里的下拉 | 中 |
| 8 | 对位窗口里的删除 / 导入，以及「改模板 ▾」跳回主窗口 | 3 + 跨窗跳 | 主 →「对位」`AlignWindow` `main.cpp:1826` → 删除确认 `AlignWindow.cpp:655`、选目录 `:1055`、导入确认 `:1062`；「改模板 ▾」`AlignWindow.cpp:612` → `main.cpp:2232` → 主窗口 `RunWindow.cpp:1191-1222`（`raise()` 主窗口，对位窗口留在后面） | 偶尔-中 | 对位窗口改成调机态子页，「改模板」就变成同窗切页，不再跨窗 | 中 |
| 9 | 标定向导里选图集目录 / 板描述文件 | 3 | 主 →「标定」`CalibWizard` `main.cpp:1657` → `CalibWizard.cpp:232/246` | 中 | 第 3 级只是系统文件框，可以不动；若一并做子页，同第 7 条 | 小（建议不动） |
| 10 | 生产画面「对话框按钮」开视图对话框 | **不封顶** | 主 → `ViewDialog` `RunWindow.cpp:2381` → 对话框里的对话框按钮再开一层（父取上一层 `RunWindow.cpp:2379`）→ … | 看客户怎么设计 | 对话框里再开改成同窗替换内容 +「‹ 返回」，或设计页不允许往对话框视图里放对话框按钮，封顶 2 级 | 小-中 |
| 11 | 进调机 / 生产态改模板 / 改 BV 模板 / 精度体检 / 看工步追踪的闸门 | 2 级，但**最多 5 个框连弹** | 「调机」`RunWindow.cpp:454` → 登录框 `main.cpp:1307` → 弱口令提醒 `main.cpp:1261` → 改口令 `main.cpp:1288` → 方案口令 `RunWindow.cpp:462→1587→ProtectionDialogs.cpp:17` → 接管确认 `RunWindow.cpp:3430` | **常用**（每班进调机） | 合成一个「进调机」闸门框：账号口令 + （受保护时）方案口令 + （受控时）接管勾选 + 弱口令就地改，一次填完 | 中 |

说明：第 11 条不是嵌套，是串行。但对用户来说就是「点一下调机，前后弹四五个框」，和「一个功能三四级窗口」是同一种感受，所以放进总表。

---

## 1. 打开关系树（主窗口起）

```
L1 RunWindow（QMainWindow，无边框全屏 main.cpp:2774-2775）
├─ 顶栏
│  ├─「配方…」(TopBar.cpp:87) → L2 配方管理 QDialog (RunWindow.cpp:825, exec 模态)
│  │   ├─「另存为新配方…」→ L3 QInputDialog (:983) → L3 问「现在切过去吗」(:1006) / 失败框 (:989)
│  │   ├─「重命名…」→ L3 QInputDialog (:1026) / 失败框 (:1032)
│  │   ├─「删除」→ L3 确认 (:1050) / 失败框 (:1056)
│  │   ├─「设为缺省」「重新分号」→ 失败时 L3 框 (:957/:972)
│  │   ├─「保护…」→ 菜单 (:864) → L3 口令框 ×2–3 连弹 (:876 → ProtectionDialogs.cpp:93-130 → :17)
│  │   └─「与正在跑的对比」→ [L3 方案口令 (:1077)] → L3 RecipeDiffDialog (:1098, exec)
│  │        ├─ 一行没勾 → L4 提示框 (RecipeDiffDialog.cpp:104)
│  │        └─「把勾选的 A 值写入其它配方…」(RecipeDiffDialog.cpp:96)
│  │             → [L4 方案口令 (RunWindow.cpp:1103, 父=主窗口)] → 无目标 L4 提示 (:1114)
│  │             → L4 RecipePushDialog (:1121, exec) → L5 结果框 (RecipePushDialog.cpp:109)
│  ├─「系统设置」(TopBar.cpp:272) → [登录] → L2 SettingsDialog (main.cpp:1215, 模态)
│  │   ├─「存储与存图…」(SettingsDialog.cpp:79) → L3 StorageSettingsDialog (main.cpp:1216→1182)
│  │   │    ├─ 选数据根 L4 QFileDialog (StorageSettingsDialog.cpp:101)
│  │   │    ├─ 导出 CSV L4 QFileDialog (:309)
│  │   │    ├─ 恢复按天清理 L4 确认 (:338)
│  │   │    └─ 确定时 L4 警告 / 确认清理 (:495/:505)；关后保存失败 L3 (main.cpp:1202)
│  │   ├─「用户管理…」(SettingsDialog.cpp:85) → [L3 登录框 main.cpp:1219→1307 → 弱口令 L3 → 改口令 L3]
│  │   │    → L3 UserManagerDialog (main.cpp:1220)
│  │   │         ├─「添加…」L4 QDialog (UserManagerDialog.cpp:23)
│  │   │         ├─「改角色…」L4 QInputDialog (:131)
│  │   │         └─「重置口令…」L4 QInputDialog (:147)
│  │   ├─「查看日志…」(SettingsDialog.cpp:92) → L3 LogViewerDialog (main.cpp:1226)
│  │   └─「导出诊断包…」→ 结果写在框内标签（不弹框，SettingsDialog.cpp:98-108）
│  ├─「模板设置」(TopBar.cpp:230；生产态可见，调机态有模板制作页时藏 TopBar.cpp:560-575)
│  │   → [登录 RunWindow.cpp:2803] → [方案口令 :2804] → L2 NodeSetupWindow（QMainWindow，无父、非模态，main.cpp:583/1017-1020）
│  │        ├─ 顶条「换图…」L3 QFileDialog (NodeSetupWindow.cpp:995)
│  │        ├─ 建模页「用标准形状建模（Mark 点）」(ModelPage.cpp:138) → L3 QDialog (NodeSetupWindow.cpp:2178) → 失败 L3 (:2242/:2255)
│  │        ├─ 建模页 导出 / 导入模板 → L3 QFileDialog (:2125/:2142) + L3 框 (:2117/:2130/:2146/:2152)
│  │        ├─ 建模页 多模板「重命名」L3 QInputDialog (:1895)、「删除」L3 确认 (:1872)
│  │        ├─ 设定页 PropertyPanel「浏览…」L3 QFileDialog (PropertyPanel.cpp:717-718)、「选…」L3 FieldPicker、多键 L3 QDialog (PropertyPanel.cpp:128)
│  │        ├─ 穴位页「清空」L3 确认 (CavityPage.cpp:310)
│  │        ├─ 规则页「插入字段」L3 FieldPicker (NodeSetupWindow.cpp:270 → FieldPickerDialog.cpp:30)
│  │        ├─ 判定页「按图集」L3 QDialog (JudgePage.cpp:154)、「±」L3 QDialog (JudgePage.cpp:221)
│  │        ├─ 训练失败 L3 警告 (NodeSetupWindow.cpp:818)；区域会话失败 L3 (NodeSetupController.cpp:604/828-861)
│  │        └─ 打开时节点没进方案 → 提示框 (NodeSetupWindow.cpp:700/708，窗口没显示时父=nullptr)
│  ├─「设备」(TopBar.cpp:219，调机态) → L2 DeviceWindow（QWidget+Qt::Window，无父、非模态，DeviceWindow.cpp:179 / main.cpp:1759）
│  │        页签：相机 / 工位 / IO / 运动 / 采集序列 / 通讯（DeviceWindow.cpp:187-195）
│  │        ├─ 绑工位 L3 QInputDialog (:640)
│  │        ├─ 导入采集序列 L3 QFileDialog (:1538) → L3 覆盖确认 (:1541)
│  │        ├─ 重装失败 L3 (:1676)
│  │        └─ 通讯页 选目录/文件 L3 (CommPage.cpp:702-703)、删除实例 L3 (:996)
│  ├─「对位」(TopBar.cpp:225，调机态) → L2 AlignWindow（QWidget+Qt::Window，无父、非模态，AlignWindow.cpp:116 / main.cpp:1826）
│  │        页签：工位 / 品种 / 标定 / 导入 / 运行 / 虚拟对象（AlignWindow.cpp:130-135）
│  │        ├─ 删除对位工位 L3 确认 (:655)
│  │        ├─ 导入页 选目录 L3 (:1055) → 导入确认 L3 (:1062) → [编辑区三选一 FlowEditController.cpp:2450，经 AlignWiring.cpp:211，父=主窗口，待核]
│  │        └─ 位置表「改模板 ▾」(:612) ⇒ 跳回 L1 主窗口编辑区（RunWindow.cpp:1191-1222），可能顺带弹登录 / 方案口令 / 接管
│  ├─「标定」(TopBar.cpp:214，调机态) → L2 CalibWizard（模态，多步 QStackedWidget，main.cpp:1657）→ L3 QFileDialog (CalibWizard.cpp:232/246)
│  ├─ 版本 chip (TopBar.cpp:34) → L2 AboutDialog (RunWindow.cpp:517)
│  ├─「登录」(TopBar.cpp:269) → L2 LoginDialog (main.cpp:1360 → LoginDialog.cpp:77) → L2 弱口令框 (main.cpp:1261) → L2 ChangePasswordDialog (main.cpp:1288) → L2 失败框 (:1296)（串行）
│  ├─「调机」(RunWindow.cpp:454) → 串行：登录 → 弱口令 → 改口令 → 方案口令 (:462) → 接管确认 (:467→3430) → 再一次登录 (:3440)
│  ├─ 配方下拉 → [编辑区三选一 FlowEditController.cpp:2439→2450] → L2 切换确认 (RunWindow.cpp:737)
│  ├─ 运行态 chip → 菜单 (RunWindow.cpp:3290) →「停机」[登录] → L2 确认 (:3346)；「接管」[登录 :3393]；命令失败 L2 (:3363)
│  ├─「退出」→ L2 确认 (RunWindow.cpp:493)
│  └─「界面」→ 调机态子页 UiDesignerPage（就地）→ L2 QFileDialog (UiDesignerPage.cpp:302/321)、L2 QColorDialog (UiPropertyPanel.cpp:315)、L2 QFileDialog (UiPropertyPanel.cpp:532)
├─ 中央区 / 面板
│  ├─ 检查项表双击 (CheckItemTable.cpp:56) → [登录 RunWindow.cpp:3725] → L2 LimitEditDialog (RunWindow.cpp:3783)
│  ├─ 左栏 RailBar 双击 / 回车 (RunWindow.cpp:372) → 同「模板设置」→ L2 NodeSetupWindow
│  ├─ 格子右键「弹出到独立窗口」(StationTile.cpp:170-171) → L2 StationPopOut（Qt::Window，父=主窗口，RunWindow.cpp:4466-4470）
│  ├─ SPC 面板「弹出」(SpcPanel.cpp:35/74) → L2 SpcPanel 大窗（Qt::Window，RunWindow.cpp:232-237）
│  ├─ 生产画面对话框按钮 → L2 ViewDialog (RunWindow.cpp:2381) → L3 ViewDialog → …（不封顶）
│  ├─ 格子「改模板」/模板状态双击/看板模板行 (RunWindow.cpp:333-335) → 就地模板页精简态（不弹窗，RunWindow.cpp:4824-4859；只弹登录 / 方案口令）
│  └─ 报警确认 (AlarmPanel.cpp:53/66) → [登录]
└─ 调机态工作台（FlowEditController 部件，非窗口 main.cpp:802-810）
   ├─ 编辑区顶栏「添加工具…」(EditorToolBar.cpp:126-128) → L2 ToolPicker (FlowEditController.cpp:234 → ToolPicker.cpp:115)
   ├─ 工具面板 文字页签（多行 / JSON）→ L2 QDialog (ToolWorkspace.cpp:1051)
   ├─ 工具面板 路径页签 → L2 QFileDialog (ToolWorkspace.cpp:1093-1094) / L2 QInputDialog (:1103)
   ├─ 工具面板 引用页签 → L2 FieldPicker (ToolWorkspace.cpp:1119)
   ├─ 工具流程 改名 → L2 QInputDialog (FlowCanvas.cpp:792) → L2 改名确认 (FlowEditController.cpp:318)（串行）；改群组名 L2 (:2017)
   ├─「试跑真发」→ L2 登录复核 (FlowEditController.cpp:3708) → L2 确认 (:3714)（串行）
   ├─ 图像源 · 图集页「选目录…」L2 QFileDialog (ImageSetPanel.cpp:102)；**双击一行 → L2 NodeSetupWindow** (ImageSetPanel.cpp:62-64 → RunWindow.cpp:265 → main.cpp:764-782)
   ├─ 上下限页签「按图集」→ L2 确认 (LimitSheetPanel.cpp:224)
   ├─ 装配阶段板 机台页「导入工件外形」→ L2 QFileDialog (AsmMachinePanel.cpp:357)
   └─ 掩模 / 负区域就地编辑失败 → L2 警告 (NodeSetupController.cpp:604/828-861，经 FlowEditController.cpp:1351)
启动期：L2 FirstRunGuide (main.cpp:2813)；开机失败框 (main.cpp:1125-1139，open() 窗口模态)；审计不可写 (main.cpp:2805-2809，非模态)；主窗口之前的 critical (main.cpp:254/271/296，无父)
```

---

## 2. 深链逐条

### 2.1 配方管理 → 对比 → 写入其它配方 → 结果（5 级）

- **完成的功能**：把正在跑的配方里勾选的参数值，按 A 的值写进同一流程的其它配方文件（B7 后半）。
- **逐级路径**
  1. L1 `RunWindow`，顶栏「配方…」（`TopBar.cpp:87-90`，调机态才露 `TopBar.cpp:594-608`）→ `RunWindow.cpp:809-816` 过调机闸 + 「管理配方」权限 → `showRecipeManager()`。
  2. L2 就地 `QDialog`「配方管理」`RunWindow.cpp:825`，`dlg.exec()` `:1132`，模态。
  3. 点「与正在跑的对比」（`:850`）→ 读盘、可能先弹方案口令（`:1077`，父=配方管理框）→ L3 `RecipeDiffDialog` `:1098`，`exec()` `:1129`，模态。
  4. 点「把勾选的 A 值写入其它配方…」（`RecipeDiffDialog.cpp:96`）→ `setPushFn` 回调 `RunWindow.cpp:1102` → 可能先弹方案口令（`:1103`，父是主窗口，但叠在两层模态框上）→ L4 `RecipePushDialog` `:1121`，`exec()` `:1122`，模态。
  5. 写完 L5 `QMessageBox::information` `RecipePushDialog.cpp:109`。
- **为什么会走到**：多型号共用一个流程、调好一个型号后想把同一参数同步给别的型号。偶尔，但一走就是 5 层。
- **压平建议（具体到本项目）**
  - 配方管理框改成左右两栏：左边就是现在的 `QListWidget`（`:836`），右边一块常驻的「对比」区，把 `RecipeDiffDialog` 的表格部件（`RecipeDiffDialog.cpp` 191 行，本身就是表格 + 底部按钮）拆成 `QWidget` 嵌进去；左边换选中就刷新右边。
  - 右栏底部放推送目标的勾选条（`RecipePushDialog` 114 行，内容就是目标勾选列表 + 写入），「写入」结果写进右栏底部状态行，不弹 `information`。
  - 方案口令那一下保留，但做成右栏顶部的一行口令输入（`ProtectionDialogs.cpp` 的 `ProtectionPasswordFn` 本来就是可注入的，`SolutionGate::requireFor` 第 41 行已经走注入的 `m_fnPassword`），就不用再叠框。
  - 结果：最深 2 级（配方管理本身），删除确认留一个第 3 级确认框。
  - 更进一步：配方管理做成调机态子页（与「模板制作」同一种挂法，`TopBar.cpp:239-257` 的子页按钮 + `RunWindow::placeSetupLayout` 的盖页逻辑 `RunWindow.cpp:2936-2962`），那就是 1 级。
- **代价**：中-大。`RunWindow.cpp:821-1152`（约 330 行搬成一个新部件）、`RecipeDiffDialog.cpp/.h`、`RecipePushDialog.cpp/.h` 改成部件、`ProtectionDialogs` 不用改。注意 `:1008-1016` 那段「另存为之后关框再切」的规避：做成子页后换型会在子页底下重铺主窗口部件，要按 `rebuildForNewSolution` 重新核一遍。

### 2.2 配方管理里的另存为 / 重命名 / 保护（3 级）

- **路径**：L2 配方管理 →「另存为新配方…」`QInputDialog` `RunWindow.cpp:983` → 成功后再问「要切过去吗」`:1006`；「重命名…」`:1026`；「保护…」菜单 `:864` → `applyProtectionAction` `:876` → `ProtectionDialogs.cpp:93/98`（设口令连弹 2 个）或 `:110/115/118`（改口令连弹 3 个）。
- **频率**：中（新品导入就要另存为）。
- **压平**：列表上方一行「新配方名 [____] [另存为]」；重命名用列表项的行内编辑（`QListWidgetItem` 加 `Qt::ItemIsEditable`，或照 `ToolWorkspace.cpp:1069` 的 `WsInlineEdit` 盖在行上）；保护做成框底部的折叠区，口令 / 再输一次两个密码框就地填，`applyProtectionAction` 注入一个从这两个框取值的 `ProtectionPasswordFn`；「要切过去吗」改成成功后列表上方一条横幅 +「切到它」按钮。
- **代价**：中（同 2.1 的文件，可一起做）。

### 2.3 系统设置 → 存储与存图 → 文件框 / 确认（4 级）

- **路径**：L1 顶栏「系统设置」`TopBar.cpp:272-275` → `RunWindow.cpp:510-513`（「系统设置」权限）→ `main.cpp:1214` → L2 `SettingsDialog`（`setModal(true)` `SettingsDialog.cpp:21`，`exec()` `main.cpp:1246`）→「存储与存图…」`SettingsDialog.cpp:79-82` → `main.cpp:1216` → `openStorageDialog(&dlg)` `main.cpp:1175` → L3 `StorageSettingsDialog`（`main.cpp:1182`，`exec()` `:1197`，模态，内部本身已有页签）→ L4 文件框 `StorageSettingsDialog.cpp:101`（选数据根）、`:309`（导出 CSV）、确认 `:338`（恢复按天清理）、`:495/:505`（确定时）。
- **同一功能第二个入口**：底栏「存图」格 `RunWindow.cpp:348` → `main.cpp:1213` → 同一个 `openStorageDialog(&window)`，这时是 L2，子框是 L3。**同一个框两个深度。**
- **频率**：中低。
- **压平**：`SettingsDialog`（187 行，现在是一列复选框 + 四颗「…」按钮）改成 `QTabWidget` 对话框：常规 ｜ 存储与存图 ｜ 用户 ｜ 日志与诊断。把 `StorageSettingsDialog` 的页签内容抽成 `QWidget`（它的确定 / 取消语义与 accept 时的确认要保留：可以放在「存储与存图」页底部自己的「保存」按钮上，或者整框确定时一起交）。底栏「存图」格改成打开系统设置并 `setCurrentIndex` 到存储页。文件框是系统框，留在第 3 级即可。
- **代价**：中。`SettingsDialog.cpp/.h`、`StorageSettingsDialog.cpp/.h`（511 行，主要是改基类与 accept 流程）、`main.cpp:1175-1247`（接线）、`RunWindow.cpp:348`（底栏入口）。

### 2.4 系统设置 → 用户管理 → 小框（4 级，外加第 3 级登录框）

- **路径**：L2 `SettingsDialog` →「用户管理…」`SettingsDialog.cpp:85-87` → `main.cpp:1218-1222`：先 `require(ManageUsers)`（工程师进来时弹 L3 登录框 `main.cpp:1307`，弱口令时再串 L3 提醒 `:1261` 与 L3 改口令 `:1288`）→ L3 `UserManagerDialog`（`:1220`，`exec()` `:1221`）→ L4「添加…」就地 QDialog `UserManagerDialog.cpp:23`、「改角色…」`:131`、「重置口令…」`:147`。
- **频率**：偶尔（上线初期、人员变动）。
- **压平**：并成系统设置的「用户」页（`UserManagerDialog.cpp` 155 行）：表格上方一行「用户名 / 角色下拉 / 口令 / 添加」，角色列直接放下拉（改了就生效、记审计，与 `onSetRole` 同一条写法），选中行后右侧出「新口令 [____] [重置]」。登录框那一层：进系统设置时就要求管理员（或页签对非管理员显示「需要管理员」+ 登录按钮），不在点按钮时再叠一层。
- **代价**：小-中（`UserManagerDialog.cpp`、`main.cpp:1218-1222`）。

### 2.5 模板设置窗口（NodeSetupWindow）及其第 3 级子框

- **完成的功能**：单节点设置台——建模（ROI、训练、掩模、负区域、标准形状、模板包导入导出、多模板清单）、设定（参数）、区域、穴位、规则（计算节点）、判定（上下限、按图集、定公差）、输出。页签见 `NodeSetupWindow.cpp:211-292`；顶条按钮 `NodeSetupBar.cpp:47-100`（换图… / 抓当前帧 / 试跑一帧 / 运行到此 / 确定 / 取消 / 关闭）。
- **窗口性质**：`QMainWindow`，**无父窗口、非模态**（`main.cpp:583` 构造时不给父）；主窗口是无边框全屏（`main.cpp:2774-2775`），点一下主窗口它就可能被盖到后面（待核：Windows 上无父顶层窗口与全屏主窗口的叠放）。
- **入口（三条，都弹这同一个窗口）**
  1. 顶栏「模板设置」`TopBar.cpp:230-235` → `RunWindow.cpp:554` → `requestNodeSetup` `:2784-2810`（「改参数」权限 `:2803` + 生产态方案口令 `:2804`）→ `emit nodeSetupRequested` `:2809` → `main.cpp:1017-1020` → `setup.open(...)`。生产态常驻可见；调机态有模板制作页时藏起（`TopBar.cpp:560-575`）。
  2. 生产画面左栏节点行双击 / 回车：`RunWindow.cpp:372` → 同一个 `requestNodeSetup`。
  3. **调机态**「图像源 · 图集」页双击一行：`ImageSetPanel.cpp:50`（提示文字就写着「拿这张图打开节点设置窗口」）、`:62-64` → `RunWindow.cpp:265` → `main.cpp:764-782`。这一条不过任何权限门（调机态里已经是工程师），但它是**调机态里弹独立窗口**。
- **第 3 级**：判定页「按图集」`JudgePage.cpp:132-136 → 154`、「±」`JudgePage.cpp:120 → 221`；建模页「用标准形状建模（Mark 点）」`ModelPage.cpp:138` → `NodeSetupWindow.cpp:2172-2218`；规则页「插入字段」`NodeSetupWindow.cpp:265-277`；设定页「选…」与多键选择 `PropertyPanel.cpp:126-181`、「浏览…」`PropertyPanel.cpp:717-718`；换图 `NodeSetupWindow.cpp:995`；模板包 `:2125/:2142`；改名 / 删模板 `:1895/:1872`；训练失败 `:818`；区域会话失败 `NodeSetupController.cpp:604/828-861`；穴位清空 `CavityPage.cpp:310`。
- **频率**：常用。生产态改模板走入口 1/2；调机定上下限会进判定页的两个小框。
- **为什么要先压**：① 用户 09-30 已定「模板 ROI 框选 / 训练 / 掩模都在主界面就地做、不弹窗」，这个窗口恰好就是一个专门做 ROI / 训练 / 掩模的独立窗口；② 同一件事主界面已经有就地版本（调机态「模板制作」子页、生产态格子「改模板」就地精简态 `RunWindow.cpp:4824-4859`、工作台就地训练 `FlowEditController::trainInline`），用户从不同入口进来会看到两套界面；③ `main.cpp:1006-1008` 的注释说「设置窗口只剩 ② 运行画面顶栏『模板设置』/ 生产态左栏双击这一个入口」，实际还有第三个入口（图集双击 `main.cpp:764`），注释已过时。
- **压平建议（分三段，各自可交付）**
  - **P1 入口改道（小-中）**：`RunWindow::requestNodeSetup`（`RunWindow.cpp:2784`）里，模板类节点（判据同 `TemplateList` / 规格里有没有 `refImage`）直接走 `openInPlaceTemplate(strStation, strNode)`（生产态精简模板页，已有权限 + 口令 + 审计）；非模板节点走与 `openBvTemplateEditor` / `openAsmTraceRun` 同款的「过闸 → 切调机态 → `m_pFlowEditor->focusNode`」（`RunWindow.cpp:1191-1222` 是现成样板）。图集双击（`main.cpp:764-782`）改成「把这张图钉进编辑区预览并运行到当前节点」（编辑器已有 `pinPreview`，README 第 224 行），不再 `setup.open`。
  - **P2 判定页两个小框改行内（小）**：`JudgePage.cpp:145-255` 约 110 行。「按图集」与「±」都只有一个数值框 + 写入；改成点按钮后在该行下方展开一行「边距 [10.0 %] [写入] [取消]」或用 `QMenu` + `QWidgetAction` 做锚在按钮上的小浮层。顺便与调机态上下限页签的「按图集」（`LimitSheetPanel.cpp:224` 用的是确认框、没有边距可调）统一成一份实现。
  - **P3 只在这个窗口里有的页挪走（大）**：规则 `RulesPage`、穴位 `CavityPage`、输出 `OutputPage`、标准形状、模板包导入导出、多模板清单——在 `09界面` 里只被 `NodeSetupWindow.cpp` 用（Grep 证实）。Q17 的工具工作区有说明栏 `addSidePage` / `setSidePageShown`（README 第 222 行），这几页本来就是 `QWidget`，可以挂成说明栏页签；`NodeSetupWindow.cpp` 里给它们的胶水（`setSaveFn` / `runCavityJob` / `applyCavities` / `onStandardShape` / `onExportTemplate` 等）搬进 `FlowEditController`。三段做完，`NodeSetupWindow`（2479 行）可以退役，`main.cpp` 里五条 paramCommitted 互刷（`main.cpp:1024-1041`）也随之消失。
- **代价合计**：大（P1 小-中、P2 小、P3 大）。

### 2.6 设备窗口 / 对位窗口（第 2 级独立窗口 + 第 3 级子框 + 跨窗跳）

- **设备**：顶栏「设备」`TopBar.cpp:219-221` → `RunWindow.cpp:542-546`（调机闸 + 「设备设置」权限）→ `main.cpp:1759` → `DeviceWindow::open()` `DeviceWindow.cpp:235-242`。`QWidget(pParent, Qt::Window)` `DeviceWindow.cpp:179`，组合根不给父（`main.cpp:1758`），非模态。六个页签 `DeviceWindow.cpp:187-195`。第 3 级：绑工位 `:640`、导入采集序列 `:1538 → :1541`、重装失败 `:1676`、通讯页 `CommPage.cpp:702-703`、`:996`。
- **对位**：顶栏「对位」`TopBar.cpp:225-227` → `RunWindow.cpp:548-552` → `main.cpp:1826` → `AlignWindow::open()` `AlignWindow.cpp:206-211`。`AlignWindow(AlignHooks, QWidget* pParent = nullptr)`（`AlignWindow.h:50`），非模态。六个页签 `AlignWindow.cpp:130-135`。第 3 级：`:655`、`:1055`、`:1062`。位置表「改模板 ▾」`AlignWindow.cpp:612` → `main.cpp:2232` → `RunWindow::openBvTemplateEditor` `RunWindow.cpp:1191-1222`：过两道权限、方案口令、接管确认后**把主窗口 `raise()` 到前面**（`:1221`），对位窗口留在后面——这是「从设置窗口跳回主窗口」的跨窗跳。
- **频率**：设备中（调曝光、加相机）；对位偶尔-中。
- **压平**：两者都改成调机态子页。项目里已有现成挂法：模板制作（页 1）、精度体检（`setSetupPage(3)` `RunWindow.cpp:1540`）、界面设计（第 4 号子页，`main.cpp:2752`）。做法：两个类的构造去掉 `Qt::Window`，组合根改成 `window.setDevicePage(&deviceWin)` / `setAlignPage(&alignWin)` 之类，顶栏「设备」「对位」改成切子页；`main.cpp:1773-1778`、`:2285-2290`「回生产态 / 降权就关窗」改成「离开子页就停预览」。绑工位的 `QInputDialog::getItem` 改成相机行里的下拉。对位「改模板」变成同窗切到工作台，不再 `raise()` 另一个窗口。
- **注意**：设备窗口里有原生 HALCON 视图（`DeviceWindow.cpp:724` 一带），子页只在构造时挂一次父，不来回换父，避开 `RunWindow.cpp:297-300` 说的重挂父黑屏问题；离开子页要收预览（`main.cpp:1771-1772` 的理由）。
- **代价**：中。`DeviceWindow.cpp:179`、`AlignWindow.cpp:116`、`main.cpp:1758-1831/2283-2290`、`RunWindow` 子页切换、`TopBar` 两颗按钮。

### 2.7 生产画面对话框按钮的嵌套（不封顶）

- **路径**：生产画面里客户在界面设计页摆的「对话框按钮」`DialogButtonWidget` → `RunWindow::onDialogButton` `RunWindow.cpp:2350-2367` → `openViewDialog` `:2370-2398` → `new ViewDialog(..., pParent)` `:2381`。父窗口：在对话框里点的就叠在那个对话框上（`:2379`，注释「对话框里开的：叠在那个对话框上（嵌套…）」）。模态性可配（`ViewWidgets.cpp:181`：`WindowModal` 或 `NonModal`）。
- **问题**：深度由客户的设计决定，代码不设上限；客户一不小心就能做出四五层。
- **压平**：二选一。① 对话框里再点对话框按钮时，不新开，而是在当前 `ViewDialog` 里换内容，标题栏加「‹ 返回」（视图栈）；② 设计页（`UiCatalog` / `UiEditSession` 的校验）不允许在「对话框视图」里摆对话框按钮，封顶 2 级。
- **代价**：小-中（`RunWindow.cpp:2370-2398`、`ViewWidgets.cpp`，或 `UiEditSession` 加一条校验）。

### 2.8 进调机等操作的串行闸门（2 级，最多 5 连弹）

- **路径**（点顶栏「调机」`RunWindow.cpp:454-480`）：① `require(EnterSetup)` `:456` → 登录框 `main.cpp:1305-1312 → LoginDialog.cpp:77`；② 口令等于用户名时弱口令框 `main.cpp:1261-1275`；③ 选「现在修改」→ `ChangePasswordDialog` `main.cpp:1288`（失败再一个 `:1296`）；④ 方案受保护 → 方案口令 `RunWindow.cpp:462 → 1587 → ProtectionDialogs.cpp:17`；⑤ 产线受 PLC 控制 → 接管确认 `RunWindow.cpp:467 → 3430`，确认后还要再过一次 `require(TakeOverLine)` `:3440`。
- 同一串闸门还出现在：生产态「模板设置」（`:2803-2804`）、对位「改模板」（`:1199-1207`）、精度体检（`:1524-1533`）、看工步追踪（`:4785-4790`）、生产态改模板（`:4845-4849`）。
- **频率**：常用（每班第一次进调机）。
- **压平**：抽一个 `enterSetupGate(strWhat)`，一个框里按需出现：账号 / 口令；（`SolutionGate::locked()` 为真时）方案口令；（`m_pLine->remoteControlled()` 时）「进调机时接管产线」说明 + 勾选；登录成功且弱口令时在同一框里展开「新口令 / 再输一次」而不是再弹两个框。上面列出的六处入口都改调它。
- **代价**：中（`LoginDialog.cpp`、`ChangePasswordDialog.cpp`、`main.cpp:1254-1312`、`RunWindow.cpp:454-470/1191-1207/1524-1533/1585/2803-2804/3426-3447/4785-4790/4845-4849`）。

---

## 3. 轻量弹框表（确认 / 警告 / 出错 / 文件 / 输入）——只列落在第 3 级及以上的

| 所在层级 | 弹框 | 打开点 | 上一级窗口 | 说明 |
|---|---|---|---|---|
| L5 | 推送结果 information | `RecipePushDialog.cpp:109` | L4 RecipePushDialog | 全程序最深的一处 |
| L4 | 「表里一行都没勾」information | `RecipeDiffDialog.cpp:104` | L3 对比框 | |
| L4 | 「没有可写的目标」information | `RunWindow.cpp:1114` | L3 对比框 | |
| L4 | 方案口令 QInputDialog | `RunWindow.cpp:1103 → 1587 → ProtectionDialogs.cpp:17` | L3 对比框（父传的是主窗口） | 视觉上叠在两层模态框上 |
| L4 | 选数据根 QFileDialog | `StorageSettingsDialog.cpp:101` | L3 存储（经系统设置进时） | 经底栏「存图」进时是 L3 |
| L4 | 导出检测记录 QFileDialog | `StorageSettingsDialog.cpp:309` | 同上 | 同上 |
| L4 | 恢复按天清理 question | `StorageSettingsDialog.cpp:338` | 同上 | 同上 |
| L4 | 数据根 warning / 确认清理设置 | `StorageSettingsDialog.cpp:495 / :505` | 同上 | 同上 |
| L4 | 改角色 QInputDialog::getItem | `UserManagerDialog.cpp:131` | L3 用户管理 | |
| L4 | 重置口令 QInputDialog | `UserManagerDialog.cpp:147` | L3 用户管理 | |
| L3 | 另存为 / 重命名 QInputDialog | `RunWindow.cpp:983 / 1026` | L2 配方管理 | |
| L3 | 另存为后「要切过去吗」 | `RunWindow.cpp:1006` | L2 配方管理 | |
| L3 | 删除配方确认 | `RunWindow.cpp:1050` | L2 配方管理 | 不可逆，保留确认合理 |
| L3 | 缺省 / 重新分号 / 另存为 / 改名 / 删除 / 对比 失败 warning | `RunWindow.cpp:957/972/989/1032/1056/1073` | L2 配方管理 | |
| L3 | 方案保护口令 ×2–3 连弹 | `RunWindow.cpp:876 → ProtectionDialogs.cpp:93-130 → :17` | L2 配方管理 | |
| L3 | 配方对比前方案口令 | `RunWindow.cpp:1077 → ProtectionDialogs.cpp:41` | L2 配方管理 | |
| L3 | 存储保存失败 warning | `main.cpp:1202`（父=系统设置） | L2 系统设置 | |
| L3 | 提权登录框 + 弱口令 + 改口令 + 失败 | `main.cpp:1219 → 1307 / 1261 / 1288 / 1296` | L2 系统设置 | 父都传主窗口，叠在系统设置上 |
| L3 | 节点设置窗口：打开时节点没进方案 | `NodeSetupWindow.cpp:700 / 708` | L2 节点设置 | 窗口未显示时父=nullptr，可能落到全屏主窗口后面（待核） |
| L3 | 训练失败 warning | `NodeSetupWindow.cpp:818` | L2 节点设置 | 主界面就地训练是「失败只在顶栏说」，两边口径不同 |
| L3 | 删模板确认 / 改名模板 | `NodeSetupWindow.cpp:1872 / 1895` | L2 节点设置 | |
| L3 | 导出 / 导入模板包 文件框与提示 | `NodeSetupWindow.cpp:2117/2125/2130/2142/2146/2152` | L2 节点设置 | |
| L3 | 标准形状建模失败 | `NodeSetupWindow.cpp:2242 / 2255` | L2 节点设置 | 在标准形状小框关掉之后 |
| L3 | 换图 QFileDialog | `NodeSetupWindow.cpp:995` | L2 节点设置 | |
| L3 | 参数「浏览…」QFileDialog | `PropertyPanel.cpp:717-718` | L2 节点设置（设定页） | |
| L3 | 区域会话 / 训练前置 warning | `NodeSetupController.cpp:604/828/839/848/856/861` | L2 节点设置 | 在主界面就地掩模时是 L2 |
| L3 | 清空穴位确认 | `CavityPage.cpp:310` | L2 节点设置 | |
| L3 | 绑工位 getItem | `DeviceWindow.cpp:640` | L2 设备 | |
| L3 | 导入采集序列 文件框 + 覆盖确认 | `DeviceWindow.cpp:1538 / 1541` | L2 设备 | |
| L3 | 重装失败 warning | `DeviceWindow.cpp:1676` | L2 设备 | |
| L3 | 通讯页 选目录 / 选文件 | `CommPage.cpp:702-703` | L2 设备 | |
| L3 | 删除通讯实例确认 | `CommPage.cpp:996` | L2 设备 | |
| L3 | 删除对位工位确认 | `AlignWindow.cpp:655` | L2 对位 | |
| L3 | 选 VSConfig 目录 / 导入确认 | `AlignWindow.cpp:1055 / 1062` | L2 对位 | |
| L3（待核） | 编辑区三选一「再试一次 / 丢弃 / 取消」 | `AlignWiring.cpp:211 → FlowEditController.cpp:2450` | L2 对位（父=主窗口编辑区） | 父在后面那个窗口上，可能看不见 |
| L3 | 标定 选图集目录 / 板描述文件 | `CalibWizard.cpp:232 / 246` | L2 标定向导 | |

L2 上的轻量弹框（主窗口直接弹）不逐条列：退出确认 `RunWindow.cpp:493`、换型确认 `:737`、停机确认 `:3346`、接管确认 `:3430`、产线命令失败 `:3363/4190-4192`、存盘失败 `:4716`、按图集定限确认 `LimitSheetPanel.cpp:224`、编辑区三选一 `FlowEditController.cpp:2450`、改名确认 `:318`、自动重装失败 `:3131`、存盘失败 `:3425/3640`、试跑真发确认 `:3714`，以及工作台的文件 / 输入框（`ToolWorkspace.cpp:1093/1094/1103`、`FlowCanvas.cpp:792`、`FlowEditController.cpp:2017`、`ImageSetPanel.cpp:102`、`UiDesignerPage.cpp:302/321`、`UiPropertyPanel.cpp:315/532`、`AsmMachinePanel.cpp:357`）。

---

## 4. 同一功能多个入口、各弹不同窗口

| 功能 | 入口与去处 | 问题 |
|---|---|---|
| **改模板 / 节点设置** | ① 生产态顶栏「模板设置」→ 独立窗口 `NodeSetupWindow`（`RunWindow.cpp:554`）；② 生产态左栏双击 → 同一独立窗口（`:372`）；③ 调机态图集双击 → 同一独立窗口（`main.cpp:764`）；④ 生产态格子「改模板」/ 模板状态双击 / 看板模板行 → 主窗口就地精简模板页（`RunWindow.cpp:333-335 → 4824`）；⑤ 调机态「模板制作」子页（就地，`TopBar.cpp:243-253`）；⑥ 调机态工作台就地训练 / 框 ROI / 掩模（`FlowEditController`）；⑦ 对位窗口「改模板 ▾」/ 对位面板右键 → 主窗口编辑区 BV 模板条（`AlignWindow.cpp:612`、`AlignStatusPanel.cpp:127/143` → `RunWindow.cpp:1191`） | 生产态里①②与④做的是同一件事，一个弹独立窗口、一个就地；七个入口落到三套界面 |
| **上下限** | ① 生产画面双击检查项 → `LimitEditDialog`（L2，`RunWindow.cpp:3783`）；② 调机态「上下限」页签就地改（`LimitSheetPanel`）；③ 节点设置窗口「判定」页 + 「按图集」「±」两个小框（L3，`JudgePage.cpp:154/221`） | 三处三种界面；「按图集定限」有两份实现：`LimitSheetPanel.cpp:224` 是确认框（无边距可调），`JudgePage.cpp:154` 是带边距输入的小框 |
| **存储与存图** | ① 底栏「存图」格 → L2（`RunWindow.cpp:348 → main.cpp:1213`）；② 系统设置 →「存储与存图…」→ L3（`main.cpp:1216`） | 同一个框两个深度，子框也随之是 L3 / L4 |
| **参数编辑** | ① 调机态工具面板页签（`ToolWorkspace`，Q17）；② 节点设置窗口「设定」页（可编辑 `PropertyPanel`）；③ 生产画面开放参数控件（`ExposeWidgets`） | ①②同时开着时靠 `main.cpp:1024-1041` 五条连接互相刷新，同一个节点在两个窗口里同时可改 |
| **计算节点规则**（待核） | ① 节点设置窗口「规则」页（表格 + 插入字段，`NodeSetupWindow.cpp:259-282`）；② Q17 工具面板文字页签——`rules` 若是多行文本参数，会走 `ToolWorkspace.cpp:1051` 的多行编辑框，编的是原文 | 待核：`rules` 参数在工具面板里落成哪种页签 |
| **添加工具** | ① 编辑区顶栏「添加工具…」→ L2 `ToolPicker`（`EditorToolBar.cpp:126 → FlowEditController.cpp:234`）；② 左下工具库搜索 + 拖（就地） | 两套选工具界面；前者多一个模态框 |
| **换配方** | ① 顶栏下拉 → 三选一（可能）+ 切换确认；② 配方管理「另存为」后「要切过去吗」 | 两条路的确认口径不同 |
| **登录** | ① 顶栏「登录」；② 各处提权（`PermGuard::require`，`RunWindow.cpp` 十余处、`AlarmPanel.cpp:53/66`、`main.cpp:835/1176/1219`）；③ 试跑真发复核（`FlowEditController.cpp:3708`） | 同一个登录框，没问题；但弱口令 → 改口令那两层会跟着提权一起出现在任何深度 |

---

## 5. 窗口间来回跳

1. **对位窗口 → 主窗口**：`AlignWindow.cpp:612`「改模板 ▾」→ `main.cpp:2232` → `RunWindow::openBvTemplateEditor` 切调机态、`raise()` 主窗口（`RunWindow.cpp:1209-1222`）。对位窗口不关，压在全屏主窗口后面；改完模板想回对位窗口，要再点一次顶栏「对位」（`AlignWindow::open` 会 `raise`）。
2. **调机态主窗口 → 节点设置窗口 → 主窗口**：图集页双击（`main.cpp:764`）开独立窗口；在里面定了上下限，回主窗口「上下限」页签再核；两个窗口改的是同一个节点，靠 `main.cpp:1024-1041` 互刷。
3. **生产态主窗口 → 节点设置窗口 → 主窗口**：「抓当前帧」（`NodeSetupBar.cpp:52`）取的是主窗口那一格的实况，用户要在两个窗口之间对照画面。
4. **三个无父独立窗口与全屏主窗口**：`NodeSetupWindow`（`main.cpp:583`）、`DeviceWindow`（`main.cpp:1758`）、`AlignWindow`（`main.cpp:1790`）都没有父窗口、非模态；主窗口是无边框全屏（`main.cpp:2774-2775`）。点一下主窗口，这三个就可能退到后面，只能再点顶栏按钮叫回来（待核实际叠放行为）。对照：SPC 大窗与格子弹出窗父是主窗口（`RunWindow.cpp:232`、`:4466`），会留在主窗口上面。
5. **关联关窗**：主窗口关时把另外三个一起关（`main.cpp:1644-1653`、`:1770`、`:2283`）；回生产态时关设备 / 对位（`:1773-1775`、`:2285-2287`）；降权时节点设置窗口按「取消」退回再关（`:1346-1356`）。窗口互不为父子，这些「谁跟着谁关」都靠组合根手接，也说明它们本质上是主窗口的附属页。

---

## 6. 与已定方向相反的残留

| 已定方向 | 残留 | 证据 |
|---|---|---|
| 模板 ROI 框选 / 训练 / 掩模都在主界面就地做、不弹窗（09-30） | 节点设置窗口仍是一个独立窗口，建模页做的正是 ROI / 训练 / 掩模 / 负区域，生产态顶栏、左栏双击、调机态图集双击都能开它 | `NodeSetupWindow.cpp:196-211`、`TopBar.cpp:230-235`、`RunWindow.cpp:372/554`、`main.cpp:764-782/1017-1020` |
| 同上；README 第 62 行「失败只在顶栏说、不弹框」 | 就地掩模 / 负区域编辑复用 `NodeSetupController`，完成时写盘或 `setParam` 失败、参考图读不出时仍弹 `QMessageBox`（主窗口第 2 级）；节点设置窗口训练失败也弹框 | `FlowEditController.cpp:1351` → `NodeSetupController.cpp:604/828/839/848/856/861`；`NodeSetupWindow.cpp:818` |
| 参数「改了就生效」，不要「应用」按钮（10-04） | 节点设置窗口顶条有「确定 / 取消 / 关闭」三颗（取消 = 按快照退回）。不是「应用」按钮，但和主界面「改了就生效、没有确定取消」是两种口径 | `NodeSetupBar.cpp:88-100` |
| 同上 | Q17 工具面板的多行 / JSON 文字页签改值要进一个带「确定 / 取消」的模态框 | `ToolWorkspace.cpp:1050-1064`（建议改成页签下方就地展开的多行编辑区，失焦即交） |
| Q17：检测工位参数在工具面板页签上改、拿掉右栏 | 节点设置窗口「设定」页仍是一整张可编辑属性表，与工具面板是同一份参数的第二个编辑入口 | `NodeSetupWindow.cpp:164-212`；`main.cpp:1024-1041` 互刷 |
| 09-30「设置窗口只剩一个入口」的注释 | 实际还有调机态图集双击这条，注释过时 | `main.cpp:1006-1008` 对照 `main.cpp:764` |

---

## 7. 窗口清单（全量）

**合计：重型窗口 28 种 + 轻量弹框 93 处调用点。**

### 7.1 独立窗口（非对话框）6 个

| 类 | 构造 / 打开 | 父 / 模态 | 层级 |
|---|---|---|---|
| `RunWindow`（QMainWindow） | `main.cpp:565`，`showFullScreen` `:2775` | — | L1 |
| `NodeSetupWindow`（QMainWindow） | `main.cpp:583`；开 `:781`、`:1019`、`:1399`（Debug 夹具） | 无父，非模态 | L2 |
| `DeviceWindow`（QWidget + `Qt::Window`） | `DeviceWindow.cpp:179`；`main.cpp:1758-1759` | 无父，非模态 | L2 |
| `AlignWindow`（QWidget + `Qt::Window`） | `AlignWindow.cpp:116`；`main.cpp:1790/1826` | 无父，非模态 | L2 |
| SPC 大窗（`SpcPanel` + `setWindowFlag(Qt::Window)`） | `RunWindow.cpp:232-237`，入口 `SpcPanel.cpp:35/74` | 父=主窗口，非模态，关了就删 | L2 |
| `StationPopOut`（QWidget + `Qt::Window`） | `StationPopOut.cpp:11`；`RunWindow.cpp:4466-4470`，入口 `StationTile.cpp:170-171` 右键 | 父=主窗口，非模态 | L2 |

`FlowEditController` 是 `QWidget`（`FlowEditController.h:109`），09-22 起不再作为窗口弹出，部件交给主窗口摆（`main.cpp:802-810`），不计入。模板制作页、精度体检页、装配向导页、界面设计页都是主窗口子页，内部没有对话框（界面设计页只有文件 / 取色框）。

### 7.2 QDialog 子类 14 个

| 类 | 打开点 | 入口 | 层级 |
|---|---|---|---|
| `SettingsDialog` | `main.cpp:1215` | 顶栏「系统设置」 | L2 |
| `StorageSettingsDialog` | `main.cpp:1182` | 底栏「存图」(L2) / 系统设置「存储与存图…」(L3) | L2 / L3 |
| `UserManagerDialog` | `main.cpp:1220` | 系统设置「用户管理…」 | L3 |
| `LogViewerDialog` | `main.cpp:1226` | 系统设置「查看日志…」 | L3 |
| `LoginDialog` | `LoginDialog.cpp:77`（`main.cpp:1307/1360`） | 顶栏「登录」/ 任意提权 | L2（在系统设置里提权时 L3） |
| `ChangePasswordDialog` | `main.cpp:1288` | 弱口令框「现在修改」 | L2 / L3 |
| `AboutDialog` | `RunWindow.cpp:517` | 顶栏版本 chip | L2 |
| `FirstRunGuide` | `main.cpp:2813` | 首次启动 | L2 |
| `CalibWizard` | `main.cpp:1657` | 顶栏「标定」 | L2 |
| `LimitEditDialog` | `RunWindow.cpp:3783` | 双击检查项 | L2 |
| `RecipeDiffDialog` | `RunWindow.cpp:1098` | 配方管理「与正在跑的对比」 | L3 |
| `RecipePushDialog` | `RunWindow.cpp:1121` | 对比框「写入其它配方…」 | L4 |
| `ToolPicker` | `ToolPicker.cpp:115`（`FlowEditController.cpp:234`） | 编辑区顶栏「添加工具…」 | L2 |
| `ViewDialog` | `RunWindow.cpp:2381` | 生产画面对话框按钮 | L2 起，可嵌套 |

### 7.3 就地构造的 QDialog 8 个

| 用途 | 打开点 | 层级 |
|---|---|---|
| 配方管理 | `RunWindow.cpp:825` | L2 |
| 用标准形状建模 | `NodeSetupWindow.cpp:2178` | L3 |
| 按图集定限 | `JudgePage.cpp:154` | L3 |
| 定公差 | `JudgePage.cpp:221` | L3 |
| 选字段 / 选引用（`pickNodeRef`） | `FieldPickerDialog.cpp:30`；调用 `ToolWorkspace.cpp:1119`(L2)、`NodeSetupWindow.cpp:270`(L3)、`PropertyPanel`（节点设置窗口设定页 L3） | L2 / L3 |
| 多键有序选择（`pickMultiKeys`） | `PropertyPanel.cpp:128` | L3（节点设置窗口里；主界面属性面板不上屏） |
| 多行文字编辑 | `ToolWorkspace.cpp:1051` | L2 |
| 添加用户 | `UserManagerDialog.cpp:23` | L4 |

### 7.4 轻量弹框调用点 93 处

- `QMessageBox` 62 处：`RunWindow.cpp` 19、`main.cpp` 9（其中 `:254/271/296` 在主窗口出现前、无父）、`NodeSetupWindow.cpp` 10、`NodeSetupController.cpp` 6、`FlowEditController.cpp` 6、`StorageSettingsDialog.cpp` 3、`AlignWindow.cpp` 2、`DeviceWindow.cpp` 2、`CommPage.cpp` 1、`CavityPage.cpp` 1、`LimitSheetPanel.cpp` 1、`RecipeDiffDialog.cpp` 1、`RecipePushDialog.cpp` 1。
- `QFileDialog` 20 处：`ImageSetPanel.cpp:102`、`ToolWorkspace.cpp:1093/1094`、`UiDesignerPage.cpp:302/321`、`UiPropertyPanel.cpp:532`、`AsmMachinePanel.cpp:357`、`PropertyPanel.cpp:717/718`、`NodeSetupWindow.cpp:995/2125/2142`、`CalibWizard.cpp:232/246`、`DeviceWindow.cpp:1538`、`CommPage.cpp:702/703`、`AlignWindow.cpp:1055`、`StorageSettingsDialog.cpp:101/309`。
- `QInputDialog` 10 处：`RunWindow.cpp:983/1026`、`ProtectionDialogs.cpp:17`、`UserManagerDialog.cpp:131/147`、`FlowCanvas.cpp:792`、`FlowEditController.cpp:2017`、`ToolWorkspace.cpp:1103`、`NodeSetupWindow.cpp:1895`、`DeviceWindow.cpp:640`。
- `QColorDialog` 1 处：`UiPropertyPanel.cpp:315`。
- 没找到：浮动 `QDockWidget`（`RunWindow.cpp:144` 注释说已不再挂 Dock）、`QProgressDialog`、`QWizard`、`QFontDialog`、`Qt::Popup` / `Qt::Tool` 窗口。
- 不计入的弹出菜单（`QMenu::exec`，瞬时、不算窗口层）：产线菜单 `RunWindow.cpp:3290`、配方保护菜单 `:864`、工具面板「+」`ToolWorkspace.cpp:1031`、格子右键 `StationTile.cpp:171`、对位面板右键 `AlignStatusPanel.cpp:146`、通讯页右键 `CommPage.cpp:421`。

---

## 8. 最该先压平的 5 条（按「常用 × 深」）

1. **节点设置窗口（模板设置）及其第 3 级子框**——常用、3 级、和「就地做」的定案相反、三个入口与就地模板页并存。先做 P1 入口改道 + P2 判定页行内，就能让常用路径不再弹独立窗口。（§2.5）
2. **进调机等操作的串行闸门**——每班都走，最多 5 个框连弹；合成一个闸门框。（§2.8）
3. **配方管理链**——全程序最深（5 级），另存为 / 改名 / 保护在新品导入时也常碰（3 级）；改两栏 + 行内编辑。（§2.1、§2.2）
4. **系统设置 → 存储与存图 / 用户管理 / 日志**——4 级；一次页签化同时压平三条链，并合并底栏「存图」那个入口。（§2.3、§2.4）
5. **设备 / 对位独立窗口 → 调机态子页**——3 级 + 对位「改模板」跨窗跳 + 无父窗口被全屏主窗口盖住；项目里已有三个子页的现成挂法。（§2.6）

---

## 9. 待核

- 无父的 `NodeSetupWindow` / `DeviceWindow` / `AlignWindow` 在无边框全屏主窗口被点中后，是否真的退到后面（要在工控机上实际点一下看）。
- 对位导入时编辑区三选一（`AlignWiring.cpp:211 → FlowEditController.cpp:2450`）父窗口是主窗口编辑区，对位窗口在前时这个框是否可见。
- `NodeSetupWindow.cpp:700/708` 窗口还没显示时父传 `nullptr` 的提示框，是否会落到全屏主窗口后面。
- 计算节点 `rules` 参数在 Q17 工具面板上落成哪种页签（多行文字框？），即「规则」是否真的有两个编辑入口。
- SPC 大窗里那颗「弹出」按钮（`SpcPanel.cpp:35`）在大窗实例上没接 `popoutRequested`（只接了主窗口那份 `RunWindow.cpp:220`），点了应该没反应——是否藏掉了未核。
- 使用频率全部是按功能性质判断，没有现场操作日志支撑；如要排序更准，可从 `audit.log` 统计「生产态打开模板设置」「调机态（手动）」等条目次数。
