# BV 配置导入夹具（TestBvConfigImporter 用）

`ok/` 是**手写**的最小 BetterVision `VSConfig` 目录：1 个工位（WS0）、2 个品种、2 个标定方案、品种级相机、SearchData、
几个模板目录（Model.xml + 1×1 的 Model.bmp）。元素名与层次照 BV 的格式（规格 `docs/reference/bettervision/07-配置数据模型与持久化.md`），
**数值全是编的，不是从 BV 样例拷来的**。

刻意放进去的情形（用例逐条核对）：

- `CalibParam1` 只写了延时：验证标定参数跨位置复用（X-97）；
- `CalibedResult1` 没有 `PlatRefineOffset`：验证结果跨槽复用（X-97）；
- `TargetModels/Pos1_M2` 没有 Model.bmp、工具类型 301：验证模板记录与告警；
- `CamDisp1` 开了水平镜像：验证告警；
- `CheckModeOnly` 写的是 0：验证「键在即真」（C-10）；
- `nMaxFAJobNums` = 3 而品种只有 2 个：验证按 BV 启动规则补齐（S-CFG-08）；
- `Config.xml` 里的 `FixtureUnknownKey`、各处 P2 段：验证未知键与 P2 字段原样保留。

用例一律先把 `ok/` 拷进临时目录再改，**不要直接改这里的文件**。

## tools/（P2-4a 卡尺精定位工具，TestBvFineLocate / TestAlignImport 用）

`tools/<类型>/Model.xml` 是**手写**的 102 / 103 / 104 / 105 / 302 各一份，键名与层次照 BV 各工具的 `*Param::LoadModelFromFile`
（规格 06 §1.10、§3.1–§3.5），浮点按 BV 的 `%f` 写六位小数；**数值全是编的**，几何对上用例里合成的产品图：

- 102 / 103 / 105：640×480，产品矩形 (200,150)–(440,330)，区域粗定位训练框外扩 4 像素、参考点 (320,240)；四条边 = L0 上、L1 左、L2 下、L3 右，
  由外向内暗→亮；102 是左边、垂直线类型；103 是上边 + 左边、夹角检测（90° ±2°）与灰度检测开着、灰度管控 5 键在但关着、
  预处理三键是非缺省值（FilterEnable 1 / FilterMode 2 / FilterHalfWidth 3，P2-4a 评审 m6：读没读到才分得出）；
  105 四条边、左边带逐卡尺掩模（第 3 个卡尺）、输出模式 1（四角）、区域检查模板开着（BV 目录里另有 Model1.pts：用例按需另写一个占位文件，P2-4a 评审 A5）；
- 104 / 302：产品 (200,140)–(440,340)，暗孔圆心 (360,270) 半径 45，24 个卡尺向心、亮→暗；104 输出模式 1（水平直径）、半径检测 [40, 50]；
  302 是上边 + 左边 + 孔（局外点键名是 `CircleOutLineNum`）。

没有 Model.bmp：用例按上面的几何合成训练图再拷进临时目录。按 `.gitattributes` 的 `text=auto` 存 LF，不要手工改换行。
