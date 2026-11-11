# 标定两层共存 + 手填像素当量（设计说明）

> 2026-11-11，用户原话：「这里更新一个手动输入像素当量功能，还有内参标定和九点标定比例标定都是共存关系不应该选了其他的就替换掉内参标定」；
> 确认：「同意，X/Y 分开填，开始做」。
> 场景：检测工位的标定向导（5 步：① 选模式 ② 输入 ③ 计算 ④ 校验 ⑤ 保存）。对位 / 装配工位的标定（`AsmCalibStore`）是另一套，**不动**。

## 1. 两层模型

标定表（`CalibTable`，`abi::ICalibView` 的唯一实现，`<工位>.calib.json` 的唯一读写方）拆成两层，各存各的、互不覆盖：

| 层 | 内容 | 谁装载 | 谁清除 |
|---|---|---|---|
| **内参层** | 相机内参、畸变、板位姿（原来 Plate 那块数据）、重投影残差、备注、做的时间 | `setPlate` | `clearIntrinsics` |
| **映射层**（像素 → 物理，二选一） | 比例（**X、Y 两个值**）或九点（点对 + 仿射 / 投影）、残差、备注、做的时间、**基于哪种像素**、**基于的内参指纹** | `setScale` / `setScaleXY` / `setNPoint` | `clearMapping` |

- `replaceLayerFrom(层, 源表)`：把一层整份换成源表的（源表没有这一层就清掉），另一层不动——向导把「新解出来的那一层」并进已有标定。
- 映射层的 `basis`：`raw`（相机原始像素）/ `undistorted`（按内参去畸变之后的像素）。`undistorted` 的映射建立时记下当时内参的**指纹**。
- 指纹 = SHA-1(型号 + 内参数值逐个 `%.17g` 以 `|` 连接) 的前 16 位十六进制。**不含**板位姿 / 板描述 / 姿态张数（板放哪、拍几张不改变去畸变）。
- 去畸变 = HALCON `change_radial_distortion_points`，目标内参 = 同一份内参用 `change_radial_distortion_cam_par('fixed', 0…)` 把畸变系数置 0
  （焦距 / 主点 / 像元 / 倾斜都不变：去畸变后的像素与原像素在画面中心重合、尺度一致）。除式型号 1 个系数，多项式型号 5 个；14 种面阵型号的往返互逆由用例钉住。
  若某型号建不出去畸变内参，只影响「基于去畸变像素」的映射（不能建、已有的判不可用），不影响只用内参层。

## 2. 运行时按层取用

| 工位标定的状态 | `pixelToWorldMm` / `lengthMmAt` / `areaMm2At` | 备注 |
|---|---|---|
| 只有映射层 | 照旧（与两层共存之前逐位相同） | X = Y 的比例也逐位相同 |
| 只有内参层 | 照旧（原来的 Plate 模式，逐位相同） | |
| 映射 `undistorted`、指纹与内参一致 | **先去畸变，再套映射**（叠用）；`nonlinear()` = 真 | 反向：映射的逆 → 再加畸变 |
| 映射 `raw`、同时有内参层 | 直接套映射，**不叠内参**（与「只有映射」逐位相同） | 状态说明：「映射是在没有内参时做的，没有和内参叠用；把映射重做一次就能叠用」 |
| 映射 `undistorted`，内参没了 / 指纹不一致 / 去不了畸变 | **标定不可用**：`hasScale()` = 假，换算失败写 NaN，`unusableReason()` =「内参变了，映射要重做」/「内参层没有了，映射要重做」 | 不许静默算；像素转物理报 `ConfigError` 并转述原因 |
| 几何校正（`rectifyMap`） | **只要有内参层就能做**，与映射层无关 | 映射过期也不影响；只有映射层仍拒 |

- 映射过期的标定**读得进来、存得回去**（不因为「读成功了」就当没事，也不丢用户的映射数据），只是运行时不可用；重做映射（按新内参）后恢复。
- 向导的求解：`pOut` 里已有的另一层原样保留。有内参层（且去得了畸变）时，做比例 / 九点的像素**自动先去畸变再拟合**，映射记 `undistorted` + 当时内参指纹；
  在图上点两点量比例时，像素长度也按去畸变后的两点量（回显注明「已按内参去畸变」）。没有内参层时记 `raw`。手填像素当量有内参层时同样记 `undistorted`
  （手填的像素长度 / 像素当量被当作已是去畸变后的量——向导无从知道你填的数怎么来的；第 ① 步的「这次会……」说明里已写明新映射建立在去畸变后的像素上）。

## 3. 各向异性（比例 X ≠ Y）各调用点的口径

| 调用点 | 口径 |
|---|---|
| `pixelToWorldMm` / `worldMmToPixel` | X = sx·col、Y = sy·row（矩阵 `[0 sx 0; sy 0 0]`，逆 `[0 1/sy 0; 1/sx 0 0]`） |
| `lengthMmAt(row, col, L, θ)` | 两端点各自映射再求距离 = L·√((sx·cosθ)² + (sy·sinθ)²)，**按方向** |
| `areaMm2At` | 雅可比行列式 = sx·sy |
| `mmPerPixel()`（标称比例） | **几何平均 √(sx·sy)**；X = Y 直接取 s 本身（不过 √(s·s)，保证逐位相同） |
| `worldFromPixel()` | 映射矩阵本身（精确）；叠用 / 只有内参时是整幅图 5×5 网格的最小二乘一阶近似 |
| `05像素转物理` 圆直径 | 横、竖两条对径弦平均 = r·(sx + sy)（原来就是两弦平均，不改；X = Y 时逐位相同） |
| `05像素转物理` 两点 / 单点 | 经 `pixelToWorldMm`，各轴各乘各的 |
| `05像素转物理` 输出的 `mmPerPixel` 标量 | 同标称比例（几何平均） |
| 图像源页「像素当量」 | 显示标称比例，另起一行写「比例 X … / Y … mm/px」（`statusNote`） |
| `22几何校正` 的 `pixelSize` | 与映射层无关（由内参 + 位姿算，正方形像素） |
| 精度体检 / 校验 | 走 `pixelToWorldMm` 精确档，不涉及标量比例 |

## 4. 文件格式

**写哪个版本（20261111 裁定，按内容要的最低版本写）**：单层、X = Y、基于原始像素的标定（含只有内参层 / 只有比例 X = Y / 九点）写 **v1**（已发布的 1.0.0 读得了）；
两层共存、比例 X ≠ Y、映射基于去畸变像素的写 **v2**。顶层 `copiedFrom{camera,time}`（P4 手动复制）v1 / v2 都可带（旧读者当未知键忽略）。读：v1、v2 都认。
下面是 v2 的形状：

**新格式（version 2）**：

```json
{
  "version": 2, "unit": "mm",
  "intrinsics": { "cameraType": "...", "camPar": [...], "pose": [...], "plateDescr": "...", "imageWidth": 0, "imageHeight": 0,
                  "poseCount": 0, "residual": {...}, "note": "...", "time": "2026-11-11T14:20:05" },
  "mapping":    { "mode": "scale|nPoint", "basis": "raw|undistorted", "intrinsicsFp": "16 位十六进制（undistorted 才有）",
                  "scale": { "mmPerPixelX": 0.05, "mmPerPixelY": 0.02 }  /  "nPoint": { "projective": false, "points": [...] },
                  "residual": {...}, "note": "...", "time": "..." }
}
```

两块各自可缺；两块都缺 = 空标定。**老文件（version 1，只写当前模式那一块）照常能读**：`scale`（单值 `mmPerPixel` → X = Y）/ `nPoint` 读成映射层（`raw`），
`plate` 读成内参层，顶层的 `note` / `residual` 归那一层；读回的模型与直接装载同一份数据**逐位相同**（用例钉住）。
`version` 不是 1 或 2（比本程序新）响亮拒绝，原状态不变；映射模式 / 像素基准认不出同样拒绝（不当成 `raw` 静默地不叠内参）。

**新格式被旧版软件读会怎样**：旧版 `CalibTable::fromJson` 要求 `version == 1`，读到 2 会返回「标定文件版本 2 不认识（本程序只认 1）」并**拒绝**——
`StationRunner` 记一条 Warn，该工位当作没有标定（像素转物理报「本工位没有标定」）。不会半读、不会读出错值。回退到旧版软件必须重新标定，
或用新版先把两层之一清掉也没用（仍是 v2）。这是「文件格式升一版」的既定代价，所以 P4 起改成按内容要的最低版本写（上面）：只有真需要 v2 的才写 v2。

## 5. 向导（CalibWizard）

- 第 ① 步：已有标定列出每一层（内参层：镜头 / 姿态数 / 残差 / 做的时间；映射层：比例 X / Y 或九点 / 基于哪种像素 / 叠用情况），
  并随所选模式写「这次会替换映射层、保留内参层」/「会替换内参层、保留映射层（这份映射是按旧内参去畸变后做的，内参一换它就要重做）」。
  原来的「这个工位已有标定：xxx（做完本向导会覆盖）」删除。
- 「清除内参层… / 清除映射层…」：弹确认（缺省「否」）；确认后把去掉这一层的标定写成工位标定文件并关闭向导（Accepted），宿主走与保存同一条通路
  （写方案路径 → 重装工位 → 标定文件字节变了登记一步撤销）。**撤销后两层都回到原样**（撤销按文件字节，本来就整份还原）。
- 第 ② 步比例页：输入方式「量已知长度」（原样，X = Y）/「直接填像素当量」（X、Y 两个框，范围 1e-6 ~ 1000 mm/px，8 位小数，「X、Y 相同」勾选，回显 µm/px）。
- 第 ③ 步求解从已有标定出发（`m_table = m_tableBase`），失败时不变；摘要说的是刚解的那一层，两层都有时末尾补每层一行。
- 打开已有标定：映射层存在时停在它的模式，板型照内参层记的还原。

## 6. 重复去畸变的坑（几何校正后的图）

> **P4 更新**：下面这段是 P1–P3 时的现状；P4 已实现防重复校正，见 §9.4。

现状（P3 时，读代码确认）：`RectifyTool(mode=calib)` 输出的校正图是**另一套坐标系**（世界毫米 / `pixelSize`，原点 `originRow/Col`），
下游量出来的像素长度要自己乘 `pixelSize`；`05像素转物理` **总是**把上游给的像素当原图坐标去畸变 + 套映射，且当前 `RunContext` / `ResultTable`
里没有「这张图是不是校正过的」的信息，所以把校正图上的量测接进 `05像素转物理` 会重复校正（README 已写「别接」）。**这条风险共存前就有，本次没有新增也没有消除**。

本次做对的部分：`CalibTable` 内部每次 `pixelToWorldMm` 只去畸变一次（映射层与内参层不会各去一次）；几何校正只看内参层，与映射层的
叠用 / 过期无关；映射基于 `raw` 时即使有内参层也不叠。**建议后续**（需改 ABI，超出本单）：校正图输出带「已校正」标记，`05像素转物理` 在上游链含它时直接拒绝。

## 7. 改了语义的接口

| 接口 | 新语义 |
|---|---|
| `CalibTable::setScale / setNPoint / setPlate` | **只换自己那一层**（原来 `clear()` 整表）；失败时原状态不变 |
| `CalibTable::mode()` | 主层：有映射层取映射层的（Scale / NPoint），否则有内参层 = Plate，都没有 = None |
| `CalibTable::hasScale()` | 「有可用的标定」：映射过期时为假（原来 mode ≠ None 即真） |
| `residual() / setResidual() / note() / setNote()` | 主层的（同 `mode()`）；新增逐层的 `mapResidual / intrinsicsResidual / setIntrinsicsResidual / mapNote / intrinsicsNote / setMapNote / setIntrinsicsNote` |
| `mmPerPixel()` | 比例 X ≠ Y 取几何平均；不可用时 0 |
| `nonlinear()` / `worldFromPixel()` | 叠用时为真 / 整幅图一阶近似；不可用时假 / 单位阵 |
| `plate()` | 内参层数据（没有内参层时是缺省值，用 `hasIntrinsics()` 判） |
| `toJson / fromJson` | 写 v2、读 v1 / v2（见 §4） |
| `ICalibView` | 末尾追加虚函数 `unusableReason()`、`statusNote()`（缺省返回空串；P4 起 `kAbiVersion` 升到 6，见 §9.5） |
| `CalibSolver::solveScale / solveNPoint` | 只换 `pOut` 的映射层；有内参层时自动基于去畸变像素；新增 `solveScaleXY`；板标定的备注 / 残差归内参层 |
| `solveWizard(input, pOut)` | `pOut` 可预先放已有标定，只换这次做的那一层 |
| 新增 | `hasIntrinsics / hasMapping / mappingMode / mappingBasis / mappingIntrinsicsFp / intrinsicsFingerprint / mappingStale / mappingUsesIntrinsics / canUndistort / undistortPixel / distortPixel / clearMapping / clearIntrinsics / replaceLayerFrom / scaleX / scaleY / layerNote` |
| `PrecisionWiring` | 「是标定板方式」改成「有内参层」 |

## 8. 验证

用例：`TestCalibTable`（⑦ P1：X / Y 比例、X = Y 逐位）、`TestCalibLayers`（P2 老文件读回 / 两层共存 / v2 文件 / 整层替换 / 指纹；P3 叠用数值 / 过期拒绝 /
老行为逐位不变 / 几何校正只看内参层 / 去畸变往返与 14 种型号）、`TestCalibWizardLogic`（求解只换自己那层、层说明文案、v2 还原、叠用与过期摘要）、
`TestPixelToPhysical`（X ≠ Y 整个节点、过期报人话原因）、`TestToolFlowUi` 场景 `calibscale` / `calibmap`（向导界面）。
叠用数值判据：κ = −3000 的合成相机，九点 / 比例叠用去畸变后画面各处误差 < 1e-4 mm，不叠 > 0.05 mm，至少差两个数量级。

## 9. P4：多路检测工位每台相机各自一份标定

**口径（用户 11-11 批准）**：标定按**相机**归属，不按图像源节点（两路共用一台相机就只有一份）。主相机（`lstCameras[0]`，或图像源 camera 为空的一路）沿用老键
`calibration` 与老文件 `<工位>.calib.json`；其余相机 `cameraCalibrations{相机: 路径}`（**只在非空时写**，老方案存盘逐字节不变）与 `<工位>.<相机>.calib.json`。
没做的那一路就是没标定，**绝不自动复制、绝不借用别的路**。

### 9.1 节点 → 来源相机（内核 `CalibSet.h/.cpp`，唯一出处）
- 节点上游 = 参数里点名的节点（`imageFrom` / `nodeA` / `nodeB` / 表达式 `{节点.字段}`，按最后一个点切）；一个都没点名退回连线上游。数值节点跟「数值从哪量的」走。
- 图像源：camera 参数就是来源（空 / 主相机名 = 主相机；`source = file/folder` 也算主相机）。
- 路径上记「经过的几何校正节点」（仅 `Rectify` 且 `mode = calib`；`align` 等不算）。
- 边角：输入来自多台相机 → 配置错误「先各自换算成毫米再合并」；一路校正一路没有 / 经过不同校正节点 → 配置错误；找不到图像源 → 按主相机；成环不挂死（访问集）；
  单相机工位（相机数 < 2，含旧调用方）所有节点用同一份，与 P4 之前逐位相同；多相机工位这一路没标定 →「这一路（相机 X）没有标定」。
- `StationRunner::calibBindingOf(node)` / `ICalibSource::bindingOf` 经 `RunContext::pCalibs`（ABI v6 尾部字段）给工具；`pCalib` 仍是主相机那份（老调用方 / 用例）。
  `LocalFlowRunner`（试跑）与 `StationRunner` 共用 `CalibSet`，试跑缓存键按每个标定文件（路径 + 修改时间 + 大小）。

### 9.2 向导与入口
- 向导带站 + 相机：标题、第 ① 步写明相机；底图取这一路相机的帧（`calibFrameOfCamera`，调机图里没有它的帧退回主帧并记日志）；采图缺省选该相机；存到该相机的文件，撤销备份该文件。
- 「从其它相机复制标定…」：只在别的相机已标定时露；选来源 → 确认（缺省「否」）→ 两层整份复制、标明「复制自 相机X（时间）」→ 保存关闭 → 宿主记审计、一步可撤销。不能从自己复制。
- 入口：图像源页「去标定…」带卡上指着的相机；顶栏「标定」在多相机工位先弹窗选相机（列出各自已 / 未标定）；工具页「未标定」提示按选中工具的来源相机判。
- 图像源页「像素当量」卡按相机说（多相机时写「这一路（相机 X）没标定」，不再「工位一份」）。
- 改名：每台相机的标定文件各自按 `<原名>.<相机>.calib.json` 跟着搬（手工指定的路径不动）。改图像源的相机后卡片显示新相机的标定状态。
- **删掉相机不会自动删它的标定文件，也不清方案里的 `cameraCalibrations` 项**（文件留在 recipes 里，路径仍写在方案中；同名相机加回来时原标定还在，要清请手工删文件与该项）。

### 9.3 文件
v1 / v2 最低版本写法与 `copiedFrom` 见 §4。清掉最后一层：文件写成空标定（撤销靠字节变化登记），但向导交回空路径，宿主清掉方案里的标定引用。

### 9.4 防重复校正（P4 实现）
`05像素转物理` 发现输入链经过 `mode = calib` 的几何校正节点：用本地 `RectifiedCalib`（`ICalibView` 外形）按该校正节点的 `pixelSize` / `originRow` / `originCol` 换算，
长度 / 面积 / 点 / 圆直径都走同一份换算代码；`几何校正` 的输入已经是校正图则拒绝（避免二次去畸变）。

### 9.5 ABI
`RunContext` 尾部加 `const ICalibSource* pCalibs`（`sizeof` 96 → 104，Debug），`kAbiVersion` 5 → 6，`TestAbi` 钉 `sizeof` 与版本。同包发布，旧插件 DLL 因版本不等不加载。

## 10. 评审意见处理（P1–P3 评审报告 `.tmp_test/fix/review_calib_p123.md`）
见交回报告的「评审意见处理表」。
