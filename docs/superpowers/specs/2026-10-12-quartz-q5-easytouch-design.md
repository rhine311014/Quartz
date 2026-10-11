# Q5 设计：easyTouch 式取样与一键调优（卡尺、找圆、拟合直线）

> 依据：桌面《机器视觉探索.md》§5.4（「取样：先做卡尺、找圆、拟合直线；鼠标悬停时在大图上高亮候选边；单击确定 ROI、极性、阈值；按住 Ctrl 可加多个选择；调过的参数短暂高亮。一键调优：自动阈值、对比度自动估计」）、§6.2 路线表 Q5 行（验收：用例 + 截图）、§6.4 第三组（easyTouch / easyTouch+ 做，Q5）。
> MERLIC 对照：本机 26.03 中文手册与教程视频抽帧（`docs/superpowers/research/2026-10-12-q5-code-survey.md` §9）。凌云光「一键参数自动调优」只有一句话，做法由本设计定。
> 代码摸底：同一份研究文档 §0–§8（行号以 Q4 分支尖为准）。
> 用户 10-11：「直接从Q2开始开发到Q16不是Q10」——中途不停不问，裁定记台账，Q16 结束一次交用户测。
> 分支 `worktree-q5-easytouch`，从 `worktree-q4-platform-kin` 的 `9a43d8b` 开（Q3 / Q4 还没合进 main）。术语以 `CONTEXT.md` 为准。

## 0. 范围

做：

1. **取样算法**（`src/01视觉内核/取样/`，编进 quartz_vision；纯 HALCON + Qt Core，不碰界面）：
   - 光标处的**候选**：卡尺（单边 / 边对）、找圆、拟合直线三类；在光标附近的局部窗口里找边，给出 ROI 与参数建议、图上预览图元、一句话摘要；找不到给原因。
   - **一键调优**：给定工具类型、当前 ROI 与参数，在当前图上估对比度 → 阈值、极性、边缘完整性（找圆 / 拟合直线的 minScore）、找圆的径向搜索半长；不改 ROI。
   - **写参前预检**：跨键约束（sigma ≤ 0.5 × 量测半长、阈值 [1, 255] 等）在这里先核——工位 `applyParams` 整份拒收时只落一条 WARN，界面看不出来（摸底 §7 第 5 条）。
2. **视图取样模式**（`HalconView`）：悬停（停手约 60 ms 才算一次，最新的胜）发光标的图像坐标；单击 / Ctrl + 单击发点选；预览层三态——候选浅蓝（强调色）、确认后绿（OK 色，闪约 0.6 s）、极性与上一次相反时红（NG 色）；拖动照旧平移、滚轮照旧缩放。
3. **编辑器接线**（`PreviewStrip` 标题行加「取样」开关与「一键调优」按钮；`FlowEditController` 编排）：
   - 只对卡尺、找圆、拟合直线可用（别的工具灰着、提示写原因）；与框选 / 掩模会话互斥；开着时冻住画面、锁住换节点（同框选）。
   - 单击 = 把建议写进当前工具（ROI + 参数，一步撤销「取样「卡尺1」」），随即重跑这一个节点。
   - Ctrl + 单击 = 在当前工具后面**追加一个同类工具**并把建议写进它（Quartz 的测量工具一个 ROI 一个结果，见裁定 Q5-R2），选中新工具、取样继续开着。
   - 一键调优：按当前 ROI 估参数，一步撤销「一键调优「卡尺1」」，重跑这一个节点；顶栏一句写改了什么（「阈值 20 → 34，暗到亮」）。
4. **调过的参数高亮**：工具工作区的参数页签与属性面板的编辑器，取样 / 一键调优写过的键蓝色 3 秒（MERLIC：「以蓝色高亮显示几秒钟」）；面板重建时照到期时间重贴。
5. **装配向导第 4 步一键调优**：占位按钮改成可用——对这个装配工位的全部位置 / 记录工位里的卡尺、找圆、拟合直线，用各工位最近一帧跑一键调优，汇总哪几个调了、调了什么、哪几个没图跳过；Mark（形状匹配）照旧走「去训练 Mark」。

不做（记明白）：

- 别的工具的 easyTouch（斑点、计数、读码、形状匹配……MERLIC 有 30 来个工具支持）：Q16 工具库对照补齐时按对照表逐个加，Q5 先把三类测量做透（§5.4 原文）。
- 卡尺阵列 / 趋势边缘的路径取样：它们的路径不是 Roi 类型（十来个独立键），图上也没有拖线段的交互（摸底 §7 第 14 条）。
- 跟随基准的 ROI 反投影：现有框选写的就是预览底图坐标（`PropertyPanel::applyRoi` 直写），取样同口径（裁定 Q5-R3）；反投影随框选一起另议。
- 一键调优改 ROI 位置：只调「看得见边」的参数；ROI 摆在哪由人或取样定。

## 1. 取样算法（`src/01视觉内核/取样/TouchSample.h/.cpp`）

### 1.1 接口

```cpp
namespace quartz::vision::touch {
enum class TouchTool : int { None = 0, Caliper = 1, Circle = 2, Line = 3 };   // 取样的三类工具
TouchTool touchToolOf(const QString& strType);   // "Caliper" / "FindCircle" / "FitLine" → 对应值；别的 → None

struct TouchOptions {
    double  dPickRadiusPx = 6.0;     // 光标找边的半径（图像像素；宿主把屏幕 8 px 按缩放换算过来）
    double  dSearchHalfPx = 160.0;   // 局部窗口半宽（图像像素；找线、找圆第一遍）
    QString strCaliperMode;          // 卡尺当前模式（pairs / pos）：照它出边对或单边
    double  dSigma = 1.0;            // 当前 sigma（量测平滑；建议里夹到 ≤ 0.5 × 量测半长）
};

struct TouchProposal {
    bool    bOk = false;
    TouchTool eTool = TouchTool::None;
    QString strRoiKey;                      // "measureRoi" / "circleRoi" / "lineRoi"
    QVariantMap roi;                        // 照 ROI 形状约定（rect2：row/col/phi/len1/len2；circle：row/col/radius）
    QVariantMap params;                     // 其余要改的键（threshold、transition、measureLength1、minScore …）
    QVector<abi::OverlayItem> vecPreview;   // 预览图元（图像坐标；颜色由视图按状态定）
    int     nPolarity = 0;                  // 1 暗到亮 / −1 亮到暗 / 0 不定（Ctrl 追加时与上一次比）
    double  dContrast = 0.0;                // 估计的边缘对比度（灰度）
    double  dCompleteness = 0.0;            // 找圆 / 找线：有边的量测区占比（0–1）
    QString strSummary;                     // 「圆 R = 40.12 px · 暗到亮 · 对比度 48」
    QString strWhy;                         // 没找到的原因
};

TouchProposal touchPropose(const HalconCpp::HImage& hoImage, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt);
TouchProposal touchTune(const HalconCpp::HImage& hoImage, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams);
bool touchValidate(TouchTool eTool, const QVariantMap& roi, const QVariantMap& params, QString* pWhy);
}
```

- 参数键照插件（`CaliperParams.cpp` / `FindCircleParams.cpp` / `FitLineParams.cpp`）；`09界面` 不能包含 `06检测工具`（源码规则），键名在本模块写一份，**合同用例**用 PluginHost 装真插件核这些键存在、建议喂进去能跑通（§4）。
- 输入图：取第一通道；非 byte 图先 `scale_image_max` 到 byte 再估（阈值的量纲照工具：工具对 16 位图也按原值算，这里的对比度换算回原量纲——实现时核 MeasurePos 对 uint2 的行为再定，用例覆盖 8 位）。
- 局部窗口：光标为中心、半宽 `dSearchHalfPx`，夹到图内；`crop_part` 出小图再算（20 MP 大图上也只动几百像素见方）；坐标加回窗口原点。
- HALCON 的坑照摸底 §7：`EdgesSubPix` 阈值包 HTuple；`clip_region` 不依赖（只用 crop）；空对象判 `CountObj`；算子超时用局部守卫（`set_operator_timeout` 用完即清）。

### 1.2 卡尺

- 找光标处的边：窗口内高斯 σ = `dSigma` 平滑后 `sobel_amp` / `sobel_dir`（或 `edges_image`），在光标 `dPickRadiusPx` 内取幅值最大的像素；没有超过噪声 3 倍的 → 「光标附近没有边」。
- 定方向：该像素的梯度方向（暗 → 亮）= 量测方向。沿这个方向过该点建一个临时量测框（len1 = 3 × 拾取半径 + 2σ，len2 = 2 px），`measure_pos` 取亚像素边点与幅值（带符号）。
- **单边模式**（pos）：ROI 中心 = 边点；φ = 量测方向（rect2 主轴 (−sinφ, cosφ) 即量测方向，见 `CaliperTool.cpp` 有符号位置那段）；len1 = max(10, 2 × 拾取半径 + 4σ)；len2 = 沿边能延伸的半长（同一条边上 ±k 像素内梯度方向一致的长度，夹到 [3, 20]）；transition = positive（量测方向就是暗到亮）；threshold = 0.5 × |幅值|，下限噪声 × 3、上下限 [1, 255]。
- **边对模式**（pairs，缺省）：照 MERLIC 对边口径——从光标那条边出发、**沿光标所在一侧**找极性相反的下一条边（光标在边的哪一侧，就往哪一侧找；剖面上第一条反号且幅值 ≥ 0.4 × 第一条的边）。ROI 中心 = 两边中点；φ = 从第一条边指向第二条边；len1 = 半宽 + 两边各 3σ 余量；transition：两边之间比外侧亮 → positive（第一条暗到亮），暗 → negative；threshold = 0.5 × min(|两条幅值|)；pairSelect 不动。找不到对边 → 「光标那一侧没有成对的边（单边量请把卡尺模式切成单边）」。
- 预览：ROI 框（rect2 四边）+ 边点处一条垂直短线（边对两条）。

### 1.3 找圆

- 第一遍：窗口内 `edges_sub_pix`（canny，α = 1，高阈 = 0.5 × 光标附近最大幅值、低阈 = 0.5 × 高阈），`segment_contours_xld('lines_circles')`，取离光标最近（`distance_pc` 最小、且 ≤ 拾取半径 + 2）的一段；它若是直线段或太短（< 12 点）→ 「光标处的边不像圆弧」；否则 `fit_circle_contour_xld('algebraic')` 得初估圆。
- 第二遍：窗口换成初估圆外接框外扩 15%（夹到图内，最大 1024 × 1024，超出则按比例缩图再找、再按原图回算），同样提边，收**半径容差**内的段（每点到初估圆心距离与 R 之差 ≤ max(3 px, 0.05R)，同 MERLIC 的「半径容差」缺省 10 px 的意思），合起来 `fit_circle_contour_xld('geotukey')` 精估。
- 完整性 = 被收的段覆盖的圆心角 / 360°（按 5° 分箱数有点的箱）。
- 极性：圆内侧环带（R − 3 ~ R − 1）与外侧环带（R + 1 ~ R + 3）平均灰度——内暗外亮 = 由内到外暗到亮。**metrology 圆的量测方向与 positive / negative 的对应**用合同用例实测定号（摸底 §7 第 4 条：找圆 / 拟合直线的极性没有用例钉住），实现照实测结果写。
- 建议：circleRoi = 精估圆；measureLength1 = clamp(round(max(8, 0.1R)), 5, 60)（径向搜索半长：容得下初估偏差）；measureLength2 不动；threshold = 0.5 × 环带梯度中位数（下限噪声 × 3）；transition 照极性；minScore = clamp(0.7 × 完整性, 0.2, 0.9)；sigma 夹到 ≤ 0.5 × measureLength1。
- 预览：精估圆 + 被收的那些弧段（同色）。

### 1.4 拟合直线

- 窗口内提边（同 1.3 第一遍），`segment_contours_xld('lines')`，取离光标最近的直线段；`union_collinear_contours_xld` 把同线的段接起来（最大间隙 = 0.5 × 窗口半宽、角度差 ≤ 3°），取含那一段的那一条；`fit_line_contour_xld('tukey')` 得端点。
- 建议：lineRoi = rect2 沿线（中心 = 两端中点；φ = atan2(−(r2 − r1), c2 − c1)，与 `FitLineTool` 同口径；len1 = 0.95 × 半长；len2 = 搜索半宽 max(8, 4σ)）；threshold、transition 同找圆（两侧灰度定极性；metrology 线的量测方向实测定号）；minScore = clamp(0.7 × 有边量测区占比, 0.2, 0.9)；numMeasures 不动。
- 预览：拟合线段 + 两侧各一条虚线（搜索半宽）。

### 1.5 一键调优（`touchTune`）

- 按当前 ROI 摆量测区（卡尺：ROI 本身；找圆：沿圆 numMeasures 个径向量测框；找线：沿线 numMeasures 个垂直量测框——摆法照 `FitLineTool` 幅值曲线那段的内缩公式），每个量测框 `measure_pos(threshold = 1, all)` 取全部边候选。
- 每个量测框取幅值最大的那条（卡尺边对模式取最宽对的两条）；极性：≥ 80% 同号取那个号，否则 all；对比度 = 这些最大幅值的中位数；噪声 = 每个框里**其余**候选幅值的 90 分位（没有就 2）。
- 阈值 = clamp(max(0.5 × 对比度, 3 × 噪声), 1, 255)，四舍五入到整数；对比度 < 2 × 噪声 → 不改阈值、摘要写「边太弱：对比度 x，噪声 y」。
- 找圆 / 找线：minScore = clamp(0.7 × 「最大幅值 ≥ 新阈值」的量测框占比, 0.2, 0.9)；找圆的 measureLength1 不动（ROI 不动就不改搜索范围）。
- 返回的 params 只含真变了的键（摘要按「键 旧 → 新」写）。

## 2. 视图取样模式（`src/09界面/运行画面/HalconView.h/.cpp`）

- `beginTouch()` / `endTouch()` / `touchActive()`；与 ROI 编辑、拖框、画笔互斥（进取样前宿主先收掉它们；本类再兜底拒）。
- 鼠标移动（左键没按着）：记最新坐标，单发定时器 60 ms 后发 `touchHover(row, col)`（停手才算；移动中只更新坐标）；离开控件发一次 `touchHoverLeft()`。
- 左键按下松开位移 < 3 px：发 `touchClicked(row, col, bool bCtrl)`（修饰键从 QMouseEvent 取）；位移 ≥ 3 px 照旧是平移。
- 预览层 `setTouchPreview(const QVector<abi::OverlayItem>&, TouchShade)`：`Hover`（强调色、线宽 2）、`Confirmed`（OK 色、线宽 3，0.6 s 后自动清）、`Conflict`（NG 色，极性与上一次相反）、`None`。画在全部叠加之后；绘制只在 `HalconView.cpp` 里（源码规则）。
- 光标形状：取样时十字。
- 用例口子：`touchPreviewCount()`、`touchShade()`。

## 3. 编辑器接线

- `PreviewStrip` 标题行（ROI 按钮右边）加「取样」切换按钮与「一键调优」按钮：`setTouchState(bool bAvailable, bool bActive, const QString& strWhy)`；信号 `touchToggled(bool)`、`tuneClicked()`。
- `FlowEditController`：
  - 开取样：节点是卡尺 / 找圆 / 拟合直线、没在框选 / 掩模会话；收掉手上的框选（`wrapUpActiveRoi`）；冻住画面（同 `startRoiDraw`，记下是不是本流程冻的）；锁换节点 / 工位（`lockEditorUiForRoi`）；`view()->beginTouch()`；顶栏挂一句「把鼠标移到边上看建议，单击写进「卡尺1」；按住 Ctrl 单击再加一个；Esc 或再点「取样」退出」。
  - 悬停：取当前节点读的图（输入图与底图同尺寸时用输入图，否则底图；与框选同一坐标系）→ `touchPropose`（界面线程；局部窗口有上限，单次几毫秒到几十毫秒）→ 预览 + 顶栏摘要；没找到写原因、清预览。
  - 单击：`touchValidate` 先核 → 多键 `LiveParamsCommand`（命令名「取样「卡尺1」」，一步撤销）→ 调过的键高亮 → `scheduleAutoRun` 重跑这一节点 → 预览转绿。Ctrl + 单击：`insertTool(同类型, 显示名, 当前节点)` 追加一个 → 建议写进新节点（同一个宏，一步撤销整件事）→ 选中新节点、取样继续开着；新建议的极性与上一次相反时，预览先显示红色，照样能加（MERLIC 口径），顶栏点明。
  - 收尾：再点「取样」、Esc、换节点被拒时、节点被删、进框选 / 掩模、离开调机态 → `endTouch`、解锁、解本流程加的冻结。
- **调过的参数高亮**：`FlowEditController` 发 `paramsTuned(station, node, keys)`；`ToolWorkspace::setTunedKeys(node, keys, 3000 ms)` 给对应页签设属性 `tuned=true`（样式表 `[tuned="true"]` 强调色字与描边，同「必填没连」那套属性选择）；`PropertyPanel::setTunedKeys` 存「键 → 到期」，`rebuild` 造编辑器时贴属性，定时器到期清。工作区显示模型 `WsModel` 不加字段（高亮是瞬时状态，不进 `operator==`）。
- 一键调优按钮：节点可调、有当前帧 → `touchTune` → 有变化：多键命令「一键调优「卡尺1」」→ 高亮 → 重跑；没变化：顶栏「已是合适的值」；边太弱：顶栏写原因。

## 4. 装配向导第 4 步

- `AsmWizardModel::autoTuneChoice()` 改可用（没有可调的工具时灰、写原因）；`AsmWizardHooks` 加 `fnAutoTune(strStation) → AsmAutoTuneReport { QStringList lstLines; int nTuned; int nSkipped; }`。
- 组合根 / 运行画面实现钩子：找这个装配工位的位置工位与记录工位 → 每个工位最近一帧（运行画面记录缓存里的那张；没有就跳过并点名「先拍一次」）→ 工位里每个卡尺 / 找圆 / 拟合直线 `touchTune` → 有变化的整批 `Solution::setParams`（一个工位一次：校验、审计、热更新）→ 汇总行。
- 页面：按钮按下后摘要写在按钮下面（「调了 3 个：目标1·卡尺1 阈值 20 → 34 …；没图跳过 1 个：对象2」）。

## 5. 用例

- 算法（`src/tests/TestTouchSample.cpp`，合成图用 `SyntheticEdge.h` 的 erf 台阶边、圆盘，固定种子加噪）：卡尺单边 / 边对（光标在边的两侧各一次，对边方向跟着变）、找圆（暗盘亮底 / 亮盘暗底、缺一角的圆完整性）、拟合直线（斜线、两段共线接起来）、光标附近没边 / 光标在图边上 / 窗口越界；一键调优（阈值落在噪声与边之间、极性、完整性、边太弱不改）；预检（sigma 超半长、阈值越界）。
- **合同**（`src/tests/TestTouchContract.cpp`）：PluginHost 装真插件，建议写进卡尺 / 找圆 / 拟合直线、跑工具：卡尺量到的宽度 / 位置与真值差 < 0.1 px，找圆圆心与半径 < 0.1 px，找线角度 < 0.05°；建议里的键全在插件 paramSpecs 里；**找圆、拟合直线的 positive / negative 与量测方向的对应在这里定号**（暗盘亮底配 positive / negative 各跑一次，看哪个找得到）。
- 视图与编辑器（子进程界面场景，仿 `TestToolFlowUi`，不合成鼠标、直接发视图信号）：开取样（冻住、锁节点、按钮按下）→ 悬停有预览 → 单击参数写进、一步撤销复原 → Ctrl 单击多出一个同类工具且建议写进它 → 调过的页签带 `tuned` 属性、3 s 后清 → 一键调优改阈值；截图 `docs/superpowers/screenshots/2026-10-12-q5-touch.png`。
- 向导：模型 `autoTuneChoice` 可用；子进程场景按「一键调优」→ 钩子被调、摘要出现（翻 Q2e 两处「一键调优灰（Q5）」锚点）。
- 用例名 ASCII 前缀 `Q5-Tn`。

## 6. 裁定（开工前定的，执行中新增的记台账）

- **Q5-R1** 取样与一键调优的算法放 `01视觉内核/取样/`（quartz_vision），纯 HALCON、不碰界面；界面只接线。代价：键名在本模块与插件各写一份，靠合同用例对齐。
- **Q5-R2** Ctrl + 单击 = 在当前工具后面**追加一个同类工具**（Quartz 的卡尺 / 找圆 / 拟合直线一个 ROI 一个结果；MERLIC 是一个工具多个选择、结果含全部选择）。代价：多选出来的是多个节点，判定要分别挂。
- **Q5-R3** 取样写的 ROI 与框选同口径：预览底图坐标（输入图与底图同尺寸时在输入图上找边）；跟随基准的反投影不做（现有框选也没做）。代价：在零件偏离参考位姿的帧上取样，跟随基准的工具 ROI 会偏——在参考位姿的帧上取样（与框选同样的注意事项）。
- **Q5-R4** 卡尺取样照当前模式：边对模式找光标那条边与**光标那一侧**的对边（MERLIC 对边口径）；单边模式取光标处那条边、量测方向定成暗到亮（transition = positive）。代价：要量另一侧的对边，把光标挪到边的另一侧。
- **Q5-R5** 悬停计算在界面线程、停手 60 ms 才算一次，局部窗口有上限（找圆第二遍最大 1024 × 1024，超出缩图）；不开工作线程。代价：大圆在慢机器上悬停有几十毫秒的迟滞。
- **Q5-R6** 调过的参数蓝色 3 秒，工作区页签与属性面板两处；瞬时状态不进显示模型。代价：3 秒内重建面板以外的地方（节点设置窗口）不亮。
- **Q5-R7** 一键调优只调阈值、极性、找圆 / 找线的 minScore；不动 ROI、sigma、量测框尺寸。代价：ROI 摆偏了调不回来——先取样再调优。
- **Q5-R8** 向导第 4 步一键调优作用于这个装配工位全部位置 / 记录工位里的三类测量工具，用各工位最近一帧；没图跳过点名；形状匹配的 Mark 照旧走「去训练 Mark」。代价：从没拍过的位置调不了。
- **Q5-R9** 取样 / 一键调优写参走多键 `LiveParamsCommand`（一步撤销；Ctrl 追加连插入一起进一个宏）。代价：无。
