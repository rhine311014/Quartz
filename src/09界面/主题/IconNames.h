#pragma once
// 20261028 ZJH P3-b 视觉体系：界面图标名表（= resources/icons 下的 Lucide 文件名去掉 .svg）。
// 业务代码只引用这里的常量，不在各处手写字符串——改名、换图标只动一处；TestIcons 逐个核对资源里真有这个文件
namespace quartz::ui::icons {

// 20261028 ZJH 产线控制与模式
inline constexpr const char* kPlay = "play";                     // 20261028 ZJH 启动 / 试跑
inline constexpr const char* kStop = "square";                   // 20261028 ZJH 停止
inline constexpr const char* kSingle = "step-forward";           // 20261028 ZJH 单次
inline constexpr const char* kNextFrame = "skip-forward";        // 20261028 ZJH 下一帧
inline constexpr const char* kPause = "pause";                   // 20261028 ZJH 预览停检
inline constexpr const char* kModeRun = "monitor-play";          // 20261028 ZJH 生产
inline constexpr const char* kModeSetup = "wrench";              // 20261028 ZJH 调机
inline constexpr const char* kUndo = "undo-2";                   // 20261028 ZJH 撤销
inline constexpr const char* kRedo = "redo-2";                   // 20261028 ZJH 重做
inline constexpr const char* kLive = "film";                     // 20261028 ZJH 实时 / 文件回放（相机来源）
inline constexpr const char* kCamera = "camera";                 // 20261028 ZJH P3-z1 评审：相机 / 取一帧（按钮用；工具库的「采集」类别另有 kCatAcquire，同一个图）
// 20261028 ZJH 方案、配方与页面入口
inline constexpr const char* kSolution = "folder";               // 20261028 ZJH 方案
inline constexpr const char* kFolderOpen = "folder-open";        // 20261028 ZJH 打开 / 选目录
inline constexpr const char* kRecipe = "book-open";              // 20261028 ZJH 配方
inline constexpr const char* kRecipeManage = "library";          // 20261028 ZJH 配方管理
inline constexpr const char* kWorkbench = "workflow";            // 20261028 ZJH 工作台
inline constexpr const char* kTemplate = "scan";                 // 20261028 ZJH 模板制作 / 模板设置
inline constexpr const char* kDevice = "cpu";                    // 20261028 ZJH 设备
inline constexpr const char* kCalib = "crosshair";               // 20261028 ZJH 标定
inline constexpr const char* kUiDesign = "layout-dashboard";     // 20261028 ZJH 界面（设计器）
inline constexpr const char* kUser = "user-round";               // 20261028 ZJH 用户
inline constexpr const char* kLogout = "log-out";                // 20261028 ZJH 注销
inline constexpr const char* kLogin = "log-in";                  // 20261028 ZJH 登录
inline constexpr const char* kSettings = "settings";             // 20261028 ZJH 系统设置
inline constexpr const char* kChart = "chart-column";            // 20261109 ZJH CPK 统计 P3：统计页入口
inline constexpr const char* kThemeDark = "moon";                // 20261028 ZJH 当前深色（点了切浅色）
inline constexpr const char* kThemeLight = "sun";                // 20261028 ZJH 当前浅色（点了切深色）
inline constexpr const char* kExit = "power";                    // 20261028 ZJH 退出
// 20261028 ZJH 状态与提示
inline constexpr const char* kAlarm = "triangle-alert";          // 20261028 ZJH 报警 / 警示
inline constexpr const char* kBell = "bell";                     // 20261028 ZJH 报警页签
inline constexpr const char* kHistory = "history";               // 20261028 ZJH 历史
inline constexpr const char* kInfo = "info";                     // 20261028 ZJH ⓘ 说明 / 提示横幅
inline constexpr const char* kError = "circle-x";                // 20261028 ZJH 出错 / NG
inline constexpr const char* kOk = "circle-check";               // 20261028 ZJH 通过 / OK
inline constexpr const char* kWarnCircle = "circle-alert";       // 20261028 ZJH 缺值 / 注意
inline constexpr const char* kCheck = "check";                   // 20261028 ZJH 勾
inline constexpr const char* kClose = "x";                       // 20261028 ZJH 关闭 / 移除
inline constexpr const char* kLock = "lock";                     // 20261028 ZJH 锁定
inline constexpr const char* kDisk = "hard-drive";               // 20261028 ZJH 存图 / 磁盘
inline constexpr const char* kTimer = "timer";                   // 20261028 ZJH 运行时长
inline constexpr const char* kMemory = "memory-stick";           // 20261028 ZJH 内存
inline constexpr const char* kClock = "clock";                   // 20261028 ZJH 时间
inline constexpr const char* kStar = "star";                     // 20261028 ZJH 缺省 / 收藏
inline constexpr const char* kEmptyImage = "image-off";          // 20261028 ZJH 空状态：没有图
inline constexpr const char* kInbox = "inbox";                   // 20261028 ZJH 空状态：列表空
inline constexpr const char* kEmptySelect = "square-dashed-mouse-pointer";   // 20261028 ZJH P3-g 空状态：还没选（点左边 / 列表里的一项）
inline constexpr const char* kToolPanel = "wrench";              // 20261028 ZJH P3-i 区块：工具面板
// 20261028 ZJH 通用动作
inline constexpr const char* kAdd = "plus";                      // 20261028 ZJH 加
inline constexpr const char* kAddBox = "square-plus";            // 20261028 ZJH 添加工具
inline constexpr const char* kRemove = "minus";                  // 20261028 ZJH 减 / 缩小一档
inline constexpr const char* kDelete = "trash-2";                // 20261028 ZJH 删除
inline constexpr const char* kClear = "eraser";                  // 20261028 ZJH 清空
inline constexpr const char* kSave = "save";                     // 20261028 ZJH 保存
inline constexpr const char* kSend = "send";                     // 20261028 ZJH 真发
inline constexpr const char* kSearch = "search";                 // 20261028 ZJH 搜索
inline constexpr const char* kRefresh = "refresh-cw";            // 20261028 ZJH 刷新 / 重读
inline constexpr const char* kEdit = "pencil";                   // 20261028 ZJH 编辑 / 改名
inline constexpr const char* kCopy = "copy";                     // 20261028 ZJH 复制
inline constexpr const char* kImport = "download";               // 20261028 ZJH 导入
inline constexpr const char* kExport = "upload";                 // 20261028 ZJH 导出
inline constexpr const char* kView = "eye";                      // 20261028 ZJH 查看
inline constexpr const char* kFilter = "filter";                 // 20261028 ZJH 筛选
inline constexpr const char* kLink = "link";                     // 20261028 ZJH 连接
inline constexpr const char* kUnlink = "unlink";                 // 20261028 ZJH 断开
inline constexpr const char* kTest = "plug-zap";                 // 20261028 ZJH 测试连接
inline constexpr const char* kTable = "table-2";                 // 20261028 ZJH 布局 / 表
inline constexpr const char* kDrag = "grip-vertical";            // 20261028 ZJH 拖动把手
inline constexpr const char* kFile = "file";                     // 20261028 ZJH 文件
inline constexpr const char* kImage = "image";                   // 20261028 ZJH 图像 / 输入图
inline constexpr const char* kTrigger = "zap";                   // 20261028 ZJH 触发器
inline constexpr const char* kBranch = "git-branch";             // 20261028 ZJH 条件 / 分支
inline constexpr const char* kSampleTool = "pipette";            // 20261028 ZJH 取样
inline constexpr const char* kTune = "wand-sparkles";            // 20261028 ZJH 调优
inline constexpr const char* kTrain = "graduation-cap";          // 20261028 ZJH 训练
inline constexpr const char* kCheckup = "stethoscope";           // 20261028 ZJH 精度体检
inline constexpr const char* kDrawOnImage = "square-dashed-mouse-pointer";   // 20261028 ZJH 在图上画
// 20261028 ZJH 方向与展开
inline constexpr const char* kChevronDown = "chevron-down";  // 20261028 ZJH 向下展开（折叠区块已展开）
inline constexpr const char* kChevronRight = "chevron-right";  // 20261028 ZJH 向右展开（折叠区块已收起 / 进下一级）
inline constexpr const char* kChevronLeft = "chevron-left";  // 20261028 ZJH 向左（上一页 / 收回）
inline constexpr const char* kChevronUp = "chevron-up";  // 20261028 ZJH 向上收起
inline constexpr const char* kArrowUp = "arrow-up";              // 20261028 ZJH 上移
inline constexpr const char* kArrowDown = "arrow-down";          // 20261028 ZJH 下移
inline constexpr const char* kArrowLeft = "arrow-left";  // 20261028 ZJH 向左（上一步）
inline constexpr const char* kArrowRight = "arrow-right";  // 20261028 ZJH 向右（下一步）
inline constexpr const char* kInput = "arrow-down-to-line";      // 20261028 ZJH 输入（从上游拿）
inline constexpr const char* kOutput = "arrow-down-from-line";   // 20261028 ZJH 输出（给下游）
inline constexpr const char* kSubItem = "corner-down-right";     // 20261028 ZJH 子项（原 ↳）
// 20261028 ZJH 图像视图与区域
inline constexpr const char* kZoomIn = "zoom-in";  // 20261028 ZJH 放大一档
inline constexpr const char* kZoomOut = "zoom-out";  // 20261028 ZJH 缩小一档
inline constexpr const char* kFit = "maximize";                  // 20261028 ZJH 适应窗口
inline constexpr const char* kRoiRect = "square-dashed";         // 20261028 ZJH 矩形区域
inline constexpr const char* kRoiCircle = "circle-dashed";       // 20261028 ZJH 圆 / 圆环区域
inline constexpr const char* kRoiPolygon = "pentagon";           // 20261028 ZJH 多边形区域
inline constexpr const char* kCircle = "circle";                 // 20261028 ZJH 空心点（原 ○）
inline constexpr const char* kCircleDot = "circle-dot";          // 20261028 ZJH 圆环带中心点（不是实心点：实心状态点用 DotIcon.h 的 dotIcon）
inline constexpr const char* kDiamond = "diamond";               // 20261028 ZJH 菱形（原 ◆ ◇）
inline constexpr const char* kScanLine = "scan-line";            // 20261028 ZJH 工位
// 20261028 ZJH 区块与工具库类别
inline constexpr const char* kLayers = "layers";                 // 20261028 ZJH 工位列表
inline constexpr const char* kListTree = "list-tree";            // 20261028 ZJH 节点
inline constexpr const char* kListChecks = "list-checks";        // 20261028 ZJH 检查项
inline constexpr const char* kBoxes = "boxes";                   // 20261028 ZJH 工具库
inline constexpr const char* kCatAcquire = "camera";             // 20261028 ZJH 采集
inline constexpr const char* kCatImage = "image";                // 20261028 ZJH 预处理 / 图像
inline constexpr const char* kCatMatch = "scan-search";          // 20261028 ZJH 匹配
inline constexpr const char* kCatLocate = "locate";              // 20261028 ZJH 定位
inline constexpr const char* kCatMeasure = "ruler";              // 20261028 ZJH 测量
inline constexpr const char* kCatCode = "scan-text";             // 20261028 ZJH 识别（码 / 字）
inline constexpr const char* kCatJudge = "scale";                // 20261028 ZJH 判定
inline constexpr const char* kCatCalc = "calculator";            // 20261028 ZJH 运算
inline constexpr const char* kCatComm = "radio-tower";           // 20261028 ZJH 通讯
inline constexpr const char* kCatAi = "sparkles";                // 20261028 ZJH AI
inline constexpr const char* kCatOther = "shapes";               // 20261028 ZJH 其它
inline constexpr const char* kIoToggle = "toggle-right";         // 20261028 ZJH IO
inline constexpr const char* kMotion = "move-3d";                // 20261028 ZJH 运动
inline constexpr const char* kSequence = "list-ordered";         // 20261028 ZJH 采集序列

}
