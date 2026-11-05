# A8-ui-edit 审核报告（编辑器 / 节点设置 / 模板制作 / 工具流程 / 布局 / 系统页 / 登录 / 标定页 / 精度体检 / 设置导航 / 工具目录 / 图集 / 应用态）

> 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`，提交 d533c496。只读审核，未改任何文件、未构建、未跑测试。
> 这一片代码经过多轮评审（注释里大量「评审 A-/B-…」「复查 R…」），机械性的守卫大多已到位；以下只列核到具体触发路径的问题。

---

### 1. 工作区行内输入框开着时换了工具：重建被推迟、`m_model` 却已换成新工具，提交与旧页签上的点击都写到新工具上

- 严重度：重要（配方参数被写到另一个工具上，「改了就生效」直写方案并热更新到产线，可致误判；或用户以为写进去了其实被丢掉）
- 把握：确定（机制）；触发需要用户在输入框没交值时切到别的工具
- 位置：
  - `src/09界面/工具流程/ToolWorkspace.cpp:596-606`（`setModel`：先 `m_model = model`，正在行内输入时只置 `m_bRebuildPending`、不重建）
  - `src/09界面/工具流程/ToolWorkspace.cpp:1927-1936`（数值输入框 `editingFinished` → `editNumber(strKey, …)`）
  - `src/09界面/工具流程/ToolWorkspace.cpp:1873-1881`（`editNumber` 按**此刻的** `m_model` 找页签、取 `ownerOrSelf(m_model, …)` 当节点）
  - `src/09界面/工具流程/ToolWorkspace.cpp:1296-1324`（`setParam` 同样按此刻的 `m_model` 解析节点）
  - `src/09界面/工具流程/ToolWorkspace.cpp:806`、`885-886`（旧页签上的开关 / ▲▼ 按钮：`setParam(strKey, !bNow)`、`stepNumber(strKey, ±1)`，也按此刻的 `m_model` 解析）
  - `src/09界面/工具流程/ToolWorkspace.cpp:218-227`（`WsCardFrame` 是 QFrame，缺省 NoFocus）
- 触发：
  - A：在工具 A 的数值页签上双击开行内输入、敲了数但没回车 → 双击工作区里前驱 / 后继卡片（`WsCardFrame`，不抢焦点，输入框不失焦、不交值）→ `nodeActivated` → `FlowEditController.cpp:615` `m_pCanvas->selectNode` → `refreshWorkspace` → `setModel(工具 B)`：`m_model` 换成 B、重建推迟，画面仍是 A 的页签 → 用户回车 → `editNumber` 在 B 的模型里找同名页签（同类工具、或公共键如区域 / 阈值）→ `valueEdited(B, 键, 值)` → `setParamValue` 把给 A 的值写进 B；B 没有这个键则静默丢弃。
  - B（更容易撞上）：数值输入框里把字删空（或只剩「-」）再去点工具流程里别的工具 → QDoubleValidator 判 Intermediate，Qt 6 的 `QLineEdit::focusOutEvent` 只在 `hasAcceptableInput()` 时发 `editingFinished` → 输入框一直「开着」（`numberEditing()` 为真）→ 之后每次 `setModel` 都只换 `m_model`、不重建 → 工作区一直显示旧工具 A 的页签，用户在上面点开关 / ▲▼ / 下拉，`setParam` / `stepNumber` 全按 B 解析，写到 B 上（开关还是按 A 的旧值取反后写给 B）。直到有人按 Esc 关掉那个看不见焦点的框。
  - 另：`editTextValue` / `choosePath` / `typePath` 在模态框返回后同样按此刻的模型解析节点（`ToolWorkspace.cpp:1214`、`1246`、`1255`），注释里说的「拷一份防悬空」只防了悬空，没防写错目标。
- 依据：
  ```cpp
  // ToolWorkspace.cpp:600-603
  m_model = model;      // 显示模型
  if (numberEditing()) { m_bRebuildPending = true; return; }
  // ToolWorkspace.cpp:1876-1877
  const QString strNodeC = ownerOrSelf(m_model, t.strOwner), strKeyC = t.strKey;
  emit valueEdited(strNodeC, strKeyC, ...);
  ```
  用例 `TestToolFlowUi.cpp:564-574` 只覆盖「同一工具刷新时输入框存活、半截值不提交」，没有「输入期间换了工具」与「输入框非法文字失焦」两条路径。
- 建议修法：开输入框时把目标节点名与键（`ownerOrSelf` 的结果）抓进 lambda，提交只认抓下的目标；`setModel` 遇到 `model.strNode` 变了就先 `cancelNumberEdit()`（或按旧目标提交）再重建，不要只推迟。

### 2. 删掉链中间的工具不把前后接回：下游变成链首，失去基准且读图无先后

- 严重度：重要（跟随基准的工具丢了定位基准，在模板原位量——零件一偏就量错，可致误判；读的图没有先后约束）
- 把握：确定（机制）；是否算设计取舍代码与 README 都没写
- 位置：`src/09界面/编辑器/FlowCanvas.cpp:552-603`（`removeNodeInternal`）；入口 `FlowEditController.cpp:466-472`（工具流程 Del / 右键删除）、`2486-2521`（`deleteNodes`）、`FlowCanvas.cpp:1515-1528`
- 触发：工具流程里 定位 → 预处理 → 卡尺（卡尺跟随基准、读预处理的图）。删「预处理」：
  - 模型侧 `removeNode` 删掉它的全部边，**没有**补 定位 → 卡尺；
  - 只把卡尺的 `imageFrom` 改绑成 `定位` 那条链的图键（`vecRebind`）；
  - 卡尺从此没有前驱：`FlowEngine.cpp:871-872` 取基准按首个活前驱，没有前驱 → 单位矩阵，ROI 不再随零件位姿；读「定位.image」也没有连线保证先后（体检只给 Unordered 警告或 RunsLater）。
  - `reportDanglingAfterDelete` 只报 NodeMissing / DefaultPlaceholder，这里一句提示都没有。
  - 10-29 起「插入工具」缺省接进链里（A→新→B），而删除不接回，二者不对称：插进去再删掉（不是撤销）就把原来连着的 A→B 弄断了。
- 依据：
  ```cpp
  // FlowCanvas.cpp:576-579：只算图键，不补边
  const QString strNew = lstPredsOfDying.isEmpty() ? QString()
                         : imageKeyForUpstream(flowEff, *m_pRegistry, lstPredsOfDying.first());
  if (!strNew.isEmpty()) vecRebind.push_back({e.strTo, strNew});
  ```
  `src/tests` 里没有「删中间工具后下游还连着上游」的用例（`TestToolFlowUi.cpp:860-866` 只核删掉了）。
- 建议修法：删除宏里对「被删节点的每个普通后继」补一条 首前驱 → 后继 的边（原位替换被删的那条入边，保持后继的首前驱位置；条件支 / 锁着的节点除外），与 `takeOverSuccessors` 对称；至少在后继变成没有前驱、又跟随基准时顶栏红字说清。

### 3. 选中群组后用工具库双击 / 「添加工具」插入，会插进群组中间并把群组弄得收不起来（10-29 接进链里后新出现）

- 严重度：次要（群组框消失、成员散开显示，需要取消再组合；可撤销）
- 把握：确定
- 位置：
  - `src/09界面/编辑器/FlowEditController.cpp:434-439`（点群组框：画布选 `groupFocusMember`）
  - `src/09界面/编辑器/FlowEditController.cpp:2530-2546`（`groupFocusMember` = 拓扑序最后一个**有图**的成员，不是最后一个成员）
  - `src/09界面/编辑器/FlowEditController.cpp:529-531`、`336`、`349-355`（工具库双击 / 添加工具 / 骨架向导都用 `currentNode()` 当锚点）
  - `src/09界面/编辑器/FlowCanvas.cpp:1613-1649`（`takeOverSuccessors` 接管锚点的全部普通出线）
- 触发：群组 {形状匹配 → 卡尺 → 判定}（判定不吃图不出图）。在工具流程里点这个群组框 → 画布选中「卡尺」→ 双击工具库里的「斑点」→ `insertTool(…, "卡尺")` → `takeOverSuccessors` 把 卡尺→判定 换成 斑点→判定，新工具不在群组里却夹在两个成员之间 → 群组不凸，`ToolFlowGeometry` 收不起来（`mapBrokenMember`），群组框消失。右键菜单 / 拖放走 `anchorOf`（拓扑序最后一个成员），不会这样——两个入口对「插在选中的群组后面」理解不一致。10-29 之前是并排挂（卡尺→斑点 另起一支），不破坏凸性。
- 依据：`ToolFlowView.cpp:772-781` 的 `anchorOf` 与 `groupFocusMember` 取的不是同一个成员；`takeOverSuccessors` 只核后继是否锁着，不核群组。
- 建议修法：`insertTool` 入口把锚点按群组换成 `anchorOf` 同口径（群组里拓扑序最后一个成员）；或 `takeOverSuccessors` 跳过锚点与后继同在一个群组的边。

### 4. 用户管理「添加」「重置口令」绕过口令规则，也没有二次确认

- 严重度：次要
- 把握：确定
- 位置：`src/09界面/登录/UserManagerPanel.cpp:26-51`（`askNewUser`）、`152-162`（`onAdd`）、`193-204`（`onResetPassword`）
- 触发：管理员给工程师重置口令敲成「1」或与用户名相同 → `UserStore::setPassword` 只拒空串（`UserStore.cpp:157`）→ 存下。改口令框 / 进调机框都走 `newPasswordProblem`（至少 4 位、不得与用户名相同、两次一致），这里一条都不核；`QInputDialog::getText` 只输一次，敲错一个字该账户就登不上。弱口令提醒只认「口令 = 用户名」，1 位口令不会再被提示。
- 依据：`newPasswordProblem` 只在 `ChangePasswordDialog.cpp:53`、`SetupGateDialog.cpp:204` 调用。
- 建议修法：添加 / 重置复用 `ChangePasswordDialog`（或至少调 `newPasswordProblem` 并要求输两次）。

### 5. 用户管理存盘失败时内存里的用户表已经改了，界面与磁盘、内存三方不一致

- 严重度：次要
- 把握：确定
- 位置：`src/09界面/登录/UserManagerPanel.cpp:144-150`（`persist`）及其四个调用点
- 触发：`removeUser` / `setRole` / `setPassword` / `addUser` 先改 `m_pStore`（就是登录框用的那一份），`save` 失败只写一句「写用户表失败」就返回、`rebuild()` 也不调：删掉的用户表格里还列着但已经登不上；重置的口令本次运行有效、重启后变回旧的；改的角色本次登录就生效、重启后失效。`main.cpp:1382-1385` 同类路径至少照实说了「内存里已改、盘上没改」，这里没有。
- 建议修法：改之前拷一份 `UserStore`，`save` 失败时整份还原并 `rebuild()`；或至少按 main.cpp 的口径说清「本次运行已生效、重启后恢复」。

### 6. 管理员在用户管理里降级 / 删除自己（有另一个管理员时允许），当前会话仍按管理员能力放行

- 严重度：次要
- 把握：确定
- 位置：`src/09界面/登录/UserManagerPanel.cpp:164-191`；`src/08权限/PermGuard.cpp:14-16`（角色只在 `login` 时写入）
- 触发：管理员 X 把自己改成操作员（或删掉自己）→ 存盘成功 → `PermGuard` 里仍是 `Role::Admin`、用户名 X，`refreshAccess` 也不重算，用户管理页、调机态、改参全部照旧可用，审计执行人还是一个已降级 / 已删除的账户，直到注销或闲置退回。
- 建议修法：改的是 `PermGuard::instance().user()` 本人时，按新角色重新 `login`（删除则 `logout`），并 `refreshAccess()`。

### 7. 账户登录失败既不计数也不记审计（方案口令错了却记）

- 严重度：次要
- 把握：确定
- 位置：`src/09界面/登录/LoginDialog.cpp:61-73`、`src/09界面/登录/SetupGateDialog.cpp:161-170`
- 触发：在登录框 / 进调机框里反复试口令：没有失败计数、没有延时、没有锁定，审计里也一条都不留；而 `ProtectionDialogs.cpp:58/66` 方案口令错一次就记「方案保护：口令错误」。现场事后查「谁在试工程师口令」无据可查。
- 建议修法：失败记一条审计（用户名、不记口令）；连续失败若干次加递增延时。

---

## 违反模块规定

本次读到的范围内没有找到能逐字对上 README / docs 明文规定的违反。两处相关的说明：

- `src/09界面/README.md` 第 241 行写「**「添加工具…」免连线**：与工具库双击同一条路（insertTool：插到选中工具下方、自动连好）」。10-29 起 `insertTool` 缺省改成「接进链里」（接管锚点的后继、改读新工具的图），README 与「编辑器组件」表都没记这条语义变化，也没记右键「插入并列分支」。不算违反，但 README 已与代码不符（见第 3 条的入口差异）。
- `src/09界面/README.md` 第 103 行写「删中间节点时先算好"它的下游该改读谁"再删」，代码照做了；但只改读图、不补连线（第 2 条），README 也没说这是有意的。

## 覆盖范围

**精读：**
- `编辑器/FlowCanvas.cpp`（500–800、1380–1783 行：增删节点、连线 / 断线改绑、换位、10-29 的 `takeOverSuccessors`）
- `编辑器/FlowCanvasModel.cpp`（全文）、`编辑器/FlowCommands.cpp`（全文）、`编辑器/FlowReorder.cpp`（全文）、`编辑器/ImageBinding.cpp`（全文）
- `编辑器/FlowEditController.cpp`：构造接线 300–620、`undoRedoStep` / `liveStepRefusal` 1944–2020、`insertTool` 及参数 / 触发 / 分支 / 群组 / 删除写入口 2098–2546、`askDraft` 2959–2979、`trainInline` 1662–1710、析构与试跑真发收尾 4470–4533、取样 Ctrl 插入 6225–6265
- `编辑器/TrainRunner.cpp`（全文）
- `工具流程/ToolWorkspace.cpp`（100–240、590–650、1190–1330、1860–1962）、`工具流程/ToolFlowView.cpp`（10-29 改动处、730–840）、`工具流程/ToolConnect.cpp`（`planToolInsert`）
- `登录/`：`LoginDialog.cpp`、`SetupGateDialog.cpp`、`UserManagerPanel.cpp`、`ChangePasswordDialog.cpp`、`ProtectionDialogs.cpp`（全文）
- `系统页/SystemSettingsPage.cpp`（全文）、`系统页/StorageSettingsPanel.cpp`（80–140、300–600）
- `布局/UiDoc.cpp`（全文）、`布局/UiDesignerPage.cpp`（380–680）、`布局/UiPropertyPanel.cpp`（100–190）、`布局/UiEditSession.cpp`（撤销栈部分）
- `模板制作/BackgroundIo.cpp`（全文）、`模板制作/TemplatePageController.cpp`（150–350、1840–1895）
- `节点设置/NodeSetupWindow.cpp`（681–840）
- `标定页/CalibWizardLogic.cpp`、`图集/ImageSetPanel.cpp`、`应用态/AppMode.cpp`（全文）
- 交叉核对：`01视觉内核/FlowGroups.cpp`、`FlowEngine.cpp`（基准继承段）、`08权限/UserStore.cpp`、`10应用/main.cpp`（改口令 / 进调机钩子）、相关用例 `TestToolFlowUi.cpp`、`TestPermissions.cpp`、`TestAppMode.cpp`

**只做了危险模式 grep（QMessageBox 自定义按钮、ResizeToContents、llround/lround、`\b` 正则、QStackedWidget、十六进制颜色、线程 / singleShot / QPointer），没有通读：**
- `编辑器/` 其余文件（`FlowEditController.cpp` 其余约 4000 行、`PreviewStrip`、`NodeItem`、`UndoSession`、`FlowClipboard`、`SamplePanel`、`SourceCamera*`、`FieldPicker*`、`RegionEditSession` 等）
- `节点设置/` 除 `NodeSetupWindow.cpp` 片段外全部（`NodeSetupController`、`ModelPage`、`RulesPage`、`JudgePage`、`CavityTeach`、`TemplateArtifacts` 等）
- `模板制作/` 除上述片段外全部（`TemplatePage.cpp`、`TemplateStatusService`、`TemplateAccess` 等）
- `布局/UiDesignCanvas.cpp`、`UiCatalog.cpp`、`UiGeometry.cpp`、`UiI18n.cpp`、`ScreenLayout.cpp`、`LayoutSet.cpp`
- `精度体检/`（只 grep 过 `PrecisionPageController.cpp`）、`标定页/CalibWizard.cpp`、`设置导航/`、`工具目录/`、`系统页/` 的新建方案 / 工位 / 配方对话框
