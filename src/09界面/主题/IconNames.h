#pragma once
// 20261028 ZJH P3-b 视觉体系：界面图标名表（= resources/icons 下的 Lucide 文件名去掉 .svg）。
// 业务代码只引用这里的常量，不在各处手写字符串——改名、换图标只动一处；TestIcons 逐个核对资源里真有这个文件
namespace quartz::ui::icons {

// 20261028 ZJH 产线控制与模式
inline constexpr const char* kPlay = "play";                     // 启动 / 试跑
inline constexpr const char* kStop = "square";                   // 停止
inline constexpr const char* kSingle = "step-forward";           // 单次
inline constexpr const char* kNextFrame = "skip-forward";        // 下一帧
inline constexpr const char* kPause = "pause";                   // 预览停检
inline constexpr const char* kModeRun = "monitor-play";          // 生产
inline constexpr const char* kModeSetup = "wrench";              // 调机
inline constexpr const char* kUndo = "undo-2";                   // 撤销
inline constexpr const char* kRedo = "redo-2";                   // 重做
inline constexpr const char* kLive = "film";                     // 实时 / 文件回放（相机来源）
// 20261028 ZJH 方案、配方与页面入口
inline constexpr const char* kSolution = "folder";               // 方案
inline constexpr const char* kFolderOpen = "folder-open";        // 打开 / 选目录
inline constexpr const char* kRecipe = "book-open";              // 配方
inline constexpr const char* kRecipeManage = "library";          // 配方管理
inline constexpr const char* kWorkbench = "workflow";            // 工作台
inline constexpr const char* kTemplate = "scan";                 // 模板制作 / 模板设置
inline constexpr const char* kDevice = "cpu";                    // 设备
inline constexpr const char* kAlign = "move";                    // 对位
inline constexpr const char* kCalib = "crosshair";               // 标定
inline constexpr const char* kUiDesign = "layout-dashboard";     // 界面（设计器）
inline constexpr const char* kUser = "user-round";               // 用户
inline constexpr const char* kLogout = "log-out";                // 注销
inline constexpr const char* kLogin = "log-in";                  // 登录
inline constexpr const char* kSettings = "settings";             // 系统设置
inline constexpr const char* kThemeDark = "moon";                // 当前深色（点了切浅色）
inline constexpr const char* kThemeLight = "sun";                // 当前浅色（点了切深色）
inline constexpr const char* kExit = "power";                    // 退出
// 20261028 ZJH 状态与提示
inline constexpr const char* kAlarm = "triangle-alert";          // 报警 / 警示
inline constexpr const char* kBell = "bell";                     // 报警页签
inline constexpr const char* kHistory = "history";               // 历史
inline constexpr const char* kInfo = "info";                     // ⓘ 说明 / 提示横幅
inline constexpr const char* kError = "circle-x";                // 出错 / NG
inline constexpr const char* kOk = "circle-check";               // 通过 / OK
inline constexpr const char* kWarnCircle = "circle-alert";       // 缺值 / 注意
inline constexpr const char* kCheck = "check";                   // 勾
inline constexpr const char* kClose = "x";                       // 关闭 / 移除
inline constexpr const char* kLock = "lock";                     // 锁定
inline constexpr const char* kDisk = "hard-drive";               // 存图 / 磁盘
inline constexpr const char* kTimer = "timer";                   // 运行时长
inline constexpr const char* kMemory = "memory-stick";           // 内存
inline constexpr const char* kClock = "clock";                   // 时间
inline constexpr const char* kStar = "star";                     // 缺省 / 收藏
inline constexpr const char* kEmptyImage = "image-off";          // 空状态：没有图
inline constexpr const char* kInbox = "inbox";                   // 空状态：列表空
inline constexpr const char* kEmptySelect = "square-dashed-mouse-pointer";   // 20261028 ZJH P3-g 空状态：还没选（点左边 / 列表里的一项）
inline constexpr const char* kToolPanel = "wrench";              // 20261028 ZJH P3-i 区块：工具面板
// 20261028 ZJH 通用动作
inline constexpr const char* kAdd = "plus";                      // 加
inline constexpr const char* kAddBox = "square-plus";            // 添加工具
inline constexpr const char* kRemove = "minus";                  // 减 / 缩小一档
inline constexpr const char* kDelete = "trash-2";                // 删除
inline constexpr const char* kClear = "eraser";                  // 清空
inline constexpr const char* kSave = "save";                     // 保存
inline constexpr const char* kSend = "send";                     // 真发
inline constexpr const char* kSearch = "search";                 // 搜索
inline constexpr const char* kRefresh = "refresh-cw";            // 刷新 / 重读
inline constexpr const char* kEdit = "pencil";                   // 编辑 / 改名
inline constexpr const char* kCopy = "copy";                     // 复制
inline constexpr const char* kImport = "download";               // 导入
inline constexpr const char* kExport = "upload";                 // 导出
inline constexpr const char* kView = "eye";                      // 查看
inline constexpr const char* kFilter = "filter";                 // 筛选
inline constexpr const char* kLink = "link";                     // 连接
inline constexpr const char* kUnlink = "unlink";                 // 断开
inline constexpr const char* kTest = "plug-zap";                 // 测试连接
inline constexpr const char* kTable = "table-2";                 // 布局 / 表
inline constexpr const char* kDrag = "grip-vertical";            // 拖动把手
inline constexpr const char* kFile = "file";                     // 文件
inline constexpr const char* kImage = "image";                   // 图像 / 输入图
inline constexpr const char* kTrigger = "zap";                   // 触发器
inline constexpr const char* kBranch = "git-branch";             // 条件 / 分支
inline constexpr const char* kSampleTool = "pipette";            // 取样
inline constexpr const char* kTune = "wand-sparkles";            // 调优
inline constexpr const char* kTrain = "graduation-cap";          // 训练
inline constexpr const char* kCheckup = "stethoscope";           // 精度体检
inline constexpr const char* kDrawOnImage = "square-dashed-mouse-pointer";   // 在图上画
// 20261028 ZJH 方向与展开
inline constexpr const char* kChevronDown = "chevron-down";
inline constexpr const char* kChevronRight = "chevron-right";
inline constexpr const char* kChevronLeft = "chevron-left";
inline constexpr const char* kChevronUp = "chevron-up";
inline constexpr const char* kArrowUp = "arrow-up";              // 上移
inline constexpr const char* kArrowDown = "arrow-down";          // 下移
inline constexpr const char* kArrowLeft = "arrow-left";
inline constexpr const char* kArrowRight = "arrow-right";
inline constexpr const char* kInput = "arrow-down-to-line";      // 输入（从上游拿）
inline constexpr const char* kOutput = "arrow-down-from-line";   // 输出（给下游）
inline constexpr const char* kSubItem = "corner-down-right";     // 子项（原 ↳）
// 20261028 ZJH 图像视图与区域
inline constexpr const char* kZoomIn = "zoom-in";
inline constexpr const char* kZoomOut = "zoom-out";
inline constexpr const char* kFit = "maximize";                  // 适应窗口
inline constexpr const char* kRoiRect = "square-dashed";         // 矩形区域
inline constexpr const char* kRoiCircle = "circle-dashed";       // 圆 / 圆环区域
inline constexpr const char* kRoiPolygon = "pentagon";           // 多边形区域
inline constexpr const char* kCircle = "circle";                 // 空心点（原 ○）
inline constexpr const char* kCircleDot = "circle-dot";          // 圆环带中心点（不是实心点：实心状态点用 DotIcon.h 的 dotIcon）
inline constexpr const char* kDiamond = "diamond";               // 菱形（原 ◆ ◇）
inline constexpr const char* kScanLine = "scan-line";            // 工位
// 20261028 ZJH 区块与工具库类别
inline constexpr const char* kLayers = "layers";                 // 工位列表
inline constexpr const char* kListTree = "list-tree";            // 节点
inline constexpr const char* kListChecks = "list-checks";        // 检查项
inline constexpr const char* kBoxes = "boxes";                   // 工具库
inline constexpr const char* kCatAcquire = "camera";             // 采集
inline constexpr const char* kCatImage = "image";                // 预处理 / 图像
inline constexpr const char* kCatMatch = "scan-search";          // 匹配
inline constexpr const char* kCatLocate = "locate";              // 定位
inline constexpr const char* kCatMeasure = "ruler";              // 测量
inline constexpr const char* kCatCode = "scan-text";             // 识别（码 / 字）
inline constexpr const char* kCatJudge = "scale";                // 判定
inline constexpr const char* kCatCalc = "calculator";            // 运算
inline constexpr const char* kCatComm = "radio-tower";           // 通讯
inline constexpr const char* kCatAi = "sparkles";                // AI
inline constexpr const char* kCatOther = "shapes";               // 其它
inline constexpr const char* kIoToggle = "toggle-right";         // IO
inline constexpr const char* kMotion = "move-3d";                // 运动
inline constexpr const char* kSequence = "list-ordered";         // 采集序列

}
