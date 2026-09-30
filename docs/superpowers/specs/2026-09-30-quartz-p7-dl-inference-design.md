# P7 深度学习推理（接姊妹项目交付包）设计

> 依据：总体计划 `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` M7（:226-234）；架构 §6.2-6.3（AI 四条规则）、S6；
> 用户 09-29「都做」的整体方案确认「P7 深度学习推理（M7，接姊妹项目 `.hdl` 交付包，ONNX 留 M10）」，各段连续执行，推送 / 开 PR 每次先问。
> 姊妹项目：`E:\DevelopmentTools\QuartzDeepLearningTool`（交付包规格 `docs/superpowers/specs/2026-09-22-推理部署-design.md` §2，代码 `src/12部署/ModelPackage.*`、`Exporter.cpp`）。
> 分支：`p5-expr-calc` 之后另起（P7–P8 一个 PR）。

## 0. 现状（09-30 勘察）
1. **Quartz 这边没有一行推理代码**：`abi/IInferenceEngine.h` 只有声明（`ModelDesc / InferRequest / InferResult`，结果没有放图的位置），`RunContext::pInfer` 从没被赋值，
   `src/02引擎/README.md` 列的 HalconDlEngine / InferenceWorker / OnnxEngine 文件都不存在。总体计划 M7 定的目录号 30–33 已被别的算子占用（最后是 43条件）。
2. **交付包**（一个目录）：`model.hdl`（PyTorch 训的是 `model.onnx`）+ `manifest.json` + 校核报告（文件名目前是双重编码的乱码，不能按名字找）+ `README.txt`。
   清单字段：`qdl_version`（"1"，包格式版本）、`name`、`kind`（classify / detect / segment / anomaly）、`weight_file`、`format`（hdl / onnx）、`precision`（float32 / float16 / int8）、
   `class_names`（顺序 = 输出通道；分割第 0 个是背景）、`input_width / height / channels`、`range_min / max`、`preprocess`（.hdl 为空 = 直接拉伸）、
   可选 `anomaly_threshold` + `anomaly_note`、`vram_infer_mib`、`build_environment{device_name, tensorrt_version, plugin_version, …}`。没有整数版本号、没有权重哈希。
3. **预处理是姊妹项目自己的**（`src/09训练/HalconSample.cpp:47-86`，训练 / 评估 / 部署共用）：通道对齐（单通道 → Compose3 复制三份；三通道 → Rgb1ToGray）
   → `ZoomImageSize(W, H, 'constant')` 直接拉伸 → 转 real → `ScaleImage((max−min)/255, min)`。**用的是原图**：16 位图不先压到 8 位，照这个公式喂（训练就是这么喂的）。
4. **推理调用**：`ReadDlModel` → `QueryAvailableDlDevices('runtime','gpu')` 取第一个、没有退 CPU → `SetDlModelParam('device')`；非 TensorRT 模型设 `batch_size=1`
  （TensorRT 转过的模型**不能**设 batch_size，HALCON #7916）→ `ApplyDlModel`。结果键：分类 `classification_class_ids / _confidences`；分割 `segmentation_image`；
   异常 `anomaly_score` + `anomaly_image`（分数 > 阈值 = NG，相等算 OK；`anomaly_image` 用同一条线 T 取区域）。
5. **本机**：HALCON 26.05（`halcondl.dll`、TensorRT 10 / OpenVINO 的 AI² 插件、CUDA 12.8 运行时都在）；RTX 3080 Ti Laptop。
   姊妹项目测试目录里有能直接用的包：分类 fp32（CPU 可跑）、fp16 / int8（TensorRT，绑这张卡）；异常检测 fp32 ×5（CPU 可跑）；分割 .hdl 只有 TensorRT fp16。

## 1. 子阶段
- **P7a 交付包与推理底座**（`src/06检测工具/00公共/DlPackage.h/.cpp`，编进各 DL 插件与用例）：读清单并校验、判设备能不能跑（TensorRT 包要 GPU）、
  按姊妹项目的公式预处理、选设备并载模型（缓存到包目录 + 设备变了才重载）、按检测区域摆正裁剪（P7-g）、把结果区域按缩放与裁剪矩阵映回原图坐标。用例 `TestDlPackage`。
- **P7b 深度学习分类**（`44深度学习分类/`，类型 `DlClassify`）：出类别名 / 类别号 / 置信度；判定 = 类别在「合格类别」里且置信度 ≥ 下限。
- **P7c 深度学习异常检测**（`45深度学习异常检测/`，`DlAnomaly`）：出异常分数与异常区域；判定 = 分数 ≤ 阈值（缺省用包里的阈值）。
- **P7d 深度学习分割**（`46深度学习分割/`，`DlSegment`）：出各缺陷类的面积与区域；判定 = 每类面积 ≤ 上限。
- **P7e 收尾**：插件显示串与报错的译文、`docs/SDK-插件.md` 补一节、用姊妹项目的真包验收（CPU 与 GPU 各一次）、设计 §3。
  三个节点都用 `scripts/new_tool.ps1` 起步（P6i 的脚手架自己先用一遍）。

## 2. 裁定（P7-a …）
- **P7-a** DL 节点是**普通检测工具插件**：各节点自己持模型、在工位线程上同步 `apply_dl_model`；这一轮**不做**总体计划 M7-T1 的中央推理引擎（HalconDlEngine + 每模型一条常驻线程 + `pInfer`）—
  插件架构与 SDK 一致、不动 abi（`InferResult` 没有放热力图的位置，要加就得升 `kAbiVersion`）、姊妹项目的部署本来就是 batch 1 同步；工位的时间预算照旧在节点之间查 —
  代价：同一个模型在两个工位 / 两个节点各载一份（显存 / 内存各占一份），一次推理慢了不能中途放弃（跑完才查截止时间）。多工位共享、异步放弃真需要时再上 M7-T1，`IInferenceEngine` 声明留着不删
- **P7-b** 节点参数 `modelDir` 指**交付包目录**（Folder 类型），读 `manifest.json` 拿全部预处理参数与类别名；清单校验不过、`kind` 与节点不符、`format` 是 onnx（「ONNX 包留 M10」）都报错不跑 —
  交付包就是姊妹项目定的接口，参数不在节点上重复一份（重复一份就会有两份对不上的时候）— 代价：换模型 = 换目录，不能只换权重文件
- **P7-c** 预处理**逐步照抄**姊妹项目（通道对齐 → 直接拉伸 → 转 real → 按值域线性缩放），包括 16 位图不先压 8 位 — 与训练不一致的预处理会让模型「看起来能跑、判得全错」，
  这是最难查的一类错 — 代价：姊妹项目改了预处理，这边要跟着改（清单的 `preprocess` 字段非空时报「这个预处理本机不认」，不猜）
- **P7-d** 设备参数 `device`：自动（有 GPU 用 GPU，没有退 CPU）/ CPU / GPU；TensorRT 优化过的包（清单 `build_environment.tensorrt_version` 非空或精度 fp16 / int8）只能 GPU，
  选了 CPU 或本机没有 GPU 就报错并说明「在本机重新导出 fp32 包，或换 GPU」；TensorRT 包要用 **AI² 的 TensorRT 加速器设备**（`query_available_dl_devices('ai_accelerator_interface', 'tensorrt')`，姊妹项目就是在它上面优化的），设普通 GPU 设备报 #7742（09-30 验收查出）；包里记的显卡型号与本机不同只记日志、照试（姊妹项目的 `checkCompatibility` 同口径）—
  代价：自动档在没 GPU 的机器上会静默退 CPU，节拍可能慢一个量级（节点耗时照常显示）
- **P7-e** 模型在节点里**缓存**：包目录与设备都没变就不重载（`read_dl_model` 大模型要几百毫秒到几秒）；首次运行时载（不在 `applyParams` 里载，改参不卡界面）—
  代价：换包后第一件多花一次载入时间
- **P7-f** 判定：分类 = 类别 ∈ 合格类别（缺省第一个类别，与姊妹项目「良品在前」的惯例一致）且置信度 ≥ 下限；异常 = 分数 ≤ 阈值（阈值参数 0 = 用包里的；包里没有又没填就报错不跑，
  不瞎定一条线）；分割 = 每个非背景类的面积 ≤ 上限（一个上限管全部缺陷类，面积小于「最小区域」的碎点不计）— 检查项名：分类「置信度」「类别」、异常「异常分数」、
  分割「<类名>面积」（类名来自交付包，是数据，照原样；英文界面下不译，同用户起的规则名）
- **P7-g** 区域：可选「检测区域」（全图 / 矩形）。矩形画在**标准件坐标**里（与读码的识别区、差分比对的检测区同一口径），跟随基准**连旋转与尺度一起摆正**后裁：
  一次 `affine_trans_image_size`（基准的逆，再平移到框的左上角；基准是单位阵、框是整像素时就是逐像素拷贝，09-30 hrunxl 实测），框伸出图外的部分补 0；
  推理出的区域先按拉伸比缩回裁剪图、再过同一矩阵的逆映回原图画叠加（`affine_trans_region` 与 `affine_trans_image` 同属像素口径，不需要 ±0.5 换算）。
  框的中心被推出图外 = 业务 NG（与其它算子的出图预检同口径），不推理。逐个检测分类表登记为 **Eligible**；跟随基准登记为**条件跟随**
  （`NodeRefs.cpp` 的 `baseFollowerSpecs`：检测区域 = 矩形时才读基准，同形状匹配「指定区域」那条）——矩形模式跟着逐个的源进区、每个件各跑一次，
  全图模式不读基准、不进区、对整图只跑一次；`dlRun` 的基准由节点显式传 `ctx.hoBase`（读不读基准写在节点源码里，`TestFieldDecl` 扫源码对账）—
  原稿写的是「按裁剪偏移平移回去」，那只对不转的基准成立：零件转了 30° 时模型看到的是转了的零件加四角的背景，异常检测会把姿态差当缺陷 —
  代价：每次推理多一次框大小的仿射（亚毫秒级）；整图模式不裁不转，零开销
- **P7-h** 这一轮不做（各自理由）：检测（姊妹项目的检测包都是 ONNX → M10）、深度 OCR（M7-T4，另立）、样本页（M7-T5：整图按判定存图已有，ROI 截图导出另立）、
  投票（架构规则 1，「连续 N 帧一致才改判定」要跨件状态，另立）、工位级「AI 缺值降级」开关（架构 L617 的政策还没定）、显存探测（清单的 `vram_infer_mib` 只在载入模型那条日志里带一句；实际用的设备进结果字段 `device`）
- **P7-i** 用例不依赖 GPU 与姊妹项目的目录：底座与三个节点用 HALCON 自带的预训练模型现场拼一个交付包（临时目录写清单）跑 CPU；
  姊妹项目的真包只在验收时用（包不在就跳过，同 HALCON 例图的口径）。09-30 hrunxl 实测三个可用的模型：
  分类 `pretrained_dl_classifier_compact.hdl`（224×224×3，10 类，结果另带 `classification_class_names`）、
  分割 `pretrained_dl_segmentation_compact.hdl`（500×500×3，3 类；**`segmentation_image` 是 real 图不是 byte**，取类别区域按 c±0.5 取阈值）、
  异常 `pretrained_dl_anomaly_global_context.hdl`（256×256×3，没训练也能推理，出 `anomaly_score` + real 的 `anomaly_image`）；
  `initial_dl_anomaly_medium.hdl` 没训练推理报 #7881，不能用

## 3. 进度与做的时候查出的事
- **P7a 交付包底座**（09-30，`9159e75`）：`DlPackage.h/.cpp`——清单校验、照抄预处理、模型缓存、按基准摆正裁剪、结果区域映回、推理会话。查出：
  1. P7-g 原稿「按裁剪偏移平移回去」只对不转的基准成立 → 改成按基准连旋转与尺度一起摆正后裁（一次 `affine_trans_image_size`，基准的逆再平移到框的左上角），区域过同一矩阵的逆回原图。
  2. 分类 / 检测模型的 `class_ids` 是只读派生值（写了报 #1302，姊妹项目 `HalconTrainBackend.cpp:397` 早记过），分割的可写 → 「号不是 0…N−1」的用例改用分割模型造；
     类别号一律按模型 `class_ids` 的位置对到清单名字，不拿号当下标。
  3. HALCON 的 `clip_region`（缺省开）把区域裁到进程迄今见过的最大图幅：生产里原图总是先进来的，不受影响；用例只跑映回时要先建一张原图大小的图，不然裁空。
- **闸门修复**（09-30，`d983361`）：P7a 闸门时节点健康只认出 8 个节点里的 4 个照报 PASS——PowerShell 捕获 exe 输出按控制台代码页解码，经 Python 子进程调时是 GBK，
  中文节点名把「 avgUs=」前的空格吞了。`check_node_health.ps1` 加三道：解码设 UTF-8、正则容忍、以 ASCII 行首计数兜底（少了判 FAIL）。
- **P7b 分类**（09-30，`54b1a2d`）：脚手架 `new_tool.ps1` 起步（P6i 之后第一次用，六处登记一次到位）；三个节点共用的 `DlNode.h`（五个参数 + `dlRun` 骨架）。查出：
  1. 判定页 / 运行画面「改限」按「检查项来源字段 + Min/Max」找判定档参数（`JudgeMath::limitKeysFor`）→ 判定参数键起名 `confidenceMin` / `scoreMax` / `classAreasMax`，用例用 `limitKeysFor` 核。
  2. 「逐个检测区的成员」与引用体检靠 `NodeRefs.cpp` 的 `baseFollowerSpecs()` 判谁读基准，`TestFieldDecl` 还扫 `*Tool.cpp` 里的 `ctx.hoBase` 对账 →
     登记为「检测区域 = 矩形」条件跟随（同形状匹配「指定区域」），`dlRun` 的基准由节点显式传 `ctx.hoBase`。原想加一条「全图不能逐个跑」的体检规则——条件跟随之后全图模式本来就不进区、只跑一次，规则多余，撤掉。
  3. 引擎运行时照样把基准交给每个节点（`FlowEngine.cpp:613`），所以登记只影响体检与区的划分，不影响框跟不跟基准。
- **P7c 异常检测**（09-30，`95057b1`）：GC 异常模型的 `anomaly_score` 就是 `anomaly_image` 的最大值（09-30 hrunxl 两张图实测）→ 分数没过线时超线区域为空，画出来与判定一致。
  顺带查出 P7b 漏跑 `i18n.py check`：分类节点列类别的分隔符「、」没走翻译 → 补；闸门脚本加上 `check`。
- **P7d 分割**（09-30，`ba5a06f`）：分割 compact 的 `segmentation_image` 是 real 图 → 按号 ± 0.5 取区域；面积先映回原图再分连通块（按原图像素算）；
  空区域做连通域会留一个面积 0 的对象 → 碎点门槛至少 1 px²。
- **P7e 收尾与验收**（09-30）：`docs/SDK-插件.md` §8「深度学习节点」、README 路线表、姊妹项目真交付包验收（见 `docs/验收记录-P7.md`）。查出：
  1. **TensorRT 包在 GPU 上报 #7742**：姊妹项目在 AI² 的 TensorRT 加速器设备上优化，推理也得用它（设普通 GPU 设备或不设都报 #7742，hrunxl 核过）→
     底座对 TensorRT 包改从 `query_available_dl_devices('ai_accelerator_interface', 'tensorrt')` 取设备；修好后分类 fp16 / int8 稳态 6 ms、分割 fp16 19–40 ms。
  2. 分类 fp32 在 GPU 上对 big 判「次品 0.525889」，与姊妹项目评估记录 0.5258889 逐位一致；异常分数与清单里的标定统计（0.5394 / 0.4709 / 0.4272）逐位一致——预处理对上了。
  3. int8 包把 big 从「次品 0.52x」翻成「良品 0.516」：临界件上量化改了判定，校核报告是交付流程的事，Quartz 照包跑。
