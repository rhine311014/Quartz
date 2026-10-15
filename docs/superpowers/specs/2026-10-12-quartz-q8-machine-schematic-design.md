# Q8 设计：机台示意（2D）

> 依据：桌面《机器视觉探索.md》§6.2 路线表 Q8 行（2D 机台示意：相机视野、Mark、基线、旋转中心、UVW 连接点、机械手工作范围；DXF 导入工件外形；验收截图）、§4.2 第 1 条（空间画布：以机台示意与相机视野为中心）、§7.2（B 面中：相机视口 + 机台示意，取自标定与配置）、§6.4「B 面：空间孪生 CAD 视口 → 2D 机台示意 + DXF 导入工件外形；3D 以后再看」。
> 代码摸底：`docs/superpowers/research/2026-10-12-q8-code-survey.md`（行号以 Q7 分支尖为准）。
> 用户 10-11：「直接从Q2开始开发到Q16不是Q10」——中途不停不问，裁定记台账，Q16 结束一次交用户测。
> 分支 `worktree-q8-machine-schematic`，从 `worktree-q7-recheck-ewma` 的 `250b696` 开（Q3–Q7 还没合进 main）。术语以 `CONTEXT.md` 为准。

## 0. 范围

做：

1. **机台系与几何**（`src/01视觉内核/装配/AsmMachine.h/.cpp`，Qt Core + 对位数学，不碰 HALCON / 界面）
   - **机台系** = 逻辑平台在零位（逻辑轴位全 0）时的平台坐标：原点 = 零位时的旋转中心，X 右、Y 下（与平台坐标、残差散点同向），mm。相机固定时它就是世界坐标（平移一个常量），平台走到哪都不漂。
   - 换算：固定相机的一个像点 u，在拍照轴位 a 时的平台坐标是 P(a) = B − s⊙(a − Q) + H(u − m)（相对「轴位 a 时的旋转中心」），旋转中心在机台系里随轴走 s⊙a，所以机台系位置 = P(a) + s⊙a = B + s⊙Q + H(u − m)，与 a 无关——等于用 `imageToPlatform(…, axisCur = 0)` 直接算。s = 逻辑轴向 `def.platform.sign`（UVW / θXY 恒 +1，方案读入时已这样定）。用例用「不同拍照轴位拍的同一个世界点落在同一个机台位置」核这条。
   - 输出 `AsmMachineScene`（全部是机台系 mm）：
     - **相机视野**：每台相机一份（对象那份标定；只有目标那份就用目标的）；目标那份与对象那份不同（目标不沿用对象）时目标再画一份（虚线）。四角 = 像素外沿 (−0.5, −0.5)、(W − 0.5, −0.5)、(W − 0.5, H − 0.5)、(−0.5, H − 0.5)（HALCON 口径：整数落在像素中心），各调一次 `imageToPlatform`；另给基准点 m 的位置、视野中心、用它的位置名。
     - **Mark**：引擎变量里每个有效的目标 / 对象 Mark，用它那个位置（点号 + 用途 → 位置 → 相机）那份标定换到机台系；镜像标定（H 行列式 < 0）角度先取反（与流水线同口径）。
     - **基线**：同用途的 Mark 按点号升序相邻两两连线（1–2、2–3…；三点及以上首尾再连一条），标长度 mm。
     - **旋转中心**：零位（原点）；最近一次拍照时（引擎变量 `axisCurrent`，s⊙a）与零位不同时另给一个。
     - **运控平台**（零位）：XYθ 画 X、Y 轴正向箭头与 D 的转向（按 `platform.sign`）；θXY 同样画（按 `stage.dxySign`）；UVW 画各连接点（`vLink` 的 y 取反到平台坐标）、轴名（`stageAxisName`）、正向（X 类 (σ, 0)、Y 类 (0, −σ)）与台面框（连接点的包围盒）。
     - **机械手工作范围**（占位，Q9 接管）：圆环（基座、内外半径）。
     - **工件外形**：DXF 折线经摆放变换后的点列。
     - **说明**：缺了什么（没标定、标定没图幅、Mark 的标定缺、DXF 读不出…），逐条点名。
   - 包围盒 `asmMachineBounds`：适配视图用。
2. **图幅存进标定**：`AsmCalibExtra` 加 `nImageW / nImageH`（标定走位时已经知道，`AsmCalibCore` 填）；calib.json 可选键 `size: [w, h]`（老文件没有 → 0 = 不知道；`h` 键已被单应矩阵占了，不能用 `w` / `h`）。老标定没有图幅 → 视野不画框，只画基准点并说明「标定里没有图幅（重标一次后显示视野）」。仿真组合根（`AssemblyAssembler` 按场景写真标定）一并写图幅。
3. **机台设置**（`AssemblyDef` 新段 `AsmMachineDef machine`，JSON 键 `machine`，**只在不是缺省时写**——没设过的老方案存一次不多一个键）：
   - 工件外形：文件名（工位数据目录里，按内容命名 `workpiece-<SHA-1 前 12 位>.dxf`——**评审 A-I2 执行中改**：原定恒为 `workpiece.dxf`，两份方案里同名的装配工位共用一个数据目录，后导入的会把前一份的外形换掉）、导入时的原文件名（只显示）、摆放（跟随目标 Mark 质心 / 手动 x、y；绕 DXF 原点转 θ，度，顺时针为正）。
   - 机械手工作范围：开关、基座 x / y、内半径、外半径（mm；**评审 B-I3**：是半径，样本上写「工作范围 Φ1000」要填 500——原稿与界面写成「内径 / 外径」，读着是直径、画的却是半径）。
   - 校验：有限数；外半径 > 内半径 ≥ 0、外半径 ≤ 5000；摆放 |x|、|y| ≤ 100000、|θ| ≤ 360；文件名只许裸文件名（不含路径分隔、不含 `..`）。越界按校验报错（不钳位：这是用户填的几何，钳了画出来就是错的）。读入时类型不对（**评审 A-I3 执行中改**，原定点名后整份读不出）：机台设置按缺省画、说明点名原因、原文留在方案里，在机台页改一次设置才用新值覆盖——机台设置只管显示，不能让装配工位装不上。
   - `setAssemblyMachine(Solution*, 工位, AsmMachineDef, *err)`：照 `setAssemblyProduct`——工位不在 / 不是装配工位 / 读不出 / 校验不过都不动方案；没变不置脏。
4. **DXF**（`src/01视觉内核/装配/AsmDxf.h/.cpp`）
   - `asmReadDxf(路径, AsmDxfShape*, *err)`：HALCON `read_contour_xld_dxf` 读成折线（只认 R12 / AC1009，读不了把 HALCON 的错误原文带上）；DXF 的 x → 列、y → 行原样取出（y 向上），点数上限 200 000（超了报错，不截半张图）；空文件 / 没有可画的实体报「没有轮廓」。
   - 缓存 `asmDxfCached(路径, …)`：按「路径 + 大小 + 修改时刻」缓存最近读过的几份（示意每秒取一次，不能每次都读 HALCON）；带锁。评审 A 执行中补：最多 4 份、淘汰最久没用的；导入时读成的那份直接放进缓存（示意不读第二遍）；大小上限 20 MB 先于 HALCON 核（示意读盘那条路也挡）；点数上限含等号、可传参（用例用小上限核边界）。
   - HALCON 的 DxfStatus：第一行「N contour(s) read」之外的每一行都是「这部分没读进来」（TEXT、HATCH 等不支持的实体不抛异常），收进 `lstWarnings`，示意说明里点名（评审 A-M1）。
   - 摆放 `asmPlaceDxf(形状, 锚点, 转角)`：先 y 取反（CAD 的 y 向上 → 机台系 y 向下），再绕 DXF 原点转 θ，再平移到锚点（跟随时 = 目标 Mark 质心；没有目标 Mark 落原点并说明）。
5. **组合根接线**（`src/10应用/AsmMachineWiring.h/.cpp`，main.cpp 与用例台架共用）
   - `assemblyMachineScene(方案, 工位, 配方根, 运行时)`：定义取方案（界面线程上的真源）；标定、引擎变量装配上了取运行时（标定库带锁、引擎变量取快照）、没装配上读盘（`recipes/assembly/<工位>/calib.json` 与当前品种的 `.vars.json`）；工件外形按缓存读。
   - `setAssemblyMachineSettings`：写方案、置脏、记审计（照旧中文）。
   - `importAssemblyDxf(方案, 工位, 配方根, 源文件)`：先核工位与现有机台设置、大小不超过 20 MB、读得出（同 `asmReadDxf`），才拷进工位数据目录（按内容命名；同内容的已在就不拷，否则 QSaveFile 原子写入；从数据目录重导自己不拷），再写方案（文件名、原文件名；**摆放保持原样**——执行中改：重导一版改过的图不该丢已调好的位置，要复位用「跟随目标质心」）、记审计。任何一步失败方案不动、文件不拷。
6. **界面**
   - **挂法**：阶段板里加一页。`m_pScroll` 与新的机台页放进 `QStackedWidget`；提示行右端加「工步 | 机台」两个互斥小按钮（动作条已满，提示行有空）；向导里那块阶段板藏掉这对按钮（照 `setPositionTableVisible`）。不改运行画面网格，窗口宽度不变。
   - **机台页** = 示意视图（伸缩）+ 右侧设置栏（定宽，可滚）：「工件外形」导入 DXF…、文件名、跟随目标质心、X / Y / θ、清除；「机械手范围」显示、基座 X / Y、内半径 / 外半径。改了就生效（经钩子写方案，失败在提示行标红并回读方案里的值）。评审修正后的细则：
     - 每个控件只改它那一项（A 转 B：别处写进方案的 6 位小数不被数值框的 3 位小数、范围改写）；
     - 改成没改成：同一句放在阶段板提示行（标红）与设置栏顶上（B-I1：原在设置栏底部，常在可视区外）；被拒时设置栏**强制**回到方案里的值，有焦点的框也回；
     - 轮询回填不动「正在输入」的框（有焦点且框里的字不是值的写法）；提交过的框有焦点也跟着方案变；
     - 数值框只认点击 / Tab 给焦点、没焦点不吃滚轮（B-I2：滚设置栏经过数值框会改值、写方案、记审计；`WheelGuard` 挪成公共头，属性面板共用）；不开按住加速；
     - 没导入工件外形时「跟随」「转角」「清除」灰（改了看不到却要记审计）；跟随时 X / Y 灰；机械手范围关着时四个数灰；
     - 取消「跟随」时 X / Y 先填此刻的锚点（目标质心，按 3 位小数取整；没有目标 Mark 时是原点）：外形不跳到上次手填的位置；
     - 导入在界面线程同步读：读的那一会儿给忙光标；成功提示「已生效（记了审计；保存方案后落盘）」——与位置表、向导同一个说法，说清只置脏；
     - 换工位：上一个工位的摘要、说明、悬停坐标、状态当场清掉，下一次轮询不等 1 秒。
   - **`AsmMachineView`**（QPainter 自画）：包围盒适配（留 8% 边；够宽时把图例那一条让出来）、滚轮以光标为中心缩放（适配倍数的 1/20–200 倍；已在范围外时——比如开了大机械手范围后适配倍数变了——不逼着跳回，只是不再往外走）、左键拖过起拖距离才平移（单击 / 双击时手抖不算拖；从按下那点算起整段平移）、双击回适配；图例（左上）；悬停坐标显示在摘要行右端（**执行中改**：原稿写「底边」，交给宿主显示后悬停不重画视图）。取色走主题，换主题重画。工件外形屏幕点按视口缓存、按半像素去重（每条最后一点总留）；适配视口按「示意 / 尺寸 / 字体 / 语言」缓存（悬停不扫 20 万点求包围盒）；示意结构加编译器生成的逐字段 `operator==`（「没变不重画」不漏字段）。
   - **纯函数 `AsmMachineRows`**（09 层，不碰 QWidget）：视口变换（适配 / 缩放 / 平移 / 机台 ↔ 屏幕）、图例行、摘要（「视野 2 · Mark 4 · 基线 2」）、悬停文字。
   - **取数**：机台页上屏时，阶段板在 200 ms 轮询里至多每秒调一次 `fnMachine`（换了工位不等）；切到机台页、改设置、导入后立刻取一次。
   - **钩子**：`fnMachine(工位) → AsmMachineScene`、`fnSetMachine(工位, AsmMachineDef, *err)`、`fnImportDxf(工位, 源文件, *err)`。

不做（记明白）：

- 随动相机（Q10）：位置的安装方式现在只收固定，示意不画随动视野。
- 机械手的真实运动学与手眼（Q9）；机械手范围这里只是方案里的一组可选数字。
- 3D、CAD 编辑、DXF 写出、R12 以外的 DXF。
- 轴行程（Q4 A-12 留给 Q8 的「UVW 参数加每根轴的行程」）：没有现场数据、示意也用不上，继续留着，记台账。
- 实时轴位：示意不读平台此刻的轴位（界面线程不能阻塞），Mark 与旋转中心都是最近一次拍照时的。

## 1. 裁定（开工前定的；执行中新增的记台账）

- **Q8-R1 机台系原点 = 零位旋转中心**（不是标定基准轴位 Q、不是当前轴位）— 视野、目标 Mark 在机台系里固定，平台走到哪都不漂；与 a 无关的换算式也最简单 — 代价：零位不在行程中间的机台，原点画在边上。
- **Q8-R2 图幅存进标定附带信息**（不另开取尺寸接口）— 标定时就知道，与那份 H 一一对应；界面线程不必问相机（生产端口取尺寸可能阻塞 200 ms）— 代价：老标定要重标一次才有视野框（示意里说明）。
- **Q8-R3 挂在阶段板里切页**（不改运行画面网格）— 定义、钩子、轮询直接复用，窗口宽度不变 — 代价：工步卡片与机台示意不能同时看（路线图写的是并排，以后要并排再拆格）。
- **Q8-R4 机械手范围先做方案里的可选参数**（Q9 接管）— 路线表把它列在 Q8，机械手定义在 Q9 — 代价：Q9 可能改字段，要迁一次（迁移写进 Q9 设计）。
- **Q8-R5 DXF 拷进工位数据目录**，方案只存文件名与摆放 — 方案自带、换机不丢、原文件被删也不影响 — 代价：方案目录多一个文件。
- **Q8-R6 示意只读标定与引擎变量**，不拍照、不读实时轴位 — 界面线程不阻塞 — 代价：Mark 是最近一次拍照时的位置。
- **Q8-R7 机台设置越界报错、不钳位**（与引擎参数的「validate 钳位」不同）— 这是用户填的几何，钳了画出来就是错的；界面的数值框本身有范围 — 代价：手改方案文件写错了，示意说明而不画。
- **Q8-R8 目标视野只在与对象那份不同时另画** — 「沿用对象」时两份逐数相同，画两遍是噪声 — 代价：两份差一点点（重标过一份）也会画两个几乎重叠的框（这正是该看见的）。

## 2. 接口

```cpp
// AssemblyDef.h
struct AsmMachineDef {
    QString strDxfFile;           // 工位数据目录里的文件名（空 = 没导入；导入后按内容命名 workpiece-<SHA-1 前 12 位>.dxf）
    QString strDxfSource;         // 导入时的原文件名（只显示）
    bool    bDxfFollow = true;    // 摆放跟随目标 Mark 质心（假 = 用 dDxfX / dDxfY）
    double  dDxfX = 0.0, dDxfY = 0.0, dDxfDeg = 0.0;
    bool    bRobot = false;
    double  dRobotX = 0.0, dRobotY = 0.0, dRobotRMin = 0.0, dRobotRMax = 500.0;
    bool isDefault() const;  bool validate(QString* pErr) const;
};
// AssemblyDef 加 AsmMachineDef machine；bool setAssemblyMachine(vision::Solution*, const QString&, const AsmMachineDef&, QString*);

// AsmCalibStore.h：AsmCalibExtra 加 int nImageW = 0, nImageH = 0（calib.json 可选键 size）

// AsmMachine.h
struct AsmMachineFov { QString strCamera; AsmRole eRole; bool bHasSize; std::array<align::Vec2, 4> arrCorner; align::Vec2 vCenter, vBench; QStringList lstPositions; };
struct AsmMachineMark { AsmRole eRole; int nPoint; align::Vec2 vPos; double dDeg; QString strPosition; };
struct AsmMachineBaseline { AsmRole eRole; int nFrom, nTo; align::Vec2 vA, vB; double dLengthMm; };
struct AsmMachineAxis { QString strName; align::Vec2 vAt, vDir; bool bAngle; int nSign; };
struct AsmMachineScene { …（见 §0.1） QStringList lstNotes; };
AsmMachineScene asmMachineScene(const AssemblyDef&, const AsmCalibStore&, const AsmVarsData* pVars, const AsmDxfShape* pDxf, const QString& strDxfErr);
bool asmMachineBounds(const AsmMachineScene&, align::Vec2* pMin, align::Vec2* pMax);

// AsmDxf.h
struct AsmDxfShape { QVector<QVector<align::Vec2>> vecPolylines; int nPoints = 0; };
bool asmReadDxf(const QString& strPath, AsmDxfShape* pOut, QString* pErr);
bool asmDxfCached(const QString& strPath, AsmDxfShape* pOut, QString* pErr);
QVector<QVector<align::Vec2>> asmPlaceDxf(const AsmDxfShape&, const align::Vec2& vAnchor, double dDeg);

// AssemblyHooks.h
std::function<assembly::AsmMachineScene(const QString&)> fnMachine;
std::function<bool(const QString&, const assembly::AsmMachineDef&, QString*)> fnSetMachine;
std::function<bool(const QString&, const QString& strSrcPath, QString*)> fnImportDxf;
```

## 3. 用例（先红）

- **01 层 `TestAsmMachine.cpp`**（`AsmVirtualScene` 真值，旋转中心 vRc0 取非零以核原点）：
  - 视野四角 = 真视野（世界 − vRc0），N = 1 / 2 / 4；四角顺序；图幅缺失只给基准点 + 说明。
  - Mark：同一个世界点在两个不同轴位拍，落在同一个机台位置；对象 Mark 在轴位 a 拍 = objectWorld(a) − vRc0；镜像标定角度取反。
  - 基线：长度、连法（2 点一条、4 点四条含首尾）。
  - 旋转中心：零位 = 原点；最近拍照轴位 a → s⊙a；a = 0 时不另给。
  - 运控平台：XYθ 箭头按轴向；UVW 三种构型连接点 y 取反、轴名、正向（σ = −1 反向）；θXY 按 dxySign。
  - 机械手圆环；目标沿用对象只一个视野、不同则两个；缺标定说明点名。
  - `AsmCalibExtra` 图幅 JSON 往返、老文件读成 0、坏值（非正整数）按坏文件。
  - `AsmMachineDef` JSON：缺省不写键、往返、类型不对点名、越界拒；`setAssemblyMachine` 不动方案的各条路、没变不置脏。
  - DXF：HALCON 写一份（矩形 + 圆）读回点与包围盒、y 取反、摆放（转 90° + 平移）；坏文件 / 不存在说原因；缓存命中（改文件后重读）；中文目录可读。
- **界面纯函数 `TestAsmMachineRows.cpp`**：适配（等比、居中、留边）、缩放以锚点不动、缩放上下限、平移、机台 ↔ 屏幕互逆、图例与摘要文字。
- **组合根 `TestAsmMachineWiring`**（放进 TestAsmMachine.cpp）：装配上 / 没装配上两条路取到同一份示意；导入 DXF 拷进数据目录、方案写上、审计一行；读不出的 DXF 拷贝不发生、方案不动。
- **子进程场景 `machine`**：切到机台页、计数（视野 2、Mark 4、基线 2）、缩放平移不崩、导入 DXF 后有外形、开机械手范围、截图 `docs/superpowers/screenshots/2026-10-12-q8-machine.png`；窗口实宽不超过 1600（切页前后一样）。评审 B-I4 后：切页点真按钮、机械手一栏给焦点敲字回车、窗口高度也量。
- **评审修正补的场景**：`machineedit`（设置栏全走真控件：节流、灰显、忙光标、取消跟随预填、只写改动项、焦点与轮询、被拒回读与提示行、滚轮守卫、换工位清字与立刻取）；`machineview`（视图单独测：适配缓存随示意与尺寸、缩放夹住不跳、外形去重、手抖不算拖、整段拖动）；向导场景核「工步 | 机台」藏起。
