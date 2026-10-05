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
