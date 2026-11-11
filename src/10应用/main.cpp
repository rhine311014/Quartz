// 20260903 ZJH 入口（10应用 README）：崩溃守卫先装，再校验 abi 指纹，再起日志，再读配置。无头与界面用不同的
// application 类，所以造对象之前先扫一眼 argv 决定造哪个；界面路径在 Task 7 填运行画面窗口（S1-b 落地时的类名
// 已在 U1-a Task 4 改成 RunWindow，见 src/09界面/运行画面/RunWindow.h 类头注释）
#include "AlarmBridge.h"   // 20260905 ZJH S2-b Task 3：看门狗/相机链路告警投递主线程的桥
#include "AlarmCenter.h"   // 20260915 ZJH M3-T5：报警台账（相机/看门狗/SPC/连续 NG/良率）
#include "AlarmJournal.h"  // 20261021 ZJH HC13-P5：报警台账落盘
#include "Logger.h"        // 20260915 ZJH M3-T5：日志面板拿 RingSink 快照
#include "HistoryStore.h"  // 20260915 ZJH M3-T4：历史台账（内存版）
#include "Thumbnail.h"     // 20261104 ZJH P5-2 Mark 卡的小图（HImage → 小 QImage 的唯一换算口子）
#include "BatchRunner.h"   // 20260915 ZJH M3-T3：图集批跑（持一个 LocalFlowRunner）
#include "TrainRunner.h"   // 20261027 ZJH A4：送去训练（姊妹项目命令行 + 作业记录）
#include "ImageSetStats.h"  // 20260915 ZJH M3-T3：批跑结果 → 判定页「按图集」的统计
#include "CalibWizard.h"   // 20260915 ZJH M5-T2：标定向导
#include "CalibWizardLogic.h"   // 20261025 ZJH P2-b5c：calibFileFor（标定向导写的那个文件，撤销记字节）
#include "AtomicFile.h"         // 20261025 ZJH P2-b5c：foundation::writeFileAtomic（撤销写回标定文件）
#include "DeviceIoHooks.h"   // 20260929 ZJH M9 C6d：设备窗口 IO 页的钩子
#include "DeviceMotionHooks.h"   // 20261014 ZJH Q11b-T5：设备窗口运动页的钩子
#include "DeviceCommHooks.h"     // 20261020 ZJH Q15b：设备窗口通讯页的钩子
#include "DeviceWindow.h"  // 20260929 ZJH M9 C4b：设备窗口
#include "PluginCamera.h"  // 20260929 ZJH M9 C4b：设备窗口「发现的相机」借它调插件枚举
#include "HalconAcqCamera.h"   // 20260929 ZJH M9 C5：设备窗口「发现的相机」并入通用 GenICam 枚举
#include "Audit.h"            // 20260915 ZJH M8-T1：审计上下文（当前用户）
#include "ResponsiveWait.h"   // 20261021 ZJH HC13-P2：界面模式下停线 / 装配的慢等待离开界面线程
#include "AppMode.h"          // 20260925 ZJH 开发夹具登录后按存下的偏好恢复态（仅 Debug）
#include "PermGuard.h"        // 20260915 ZJH M8-T1：权限门
#include "ScopedAuditActor.h"  // 20260925 ZJH P1 复查 R3：降权回滚的审计记在「系统」头上
#include "UserStore.h"        // 20260915 ZJH M8-T1：本地用户表
#include "LoginDialog.h"      // 20260915 ZJH M8-T1：登录框
#include "ChangePasswordDialog.h"   // 20260925 ZJH B6：弱口令「现在修改」
#include "SetupNavigator.h"   // 20260925 ZJH B8：Debug 夹具 QUARTZ_DEV_STEP 切调机导航
#include "UserManagerPanel.h"  // 20260915 ZJH M8-T1：用户管理（20261027 ZJH P2-h2：系统设置页里的一节）
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表
#include "CommandLine.h"
#include "CrashGuard.h"
#include "ExceptionText.h"   // 20260929 ZJH 规范审查 P0-6：注入崩溃守卫的异常描述（认得 HALCON）
#include "QuartzApplication.h"   // 20260929 ZJH 规范审查 P0-5：覆写 notify 的应用类
#include "DisplayThrottle.h"
#include <QPointer>   // 20260922 ZJH 给编辑器注入当前方案路径取法时兜住析构顺序
#include <QFileDialog>   // 20261101 ZJH P1-2：模板页「从文件打开…」的选文件框
#include "RecipeDoc.h"   // 20260922 ZJH 配方层：认得两种格式的装载器
#include "NodeRefCheck.h"   // 20260927 ZJH ②：装载后 / 换型后 / 从机收推送后引用体检留痕
#include "FlowEditController.h"   // 20260907 ZJH U1-b Task 6：流程编辑控制器，main.cpp 是唯一同时认识它与 SolutionAssembler 的地方
#include "UndoSession.h"   // 20261025 ZJH P2-b：方案会话的撤销栈
#include "FlowCanvas.h"   // 20260926 ZJH B5：Debug 夹具 QUARTZ_DEV_SELECT 在画布上选一个节点
#include "ToolCatalog.h"  // 20261004 ZJH Debug 夹具 QUARTZ_DEV_ADD_NODE：加节点时取中文显示名（与拖放同一来源）
#include "EvalRunner.h"   // 20260907 ZJH SM Task 11：--eval 评测模式的主循环入口
#include "Foundation.h"
#include "HalconEngine.h"
#include "HeadlessRunner.h"
#include "Logger.h"
// 20260909 ZJH U1-d Task 6：独立的节点设置窗口（09界面/节点设置）。第三个窗口单例，与 window/editor 一样
// 只持 solution/registry 的引用；main.cpp 是唯一同时认识三个窗口的地方，三者互相不认识（各自只 emit 意图）
#include "NodeSetupWindow.h"
#include "MasterChannel.h"   // 20260925 ZJH B3：通信那一格要主站通道的重连次数
#include "HalconView.h"   // 20260925 ZJH B1：Debug 夹具 QUARTZ_DEV_HOVER 给图像视图送鼠标移动
#include <QMouseEvent>    // 20260925 ZJH 同上
#include <QPushButton>    // 20260925 ZJH B2：Debug 夹具 QUARTZ_DEV_CLICK 按文字找按钮
#include <QAbstractButton>  // 20260930 ZJH 方案 G：同一夹具也点 QToolButton（预览条的 ROI 按钮）
#include <QTabBar>        // 20260927 ZJH ①：同一夹具按文字切标签页
#include <QComboBox>       // 20260928 ZJH ⑤b P8：QUARTZ_DEV_PICK 选下拉项
#include <QListWidget>     // 20260930 ZJH P2：QUARTZ_DEV_ACTIVATE_NODE 激活左栏节点行
#include <QTableWidget>    // 20261004 ZJH QUARTZ_DEV_SETCELL：在表格里找行
#include <QSpinBox>        // 20261004 ZJH 同上：改行里的数值框
#include <QDoubleSpinBox>
#include "RailBar.h"       // 20260930 ZJH 同上：按类型找到左栏工位/节点栏
#include "Paths.h"
#include "PathExpand.h"   // 20261111 ZJH P4：abi::resolveRecipePath（复制来源标定文件在不在）
#include "ProcessQos.h"   // 20261014 ZJH Q12a-T3 C1：起程序就退出 Windows 节能调度
#include "PrecisionCheckPage.h"   // 20261012 ZJH Q6-T7：调机态第四页「精度体检」
#include "PrecisionWiring.h"      // 20261012 ZJH Q6-T7：精度体检的组合根接线
#include "AsmMachineWiring.h"     // 20261012 ZJH Q8：机台示意的组合根接线（取示意 / 改机台设置 / 导入 DXF）
#include "PluginHost.h"
#include "RunWindow.h"
#include "SignalBridge.h"
#include "Solution.h"
#include "AcqSequence.h"   // 20261014 ZJH Q10c-T4 向导「采集序列」一行的候选与问题
#include "SpcStore.h"   // 20260913 ZJH H2 P2：window.spcStore() 的返回类型，connect 处要见到完整定义
#include "FrameBuilder.h"   // 20260914 ZJH 预览：相机给的 RawFrame 要经 buildFrame 变成带 HImage 的帧
#include "UiDesignerPage.h"   // 20261019 ZJH Q14a：调机态「界面设计」页的上下文（UiDesignContext；取代旧「界面编辑」对话框 LayoutEditor）
#include "LayoutSet.h"   // 20260915 ZJH M8-T3：两套画面 + 随方案存
#include "StationRename.h"   // 20261024 ZJH P2-a5：工位改名后改全局布局里的工位名（renameStationInLayout）
#include "DiagBundle.h"   // 20260916 ZJH M8-T5：诊断包
#include "FirstRunGuide.h"   // 20260916 ZJH M8-T5：首次运行引导
#include "AboutInfo.h"   // 20260916 ZJH M8-T5：诊断包里的关于信息
#include "LinkBridge.h"   // 20260914 ZJH 跨线协调：主从三个推送出口 → 主线程信号   // 20260914 ZJH 用户 09-14「界面编辑」：现场自定义布局的对话框
#include "LinkStatusText.h"   // 20261019 ZJH Q13f 评审 B-I5：从机出错进报警台账的去重（SlaveLineAlarms）
#include "PreviewBridge.h"   // 20260914 ZJH 用户 09-14 要求的「预览」态：相机线程 → 界面线程的帧桥
#include "RecipeManager.h"   // 20260914 ZJH M1-T2（D4）：换型；main.cpp 是唯一同时认识它与 SolutionAssembler 的地方
#include "LinkConfig.h"   // 20260922 ZJH 配方层 P4：按 §8.2 判从机、关掉换型入口
#include <QMetaObject>   // 20260922 ZJH 从机应用流程要投回主线程
#include "LinkAssembler.h"   // 20260914 ZJH HC7：主从接线，组合根是唯一认识它的地方
#include "LineRuntime.h"     // 20261015 ZJH Q13a-T3：产线运行时（统一启停、开机、重装、换型接入、写入权限）
#include "LineSteps.h"       // 20261015 ZJH Q13a-T3：产线运行时的生命周期步骤（原 assembleOnly / assembleAndStart 搬到这里）
#include "LineVerdict.h"     // 20261026 ZJH P2-e1：单机整线判定（记录扇出的一路、整线条的来源）
#include "LineControlService.h"   // 20261015 ZJH Q13a-T4：产线控制服务（PLC 字块远程启停复位，机器级配置）
#include "LineIoService.h"        // 20261018 ZJH Q13e-T3：IO 控制线服务（PLC 经数字 I/O 线启停、准备配方，机器级配置）
#include "CommPluginHost.h"       // 20261020 ZJH Q15a：通讯插件宿主（plugins/comm + 机器级配置 config/comm_plugins.json）
#include "SolutionInterface.h"    // 20261015 ZJH Q13d 评审 B-I2：collectExposes（核迭代参数区预留）
#include "BuiltinTools.h"   // 20261011 ZJH Q2d：内核自带的流程工具（触发工位）
#include "AsmToolRegistry.h"   // 20261010 ZJH Q1 装配：主干内置工步的注册
#include "AsmTrunk.h"          // 20261010 ZJH Q1-14 装配：改拍照位置表（applyPositionTable / AsmTableChange）
#include "AsmMarkChain.h"      // 20261109 ZJH 对位 Mark 工具链：标定门并上链上二次匹配训没训
#include "AssemblyAssembler.h"  // 20261010 ZJH Q1 装配：装配工位的组合根接线
#include "StationEdit.h"       // 20261024 ZJH P2-a3：调机态左栏增删工位的组合根那一跳
#include "AsmCalibStore.h"     // 20261011 ZJH Q2e-T7 向导第 3 步：没装配上时读盘上的标定库
#include "AsmVars.h"           // 20261011 ZJH Q2e-T7 asmSafeDirName：工位名做目录名（与装配器同一个口径）
#include "AsmTuneJob.h"   // 20261012 ZJH Q5 评审 A-4 / A-5：一键调优的作业（专用执行器）
#include "AsmWizardPage.h"     // 20261011 ZJH Q2e-T7 调机态第三页「新建装配工位」
#include "Clock.h"          // 20260914 ZJH HC7：件号汇总的节拍要 nowUs()
#include <QGuiApplication>   // 20260920 ZJH 同上：取主屏
#include <QScreen>   // 20260920 ZJH 兜底：窗口不许比屏幕大
#include <QTimer>
#include <QMutex>         // 20261106 ZJH 现场简化 P4：标定前核 Mark 的缓存（界面线程写、PLC 轮询线程读）
#include <QMutexLocker>
#include <QHash>
#include "SolutionAssembler.h"
#include "SourceCameraEdit.h"    // 20261104 ZJH P5-4 六步页 ① 曝光：与图像源页同一份读写（solutionCameraFeature / writeSourceCameraFeature）
#include "StationFrameSource.h"  // 20261104 ZJH P5-4 位置工位图从哪来（读盘来源没有可拍的）
#include <atomic>                // 20261104 ZJH P5-4 「拍」：相机取流线程上抢第一帧
#include "TrialCommAdapter.h"   // 20260927 ZJH ③ P3：试跑校验件与试跑自有真通道池（组合根接线）
#include "CommConfig.h"         // 20261101 ZJH P2-2：编辑器「新建 PLC 通道」的 comm 段校验（注入 CommConfig::fromJson）
#include "AppSettings.h"      // 20260909 ZJH 启动后自动运行开关
#include "SystemSettingsPage.h"   // 20261027 ZJH P2-h2：系统设置页（原来顶栏「设置」打开的系统设置对话框）
#include "PersistService.h"          // 20260927 ZJH ① 结果落库与按条件存图：落盘出口（写图 / 写库 / 清盘）
#include "RecordExport.h"            // 20260927 ZJH ① 记录库导出 CSV
#include "RecentImages.h"            // 20261011 ZJH Q2c-T9：记录库里最近的生产图（模板制作页的回测样本）
#include "CpkRecords.h"              // 20261109 ZJH CPK 统计 P1：从记录库读一个工位的逐件检查项值（页签数据层的读库函数）
#include "CpkStore.h"                // 20261109 ZJH CPK 统计 P1：window.cpkStore() 的返回类型，connect 处要见到完整定义
#include "TemplateAccess.h"          // 20261023 ZJH P2-f1：isNodeTrained（向导第 3 步问标定来源的 Mark 训没训）
#include "TemplateEval.h"            // 20261011 ZJH Q2c-T9：模板制作页的离线评估器
#include "TemplatePage.h"            // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」
#include "TemplatePageController.h"  // 20261011 ZJH Q2c-T9：模板制作页控制器
#include "TemplateStatus.h"          // 20261011 ZJH Q3-T5：模板状态行（A 面模板状态面板与装配看板的来源）
#include "TemplateStatusService.h"   // 20261015 ZJH Q12c 评审 A-M10：品种出口作废模板状态在读的那次
#include "ProtectionDialogs.h"       // 20261011 ZJH Q2c-T11：方案保护的界面闸（ADR 0009）
#include "StorageSettingsPanel.h"   // 20260927 ZJH ① 存储与存图设置（20261027 ZJH P2-h2：系统设置页里的一节）
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：QApplication 造好后立刻 Theme::instance().applyFromSettings()
#include "I18n.h"    // 20260929 ZJH P6a：界面语言（建第一个窗口之前装译文）
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QProcess>   // 20260916 ZJH M8-T5
#include <QDateTime>   // 20260916 ZJH M8-T5
#include <QDir>   // 20260916 ZJH M8-T5
#include <QMessageBox>
#include <QTextStream>
#include <algorithm>   // 20261011 ZJH Q3-T3：std::any_of（方案里有没有装配工位）
#include <cstdio>
#include <cstdlib>       // 20261110 ZJH _wputenv_s：发布包自带 HALCON 根目录
#include <cstring>
#include <filesystem>    // 20261110 ZJH 同上：exe 旁 halcon/ 在不在
#include <system_error>  // 20261110 ZJH 同上：查目录不抛异常
#ifdef _WIN32
#include <windows.h>     // 20261110 ZJH GetModuleFileNameW（exe 全路径）、AttachConsole（Release 接回父控制台）；NOMINMAX / WIN32_LEAN_AND_MEAN 全局已定义
#endif

namespace {

// 20260903 ZJH 装着的 quartz_abi.dll 与本 exe 是不是同一套编译环境（终审 I5）。空串 = 合格。
// 指纹只校验插件是不够的：abi 自己被换成旧版或 Release 版时导出符号照样解析得到，结构布局却已经变了，
// 谁都不报错，直接静默 UB。makeFingerprint 是 inline，在本编译单元展开拿到的是 exe 的宏值；
// abiSelfFingerprint 编在 DLL 里，拿到的是那个 .dll 文件的宏值——两边一比就现形
QString abiFingerprintDiff() {
    // 20261031 ZJH 比较本 exe 编译时的指纹与 DLL 自报的指纹，一致返回空串
    return quartz::abi::fingerprintDiff(quartz::abi::makeFingerprint("host", quartz::foundation::versionString()),
                                        quartz::abi::abiSelfFingerprint());
}

// 20260903 ZJH 终审 M3：崩溃遗言里的「崩的时候在跑什么」。contextProvider 在崩溃处理器里执行——那时进程状态
// 可能已经损坏、堆锁可能正被别的线程持着——所以处理器里只准读一个早就写好的静态串（QString 的拷贝只是原子加
// 引用计数，不分配内存），绝不能在那里拼字符串或去访问方案对象。这个串由主线程在方案定下来之后、任何工位线程
// 存在之前写一次，之后只读；原来写死的 "gui, empty solution" 是 S0-b2 的遗言文案，正好抹掉最有用的那条信息
QString s_strCrashContext = QStringLiteral("gui, 方案未加载");   // 20260930 ZJH P6f：崩溃遗言的上下文，进崩溃转储，照旧中文（i18n: skip）

}

// 20261015 ZJH Q13a-T3：原来这里是 assembleOnly / assembleAndStart 两个静态函数（装配三步 + 主从 + 对位 + 装配工位 + 推送出口；装配 + 启动），
// 已原样搬进 src/10应用/LineSteps.cpp（lineAssemble / lineStart，历次注释跟着搬），由产线运行时 LineRuntime 统一调用——开机、顶栏启停、
// 换型、应用拓扑、标定、设备窗口、改表 / 卡槽 / 新建装配工位、从机推送都经它（20261102 ZJH 删 BV：BV 导入那条路与对位接线已删）（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3）。
// 原来启动顺序各写一份，换型那一份漏了装配工位（换型后 PLC 命令字轮询、机器人请求监听不起来）
// 20261010 ZJH Q1 装配：装配工位的组合根接线。main() 里建好后挂到这里（看板、阶段板、改表等多处现取它的中枢与运行时）；
// main() 返回前它与这个指针一起失效（之后不会再装配）
static quartz::app::AssemblyAssembler* s_pAsmAsm = nullptr;

#ifdef QUARTZ_WINDOWS_SUBSYSTEM   // 20261110 ZJH Release 构建是窗口子系统（CMake 给这个宏）：双击不带黑色控制台窗口
// 20261110 ZJH 用户 11-10「release 版本不要有后台窗口出现」。窗口子系统的程序从命令行启动时没有标准输出——
// 无头 / 评测模式的结果行会无处可去。这里接回去：输出已被重定向（脚本用管道、「> 文件」接着）的原样不动；
// 没重定向又是从命令行窗口起的，就附着到父进程的控制台、把 stdout / stderr 重新指过去；双击启动的（没有父控制台）什么都不做
static void attachParentConsole() {
    const HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);                 // 20261110 ZJH 启动时带进来的标准输出（重定向了才有效）
    const HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);                  // 20261110 ZJH 启动时带进来的标准错误
    const bool bOutRedirected = hOut != nullptr && hOut != INVALID_HANDLE_VALUE;   // 20261110 ZJH 输出已有去处（管道 / 文件）
    const bool bErrRedirected = hErr != nullptr && hErr != INVALID_HANDLE_VALUE;   // 20261110 ZJH 错误已有去处
    if (bOutRedirected && bErrRedirected) return;                // 20261110 ZJH 两路都接着：不碰（脚本抓输出照旧）
    if (AttachConsole(ATTACH_PARENT_PROCESS) == 0) return;               // 20261110 ZJH 没有父控制台（双击启动）：不建窗口，直接回
    FILE* pIgnored = nullptr;                                    // 20261110 ZJH freopen_s 的出参（用不上）
    if (!bOutRedirected) freopen_s(&pIgnored, "CONOUT$", "w", stdout);   // 20261110 ZJH 标准输出指到父控制台
    if (!bErrRedirected) freopen_s(&pIgnored, "CONOUT$", "w", stderr);   // 20261110 ZJH 标准错误指到父控制台
}
#endif

// 20261031 ZJH 程序入口：无头、评测、FFT 优化走命令行分支，否则起界面
int main(int argc, char* argv[]) {
#ifdef QUARTZ_WINDOWS_SUBSYSTEM
    attachParentConsole();   // 20261110 ZJH Release：从命令行起的把输出接回父控制台（放最前：下面任何一行都可能打印）
#endif
    // 20261110 ZJH 发布包自带一个小的 HALCON 根目录（exe 旁 halcon/：ocr 字库、预训练模型、license）。目标机没装 HALCON、
    // 没有 HALCONROOT 时指到它——直接双击 exe 就能用，不必靠启动脚本（脚本会闪一下命令行窗口）。已有 HALCONROOT 的机器（开发机）不动
    if (!qEnvironmentVariableIsSet("HALCONROOT")) {
        wchar_t szExe[32768] = {};                                           // 20261110 ZJH 本程序的全路径（宽字符，中文路径不坏；窄入口下 _wpgmptr 是空的，不能用 _get_wpgmptr）
        const DWORD nLen = GetModuleFileNameW(nullptr, szExe, 32768);        // 20261110 ZJH 取全路径，返回字符数（0 = 失败）
        if (nLen > 0 && nLen < 32768) {                                      // 20261110 ZJH 取到了、没截断
            const wchar_t* pExe = szExe;                                     // 20261110 ZJH 下面用
            std::error_code ec;                                              // 20261110 ZJH 查目录不抛异常
            const std::filesystem::path pathRoot = std::filesystem::path(pExe).parent_path() / L"halcon";   // 20261110 ZJH exe 旁的 halcon/
            if (std::filesystem::is_directory(pathRoot, ec)) {               // 20261110 ZJH 随包带了才设（开发构建目录里没有）
                _wputenv_s(L"HALCONROOT", pathRoot.c_str());                 // 20261110 ZJH 进程环境里设上（HALCON 首次用到时读）
            }
        }
    }
    // 20260915 ZJH M8-T1：启动期方案加载/装配会经 Solution::setParam 归一化参数，那些审计条目的"谁"是系统而不是"未登录"；
    // 窗口起来后 PermGuard::logout() 会把它换成「操作员」。放在 main 第一行：无头/评估路径在 Logger 起来之前就分岔，
    // 原先放在 Logger::start 之后，无头跑的归一化条目全记成了「未登录」（09-15 真机审计文件里查到）
    quartz::foundation::Audit::setUser(QStringLiteral("系统"));
    // 20260903 ZJH 只为「造 QCoreApplication 还是 QApplication」这一个决定而扫 argv：这一步必须发生在
    // application 对象存在之前，所以还用不上 QCoreApplication::arguments()。真正的解析在下面用 arguments() 做（终审 M9），
    // 那份才认 Qt 的原生宽字符命令行，中文路径的 --root 不会被本机 ANSI 代码页毁掉
    // 20260907 ZJH SM Task 11：--eval 同 --headless 一样不起界面，两个开关各自独立扫描（不用 break 提前退出循环，
    // 否则 --eval 排在 --headless 之后的命令行会漏扫到）
    // 20260908 ZJH 修复轮 1 Important 3：QCommandLineParser 认 "--eval=<file>" 这种等号写法（下面 parseCommandLine
    // 用的就是它），但这里的早判扫描原来只匹配裸 "--eval"——等号写法会被漏判成"两个开关都没给"，直接落进 GUI 分支，
    // 用户明明给了 --eval=xxx.json 却弹出界面。strncmp 补上 "--eval=" 前缀匹配（7 = strlen("--eval=")）
    bool bHeadless = false, bEval = false;
    bool bOptimizeFft = false;   // 20260929 ZJH 讲义精读 P4：--optimize-fft 同样不起界面（14 = strlen("--optimize-fft")）
    // 20261031 ZJH 早扫 argv：只判要不要起界面
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) bHeadless = true;  // 20261031 ZJH 有 --headless：无头运行
        if (std::strcmp(argv[i], "--eval") == 0 || std::strncmp(argv[i], "--eval=", 7) == 0) bEval = true;  // 20261031 ZJH 有 --eval 或 --eval=文件：评测
        if (std::strncmp(argv[i], "--optimize-fft", 14) == 0) bOptimizeFft = true;  // 20261031 ZJH 有 --optimize-fft：只生成 FFT 优化数据
    }
    // 20261031 ZJH 三种不起界面的模式之一
    if (bHeadless || bEval || bOptimizeFft) {
        QCoreApplication app(argc, argv);  // 20261031 ZJH 只要核心应用对象，不建窗口
        QTextStream out(stdout);           // 20261031 ZJH 结论打到标准输出
        // 20261014 ZJH Q12a 评审 A-m3：评估与 FFT 优化也退出 Windows 节能调度——FFT 优化量各算法快慢后存盘、之后每次启动都用，在降频下量会选错；
        // 这两条路没有日志，结论打到标准输出。无头那条路在它自己的日志里再设一次、记一笔（设两次无妨）
        if (bEval || bOptimizeFft) {
            bool bQosWarn = false;   // 20261014 ZJH 这句该不该算告警
            const QString strQosLine = quartz::foundation::applyStartupPowerThrottling(&bQosWarn);   // 20261014 ZJH 设、拿一句结论
            out << (bQosWarn ? QStringLiteral("warning: ") : QString()) << strQosLine << "\n";       // 20261014 ZJH 打一行（告警的加前缀）
        }
        // 20261031 ZJH 按 Qt 的宽字符命令行正式解析参数
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }  // 20261031 ZJH 参数错误：打用法错误，退出码 1
        if (bOptimizeFft) {  // 20261031 ZJH FFT 优化模式
            // 20260929 ZJH 讲义精读 P4：一次性生成本机 FFT 优化数据后退出（0 成功 / 1 失败）。
            // 走与评测模式一样的 --root：数据写进 <root>/config，之后这个根目录下的每次启动都会自动读
            quartz::foundation::Paths::setRoot(opt.strRoot);
            QString strErr;  // 20261031 ZJH HALCON 自检失败的原因
            if (!quartz::vision::HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); return 1; }  // 20261031 ZJH HALCON 自检失败：退出码 1
            QVector<QSize> vecSizes;  // 20261031 ZJH 要优化的图幅清单
            quartz::vision::HalconEngine::parseFftSizes(opt.strOptimizeFft, &vecSizes, nullptr);   // 解析在 parseCommandLine 里已验过
            const QString strPath = quartz::vision::HalconEngine::fftOptimizationPath();           // 20261031 ZJH 优化数据存放路径
            out << "optimizing rft for " << vecSizes.size() << " size(s), this takes a few seconds each...\n";  // 20261031 ZJH 提示每个尺寸要几秒
            out.flush();  // 20261031 ZJH 立刻刷出去
            if (!quartz::vision::HalconEngine::optimizeRftAndSave(vecSizes, strPath, &strErr)) {                // 20261031 ZJH 逐个尺寸优化并存盘
                out << "optimize-fft failed: " << strErr << "\n"; out.flush(); return 1;                        // 20261031 ZJH 失败：打原因，退出码 1
            }
            out << "fft optimization data written: " << strPath << "\n";  // 20261031 ZJH 打出写到哪里
            out.flush();  // 20261031 ZJH 刷出去
            return 0;     // 20261031 ZJH 成功退出
        }
        if (bEval) {      // 20261031 ZJH 评测模式
            // 20260907 ZJH 评测与无头一样不起界面；插件目录取自 --root（缺省 exe 目录），HALCON 自检与 GUI 路径一致
            quartz::foundation::Paths::setRoot(opt.strRoot);
            QString strErr;  // 20261031 ZJH HALCON 自检失败的原因
            // 20260908 ZJH 修复轮 1 Minor 4 裁定：HALCON 自检失败是"根本跑不起来"的运行错误，退出码归 1；
            // 2 专门留给"跑完了但门槛没过"，两者语义不同，不能共用同一个退出码
            if (!quartz::vision::HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); return 1; }
            const int nCode = quartz::app::eval::EvalRunner::runFile(opt.strEvalConfig, out);  // 20261031 ZJH 按配置文件跑评测，返回退出码
            out.flush();  // 20261031 ZJH 刷出去
            return nCode;  // 20261031 ZJH 返回评测的退出码
        }
        // 20260905 ZJH S2-b Task 5：追加 opt.nSoakMinutes——聚合初始化按 HeadlessOptions 成员声明顺序位置对应，
        // 新字段加在结构体末尾，这里的实参列表也补在末尾，两边顺序必须一起改，见 HeadlessRunner.h 的字段顺序
        // 20261021 ZJH HC13-P5：末尾补 --log-level（同上：两边顺序一起改）
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot, opt.strSolution, opt.nSoakMinutes, opt.strLogLevel}, out);
    }
    // 20260908 ZJH 用户实测：拖编辑器预览分割条留下整排「预览/冻结」重影 + 白块。HalconView 是原生窗口（WA_NativeWindow +
    // WA_PaintOnScreen），Qt 缺省会把原生部件的**兄弟**也全部提升成原生 HWND（标题标签、按钮、乃至画布），分割条一动，
    // 多个原生窗口各自搬位、旧位置的位图没人擦。本属性是 Qt 嵌原生窗口的标准配置：兄弟保持非原生，由 Qt 的后备存储统一
    // 重绘。必须在 QApplication 构造之前设置
    QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    // 20260929 ZJH 规范审查 P0-5：换成覆写了 notify 的应用类——任何槽 / 事件处理里漏出的异常在这里接住并报警，
    // 不再穿过 Qt 事件循环把同一进程里的产线一起带走（报警出口在报警中心建好之后注入，见下）
    quartz::app::QuartzApplication app(argc, argv);
    // 20260907 ZJH U1-a Task 4：QApplication 之后、任何窗口之前——包括下面 opt.bValid 失败时弹的第一个
    // QMessageBox::critical。主题只影响 QSS/QPalette，不依赖 Paths/Logger/CrashGuard 任何一步，早到这里
    // 调没有先决条件；缺省 Dark（QSettings 键不存在或值非法时的兜底，Theme::applyFromSettings 内部处理）
    quartz::ui::Theme::instance().applyFromSettings();
    // 20260929 ZJH P6a（设计 P6，裁定 P6-b / P6-h）：界面语言——任何窗口之前（含下面参数错误的那个对话框）装译文，之后不再换（切换重启生效）；
    // 中文什么都不装。装不上照常用中文跑，日志起来之后记一笔
    QString strI18nErr;
    const bool bI18nOk = quartz::ui::i18n::install(quartz::ui::AppSettings::language(), &strI18nErr);  // 20261031 ZJH 按设置装界面译文，失败照常用中文
    const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());  // 20261031 ZJH 解析命令行
    if (!opt.bValid) { QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QCoreApplication::translate("quartz::app::main", "参数错误：%1").arg(opt.strError)); return 1; }  // 20261031 ZJH 参数错误：弹框，退出码 1
    using namespace quartz::foundation;  // 20261031 ZJH 下面大量用底座的名字
    Paths::setRoot(opt.strRoot);         // 20261031 ZJH 程序根目录，插件、配置、日志都在它下面
    QString strErr;                      // 20261031 ZJH 各步失败的原因，后面复用
    Paths::ensureDir(Paths::logs(), &strErr);  // 20261031 ZJH 确保日志目录在
    // 20260903 ZJH 与无头模式同一顺序：崩溃守卫 → abi 指纹 → 日志 → 看门狗 → HALCON 自检 → 插件
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");  // 20261031 ZJH 崩溃转储放日志目录下的 crash
    crashCfg.contextProvider = [] { return s_strCrashContext; };   // 20260903 ZJH 终审 M3：只读已写好的静态串，见定义处
    CrashGuard::install(crashCfg, &strErr);                        // 20261031 ZJH 装崩溃守卫
    // 20260929 ZJH 规范审查 P0-6：底座不认识 HALCON，由组合根把认得 HException 的描述函数注入崩溃守卫——
    // 工作线程逃逸、std::terminate 的遗言里就带上 HALCON 错误码与算子名，而不是「non-std exception」
    CrashGuard::setExceptionDescriber(&quartz::vision::describeException);
    // 20260903 ZJH 紧挨着崩溃守卫之后（终审 I5）：守卫先装好，这一步万一自己崩了也留得下 dump；
    // 而它必须排在日志与 HALCON 之前——abi 都对不上时，后面每一次跨边界调用都是在赌运气
    const QString strAbiDiff = abiFingerprintDiff();
    if (!strAbiDiff.isEmpty()) {  // 20261031 ZJH 指纹对不上：弹框退出，退出码 5
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("abi fingerprint mismatch: %1").arg(strAbiDiff));  // 20261031 ZJH 弹框说明不一致
        return 5;                 // 20261031 ZJH 退出
    }
    LoggerConfig logCfg;          // 20261031 ZJH 日志配置
    logCfg.strDir = Paths::logs();  // 20261031 ZJH 日志目录
    // 20261021 ZJH HC13-P5（设计 R5-4）：日志级别可配（原来写死 Info）——命令行 --log-level 优先、其次环境变量 QUARTZ_LOG_LEVEL、再缺省 Info
    QString strLogLevelFrom;   // 20261021 ZJH 级别从哪来（进日志）
    // 20261031 ZJH 日志级别：命令行优先、其次环境变量、再缺省
    logCfg.minLevel = quartz::app::resolveLogLevel(opt.strLogLevel, qEnvironmentVariable("QUARTZ_LOG_LEVEL"), &strLogLevelFrom);
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：返回值原来直接丢掉。起不来照旧不拦（产线照样能跑），窗口起来后当面说（见 showFullScreen 之后）
    const bool bLoggerOk = Logger::instance().start(logCfg, &strErr);
    const QString strLoggerErr = bLoggerOk ? QString() : strErr;   // strErr 后面还要复用，先抄下来
    // 20261021 ZJH HC13-P5：记一行用的是哪一级——按「Info 与所设级别取高」记（评审 B-m10：固定 Warn 级的话调到 error 时这一行被滤掉）
    QZ_LOG(std::max(logCfg.minLevel, LogLevel::Info), "main", QStringLiteral("日志级别：%1（来自 %2）").arg(QString::fromLatin1(logLevelName(logCfg.minLevel)).trimmed(), strLogLevelFrom));
    if (!bI18nOk) QZ_LOGW("main", strI18nErr);   // 20260929 ZJH P6a：界面译文没装上（程序照常用中文）
    else QZ_LOGI("main", QStringLiteral("界面语言：%1").arg(quartz::ui::i18n::current()));  // 20261031 ZJH 译文装上了：记当前界面语言
    {
        // 20261014 ZJH Q12a-T3 C1（裁定 Q12a-R10，docs/reference/q12a-latency-bench.md）：起程序就退出 Windows 节能调度——窗口被挡住 / 最小化时
        // 系统可能给进程降频、把线程挪到小核（强制进节能调度实测：16 台尾巴 ×4、整拍 P99 ×2）。环境变量 QUARTZ_POWER_THROTTLING 给现场对照
        bool bQosWarn = false;   // 20261014 ZJH 这句该不该记告警（Q12a 评审 A-m4）
        const QString strQosLog = applyStartupPowerThrottling(&bQosWarn);   // 20261014 ZJH 按环境变量设、拿一句结论（日志已起来）
        if (bQosWarn) QZ_LOGW("main", strQosLog);   // 20261014 ZJH 设不上 / 认不得 / 设成了进节能调度：告警
        else QZ_LOGI("main", strQosLog);            // 20261014 ZJH 正常（含系统不支持这一类）：记一笔
    }
    Watchdog::instance().start(500);                // 20261031 ZJH 看门狗每 500 毫秒巡检一次
    if (!quartz::vision::HalconEngine::init(&strErr)) {  // 20261031 ZJH HALCON 自检失败：弹框退出
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QCoreApplication::translate("quartz::app::main", "HALCON 自检失败：%1").arg(strErr));  // 20261031 ZJH 弹框说明原因
        shutdownFoundation();                       // 20261031 ZJH 先收底座
        return 2;  // 20261031 ZJH 退出码 2
    }
    quartz::vision::ToolRegistry registry;          // 20261031 ZJH 算子注册表
    quartz::vision::PluginHost host;                // 20261031 ZJH 工具插件宿主
    host.loadAll(Paths::pluginsTools(), registry);  // 20261031 ZJH 扫工具插件目录并登记到注册表
    // 20261010 ZJH Q1 装配：主干的五个内置工步进程内注册（ADR 0002：不做插件、不升 ABI）；运行时目录与装配组合根共用一份
    auto pAsmDir = std::make_shared<quartz::assembly::AsmRuntimeDirectory>();
    {
        QString strAsmErr;   // 20261010 ZJH 注册失败的原因（插件里有同名类型）
        // 20261031 ZJH 注册装配内置工步，失败只记日志
        if (!quartz::assembly::registerAssemblyTools(registry, pAsmDir, &strAsmErr)) QZ_LOGE("main", QStringLiteral("装配内置工步注册失败：%1").arg(strAsmErr));
    }
    {
        QString strBuiltinErr;   // 20261011 ZJH Q2d：注册失败的原因（插件里有同名类型）
        // 20261031 ZJH 注册内置流程工具，失败只记日志
        if (!quartz::vision::registerBuiltinFlowTools(registry, &strBuiltinErr)) QZ_LOGE("main", QStringLiteral("内置流程工具注册失败：%1").arg(strBuiltinErr));
    }
    // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表；每条 record 写一行日志，
    // 加载成功 Info、失败 Warn 带原因——现场部署相机插件出问题时不用现场加断点，日志文件里就能看到是哪个 DLL、
    // 为什么没生效（CameraPluginHost::loadAll 本身的返回值只是个数，看不出具体是谁失败）
    quartz::vision::CameraPluginHost camHost;
    camHost.loadAll(Paths::pluginsCameras());  // 20261031 ZJH 扫相机插件目录
    // 20261031 ZJH 每个相机插件记一行加载结果
    for (const quartz::vision::CameraPluginRecord& rec : camHost.records()) {
        if (rec.bLoaded) QZ_LOGI("main", QStringLiteral("相机插件 %1 已加载：品牌=%2 版本=%3").arg(rec.strFile, rec.strBrand, rec.strVersion));  // 20261031 ZJH 加载成功：记品牌与版本
        else             QZ_LOGW("main", QStringLiteral("相机插件 %1 未加载：%2").arg(rec.strFile, rec.strReason));  // 20261031 ZJH 没加载：记原因
    }
    // 20260929 ZJH M9 C6b：IO 卡与光源控制器插件宿主（plugins/io），同相机插件：加载一次、绝不卸载、每条记录写一行日志。声明在装配器之前（装配器的 IO 设备用它的函数表）
    quartz::vision::IoPluginHost ioHost;
    ioHost.loadAll(Paths::pluginsIo());  // 20261031 ZJH 扫 IO 插件目录
    // 20261031 ZJH 每个 IO 插件记一行加载结果
    for (const quartz::vision::IoPluginRecord& rec : ioHost.records()) {
        if (rec.bLoaded) QZ_LOGI("main", QStringLiteral("IO 插件 %1 已加载：品牌=%2 版本=%3").arg(rec.strFile, rec.strBrand, rec.strVersion));  // 20261031 ZJH 加载成功：记品牌与版本
        else             QZ_LOGW("main", QStringLiteral("IO 插件 %1 未加载：%2").arg(rec.strFile, rec.strReason));  // 20261031 ZJH 没加载：记原因
    }
    // 20261014 ZJH Q11b-T1：运动控制器插件宿主（plugins/motion），同 IO：加载一次、绝不卸载、每条记录写一行日志。声明在装配器之前
    quartz::vision::MotionPluginHost motionHost;
    motionHost.loadAll(Paths::pluginsMotion());  // 20261031 ZJH 扫运动插件目录
    // 20261031 ZJH 每个运动插件记一行加载结果
    for (const quartz::vision::MotionPluginRecord& rec : motionHost.records()) {
        if (rec.bLoaded) QZ_LOGI("main", QStringLiteral("运动插件 %1 已加载：品牌=%2 版本=%3").arg(rec.strFile, rec.strBrand, rec.strVersion));   // i18n: skip（日志）
        else             QZ_LOGW("main", QStringLiteral("运动插件 %1 未加载：%2").arg(rec.strFile, rec.strReason));   // i18n: skip（日志）
    }
    // 20260903 ZJH 声明顺序即生命周期契约（终审 I2/I4 + 定向复审）：camHost → 桥、节流器 → 装配器 → 方案 → 窗口；
    // 逆序析构正好反过来——窗口先死，然后是方案（它存着裸捕获装配器 this 的 paramChanged 回调，见 bindSolution），
    // 再是装配器（工位线程在这里停下，顺带析构掉它持有的插件相机对象，那些对象析构时要调 vtable->destroy），
    // 桥垫底（工位线程的发布回调裸捕获桥）。camHost 声明最靠前、析构最靠后（20260904 ZJH Task 6 补：插件相机
    // 析构用到的函数表指针全程有效，纪律与「DLL 绝不 FreeLibrary」一致，即使函数表本身活在 DLL 静态内存里、
    // 理论上不受 camHost 这个 C++ 对象析构影响，也不该把这条声明顺序契约留出一个例外）。装配器的构造只要
    // registry 和 camHost 指针，提前到这里没有别的代价；谁调整这几行都必须保持这个顺序，否则析构期就是 UAF
    // 20260904 ZJH S1-b Task 6 追加：运行画面窗口现在直接持 solution 与 registry 的引用（不再是构造时拷走的
    // QStringList 快照），这份顺序又多了一层理由——solution 声明在 window 之前，析构时 window 先死、solution
    // 后死，window 内部那份 Solution& 全程指向一个活对象，不会悬空；registry 声明得更靠前，同理安全
    // 20260905 ZJH S2-b Task 3 追加：alarmBridge 插进 桥、节流器 与 装配器 之间，同一层——它也被"工位线程之外的
    // 另一条线程"（看门狗巡检线程、CameraSupervisor 的监视线程）裸引用捕获（见下方 setCallback/
    // setCameraLinkCallback 的 lambda），必须比这两条线程活得久。声明在 assembler 之前 ⇒ 逆序析构时 assembler
    // 先死（stopAll() 已经把两条线程都停掉；看门狗巡检线程另有 exec 段的 setCallback(nullptr) 兜底，见那处注释），
    // alarmBridge 后死，回调用到它的时候它必定还活着
    quartz::ui::SignalBridge bridge;
    quartz::ui::DisplayThrottle throttle;   // 20260903 ZJH 桥 → 节流器 → 窗口；与桥同寿命，声明在装配器之前
    quartz::ui::AlarmBridge alarmBridge;    // 20260905 ZJH S2-b Task 3：告警桥，见上方追加注释
    // 20261021 ZJH HC13-P5（设计 R5-5）：报警台账落盘（<logs>/alarms/alarms-<日期>.jsonl，留 90 天）。**声明在报警中心之前**：
    // 报警中心的落盘出口捕获它的引用，逆序析构时报警中心先死
    const QString strAlarmsDir = quartz::foundation::Paths::logs() + QStringLiteral("/alarms");   // 20261021 ZJH 报警台账文件目录（评审 B-m9：只写一处）
    quartz::ui::AlarmJournal alarmJournal(strAlarmsDir);  // 20261031 ZJH 报警台账落盘，按日期分文件
    // 20260915 ZJH M3-T5：报警中心。声明在 window 之前（window 持它的指针，逆序析构时 window 先死）；
    // 来源全是主线程信号（桥已投递），本身不加锁
    quartz::ui::AlarmCenter alarmCenter;
    {
        QString strJournalErr;   // 20261021 ZJH 落盘起不来的原因
        constexpr int kRestoreDays = 2;   // 20261021 ZJH 开机回读最近几天的台账文件（恢复的会重写进今天的文件，所以一直没人确认的不会过几天就消失）
        if (alarmJournal.start(&strJournalErr)) {  // 20261031 ZJH 落盘起来了
            // 20261021 ZJH 上一次运行留下的未确认报警恢复进台账：夜里报的、没人确认就关了程序的，早班一开机还看得到
            const QVector<quartz::ui::AlarmRecord> vecUnacked = quartz::ui::AlarmJournal::loadUnacked(strAlarmsDir, kRestoreDays, QDateTime::currentMSecsSinceEpoch());
            const int nRestored = alarmCenter.restore(vecUnacked);  // 20261031 ZJH 恢复进报警中心，返回恢复的条数
            // 20261021 ZJH 评审 A-N7 / B-m1：恢复的往今天的文件里重写一行「新增」（同一身份号）——否则只回读两天，连着几天重启后一直没人确认的会静默消失
            for (const quartz::ui::AlarmRecord& rec : vecUnacked) alarmJournal.record(QStringLiteral("raise"), rec);
            if (nRestored > 0) QZ_LOGI("main", QStringLiteral("报警台账：恢复上次运行未确认的报警 %1 条").arg(nRestored));  // 20261031 ZJH 恢复了：记一笔
        } else {  // 20261031 ZJH 落盘起不来
            QZ_LOGW("main", QStringLiteral("报警台账不落盘（只在内存里）：%1").arg(strJournalErr));   // 20261021 ZJH 报警照常，只是重启就没了
        }
        // 20261021 ZJH 评审 B-m1：确认事件带上确认人（审计上下文里的当前用户）——台账文件里就看得到「谁确认的」
        alarmCenter.setJournal([&alarmJournal](const QString& strEvent, const quartz::ui::AlarmRecord& rec) {
            alarmJournal.record(strEvent, rec, strEvent == QStringLiteral("ack") ? quartz::foundation::Audit::user() : QString());  // 20261031 ZJH 写一行台账，确认事件带上确认人
        });
    }
    // 20260929 ZJH 规范审查 P0-5：应用类接住的事件处理异常进报警中心（同源同文去重，不会刷屏）。
    // 捕获 QPointer 而不是引用：alarmCenter 声明在 app 之后、**先于** app 析构，窗口析构期间仍有事件同步走 notify，
    // 那时报警中心已经没了——QPointer 自动置空，这条出口就只记日志
    app.setEscapedHandler([pAlarm = QPointer<quartz::ui::AlarmCenter>(&alarmCenter)](const QString& strMsg) {
        if (pAlarm) pAlarm->raise(quartz::ui::AlarmLevel::Error, QCoreApplication::translate("quartz::app::main", "界面"), strMsg);  // 20261031 ZJH 报警中心还在才报，否则只记日志
    });
    // 20260915 ZJH M3-T4：历史台账（最近 200 件，NG 大图 50 张）。同 alarmCenter：声明在 window 之前，接桥的全量记录流
    quartz::ui::HistoryStore historyStore(200, 50);
    // 20260915 ZJH M3-T3：图集批跑执行器。同上：声明在 window 之前；析构会等它的工作线程收尾
    quartz::ui::BatchRunner batchRunner(registry);
    // 20261027 ZJH A3-a3b：样本库「从生产里挑」专用（不与图集那个共用：图集批跑完要喂统计）。评审 I6：惰性——第一次挑时才建
    //（它常驻一条预留 HALCON 线程的工作线程、挑图时可能再装一份模型；不挑就不占）。同 batchRunner 声明在 window 之前，析构等工作线程收尾
    std::unique_ptr<quartz::ui::BatchRunner> pSampleRunner;
    // 20261027 ZJH A4（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）：送去训练的执行器。作业记录、本机工程、交付包放在
    // 程序根下的 train/（不放存图数据根：那边按天清盘）。构造时收尾上次没收尾的单（本机的判中断、训练机的接着盯）。同上声明在 window 之前
    quartz::ui::TrainRunner trainRunner(quartz::foundation::Paths::root() + QStringLiteral("/train/jobs"), quartz::foundation::Paths::root() + QStringLiteral("/train/packages"));
    if (!quartz::ui::AppSettings::trainSisterExe().isEmpty()) {   // 20261027 ZJH 配过姊妹项目：接上命令行
        trainRunner.setCli(std::make_shared<quartz::ui::ProcessSisterCli>(quartz::ui::AppSettings::trainSisterExe()));  // 20261031 ZJH 用设置里的姊妹项目程序建命令行
    }
    quartz::ui::TrialDryRunFn fnTrialDryRunForSamples;   // 20261027 ZJH 建批跑器时用（下面 fnTrialDryRun 定下来时抄过来；窗口显示前就定了）
    // 20260915 ZJH M8-T1：本地用户表 config/users.json。没有就建三个缺省账户（admin / engineer / operator，口令同名，
    // 首次上线在「系统设置 → 用户管理」里改）。读坏了只记日志——产线不能因为用户表坏了起不来，那时只有操作员权限
    // 20260929 ZJH 规范审查 P0-1（安全）：上面那句「读坏了只记日志……只有操作员权限」原来并不成立——读失败后表是空的，
    // 紧接着就建 admin/admin 并写回，断电截断一次就把全部账户重置成公开口令。启动读表整个交给 UserStore::bootstrap
    // （用户 09-29 裁定：首次上线才建缺省；读坏先退备份；两份都坏不建缺省、不动文件），这里只按结局记日志、报警
    quartz::ui::UserStore userStore;
    const QString strUsersPath = quartz::foundation::Paths::config() + QStringLiteral("/users.json");  // 20261031 ZJH 用户表文件
    {
        QString strUsersDetail;   // bootstrap 交回的说明（读坏了是哪一份、为什么，坏文件改成了什么名字）
        // 20261031 ZJH 按读表结局分别处理
        switch (quartz::ui::UserStore::bootstrap(userStore, strUsersPath, &strUsersDetail)) {
        case quartz::ui::UserStore::BootResult::Loaded:  // 20261031 ZJH 正常读入
            break;   // 正常：不记
        case quartz::ui::UserStore::BootResult::CreatedDefaults:  // 20261031 ZJH 首次上线，建了缺省账户
            // 20260929 ZJH 首次上线：三个缺省账户口令同名，登录后 PasswordPolicy 会催着改
            QZ_LOGI("main", strUsersDetail.isEmpty() ? QStringLiteral("首次上线：已建缺省账户 admin / engineer / operator")
                                                     : QStringLiteral("首次上线：已建缺省账户，%1").arg(strUsersDetail));
            break;
        case quartz::ui::UserStore::BootResult::RecoveredFromBackup:  // 20261031 ZJH 主文件坏了，按备份恢复
            // 20260929 ZJH 按备份恢复：能登录，但要让人知道主文件坏过（坏文件改名留在 config 目录里）
            QZ_LOGW("main", QStringLiteral("用户表：%1").arg(strUsersDetail));
            // 20261031 ZJH 报一条警告：来源「用户表」
            alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "用户表"),
                              QCoreApplication::translate("quartz::app::main", "用户表读不出，已按备份恢复（详见日志）"));
            break;
        case quartz::ui::UserStore::BootResult::Corrupt:  // 20261031 ZJH 主文件与备份都坏了
            // 20260929 ZJH 两份都读不出：谁也登不上，产线照常以操作员运行，等管理员处理
            QZ_LOGE("main", QStringLiteral("用户表与备份都读不出，暂时无法登录、只剩操作员：%1").arg(strUsersDetail));
            // 20261031 ZJH 报一条出错：来源「用户表」
            alarmCenter.raise(quartz::ui::AlarmLevel::Error, QCoreApplication::translate("quartz::app::main", "用户表"),
                              QCoreApplication::translate("quartz::app::main", "用户表与备份都读不出：暂时无法登录，产线照常以操作员运行，请管理员处理（详见日志）"));
            break;
        }
    }
    // 20260905 ZJH S2-b Task 3：看门狗回调这里就接上——Watchdog::start() 已经在前面调过（紧跟 Logger 启动那句），巡检线程
    // 随时可能触发。Alarm 状态额外记一条 QZ_LOGE：巡检线程自己只把 Warn/Alarm 两级写进日志（见
    // Watchdog::checkNow()），这里加的是"界面/运维更容易一眼看到"的第二条日志，与相机断线的日志各自独立
    Watchdog::instance().setCallback(
        [&alarmBridge](const QString& strName, Watchdog::State state, qint64 nSilentMs) {
            if (state == Watchdog::State::Alarm)                   // 20261031 ZJH 报警级才额外记一条错误日志
                QZ_LOGE("main", QStringLiteral("看门狗 %1 报警（沉默 %2 ms）").arg(strName).arg(nSilentMs));
            alarmBridge.postWatchdog(strName, state, nSilentMs);   // 任意线程可调，桥内部转投主线程
        });
    // 20260914 ZJH 主从推送桥。**声明在 assembler/linkAsm 之前**：linkAsm 里的三个回调裸持它的指针，
    // 逆序析构要求它比 linkAsm 活得久（同 alarmBridge 与装配器的既有顺序契约）
    quartz::ui::LinkBridge linkBridge;
    // 20260927 ZJH ① 结果落库与按条件存图：落盘出口。**声明在装配器之前**——逆序析构时装配器（工位线程）先停、出口后死；
    // 工位线程的发布回调裸持它的指针（setPersist）。配置读坏或有警告：照常起，但清盘只关闸不删（设计修订 v2 R19）。
    // 起不来（数据根不可用 / 被别的进程占着）不拦开机：检测照常跑，底栏「存图」格说原因
    quartz::vision::StorageConfig storageCfg;
    bool bStorageTrusted = true;  // 20261031 ZJH 存储配置是否可信
    {
        QString strStorageErr;    // 20261031 ZJH 读不了的原因
        QStringList lstStorageWarn;  // 20261031 ZJH 不拦启用的提醒
        // 20261031 ZJH 读存储设置文件，读坏了用缺省值
        if (!quartz::vision::StorageConfig::load(quartz::vision::StorageConfig::defaultFilePath(), &storageCfg, &strStorageErr, &lstStorageWarn)) {
            QZ_LOGE("main", QStringLiteral("存储设置读坏了（用缺省值，清盘只关闸不删）：%1").arg(strStorageErr));  // 20261031 ZJH 记错误日志
            bStorageTrusted = false;  // 20261031 ZJH 读坏了：不可信
        }
        for (const QString& strWarn : lstStorageWarn) QZ_LOGW("存储设置", strWarn);              // 20261031 ZJH 提醒逐条进日志
        if (!lstStorageWarn.isEmpty()) bStorageTrusted = false;  // 20261031 ZJH 有提醒也算不可信
    }
    quartz::app::PersistService persist(storageCfg, bStorageTrusted, Paths::root());         // 20261031 ZJH 落盘出口，数据根由程序根派生
    persist.start();  // 20261031 ZJH 起出口，起不来不拦开机
    // 20261015 ZJH Q13d-T4 产线结果汇集器（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md §2）：作业的结果、结果号、PLC 结果区清单。
    // 声明在装配器之前：析构逆序时它后死——工位线程经装配器的发布回调调它的 onRecord，装配器停完工位线程它才没
    quartz::vision::LineResultHub lineResults;
    quartz::vision::LineVerdictHub lineVerdict;   // 20261026 ZJH P2-e1：单机整线判定（记录扇出的一路；收件回调在运行画面建好之后挂）
    quartz::app::SolutionAssembler assembler(registry, &camHost);  // 20261031 ZJH 方案装配器
    // 20261029 ZJH 审核 A6-3 / A2-18：工位的 HALCON 线程预算先扣掉常驻试跑线程的预留再分——原来工位分满全部逻辑处理器，试跑线程再设的预算
    // 20261029 ZJH 一加就超核数，后设的线程 tsp_thread_num 静默落空（读回 -1，按全局 thread_num 抢核）。常驻的是三个 LocalFlowRunner：
    // 20261029 ZJH 上面的 batchRunner（图集批跑）、下面的编辑器 editor（试跑 / 运行到此）、节点设置窗口 setup（训练后自动运行到此），
    // 20261029 ZJH 各自的工作线程起来就设 LocalFlowRunner::kHalconThreadBudget。按需才建的（样本库挑图 pSampleRunner、模板评估、一键调优）不预留：
    // 20261029 ZJH 它们设不上时 setThreadNum 读回核对会报 WARN
    const int nResidentTrialRunners = 3;   // 20261029 ZJH 常驻试跑执行器个数：batchRunner + editor + setup
    assembler.setHalconReservedThreads(nResidentTrialRunners * quartz::ui::LocalFlowRunner::kHalconThreadBudget);   // 20261029 ZJH 预留 = 个数 × 每条的预算
    assembler.setPersist(&persist);   // 20260927 ZJH ① 装配器包一层发布回调：每条记录先交出口
    assembler.setIoHost(&ioHost);     // 20260929 ZJH M9 C6b：方案 io 段的设备按品牌问它要函数表
    assembler.setMotionHost(&motionHost);   // 20261014 ZJH Q11b-T2：方案 motion 段的设备按品牌问它要函数表
    // 20260914 ZJH HC7：主从接线。**声明在装配器之后**——析构逆序，于是主从先死、装配器后死。
    // 顺序反了的话，主从那边持着的 LocalExecutor 还指着已经析构的 StationRunner
    quartz::app::LinkAssembler linkAsm;
    // 20261010 ZJH Q1 装配：装配工位的组合根接线。同样声明在装配器之后：逆序析构时它先死（停轮询、中止动作、摘掉它挂的拆工位钩子）
    quartz::app::AssemblyAssembler asmAsm(pAsmDir);
    s_pAsmAsm = &asmAsm;  // 20261031 ZJH 挂到文件级指针，供各处现取装配工位
    // 20261106 ZJH 现场简化 P4：PLC 发标定前核标定来源 Mark 训没训。中枢在 PLC 轮询线程上问，方案不能在那条线程上读——
    // 界面线程按方案算一份「工位|节点 → 训过没有」放这里（模板页写了参数 / 撤销栈变了 / 换配方后重算，见模板页控制器那一段），轮询线程只读它。
    // 只持缓存（共享指针），不引用方案：装配器比方案后析构也不悬空
    struct MarkTrainedCache {
        QMutex               mutex;   // 20261106 ZJH 护住 map（界面线程写、轮询线程读）
        QHash<QString, bool> map;     // 20261106 ZJH trainedNodeMap 的结果
    };
    const auto pMarkCache = std::make_shared<MarkTrainedCache>();
    asmAsm.setMarkTrainedFn([pMarkCache](const QString& strSt, const QString& strNode) {
        QMutexLocker lock(&pMarkCache->mutex);   // 20261106 ZJH 与重算互斥
        return pMarkCache->map.value(quartz::ui::trainedNodeKey(strSt, strNode), true);   // 20261106 ZJH 不在清单里 / 还没算过 = 不拦（同 isNodeTrained）
    });
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 20260903 ZJH 方案：--solution → recipes/default.json → 内建缺省方案（GUI 要有东西可看，所以不是空方案）
    // 20261015 ZJH Q13b-T4：中间插进缺省配方与上次配方（本机 config/recipes.json）：--solution → 缺省配方 → 上次配方 → recipes/default.json → 内建缺省
    quartz::vision::Solution solution;
    const QString strRecipeStartupStore = quartz::foundation::Paths::config() + QStringLiteral("/recipes.json");   // 20261015 ZJH 缺省 / 上次配方
    quartz::vision::RecipeStartup recipeStartup;   // 20261015 ZJH 本机配方配置（缺省 / 上次 / 号归属）
    {
        QString strStErr;   // 20261015 ZJH 读 / 写不了的原因
        if (!quartz::vision::readRecipeStartup(strRecipeStartupStore, &recipeStartup, &strStErr)) {   // 20261015 ZJH 读不了
            QZ_LOGW("配方", QStringLiteral("缺省 / 上次配方的配置读不了，按没设处理：%1").arg(strStErr));   // 20261015 ZJH 留痕
        }
    }
    QStringList lstStartupSkipped;   // 20261015 ZJH Q13b 评审 A-M7：缺省 / 上次配方里点名的文件不认的原因（进日志）
    QString strBootCandidate = !opt.strSolution.isEmpty() ? opt.strSolution   // 20261015 ZJH 开机候选：--solution 优先
                             : quartz::vision::resolveStartupRecipe(quartz::foundation::Paths::recipes(), recipeStartup, &lstStartupSkipped);   // 20261015 ZJH 其次缺省 → 上次
    for (const QString& strSkip : lstStartupSkipped) QZ_LOGW("配方", QStringLiteral("开机配方候选不认：%1").arg(strSkip));   // 20261015 ZJH 不认的候选逐条留痕
    if (strBootCandidate.isEmpty() && QFile::exists(quartz::vision::Solution::defaultPath())) strBootCandidate = quartz::vision::Solution::defaultPath();   // 20261015 ZJH 再其次 recipes/default.json
    // 20261015 ZJH Q13b-T4：开机配方装不上时**不再退出**（原来弹框、退出码 6，控制块都还没起）：退回空方案、产线进出错态、报警——
    // PLC 复位后可以准备另一份。不退回内建演示方案：生产线上跑错方案比停着危险。文件在、但装不上时也**不往下一个候选退**（悄悄换一份就是跑错配方）
    QString strBootProblem;
    QJsonObject bootLinkForRole;   // 20261015 ZJH Q13b 评审 A-M8：装不上时从候选文件里看一眼的 link 段（认「本机是不是从机」）
    QString strSolutionPath = strBootCandidate;   // 20261015 ZJH 开机装的那份（装不上清空）
    bool bNoSolutionAtBoot = false;               // 20261024 ZJH P2-a2：开机一份候选都没有（不是「装不上」）
    // 20261031 ZJH 有开机候选：用配方装载器读进来
    if (!strSolutionPath.isEmpty()) {
        // 20260922 ZJH **启动这条路也要认配方**（配方层，用户 09-22）。一开始只把装载器接在换型上，
        // 结果 `--headless --solution 某配方.recipe.json` 装出一个 stations=0 的空壳——
        // 端到端一跑就现形了。配方文件既然是一等公民，双击启动/命令行指定/换型三条路
        // 必须用**同一个**装载器，不能各走各的
        QStringList lstWarn;
        QStringList lstRecovered;   // 20261021 ZJH HC13-P1（设计 R1-4）：方案 / 流程读坏了、退了备份的说明（报警 + 审计）
        QStringList lstConnConflicts;   // 20261024 ZJH P2-a5：配方里的连线与方案不同、以方案为准的说明（报警 + 审计）
        QStringList lstRetired;         // 20261103 ZJH 用户 11-03「位置修正整个删掉」：老方案里摘掉的位置修正（报警 + 审计）
        QStringList lstUpgraded;   // 20261103 ZJH 老存法换算说明（BV 粗定位 / pcLinkBv / 对位配置段；要人动手：报警台账）
        const QString strFlowDir = quartz::vision::flowDirOf(quartz::foundation::Paths::recipes());  // 20261031 ZJH 流程文件目录
        // 20261031 ZJH 与换型同一个装载器读入方案，收集告警、退备份与连线冲突说明（20261103 ZJH 加摘掉的退役节点与换算说明）
        const bool bBootLoaded = quartz::vision::loadSolutionFile(strSolutionPath, strFlowDir, registry, &solution, &strErr, &lstWarn, &lstRecovered,
                                                                  &lstConnConflicts, &lstRetired, &lstUpgraded);
        // 20261024 ZJH P2-a5（评审重要 1）：判定规则的左右字段归方案、上下限还在配方，对不上会误判——现场必须知道：审计 + 报警（不只进日志）
        if (bBootLoaded) {
            // 20261031 ZJH 每条连线冲突记一条审计
            for (const QString& strNote : lstConnConflicts) {
                quartz::foundation::Audit::record(QStringLiteral("配方连线以方案为准"), strSolutionPath, strNote);   // 20261024 ZJH 审计：哪份、哪几处
            }
            if (!lstConnConflicts.isEmpty()) {   // 20261024 ZJH 同上面退备份：事件循环起来后再报（底栏才接上）
                // 20261031 ZJH 排到事件循环起来后再报警
                QTimer::singleShot(0, &alarmCenter, [&alarmCenter, lstConnConflicts] {
                    for (const QString& strNote : lstConnConflicts) alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "配方连线"), strNote);   // 20261024 ZJH 来源「配方连线」
                });
            }
            // 20261103 ZJH 摘掉的位置修正：每个节点记一条审计，事件循环起来后报警一次（方案已置脏，存盘后再开就没有了）
            for (const QString& strNote : lstRetired) {
                quartz::foundation::Audit::record(QStringLiteral("工具退役/位置修正已摘除"), strSolutionPath, strNote);   // 20261103 ZJH 审计：哪份、摘了谁
            }
            if (!lstRetired.isEmpty()) {
                // 20261103 ZJH 排到事件循环起来后再报警（同上）
                QTimer::singleShot(0, &alarmCenter, [&alarmCenter, lstRetired] {
                    for (const QString& strNote : lstRetired) alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "工具退役"), strNote);   // 20261103 ZJH 来源「工具退役」
                });
            }
            // 20261103 ZJH 换算说明：日志照写；报警同上排到事件循环起来后（审计已由换算函数各记一条）
            for (const QString& strNote : lstUpgraded) QZ_LOGW("配方", strNote);
            if (!lstUpgraded.isEmpty()) {   // 20261103 ZJH 有换算才排
                QTimer::singleShot(0, &alarmCenter, [&alarmCenter, lstUpgraded] {
                    for (const QString& strNote : lstUpgraded) alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "方案换算"), strNote);   // 20261103 ZJH 来源「方案换算」
                });
            }
        }
        // 20261021 ZJH 退了备份：产线照常开机（备份是上一次存成功的那一版），但现场必须知道——报警台账（警告）+ 审计
        for (const QString& strRec : lstRecovered) {
            quartz::foundation::Audit::record(QStringLiteral("方案从备份载入"), strSolutionPath, strRec);   // 20261021 ZJH 审计：哪份、为什么
        }
        // 20261021 ZJH 评审 B-m2：报警排到事件循环起来之后再报——此刻窗口还没建、底栏没接上「新增报警」信号，当场报只进台账、底栏不提示
        if (!lstRecovered.isEmpty()) {
            // 20261031 ZJH 排到事件循环起来后再报警
            QTimer::singleShot(0, &alarmCenter, [&alarmCenter, lstRecovered] {
                for (const QString& strRec : lstRecovered) alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "方案文件"), strRec);   // 20261021 ZJH 来源「方案文件」
            });
        }
        // 20261031 ZJH 装不上：退回临时空方案，产线随后进出错态
        if (!bBootLoaded) {
            strBootProblem = QCoreApplication::translate("quartz::app::main", "开机配方「%1」装不上：%2").arg(QFileInfo(strSolutionPath).fileName(), strErr);   // 20261015 ZJH 报给运行时与提示框的原因
            QZ_LOGE("main", QStringLiteral("开机配方装不上，退回空方案、产线进出错态（不退出）：%1").arg(strErr));   // 20261015 ZJH 留痕
            // 20261015 ZJH Q13b 评审 A-M8：先看一眼候选文件里的 link 段——退回的空方案没有它，从机会被当成单机（给出换型入口、收 PLC 准备配方）
            bootLinkForRole = quartz::vision::peekSolutionLink(strSolutionPath, strFlowDir);
            // 20261015 ZJH 空方案的名字上顶栏方案 chip（方案库为空时）：要翻译（B-M15）
            solution = quartz::vision::Solution::makeEmpty(QCoreApplication::translate("quartz::app::main", "（开机配方装不上）"));
            // 20261015 ZJH Q13b 评审 A-C2 / B-I2：打上「临时空方案」标记——它一律不存盘（存盘目标会落到 recipes/default.json，那里很可能是一份好配方）
            quartz::vision::markBootFallback(solution);
            strSolutionPath.clear();   // 20261015 ZJH 当前不是那份（号 0）
            lstWarn.clear();   // 20261015 ZJH 退回空方案：告警作废
        }
        // 20260922 ZJH 告警不拦启动（流程加了节点、配方里有已删节点都不该开不了机），但必须留痕
        for (const QString& strWarn : lstWarn) QZ_LOGW("配方", strWarn);
    } else {  // 20261031 ZJH 没有任何开机候选
        // 20261024 ZJH P2-a2（设计 §1 a2）：没有任何方案时不再装内建「示例线」（模拟相机 + 一个看不懂的「模板」节点，要自己删掉再另存为）——
        // 退回空方案、打上「临时空方案」标记（一律不存盘：存下去会落成 recipes/default.json 老格式），窗口起来后方案库也空就弹「新建方案」框
        solution = quartz::vision::Solution::makeEmpty(QCoreApplication::translate("quartz::app::main", "（没有打开方案）"));
        quartz::vision::markBootFallback(solution);  // 20261031 ZJH 打上临时空方案标记，一律不存盘
        bNoSolutionAtBoot = true;   // 20261024 ZJH 窗口起来后看方案库空不空，决定弹不弹「新建方案」框
    }
    // 20260927 ZJH ②：装载后引用体检，不拦开机，只留痕（画布角标 / 属性面板常驻行是看得见的那一半）
    for (const quartz::vision::StationDef& st : solution.stations) {
        // 20261031 ZJH 有问题的引用逐条记警告
        for (const QString& strLine : quartz::vision::refIssueLogLines(st.strName, st.flow, registry)) QZ_LOGW("引用体检", strLine);
    }
    // 20260903 ZJH 终审 M3：方案定下来了，把崩溃遗言的上下文换成真的方案名与来源；此刻还没有任何工位线程，主线程独写
    s_strCrashContext = QStringLiteral("gui, 方案 %1（%2）")   // 崩溃转储的上下文，照旧中文（i18n: skip）
                            .arg(solution.strName, strSolutionPath.isEmpty() ? QStringLiteral("没有打开方案") : strSolutionPath);   // i18n: skip
    quartz::vision::SimCameraConfig camTemplate;           // 20261031 ZJH 模拟相机的模板配置
    camTemplate.dFps = 10.0;   // 20260903 ZJH 界面演示用低帧率，肉眼能看见计数在走
    // 20260904 ZJH S1-b Task 6：构造签名是 (Solution&, ToolRegistry&, records)，不传 registry.typeNames() 与
    // assembler.stationNames()——窗口自己持 solution/registry 的引用，工位名从 solution.stations 按
    // strExecutor=="local" 现取；两份原来在这里算好再拷进去的 QStringList 快照就不需要了。
    // 20260907 ZJH U1-a Task 4 附记：records 也不再单独拼一条"算子清单"状态栏文字——旧版整条状态栏字符串
    // 拆成 TopBar/StatusFooter 的独立 chip 之后，插件加载明细汇总成一句"已加载 N 跳过 M"挂在方案 chip 的
    // tooltip 上（RunWindow 构造函数内部算），HALCON/Quartz 版本号与算子类型清单这两项在新五区布局里没有
    // 专门的展示位，随旧状态栏一起从界面上消失（仍能在启动日志里查到），报告"关注点"一节记了这处信息密度取舍
    // 20260904 ZJH 终审 C1：把上面算出来的 strSolutionPath 原样交给窗口当「关窗自动存的目标文件」。
    // 窗口原来无条件存回 Solution::defaultPath()，于是 --solution 打开的方案改了也不落回原文件，
    // 反倒把 default.json 覆盖成另一份配方。这里传的就是 load() 用的那个路径，读写落在同一个文件上；
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 空串（内建缺省方案）时窗口自己退回 defaultPath()，与原行为一致
    quartz::ui::RunWindow window(solution, registry, host.records(), strSolutionPath);
    // 20260907 ZJH U1-b Task 6：流程编辑器单例——声明在 window 之后（先于 window 析构；两者都只持 solution/
    // registry 的引用，构造不依赖装配器是否已经 build() 过——FlowEditController 的构造函数只读 solution.stations
    // 铺工位下拉，跟上面这行 RunWindow 的构造函数一样，不碰任何运行期对象）。main.cpp 是唯一同时认识
    // FlowEditController 与 SolutionAssembler 的地方，注入回调（fnApplyTopology）见下方
    // 20260909 ZJH U1-d Task 3（注释订正）：上一行原文写的是"两个注入回调（fnApplyTopology/fnSoftTrigger）"，
    // 软触发注入随本任务删除，现在只剩一个
    // 20261025 ZJH P2-b（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md P2b-1）：方案会话的撤销栈，一个进程一份。
    // 声明在编辑器之前（比它活得久：编辑器的草稿模型把命令推进它的栈）；接线在下面换型那一段之后（要用产线运行时与换型管理器）
    quartz::ui::UndoSession undoSession(solution);
    quartz::ui::FlowEditController editor(solution, registry, strSolutionPath);  // 20261031 ZJH 流程编辑器控制器，持方案、注册表与方案路径
    // 20260909 ZJH U1-d Task 6（设计 §5.3）：节点设置窗口单例，第三个窗口。声明在 editor 之后（析构逆序 ⇒
    // 它先死），同样只持 solution/registry 的引用、构造期不碰任何运行期对象（版面 + 控制器 + 本地执行器）。
    // 它不需要 strSolutionPath：本窗口**不存盘**（改动即热更新进方案，落盘由 RunWindow/FlowEditController 的
    // 「脏则存」在退出路径统一处理，见 NodeSetupWindow::closeEvent 的注释）
    quartz::ui::NodeSetupWindow setup(solution, registry);
    // 20261015 ZJH Q13a-T3 产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3）：整条产线的生命周期只在这里改。
    // 步骤由 makeLineSteps 按装配器们造（与组合根用例 TestLineSteps 同一份）。声明在 editor / setup 之后：析构逆序时它先死，
    // 步骤里借用的装配器、桥、编辑器都比它活得久；RecipeManager 声明在它之后（先死，换型回调捕 QPointer）
    quartz::app::LineStepDeps lineDeps;
    lineDeps.pSa = &assembler;                // 20261015 ZJH 装配器
    lineDeps.pSol = &solution;                // 20261015 ZJH 方案（换型后内容会换，按指针现读）
    lineDeps.pCamTemplate = &camTemplate;     // 20261015 ZJH 模拟相机模板
    lineDeps.pLink = &linkAsm;                // 20261015 ZJH 主从
    lineDeps.pAsm = &asmAsm;                  // 20261015 ZJH 装配工位
    lineDeps.pBridge = &bridge;               // 20261015 ZJH 记录出口
    lineDeps.pAlarmBridge = &alarmBridge;     // 20261015 ZJH 相机链路告警
    lineDeps.pLinkBridge = &linkBridge;       // 20261015 ZJH 主从三个推送出口
    lineDeps.pResultHub = &lineResults;       // 20261015 ZJH Q13d-T4：结果汇集器（记录扇出、结果区清单）
    lineDeps.pLineVerdict = &lineVerdict;     // 20261026 ZJH P2-e1：单机整线判定
    // 20261015 ZJH Q13d-T4：结果区清单去掉了有问题的开放结果时进报警台账（警告）
    lineDeps.fnWarn = [&alarmCenter](const QString& strWhy) {
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "产线"), strWhy);   // 20261015 ZJH 记一条警告：来源「产线」，正文是原因
    };
    // 20261004 ZJH 改了就生效：调机时画布改过结构、运行还按旧流程装着（产线停着时编辑器不重装，免得编辑时卡），
    // 启动前先按新流程重装——否则启动起来跑的是旧流程。失败就不启动，原因随启动失败一起报出来（20261015 ZJH 原在顶栏启动回调里）
    lineDeps.fnBeforeStart = [&editor](QString* pErr) { return editor.flushRuntimeBeforeStart(pErr); };
    // 20261004 ZJH 换型按新方案整个重装过：编辑器欠的那次重装作废（20261015 ZJH 推广到每次装配成功之后：都是按方案当前内容整个装的）
    lineDeps.fnAfterAssemble = [&editor, &window] {
        editor.markRuntimeRebuilt();  // 20261031 ZJH 编辑器欠的那次重装作废
        window.refreshGridTiles();   // 20261026 ZJH P2-e2：工位加了相机 / 改了触发 → 网格的格子跟上（没变不动）
    };
    // 20261026 ZJH P2-e1：一件判完（工位线程 / 定时器上调到）→ 转主线程写整线条；运行画面先没了就不写
    {
        const QPointer<quartz::ui::RunWindow> pWinV(&window);   // 20261026 ZJH 窗口先没了：不写
        // 20261031 ZJH 整线判定出口：转主线程写整线条
        lineVerdict.setVerdictFn([pWinV](const quartz::vision::LineVerdict& v, quint64 nPass, quint64 nTotal) {
            if (!pWinV) return;  // 20261031 ZJH 窗口已没了：不写
            // 20261031 ZJH 排队投到窗口所在的主线程
            QMetaObject::invokeMethod(pWinV.data(), [pWinV, v, nPass, nTotal] {
                if (pWinV) pWinV->setLineVerdict(v, nPass, nTotal);   // 20261026 ZJH 主线程上
            // 20261031 ZJH 排队连接：调用方可能在工位线程，交给主线程事件循环再执行
            }, Qt::QueuedConnection);
        });
        // 20261026 ZJH 评审 I2：换了一段（装配 / 开线 / 单次运行）→ 整线条按这一段的参与工位重摆、记下段号（上一段排在路上的结论到了丢掉）。
        // 排队（同结论那条路，先后不乱）：清零可能在工位线程停下之前的调用栈里
        lineVerdict.setResetFn([pWinV](const QStringList& lstStations, quint64 nGeneration) {
            if (!pWinV) return;  // 20261031 ZJH 窗口已没了：不写
            // 20261031 ZJH 排队投到窗口所在的主线程
            QMetaObject::invokeMethod(pWinV.data(), [pWinV, lstStations, nGeneration] {
                if (pWinV) pWinV->setLineVerdictStations(lstStations, nGeneration);   // 20261026 ZJH 主线程上
            // 20261031 ZJH 排队连接：调用方可能在工位线程，交给主线程事件循环再执行
            }, Qt::QueuedConnection);
        });
    }
    // 20261026 ZJH P2-e1：1 s 推一次「最早那件超时没齐」（纯逻辑收此刻）
    QTimer lineVerdictTick;
    // 20261031 ZJH 每拍推进整线判定，收超时没齐的那件
    QObject::connect(&lineVerdictTick, &QTimer::timeout, &window, [&lineVerdict] { lineVerdict.tick(quartz::foundation::nowUs()); });
    lineVerdictTick.start(1000);  // 20261031 ZJH 1 秒一拍
    // 20261015 ZJH Q13a 评审 B-I5：装配前核方案通道与产线控制块冲不冲突。控制服务在运行时之后才建，这里先挂一个转发，建好再填
    auto pCommCheck = std::make_shared<std::function<bool(const QJsonObject&, QString*)>>();
    // 20261031 ZJH 装配前核通信冲突：转发还没填就放行
    lineDeps.fnCommCheck = [pCommCheck](const QJsonObject& comm, QString* pErr) { return !*pCommCheck || (*pCommCheck)(comm, pErr); };
    // 20261018 ZJH Q13e-T3（设计 R1）：装配前核方案的 IO 设备是不是 IO 控制线那一台。控制线服务同样在运行时之后才建：先挂转发，建好再填
    auto pIoCheck = std::make_shared<std::function<bool(const QJsonObject&, QString*)>>();
    // 20261018 ZJH 转发：还没填（服务没建）= 放行；填了就按服务核
    lineDeps.fnIoCheck = [pIoCheck](const QJsonObject& io, QString* pErr) { return !*pIoCheck || (*pIoCheck)(io, pErr); };
    quartz::vision::LineRuntime lineRt;  // 20261031 ZJH 产线运行时，整条产线的生命周期只在这里改
    lineRt.setSteps(quartz::app::makeLineSteps(lineDeps));  // 20261031 ZJH 装上按装配器们造的步骤
    lineRt.setResultHub(&lineResults);   // 20261015 ZJH Q13d-T4：作业开关、单次运行等它说齐了
    // 20261015 ZJH Q13a-T4 产线控制服务（设计 §4）：PLC 经一段字块远程启停 / 复位 / 停机，状态码、心跳、错误码照 MERLIC。
    // 机器级配置 config/line_control.json（没有这个文件 = 不启用，今天的行为）。在开机装配之前起：PLC 看得到「启动中」，
    // 开机途中下的命令排在事件循环里、开机完再执行。声明在 lineRt 之后：析构逆序时它先死（先停线程、写停机状态），运行时后死
    quartz::app::LineControlService lineCtl(&lineRt);
    lineCtl.setResultHub(&lineResults);   // 20261015 ZJH Q13d-T6：控制块的结果收件箱挂到汇集器、按清单核结果区预留
    lineCtl.setExposesFn([&solution] { return quartz::vision::collectExposes(solution); });   // 20261015 ZJH Q13d 评审 B-I2：核迭代参数区预留（按方案现取）
    QString strLineCtlProblem;   // 20261015 ZJH 配置坏了 / 起不来的原因（日志 + 顶栏 tooltip）
    bool bLineCtlOn = false;     // 20261024 ZJH P2-a4：控制块起来了没有（「新建配方」框说 PLC 怎么按号换到它）
    bool bLineCtlConfigured = false;   // 20261024 ZJH P2-a4 评审：配置里启用了（与「起来了」分开说）
    int nLineCtlBase = 0;        // 20261024 ZJH P2-a4：控制块基址（字地址）
    {
        quartz::app::LineControlConfig lineCtlCfg;   // 20261015 ZJH 读出来的配置
        QString strLcErr;                            // 20261015 ZJH 原因
        // 20261031 ZJH 读机器级产线控制配置，读坏了不启用
        if (!quartz::app::loadLineControlConfig(quartz::app::lineControlConfigPath(), &lineCtlCfg, &strLcErr)) {
            strLineCtlProblem = strLcErr;            // 20261015 ZJH 配置坏了：不启用（不拦开机；界面照常直接控制）
            QZ_LOGE("产线控制", QStringLiteral("配置读坏了，不启用：%1").arg(strLcErr));  // 20261031 ZJH 记错误日志
        } else if (lineCtlCfg.bEnabled && !lineCtl.start(lineCtlCfg, &strLcErr)) {  // 20261031 ZJH 读成了且启用就起服务，起不来走这一支
            strLineCtlProblem = strLcErr;            // 20261015 ZJH 起不来：不启用
            QZ_LOGE("产线控制", QStringLiteral("起不来，不启用：%1").arg(strLcErr));                  // 20261031 ZJH 记错误日志
        }
        for (const QString& strWarn : lineCtlCfg.lstWarnings) QZ_LOGW("产线控制", strWarn);   // 20261015 ZJH Q13a 评审 B-M3
        bLineCtlConfigured = lineCtlCfg.bEnabled;                           // 20261024 ZJH P2-a4 评审：配置里启用了
        bLineCtlOn = lineCtlCfg.bEnabled && strLineCtlProblem.isEmpty();   // 20261024 ZJH P2-a4：启用了且起来了
        nLineCtlBase = lineCtlCfg.nBase;                                    // 20261024 ZJH P2-a4：基址
        lineRt.setSingleJobTimeoutMs(lineCtlCfg.nSingleJobTimeoutMs);   // 20261015 ZJH Q13d-T6：单次运行超时（不启用控制块时也按它）
    }
    // 20261031 ZJH 服务建好了：填上转发的实际检查
    *pCommCheck = [&lineCtl](const QJsonObject& comm, QString* pErr) { return lineCtl.checkCommConflict(comm, pErr); };
    // 20261018 ZJH Q13e-T3 IO 控制线服务（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R1–R7）：PLC 经数字 I/O 线
    // 单次运行 / 准备配方 / 复位 / 启停，Ready / Error / 结果线照 MERLIC 数字 I/O 插件。机器级配置 config/line_io.json（没有这个文件 = 不启用）；
    // 设备由服务自己经 IO 插件宿主开、全程常驻。同控制块：在开机装配之前起（受控时开机不自动运行）；声明在 lineCtl 之后（先死），ioHost 比它活得久
    quartz::app::LineIoService lineIo(&lineRt, &ioHost);
    lineIo.setResultHub(&lineResults);   // 20261018 ZJH 控制线的结果收件箱挂到汇集器（结果线、ResultState、OK）
    QString strLineIoProblem;   // 20261018 ZJH 配置坏了 / 起不来的原因（日志 + 报警 + 顶栏 tooltip）
    {
        quartz::app::LineIoConfig lineIoCfg;   // 20261018 ZJH 读出来的配置
        QString strLioErr;                     // 20261018 ZJH 原因
        // 20261018 ZJH 读机器级配置（文件不在 = 不启用、返回真）；读坏了走这一支
        if (!quartz::app::loadLineIoConfig(quartz::app::lineIoConfigPath(), &lineIoCfg, &strLioErr)) {
            strLineIoProblem = strLioErr;      // 20261018 ZJH 配置坏了：不启用（不拦开机）
            QZ_LOGE("IO控制线", QStringLiteral("配置读坏了，不启用：%1").arg(strLioErr));   // 20261018 ZJH 日志记原因
        } else if (lineIoCfg.bEnabled && !lineIo.start(lineIoCfg, &strLioErr)) {   // 20261018 ZJH 读成了且启用就起服务；起不来走这一支
            strLineIoProblem = strLioErr;      // 20261018 ZJH 起不来：不启用
            QZ_LOGE("IO控制线", QStringLiteral("起不来，不启用：%1").arg(strLioErr));   // 20261018 ZJH 日志记原因
        }
        for (const QString& strWarn : lineIoCfg.lstWarnings) QZ_LOGW("IO控制线", strWarn);   // 20261018 ZJH 不拦启用的提醒
    }
    *pIoCheck = [&lineIo](const QJsonObject& io, QString* pErr) { return lineIo.checkIoConflict(io, pErr); };   // 20261018 ZJH 服务建好了：填上转发的实际检查
    // 20261020 ZJH Q15a（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md §2、ADR 0039）：通讯插件宿主——
    // plugins/comm 里的插件 + 机器级配置 config/comm_plugins.json 里的实例（没有这个文件 = 没有实例）。插件收事件（状态、作业、结果、错误）、
    // 发动作（来源 Plugin，调用者「插件:<实例名>」）。同控制块与 IO 控制线：在开机装配之前起（运行着的 control 实例算受控来源，开机不自动运行）；
    // 声明在 lineIo 之后（先死），运行时与汇集器比它活得久
    quartz::app::CommPluginHost commHost(&lineRt, &lineResults);
    commHost.loadAll(Paths::pluginsComm());   // 20261020 ZJH 扫一次插件目录（目录不在 = 没部署通讯插件）
    {
        QString strCommErr;   // 20261020 ZJH 配置读不了的原因
        // 20261020 ZJH 配置读坏了：一个实例都不起（不拦开机）；读成了起全部启用的（起不来的进实例日志与程序日志）
        if (!commHost.loadConfig(quartz::app::commPluginsConfigPath(), &strCommErr)) QZ_LOGE("通讯插件", QStringLiteral("配置读坏了，不起实例：%1").arg(strCommErr));
        else commHost.startEnabled();  // 20261031 ZJH 配置读成了：起全部启用的实例
    }
    // 20260927 ZJH ③ P3（试跑真发）：每一次**真的**启动产线之前，先收掉试跑自有的真通道池。开机、运行画面启动、换型启动、
    // 应用到运行、标定重装、从机收推送流程全都经 startAll，挂这一处一次盖住（评审指出逐个启动回调去挂会漏掉应用与标定两条路：
    // 试跑池会与产线池对同一台 PLC 各连一条，串口主站则被试跑池占着 COM 口、产线那条一直重连）。
    // 捕获 editor 的引用是安全的：editor 比 assembler 后构造、先析构，而 main() 在 editor 析构之后不再 startAll
    // 20260930 ZJH P6f：试跑真发的关闭原因分两份——第一个进审计（中文），第二个上提示条（界面语言）
    assembler.setBeforeStartHook([&editor] { editor.resetTrialSend(QStringLiteral("产线启动"), QCoreApplication::translate("quartz::app::main", "产线启动")); });   // i18n: skip
    // 20260907 ZJH U1-b Task 6：下面这一整段（两条 throttle 连接、统计源、两条告警信号、编辑流程入口、编辑器
    // 的三处注入/连接）必须全部排在下面 assembleAndStart() 第一次调用之前——原 main.cpp 里 startAll() 本来就
    // 排在这一整段连线之后，这不是新引入的顺序要求：startAll() 一旦返回，相机/工位线程立刻开始产帧并经
    // bridge.publisher() 发 Qt 信号，DisplayThrottle::flushed 那时若还没接到 window/editor，头几条记录会在
    // "信号发出但没人接"的空档里被 Qt 无声丢弃（emit 时若无已连接的槽，直接什么都不做，不会排队等以后补连）。
    // 现在把「装配三步」（build/bindSolution/setPublisher 那一半）也并进了 assembleAndStart()，若仍在原来的
    // 位置调用它就会连带把 startAll() 一起提前到 window/editor 构造与下面这些连线之前，重新引入这个丢帧窗口——
    // 所以本任务把 window/editor 的构造与全部连线整体挪到 assembleAndStart() 调用点之前，结论与原代码一致，
    // 只是"装配"与"启动"现在是同一次函数调用，没法再插在两者中间
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &throttle, &quartz::ui::DisplayThrottle::onRecord);
    // 20260913 ZJH H2 P2：SPC 接**桥**而不是节流器——节流器每工位只留最新一条、100 ms 刷一次，
    // 线速高于 10 件/秒会丢件，而 SPC 图漏件会少报违规（H2 设计 D-1）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady,
                     window.spcStore(), &quartz::ui::SpcStore::onRecord);
    // 20261109 ZJH CPK 统计 P1：页签「CPK」也接**桥**（来一件加一件；节流器每工位只留最新一条会漏件，同 SPC 的理由）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, window.cpkStore(), &quartz::ui::CpkStore::onRecord);
    {
        // 20261109 ZJH 读库函数：库路径此刻定下（落盘出口在前面已起，数据根 start() 时定下、之后不变），按值抓进去——
        // 函数在页签数据层的后台线程上跑，不碰 persist 对象本身；出口没起来 / 关了写库时路径为空，读库那头说原因
        const QString strCpkDb = persist.dbPath();
        window.cpkStore()->setFetchFn([strCpkDb](const quartz::ui::CpkFetchRequest& req, const std::atomic_bool& bCancel) {
            return quartz::app::fetchCpkRecords(strCpkDb, req, bCancel);   // 20261109 ZJH 只读连接、建在调用线程上
        });
    }
    // 20261011 ZJH Q3-T5：模板节点的连续定位失败也接**桥**（每件都到；节流器每工位只留最新一条，漏一件计数就错）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &window, &quartz::ui::RunWindow::noteTemplateRecord);
    // 20261019 ZJH Q14e（设计 R3 / R5）：函数图「最近 N 件」也接**桥**（每件都到；节流器每工位只留最新一条会漏件）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &window, &quartz::ui::RunWindow::noteTrendRecord);
    // 20261031 ZJH 节流后的显示刷新：运行画面
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &window, &quartz::ui::RunWindow::onFlushed);
    // 20261031 ZJH 节流后的显示刷新：编辑器
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &editor, &quartz::ui::FlowEditController::onFlushed);
    // 20260909 ZJH U1-d Task 6：同一条 flushed 的第三个落点。设置窗口**只记不画**——把同工位的最近一帧记进
    // m_pLastLive 供「抓当前帧」用，画面照旧是它自己那张静态工作图（NodeSetupWindow.h 约定 ②）。窗口不可见时
    // 它自己整条早退，不替一个看不见的窗口钉着相机池块
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &setup, &quartz::ui::NodeSetupWindow::onFlushed);
    // 20260905 ZJH S2-b Task 4：统计源与两个告警信号在这里接上——窗口不认识 SolutionAssembler/AlarmBridge 的
    // 具体来处，组合根（这个函数）负责把三层粘起来，同 window.setRunControl 那三个 lambda 一样的分层要求。
    // alarmBridge 声明早于 window（见上方"声明顺序即生命周期契约"注释），两个 connect 放在 window 构造之后、
    // show() 之前没有生命周期风险
    window.setStatsProvider([&assembler] { return assembler.collectStats(); });
    // 20260925 ZJH B3（Ruling B3）：通信链路的只读查询。界面线程每秒问一次；CommPool 的重建也在界面线程
    //（换型 / 应用拓扑），两者不会并发，所以这里不加锁也不会读到半截的池
    window.setCommLinksProvider([&assembler] {
        QVector<quartz::ui::CommLinkInfo> vec;  // 20261031 ZJH 交回的链路清单
        const quartz::comm::CommPool& pool = assembler.commPool();  // 20261031 ZJH 装配器手上的通道池
        for (const QString& strName : pool.channelNames()) {        // 20261031 ZJH 逐个通道
            const quartz::comm::ICommChannel* pCh = pool.channel(strName);  // 20261031 ZJH 按名取通道
            if (!pCh) continue;  // 20261031 ZJH 取不到：跳过
            quartz::ui::CommLinkInfo info;  // 20261031 ZJH 一条链路信息
            info.strName = strName;         // 20261031 ZJH 通道名
            const quartz::comm::LinkState st = pCh->state();  // 20261031 ZJH 此刻的连接状态
            // 20261031 ZJH 已连 2、连接中 1、断开 0
            info.nState = st == quartz::comm::LinkState::Connected ? 2 : (st == quartz::comm::LinkState::Connecting ? 1 : 0);
            // 重连次数只有主站通道有（从站是等对方来连，谈不上重连）
            if (const auto* pMaster = dynamic_cast<const quartz::comm::MasterChannel*>(pCh)) info.nRetry = pMaster->retryCount();
            vec.push_back(info);  // 20261031 ZJH 收进清单
        }
        return vec;               // 20261031 ZJH 交回
    });
    // 20261031 ZJH 相机断线 / 恢复：运行画面给对应工位挂告警，底栏相机格跟着刷新
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::cameraLinkChanged, &window, &quartz::ui::RunWindow::onCameraLinkChanged);
    // 20261031 ZJH 看门狗报警：运行画面底栏提示哪个线程静默了多久
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::watchdogAlarm, &window, &quartz::ui::RunWindow::onWatchdogAlarm);
    // 20260915 ZJH M3-T5：报警中心的四路来源 + 交给窗口（面板订阅、底栏提示）。记录流接**桥**（与 SPC 同一条理由：
    // 节流器会漏件，连续 NG 计数漏一件就错）；SPC 违规的 SpcKey 在这里拆成三段字符串，适配层不反向依赖 09界面/统计
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &alarmCenter, &quartz::ui::AlarmCenter::onRecord);
    // 20261021 ZJH HC13-P3（设计 R3-3）：相机采集侧丢帧（池借不到 / 采集队列满）帧根本没建出来，工位看不见、出不了漏检记录——
    // 每秒看一次各相机这两项的累计数，有增量就报。重装之后计数从 0 起（比上一次小）：只换基准、不报
    static QHash<QString, quint64> s_mapCamLost;   // 20261021 ZJH 相机名 → 上一次看到的「池借不到 + 采集队列满」累计数（只在界面线程读写）
    QTimer cameraLossTimer;                         // 20261021 ZJH 每秒一次（比 assembler、alarmCenter 晚声明：先析构）
    // 20261031 ZJH 每秒看一次各相机采集侧丢帧的累计数，有增量就报警
    QObject::connect(&cameraLossTimer, &QTimer::timeout, [&assembler, &alarmCenter] {
        const quartz::vision::RuntimeStats rs = assembler.collectStats();   // 20261021 ZJH 生命周期动作中回快照（增量为 0，不误报）
        QHash<QString, quint64> mapNow;                                     // 20261021 ZJH 这一次的
        for (const quartz::vision::CameraStats& cs : rs.cameras) {          // 20261031 ZJH 逐台相机
            const quint64 nLost = cs.nPoolStarved + cs.nSpscDropped;        // 20261021 ZJH 采集侧丢的
            mapNow.insert(cs.strName, nLost);  // 20261031 ZJH 记下这一次的累计数
            const auto it = s_mapCamLost.constFind(cs.strName);            // 20261021 ZJH 上一次
            if (it != s_mapCamLost.constEnd() && nLost > it.value()) alarmCenter.onCameraLoss(cs.strName, nLost - it.value());   // 20261021 ZJH 有增量才报
        }
        s_mapCamLost = mapNow;   // 20261021 ZJH 换基准（新相机 / 重装后归零的都从这一次起算）
    });
    cameraLossTimer.start(1000);  // 20261031 ZJH 1 秒一拍
    // 20261031 ZJH 相机链路变化进报警中心
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::cameraLinkChanged, &alarmCenter, &quartz::ui::AlarmCenter::onCameraLink);
    // 20261031 ZJH 看门狗报警进报警中心
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::watchdogAlarm, &alarmCenter, &quartz::ui::AlarmCenter::onWatchdog);
    // 20261031 ZJH SPC 判异进报警中心：拆成工位、节点、检查项与穴位
    QObject::connect(window.spcStore(), &quartz::ui::SpcStore::violation, &alarmCenter,
                     [&alarmCenter](const quartz::ui::SpcKey& key, int nRule, quint64 nPartNo) {
                         alarmCenter.onSpcViolation(key.strStation, key.strNode, key.strItem, nRule, nPartNo, key.nCavity);   // 20260928 ZJH ⑤b P7：带穴位
                     });
    window.setAlarmCenter(&alarmCenter);  // 20261031 ZJH 交给窗口：面板订阅、底栏提示
    // 20260929 ZJH M9 C6b：报警中心有未确认的报警 → 塔灯报警（没配塔灯时装配器什么都不做）。确认完才撤——塔灯是给人看的，要等人来确认
    QObject::connect(&alarmCenter, &quartz::ui::AlarmCenter::changed, &alarmCenter, [&assembler, &alarmCenter] {
        assembler.setTowerAlarm(QStringLiteral("alarm"), alarmCenter.activeCount() > 0);  // 20261031 ZJH 有未确认的报警就亮塔灯报警，确认完才撤
    });
    window.setLogSnapshotFn([] { return quartz::foundation::Logger::instance().ringSnapshot(); });  // 20261031 ZJH 运行画面的日志页取环形快照
    // 20260915 ZJH M3-T4：历史接**桥**（全量）——列表漏件比 SPC 漏件更显眼（"我明明看到 NG 了，列表里没有"）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &historyStore, &quartz::ui::HistoryStore::onRecord);
    window.setHistoryStore(&historyStore);  // 20261031 ZJH 交给运行画面的历史页
    // 20260915 ZJH M3-T3：图集面板 → 批跑执行器。20261027 ZJH P2-h4：双击一行原来在这里拿那张图开节点设置窗口；
    // 现在在主窗口里就地做（RunWindow::openImageSetItem：编辑区选中工具、按这张图试跑），这里只接批跑
    window.setImageSetSupport(&batchRunner);
    // 20260926 ZJH P3 复查 R11：换型时若图集批次还在跑，它跑完的统计属于**旧配方**——R8 在换型时清掉了统计，
    // 这条在途批次跑完又会把旧产品的实测灌回新配方（总表与判定页据此「按图集」定限）。换型处置真时置这个标记并
    // cancel，两个 finished 处理器看到标记就整批丢掉并清标记；面板在批次跑着时不给再起一批，不会误吞下一批
    bool bBatchStale = false;
    // 20260915 ZJH M3-T3 第四项：一批跑完 → 按检查项统计 → 交给设置窗口的判定页（「按图集」按极值 ± 边距 定上下限）
    QObject::connect(&batchRunner, &quartz::ui::BatchRunner::finished, &setup,
                     [&](const QVector<quartz::ui::BatchItemResult>& vecResults, bool) {
                         if (bBatchStale) return;   // 旧配方的批次：不喂（标记由下面主窗口那条处理器清，它排在后面）
                         // 20261031 ZJH 统计这一批，交给设置窗口的判定页
                         setup.setImageSetStats(batchRunner.station(), quartz::ui::imageSetStats(batchRunner.station(), vecResults));
                     });
    // 20260925 ZJH B8：同一份统计也交给主窗口——调机态「④ 判定」上下限总表的实测列优先用它
    QObject::connect(&batchRunner, &quartz::ui::BatchRunner::finished, &window,
                     [&](const QVector<quartz::ui::BatchItemResult>& vecResults, bool) {
                         if (bBatchStale) { bBatchStale = false; return; }   // 同上；两条处理器按连接顺序跑，这条在后，由它清标记
                         // 20261031 ZJH 统计这一批，交给主窗口的上下限总表
                         window.setImageSetStats(batchRunner.station(), quartz::ui::imageSetStats(batchRunner.station(), vecResults));
                     });
    // 20260907 ZJH U1-b Task 6：TopBar「编辑流程」按钮真正接上编辑器——U1-a 那句"编辑器将在下一切片提供"的
    // 占位提示到此结束。带上运行画面当前选中的工位/节点，编辑器据此决定该开哪个工位、要不要连带选中一个节点
    QObject::connect(&window, &quartz::ui::RunWindow::editFlowRequested, &editor, [&] {
        // 20260922 ZJH **窗口收敛第②步（D1）**：编辑器不再作为独立窗口弹出。
        // 它的部件已经被运行画面的调机态接管（下面 setFlowEditor），本对象退化成不露面的控制器，
        // show() 它只会弹出一个空壳。这里只把"要编哪个工位、要不要连带选中一个节点"告诉它；
        // 真正让用户看到编辑区的是「生产/调机」那个开关，而按钮本身已经只在调机态可见
        editor.openStation(window.currentStation(), window.currentNode());
    });
    // 20260922 ZJH 窗口收敛第②步：把编辑器的部件交给运行画面去摆（B 布局）。
    // **必须排在两者都构造完之后**；它内部会 reparent 一次并 setPanelsDetached(true)
    window.setFlowEditor(&editor);
    editor.setAdvancedSetupAvailable(true);   // 20261027 ZJH P2-h4（裁定 h-10）：有节点设置窗口——工作区露「更多设置…」
    // 20261027 ZJH A3-a3b：样本库——最近的生产图（本工位、本配方，新到旧，带判定）与挑图专用批跑器
    editor.setSampleSupport([&persist, &solution](const QString& strStation, int nMax, bool bNgOnly, QString* pWhy) {
        QVector<quartz::ui::FlowEditController::SampleSource> out;  // 20261031 ZJH 交回的样本清单
        const QString strDb = persist.dbPath();                     // 20261031 ZJH 记录库文件，出口没起时为空
        if (strDb.isEmpty()) {  // 20261031 ZJH 库没开：说出来
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "记录库没开（存储设置里关了写库，或落盘出口没起来）");  // 20261031 ZJH 说明原因
            return out;         // 20261031 ZJH 交回空清单
        }
        QString strErr;         // 20261031 ZJH 查询失败的原因
        // 20261027 ZJH 评审 I8：挑 NG 时按库里的 NG 取（NG 率低时整批按判定滤可能一张都没有）
        const QVector<quartz::app::RecentImage> vec = quartz::app::listRecentImages(strDb, persist.status().strDataRoot, strStation, solution.strName, nMax, bNgOnly, &strErr);
        // 20261031 ZJH 逐张收进样本，带判定
        for (const quartz::app::RecentImage& r : vec) {
            if (r.strOrigin == QLatin1String("sim")) continue;   // 20261027 ZJH 评审 I8：仿真出的图不是真来料，不进样本
            out.push_back({r.strPath, r.bOk});                   // 20261031 ZJH 收进路径与判定
        }
        if (vec.isEmpty() && !strErr.isEmpty() && pWhy) *pWhy = strErr;  // 20261031 ZJH 一张没有且有错误：交回原因
        return out;             // 20261031 ZJH 交回样本
    // 20261031 ZJH 挑图专用批跑器：第一次用时才建
    }, [&pSampleRunner, &registry, &solution, &fnTrialDryRunForSamples] {
        if (!pSampleRunner) {   // 20261027 ZJH 第一次挑：建、接上试跑一律拦下与工位标定（同图集批跑）
            pSampleRunner = std::make_unique<quartz::ui::BatchRunner>(registry);  // 20261031 ZJH 建批跑器
            if (fnTrialDryRunForSamples) pSampleRunner->setTrialDryRunProvider(fnTrialDryRunForSamples);  // 20261031 ZJH 试跑一律拦下、不真发
            // 20261031 ZJH 按当前方案查工位的标定文件
            pSampleRunner->setCalibrationProvider([&solution](const QString& strStation) {
                const quartz::vision::StationDef* pDef = solution.station(strStation);                    // 20261031 ZJH 方案里的这个工位
                return pDef ? pDef->strCalibration : QString();  // 20261031 ZJH 有就给标定文件，否则空
            });
            // 20261111 ZJH P4：各相机的标定也抄进请求
            pSampleRunner->setCalibrationFiller([&solution](const QString& strStation, quartz::ui::LocalRunRequest* pReq) {
                if (const quartz::vision::StationDef* pDef = solution.station(strStation)) quartz::ui::applyStationCalibration(pReq, *pDef);
            });
        }
        return pSampleRunner.get();  // 20261031 ZJH 交回批跑器
    });
    // 20261027 ZJH A4：训练件——本机训练只在停线时（产线在跑 = 运行中 / 单次运行）、工程与交付包放 train/ 下、改了姊妹项目路径就换命令行
    {
        quartz::ui::FlowEditController::TrainSupport ts;  // 20261031 ZJH 训练件
        ts.pRunner = &trainRunner;                        // 20261031 ZJH 训练执行器
        // 20261031 ZJH 产线在跑才算忙：连续运行或单次运行
        ts.fnLineRunning = [&lineRt] {
            // 20261031 ZJH 两种运行态之一就是在跑
            return lineRt.state() == quartz::vision::LineState::Running || lineRt.state() == quartz::vision::LineState::SingleExecution;
        };
        ts.fnLocalWorkRoot = [] { return quartz::foundation::Paths::root() + QStringLiteral("/train/projects"); };  // 20261031 ZJH 本机训练工程放程序根的 train/projects
        ts.fnPackageRoot = [] { return quartz::foundation::Paths::root() + QStringLiteral("/train/packages"); };    // 20261031 ZJH 交付包放 train/packages
        // 20261031 ZJH 改了姊妹项目路径：换训练命令行，空就卸掉
        ts.fnSisterExeChanged = [&trainRunner](const QString& strExe) {
            // 20261031 ZJH 路径空给空，否则建一个调外部进程的命令行
            trainRunner.setCli(strExe.isEmpty() ? nullptr : std::make_shared<quartz::ui::ProcessSisterCli>(strExe));
        };
        editor.setTrainSupport(ts);  // 20261031 ZJH 交给编辑器
    }
    // 20261027 ZJH A4-4：启动闸——本机正在训练时六路启动命令同一句拒因、开机自动运行 / 重装后起 / 换型后恢复都停在就绪（开机之前接上）
    lineRt.setStartGate([&trainRunner](QString* pWhy) { return !trainRunner.blocksProduction(pWhy); });
    // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」（设计 docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md §7）。
    // 控制器在这里建、页面交给窗口去摆（页面认窗口作父、随窗口销毁；控制器是栈对象，先于窗口析构，页面持 QPointer 不悬空）。
    // 20261102 ZJH 决定 U2 删 BV：原来在这里建的 BV 模板编辑器（模板页判 BV 节点、取图变换只读）随 BV 删除
    quartz::ui::TemplatePageHooks tplHooks;  // 20261031 ZJH 交给模板制作页控制器的钩子
    // 20261011 ZJH 最近的生产图：记录库只读查询（本工位、本配方，新到旧）；落盘出口没起来时给空表（回测只核训练图）
    tplHooks.fnRecentImages = [&persist, &solution](const QString& strStation, int nMax, bool bNgOnly) {
        quartz::ui::RecentSamples out;       // 20261031 ZJH 交回模板页的样本清单
        const QString strDb = persist.dbPath();  // 20261031 ZJH 记录库文件，出口没起时为空
        if (strDb.isEmpty()) {   // 20261011 ZJH Q2c 评审 F13：库没开，说出来
            out.strProblem = QCoreApplication::translate("quartz::app::main", "记录库没开（存储设置里关了写库，或落盘出口没起来）");  // 20261031 ZJH 说明原因
            return out;          // 20261031 ZJH 交回空清单
        }
        QString strErr;          // 20261031 ZJH 查询失败的原因
        // 20261031 ZJH 只读查本工位、本配方最近的生产图
        const QVector<quartz::app::RecentImage> vec = quartz::app::listRecentImages(strDb, persist.status().strDataRoot, strStation, solution.strName, nMax, bNgOnly, &strErr);
        // 20261031 ZJH 逐张收路径，并数回放图
        for (const quartz::app::RecentImage& r : vec) {
            out.lstPaths << r.strPath;  // 20261031 ZJH 收进路径清单
            if (r.strOrigin != QLatin1String("camera")) ++out.nReplay;   // 20261011 ZJH 回放 / 仿真图（不是相机拍的）
        }
        if (vec.isEmpty() && !strErr.isEmpty()) out.strProblem = strErr;   // 20261011 ZJH 库打不开
        return out;  // 20261031 ZJH 交回
    };
    // 20261101 ZJH P1-1（用户 11-01「点进去就有图，不用每次跑一帧」）：「当前帧」改问工位的调机当前图——编辑器预览条那一帧（编辑器正看着这个工位时）
    // 与运行格子的帧取新的，都没有且图像源读盘时直接读图像源的图（不开线、不动相机）。原来只问运行格子，没开过线就是空的
    // 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：改问编辑器的**调机图**——
    // ① 本次调机里钉的 → ② 图像源记下的 → ③ setupImageOf（同上那条规则）。同一张图贯穿：编辑器试跑的、模板页建模的是同一张
    // 20261106 ZJH 现场简化 P4：给一个工位的相机抓一帧（不钉、不动平台）——六步页卡上的「拍」（拍回来钉成调机图）与模板页「测试」（拍回来只看）共用。
    // 产线在跑：不抢检测取流，给它最近一帧（bFromLine 真）；停着：开预览抓第一帧、退预览（兜底 3 s，曝光长时放宽）。
    // fnDone 在界面线程上回（认编辑器：它先没了就不回）；空帧 + 原因 = 到时没出图。交回假 = 拍不了（*pErr 说原因）
    auto fnGrabCameraFrame = [&solution, &assembler, &editor, &window](const QString& strSt, const QString& strCam,
                                                                        std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone,
                                                                        QString* pErr) -> bool {
        if (assembler.started()) {                                                      // 20261104 ZJH 产线在跑：不抢检测取流，给最近一帧
            const quartz::abi::FramePtr pLatest = window.latestFrame(strSt);            // 20261104 ZJH 最近一帧
            if (!pLatest || !pLatest->hoImage.IsInitialized()) {                        // 20261104 ZJH 还没拍过
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "产线在跑，「%1」还没拍过：等它拍一次（或先停线再拍）").arg(strSt);
                return false;                                                           // 20261104 ZJH 不拍
            }
            // 20261104 ZJH 下一拍再回报（与停线那一路一样是异步：调用方先记下「在拍」）；评审 L3：认编辑器（它先没了就不回）
            QTimer::singleShot(0, &editor, [pLatest, fnDone] {
                if (fnDone) fnDone(pLatest, QString(), true);
            });
            return true;                                                                // 20261104 ZJH 开始了
        }
        // 20261104 ZJH 停着：相机预览单抓一帧。bGot 在相机取流线程上抢（只投第一帧），收尾只在界面线程上做一次
        struct GrabState {
            std::atomic<bool> bGot{false};   // 20261104 ZJH 第一帧投出去了
            bool bDone = false;              // 20261104 ZJH 收过尾（界面线程）
        };
        auto pState = std::make_shared<GrabState>();                                    // 20261104 ZJH 回调与兜底定时器共用
        // 20261104 ZJH 收尾：退预览、回报（空帧 = 兜底到点没出图）
        auto pFinish = std::make_shared<std::function<void(const quartz::abi::FramePtr&)>>(
            [pState, &assembler, strCam, fnDone](const quartz::abi::FramePtr& pFrame) {
                if (pState->bDone) return;                                              // 20261104 ZJH 收过了（帧与兜底只认先到的）
                pState->bDone = true;                                                   // 20261104 ZJH 记下
                QString strEndErr;                                                      // 20261104 ZJH 退预览的原因（停线时退了相机就停着，不用管）
                assembler.endPreview(strCam, &strEndErr);                               // 20261104 ZJH 退预览
                if (!fnDone) return;
                if (!pFrame) {                                                          // 20261104 ZJH 兜底到点
                    fnDone(quartz::abi::FramePtr(), QCoreApplication::translate("quartz::app::main", "相机「%1」到时没出图：看相机连接、触发与光源").arg(strCam), false);
                    return;                                                             // 20261104 ZJH 收完
                }
                fnDone(pFrame, QString(), false);                                       // 20261106 ZJH 交回这一帧
            });
        QString strErr;                                                                 // 20261104 ZJH 起不了预览的原因
        // 20261104 ZJH 回调在相机取流线程上：只抢第一张有像素的帧，投回界面线程收尾
        const bool bStarted = assembler.beginPreview(strCam, [pState, pFinish, &editor](const quartz::abi::FramePtr& pFrame) {
            if (!pFrame || !pFrame->hoImage.IsInitialized()) return;                    // 20261104 ZJH 空帧不算
            if (pState->bGot.exchange(true)) return;                                    // 20261104 ZJH 已经投过一张
            QMetaObject::invokeMethod(&editor, [pFinish, pFrame] { (*pFinish)(pFrame); }, Qt::QueuedConnection);   // 20261104 ZJH 回界面线程（评审 L3：认编辑器）
        }, &strErr);
        if (!bStarted) {                                                                // 20261104 ZJH 相机不在 / 正在预览 / 打不开
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "相机「%1」拍不了：%2").arg(strCam, strErr);
            return false;                                                               // 20261104 ZJH 不拍
        }
        // 20261104 ZJH 兜底时限：3 s，曝光长时按两倍曝光 + 1 s 放宽（评审 L4：曝光框上限 10 s）
        bool bExpoOk = false;                                                           // 20261104 ZJH 方案里写没写曝光
        const double dExpoUs = quartz::ui::solutionCameraFeature(solution, strCam, QStringLiteral("ExposureTime")).toDouble(&bExpoOk);   // 20261104 ZJH 方案里的曝光
        const int nWaitMs = std::max(3000, bExpoOk ? static_cast<int>(dExpoUs / 1000.0 * 2.0) + 1000 : 0);   // 20261104 ZJH 等多久
        QTimer::singleShot(nWaitMs, &editor, [pFinish] { (*pFinish)(quartz::abi::FramePtr()); });   // 20261104 ZJH 兜底（评审 L3：认编辑器）
        return true;                                                                    // 20261104 ZJH 开始了
    };
    // 20261106 ZJH 现场简化 P4 模板页「测试」拍一张：相机来源才拍（读盘来源、没相机交回假：页上用眼前这张）；不钉调机图、不改方案，所以不要调机态 / 权限
    tplHooks.fnGrabFrame = [&solution, fnGrabCameraFrame](const QString& strSt, std::function<void(const quartz::abi::FramePtr&, const QString&)> fnDone, QString* pErr) -> bool {
        const quartz::vision::StationDef* pDef = solution.station(strSt);   // 20261106 ZJH 方案里的工位
        if (!pDef) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案里没有工位「%1」").arg(strSt);
            return false;
        }
        const quartz::vision::FrameSourceKind eKind = quartz::vision::frameSourceOf(*pDef).kind;   // 20261106 ZJH 图从哪来
        if (eKind == quartz::vision::FrameSourceKind::File || eKind == quartz::vision::FrameSourceKind::Folder) {   // 20261106 ZJH 读盘来源：不拍
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "图像源读的是图片文件，不用拍");
            return false;
        }
        const QString strCam = pDef->lstCameras.value(0);   // 20261106 ZJH 它的相机
        if (strCam.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "「%1」没配相机").arg(strSt);
            return false;
        }
        return fnGrabCameraFrame(strSt, strCam, [fnDone, strCam](const quartz::abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine) {
            if (!fnDone) return;
            if (!pFrame) fnDone(pFrame, strWhyNot);   // 20261106 ZJH 没拍到：说原因
            else fnDone(pFrame, bFromLine ? QCoreApplication::translate("quartz::app::main", "产线在跑，用的是最近一帧")
                                          : QCoreApplication::translate("quartz::app::main", "相机「%1」现拍").arg(strCam));
        }, pErr);
    };
    tplHooks.fnSetupImage = [&editor](const QString& strStation) {
        // 20261101 ZJH 编辑器是栈对象（先于本钩子的使用者构造、晚于它析构），按引用捕获
        return editor.setupImageFor(strStation);
    };
    // 20261102 ZJH 钉图 P1：模板页的「从文件打开…」「上一张 / 下一张」换的是工位的调机图（编辑器写进配方、在新图上跑一遍）
    tplHooks.fnPinSetupImage = [&editor](const QString& strStation, const QString& strFile, QString* pWhy) {
        return editor.pinSetupImageFile(strStation, strFile, pWhy);   // 20261102 ZJH 编辑器不在这个工位时交回假、说原因（页上退回只看这张）
    };
    // 20261102 ZJH 钉图 P1：编辑器「用最新一帧」与进工位定调机图要运行格子帧（窗口先于编辑器构造、晚于它析构，按引用捕获）
    editor.setRunFrameProvider([&window](const QString& strStation) { return window.currentFrame(strStation); });
    // 20261102 ZJH 钉图 P1：编辑器「从文件打开…」的选文件框（图片过滤同图像源的「图片路径」）
    editor.setPickSetupImageFn([&window](const QString& strStartDir) {
        // 20261102 ZJH 模态框，交回绝对路径；取消交回空
        return QFileDialog::getOpenFileName(&window, QCoreApplication::translate("quartz::app::main", "选一张图当调机图"), strStartDir,
                                            QCoreApplication::translate("quartz::app::main", "图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
    });
    // 20261101 ZJH P1-2：「从文件打开…」的选文件框（图片过滤同图像源的「图片路径」）
    tplHooks.fnPickImageFile = [&window](const QString& strStartDir) {
        // 20261101 ZJH 模态框，交回绝对路径；取消交回空
        return QFileDialog::getOpenFileName(&window, QCoreApplication::translate("quartz::app::main", "选一张图"), strStartDir,
                                            QCoreApplication::translate("quartz::app::main", "图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
    };
    tplHooks.fnPermitEdit = [] { return quartz::ui::PermGuard::instance().require(quartz::ui::Capability::EditParams); };   // 20261011 ZJH 改参数权限
    tplHooks.fnUser = [] { return quartz::foundation::Audit::user(); };   // 20261011 ZJH 版本里记谁
    tplHooks.fnMakeEvaluator = [&registry] {   // 20261011 ZJH 专用执行器（不与编辑器、图集那两个共用）
        return std::unique_ptr<quartz::ui::ITemplateEvaluator>(std::make_unique<quartz::ui::LocalTemplateEvaluator>(registry));  // 20261031 ZJH 每次新建一个本地模板评估器
    };
    tplHooks.strRecipesDir = quartz::foundation::Paths::recipes();  // 20261031 ZJH 方案库目录
    // 20261011 ZJH Q3-T5：模板状态行的来源（同模板制作页的列法与版本口径；读版本库）——A 面模板状态面板与看板「当前品种的模板」共用
    // 20261015 ZJH Q12c-T3：模板状态改给快照来源——界面线程只抄方案（不碰盘），版本库在模板状态服务的后台线程上读（原来每 5 s 在界面线程整份读）
    // 20261102 ZJH 决定 U2 删 BV：快照不再带品种（原来末尾的 -1 = 不分品种）
    window.setTemplateStatusSnapshotFn([&solution, &registry] { return quartz::ui::templateStatusSnapshot(solution, registry, quartz::foundation::Paths::recipes()); });
    quartz::ui::TemplatePageController tplCtl(solution, registry, tplHooks);  // 20261031 ZJH 模板制作页控制器，持方案、注册表与钩子
    window.setTemplatePage(new quartz::ui::TemplatePage(&tplCtl));            // 20261031 ZJH 页面交给运行画面，由窗口作父
    // 20261011 ZJH Q2c 评审 F17：模板页写了参数 → 运行画面、编辑器、设置窗口重读。键给空：一次改了好几个键（同设置窗口训练那一路）。
    // 各接各的（接收方生命期各自独立）（20261102 ZJH 删 BV：原来还管「BV 模板条按写回目标重摆」「不触发 BV 写回」）
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::paramsWritten, &window, [&window](const QString&, const QString&) { window.refreshParams(); });
    // 20261031 ZJH 模板页写了参数：编辑器重读，键给空
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::paramsWritten, &editor,
                     [&editor](const QString& strStation, const QString& strNode) { editor.onExternalParamCommitted(strStation, strNode, QString()); });
    // 20261031 ZJH 模板页写了参数：节点设置窗口重读
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::paramsWritten, &setup, [&setup](const QString&, const QString&) { setup.refreshParams(); });
    // 20261106 ZJH 现场简化 P4：重算「Mark 训没训」缓存（PLC 发标定前核的那份，见装配器那一段）。合并 300 ms：撤销栈拖滑块时一拍一变，不用每拍整份重列
    QTimer markCacheTimer;
    markCacheTimer.setSingleShot(true);   // 20261106 ZJH 一批变化算一次
    markCacheTimer.setInterval(300);      // 20261106 ZJH 合并窗口
    QObject::connect(&markCacheTimer, &QTimer::timeout, [&solution, &registry, pMarkCache] {
        QHash<QString, bool> map = quartz::ui::trainedNodeMap(solution, registry, quartz::foundation::Paths::recipes());   // 20261106 ZJH 锁外算（会读盘上模型文件）
        // 20261109 ZJH 对位 Mark 工具链（评审重要 6）：Mark 那一格并上链上工具（二次匹配要训过；几何工具不训、按训过算）——
        // PLC 发标定前门里只问 Mark，链上二次匹配没训会让平台白走一趟
        for (const quartz::vision::StationDef& st : std::as_const(solution).stations) {
            quartz::assembly::AssemblyDef def;   // 20261109 ZJH 装配定义
            if (!quartz::vision::isAssemblyStation(st) || !quartz::assembly::assemblyDefOf(st, &def, nullptr)) continue;
            for (const quartz::assembly::AsmPosition& p : def.vecPositions) {
                const QString strPosSt = quartz::assembly::positionStationOf(st.strName, p);   // 20261109 ZJH 位置工位
                const quartz::vision::StationDef* pPos = std::as_const(solution).station(strPosSt);
                if (!pPos) continue;
                const QString strKey = quartz::ui::trainedNodeKey(strPosSt, p.strMarkNode);   // 20261109 ZJH Mark 那一格
                bool bTrained = map.value(strKey, true);
                for (const QString& strTool : quartz::assembly::asmMarkChainTools(pPos->flow, p.strMarkNode).mid(1)) {
                    bTrained = bTrained && map.value(quartz::ui::trainedNodeKey(strPosSt, strTool), true);   // 20261109 ZJH 不在清单里 = 不拦
                }
                map.insert(strKey, bTrained);
            }
        }
        QMutexLocker lock(&pMarkCache->mutex);   // 20261106 ZJH 换上
        pMarkCache->map.swap(map);
    });
    // 20261106 ZJH 训练 / 撤回 / 写参数（模板页）、撤 / 重做换回方案、换配方（reset）之后都重算
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::paramsWritten, &markCacheTimer, [&markCacheTimer](const QString&, const QString&) { markCacheTimer.start(); });
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::trainFinished, &markCacheTimer, [&markCacheTimer](bool) { markCacheTimer.start(); });
    // 20261109 ZJH 对位 Mark 工具链改了（加 / 删二次匹配）：也重算
    QObject::connect(&editor, &quartz::ui::FlowEditController::markChainChangedFor, &markCacheTimer, [&markCacheTimer](const QString&) { markCacheTimer.start(); });
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::restoredByUndo, &markCacheTimer, qOverload<>(&QTimer::start));
    QObject::connect(&tplCtl, &quartz::ui::TemplatePageController::solutionReset, &markCacheTimer, qOverload<>(&QTimer::start));
    QObject::connect(&undoSession, &quartz::ui::UndoSession::changed, &markCacheTimer, qOverload<>(&QTimer::start));
    markCacheTimer.start();   // 20261106 ZJH 开机算一次（事件循环起来后）
    // 20261011 ZJH Q2c-T11：方案保护的界面闸（ADR 0009）。认的是组合根这一份方案（换型时内容整体换掉，闸跟着看新的）；
    // 进调机态、生产态开模板设置、配方对比 / 推送前问口令（20261102 ZJH 删 BV：「改 BV 模板」那一处随之删除）。栈对象排在窗口之后：先于窗口析构，窗口持 QPointer
    quartz::ui::SolutionGate solutionGate(solution);
    window.setSolutionGate(&solutionGate);  // 20261031 ZJH 交给运行画面，窗口持弱指针
    // ================= 20260922 ZJH 配方层 P4：从机跟着主机换配方 =================
    // 用户 09-22 追加：「**从机也要用配方切换**」。架构设计 §8.2 的裁定是「主机 = 方案文件唯一真值 /
    // 从机 = 缓存本机工位那一份带版本戳」「换型：主机有、从机无」，所以正解是**主机下发、从机跟随**，
    // 不是给从机也做一套换型界面。
    //
    // 这里接的是从机那一半：收到主机推来的流程之后干什么。`src/05主从/README.md` 自认
    // 「缺的仍是『谁去调 pushFlow』——生产代码里一处都没有」，主机那一半在下面的 recipeChanged 里。
    //
    // 干的事与编辑器「应用到运行」**逐字同一套**：改方案 → 停机 → 重装 → 重启。
    // 不另写一套的理由与 LocalExecutor 头注释里说的一样：重装配要停工位、重建相机、重配通道池，
    // 抄第二遍必然与这一份走歪
    linkAsm.setFlowApply([&](const QString& strStation, const QByteArray& flowJson,
                             quint32 /*nFlowVersion*/, QString* pErr) {
        // 20260922 ZJH 版本戳没用到：SlaveAgent 推成功后会**从推来的那份自己重算**指纹
        // （HC10 既有行为），比信主机报来的那个数更可靠——万一两边算法版本不同，自己算的才是实情
        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &parseErr);                    // 20261031 ZJH 解析推来的 JSON
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {                       // 20261031 ZJH 解析失败或不是对象：拒收
            if (pErr) *pErr = QStringLiteral("主机推来的流程不是合法 JSON：%1").arg(parseErr.errorString());   // 20260930 ZJH P6f：回给主机的应答（走网络），照旧中文（i18n: skip）
            return false;  // 20261031 ZJH 拒收
        }
        quartz::vision::Flow flow;  // 20261031 ZJH 解出来的流程
        QString strFlowErr;         // 20261031 ZJH 流程读不进的原因
        if (!flow.fromJson(doc.object(), &strFlowErr)) {  // 20261031 ZJH 按流程格式读，失败就拒收
            if (pErr) *pErr = QStringLiteral("主机推来的流程读不进来：%1").arg(strFlowErr);   // 回给主机的应答（i18n: skip）
            return false;           // 20261031 ZJH 拒收
        }
        // ================= 20260922 ZJH 这里有过一个会打死进程的错，记下来 =================
        // 本回调是被 **链路线程** 调用的（LinkWorker 收帧 → SlaveAgent::dispatch →
        // handlePushFlow → LocalExecutor::pushFlow → 这里），中间一次线程跳转都没有。
        // 第一版在这里直接写了 linkAsm.stop() + assembleAndStart ——
        // 那等于**在链路线程里停掉链路线程自己**：QThread::wait 自等必然失败，宿主随后
        // terminate() 把当前线程打死，而 SlaveAgent 正好在自己的回调里被析构。
        // 复审查出来的，本机复现不了（要真的两台机），但它是确定会发生的，不是"理论上可能"。
        //
        // 所以改成：**本线程只做校验，真正的重装配投到主线程去做**。
        // 为什么是 Queued 而不是 BlockingQueued：后者会死锁——主线程跑 assembleAndStart 时
        // 第一句就是 linkAsm.stop()，它要等链路线程退出，而链路线程正卡在这里等主线程返回。
        //
        // 20260922 ZJH 原来遗留的一处不精确：SlaveAgent::handlePushFlow 在 pushFlow 返回 true 的**当下**就把本站指纹改成新的，
        // 而这里 true 的语义是「收下了，稍后应用」——从收下到真正装完，从机报的是新指纹、跑的还是旧流程，
        // 这期间的记录会被主机当成新配方的结果收下。20261015 ZJH Q13a 评审 A-C2：产线运行时忙时要等忙完才装（可达十几秒），
        // 这个窗口被放大了，现在修掉——LinkAssembler 注入了本回调时让 SlaveAgent 收下推送不改指纹（Config::bFlowVersionOnPush），
        // 真装上之后由 buildSlave 按方案登记；装上之前旧流程的记录盖着旧指纹，主机按「方案不一致」丢弃（换型窗口内不停线）。
        QString strFlowErr2;
        if (!quartz::vision::Flow::validate(flow, &registry, &strFlowErr2)) {       // 20261031 ZJH 用算子注册表校验流程
            if (pErr) *pErr = QStringLiteral("主机推来的流程没通过校验：%1").arg(strFlowErr2);   // 回给主机的应答（i18n: skip）
            return false;  // 20261031 ZJH 拒收
        }
        // 投到主线程。捕**值**不捕引用：本 lambda 的生存期跨到下一拍事件循环，
        // strStation/flow 的原件那时早就没了
        QMetaObject::invokeMethod(qApp, [&, strStation, flow] {
            // 20261015 ZJH Q13a：推来的就是这一站此刻在跑的那份（主机上线补推、重复推送）——不重装，免得每次重连都白停一次
            if (const quartz::vision::StationDef* pCur = solution.station(strStation)) {
                // 20261031 ZJH 在跑那份流程的指纹
                const quint32 nCur = quartz::link::flowFingerprint(QJsonDocument(pCur->flow.toJson()).toJson(QJsonDocument::Compact));
                // 20261031 ZJH 推来那份流程的指纹
                const quint32 nNew = quartz::link::flowFingerprint(QJsonDocument(flow.toJson()).toJson(QJsonDocument::Compact));
                if (nCur != 0 && nCur == nNew) {  // 20261031 ZJH 指纹相同：不必重装
                    QZ_LOGI("配方", QStringLiteral("主机推来的流程与在跑的相同，不重装（%1）").arg(strStation));  // 20261031 ZJH 记一句没重装
                    return;                       // 20261031 ZJH 结束
                }
            }
            QString strApplyErr;                  // 20261031 ZJH 换流程失败的原因
            if (!solution.replaceFlow(strStation, flow, registry, &strApplyErr)) {  // 20261031 ZJH 把推来的流程换进方案
                QZ_LOGE("配方", QStringLiteral("主机推来的流程装不上（%1）：%2").arg(strStation, strApplyErr));  // 20261031 ZJH 记错误日志
                return;  // 20261031 ZJH 不再重装
            }
            // 20260927 ZJH ②：从机没有界面，主机推来的流程的引用问题只能在日志里看到
            if (const quartz::vision::StationDef* pSt = solution.station(strStation)) {
                // 20261031 ZJH 有问题的引用逐条记警告
                for (const QString& strLine : quartz::vision::refIssueLogLines(strStation, pSt->flow, registry)) QZ_LOGW("引用体检", strLine);
            }
            // 20260922 ZJH 此刻在主线程，停链路是安全的（20261015 ZJH Q13a：经产线运行时重装——停 → 装配 → 按策略起）。
            // 20261015 ZJH Q13a 评审 A-C2：策略 = 保持原运行态（推送只在从机在跑时到得了，平时等同装完就起；中间被 PLC 停了就不起）；
            // 运行时正忙（本机控制块的命令在执行、优雅停止在等）时记成欠装、忙完补做——原来每 0.5 s 重试最多 20 次，忙得久了就放弃，
            // 方案已是新的、装配器里却还是旧流程；停机中运行时不装（复位时按方案当前内容装配）
            QString strErr;   // 20261015 ZJH 当场装失败的原因（已进出错态、报过警）
            // 20261031 ZJH 经产线运行时在空闲时重装，忙则记成欠装
            if (lineRt.reassembleWhenIdle(quartz::vision::LineCaller{quartz::vision::LineSource::Link, QString()},
                                          quartz::app::reassemblePolicyFor(quartz::app::ReassemblePath::SlavePush, true), &strErr)) {
                QZ_LOGI("配方", QStringLiteral("按主机推来的流程重装配（或已记下、忙完补做）：%1").arg(strStation));  // 20261031 ZJH 记一句已重装或已记下
            } else {  // 20261031 ZJH 当场装失败
                // 20260922 ZJH 装不回去必须是 ERROR 级：从机没有界面（架构 §8.2：从机只有诊断页），日志是现场唯一能看到这件事的地方
                QZ_LOGE("配方", QStringLiteral("按主机推来的流程重装配失败（%1）：%2").arg(strStation, strErr));
            }
        // 20261031 ZJH 排队投到主线程
        }, Qt::QueuedConnection);
        return true;   // 语义是「收下了，稍后应用」——见上面那段关于指纹时机的说明
    });
    // 20261018 ZJH Q13f-T3（设计 R4）：【从机侧】主机经链路发来的启动 / 停止。本回调在**链路线程**上被调：只投递、不等（链路线程绝不等主线程——
    // 上面推送那条路踩过自己停自己的死锁），到界面线程交运行时（来源「主机」：受主机控制、本机接管时拒）。Ack 只表示收下了，做没做成看下一拍心跳
    linkAsm.setControl([&lineRt](const QString& strAction, const QString& /*strArg*/, QString* pErr) {
        quartz::vision::LineCommand eCmd = quartz::vision::LineCommand::None;   // 20261018 ZJH 对应的产线命令
        // 20261019 ZJH Q13f 评审 B-I5：映射抽成 slaveControlCommand（有用例）——Start = 连续运行、Stop = 优雅停止，SwitchProduct 拒（流程随主机推送）
        if (!quartz::app::slaveControlCommand(strAction, &eCmd, pErr)) return false;
        // 20261018 ZJH 投到界面线程（上下文是运行时：退出途中它先没了，排着的调用 Qt 自己丢掉）
        QMetaObject::invokeMethod(&lineRt, [&lineRt, eCmd, strAction] {
            lineRt.submit(eCmd, quartz::vision::LineCaller{quartz::vision::LineSource::Link, QString()}, quartz::vision::LineArgs{},  // 20261019 ZJH 来源主机（受控来源，接管时拒）
                          [strAction](const quartz::vision::LineResult& res) {   // 20261018 ZJH 没做成只记日志（主机看心跳）
                              if (!res.bOk) QZ_LOGW("主从", QStringLiteral("主机的 %1 没做成（0x%2）：%3").arg(strAction).arg(res.nError, 4, 16, QLatin1Char('0')).arg(res.strWhy));   // i18n: skip（日志）
                          });
        // 20261031 ZJH 排队投到界面线程
        }, Qt::QueuedConnection);
        return true;   // 20261018 ZJH 收下了（排到界面线程）
    });
    // 20261018 ZJH Q13f-T3（设计 R3）：【从机侧】本机产线状态随心跳报给主机——状态一变写一份快照（锁护；心跳在链路线程上读），开机前先写一次。
    // 主机 / 单机也照写（只记不发）
    const auto pushLineStatus = [&lineRt, &linkAsm] {
        // 20261019 ZJH Q13f 评审 A-M6 / B-M4：受主机控制跟着此刻装上的方案走——原来只在开机前按开机方案置一次，换型进出从机方案、开机配方装不上
        // 退回空方案（没有链路，主机连不上）都不跟着变。每次装配都经 stateChanged，这里对一次；开机之前那一次照旧按候选方案置（开机不自动运行要它）
        lineRt.setRemoteControlled(quartz::vision::LineSource::Link, linkAsm.role() == quartz::link::LinkRole::Slave);
        const bool bError = lineRt.state() == quartz::vision::LineState::Error;   // 20261018 ZJH 出错态才带原因
        // 20261019 ZJH Q13f 评审 A-M3 / B-M1：状态码报不含接管的那一份（接管看状态位）——主机靠它分清连续运行与单次运行
        linkAsm.setLineStatus(quartz::vision::lineStateCode(lineRt.state(), false), lineRt.statusBits(), bError ? lineRt.lastError() : QString());
    };
    QObject::connect(&lineRt, &quartz::vision::LineRuntime::stateChanged, &lineRt, pushLineStatus);   // 20261018 ZJH 状态变了写一份
    pushLineStatus();   // 20261018 ZJH 开机前先写一次（启动中）
    // ============================================================================

    editor.setApplyTopology([&](const QString&, QString* pErr) {
        // 20260907 ZJH 设计 §7：应用拓扑 = 停机 → 按新方案重装 → 重启。几百毫秒无帧，编辑器顶栏已经摆过
        // 「正在…」提示（调用本回调之前）。第一个参数（工位名）没用到：
        // build() 是全量重装全部工位，没有"只重装一个工位"这回事，留着只是为了匹配 ApplyTopologyFn 的签名
        // 20261004 ZJH 改了就生效之后编辑器自己挑时机调它（产线在跑时停手 1.5 s 后 / 「启动」之前 / 切回生产态），
        // 这里改成**保持原来的运行态**：原来在跑才重新起，停着的只装配——原先无条件 assembleAndStart，
        // 用户停着产线点「应用」，产线会被自己拉起来（与设备窗口 devHooks.fnRebuild 同一个做法）
        // 20261015 ZJH Q13a：经产线运行时重装（停 → 装配 → 保持原运行态；「链路先停」在 lineStop 里）
        return lineRt.reassemble(quartz::vision::LineCaller{quartz::vision::LineSource::Reassemble, QString()},
                                 quartz::app::reassemblePolicyFor(quartz::app::ReassemblePath::ApplyTopology, false), pErr);
    });
    // 20260909 ZJH U1-d Task 3：这里原来还有一段 editor.setSoftTrigger(...)——把 StationRunner::softTrigger 注入
    // 编辑器，「试跑一帧」靠它给产线发一次软触发再等结果回流。整段删除：试跑已改成本地执行（编辑器自己持一个
    // LocalFlowRunner，在工作线程里跑当前草稿），既不要求产线在跑，也不再挑触发模式，这条注入没有消费方了
    // 20260907 ZJH 编辑器提交了一个参数（草稿节点已经应用过，走的是 Solution::setParam 那条既有热更新链）：
    // 运行画面「参数」页签是只读镜像，此刻显示的值可能就是刚被改的这个，现问一次 PropertyPanel::refresh() 让它
    // 重新从方案读一遍——不比较是不是同一个 station/node，重读一份没变的值代价可以忽略，比对反而多一处可能漏判的分支
    QObject::connect(&editor, &quartz::ui::FlowEditController::paramCommitted, &window,
                      [&window](const QString&, const QString&, const QString&) { window.refreshParams(); });

    // ------------------------------------------------------------------------
    // 20260909 ZJH U1-d Task 6（设计 §5.3）：节点设置窗口的五条接线。这一段是"三个窗口互相不认识"的落点——
    // 编辑器与运行画面各自只 emit 一条"请为这个节点开设置窗口"的意图，由这里决定拿哪一帧当初始工作图、
    // 由谁去开；设置窗口改完参数之后再由这里把另外两处的参数面板叫醒。五条依次是：
    // ① 编辑器 → 设置窗口 nodeSetupRequested（属性面板按钮与图上 ROI）——20260930 ZJH 已删，见下面那条说明
    // ② 运行画面 → 设置窗口 nodeSetupRequested（顶栏「模板设置」）
    // ③ 设置窗口 → 运行画面 paramCommitted（刷新运行画面的只读参数页签）
    // ④ 设置窗口 → 编辑器 paramCommitted（刷新编辑器的属性面板）
    // ⑤ 编辑器 → 设置窗口 paramCommitted（反向：编辑器改了参数，设置窗口若开着同一个节点也要跟着刷新）
    // 20260909 ZJH 终审修复波（m1）：原文写"四条"，漏数了 ⑤ 这条反向连接——五条才是这段代码实际接出来的数量
    // ------------------------------------------------------------------------
    // 20260930 ZJH ① 编辑器 → 设置窗口那条已删：属性面板的训练 / 编辑掩模 / 编辑负区域、「在图上编辑」、双击画布卡片
    // 都改在调机态主界面就地做（用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」），编辑器不再请人开窗。
    // 设置窗口只剩 ② 运行画面顶栏「模板设置」/ 生产态左栏双击这一个入口（多模板清单、判定规则、换图在那里）
    // 20260919 ZJH 用户 09-19：设置窗口撞上「该节点尚未应用到运行」时，替用户一键把草稿应用掉。
    // 组合根来接这条线——两个窗口互不认识对方（09界面 里两个平级窗口互相 include 会绕成一团），
    // 它们之间的每一次协作都在这里显式接一次，与上面两条 nodeSetupRequested 同一个做法
    setup.setApplyDraftFn([&editor](const QString& strStation, QString* pErr) {
        return editor.applyDraftForStation(strStation, pErr);  // 20261031 ZJH 把这个工位的草稿应用到运行
    });
    // 运行画面 →设置窗口：顶栏「模板设置」。动作与键都给空串——操作员点的是"我要设置这个节点"，没有指定
    // 要立刻做哪一步（open() 收到空动作就只打开窗口）。初始工作图取那个工位**那一格**此刻显示的帧
    QObject::connect(&window, &quartz::ui::RunWindow::nodeSetupRequested, &setup,
                     [&](const QString& strStation, const QString& strNode) {
                         setup.open(strStation, strNode, QString(), QString(), window.currentFrame(strStation));  // 20261031 ZJH 打开节点设置窗口，初始工作图取这个工位此刻的帧
                     });
    // 设置窗口改了参数（面板提交 / 训练两连击 / 区域会话写盘）→ 另外两个窗口的参数面板重读方案。
    // 两条各写一遍而不是合成一个 lambda：两个窗口的生命期与可见性各自独立，接成两条连接，将来任一方先析构
    // 时 Qt 只断它自己那一条（QObject 的连接是按接收方管理的），合成一条反而要在里面判两个对象还在不在
    QObject::connect(&setup, &quartz::ui::NodeSetupWindow::paramCommitted, &window,
                     [&window](const QString&, const QString&, const QString&) { window.refreshParams(); });
    // 20261031 ZJH 设置窗口改了参数：编辑器重读，带上改的键
    QObject::connect(&setup, &quartz::ui::NodeSetupWindow::paramCommitted, &editor,
                     [&editor](const QString& strStation, const QString& strNode, const QString& strKey) {
                         editor.onExternalParamCommitted(strStation, strNode, strKey);   // 20260926 ZJH D1-A1：带着键转过去——改了输入图键要撤掉画布的待应用绑定
                     });
    // 反向：编辑器改了参数 → 设置窗口重读。它可能正开着同一个节点（用户从编辑器点「训练」进来、又切回编辑器
    // 改了个阈值），不刷新的话那边显示的是旧值，用户会拿着两个数字对不上号
    QObject::connect(&editor, &quartz::ui::FlowEditController::paramCommitted, &setup,
                     [&setup](const QString&, const QString&, const QString&) { setup.refreshParams(); });
    // 20260915 ZJH M8-T2（U-17）：运行画面双击检查项改了上下限（走 Solution::setParam，审计已在内核记「从 A 到 B」）→
    // 设置窗口与编辑器若开着同一个节点，判定页/属性面板重读方案。与上面 ③④ 同款，方向相反；仍是两条各接各的
    QObject::connect(&window, &quartz::ui::RunWindow::paramCommitted, &setup,
                     [&setup](const QString&, const QString&, const QString&) { setup.refreshParams(); });
    // 20261031 ZJH 运行画面改了上下限：编辑器重读，带上改的键
    QObject::connect(&window, &quartz::ui::RunWindow::paramCommitted, &editor,
                     [&editor](const QString& strStation, const QString& strNode, const QString& strKey) {
                         editor.onExternalParamCommitted(strStation, strNode, strKey);   // 20260926 ZJH D1-A1：带着键转过去——改了输入图键要撤掉画布的待应用绑定
                     });
    // 20260907 ZJH Solution::replaceFlow 成功那一刻同步回调（调用线程执行，即界面主线程）：运行画面据此清掉
    // 这个工位的显示缓存、重播种左栏节点表。此刻方案里的 flow 已经是新的，但下面 assembleAndStart() 真正把
    // 运行接上还要再等一步——FlowEditController::applyTopology 先 replaceFlow 后调 fnApplyTopology（即上面
    // setApplyTopology 那个回调），onFlowChanged 只依赖 solution 本身，不依赖装配器这一步有没有做完
    // 20260907 ZJH 终审 F1（鬼影行）：节流器排在窗口前面先丢一次。replaceFlow 那一刻，节流器里很可能正压着
    // 这个工位一条按旧拓扑产生、还没到刷新周期的记录；不丢掉的话它会在 onFlowChanged 刚把左栏按新拓扑重播种
    // 之后被刷出去，RailBar::setNodes 的合并模型会为其中已删除的节点名新建灰行（鬼影）。dropStation 只清
    // latest 与脏标记、不动 counters，累计产量跨拓扑继续（见 DisplayThrottle.cpp 该函数注释）。
    // throttle 的声明早于 solution，逆序析构时 solution 先死、回调随之作废，捕获引用安全
    // 20260909 ZJH U1-d Task 6 修复轮 1（I2）：第三个落点——节点设置窗口。它盯着的是**一个节点**，而这次
    // 替换完全可能把那个节点删掉/改名；不通知它的话，窗口会继续开着一张空表、「运行到此」还会拿一个不存在
    // 的截断名去跑（详见 NodeSetupWindow::onFlowChanged 的推演）。排在 window.onFlowChanged 之后：两者
    // 互不依赖，但运行画面是主界面，先让它把左栏/格子摆正
    solution.setFlowChanged([&throttle, &window, &setup](const QString& strStation) {
        throttle.dropStation(strStation);  // 20261031 ZJH 节流器先丢掉这个工位按旧拓扑压着的记录
        window.onFlowChanged(strStation);  // 20261031 ZJH 运行画面清显示缓存、重播种左栏
        setup.onFlowChanged(strStation);   // 20261031 ZJH 节点设置窗口按新流程核对它盯着的节点
    });

    // 20260909 ZJH 用户 09-09「启动后自己运行了」：开机是否自动启动工位改成设置项（缺省开）。关着时只装配不启动，
    // 顶栏按钮显示「启动」、运行态 chip「已停止」，热更新/统计/编辑器本地试跑都照常可用，只是产线等用户手点
    const bool bAutoStart = quartz::ui::AppSettings::autoStart();
    QZ_LOGI("main", QStringLiteral("启动后自动运行工位：%1").arg(bAutoStart ? QStringLiteral("开") : QStringLiteral("关（等待顶栏「启动」）")));  // 20261031 ZJH 记一句开机是否自动运行
    // 20261015 ZJH Q13a-T3：开机经产线运行时（启动中 → 装配 → 自动运行时起）。**界面模式失败不再退出**（原来弹框后退出码 4）：
    // 产线进出错态、窗口照常起来，报警台账记原因、顶栏写「出错」，用户可复位重试、换型、开设备窗口查相机（设计 §3.4）。
    // 报警出口先接上：开机失败那一次也要进台账
    QObject::connect(&lineRt, &quartz::vision::LineRuntime::errorRaised, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        alarmCenter.raise(quartz::ui::AlarmLevel::Error, QCoreApplication::translate("quartz::app::main", "产线"), strWhy);  // 20261031 ZJH 报一条出错：来源「产线」
    });
    // 20261015 ZJH Q13a 评审 B-I6：产线控制块配置坏了 / 起不来（没启用成）进报警台账——只写 tooltip 时 PLC 以为自己在控制、现场看不出；
    // 读写断开连续 3 s 也记一条（文字固定，台账按同源同文去重；原因原文进日志）
    if (!strLineCtlProblem.isEmpty()) {
        // 20261031 ZJH 报一条警告：来源「产线控制」，正文写没启用的原因
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "产线控制"),
                          QCoreApplication::translate("quartz::app::main", "产线控制块没启用：%1").arg(strLineCtlProblem));
    }
    // 20261031 ZJH PLC 读写断开超过 3 秒：日志写原文，台账记未连接
    QObject::connect(&lineCtl, &quartz::app::LineControlService::linkLost, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        QZ_LOGW("产线控制", QStringLiteral("PLC 读写断开超过 3 秒：%1").arg(strWhy));  // 20261031 ZJH 原文进日志
        // 20261031 ZJH 报一条警告：正文只写未连接
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "产线控制"),
                          QCoreApplication::translate("quartz::app::main", "PLC 未连接（产线控制块）"));
    });
    // 20261018 ZJH Q13e-T3：IO 控制线配置坏了 / 起不来、读写断开超过 3 s、一条 IO 命令没做成（IO 线没有错误码，原因只在这里）——进报警台账（警告）
    if (!strLineIoProblem.isEmpty()) {   // 20261018 ZJH 开机时记下了没启用成的原因：报一条
        // 20261018 ZJH 警告：来源「IO 控制线」，正文写没启用的原因
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "IO 控制线"),
                          QCoreApplication::translate("quartz::app::main", "IO 控制线没启用：%1").arg(strLineIoProblem));
    }
    // 20261018 ZJH 读写断开连续超过 3 s：日志写原文，报警台账记「未连接」
    QObject::connect(&lineIo, &quartz::app::LineIoService::linkLost, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        QZ_LOGW("IO控制线", QStringLiteral("IO 控制线读写断开超过 3 秒：%1").arg(strWhy));   // 20261018 ZJH 原文进日志（报警正文只写未连接）
        // 20261018 ZJH 记一条警告
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "IO 控制线"),
                          QCoreApplication::translate("quartz::app::main", "IO 控制线未连接"));
    });
    // 20261018 ZJH 一条 IO 命令没做成：原因只在这里，进报警台账
    QObject::connect(&lineIo, &quartz::app::LineIoService::commandFailed, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "IO 控制线"), strWhy);   // 20261018 ZJH 正文写哪条命令、为什么
    });
    // 20261015 ZJH Q13d-T6：开放结果的位号超出 PLC 结果区预留——进报警台账（警告）
    QObject::connect(&lineCtl, &quartz::app::LineControlService::resultAreaShort, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "产线控制"), strWhy);   // 20261015 ZJH 记一条警告：来源「产线控制」，正文说哪些结果放不下
    });
    // 20261015 ZJH Q13b 评审 A-M5 / B-Q3：一条外部命令没做成、产线没进出错态（PLC 准备配方失败、原配方照旧 / 已回滚）——进报警台账（警告），现场看得到
    QObject::connect(&lineRt, &quartz::vision::LineRuntime::warningRaised, &alarmCenter, [&alarmCenter](const QString& strWhy) {
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "产线"), strWhy);   // 20261015 ZJH 报警台账：警告
    });
    // 20261018 ZJH Q13f-T3：判「本机是不是从机」挪到开机之前（原在窗口接线之后）——受主机控制要在开机之前置上
    // 判据直接读方案的 link.role，与 LinkAssembler::build 用的是同一份配置、同一个解析函数
    // 20261015 ZJH Q13b 评审 A-M8：开机配方装不上时方案是退回的空方案（没有 link 段）——角色按候选文件里看到的 link 段认，从机仍是从机
    const QJsonObject linkForRole = strBootProblem.isEmpty() ? solution.link : bootLinkForRole;
    const bool bIsSlave = [&linkForRole] {   // 20261015 ZJH 本机是不是从机
        quartz::link::LinkConfig cfg;  // 20261019 ZJH 解出来的 link 段
        QString strCfgErr;  // 20261019 ZJH 解析错误（不用）
        if (!quartz::link::LinkConfig::fromJson(linkForRole, &cfg, &strCfgErr)) return false;   // 配置坏了当单机，不多一道故障
        return cfg.role == quartz::link::LinkRole::Slave;  // 20261019 ZJH 角色是从机
    }();
    // 20261018 ZJH Q13f-T3（设计 R4）：从机受主机控制——开机不自动运行、等主机发启动；本机界面起停换型要先接管（同 PLC / IO）
    if (bIsSlave) lineRt.setRemoteControlled(quartz::vision::LineSource::Link, true);
    if (!strBootProblem.isEmpty()) {   // 20261015 ZJH 开机配方装不上
        // 20261015 ZJH Q13b-T4：开机配方装不上——装上空方案、直接进出错态（来源开机）、报警、窗口起来后提示一次。
        // Q13b 评审 A-M2：一步进出错（bootIntoError），PLC 读不到中间那一拍「未装配、不忙、没错」
        lineRt.bootIntoError(strBootProblem, quartz::vision::linecode::kRecipeLoadFailed);
        QTimer::singleShot(0, &window, [&window, strBootProblem] {   // 20261015 ZJH 窗口起来之后提示一次
            // 20261015 ZJH Q13b 评审 B-M4：复位只会把空方案再装一遍（复位按内存里的方案装）——要回来得换到那份配方
            auto* pBox = new QMessageBox(QMessageBox::Warning, QStringLiteral("Quartz"),
                                         QCoreApplication::translate("quartz::app::main", "%1\n\n已退回临时空方案（不存盘），产线进入「出错」。修好配方后在顶栏换到它；PLC 要先复位、再准备配方。").arg(strBootProblem),   // 20261015 ZJH 提示正文：怎么回来
                                         QMessageBox::Ok, &window);   // 20261015 ZJH （续上一行）
            pBox->setAttribute(Qt::WA_DeleteOnClose);   // 20261015 ZJH 关了就删
            pBox->open();                               // 20261015 ZJH 窗口模态、不阻塞
        });
    } else if (!lineRt.boot(bAutoStart, &strErr)) {   // 20261015 ZJH 正常开机；装配 / 启动失败
        QZ_LOGE("main", QStringLiteral("开机装配 / 启动失败，产线进出错态（不退出）：%1").arg(strErr));  // 20261031 ZJH 记错误日志，不退出
        // 20261015 ZJH 窗口起来之后提示一次（非模态：不挡开机，也不挡事件循环里的远程命令）
        QTimer::singleShot(0, &window, [&window, strErr] {
            // 20261031 ZJH 警告框（窗口模态、不阻塞）：说明进了出错态，修好后点复位
            auto* pBox = new QMessageBox(QMessageBox::Warning, QStringLiteral("Quartz"),
                                         QCoreApplication::translate("quartz::app::main", "产线没能起来，已进入「出错」：%1\n\n修好原因后在顶栏点「复位」。").arg(strErr),
                                         QMessageBox::Ok, &window);
            pBox->setAttribute(Qt::WA_DeleteOnClose);   // 20261015 ZJH 关了就删
            pBox->open();                               // 20261015 ZJH 窗口模态、不阻塞
        });
    }
    // 20261015 ZJH Q13a-T3：启停交给产线运行时（原来是 setRunControl 三个回调：启动 / 停止 / 在不在跑）。窗口只认运行时：
    // 按钮下命令、状态随 stateChanged 刷新；受 PLC 控制时要先接管、忙、出错都由运行时裁决。运行时声明在窗口之后（先死），窗口持 QPointer
    window.setLineRuntime(&lineRt);
    // 20261015 ZJH Q13a-T5：运行态 chip 的 tooltip 写控制块的通道与通断（QPointer：控制服务比窗口先死，之后问不到就当没启用）
    // 20261020 ZJH Q15b：抽成局部变量——设备窗口通讯页的内置条目（产线控制块、IO 控制线）用同一份
    std::function<quartz::ui::LineControlInfo()> fnLineInfo;
    {
        // 20261031 ZJH 弱指针：控制服务比窗口先死，之后问不到就当没启用
        const QPointer<quartz::app::LineControlService> pCtlForUi(&lineCtl);
        const QPointer<quartz::app::LineIoService> pIoForUi(&lineIo);   // 20261018 ZJH Q13e-T3：IO 控制线同理
        fnLineInfo = [pCtlForUi, strLineCtlProblem, pIoForUi, strLineIoProblem] {   // 20261018 ZJH 多捕 IO 控制线的服务与开机时记下的问题
            quartz::ui::LineControlInfo ci;   // 20261015 ZJH 此刻的情况
            if (pCtlForUi && pCtlForUi->active()) {                     // 20261031 ZJH 控制块启用着才读它的情况
                ci.strSummary = pCtlForUi->summary();                   // 20261031 ZJH 一句话：通道与地址
                ci.bLinkOk = pCtlForUi->linkOk();                       // 20261031 ZJH 最近一拍读写成没成
                ci.strLinkError = pCtlForUi->linkError();               // 20261031 ZJH 最近一次读写失败的原文
            }
            ci.strProblem = strLineCtlProblem;   // 20261015 ZJH 配置坏了 / 起不来（开机时记下的原因）
            // 20261018 ZJH Q13e-T3：IO 控制线的设备与通断、配置问题
            if (pIoForUi && pIoForUi->active()) {
                ci.strIoSummary = pIoForUi->summary();         // 20261018 ZJH 一句话（品牌、设备、路数）
                ci.bIoLinkOk = pIoForUi->linkOk();             // 20261018 ZJH 最近一拍读写成没成
                ci.strIoLinkError = pIoForUi->linkError();     // 20261018 ZJH 最近一次读写失败的原文
            }
            ci.strIoProblem = strLineIoProblem;   // 20261018 ZJH 配置坏了 / 起不来（开机时记下的原因）
            return ci;  // 20261031 ZJH 交回此刻的情况
        };
        window.setLineControlInfoFn(fnLineInfo);  // 20261031 ZJH 运行态 chip 的提示信息取法
    }
    // 20260916 ZJH M8-T5：诊断包要当前方案路径，RecipeManager 声明在下面（它必须晚于 window 构造，见其注释），先留一个指针，
    // 它构造完再填；填之前导出用启动时的方案路径
    quartz::vision::RecipeManager* pRecipeMgrForDiag = nullptr;
    // 20260927 ZJH ① 结果落库与按条件存图：存储与存图设置。两处入口（系统设置、运行画面底栏的「存图」格）共用，都过 SystemSettings 权限门。
    // 20261027 ZJH P2-h2：由每次现建的对话框改成系统设置页里的一节，开机时接一次线；改一项就提交：写 config/storage.json → 审计（摘要从 A 到 B）
    // → 出口现改现生效（数据根与每相机在写张数除外）。校验数据根、更激进的清理先确认都在那一节里做
    quartz::ui::SystemSettingsPage* pSettingsPage = window.settingsPage();
    quartz::ui::StorageSettingsPanel* pStoragePanel = pSettingsPage->storage();  // 20261031 ZJH 系统设置页里的存储一节
    // 20261031 ZJH 来源取法：当前存储配置、覆盖表要列的工位
    pStoragePanel->setSourceFn([&persist] { return persist.config(); }, [&solution] {
        QStringList lstStations;   // 20260927 ZJH 覆盖表的行：当前方案里本机跑的工位
        // 20261031 ZJH 只列本机跑的工位
        for (const quartz::vision::StationDef& st : solution.stations) {
            if (st.strExecutor == QStringLiteral("local")) lstStations << st.strName;  // 20261031 ZJH 执行者是本机才列
        }
        return lstStations;  // 20261031 ZJH 交回工位名
    });
    pStoragePanel->setStatusFn([&persist] { return persist.status(); });  // 20261031 ZJH 状态取法
    pStoragePanel->setPreviewFn([&persist](const quartz::vision::StorageConfig& c) { return persist.previewCleanup(c); });  // 20261031 ZJH 按新配置预估清理
    // 20261031 ZJH 人工确认日期后恢复按天清理，并记审计
    pStoragePanel->setResumeRetentionFn([&persist] {
        persist.resumeRetention();  // 20261031 ZJH 恢复按天清理
        // 20261031 ZJH 记审计：从暂停到恢复
        quartz::foundation::Audit::record(QStringLiteral("存储/按天清理"), QStringLiteral("暂停"), QStringLiteral("恢复（人工确认日期无误）"));
    });
    // 20261031 ZJH 按日期导出记录为 CSV
    pStoragePanel->setExportFn([&persist](const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile, QString* pErr, int* pRows) {
        const QString strDb = persist.dbPath();  // 20261031 ZJH 记录库文件
        if (strDb.isEmpty()) {                   // 20261031 ZJH 出口没起：导不了
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "落盘出口没有起来：%1").arg(persist.status().strInactiveWhy);  // 20261031 ZJH 说明原因
            return false;                        // 20261031 ZJH 失败
        }
        return quartz::app::exportRecordsCsv(strDb, dFrom, dTo, strStation, strFile, pErr, pRows);  // 20261031 ZJH 按日期范围、工位导出，交回行数
    });
    // 20261031 ZJH 提交存储设置：写盘、记审计、立即生效，并说明哪些要重启
    pStoragePanel->setCommitFn([&persist](const quartz::vision::StorageConfig& cfgNew, const quartz::vision::StorageConfig& cfgOld, QString* pMsg) {
        QString strSaveErr;                 // 20261031 ZJH 写盘失败的原因
        if (!cfgNew.save(quartz::vision::StorageConfig::defaultFilePath(), &strSaveErr)) {  // 20261031 ZJH 写 config/storage.json
            if (pMsg) *pMsg = strSaveErr;   // 20261027 ZJH 那一节写「保存失败：…」、界面退回
            return false;                   // 20261031 ZJH 失败，界面退回
        }
        quartz::foundation::Audit::record(QStringLiteral("存储设置"), cfgOld.summary(), cfgNew.summary());  // 20261031 ZJH 记审计：改前改后摘要
        persist.applyConfig(cfgNew, true);   // 20260927 ZJH 界面写出来的配置是可信的：清盘恢复可删
        QStringList lstLater;                // 20261031 ZJH 要重启或重新装配才生效的项
        // 20261031 ZJH 数据根改了：重启后生效
        if (cfgNew.resolvedDataRoot(Paths::root()) != cfgOld.resolvedDataRoot(Paths::root())) lstLater << QCoreApplication::translate("quartz::app::main", "数据根目录重启后生效");
        // 20261031 ZJH 每相机在写张数改了：要重装或重启
        if (cfgNew.nInFlightPerCamera != cfgOld.nInFlightPerCamera) lstLater << QCoreApplication::translate("quartz::app::main", "每相机在写张数要「应用到运行」或重启后生效");
        // 20261031 ZJH 交回提示：全生效，或说明哪些稍后生效
        if (pMsg) *pMsg = lstLater.isEmpty() ? QCoreApplication::translate("quartz::app::main", "存储设置已生效") : QCoreApplication::translate("quartz::app::main", "存储设置已保存；%1").arg(lstLater.join(QCoreApplication::translate("quartz::app::main", "；")));
        return true;  // 20261031 ZJH 保存成功
    });
    pSettingsPage->setStorageAvailable(true);  // 20261031 ZJH 开放存储一节
    window.setPersistStatusProvider([&persist] { return persist.status(); });  // 20261031 ZJH 底栏「存图」格取状态的入口
    // 20260915 ZJH M8-T1：用户管理（管理员才能改；那一节自己按身份置灰、给提权按钮）
    pSettingsPage->users()->setStore(&userStore, strUsersPath);
    // 20260916 ZJH M8-T5（O-15）：日志（Logger 的环形快照）与诊断包一键导出（logs 旁的 diag/ 目录，再用 PowerShell 打 zip；
    // 打不成 zip 就交目录——目录本身已是完整的诊断包）
    pSettingsPage->setLogSnapshotFn([] { return quartz::foundation::Logger::instance().ringSnapshot(); });
    {
        // 20261031 ZJH 一键导出诊断包：收日志、崩溃转储、当前配方与配置，再尝试打成 zip
        pSettingsPage->setDiagExportFn([&](QString* pErr) -> QString {
            quartz::ui::DiagSources src;  // 20261031 ZJH 诊断包的来源目录
            src.strLogsDir = quartz::foundation::Paths::logs();  // 20261031 ZJH 日志目录
            src.strCrashDir = quartz::foundation::CrashGuard::crashDir();  // 20261031 ZJH 崩溃转储目录
            src.strRecipePath = pRecipeMgrForDiag ? pRecipeMgrForDiag->currentPath() : strSolutionPath;  // 20261031 ZJH 当前配方路径，管理器没建好时用启动方案路径
            src.strConfigDir = quartz::foundation::Paths::config();        // 20261031 ZJH 配置目录
            // 20261031 ZJH 输出目录：程序根下 diag 目录里按时刻命名
            const QString strOut = quartz::foundation::Paths::root() + QStringLiteral("/diag/") + quartz::ui::diagDirName(QDateTime::currentDateTime());
            // 20261031 ZJH 环境说明：「关于」里的版本与运行环境
            const QString strEnv = quartz::ui::diagEnvText(quartz::ui::aboutText(quartz::ui::collectAboutInfo()));
            // 20261031 ZJH 写诊断包目录，失败返回空，原因在 pErr
            if (!quartz::ui::writeDiagBundle(strOut, quartz::ui::collectDiagFiles(src), strEnv, pErr)) return QString();
            const QString strZip = strOut + QStringLiteral(".zip");  // 20261031 ZJH zip 文件路径
            // 20261031 ZJH 调 PowerShell 把目录压成 zip
            const int nRc = QProcess::execute(QStringLiteral("powershell"),
                {QStringLiteral("-NoProfile"), QStringLiteral("-Command"),
                 QStringLiteral("Compress-Archive -Path '%1\\*' -DestinationPath '%2' -Force")
                     .arg(QDir::toNativeSeparators(strOut), QDir::toNativeSeparators(strZip))});
            return (nRc == 0 && QFile::exists(strZip)) ? strZip : strOut;  // 20261031 ZJH 压成了交 zip，否则交目录
        });
    }
    // 20260915 ZJH M8-T1：权限门的三条接线。① 提权 = 弹登录框（工程师/管理员账号登上即放行）；② 用户变了 → 顶栏 chip、
    // 审计上下文、记一条"登录/注销"；③ 顶栏「登录/注销」。初始按操作员——无人登录时产线就是操作员在看
    // 20260925 ZJH B6（Ruling B6）：工程师/管理员用「口令 = 用户名」登上来之后怎么办。出厂缺省账户就是这样，
    // 谁都猜得到。弹「现在修改 / 稍后」：现在修改 → 改口令框，改成了写用户表 + 记审计；稍后 → 记进名单，
    // 以后这个人再登录只在底栏提醒、不再弹框（逼得太紧，现场会把口令抄在机台上，更糟）。
    // 放在组合根：只有这里同时认识用户表、它的文件路径与主窗口
    auto handleWeakPassword = [&](const QString& strUser) {
        // 20261031 ZJH 底栏提醒的文字
        const QString strRemind = QCoreApplication::translate("quartz::app::main", "账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户管理里改").arg(strUser);
        QStringList lstLater = quartz::ui::AppSettings::weakPasswordLaterUsers();  // 20261031 ZJH 点过「稍后」的账户名单
        if (lstLater.contains(strUser)) {   // 点过「稍后」：只提醒，不弹框
            window.footerHint(strRemind, 15000);  // 20261031 ZJH 底栏提醒 15 秒
            return;  // 20261031 ZJH 不弹框
        }
        // 20261031 ZJH 弱口令提醒框：警告图标，说明口令与用户名相同的风险
        QMessageBox box(QMessageBox::Warning, QCoreApplication::translate("quartz::app::main", "口令太弱"),
                        QCoreApplication::translate("quartz::app::main", "账户「%1」的口令与用户名相同。这是出厂缺省口令，谁都猜得到——"
                                       "走开时别人可以用它改产线参数。").arg(strUser),
                        QMessageBox::NoButton, &window);
        box.setInformativeText(QCoreApplication::translate("quartz::app::main", "现在改一个？选「稍后」则以后每次登录只在底栏提醒。"));  // 20261031 ZJH 补充说明两个选项
        QPushButton* pNow = box.addButton(QCoreApplication::translate("quartz::app::main", "现在修改"), QMessageBox::AcceptRole);  // 20261031 ZJH 「现在修改」按钮
        QPushButton* pLater = box.addButton(QCoreApplication::translate("quartz::app::main", "稍后"), QMessageBox::RejectRole);  // 20261031 ZJH 「稍后」按钮
        // 20260926 ZJH P3 复查 R11：QMessageBox 会把**唯一的 RejectRole 按钮**自动当逃逸键——按 Esc、点标题栏 ×
        // 都等于点了「稍后」，这个账户从此不再弹框。另加一颗藏起来的 RejectRole 按钮显式当逃逸键：Esc / × 落到它上面，
        // 既不是「现在修改」也不是「稍后」，走下面「被关掉：只提醒，下次还问」那一支
        QPushButton* pEscape = box.addButton(QCoreApplication::translate("quartz::app::main", "关闭"), QMessageBox::RejectRole);
        pEscape->hide();  // 20261031 ZJH 藏起来，只当逃逸键用
        box.setEscapeButton(pEscape);  // 20261031 ZJH Esc 与关闭按钮落到它上面
        box.setDefaultButton(pNow);    // 20261031 ZJH 回车缺省是「现在修改」
        box.exec();                    // 20261031 ZJH 模态弹出
        // 20260925 ZJH P3 复查 R9：**只有本人点了「稍后」才记名单**。框被程序关掉（闲置降权会先 reject 开着的模态框）
        // 或按了 Esc 时 clickedButton 是空 / 逃逸键，原先一律当「稍后」——人走开一次，这个账户就再也不弹框
        if (box.clickedButton() == pLater) {
            lstLater << strUser;  // 20261031 ZJH 记进「稍后」名单
            quartz::ui::AppSettings::setWeakPasswordLaterUsers(lstLater);  // 20261031 ZJH 写回设置
            window.footerHint(strRemind, 15000);  // 20261031 ZJH 底栏提醒
            return;               // 20261031 ZJH 结束
        }
        if (box.clickedButton() != pNow) {   // 被关掉、没选：只提醒，不记，下次登录还问
            window.footerHint(strRemind, 15000);  // 20261031 ZJH 底栏提醒
            return;  // 20261031 ZJH 结束
        }
        quartz::ui::ChangePasswordDialog dlgPwd(strUser, &window);  // 20261031 ZJH 改口令框
        if (dlgPwd.exec() != QDialog::Accepted) {   // 改口令框里又点了取消：不记「稍后」，下次登录还问
            window.footerHint(strRemind, 15000);    // 20261031 ZJH 底栏提醒
            return;  // 20261031 ZJH 结束
        }
        QString strPwdErr;  // 20261031 ZJH 改口令或存盘失败的原因
        // 20261031 ZJH 内存里改口令并存用户表，任一步失败都提示
        if (!userStore.setPassword(strUser, dlgPwd.password(), &strPwdErr) || !userStore.save(strUsersPath, &strPwdErr)) {
            // 内存里可能已改、盘上没改：照实说，下次启动仍是旧口令
            QMessageBox::warning(&window, QCoreApplication::translate("quartz::app::main", "修改口令"), QCoreApplication::translate("quartz::app::main", "口令没有存下来：%1").arg(strPwdErr));
            return;  // 20261031 ZJH 结束
        }
        // 审计不记口令本身，与用户管理「重置口令」同一写法
        quartz::foundation::Audit::record(QStringLiteral("用户/口令 %1").arg(strUser), QStringLiteral("*"), QStringLiteral("*"));
        lstLater.removeAll(strUser);  // 20261031 ZJH 改好了：从「稍后」名单里去掉
        quartz::ui::AppSettings::setWeakPasswordLaterUsers(lstLater);  // 20261031 ZJH 写回设置
        window.footerHint(QCoreApplication::translate("quartz::app::main", "口令已修改"), 5000);  // 20261031 ZJH 底栏说一句改好了
    };
    // 20261027 ZJH P2-h5：进调机的闸门框（一个框问完身份 / 改口令 / 方案口令 / 接管）：用户表、「稍后」名单、改口令（写表 + 存盘 + 审计，同下面弱口令那条）
    {
        quartz::ui::SetupGateHooks gh;  // 20261031 ZJH 进调机闸门框的钩子
        gh.pStore = &userStore;         // 20261031 ZJH 用户表
        // 20261031 ZJH 这个账户是否点过「稍后」
        gh.fnWeakLater = [](const QString& strUser) { return quartz::ui::AppSettings::weakPasswordLaterUsers().contains(strUser); };
        // 20261031 ZJH 把账户记进「稍后」名单
        gh.fnMarkWeakLater = [](const QString& strUser) {
            QStringList lst = quartz::ui::AppSettings::weakPasswordLaterUsers();  // 20261031 ZJH 当前名单
            if (!lst.contains(strUser)) lst << strUser;  // 20261031 ZJH 没有才加
            quartz::ui::AppSettings::setWeakPasswordLaterUsers(lst);              // 20261031 ZJH 写回设置
        };
        // 20261031 ZJH 改口令：写用户表并存盘、记审计、移出「稍后」名单
        gh.fnChangePassword = [&userStore, strUsersPath](const QString& strUser, const QString& strNew, QString* pErr) {
            if (!userStore.setPassword(strUser, strNew, pErr) || !userStore.save(strUsersPath, pErr)) return false;   // 内存里可能已改、盘上没改：照实说
            quartz::foundation::Audit::record(QStringLiteral("用户/口令 %1").arg(strUser), QStringLiteral("*"), QStringLiteral("*"));   // 审计不记口令
            QStringList lst = quartz::ui::AppSettings::weakPasswordLaterUsers();  // 20261031 ZJH 当前名单
            lst.removeAll(strUser);  // 20261031 ZJH 移出这个账户
            quartz::ui::AppSettings::setWeakPasswordLaterUsers(lst);              // 20261031 ZJH 写回设置
            return true;             // 20261031 ZJH 改好了
        };
        gh.fnRemind = [&window](const QString& strText) { window.footerHint(strText, 15000); };  // 20261031 ZJH 底栏提醒 15 秒
        window.setSetupGateHooks(gh);  // 20261031 ZJH 交给运行画面
    }
    // 20261031 ZJH 权限不够时的提权：弹登录框，登上即放行
    quartz::ui::PermGuard::instance().setElevateFn([&](quartz::ui::Capability cap) {
        bool bWeak = false;   // 20260925 ZJH B6
        // 20261031 ZJH 登录框标题说明要哪项权限
        const bool bOk = quartz::ui::LoginDialog::login(&window, userStore,
                                              QCoreApplication::translate("quartz::app::main", "需要「%1」权限，请用工程师或管理员账号登录").arg(quartz::ui::capabilityName(cap)),
                                              &bWeak);
        if (bOk && bWeak) handleWeakPassword(quartz::ui::PermGuard::instance().user());   // 登上了再说口令的事，提权照样放行
        return bOk;  // 20261031 ZJH 登上没有
    });
    // 20261031 ZJH 用户变了：更新顶栏、审计上下文并记登录或注销
    QObject::connect(&quartz::ui::PermGuard::instance(), &quartz::ui::PermGuard::userChanged, &window,
                     [&window](const QString& strUser, quartz::ui::Role role) {
                         const bool bLoggedIn = (role != quartz::ui::Role::Operator);                 // 20261031 ZJH 不是操作员就算登录着
                         window.setUserText(strUser, quartz::ui::roleDisplayName(role), bLoggedIn);   // 20260930 ZJH P6f：顶栏上屏名；下面审计写中文原名
                         quartz::foundation::Audit::setUser(strUser);  // 20261031 ZJH 审计的当前用户换成他
                         // 20261031 ZJH 记一条登录或注销，带用户名与角色
                         quartz::foundation::Audit::record(bLoggedIn ? QStringLiteral("登录") : QStringLiteral("注销"), QString(),
                                                           QStringLiteral("%1（%2）").arg(strUser, quartz::ui::roleName(role)));
                     });
    // 20260927 ZJH ② 复查 R2（K8）：换人就作废编辑器属性面板里被引用闸拦下的那次提交（不只降权：另一位工程师登录也不该替前一位点「仍然写入」）
    QObject::connect(&quartz::ui::PermGuard::instance(), &quartz::ui::PermGuard::userChanged, &editor,
                     [&editor](const QString&, quartz::ui::Role) { editor.discardPendingParamForce(); });
    // 20260927 ZJH ② 复查 R3：节点设置窗口那份面板同一条规矩（同级换人不降权、窗口不关，K8 只接了编辑器）
    QObject::connect(&quartz::ui::PermGuard::instance(), &quartz::ui::PermGuard::userChanged, &setup,
                     [&setup](const QString&, quartz::ui::Role) { setup.discardPendingParamForce(); });
    // 20260927 ZJH ③ P3：换人（注销 / 闲置降权 / 另一人登录）就关掉「试跑真发」——它是打开它的那个人在那一刻的决定。
    // 审计记在「系统（真发复位）」名下、原因里带新登录的人（此刻 Audit 的当前用户已是新的那位，见上面第一条连接）
    QObject::connect(&quartz::ui::PermGuard::instance(), &quartz::ui::PermGuard::userChanged, &editor,
                     [&editor](const QString& strUser, quartz::ui::Role) {
                         editor.resetTrialSend(QStringLiteral("换人：%1 登录").arg(strUser),   // 进审计（i18n: skip）
                                               QCoreApplication::translate("quartz::app::main", "换人：%1 登录").arg(strUser));
                     });
    // 20260927 ZJH ③ P3：退出调机态就关掉「试跑真发」（生产态看不到编辑器，开关留着就是个没人看得见的待发状态）
    QObject::connect(&quartz::ui::AppMode::instance(), &quartz::ui::AppMode::modeChanged, &editor, [&editor](quartz::ui::AppMode::Mode mode) {
        if (mode == quartz::ui::AppMode::Mode::Run) editor.resetTrialSend(QStringLiteral("退出调机"), QCoreApplication::translate("quartz::app::main", "退出调机"));   // 第一个进审计（i18n: skip）
        // 20260930 ZJH 大图框选进行中切到生产态：编辑区从屏上消失，按「取消」收掉（不写进参数），别留一个看不见的待确认框
        if (mode == quartz::ui::AppMode::Mode::Run) {
            editor.cancelImageEdits();       // 20261031 ZJH 取消大图框选，不写进参数
            editor.settleRuntimeOnLeave();   // 20261004 ZJH 切回生产：画布排着的改动写进方案；产线在跑而运行还按旧流程装着就当场切过去
        }
    });
    // 20260925 ZJH A2：降权时收掉节点设置窗口（按「取消」语义退回没确认的参数）。
    // 放在组合根：运行画面刻意不认识 NodeSetupWindow（分层要求），而能同时看见两边的只有这里。
    // 判据用「改参数」能力而不是角色名：将来加一个"能调机但不能改参"的角色，这一条自己就对
    QObject::connect(&quartz::ui::PermGuard::instance(), &quartz::ui::PermGuard::userChanged, &setup,
                     [&setup](const QString&, quartz::ui::Role) {
                         if (quartz::ui::PermGuard::instance().can(quartz::ui::Capability::EditParams)) return;  // 20261031 ZJH 新用户仍能改参数：不收
                         // 20260925 ZJH P1 复查 R3：回滚逐键 setParam 的审计记在「系统」头上。本槽在 Audit::setUser 之后跑，
                         // 不包这一层，每条「参数 X 从 a 改成 b」都记成**操作员**改的——而 A2 要堵的正是操作员改产线参数
                         const quartz::ui::ScopedAuditActor actor(QStringLiteral("系统（降权回滚）"));
                         const int nBack = setup.revokeOnDowngrade();  // 20261031 ZJH 按取消退回没确认的参数，返回退回的项数
                         if (nBack > 0) {  // 20261031 ZJH 有退回的
                             QZ_LOGI("main", QStringLiteral("降权：节点设置窗口已按取消退回 %1 项未确认的参数").arg(nBack));  // 20261031 ZJH 记一句日志
                         }
                     });
    // 20261031 ZJH 顶栏「登录 / 注销」
    QObject::connect(&window, &quartz::ui::RunWindow::loginRequested, &window, [&] {
        if (quartz::ui::PermGuard::instance().role() != quartz::ui::Role::Operator) { quartz::ui::PermGuard::instance().logout(); return; }  // 20261031 ZJH 已登录：点一下就注销
        bool bWeak = false;   // 20260925 ZJH B6
        if (quartz::ui::LoginDialog::login(&window, userStore, QString(), &bWeak) && bWeak) {  // 20261031 ZJH 登录框，登上了且口令弱就处理
            handleWeakPassword(quartz::ui::PermGuard::instance().user());                      // 20261031 ZJH 处理弱口令
        }
    });
    quartz::ui::PermGuard::instance().logout();  // 20261031 ZJH 开机按操作员
#ifdef QT_DEBUG  // 20261031 ZJH 只在 Debug 构建编译的开发夹具
    // 20260925 ZJH **开发夹具专用，Release 构建里这段根本不编译**。
    // A2 堵上「操作员 + 调机态」之后，截图夹具 scripts/shot_setup.ps1 靠预写「上次停在调机态」
    // 进调机截图的那条路也一并堵死了（本来就该堵）。夹具又不能敲登录框（合成按键会被中文输入法吃掉）。
    // 所以给 Debug 构建留一个环境变量：QUARTZ_DEV_LOGIN=engineer 时开机以工程师登录，并按存下的偏好恢复态。
    // 每次生效都**写审计 + 警告日志**，事后翻得到；值不认识就当没设
    if (qEnvironmentVariable("QUARTZ_DEV_LOGIN") == QLatin1String("engineer")) {
        QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_LOGIN：Debug 构建以工程师身份开机（仅开发夹具使用）"));  // 20261031 ZJH 生效即写警告日志
        quartz::ui::PermGuard::instance().login(QStringLiteral("dev-engineer"), quartz::ui::Role::Engineer);  // 20261031 ZJH 以工程师身份登录
        quartz::foundation::Audit::record(QStringLiteral("开发夹具登录"), QString(), QStringLiteral("dev-engineer（工程师）"));  // 20261031 ZJH 记审计，事后翻得到
        quartz::ui::AppMode::instance().setMode(quartz::ui::AppMode::loadStartupMode());                      // 20261031 ZJH 按存下的偏好恢复调机态或生产态
    }
    // 20260925 ZJH A6：夹具的另两个开关，同样只在 Debug 编译、生效即写警告日志。
    //   QUARTZ_DEV_OPEN_NODE=工位/节点 —— 开机几秒后打开该节点的设置窗口并「运行到此」一次；
    //   QUARTZ_DEV_TRIAL=1             —— 同时让编辑器「试跑一帧」一次。
    // 为什么要有：节点设置窗口里跑完之后的样子（本节点胶囊、提示行）与流程清单底部合计，只有真跑过才出现，
    // 而夹具点不了按钮——合成按键被中文输入法吃掉，坐标点击会动到用户正在用的桌面。
    // 延时 4 s：等工位起来、主窗口摆好；打开节点设置窗口的动作与编辑器那边「检视」走的是同一个 open()
    {
        const QString strDevNode = qEnvironmentVariable("QUARTZ_DEV_OPEN_NODE");  // 20261031 ZJH 要打开设置的「工位/节点」
        const bool bDevTrial = qEnvironmentVariable("QUARTZ_DEV_TRIAL") == QLatin1String("1");  // 20261031 ZJH 是否让编辑器试跑一帧
        // 20260926 ZJH B5：QUARTZ_DEV_SELECT=<节点> —— 试跑前在编辑器画布上选中这个节点（预览条按它过滤叠加、切换器按它出选项）
        const QString strDevSelect = qEnvironmentVariable("QUARTZ_DEV_SELECT");
        if (!strDevNode.isEmpty() || bDevTrial) {  // 20261031 ZJH 设了打开节点或试跑至少一项才排，都没设不排
            // 20261031 ZJH 生效即写警告：打开哪个节点、是否试跑、选中哪个
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_OPEN_NODE / QUARTZ_DEV_TRIAL：Debug 夹具自动打开节点设置「%1」/ 编辑器试跑=%2 / 选中「%3」")
                                .arg(strDevNode).arg(bDevTrial).arg(strDevSelect));
            // 20261031 ZJH 开机 4 秒后按设置执行
            QTimer::singleShot(4000, &setup, [&setup, &editor, &window, strDevNode, bDevTrial, strDevSelect] {
                if (!strDevSelect.isEmpty()) {  // 20261031 ZJH 设了要选中的节点
                    if (auto* pCanvas = window.findChild<quartz::ui::FlowCanvas*>()) pCanvas->selectNode(strDevSelect);  // 20261031 ZJH 在画布上选中它
                }
                // 私有槽按名字调：与点按钮走的是同一个函数，不为夹具另开公开入口
                if (bDevTrial) QMetaObject::invokeMethod(&editor, "onTrialRunClicked");
                const qsizetype nSlash = strDevNode.indexOf(QLatin1Char('/'));  // 20261031 ZJH 「工位/节点」的分隔
                if (nSlash > 0) {  // 20261031 ZJH 有工位和节点两段
                    setup.open(strDevNode.left(nSlash), strDevNode.mid(nSlash + 1), QString(), QString(), {});  // 20261031 ZJH 打开该节点的设置窗口
                    QMetaObject::invokeMethod(&setup, "onRunToNode");           // 20261031 ZJH 按名字调私有槽「运行到此」
                    // 20260925 ZJH B1：QUARTZ_DEV_HOVER=1 → 再过 2.5 s 给窗口里每个图像视图的正中送一个鼠标移动事件，
                    // 截图夹具据此看得到像素读数。直接在 Qt 事件层送，不动真鼠标——夹具绝不碰用户的桌面；
                    // 投递 WM_MOUSEMOVE 那条路试过不通（Qt 6 的鼠标走指针消息）
                    if (qEnvironmentVariable("QUARTZ_DEV_HOVER") == QLatin1String("1")) {
                        // 20261031 ZJH 再过 2.5 秒送鼠标移动事件
                        QTimer::singleShot(2500, &setup, [&setup] {
                            // 20261031 ZJH 窗口里每个图像视图
                            for (quartz::ui::HalconView* pView : setup.findChildren<quartz::ui::HalconView*>()) {
                                if (!pView->isVisible()) continue;  // 20261031 ZJH 不可见：跳过
                                const QPointF ptLocal(pView->width() / 2.0, pView->height() / 2.0);  // 20261031 ZJH 视图正中
                                // 20261031 ZJH 合成一个鼠标移动事件
                                QMouseEvent evMove(QEvent::MouseMove, ptLocal, pView->mapToGlobal(ptLocal),
                                                   Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                                QCoreApplication::sendEvent(pView, &evMove);  // 20261031 ZJH 同步送给视图，出像素读数
                            }
                        });
                    }
                }
            });
        }
        // 20260925 ZJH B2/B4：QUARTZ_DEV_CLICK=<按钮文字>[,<按钮文字>…] → 开机 7 s 后按顺序点这些按钮（每个隔 0.8 s），
        // 在全部顶层窗口里找第一个可见、文字相同的。截图夹具据此截到弹窗（「选…」的字段选择窗）与按钮的各种语气
        //（顶栏「实时」点一下进单帧、再点进预览）。只在 Qt 事件层点，不动真鼠标——夹具绝不碰用户的桌面
        const QStringList lstDevClick = qEnvironmentVariable("QUARTZ_DEV_CLICK").split(QLatin1Char(','), Qt::SkipEmptyParts);
        // 20261031 ZJH 每个要点的按钮各排一次
        for (qsizetype i = 0; i < lstDevClick.size(); ++i) {
            QString strText = lstDevClick.at(i).trimmed();  // 20261031 ZJH 按钮文字，可带 @毫秒
            // 20260930 ZJH 方案 G：「文字@毫秒」= 开机这么久之后才点（验证「拖完框再点取消」要排在 QUARTZ_DEV_DRAG 的 11 s 之后）；
            // 不带 @ 的照旧从 7 s 起每个隔 0.8 s
            int nAtMs = 7000 + static_cast<int>(i) * 800;
            const qsizetype nAt = strText.lastIndexOf(QLatin1Char('@'));  // 20261031 ZJH 最后一个 @
            if (nAt > 0) {  // 20261031 ZJH 带了 @毫秒：拆开
                bool bOk = false;  // 20261031 ZJH 能不能转成数
                const int nMs = strText.mid(nAt + 1).toInt(&bOk);         // 20261031 ZJH @ 后面的数
                if (bOk && nMs > 0) { nAtMs = nMs; strText = strText.left(nAt); }  // 20261031 ZJH 是正整数就拆成延时与文字
            }
            // 20261031 ZJH 到点在全部顶层窗口里找同名按钮或页签点下去
            QTimer::singleShot(nAtMs, &window, [strText] {
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_CLICK：点「%1」").arg(strText));  // 20261031 ZJH 记一句点什么
                // 20261031 ZJH 先找按钮
                for (QWidget* pTop : QApplication::topLevelWidgets()) {
                    if (!pTop->isVisible()) continue;  // 20261031 ZJH 不可见窗口：跳过
                    // 20260930 ZJH 方案 G：改认 QAbstractButton——预览条的 ROI 按钮是 QToolButton（主体 + ▾），原先只认 QPushButton 点不到
                    for (QAbstractButton* pBtn : pTop->findChildren<QAbstractButton*>()) {
                        if (pBtn->isVisible() && pBtn->text() == strText) { pBtn->click(); return; }  // 20261031 ZJH 可见且文字相同：点下去就结束
                    }
                }
                // 20260927 ZJH ①：没有同名按钮再找同名的标签页（存储设置的「磁盘与清理」等页）——标签是自绘的，不是按钮。
                // 与用户点标签走同一条路（setCurrentIndex 发 currentChanged），夹具据此截到对话框的每一页
                for (QWidget* pTop : QApplication::topLevelWidgets()) {
                    // 20261031 ZJH 不可见窗口：跳过
                    if (!pTop->isVisible()) continue;
                    // 20261031 ZJH 逐个页签栏
                    for (QTabBar* pTabs : pTop->findChildren<QTabBar*>()) {
                        if (!pTabs->isVisible()) continue;  // 20261031 ZJH 不可见：跳过
                        for (int nTab = 0; nTab < pTabs->count(); ++nTab) {  // 20261031 ZJH 逐页比文字
                            if (pTabs->tabText(nTab) == strText) { pTabs->setCurrentIndex(nTab); return; }  // 20261031 ZJH 文字相同：切过去就结束
                        }
                    }
                }
            });
        }
        // 20260928 ZJH ⑤b P8：QUARTZ_DEV_PICK=<文字>[,<文字>…] → 开机 9 s 起按顺序（每个隔 0.8 s）在全部顶层窗口里找第一个可见、
        // 有一项含这段文字的下拉框，选中那一项（SPC 面板的检查项 / 穴位下拉）。与用户选下拉走同一条路（setCurrentIndex 发 currentIndexChanged）；
        // 只在 Qt 事件层，不动真鼠标——夹具绝不碰用户的桌面。截图夹具据此截到按穴位分的 SPC 序列与各穴对比
        const QStringList lstDevPick = qEnvironmentVariable("QUARTZ_DEV_PICK").split(QLatin1Char(','), Qt::SkipEmptyParts);
        // 20261031 ZJH 每个要选的文字各排一次
        for (qsizetype i = 0; i < lstDevPick.size(); ++i) {
            QString strText = lstDevPick.at(i).trimmed();  // 20261031 ZJH 要选的文字，可带 @毫秒
            // 20261004 ZJH 「文字@毫秒」= 开机这么久之后才选（同 QUARTZ_DEV_CLICK）：设备窗口要先由 CLICK 打开、发现的相机要先枚举完
            int nAtMs = 9000 + static_cast<int>(i) * 800;
            const qsizetype nAt = strText.lastIndexOf(QLatin1Char('@'));  // 20261031 ZJH 最后一个 @
            if (nAt > 0) {  // 20261031 ZJH 带了 @毫秒：拆开
                bool bOk = false;  // 20261031 ZJH 能不能转成数
                const int nMs = strText.mid(nAt + 1).toInt(&bOk);         // 20261031 ZJH @ 后面的数
                if (bOk && nMs > 0) { nAtMs = nMs; strText = strText.left(nAt); }  // 20261031 ZJH 是正整数就拆成延时与文字
            }
            // 20261031 ZJH 到点在全部顶层窗口里找含这段文字的下拉项或列表行选中
            QTimer::singleShot(nAtMs, &window, [strText] {
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_PICK：选「%1」").arg(strText));  // 20261031 ZJH 记一句选什么
                // 20261031 ZJH 先找下拉框
                for (QWidget* pTop : QApplication::topLevelWidgets()) {
                    if (!pTop->isVisible()) continue;  // 20261031 ZJH 不可见窗口：跳过
                    for (QComboBox* pCombo : pTop->findChildren<QComboBox*>()) {        // 20261031 ZJH 逐个下拉框
                        if (!pCombo->isVisible()) continue;  // 20261031 ZJH 不可见：跳过
                        for (int n = 0; n < pCombo->count(); ++n) {                     // 20261031 ZJH 逐项比
                            if (pCombo->itemText(n).contains(strText)) { pCombo->setCurrentIndex(n); return; }  // 20261031 ZJH 含这段文字：选中就结束
                        }
                    }
                }
                // 20261004 ZJH 下拉框里没有：再找列表行（设备窗口「发现的相机」）。setCurrentRow 发 currentRowChanged，与用户单击同一条路
                for (QWidget* pTop : QApplication::topLevelWidgets()) {
                    if (!pTop->isVisible()) continue;  // 20261031 ZJH 不可见窗口：跳过
                    for (QListWidget* pList : pTop->findChildren<QListWidget*>()) {  // 20261031 ZJH 逐个列表
                        if (!pList->isVisible()) continue;  // 20261031 ZJH 不可见：跳过
                        for (int n = 0; n < pList->count(); ++n) {                   // 20261031 ZJH 逐行比
                            if (pList->item(n)->text().contains(strText)) { pList->setCurrentRow(n); return; }  // 20261031 ZJH 含这段文字：选中就结束
                        }
                    }
                }
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_PICK：没找到含「%1」的下拉项或列表行").arg(strText));  // 20261031 ZJH 都没找到：记警告
            });
        }
        // 20261004 ZJH 设备窗口改了就生效：QUARTZ_DEV_SETCELL=<行首文字>|<值>[@毫秒][,…] → 在可见的表格里找第 0 列文字相同的那一行，
        // 把这一行第一个数值框改成这个值并结束编辑（setValue 发 valueChanged、再发 editingFinished——与用户改完回车同一条路）。
        // 只在 Qt 事件层，不动真鼠标。截图夹具据此验证「相机参数改了就写进相机」「工位表改了自动应用」
        const QStringList lstDevSetCell = qEnvironmentVariable("QUARTZ_DEV_SETCELL").split(QLatin1Char(','), Qt::SkipEmptyParts);
        // 20261031 ZJH 每个要改的格子各排一次
        for (qsizetype i = 0; i < lstDevSetCell.size(); ++i) {
            QString strSpec = lstDevSetCell.at(i).trimmed();  // 20261031 ZJH 「行首文字|值」，可带 @毫秒
            int nAtMs = 12000 + static_cast<int>(i) * 800;    // 20261031 ZJH 缺省 12 秒起每个隔 0.8 秒
            const qsizetype nAt = strSpec.lastIndexOf(QLatin1Char('@'));  // 20261031 ZJH 最后一个 @
            if (nAt > 0) {  // 20261031 ZJH 带了 @毫秒：拆开
                bool bOk = false;  // 20261031 ZJH 能不能转成数
                const int nMs = strSpec.mid(nAt + 1).toInt(&bOk);              // 20261031 ZJH @ 后面的数
                if (bOk && nMs > 0) { nAtMs = nMs; strSpec = strSpec.left(nAt); }  // 20261031 ZJH 是正整数就拆成延时与规格
            }
            const QString strRow = strSpec.section(QLatin1Char('|'), 0, 0);    // 行首文字
            const QString strValue = strSpec.section(QLatin1Char('|'), 1, 1);  // 要填的值
            // 20261031 ZJH 到点在可见表格里找这一行的第一个数值框改值
            QTimer::singleShot(nAtMs, &window, [strRow, strValue] {
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_SETCELL：「%1」改成 %2").arg(strRow, strValue));  // 20261031 ZJH 记一句改什么
                // 20261031 ZJH 逐个顶层窗口
                for (QWidget* pTop : QApplication::topLevelWidgets()) {
                    if (!pTop->isVisible()) continue;  // 20261031 ZJH 不可见窗口：跳过
                    for (QTableWidget* pTable : pTop->findChildren<QTableWidget*>()) {                  // 20261031 ZJH 逐个表格
                        if (!pTable->isVisible()) continue;  // 20261031 ZJH 不可见：跳过
                        for (int nRow = 0; nRow < pTable->rowCount(); ++nRow) {  // 20261031 ZJH 逐行
                            const QTableWidgetItem* pHead = pTable->item(nRow, 0);                      // 20261031 ZJH 第 0 列的项
                            if (!pHead || pHead->text() != strRow) continue;     // 20261031 ZJH 行首文字不同：下一行
                            for (int nCol = 1; nCol < pTable->columnCount(); ++nCol) {                  // 20261031 ZJH 从第 1 列起找数值框
                                QWidget* pCell = pTable->cellWidget(nRow, nCol);                        // 20261031 ZJH 这一格的控件
                                // 20261031 ZJH 整数框：设值并发结束编辑，与用户回车同一条路
                                if (auto* pSpin = qobject_cast<QSpinBox*>(pCell)) { pSpin->setValue(strValue.toInt()); emit pSpin->editingFinished(); return; }
                                // 20261031 ZJH 小数框：同样设值并发结束编辑
                                if (auto* pDSpin = qobject_cast<QDoubleSpinBox*>(pCell)) { pDSpin->setValue(strValue.toDouble()); emit pDSpin->editingFinished(); return; }
                            }
                        }
                    }
                }
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_SETCELL：没找到行「%1」里的数值框").arg(strRow));  // 20261031 ZJH 没找到：记警告
            });
        }
        // 20260925 ZJH B8：QUARTZ_DEV_STEP=<1..5> → 开机 10 s 后把调机态左栏切到第 N 步。导航的步骤是自绘的小块、
        // 不是按钮，QUARTZ_DEV_CLICK 点不到；走的是与用户点那一步同一条路（选中 + 发 stepChanged）。
        // 10 s：排在 QUARTZ_DEV_CLICK（7 s 起）之后，夹具可以先点「启动」让工位跑出几条记录
        const int nDevStep = qEnvironmentVariableIntValue("QUARTZ_DEV_STEP");
        if (nDevStep >= 1 && nDevStep <= quartz::ui::kSetupStepCount) {  // 20261031 ZJH 步号在范围内才排
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_STEP：Debug 夹具把调机导航切到第 %1 步").arg(nDevStep));  // 20261031 ZJH 生效即写警告
            // 20261031 ZJH 开机 10 秒后切调机导航
            QTimer::singleShot(10000, &window, [&window, nDevStep] {
                if (auto* pNav = window.findChild<quartz::ui::SetupNavigator*>()) {                  // 20261031 ZJH 找到调机导航
                    const auto step = static_cast<quartz::ui::SetupStep>(nDevStep - 1);              // 20261031 ZJH 步号从 1 起，枚举从 0 起
                    pNav->selectStep(step);  // 20261031 ZJH 选中那一步
                    emit pNav->stepChanged(step);  // 20261031 ZJH 发步骤切换信号，与用户点同一条路
                }
            });
        }
        // 20260930 ZJH 调机界面改版 P2：QUARTZ_DEV_ACTIVATE_NODE=<节点> → 开机 11 s 后在左栏工位/节点栏里选中这个节点并「激活」它
        // （等于用户在生产画面左栏双击那一行）。走的是与双击同一条路：先 setCurrentRow（发 currentRowChanged → nodeSelected），
        // 再发列表自己的 itemActivated（RailBar 接它发 nodeActivated → RunWindow::requestNodeSetup）。
        // 截图夹具据此验证「生产态直接改模板」：工程师开得出模板设置窗口、操作员弹登录框、审计记下这次打开
        const QString strDevActivate = qEnvironmentVariable("QUARTZ_DEV_ACTIVATE_NODE");
        if (!strDevActivate.isEmpty()) {  // 20261031 ZJH 设了才排
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_ACTIVATE_NODE：Debug 夹具激活左栏节点「%1」").arg(strDevActivate));  // 20261031 ZJH 生效即写警告
            // 20261031 ZJH 开机 11 秒后在左栏选中并激活这个节点
            QTimer::singleShot(11000, &window, [&window, strDevActivate] {
                auto* pRail = window.findChild<quartz::ui::RailBar*>();   // 左栏工位/节点栏
                if (!pRail) return;  // 20261031 ZJH 没有左栏：不做
                // RailBar 里有两个列表（工位、节点）；按行里存的原始名找到节点那一行
                for (QListWidget* pList : pRail->findChildren<QListWidget*>()) {
                    for (int nRow = 0; nRow < pList->count(); ++nRow) {  // 20261031 ZJH 逐行
                        QListWidgetItem* pItem = pList->item(nRow);      // 20261031 ZJH 这一行
                        if (pItem->data(Qt::UserRole).toString() != strDevActivate) continue;  // 20261031 ZJH 行里存的原始名不同：下一行
                        pList->setCurrentRow(nRow);        // 第一下：选中（与用户单击同一条信号）
                        emit pList->itemActivated(pItem);  // 第二下：激活（Windows 上双击 / 回车发的就是它）
                        return;  // 20261031 ZJH 激活了就结束
                    }
                }
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_ACTIVATE_NODE：左栏没有节点「%1」").arg(strDevActivate));  // 20261031 ZJH 没找到：记警告
            });
        }
        // 20261004 ZJH 改了就生效：QUARTZ_DEV_ADD_NODE=<算子类型>[@毫秒] → 开机这么久之后（缺省 9 s）往调机态画布可视区中心加一个节点，
        // 走的是拖放与「添加工具…」共用的 FlowCanvas::addNodeAt（加节点 → 选中 → 发 modelChanged），不合成拖放事件（合成拖放会挂死）。
        // 截图夹具据此验证「拖进来就能改参数、不用点应用到运行」
        {
            QString strAdd = qEnvironmentVariable("QUARTZ_DEV_ADD_NODE");   // 要加的算子类型（可带 @毫秒）
            int nAddAtMs = 9000;                                              // 缺省开机 9 s 后加
            const qsizetype nAt = strAdd.lastIndexOf(QLatin1Char('@'));       // 20261031 ZJH 最后一个 @
            if (nAt > 0) {  // 20261031 ZJH 带了 @毫秒：拆开
                bool bOk = false;  // 20261031 ZJH 能不能转成数
                const int nMs = strAdd.mid(nAt + 1).toInt(&bOk);              // 20261031 ZJH @ 后面的数
                if (bOk && nMs > 0) { nAddAtMs = nMs; strAdd = strAdd.left(nAt); }  // 20261031 ZJH 是正整数就拆成延时与类型
            }
            if (!strAdd.isEmpty()) {  // 20261031 ZJH 设了才排
                QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_ADD_NODE：Debug 夹具往画布加「%1」").arg(strAdd));  // 20261031 ZJH 生效即写警告
                // 20261031 ZJH 到点往画布可视区中心加一个节点
                QTimer::singleShot(nAddAtMs, &window, [&window, strAdd] {
                    auto* pCanvas = window.findChild<quartz::ui::FlowCanvas*>();   // 调机态中间那张画布
                    if (!pCanvas) return;  // 20261031 ZJH 没有画布：不加
                    const QPointF ptCenter = pCanvas->mapToScene(pCanvas->viewport()->rect().center());   // 可视区中心（同「添加工具…」）
                    // 20261031 ZJH 用工具目录里的显示名加节点
                    pCanvas->addNodeAt(strAdd, quartz::ui::ToolCatalog::info(strAdd).strDisplay, ptCenter);
                });
            }
        }
        // 20260930 ZJH 主界面就地做模板：QUARTZ_DEV_ACTIVATE_CARD=<节点> → 开机 9 s 后等于在画布上双击这张卡片。
        // 发的是卡片双击最终落到的那条画布信号（FlowCanvas::nodeSetupRequested，信号可按名字调），与用户双击同一条路；
        // 截图夹具据此验证「双击不再开窗口，没建过模的直接进入拖模型框」
        const QString strDevCard = qEnvironmentVariable("QUARTZ_DEV_ACTIVATE_CARD");
        if (!strDevCard.isEmpty()) {  // 20261031 ZJH 设了才排
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_ACTIVATE_CARD：Debug 夹具双击画布卡片「%1」").arg(strDevCard));  // 20261031 ZJH 生效即写警告
            // 20261031 ZJH 开机 9 秒后发卡片双击落到的画布信号
            QTimer::singleShot(9000, &window, [&window, strDevCard] {
                auto* pCanvas = window.findChild<quartz::ui::FlowCanvas*>();   // 调机态中间那张画布
                if (pCanvas) QMetaObject::invokeMethod(pCanvas, "nodeSetupRequested", Q_ARG(QString, strDevCard));  // 20261031 ZJH 有画布才发
            });
        }
        // 20260930 ZJH 方案 G：QUARTZ_DEV_DRAG=x0,y0,x1,y1（相对图像视图宽高的比例，0..1）→ 开机 11 s 后在「正在画框」的那个视图上
        // 发一次左键按下 → 移动 → 松开（Qt 事件层，不动真鼠标——夹具绝不碰用户的桌面）。截图夹具据此验证「拖出新框 → 松手就写进参数」
        const QStringList lstDevDrag = qEnvironmentVariable("QUARTZ_DEV_DRAG").split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (lstDevDrag.size() == 4) {                      // 20261031 ZJH 正好四个比例值才排
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_DRAG：Debug 夹具在画框态的视图上拖 %1").arg(lstDevDrag.join(QLatin1Char(','))));  // 20261031 ZJH 生效即写警告
            // 20261031 ZJH 开机 11 秒后在画框态的视图上拖一次
            QTimer::singleShot(11000, &window, [&window, lstDevDrag] {
                quartz::ui::HalconView* pView = nullptr;   // 正在等用户拖框的那个视图
                // 20261031 ZJH 在主窗口的全部图像视图里找正在画框的那个
                for (quartz::ui::HalconView* p : window.findChildren<quartz::ui::HalconView*>()) {
                    if (p->isVisible() && p->roiDrawing()) { pView = p; break; }  // 20261031 ZJH 可见且在画框态：就是它
                }
                if (!pView) {  // 20261031 ZJH 没找到：不拖
                    QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_DRAG：没有处在画框态的视图"));  // 20261031 ZJH 记警告
                    return;    // 20261031 ZJH 结束
                }
                const QPointF pt0(lstDevDrag[0].toDouble() * pView->width(), lstDevDrag[1].toDouble() * pView->height());   // 按下点
                const QPointF pt1(lstDevDrag[2].toDouble() * pView->width(), lstDevDrag[3].toDouble() * pView->height());   // 松手点
                // 20261031 ZJH 合成左键按下事件
                QMouseEvent evPress(QEvent::MouseButtonPress, pt0, pView->mapToGlobal(pt0), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(pView, &evPress);  // 20261031 ZJH 同步送给视图
                // 20261031 ZJH 合成按住左键移动的事件
                QMouseEvent evMove(QEvent::MouseMove, pt1, pView->mapToGlobal(pt1), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(pView, &evMove);   // 20261031 ZJH 同步送给视图
                // 20261031 ZJH 合成左键松开事件
                QMouseEvent evRelease(QEvent::MouseButtonRelease, pt1, pView->mapToGlobal(pt1), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(pView, &evRelease);  // 20261031 ZJH 同步送给视图，松手即写进参数
            });
        }
        // 20260930 ZJH F1：QUARTZ_DEV_RUNONLY=<节点>[*次数] → 开机 9 s 起每 3 s 对这个节点「只跑这一个」一次（缺省 8 次）。
        // 复现用户 09-30「一直运行图像会变小 / 界面会变化」：单节点运行会在编辑区顶栏挂一句很长的提示（「已跑到「X」：…（只跑了这一个…）」），
        // 5 秒后又清空——版面宽度就这样来回变。私有槽按名字调，与点节点卡片上的 ▶ 走同一个函数，不为夹具另开公开入口
        const QString strDevRunOnly = qEnvironmentVariable("QUARTZ_DEV_RUNONLY");
        if (!strDevRunOnly.isEmpty()) {  // 20261031 ZJH 设了才排
            const QStringList lstParts = strDevRunOnly.split(QLatin1Char('*'));   // 「节点*次数」
            const QString strNode = lstParts.value(0);  // 20261031 ZJH 节点名
            const int nTimes = lstParts.size() > 1 ? qBound(1, lstParts.value(1).toInt(), 50) : 8;   // 次数夹在 1..50
            QZ_LOGW("main", QStringLiteral("QUARTZ_DEV_RUNONLY：Debug 夹具对「%1」单节点运行 %2 次").arg(strNode).arg(nTimes));  // 20261031 ZJH 夹具生效即写警告
            // 20261031 ZJH 排 nTimes 次，从 9 秒起每 3 秒一次
            for (int i = 0; i < nTimes; ++i) {
                // 20261031 ZJH 到点对这个节点只跑一次
                QTimer::singleShot(9000 + i * 3000, &editor, [&editor, strNode] {
                    QMetaObject::invokeMethod(&editor, "onRunOnlyNode", Q_ARG(QString, strNode));                    // 20261031 ZJH 按名字调编辑器的私有槽，与卡片上的运行按钮同一个函数
                });
            }
        }
    }
#endif
    // 20260915 ZJH M5-T2：标定向导。底图取那个工位此刻显示的帧（在图上点点用）；保存后把路径写进方案并**重装工位**——
    // StationRunner 构造时一次性加载标定，不是热更新对象。重装走与「应用拓扑」同一条停机 → 重装 → 重启的路
    // 20260915 ZJH 主窗口关了，编辑器/节点设置窗口若还开着就一起关。三个窗口互不为父子（设计 §5.3），
    // quitOnLastWindowClosed 会等它们全关才退出——用户关了运行画面却发现进程还在（任务栏没了、日志还在写）。
    // 各窗口的 closeEvent 照常跑：编辑器草稿脏会"三选一"问，用户选取消就留下编辑器继续改，关掉它进程才退
    QObject::connect(&window, &quartz::ui::RunWindow::closing, &editor, [&] {
        editor.resetTrialSend(QStringLiteral("程序退出"), QCoreApplication::translate("quartz::app::main", "程序退出"));   // 20260927 ZJH ③ P3：先关「试跑真发」（留痕要赶在日志停掉之前）；第一个进审计（i18n: skip）
        // 20260922 ZJH 窗口收敛第③步：编辑器已经不是窗口了（部件归运行画面摆），close() 对它没有意义。
        // 改成显式调 requestClose()——草稿脏就问三选一、欠重建说一句、脏了存盘，一件不少。
        // 返回值这里**有意丢弃**：主窗口已经在关了，此刻没有"中止关闭"这条路可走
        // （运行画面自己的 closeEvent 已经 accept 过）。用户在三选一里选「取消」的语义退化成
        // 「别应用、也别丢，就这样留着」——草稿本来就在方案文件之外，下次起来还在
        (void)editor.requestClose();
        setup.close();  // 20261031 ZJH 节点设置窗口一起关
    });
    // 20261031 ZJH 运行画面请求标定某个工位：开标定向导，保存后写进方案、重装工位并登记撤销
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：带上要标的相机（空 = 单相机工位 / 主相机）
    QObject::connect(&window, &quartz::ui::RunWindow::calibRequested, &window, [&](const QString& strStation, const QString& strCameraReq) {
        const quartz::vision::StationDef* pDef = solution.station(strStation);  // 20261031 ZJH 方案里的这个工位
        if (!pDef) return;  // 20261031 ZJH 工位不存在：不做
        const QString strCamKey = pDef->calibKeyOf(strCameraReq);   // 20261111 ZJH P4：标定键（主相机 = 空，沿用老文件名与老键）
        // 20261111 ZJH P4：多相机工位才在向导里说「标哪台」（单相机沿用老样子）；主相机也写真名
        const QString strCamName = pDef->lstCameras.size() >= 2 ? (strCamKey.isEmpty() ? pDef->lstCameras.value(0) : strCamKey) : QString();
        // 20261025 ZJH P2-b5c：「保存」是撤销栈里的一步——向导开之前记下标定文件的字节与方案里的路径（调机态才登记）
        const QString strCalibFile = quartz::foundation::Paths::recipes() + QLatin1Char('/') + quartz::ui::calibFileFor(strStation, strCamKey);   // 20261025 ZJH 向导写的那个文件（20261111 ZJH P4：这台相机那一份）
        const QString strOldCalibPath = pDef->calibrationOf(strCamKey);   // 20261025 ZJH 方案里原来的路径（20261111 ZJH P4：这台相机的）
        const bool bRecordCalib = !window.undoStepBegin().isEmpty();   // 20261025 ZJH 调机态、接了会话、不在撤 / 重做途中（顺带先核栈外写入）
        QFile fOldCalib(strCalibFile);               // 20261031 ZJH 向导写的标定文件
        const bool bHadCalib = fOldCalib.exists();   // 20261025 ZJH 原来有没有
        // 20261026 ZJH 评审 2：在、却读不开（杀毒 / 备份占用）——这一次不登记（当成空字节，撤销会把标定写空）
        const bool bOldReadable = !bHadCalib || fOldCalib.open(QIODevice::ReadOnly);
        const QByteArray baOldCalib = (bHadCalib && bOldReadable) ? fOldCalib.readAll() : QByteArray();   // 20261025 ZJH 原来的字节
        fOldCalib.close();  // 20261031 ZJH 读完就关
        if (bRecordCalib && !bOldReadable) QZ_LOGW("main", QStringLiteral("工位「%1」的标定文件读不开（被占用？）：这一次标定不进撤销").arg(strStation));  // 20261031 ZJH 读不开：记一句这次不进撤销
        // 20261101 ZJH P1-1：底图改取工位的调机当前图（与模板页同一口径：编辑器预览帧 / 运行格子帧取新的，都没有且图像源读盘时读它的图）——原来只取运行格子，没开线就没图
        const quartz::abi::FramePtr pStationFrame = quartz::ui::setupImageOf(*pDef, editor.currentStation(), editor.previewFrame(), window.currentFrame(strStation)).pFrame;
        // 20261111 ZJH P4：底图取这一路相机的帧（调机图这一帧带同组其它相机的帧时挑它的；对不上退回主帧，向导里的点选照旧能用）
        bool bFrameFallback = false;   // 20261111 ZJH 这一轮没有这台相机的图
        const quartz::abi::FramePtr pCalibFrame = strCamName.isEmpty() ? pStationFrame : quartz::ui::calibFrameOfCamera(pStationFrame, strCamName, &bFrameFallback);
        if (bFrameFallback) QZ_LOGW("main", QStringLiteral("工位「%1」标定相机「%2」：调机图里没有它的帧，底图退回主帧").arg(strStation, strCamName));   // 20261111 ZJH 记一句
        quartz::ui::CalibWizard dlg(strStation, pCalibFrame, pDef->calibrationOf(strCamKey), &window);               // 20261031 ZJH 标定向导，底图取这个工位的调机当前图（20261111 ZJH P4：已有标定 = 这台相机的）
        dlg.setCameraTarget(strCamName, quartz::ui::calibFileFor(strStation, strCamKey));   // 20261111 ZJH P4：标哪台相机、存哪个文件
        // 20261111 ZJH P4 手动复制：本工位其它相机里已标定（文件在）的，交给向导第 ① 步「从其它相机复制标定…」
        {
            QVector<quartz::ui::CalibWizard::CopySource> vecCopy;   // 20261111 ZJH 可复制的相机
            for (const QString& strOther : pDef->lstCameras) {
                const QString strOtherKey = pDef->calibKeyOf(strOther);   // 20261111 ZJH 标定键
                if (strOtherKey == strCamKey) continue;                   // 20261111 ZJH 就是自己
                const QString strOtherFile = pDef->calibrationOf(strOtherKey);   // 20261111 ZJH 它的标定文件
                if (!strOtherFile.isEmpty() && QFileInfo::exists(quartz::abi::resolveRecipePath(strOtherFile))) vecCopy.push_back({strOther, strOtherFile});
            }
            if (!strCamName.isEmpty()) dlg.setCopySources(vecCopy);   // 20261111 ZJH 单相机工位没有「其它相机」
        }
        // 20261107 ZJH 用户 11-07「这个内参标定不能直接相机采图做标定」：第 ② 步两种板「从相机采一张」——候选相机按方案算（普通工位 = 自己的相机，
        // 对位工位 = 位置表用到的相机、各配替它取图的位置工位），取帧走六步页「拍」同一条路（产线在跑给该工位最近一帧，停着开预览单抓一帧）
        quartz::ui::CalibGrabHooks grabHooks;                                                    // 20261107 ZJH 交给向导的钩子
        grabHooks.vecSources = quartz::ui::calibGrabSources(solution, strStation);              // 20261107 ZJH 候选相机
        grabHooks.fnGrab = [fnGrabCameraFrame](const quartz::ui::CalibGrabSource& src,
                                               std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone, QString* pErr) -> bool {
            return fnGrabCameraFrame(src.strStation, src.strCamera, std::move(fnDone), pErr);   // 20261107 ZJH 交回开没开始（帧回 fnDone，界面线程）
        };
        dlg.setGrabHooks(grabHooks);                  // 20261107 ZJH 交给向导
        if (dlg.exec() != QDialog::Accepted) return;  // 20261031 ZJH 没保存：什么都不做
        // 20261111 ZJH P4：复制来的记审计（谁的标定复制给了谁）
        if (!dlg.copiedFromCamera().isEmpty()) {
            quartz::foundation::Audit::record(QStringLiteral("标定/从其它相机复制"), QStringLiteral("%1 / %2").arg(strStation, strCamName),
                                              QStringLiteral("复制自 %1").arg(dlg.copiedFromCamera()));
        }
        // 20260929 ZJH ③ 修复（P4-2）：向导「保存」写完盘（固定文件名原子替换）才 Accepted——从这一刻起这个工位的标定就换了，
        // 不管下面方案路径写不写得进去。图集批跑在向导的嵌套事件循环里照样往前走：还在跑的这一批前半按旧标定、后半按新标定
        // （试跑按文件修改时间重装），已跑完的那一批全是旧标定——都不能再拿来「按图集」定限。
        // 处置同换型（P3 复查 R11）：本工位的批次还在跑就置作废标记并取消；这个工位的图集统计（总表 + 设置窗口判定页）清掉
        if (batchRunner.busy() && batchRunner.station() == strStation) {
            bBatchStale = true;  // 20261031 ZJH 作废这一批的统计
            batchRunner.cancel();  // 20261031 ZJH 取消批次
            QZ_LOGI("main", QStringLiteral("工位「%1」重新标定时图集批次还在跑：已取消，这一批的统计作废").arg(strStation));  // 20261031 ZJH 记一句日志
        }
        window.setImageSetStats(strStation, {});  // 20261031 ZJH 运行画面的图集统计清掉
        setup.dropImageSetStats(strStation);      // 20261031 ZJH 节点设置窗口的图集统计清掉
        QString strErr;  // 20261031 ZJH 写方案或重装失败的原因
        // 20261111 ZJH P4：写这台相机的标定路径（主相机 = 老键；清掉最后一层时路径为空 = 清引用）
        if (!solution.setStationCameraCalibration(strStation, strCamKey, dlg.savedRelativePath(), &strErr)) {  // 20261031 ZJH 新标定路径写进方案
            QZ_LOGW("main", QStringLiteral("标定路径写不进方案：%1").arg(strErr));                      // 20261031 ZJH 写不进：记警告
            return;      // 20261031 ZJH 不再往下
        }
        // 20261015 ZJH Q13a：经产线运行时重装，**保持原运行态**（原来无条件起线：停着标定完线被拉起来）
        // 20261029 ZJH 审核 A6-1：经 reassembleFromUi——产线忙（停止在等、换型、别的重装；向导是模态框，嵌套循环里产线照常推进）时记成欠装、忙完补做
        //（原来直接被拒、不记欠装：标定文件与方案都换了，工位一直用旧标定出测量值）。当场没装成的进报警台账（原来只写一行日志，现场看不出来）
        if (!quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::Calibration, &strErr)) {
            QZ_LOGW("main", QStringLiteral("标定保存后重装工位失败：%1").arg(strErr));  // 20261031 ZJH 记警告
            // 20261029 ZJH 报警台账：来源「标定」，正文说标定已存、运行还是旧的、为什么
            alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "标定"),
                              QCoreApplication::translate("quartz::app::main", "工位「%1」的标定已保存，但重装没做成，运行还在用旧标定：%2").arg(strStation, strErr));
        }
        editor.refreshParams();   // 20261026 ZJH P2-c3 评审 S1：图像源页的像素当量跟上（新标定在重装后的运行器里）
        if (!bRecordCalib || !bOldReadable) return;   // 20261025 ZJH 生产态 / 没接会话：不登记（20261026 ZJH 原来的读不开：也不登记）
        QFile fNewCalib(strCalibFile);                // 20261031 ZJH 保存后的标定文件
        if (!fNewCalib.open(QIODevice::ReadOnly)) {   // 20261026 ZJH 评审 2：保存后的读不开——重做不知道写什么，不登记
            QZ_LOGW("main", QStringLiteral("工位「%1」保存后的标定文件读不开：这一次标定不进撤销").arg(strStation));  // 20261031 ZJH 记一句这次不进撤销
            return;  // 20261031 ZJH 不登记
        }
        const QByteArray baNewCalib = fNewCalib.readAll();   // 20261025 ZJH 保存后的字节
        fNewCalib.close();  // 20261031 ZJH 读完就关
        const QString strNewCalibPath = dlg.savedRelativePath();   // 20261025 ZJH 方案里的新路径
        if (bHadCalib && baNewCalib == baOldCalib && strNewCalibPath == strOldCalibPath) return;   // 20261026 ZJH 评审：字节与路径都没变——不压空步
        // 20261025 ZJH 把标定文件写成 ba（bExists 假 = 删掉）、方案路径换成 strPath、重装（保持原运行态）；平台不走回去
        // 20261026 ZJH 评审：先换方案路径（失败什么都没动）、再写文件（失败把路径换回去），不留半截；撤 / 重做同保存一样作废这个工位的图集批跑与统计
        // 20261026 ZJH 评审 1：先核标定文件此刻还是 (bExpectExists, baExpect)——之后又标过（再开向导保存 / 别处换了文件）就拒，不拿旧的盖掉
        const auto fnPutCalib = [&solution, &lineRt, &batchRunner, &bBatchStale, &window, &setup, strStation, strCamKey, strCalibFile](
                                    bool bExpectExists, const QByteArray& baExpect, bool bExists, const QByteArray& ba, const QString& strPath, QString* pWhy) {
            QString strPutErr;   // 20261025 ZJH 失败原因
            QFile fNow(strCalibFile);                   // 20261026 ZJH 此刻的标定文件
            const bool bNowExists = fNow.exists();      // 20261026 ZJH 此刻有没有
            if (bNowExists && !fNow.open(QIODevice::ReadOnly)) {   // 20261026 ZJH 读不开：不知道被改过没有，不写
                if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "标定文件 %1 读不开（被占用？）：这一步先不撤").arg(strCalibFile);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 不撤
            }
            const QByteArray baNow = bNowExists ? fNow.readAll() : QByteArray();   // 20261026 ZJH 此刻的字节
            fNow.close();      // 20261031 ZJH 读完就关
            if (bNowExists != bExpectExists || baNow != baExpect) {   // 20261026 ZJH 之后又标过
                if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "工位「%1」的标定在这一步之后又被改过：不撤，免得盖掉新的标定").arg(strStation);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 不撤
            }
            const quartz::vision::StationDef* pDefNow = solution.station(strStation);   // 20261026 ZJH 此刻的工位
            const QString strPathNow = pDefNow ? pDefNow->calibrationOf(strCamKey) : QString();   // 20261026 ZJH 此刻的路径（写文件失败时换回；20261111 ZJH P4：这台相机的）
            if (!solution.setStationCameraCalibration(strStation, strCamKey, strPath, &strPutErr)) {   // 20261025 ZJH 方案里的路径
                if (pWhy) *pWhy = strPutErr;  // 20261031 ZJH 说明原因
                return false;   // 20261026 ZJH 什么都没动
            }
            bool bFileOk = true;   // 20261026 ZJH 文件换成了
            if (!bExists) {        // 20261031 ZJH 目标状态是没有文件
                if (QFile::exists(strCalibFile) && !QFile::remove(strCalibFile)) {   // 20261025 ZJH 原来没有：删掉
                    if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "删不掉标定文件 %1").arg(strCalibFile);  // 20261031 ZJH 说明原因
                    bFileOk = false;  // 20261031 ZJH 文件没换成
                }
            } else if (!quartz::foundation::writeFileAtomic(strCalibFile, ba, false, &strPutErr)) {   // 20261025 ZJH 原子写回
                if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "写不回标定文件 %1：%2").arg(strCalibFile, strPutErr);  // 20261031 ZJH 说明原因
                bFileOk = false;      // 20261031 ZJH 文件没换成
            }
            if (!bFileOk) {   // 20261026 ZJH 文件没换成：路径换回去（不留半截）
                QString strBackErr;   // 20261026 ZJH 换回失败的原因（只记日志）
                if (!solution.setStationCameraCalibration(strStation, strCamKey, strPathNow, &strBackErr)) QZ_LOGW("main", QStringLiteral("标定路径换不回去：%1").arg(strBackErr));  // 20261031 ZJH 换回原路径，换不回只记日志
                return false;         // 20261031 ZJH 失败
            }
            // 20261026 ZJH 评审：同「保存」——这个工位的图集批跑作废、统计清掉（撤后按图集定限用的不能是另一份标定下的统计）
            if (batchRunner.busy() && batchRunner.station() == strStation) {
                bBatchStale = true;  // 20261031 ZJH 作废这一批的统计
                batchRunner.cancel();  // 20261031 ZJH 取消批次
            }
            window.setImageSetStats(strStation, {});  // 20261031 ZJH 运行画面的图集统计清掉
            setup.dropImageSetStats(strStation);      // 20261031 ZJH 节点设置窗口的图集统计清掉
            // 20261029 ZJH 审核 A6-1：经 reassembleFromUi——产线忙时记成欠装、忙完补做（原来忙时被拒、不记欠装，撤回去的标定不生效）
            if (!quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::Calibration, &strPutErr) && pWhy) {
                *pWhy = QCoreApplication::translate("quartz::app::main", "标定已换回，但重装工位失败：%1").arg(strPutErr);   // 20261025 ZJH 文件与路径换回了：照样算撤成
            }
            return true;  // 20261031 ZJH 文件与路径都换好了
        };
        // 20261031 ZJH 登记一步只撤标定结果的撤销：撤销换回保存前、重做换回保存后
        undoSession.recordAction(QCoreApplication::translate("quartz::app::main", "标定工位「%1」（撤销只撤标定结果，平台不走回去）").arg(strStation),
                                 [fnPutCalib, bHadCalib, baOldCalib, baNewCalib, strOldCalibPath](QString* pWhy) {   // 20261025 ZJH 撤销：换回之前（20261026 ZJH 此刻得是保存后的）
                                     return fnPutCalib(true, baNewCalib, bHadCalib, baOldCalib, strOldCalibPath, pWhy);  // 20261031 ZJH 此刻应是保存后的状态，换回保存前
                                 },
                                 [fnPutCalib, bHadCalib, baOldCalib, baNewCalib, strNewCalibPath](QString* pWhy) {   // 20261025 ZJH 重做：换回之后（20261026 ZJH 此刻得是保存前的）
                                     return fnPutCalib(bHadCalib, baOldCalib, true, baNewCalib, strNewCalibPath, pWhy);  // 20261031 ZJH 此刻应是保存前的状态，换回保存后
                                 });
    });

    // 20260929 ZJH M9 C4b：设备窗口（相机页 + 工位页）。与节点设置窗口同形态：栈上单例、关窗只隐藏。它不认识装配器：
    // 参数描述、在线改参、预览、重建、枚举、相机状态都从这里给钩子。预览桥单独一个——桥是单消费者，与运行画面共用会分走帧
    quartz::ui::PreviewBridge deviceBridge;
    quartz::ui::DeviceHooks devHooks;  // 20261031 ZJH 交给设备窗口的钩子
    // 20261031 ZJH 读相机某个参数的描述与当前值
    devHooks.fnFeatureInfo = [&assembler](const QString& strCam, const QString& strKey, quartz::vision::FeatureInfo* pOut, QString* pErrFi) {
        return assembler.cameraFeatureInfo(strCam, strKey, pOut, pErrFi);                     // 20261031 ZJH 经装配器问相机
    };
    // 20261031 ZJH 在线改相机参数（20261102 ZJH 决定 U2 删 BV：原来成功后还要同步对位端口的曝光 / 增益基准，对位接线删了）
    devHooks.fnApplyLive = [&assembler](const QString& strCam, const QString& strKey, const QString& strValue, QString* pErrLv) {
        return assembler.setCameraFeature(strCam, strKey, strValue, pErrLv);   // 20261006 ZJH 写相机并进重连回放副本；交回写成没有
    };
    // 20261031 ZJH 设备窗口的预览：进入时帧只送设备预览桥，退出时接回检测
    devHooks.fnPreview = [&assembler, &deviceBridge](const QString& strCam, bool bEnter, QString* pErrPv) {
        if (bEnter) return assembler.beginPreview(strCam, [&deviceBridge](const quartz::abi::FramePtr& pFrame) { deviceBridge.postFrame(pFrame); }, pErrPv);  // 20261031 ZJH 进预览：自由出图送设备预览桥
        return assembler.endPreview(strCam, pErrPv);  // 20261031 ZJH 退预览：交回装配层恢复
    };
    devHooks.fnIsPreviewing = [&assembler](const QString& strCam) { return assembler.isPreviewing(strCam); };  // 20261031 ZJH 这台相机是否在预览中
    // 20261004 ZJH 装完起不起由设备窗口说（原来这里自己判 assembler.started()）：绑相机后重装失败要退回原绑定再装一次，
    // 第一次失败已经把产线停了，第二次得按绑定之前的运行态起——只有设备窗口记得那时在不在跑。平常它传的就是 fnRunning 的当前值
    devHooks.fnRebuild = [&](bool bRunAfter, QString* pErrRb) {
        // 20261015 ZJH Q13a：经产线运行时重装；起不起照设备窗口传入（它记得绑定之前的运行态）
        return lineRt.reassemble(quartz::vision::LineCaller{quartz::vision::LineSource::Reassemble, QString()},
                                 quartz::app::reassemblePolicyFor(quartz::app::ReassemblePath::DeviceRebuild, bRunAfter), pErrRb);
    };
    devHooks.fnRunning = [&assembler] { return assembler.started(); };   // 20261004 ZJH 产线此刻在不在跑
    // 20261031 ZJH 枚举本机所有相机：各品牌插件逐个问，再加通用 GenICam
    devHooks.fnEnumerate = [&camHost]() {
        QVector<quartz::vision::CameraInfo> vecAll;   // 各品牌插件枚举到的相机
        // 20261031 ZJH 逐个已加载的相机品牌插件
        for (const QString& strBrand : camHost.brands()) {
            const QuartzCameraVTable* pVt = camHost.vtableOf(strBrand);  // 20261031 ZJH 这个品牌插件的函数表
            if (!pVt) continue;                    // 20261031 ZJH 取不到：跳过
            quartz::vision::CameraSpec spec;       // 20261031 ZJH 只为枚举临时建的相机规格
            spec.strName = QStringLiteral("枚举");   // 20260930 ZJH P6f：看门狗 / 采集线程的名字（键），照旧中文（i18n: skip）
            spec.strBrand = strBrand;                      // 20261031 ZJH 品牌
            quartz::vision::PluginCamera cam(pVt, spec);   // 只为调它的 enumerate：插件枚举不需要打开相机（插件 DLL 常驻、绝不卸载）
            vecAll += cam.enumerate();                     // 20261031 ZJH 收下这个品牌枚举到的相机
        }
        // 20260929 ZJH M9 C5：通用 GenICam（GenICamTL 接口）——接口没装时它自己返回空、不碰 HALCON
        quartz::vision::CameraSpec gspec;
        gspec.strName = QStringLiteral("枚举");   // 看门狗 / 采集线程的名字（键）（i18n: skip）
        gspec.strBrand = QStringLiteral("GenICam");  // 20261031 ZJH 通用 GenICam 品牌
        quartz::vision::HalconAcqCamera gcam(gspec);  // 20261031 ZJH 只为枚举临时建的 HALCON 采集相机
        vecAll += gcam.enumerate();                   // 20261031 ZJH 收下它枚举到的相机
        return vecAll;  // 20261031 ZJH 交回全部
    };
    // 20261014 ZJH Q10c 评审 B-I3b / B-I4：设备窗口导入采集序列——动作进行中的装配工位、装配好的 IO 设备的光源路数
    devHooks.fnAsmBusy = [&asmAsm] { return asmAsm.busyStation(); };
    devHooks.fnIoLightCounts = [&solution, &assembler] {   // 20261014 ZJH 设备窗口核序列的光源通道上限
        QMap<QString, int> map;   // 20261014 ZJH 设备 → 光源路数
        for (const QString& strDev : solution.ioDeviceNames()) {   // 20261014 ZJH 方案里的 IO 设备
            quartz::vision::IoDevice* pIo = assembler.ioDevice(strDev);   // 20261014 ZJH 装配好的那台
            map.insert(strDev, pIo ? pIo->lightCount() : -1);   // 20261014 ZJH 没装配上 = −1（不知道，不核）
        }
        return map;   // 20261014 ZJH 交回
    };
    // 20261031 ZJH 相机此刻的连接状态文字
    devHooks.fnCameraState = [&assembler](const QString& strCam) {
        if (!assembler.camera(strCam)) return QString();   // 没装配
        for (const quartz::vision::CameraStats& cs : assembler.collectStats().cameras) if (cs.strName == strCam) return cs.strState;  // 20261031 ZJH 在统计里按名字找这台，找到就返回它的状态
        return QStringLiteral("Connected");                // 20261031 ZJH 统计里没有：当已连接
    };
    // 20260929 ZJH M9 C6d：IO 页的三个钩子（读状态、手动写输出、手动设光源；后两个记审计），实现在 DeviceIoHooks.cpp（抽出来好测）
    // 20261029 ZJH 审核 A6-6：带上当前方案——产线在跑时手动写被占用的输出线（结果线、同步线、塔灯、装配握手线）拒并点名
    quartz::app::installIoHooks(&devHooks, &assembler, &solution);
    // 20261014 ZJH Q11b-T5：运动页的四个钩子（读状态、点动经装配工位的中枢借用、停止并中止在跑的动作、复位故障；点动 / 停止 / 复位记审计），
    // 实现在 DeviceMotionHooks.cpp（抽出来好测）。asmAsm 在 deviceWin 之前建、之后拆
    quartz::app::installMotionHooks(&devHooks, &assembler, &asmAsm);
    // 20261020 ZJH Q15b：通讯页的钩子（插件、实例、参数声明、校验、增删改、启停、日志、内置条目；写类存盘并记审计），实现在 DeviceCommHooks.cpp。
    // commHost 在 deviceWin 之前建、之后拆
    quartz::app::installCommHooks(&devHooks.comm, &commHost, fnLineInfo, Paths::pluginsComm());
    // 20261014 ZJH Q11b 评审 A-S2：设备窗口「停止」顺带中止精度体检——体检借着中枢走位时中枢的中止管不到它（停止已锁住设备，它之后的下发、
    // 回起点都会被拒；这里让它这一拍做完就收，不接着跑任务表的下一项）。体检控制器在后面建，建好再接上（QPointer：控制器先析构时自动变空）
    QPointer<quartz::ui::PrecisionPageController> pPrecisionForHalt;
    // 20261031 ZJH 包一层停止：先锁住设备停轴，再让精度体检这一拍做完就停
    devHooks.fnMotionHalt = [fnHalt = devHooks.fnMotionHalt, &pPrecisionForHalt](const QString& strDev, QString* pErr) {
        const bool bOk = fnHalt(strDev, pErr);                 // 20261014 ZJH 锁住、停全部轴、收掉点动、中止在跑的动作
        if (pPrecisionForHalt) pPrecisionForHalt->abort();     // 20261014 ZJH 体检这一拍做完就停（没在跑时什么都不做）
        return bOk;  // 20261031 ZJH 停止本身成功没有
    };
    quartz::ui::DeviceWindow deviceWin(solution, devHooks, &deviceBridge);  // 20261031 ZJH 设备窗口，持方案与钩子，预览帧走自己的桥
    // 20261027 ZJH P2-h3：设备窗口挂成主窗口调机态的第 6 号子页（不再是顶层窗口：里面的确认 / 选文件框从 3 级压到 2 级）。
    // deviceWin 在 window 之后建、先析构：析构时自己从主窗口面板区摘掉
    window.setDevicePage(&deviceWin, [&deviceWin] { deviceWin.enterPage(); }, [&deviceWin] { deviceWin.leavePage(); });
    QObject::connect(&window, &quartz::ui::RunWindow::deviceRequested, &deviceWin, [&deviceWin] { deviceWin.open(); });  // 20261031 ZJH 顶栏「设备」：打开设备页
    // 20261024 ZJH P2-a3（20261103 ZJH 挪到这里：图像源页改工位相机表也用它）：调机态左栏「＋ 加工位 / 删除工位」的组合根那一跳（StationEdit：产线闸 → 改方案 → 清同流程其它配方的参数键 → 重装 → 重铺）。
    // 从机不给（流程由主机推来，本机改了下次推送就被盖掉）——在用的地方按 bIsSlave 拦
    const auto fnStationEditHooks = [&lineRt, &window](const QString& strHint, const QString& strKeep) {
        quartz::app::StationEditHooks h;   // 20261024 ZJH 三样
        // 20261024 ZJH 产线闸：受 PLC 控制且没接管拒（同 LineRuntime::reassemble 记欠装的口径，只是提前到改方案之前）；
        // 评审 A-4：产线忙（优雅停止在等、换型、重装）也拒——那时重装直接失败、不记欠装，方案与运行对不上没人补（单次运行、停机会记欠装 / 复位时装，放行）
        h.fnLineGate = [&lineRt](QString* pWhy) {
            if (!lineRt.uiMayControl(pWhy)) return false;   // 20261024 ZJH 受控没接管
            if (lineRt.busy()) {                            // 20261024 ZJH 忙
                if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "产线忙：%1").arg(lineRt.busyWhat());  // 20261031 ZJH 说明产线在忙什么
                return false;  // 20261031 ZJH 不放行
            }
            return true;   // 20261024 ZJH 放行
        };
        h.fnReassemble = [&lineRt](QString* pErrRb) {   // 20261024 ZJH 经产线运行时全量重装（保持原运行态，同改拍照位置表）
            // 20261031 ZJH 按「重装」来源、拍照位置表的策略全量重装
            return lineRt.reassemble(quartz::vision::LineCaller{quartz::vision::LineSource::Reassemble, QString()},
                                     quartz::app::reassemblePolicyFor(quartz::app::ReassemblePath::AsmTable, false), pErrRb);
        };
        h.fnAfter = [&window, strHint, strKeep] { window.reloadStations(strHint, strKeep); };   // 20261024 ZJH 重铺，选到该选的工位
        return h;  // 20261031 ZJH 返回三样钩子
    };
    // 20261026 ZJH P2-c3：工具流程面板「图像源」页就地改曝光 / 增益——与设备窗口同一份读写（现读相机值、在线下发；20261102 ZJH 删 BV：「对位基线跟着换」随对位接线删除）
    // 20261103 ZJH 同一流程的配方文件（评审 Important：移除相机时要看别的配方里有没有图像源在读它）——方案库在后面才建，这里先留个口子，建好后填上
    std::function<quartz::app::SiblingRecipes()> fnSiblingRecipes;
    {
        quartz::ui::SourceCameraHooks srcHooks;            // 20261026 ZJH 页上的钩子
        srcHooks.fnFeatureInfo = devHooks.fnFeatureInfo;   // 20261026 ZJH 读相机此刻的值与范围
        srcHooks.fnApplyLive = devHooks.fnApplyLive;       // 20261026 ZJH 在线下发
        srcHooks.fnOpenCalib = [&window](const QString& strSt, const QString& strCam) { window.requestCalibration(strSt, strCam); };   // 20261026 ZJH 「去标定…」走运行画面标定入口（调机态 + 标定权限）
        srcHooks.fnMmPerPixel = [&assembler](const QString& strSt, const QString& strCam) {   // 20261026 ZJH 工位标定的像素当量（工位运行器载入的那一份；20261111 ZJH P4：按相机）
            quartz::vision::StationRunner* pRunner = assembler.runner(strSt);   // 20261026 ZJH 此刻的运行器（重装后是新的，现取）
            const quartz::abi::ICalibView* pCalib = pRunner ? pRunner->calibrationOf(strCam) : nullptr;   // 20261026 ZJH 它载入的标定（构造后只读）；空相机 = 主相机
            return (pCalib && pCalib->hasScale()) ? pCalib->mmPerPixel() : 0.0;   // 20261026 ZJH 没装起来 / 没标定 = 0
        };
        srcHooks.fnCalibNote = [&assembler](const QString& strSt, const QString& strCam) {   // 20261111 ZJH 两层共存：工位标定的状态说明（叠用 / 没叠用 / 映射要重做 / 比例 X ≠ Y；P4：按相机）
            quartz::vision::StationRunner* pRunner = assembler.runner(strSt);   // 20261111 ZJH 此刻的运行器
            const quartz::abi::ICalibView* pCalib = pRunner ? pRunner->calibrationOf(strCam) : nullptr;   // 20261111 ZJH 它载入的标定
            return pCalib ? pCalib->statusNote() : QString();   // 20261111 ZJH 没标定 = 没有要说的
        };
        // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：图像源页加 / 移除相机、图像源接新相机——同增删工位那一跳（产线闸 → 改方案 → 重装 → 重铺，留在这个工位）。
        // 从机不给（流程由主机推来，本机改了下次推送就被盖掉；页上的加 / 移除灰着）
        if (!bIsSlave) srcHooks.fnSetStationCameras = [&solution, &fnSiblingRecipes, &deviceWin, fnStationEditHooks](const QString& strSt, const QStringList& lstCams, const QString& strNode,
                                                                                           const QString& strNodeCam, QString* pWhy) {
            quartz::app::StationCameraEdit edit;   // 20261103 ZJH 这一次改什么
            edit.strStation = strSt;               // 20261103 ZJH 工位
            edit.lstCameras = lstCams;             // 20261103 ZJH 改后的相机表
            edit.strSourceNode = strNode;          // 20261103 ZJH 顺带改的图像源（空 = 不改）
            edit.strSourceCamera = strNodeCam;     // 20261103 ZJH 它读的相机
            if (fnSiblingRecipes) edit.sib = fnSiblingRecipes();   // 20261103 ZJH 同一流程的配方（方案库建好后才有）
            const bool bOk = quartz::app::setStationCamerasOnLine(&solution, edit, s_pAsmAsm,
                                                                  fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "改了工位「%1」的相机").arg(strSt), strSt), pWhy);
            if (bOk) deviceWin.refreshAfterUndo(true);   // 20261103 ZJH 评审 Minor：设备窗口开着就按方案重读（撤销那头本来就调它，做的这头补上）
            return bOk;   // 20261103 ZJH 交回
        };
        // 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发，与设备页写同一处、进栈」）：图像源页改工位触发——同增删工位那一跳（产线闸 → 写方案 → 重装 → 重铺，留在这个工位）。
        // 从机不给（同上）
        if (!bIsSlave) srcHooks.fnSetStationTrigger = [&solution, &deviceWin, fnStationEditHooks](const QString& strSt, quartz::vision::TriggerMode mode, QString* pWhy) {
            const bool bOk = quartz::app::setStationTriggerOnLine(&solution, strSt, mode, s_pAsmAsm,
                                                                  fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "改了工位「%1」的触发").arg(strSt), strSt), pWhy);
            if (bOk) deviceWin.refreshAfterUndo(true);   // 20261103 ZJH 设备页开着就按方案重读（触发那一列跟上）
            return bOk;   // 20261103 ZJH 交回
        };
        // 20261104 ZJH P3a（设计 2026-11-03-quartz-field-layout-design §4 P3「等帧超时进右栏」）：图像源工具页右栏改工位的等帧超时——同改触发那一跳
        //（产线闸 → 写方案 → 重装 → 重铺，留在这个工位）；从机不给（同上）
        if (!bIsSlave) srcHooks.fnSetStationTimeout = [&solution, &deviceWin, fnStationEditHooks](const QString& strSt, int nTimeoutMs, QString* pWhy) {
            const bool bOk = quartz::app::setStationTimeoutOnLine(&solution, strSt, nTimeoutMs, s_pAsmAsm,
                                                                  fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "改了工位「%1」的等帧超时").arg(strSt), strSt), pWhy);
            if (bOk) deviceWin.refreshAfterUndo(true);   // 20261104 ZJH 设备页开着就按方案重读（超时那一列跟上）
            return bOk;   // 20261104 ZJH 交回
        };
        editor.setSourceCameraHooks(srcHooks);   // 20261026 ZJH 交编辑器（它再加一个撤销后刷新）
    }
    // 20261026 ZJH 页上改了 / 撤回了相机参数：设备窗口开着就按方案重读（轻量：不枚举相机）
    // 20261026 ZJH 评审 I4：只重建参数表（开着、看的正是这台；先写掉它防抖中的改动），不做整窗刷新
    QObject::connect(&editor, &quartz::ui::FlowEditController::cameraFeatureEdited, &deviceWin, [&deviceWin](const QString& strCam) { deviceWin.refreshFeatureTableFor(strCam); });
    // 20261020 ZJH Q15b：通讯插件宿主的两条推送（排队发、合并）接到设备窗口的通讯页（09 收不到 10 的信号类型，在这里接）
    QObject::connect(&commHost, &quartz::app::CommPluginHost::instancesChanged, &deviceWin, [&deviceWin] { deviceWin.commInstancesChanged(); });
    // 20261031 ZJH 插件实例日志变了：刷新那个实例的日志
    QObject::connect(&commHost, &quartz::app::CommPluginHost::instanceLogChanged, &deviceWin, [&deviceWin](int nId) { deviceWin.commLogChanged(nId); });
    // 20261004 ZJH 设备窗口改了方案（加相机并绑工位时会把图像源改成相机取图）→ 编辑器与运行画面的参数面板重读方案。
    // 这条信号原来没人接：设备窗口改的值要等重新选中节点才显示出来
    QObject::connect(&deviceWin, &quartz::ui::DeviceWindow::solutionEdited, &editor, [&editor, &window] {
        editor.refreshParams();  // 20261031 ZJH 编辑器参数面板重读
        window.refreshParams();  // 20261031 ZJH 运行画面参数页重读
    });
    // 主窗口关了设备窗口一起关（与编辑器、节点设置窗口同一个理由：互不为父子，quitOnLastWindowClosed 会等它）
    QObject::connect(&window, &quartz::ui::RunWindow::closing, &deviceWin, [&deviceWin] { deviceWin.close(); });
    // 设备窗口里的预览会把那台相机从检测取流上摘下来：回到生产态、或换人后没有「设备设置」权限，都要把窗口连同预览一起收掉，
    // 否则生产态下那台相机一直不出检测结果，而能停预览的窗口还可能是上一个人开的。
    // 20261027 ZJH P2-h3：挂成了主窗口的页——这两件事由主窗口切页做（离页钩子 leavePage：退预览、写掉防抖中的），这里原来切态 / 换人关窗的两条删掉
    // （留着的话：哪条路先把当前页藏了，顶栏「设备」再切同一页号会早退，盖页留一块空白）

    // 20261102 ZJH 决定 U2 删 BV：原来在这里的对位窗口（挂成第 7 号子页）、BV 导入的重装与前后钩子、运行画面对位面板的状态来源随 BV 删除
    // 20261010 ZJH Q1-13 装配界面（阶段板 / 动作条 / 工步追踪）的钩子。每次现取装配器手上的中枢与运行时——换型 / 重装之后它们都是新的，
    // 不能在这里捕获某一个实例。全部只在界面线程上调：中枢的忙与最近完成、运行时的定义 / 引擎变量 / 追踪都是加锁的快照
    {
        quartz::ui::AssemblyHooks asmHooks;   // 20261010 ZJH 钩子
        // 20261010 ZJH 手动发动作（来源 = 手动）：没装配上就说清楚；忙 / 非法由中枢回原因
        asmHooks.fnFire = [&lineRt](const QString& strSt, quartz::assembly::AsmAction eAction, QString* pErr) {
            // 20261015 ZJH Q13a 评审 A-M7：产线生命周期动作进行中（停止在等动作做完、换型、重装）不发——优雅停止只让 PLC / 机器人不接新命令，
            // 手动这条原来照收，再点一次会把等待拖到超时、动作最后被中止
            if (lineRt.busy()) {
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "产线正忙（%1）：手动动作先不发").arg(lineRt.busyWhat());  // 20261031 ZJH 说明产线在忙什么
                return false;  // 20261031 ZJH 不发
            }
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;   // 20261010 ZJH 这个工位的中枢
            if (!pHub) {       // 20261031 ZJH 没装配上：发不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 失败
            }
            quint64 nReq = 0;                                         // 20261010 ZJH 请求号（界面不用）
            quartz::assembly::AsmErr eErr = quartz::assembly::AsmErr::None;   // 20261010 ZJH 拒绝时的错误码（原因在 pErr 里）
            // 20261031 ZJH 以手动来源发动作，忙或非法由中枢拒并给原因
            return pHub->fire(quartz::assembly::AsmRequest{eAction, quartz::assembly::AsmSource::Manual, -1, 0}, &nReq, &eErr, pErr);
        };
        // 20261010 ZJH 状态快照
        asmHooks.fnStatus = [&assembler](const QString& strSt) {
            quartz::ui::AsmStatusView v;   // 20261010 ZJH 缺省 = 没装配
            // 20261031 ZJH 现取这个工位的中枢
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;
            // 20261031 ZJH 现取这个工位的运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pHub || !pRt) return v;   // 20261010 ZJH 没装配上
            v.bHasRuntime = true;                   // 20261031 ZJH 装配上了
            v.bLineRunning = assembler.started();   // 20261010 ZJH Q1-15：产线没起时动作发不出去（工位没在运行），界面提示先按「启动」
            v.bBusy = pHub->busy();             // 20261031 ZJH 中枢是否在跑动作
            v.strBorrower = pHub->borrower();   // 20261012 ZJH Q6 评审 B-I3：借走中枢的是谁（看板写「精度体检占用」）
            v.strVarsOwner = pRt->vars().owner();   // 20261102 ZJH 第 2 刀 P2：这份引擎变量是谁的（配方的资产前缀；界面改动时带回去核对）
            v.last = pHub->last();              // 20261031 ZJH 最近一次完成的动作
            v.lastCalib = pHub->lastCalib();    // 20261106 ZJH 现场简化 P4：最近一次标定（跑完或被拒）
            v.nCalibStep = pRt->calibStep();    // 20261106 ZJH 标定走位走到第几步
            v.nCalibPlanned = pRt->calibPlanned();   // 20261106 ZJH 主走位一共几步
            v.nTraceRev = pRt->trace().revision();          // 20261031 ZJH 追踪表的版本号，界面据此判要不要重取
            v.vars = pRt->vars().snapshot();                // 20261031 ZJH 引擎变量快照
            v.lstWarnings = s_pAsmAsm->warningsOf(strSt);   // 20261011 ZJH Q2a-T8 装配告警（Q1 M2：动作条下显示）
            v.lstLive = pRt->liveNodes();                    // 20261011 ZJH Q2a-T8 本轮已开跑的节点（Q1 M5：卡片逐段亮起）
            v.vecResiduals = pHub->residualHistory();        // 20261011 ZJH Q3-T1 残差环（看板散点）
            v.strRobotLink = s_pAsmAsm->robotStatusText(strSt, &v.bRobotLink);   // 20261012 ZJH Q9a-T4 阶段板「机器人」按钮
            return v;  // 20261031 ZJH 交回状态快照
        };
        // 20261010 ZJH 工步追踪快照（最旧在前）
        asmHooks.fnTrace = [](const QString& strSt) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            return pRt ? pRt->trace().snapshot() : QVector<quartz::assembly::AsmTraceEntry>();  // 20261031 ZJH 有运行时就给追踪快照，否则空表
        };
        // 20261011 ZJH Q2a-T8 检查器：胶囊、重放、参数镜像、审计行（现取运行时：换型 / 重装之后是新的）
        asmHooks.fnCapsule = [](const QString& strSt, const QString& strNode, quartz::assembly::AsmCapsule* pOut) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            return pRt && pRt->capsule(strNode, pOut);  // 20261031 ZJH 有运行时且取到这个节点的胶囊才算有
        };
        // 20261031 ZJH 重放某个节点：只读运行时，不拍照、不动平台
        asmHooks.fnReplay = [](const QString& strSt, const QString& strNode) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) {  // 20261031 ZJH 没装配上：返回带原因的空结果
                quartz::assembly::AsmReplayResult r;   // 20261011 ZJH 没装配上：说清楚
                r.strWhy = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return r;  // 20261031 ZJH 交回
            }
            return quartz::assembly::asmReplay(*pRt, strNode);   // 20261011 ZJH 只读运行时，不拍照、不动平台
        };
        // 20261031 ZJH 节点参数镜像
        asmHooks.fnNodeParams = [](const QString& strSt, const QString& strNode) {
            // 20261031 ZJH 现取这个装配工位的运行时，没装配上为空
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            return pRt ? pRt->nodeParams(strNode) : quartz::abi::ParamSet();  // 20261031 ZJH 有运行时就取节点参数镜像，否则空参数
        };
        // 20261011 ZJH 审计行：读审计文件尾部（最多 256 KB，够最近几百条）；检查器自己挑这个工位这个节点的
        asmHooks.fnAudit = [](const QString&, const QString&) {
            QFile f(Paths::logs() + QStringLiteral("/audit.log"));    // 20261031 ZJH 审计文件
            if (!f.open(QIODevice::ReadOnly)) return QStringList();   // 20261011 ZJH 没有审计文件：没有改动记录
            constexpr qint64 kTail = 256 * 1024;                       // 20261011 ZJH 只读尾部
            if (f.size() > kTail) f.seek(f.size() - kTail);            // 20261031 ZJH 文件比尾部上限大：跳到尾部开始读
            QStringList lst = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);  // 20261031 ZJH 按行拆开，去掉空行
            if (f.size() > kTail && !lst.isEmpty()) lst.removeFirst();   // 20261011 ZJH 从中间截的第一行不完整
            return lst;  // 20261031 ZJH 返回最近的审计行
        };
        // 20261102 ZJH 第 2 刀 P2（U1：品种并进配方）：换品种钩子与品种出口（写回方案、记审计、作废模板状态）去掉了——
        // 运行中不再切品种；引擎变量随配方（换配方整份重装，运行时连同它换新）
        // 20261010 ZJH Q1-14 改拍照位置表：忙时拒；改表（重生成主干、增删位置工位、记审计——方案原样不动或整份改成）→
        // 结构变了，全量重装（与设备窗口 fnRebuild 同一套：停链路 → 停装配器 → 装配，原来在跑的再起）→ 运行画面重铺。
        // 返回真 = 表已进方案；重装没成时 *pErr 带告警（表照样生效，界面标出来）
        // 20261010 ZJH 评审 I2 / I3：编排挪进 applyAssemblyTable（与用例共用一份）；这里只给两段组合根才做得了的事：全量重装、运行画面重铺
        asmHooks.fnApplyTable = [&](const QString& strSt, const QVector<quartz::assembly::AsmPosition>& vecRows, QString* pErr) {
            quartz::app::AsmTableApplyHooks tableHooks;  // 20261031 ZJH 交给改表编排的两段组合根钩子
            // 20261010 ZJH 全量重装：与设备窗口 fnRebuild 同一套（停链路 → 停装配器 → 装配），重装之后起不起按改表之前的运行态
            tableHooks.fnReassemble = [&](QString* pErrRb) {
                // 20261015 ZJH Q13a：经产线运行时重装（保持原运行态；编辑器欠的重装由运行时在装配成功后作废）
                // 20261029 ZJH 审核 A6-1：经 reassembleFromUi——产线忙时记成欠装、忙完补做（原来忙时被拒、不记欠装，表进了方案、运行还是旧表）
                return quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::AsmTable, pErrRb);
            };
            // 20261010 ZJH 运行画面重铺（新的位置工位上网格、阶段板按新表重排），留在这个装配工位上
            tableHooks.fnAfter = [&window, strSt] {
                // 20261031 ZJH 重铺并说明位置工位已按新表增删，留在这个装配工位上
                window.reloadStations(QCoreApplication::translate("quartz::app::main", "拍照位置表改了：位置工位已按新表增删，编辑区按新主干重读"), strSt);
            };
            // 20261031 ZJH 改表编排：忙时拒、改方案、全量重装、重铺
            return quartz::app::applyAssemblyTable(&solution, strSt, vecRows, s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr, tableHooks, pErr);
        };
        // 20261011 ZJH Q2a-T11 改卡槽表（阶段板卡槽区：挂 / 摘 / 改挂法）：同改位置表——编排在 applyAssemblySlots（与用例共用），
        // 这里给组合根才做得了的两段：全量重装（位置工位流程变了、记录工位增删了）、运行画面重铺
        asmHooks.fnApplySlots = [&](const QString& strSt, const QVector<quartz::assembly::AsmSlot>& vecSlots, QString* pErr) {
            quartz::app::AsmTableApplyHooks slotHooks;  // 20261031 ZJH 交给改卡槽编排的两段组合根钩子
            // 20261031 ZJH 全量重装，与改位置表同一套
            slotHooks.fnReassemble = [&](QString* pErrRb) {
                // 20261015 ZJH Q13a：经产线运行时重装（同改位置表）
                // 20261029 ZJH 审核 A6-1：经 reassembleFromUi——产线忙时记成欠装、忙完补做（同改位置表）
                return quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::AsmTable, pErrRb);
            };
            // 20261031 ZJH 重铺：留在这个装配工位上
            slotHooks.fnAfter = [&window, strSt] {
                // 20261031 ZJH 说明位置工位与记录工位已按卡槽表挂好
                window.reloadStations(QCoreApplication::translate("quartz::app::main", "卡槽改了：位置工位 / 记录工位已按卡槽表挂好，编辑区重读"), strSt);
            };
            // 20261031 ZJH 改卡槽编排：忙时拒、改方案、全量重装、重铺
            return quartz::app::applyAssemblySlots(&solution, strSt, vecSlots, s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr, slotHooks, pErr);
        };
        // 20261011 ZJH Q2a 评审 I3（设计 §3.2）：检查器补偿节点页改一个补偿量——改当前品种的引擎变量、落盘、记审计都在运行时里做；
        // 现取运行时（换型 / 重装之后是新的），没装配上就说清楚
        asmHooks.fnSetOffset = [](const QString& strSt, const QString& strOwner, int nRow, int nAxis, double dValue, QString* pErr) {
            // 20261031 ZJH 现取运行时，换型或重装之后是新的
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) {         // 20261031 ZJH 没装配上：改不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;   // 20261011 ZJH 没装配上：改不了
            }
            // 20261029 ZJH 审核 A3-2：带上界面上看到的品种——认品种 / 行 / 轴 / 有限数 / 落盘由运行时判
            return pRt->setOffset(strOwner, nRow, nAxis, dValue, pErr);   // 20261029 ZJH 交回改没改成（换过配方也拒）
        };
        // 20261012 ZJH Q7-T5：检查器补偿节点页「EWMA 偏置」清零——归零、落盘、记审计都在运行时里做；现取运行时，没装配上就说清楚
        asmHooks.fnClearBias = [](const QString& strSt, const QString& strOwner, QString* pErr) {
            // 20261031 ZJH 现取运行时，换型或重装之后是新的
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) {         // 20261031 ZJH 没装配上：清不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;   // 20261012 ZJH 没装配上：清不了
            }
            return pRt->clearBias(strOwner, pErr);   // 20261012 ZJH 认配方、归零、落盘、记审计
        };
        // 20261012 ZJH Q8 机台示意（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.5）：取示意 / 改机台设置 / 导入 DXF，
        // 编排在 AsmMachineWiring（与用例台架共用）。装配上了交运行时（标定与引擎变量取它手里的），没装配上读盘（按文件戳缓存）；
        // 都在界面线程：导入时 HALCON 读一次 DXF（≤ 20 MB，大图可能几百毫秒），示意之后用缓存
        asmHooks.fnMachine = [&solution](const QString& strSt) {
            // 20261031 ZJH 现取运行时，没装配上为空则读盘
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            return quartz::app::assemblyMachineScene(solution, strSt, quartz::foundation::Paths::recipes(), pRt);  // 20261031 ZJH 组出机台示意场景
        };
        // 20261031 ZJH 改机台设置
        asmHooks.fnSetMachine = [&solution](const QString& strSt, const quartz::assembly::AsmMachineDef& m, QString* pErr) {
            return quartz::app::setAssemblyMachineSettings(&solution, strSt, m, pErr);   // 20261012 ZJH 写方案、置脏、记审计
        };
        // 20261031 ZJH 导入 DXF 外形
        asmHooks.fnImportDxf = [&solution](const QString& strSt, const QString& strSrc, QString* pErr) {
            return quartz::app::importAssemblyDxf(&solution, strSt, quartz::foundation::Paths::recipes(), strSrc, pErr);   // 20261012 ZJH 读得出才拷、写方案、记审计
        };
        // 20261013 ZJH Q9c-T6 阶段板「记抓取位」：与向导第 4 步同一条路——中枢一手包办（借 → 读运动输出 → 写引擎变量、落盘、审计 → 一定还）
        asmHooks.fnRecordGrip = [](const QString& strSt, quartz::align::Axis3* pOut, QString* pErr) {
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;   // 20261013 ZJH 这个工位的中枢
            if (!pHub) {        // 20261031 ZJH 没装配上：记不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没在运行：先按顶栏「启动」").arg(strSt);  // 20261031 ZJH 说明原因
                return false;   // 20261013 ZJH 没装配上：记不了
            }
            return pHub->recordGrip(QCoreApplication::translate("quartz::app::main", "记抓取位"), pOut, pErr);               // 20261031 ZJH 中枢一手包办：借、读位姿、写变量、落盘、审计、还
        };
        // 20261013 ZJH Q9c-T6 检查器拾取求解页「清这一槽」：认配方、清、落盘、记审计都在运行时里做；现取运行时，没装配上就说清楚
        asmHooks.fnClearPickSlot = [](const QString& strSt, const QString& strOwner, int nSlot, QString* pErr) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) {         // 20261031 ZJH 没装配上：清不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;   // 20261013 ZJH 没装配上：清不了
            }
            return pRt->clearPickSlot(strOwner, nSlot, pErr);  // 20261031 ZJH 认配方、清这一槽、落盘、记审计
        };
        // 20261026 ZJH P2-g3 设基准：认配方、写、落盘、记审计都在运行时里做；现取运行时，没装配上就说清楚
        asmHooks.fnSetReference = [](const QString& strSt, const QString& strOwner, const QString& strPos, const quartz::align::Pose& pose, QString* pErr) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) {         // 20261031 ZJH 没装配上：设不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;   // 20261026 ZJH 没装配上：设不了
            }
            // 20261027 ZJH P2-g 评审次要 7：动作在跑（闭环正用着基准）时不改——等它跑完
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;
            if (pHub && pHub->busy()) {  // 20261031 ZJH 动作在跑：不改基准
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」动作进行中：跑完再设基准").arg(strSt);  // 20261031 ZJH 说明原因
                return false;            // 20261031 ZJH 失败
            }
            return pRt->setReference(strOwner, strPos, pose, pErr);  // 20261031 ZJH 认配方、写基准、落盘、记审计
        };
        // 20261025 ZJH P2-b5c：撤销引擎变量 / 标定要现取运行时（重装之后是新的一个）
        asmHooks.fnRuntime = [](const QString& strSt) -> std::shared_ptr<quartz::assembly::AsmRuntime> { return s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr; };
        // 20261031 ZJH 位置工位最近一帧的图幅，没有帧时为空尺寸
        // 20261102 ZJH 第 2 刀 P1（A8）：从向导钩子挪到这里——检查器基准段的「用图像中心」也要它（向导取同一份）
        // 20261104 ZJH P5-4：没有产线帧时看这个位置的调机图（六步页卡上「拍」钉的那张；不开线也算拍到过图）
        asmHooks.fnImageSize = [&window, &editor](const QString& strPosSt) {
            quartz::abi::FramePtr pFrame = window.latestFrame(strPosSt);         // 20261026 ZJH 记录缓存里那条带的帧
            if (!pFrame || !pFrame->hoImage.IsInitialized()) pFrame = editor.setupFrameOf(strPosSt);   // 20261104 ZJH 没有：调机图
            if (!pFrame || !pFrame->hoImage.IsInitialized()) return QSize();     // 20261031 ZJH 没有帧或帧里没图：给空尺寸
            Hlong nW = 0;   // 20261026 ZJH 宽
            Hlong nH = 0;   // 20261026 ZJH 高
            pFrame->hoImage.GetImageSize(&nW, &nH);  // 20261031 ZJH 读出宽高
            return QSize(static_cast<int>(nW), static_cast<int>(nH));  // 20261031 ZJH 交回图幅
        };
        window.setAssemblyHooks(asmHooks);  // 20261031 ZJH 交给运行画面，它会在外面包一层撤销登记
        // 20261011 ZJH Q2e-T7 新建装配工位向导（调机态第三页）。新建 / 删除 / 改设置都走组合根那一跳（与用例共用：任一装配工位忙时拒 →
        // 方案里改 → 全量重装 → 运行画面重铺），三处共用一份全量重装（与改位置表 / 改卡槽同一套：停链路 → 停装配器 → 装配，原来在跑的再起）。
        // 本块里的局部 lambda 一律按值捕获进钩子（块结束它就没了）；其余按引用捕获的都是 main 作用域里活到退出的对象
        const std::function<bool(QString*)> fnReassembleAll = [&](QString* pErrRb) {
            // 20261015 ZJH Q13a：经产线运行时重装（保持原运行态）
            // 20261029 ZJH 审核 A6-1：经 reassembleFromUi——产线忙时记成欠装、忙完补做（原来忙时被拒、不记欠装，新建 / 删除的工位进了方案、运行还是旧的）
            return quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::AsmTable, pErrRb);
        };
        quartz::ui::AsmWizardHooks wizHooks;   // 20261011 ZJH 钩子
        // 20261103 ZJH P5：新建 / 删除走左栏工位列表（「加工位」框、「删除工位」，组合根 StationEdit 那一跳），这里不再接
        // 20261031 ZJH 改装配工位的设置：主干与位置工位按新设置重排
        wizHooks.fnApplyDef = [&window, &solution, fnReassembleAll](const QString& strName, const quartz::assembly::AssemblyDef& def, QString* pErr) {
            quartz::app::AsmTableApplyHooks h;  // 20261031 ZJH 交给编排的组合根钩子
            h.fnReassemble = fnReassembleAll;   // 20261031 ZJH 共用的全量重装
            // 20261031 ZJH 重铺，留在这个工位上；20261104 ZJH P5 评审 1：留在左栏此刻选中的那个（换工位时冲刷的是上一个工位的改动，不把人拉回去）
            h.fnAfter = [&window, strName] {
                // 20261031 ZJH 说明已按新设置重排
                window.reloadStationsStayPut(QCoreApplication::translate("quartz::app::main", "装配工位「%1」的设置改了：主干与位置工位已按新设置重排").arg(strName), strName);
            };
            return quartz::app::applyAssemblyDef(&solution, strName, def, s_pAsmAsm, h, pErr);  // 20261031 ZJH 改设置编排：忙时拒、改方案、重装、重铺
        };
        wizHooks.fnApplySlots = asmHooks.fnApplySlots;   // 20261011 ZJH 改卡槽：与阶段板同一个钩子
        // 20261031 ZJH 从方案里取装配工位的设置，向导回显用
        wizHooks.fnDefOf = [&solution](const QString& strName, quartz::assembly::AssemblyDef* pOut) {
            const quartz::vision::StationDef* pSt = solution.station(strName);   // 20261011 ZJH 方案里的这个工位
            return pSt && quartz::assembly::assemblyDefOf(*pSt, pOut, nullptr);  // 20261031 ZJH 工位存在且解析得出设置才算有
        };
        // 20261031 ZJH 列方案里全部工位名
        wizHooks.fnStations = [&solution] {
            QStringList lst;   // 20261011 ZJH 方案里的工位名
            for (const quartz::vision::StationDef& st : solution.stations) lst << st.strName;  // 20261031 ZJH 逐个收工位名
            return lst;        // 20261031 ZJH 返回工位名
        };
        wizHooks.fnCameras = [&solution] { return solution.cameras.keys(); };   // 20261011 ZJH 方案 cameras 段的相机名
        // 20261011 ZJH 能做字读写的通道名（Q2e 评审 I2：ASCII 模板通道不列——它当不了 PLC 命令字与运动输出的通道）
        wizHooks.fnChannels = [&solution] { return quartz::app::asmWordChannels(solution.comm); };
        // 20261012 ZJH Q9a-T3 文本通道名（「机械手」运动输出的候选）
        wizHooks.fnTextChannels = [&solution] { return quartz::app::asmTextChannels(solution.comm); };
        wizHooks.fnMotionDevices = [&solution] { return solution.motionDeviceNames(); };   // 20261014 ZJH Q11b-T4 运动插件的候选
        wizHooks.fnIoDevices = [&solution] { return solution.ioDeviceNames(); };   // 20261013 ZJH Q10a-T6 硬触发同步的候选
        // 20261014 ZJH Q10c-T4 采集序列与各自的问题（向导「采集序列」一行灰掉不可用的并说原因）
        wizHooks.fnAcqSequences = [&solution, &assembler] {
            QMap<QString, int> mapLights;     // 20261014 ZJH Q10c 评审 B-I4：装配好的 IO 设备的光源路数（核光源通道上限，与装配期同一口径）
            for (const QString& strDev : solution.ioDeviceNames()) {   // 20261014 ZJH 方案里的 IO 设备
                quartz::vision::IoDevice* pIo = assembler.ioDevice(strDev);   // 20261014 ZJH 装配好的那台
                mapLights.insert(strDev, pIo ? pIo->lightCount() : -1);   // 20261014 ZJH 没装配上 = −1（不知道，不核）
            }
            QMap<QString, QStringList> map;   // 20261014 ZJH 序列名 → 问题
            for (const QString& strName : quartz::vision::acqSequenceNames(solution)) map.insert(strName, quartz::vision::acqSequenceProblemsIn(solution, strName, mapLights));   // 20261014 ZJH 每条序列带上问题（含光源路数）
            return map;                       // 20261031 ZJH 交给向导
        };
        // 20261014 ZJH Q10a 评审 B-S1：装配好的 IO 设备的输出路数（向导当场核同步线号；没装配上的给 −1 = 不知道）
        wizHooks.fnIoOutputCounts = [&solution, &assembler] {
            QHash<QString, int> map;   // 20261014 ZJH 设备 → 输出路数
            // 20261031 ZJH 逐台方案里的 IO 设备
            for (const QString& strDev : solution.ioDeviceNames()) {
                quartz::vision::IoDevice* pIo = assembler.ioDevice(strDev);   // 20261014 ZJH 装配好的那台
                map.insert(strDev, pIo ? pIo->outputCount() : -1);            // 20261031 ZJH 没装配上 = -1，不知道
            }
            return map;  // 20261031 ZJH 交给向导
        };
        // 20261018 ZJH Q13e 评审 B-M9：装配好的 IO 设备的输入路数（向导当场核数字 I/O 的动作线；没装配上的给 −1 = 不知道）
        wizHooks.fnIoInputCounts = [&solution, &assembler] {
            QHash<QString, int> map;   // 20261018 ZJH 设备 → 输入路数
            for (const QString& strDev : solution.ioDeviceNames()) {   // 20261018 ZJH 方案里的 IO 设备
                quartz::vision::IoDevice* pIo = assembler.ioDevice(strDev);   // 20261018 ZJH 装配好的那台
                map.insert(strDev, pIo ? pIo->inputCount() : -1);   // 20261018 ZJH 没装配上 = −1
            }
            return map;   // 20261018 ZJH 交给向导
        };
        // 20261011 ZJH 标定、试跑的拍目标 / 拍对象 / 计算（来源 = 手动）：同阶段板的发法，另交回请求号（向导按它认完成）
        wizHooks.fnFire = [](const QString& strSt, quartz::assembly::AsmAction eAction, quint64* pReqId, QString* pErr) {
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;   // 20261011 ZJH 这个工位的中枢
            if (!pHub) {  // 20261031 ZJH 没装配上：发不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没装配上（启动一次或重装之后再试）").arg(strSt);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 失败
            }
            quint64 nReq = 0;                                                   // 20261011 ZJH 请求号
            quartz::assembly::AsmErr eErr = quartz::assembly::AsmErr::None;     // 20261011 ZJH 拒绝时的错误码（原因在 pErr 里）
            // 20261031 ZJH 以手动来源发动作，拿回请求号
            const bool bOk = pHub->fire(quartz::assembly::AsmRequest{eAction, quartz::assembly::AsmSource::Manual, -1, 0}, &nReq, &eErr, pErr);
            if (pReqId) *pReqId = nReq;          // 20261031 ZJH 请求号交回向导，它按号认完成
            return bOk;  // 20261031 ZJH 发出去没有
        };
        wizHooks.fnStatus = asmHooks.fnStatus;   // 20261011 ZJH 状态快照：同上
        // 20261012 ZJH Q9b-T3 第 3 步「读当前」：借中枢（动作进行中回忙，不与生产抢运动输出）→ 读运动输出的当前位姿 → 还。
        // 界面线程上一问一答（机械手是 GETPOS，几毫秒；读不到最多等它的应答时限）
        wizHooks.fnCurrentPose = [](const QString& strSt, quartz::align::Axis3* pOut, QString* pErr) {
            quartz::assembly::AsmTriggerHub* pHub = s_pAsmAsm ? s_pAsmAsm->hub(strSt) : nullptr;   // 20261012 ZJH 这个工位的中枢
            // 20261031 ZJH 现取运行时，读位姿要它的运动输出
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pHub || !pRt) {  // 20261031 ZJH 中枢或运行时缺一个：读不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没在运行：先按顶栏「启动」").arg(strSt);  // 20261031 ZJH 说明原因
                return false;     // 20261031 ZJH 失败
            }
            quartz::assembly::IAsmMotion* pMotion = pRt->motion();   // 20261012 ZJH 运动输出
            if (!pMotion) {       // 20261031 ZJH 没配运动输出：读不了
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位「%1」没有运动输出").arg(strSt);  // 20261031 ZJH 说明原因
                return false;     // 20261031 ZJH 失败
            }
            const QString strWho = QCoreApplication::translate("quartz::app::main", "向导读位姿");   // 20261012 ZJH 借用者
            QString strBusy;   // 20261012 ZJH 借不到的原因
            if (!pHub->borrow(strWho, &strBusy)) {  // 20261031 ZJH 借中枢，动作进行中会借不到
                // 20261013 ZJH Q9b 评审 B-M6：中枢的原因自带「装配工位「X」…」，不再套一层
                if (pErr) *pErr = strBusy.isEmpty() ? QCoreApplication::translate("quartz::app::main", "装配工位在忙") : strBusy;
                return false;                       // 20261031 ZJH 失败
            }
            // 20261013 ZJH Q9b 评审 B-M1：一定还（读的时候抛了也还；借着不还产线就停死了）
            struct GiveBack {
                quartz::assembly::AsmTriggerHub* pHub;   // 20261013 ZJH 借的中枢
                QString strWho;                           // 20261013 ZJH 借用者
                ~GiveBack() { pHub->giveBack(strWho); }   // 20261031 ZJH 作用域结束一定归还中枢
            } giveBack{pHub, strWho};                  // 20261031 ZJH 就地建一个归还守卫
            return pMotion->currentAxis(pOut, pErr);   // 20261012 ZJH 读
        };
        // 20261013 ZJH Q9c-T6 第 4 步「记抓取位」：与阶段板同一个钩子（中枢一手包办：借 → 读运动输出 → 写引擎变量、落盘、审计 → 一定还）。
        // 20261013 ZJH Q9c 评审：原来这里另写了一份逐字相同的 lambda，两份迟早改岔
        // 20261026 ZJH P2-b5c 评审：取运行画面包过撤销的那一份（setAssemblyHooks 按值收、在上面包过）——原来拷的是包之前的，向导第 4 步记抓取位不进栈、阶段板的进
        wizHooks.fnRecordGrip = window.assemblyHooks().fnRecordGrip;
        wizHooks.fnNodeParams = asmHooks.fnNodeParams;   // 20261013 ZJH Q9c 评审 B-S2：第 4 步看「拾取求解」的抓取位来源
        // 20261104 ZJH P5-3 ④ 关键参数卡：方案里那份流程节点的参数（产线没装配上也看得到）
        wizHooks.fnFlowParams = [&solution, &registry](const QString& strSt, const QString& strNode) {
            const quartz::vision::StationDef* pSt = solution.station(strSt);              // 20261104 ZJH 这个工位
            const quartz::vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;   // 20261104 ZJH 这个节点
            if (!pNode) return quartz::abi::ParamSet();                                  // 20261104 ZJH 没有 = 空
            quartz::abi::ParamSet ps = pNode->params;                                    // 20261104 ZJH 方案里写了的
            // 20261104 ZJH P5 走查：没写的键补工具声明里的缺省值（新生成的主干不写参数，④ 卡上原来全是「缺省」两个字；节点工作区里显示的就是这些值）
            for (const quartz::abi::ParamSpec& spec : registry.paramSpecs(pNode->strType)) {
                if (!ps.contains(spec.strKey) && spec.varDefault.isValid()) ps.set(spec.strKey, spec.varDefault);   // 20261104 ZJH 补缺省
            }
            return ps;                                                                   // 20261104 ZJH 交回
        };
        // 20261106 ZJH 现场简化 P6 ①「停线并拍」：同顶栏「停止」（产线运行时裁决权限与忙；停稳后回）
        wizHooks.fnStopLine = [&lineRt](std::function<void(bool, const QString&)> fnDone, QString*) {
            lineRt.submit(quartz::vision::LineCommand::Stop, quartz::vision::LineCaller{quartz::vision::LineSource::Ui, QString()}, quartz::vision::LineArgs{},
                          [fnDone](const quartz::vision::LineResult& res) {
                              if (fnDone) fnDone(res.bOk, res.strWhy);   // 20261106 ZJH 停稳 / 没停成
                          });
            return true;   // 20261106 ZJH 发出去了（成没成看回调）
        };
        // 20261106 ZJH 现场简化 P4 ② 走位步长：写方案里这个流程节点的一个参数——setParam 按声明校验 / 修正、记审计、热更新进工位与运行时镜像；
        // 调机态登记成一步撤销（同一个键连着改合一步）；别的窗口（编辑器属性表、节点设置）跟着重读
        wizHooks.fnSetFlowParam = [&solution, &registry, &undoSession, &window, &editor, &setup](const QString& strSt, const QString& strNode, const QString& strKey,
                                                                                                  const QVariant& value, QVariant* pFixed, QString* pErr) {
            if (!quartz::ui::PermGuard::instance().can(quartz::ui::Capability::EditFlow)) {   // 20261106 ZJH 同向导的权限
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "没有改流程的权限");
                return false;
            }
            QStringList lstFixes;   // 20261106 ZJH 写入时被修正的说明（不用）
            if (!solution.setParam(strSt, strNode, strKey, value, registry, pErr, &lstFixes)) return false;   // 20261106 ZJH 写不进：原因已在 pErr
            if (pFixed) {           // 20261106 ZJH 交回实际写进的值（可能被钳）
                const quartz::vision::StationDef* pSt = solution.station(strSt);
                const quartz::vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;
                *pFixed = pNode ? pNode->params.value(strKey) : QVariant();
            }
            if (quartz::ui::AppMode::instance().mode() == quartz::ui::AppMode::Mode::Setup) {   // 20261106 ZJH 生产态不登记（同运行画面的口径）
                undoSession.recordApplied(QCoreApplication::translate("quartz::app::main", "改标定走位：%1").arg(strKey),
                                          strSt + QLatin1Char('/') + strNode + QLatin1Char('/') + strKey);
            }
            window.refreshParams();                                     // 20261106 ZJH 运行画面的只读参数页签
            editor.onExternalParamCommitted(strSt, strNode, strKey);    // 20261106 ZJH 编辑器属性表
            setup.refreshParams();                                      // 20261106 ZJH 节点设置窗口
            return true;
        };
        // 20261026 ZJH P2-g3 第 4 步设基准：此刻运行时的引擎变量（当前品种）、设基准（取运行画面包过撤销的那一份）、位置工位最近一帧的图幅
        wizHooks.fnVarsOf = [](const QString& strSt, quartz::assembly::AsmVarsData* pOut, QString* pOwner) {
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (!pRt) return false;   // 20261026 ZJH 没装配上
            if (pOwner) *pOwner = pRt->vars().owner();  // 20261102 ZJH 第 2 刀 P2：这份引擎变量是谁的（当前配方的资产前缀）
            if (pOut) *pOut = pRt->vars().snapshot();         // 20261031 ZJH 引擎变量快照
            return true;              // 20261031 ZJH 取到了
        };
        wizHooks.fnSetReference = window.assemblyHooks().fnSetReference;         // 20261031 ZJH 设基准：取运行画面包过撤销的那一份
        // 20261031 ZJH 位置工位最近一帧的图幅，没有帧时为空尺寸
        // 20261102 ZJH 第 2 刀 P1：与检查器基准段同一份（挪到装配钩子上了）
        wizHooks.fnImageSize = asmHooks.fnImageSize;
        // 20261104 ZJH P5-2 Mark 卡的小图：位置工位最近一帧缩到长边 216。同一帧只缩一次——按帧记着（弱指针：帧释放了就重缩，
        // 不按地址认——新帧可能落在旧帧的地址上），六步页每秒问一回不重复缩大图
        auto pThumbCache = std::make_shared<QHash<QString, QPair<std::weak_ptr<const quartz::abi::Frame>, QImage>>>();
        // 20261104 ZJH P5-4：这个位置定下来的调机图（卡上「拍」/ 从文件打开钉的那张 = 模板页训练用的那张）与产线最近一帧取时刻新的那张
        // （评审 M3：产线 / 标定走位在拍时卡上跟着新帧走；拍过之后卡上就是拍的那张）
        wizHooks.fnThumbnail = [&window, &editor, pThumbCache](const QString& strPosSt) {
            quartz::abi::FramePtr pPin = editor.setupFrameOf(strPosSt);                         // 20261104 ZJH P5-4 调机图
            if (pPin && !pPin->hoImage.IsInitialized()) pPin.reset();                           // 20261104 ZJH 没像素不算
            quartz::abi::FramePtr pRun = window.latestFrame(strPosSt);                          // 20261104 ZJH 产线最近一帧
            if (pRun && !pRun->hoImage.IsInitialized()) pRun.reset();                           // 20261104 ZJH 没像素不算
            const quartz::abi::FramePtr pFrame = (pPin && pRun) ? (pRun->nTsUs > pPin->nTsUs ? pRun : pPin) : (pPin ? pPin : pRun);   // 20261104 ZJH 新的赢
            if (!pFrame) return QImage();                                                       // 20261104 ZJH 两样都没有
            const auto it = pThumbCache->constFind(strPosSt);                                  // 20261104 ZJH 上回缩过的
            if (it != pThumbCache->constEnd() && it->first.lock() == pFrame) return it->second;   // 20261104 ZJH 还是那一帧：直接给
            const QImage img = quartz::ui::thumbnailOf(pFrame->hoImage, 216);                  // 20261104 ZJH 缩一次（拷一次像素）
            pThumbCache->insert(strPosSt, qMakePair(std::weak_ptr<const quartz::abi::Frame>(pFrame), img));   // 20261104 ZJH 记下
            return img;                                                                         // 20261104 ZJH 交回
        };
        // 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」）：卡上「拍」——取这个位置工位一帧、钉成它的调机图。
        // 产线在跑：钉它最近一帧（不打断检测取流）；停着：走相机预览单抓一帧（同设备窗口预览那一路：停检测取流、连续出图，第一帧到了就退预览），3 s 没出图算失败。
        // 读盘来源（文件 / 文件夹）：20261104 ZJH P5-5 起由编辑器换图（文件夹下一张、单张重读），见下面那一支
        // 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：收一组位置工位（同一拍组，六步页排好）——编排挪进编辑器
        // grabPositionGroup（核调机态与权限、读盘只让第一个换图、相机只取一次、钉给全组、一步撤销；用例接真编辑器测得到），这里只交取相机帧那一段
        wizHooks.fnGrabPosition = [&editor, fnGrabCameraFrame](const QStringList& lstPosSt, std::function<void(bool, const QString&)> fnDone, QString* pErr) -> bool {
            return editor.grabPositionGroup(lstPosSt, fnGrabCameraFrame, std::move(fnDone), pErr);   // 20261107 ZJH 交回开没开始
        };
        // 20261104 ZJH P5-5 ① 卡上的图像来源：读走编辑器（同一口径：第一个图像源）；改先核调机态与改参数权限，再交编辑器（一步撤销、运行欠一次重装）
        wizHooks.fnPositionSourceOf = [&editor](const QString& strPosSt, QString* pSource, QString* pPath) {
            return editor.positionImageSource(strPosSt, pSource, pPath);                    // 20261104 ZJH 没有工位 / 图像源交回假
        };
        // 20261109 ZJH 对位 Mark 工具链（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md）：读位置工位流程（方案那份）；
        // 改交编辑器（名下位置工位、改流程权限、一步撤销、运行欠一次重装），再核一次调机态（生产态不改流程）
        wizHooks.fnFlowOf = [&solution](const QString& strPosSt, quartz::vision::Flow* pOut) {
            const quartz::vision::StationDef* pSt = std::as_const(solution).station(strPosSt);   // 20261109 ZJH 方案里的位置工位
            if (!pSt) return false;
            if (pOut) *pOut = pSt->flow;
            return true;
        };
        const auto fnSetupOnly = [](QString* pErr) {   // 20261109 ZJH 改链要在调机态
            if (quartz::ui::AppMode::instance().mode() == quartz::ui::AppMode::Mode::Setup) return true;
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "改 Mark 工具链要在调机态");
            return false;
        };
        wizHooks.fnChainAdd = [&editor, fnSetupOnly](const QString& strPosSt, const QString& strMark, const QString& strKey, QString* pNew, QString* pErr) {
            return fnSetupOnly(pErr) && editor.markChainAdd(strPosSt, strMark, strKey, pNew, pErr);
        };
        wizHooks.fnChainRemove = [&editor, fnSetupOnly](const QString& strPosSt, const QString& strMark, const QString& strNode, QString* pErr) {
            return fnSetupOnly(pErr) && editor.markChainRemove(strPosSt, strMark, strNode, pErr);
        };
        wizHooks.fnChainSetPick = [&editor, fnSetupOnly](const QString& strPosSt, const QString& strMark, const quartz::abi::ParamSet& ps, QString* pErr) {
            return fnSetupOnly(pErr) && editor.markChainSetPick(strPosSt, strMark, ps, pErr);
        };
        wizHooks.fnChainSetGeo = [&editor, fnSetupOnly](const QString& strPosSt, const QString& strMark, const QString& strNode, const QString& strA,
                                                        const QString& strB, const QString& strMeasure, QString* pErr) {
            return fnSetupOnly(pErr) && editor.markChainSetGeo(strPosSt, strMark, strNode, strA, strB, strMeasure, pErr);
        };
        wizHooks.fnSetPositionSource = [&editor](const QString& strPosSt, const QString& strSource, const QString& strPath, QString* pMsg) {
            if (quartz::ui::AppMode::instance().mode() != quartz::ui::AppMode::Mode::Setup || !quartz::ui::PermGuard::instance().can(quartz::ui::Capability::EditParams)) {
                if (pMsg) *pMsg = QCoreApplication::translate("quartz::app::main", "改图像来源要在调机态、有「改参数」权限");
                return false;                                                               // 20261104 ZJH 不改
            }
            return editor.setPositionImageSource(strPosSt, strSource, strPath, pMsg);       // 20261104 ZJH 没成 *pMsg 说原因
        };
        // 20261104 ZJH P5-4 ① 曝光：方案里写了就是它，没写问相机此刻的值（读不到 = -1）
        wizHooks.fnExposureOf = [&solution, &devHooks](const QString& strCam) {
            bool bOk = false;                                                                // 20261104 ZJH 读成数没有
            double dUs = quartz::ui::solutionCameraFeature(solution, strCam, QStringLiteral("ExposureTime")).toDouble(&bOk);   // 20261104 ZJH 方案里的
            if (bOk) return dUs;                                                             // 20261104 ZJH 有就是它
            quartz::vision::FeatureInfo fi;                                                  // 20261104 ZJH 相机此刻
            QString strErr;                                                                  // 20261104 ZJH 读不到的原因（不用）
            if (devHooks.fnFeatureInfo && devHooks.fnFeatureInfo(strCam, QStringLiteral("ExposureTime"), &fi, &strErr)) dUs = fi.strValue.toDouble(&bOk);
            return bOk ? dUs : -1.0;                                                         // 20261104 ZJH 读不到 = -1
        };
        // 20261104 ZJH P5-4 ① 曝光：逐台与图像源页同一条写法（先下发相机、再写方案），这几台合记一步撤销（评审 M2：原来每台一步、交错着合不上，
        // 撤一次只回一台）；合并键按这几台：连点 1 s 内合一步。评审 M1：同图像源页核「设备设置」权限与调机态；写完设备窗口开着就刷参数表
        wizHooks.fnSetExposure = [&solution, &undoSession, &devHooks, &deviceWin](const QStringList& lstCams, double dUs, QString* pMsg) {
            if (quartz::ui::AppMode::instance().mode() != quartz::ui::AppMode::Mode::Setup || !quartz::ui::PermGuard::instance().can(quartz::ui::Capability::EditDevice)) {
                if (pMsg) *pMsg = QCoreApplication::translate("quartz::app::main", "改曝光要在调机态、有「设备设置」权限");
                return false;                                                                // 20261104 ZJH 不改
            }
            quartz::ui::SourceCameraHooks h;                                                 // 20261104 ZJH 只要读与下发
            h.fnFeatureInfo = devHooks.fnFeatureInfo;                                        // 20261104 ZJH 读相机此刻的值（撤销要下发的旧值）
            h.fnApplyLive = devHooks.fnApplyLive;                                            // 20261104 ZJH 在线下发
            const QString strKey = QStringLiteral("ExposureTime");                           // 20261104 ZJH 曝光的参数名
            const QString strLabel = QCoreApplication::translate("quartz::app::main", "曝光");   // 20261104 ZJH 提示里的参数名
            const QString strNew = QString::number(dUs, 'f', 0);                             // 20261104 ZJH 要写的值
            QVector<QPair<QString, QString>> vecBefore;                                      // 20261104 ZJH 写成的相机与它原来的值（撤销放回）
            QStringList lstFail;                                                             // 20261104 ZJH 没成的（点名相机，评审 L9）
            for (const QString& strCam : lstCams) {                                          // 20261104 ZJH 逐台
                QString strBefore;                                                           // 20261104 ZJH 原来的值：先问相机此刻的，问不到用方案里的
                quartz::vision::FeatureInfo fi;                                              // 20261104 ZJH 相机此刻
                QString strInfoErr;                                                          // 20261104 ZJH 问不到的原因（不用）
                if (h.fnFeatureInfo && h.fnFeatureInfo(strCam, strKey, &fi, &strInfoErr)) strBefore = fi.strValue;
                if (strBefore.isEmpty()) strBefore = quartz::ui::solutionCameraFeature(solution, strCam, strKey);
                QString strOne;                                                              // 20261104 ZJH 这一台的结果
                if (quartz::ui::writeSourceCameraFeature(solution, nullptr, h, strCam, strKey, strNew, strLabel, &strOne)) {   // 20261104 ZJH 不各记各的撤销
                    vecBefore.append(qMakePair(strCam, strBefore));                          // 20261104 ZJH 成了：记下原值
                } else {                                                                     // 20261104 ZJH 没成
                    lstFail << QCoreApplication::translate("quartz::app::main", "相机「%1」：%2").arg(strCam, strOne.isEmpty() ? QCoreApplication::translate("quartz::app::main", "没写成") : strOne);
                }
                deviceWin.refreshFeatureTableFor(strCam);                                    // 20261104 ZJH 设备窗口开着、看的正是这台：刷参数表
            }
            // 20261104 ZJH 写成的那几台合记一步：撤销逐台放回原值、重做逐台再写（撤 / 重做途中不登记）
            if (!vecBefore.isEmpty() && !undoSession.stepping()) {
                quartz::vision::Solution* pSol = &solution;                                  // 20261104 ZJH 方案活得比栈久（组合根栈上）
                auto fnPut = [pSol, h, strKey, strLabel, &deviceWin](const QString& strCam, const QString& strValue, QString* pW) {   // 20261104 ZJH 放一台
                    QString strOne;                                                          // 20261104 ZJH 结果
                    const bool bOk = strValue.isEmpty() || quartz::ui::writeSourceCameraFeature(*pSol, nullptr, h, strCam, strKey, strValue, strLabel, &strOne);   // 20261104 ZJH 原来没有值：不放
                    deviceWin.refreshFeatureTableFor(strCam);                                // 20261104 ZJH 设备窗口跟上
                    if (!bOk && pW) *pW = strOne;                                            // 20261104 ZJH 交回原因
                    return bOk;                                                              // 20261104 ZJH 放成没有
                };
                QStringList lstDone;                                                         // 20261104 ZJH 写成的相机（合并键、步名）
                for (const auto& pr : vecBefore) lstDone << pr.first;
                undoSession.recordAction(QCoreApplication::translate("quartz::app::main", "改对位相机 %1 的曝光").arg(lstDone.join(QCoreApplication::translate("quartz::app::main", "、"))),
                                         [fnPut, vecBefore](QString* pW) {                   // 20261104 ZJH 撤销：逐台放回原值
                                             bool bAll = true;                               // 20261104 ZJH 都放成了
                                             for (const auto& pr : vecBefore) bAll = fnPut(pr.first, pr.second, pW) && bAll;
                                             return bAll;
                                         },
                                         [fnPut, vecBefore, strNew](QString* pW) {           // 20261104 ZJH 重做：逐台再写
                                             bool bAll = true;                               // 20261104 ZJH 都写成了
                                             for (const auto& pr : vecBefore) bAll = fnPut(pr.first, strNew, pW) && bAll;
                                             return bAll;
                                         },
                                         QStringLiteral("asmExpo/%1").arg(lstDone.join(QLatin1Char('|'))));   // 20261104 ZJH 连点 1 s 合一步
            }
            QStringList lstDone;                                                             // 20261104 ZJH 写成的相机（提示用）
            for (const auto& pr : vecBefore) lstDone << pr.first;
            if (pMsg) {                                                                      // 20261104 ZJH 说结果：没成的点名、成的列出
                *pMsg = lstFail.isEmpty() ? QCoreApplication::translate("quartz::app::main", "曝光 %1 µs 已下发：%2").arg(strNew, lstDone.join(QCoreApplication::translate("quartz::app::main", "、")))
                                          : lstFail.join(QCoreApplication::translate("quartz::app::main", "；"));   // 20261104 ZJH 分隔符也译
            }
            return lstFail.isEmpty();                                                        // 20261104 ZJH 都成了才算
        };
        // 20261023 ZJH P2-f1 第 3 步标定开始门：位置工位上的 Mark 训没训——与模板制作页、A 面模板状态同一个判法（isNodeTrained）
        wizHooks.fnMarkTrained = [&solution, &registry](const QString& strSt, const QString& strNode) {   // 20261102 ZJH 删 BV：不再带品种
            return quartz::ui::isNodeTrained(solution, registry, strSt, strNode, quartz::foundation::Paths::recipes());   // 20261023 ZJH 训过 / 不是模板节点 = 真
        };
        // 20261011 ZJH 有标定的「相机/用途」：装配上了取运行时手里那份（最新）；没装配上读盘（recipes/assembly/<工位>/calib.json）
        wizHooks.fnCalibKeys = [](const QString& strSt) {
            QVector<quartz::ui::AsmWizardCalibKey> vec;   // 20261011 ZJH 交回
            // 20261031 ZJH 把一份标定存储里的键逐个转成向导要的条目
            auto fnFill = [&vec](const quartz::assembly::AsmCalibStore& store) {
                // 20261031 ZJH 键的形式是「相机/用途」
                for (const QString& strKey : store.keys()) {
                    const qsizetype nSlash = strKey.lastIndexOf(QLatin1Char('/'));   // 20261011 ZJH 「相机/用途」
                    if (nSlash <= 0) continue;  // 20261031 ZJH 没有斜杠：不是这种键，跳过
                    quartz::ui::AsmWizardCalibKey k;      // 20261031 ZJH 一条标定条目
                    k.strCamera = strKey.left(nSlash);    // 20261031 ZJH 斜杠前是相机名
                    k.eRole = strKey.mid(nSlash + 1) == QStringLiteral("target") ? quartz::assembly::AsmRole::Target : quartz::assembly::AsmRole::Object;  // 20261031 ZJH 斜杠后是 target 就是目标，否则是对象
                    quartz::assembly::AsmCalibExtra ex;   // 20261011 ZJH 残差与时刻（Q1 的旧标定没有）
                    if (store.extraFor(k.strCamera, k.eRole, &ex)) {  // 20261031 ZJH 有附加信息才补上
                        k.dMaxResidualMm = ex.dMaxResidual;           // 20261031 ZJH 最大残差（毫米）
                        k.nTsMs = ex.nTsMs;     // 20261031 ZJH 标定时刻
                        k.eMount = ex.eMount;   // 20261014 ZJH Q10b 评审 B-S1：标定时的安装方式
                        k.strFp = ex.strFp;     // 20261026 ZJH P2-f2b：标定时的指纹
                    }
                    vec << k;                   // 20261031 ZJH 收进清单
                }
            };
            // 20261031 ZJH 现取运行时
            const std::shared_ptr<quartz::assembly::AsmRuntime> pRt = s_pAsmAsm ? s_pAsmAsm->runtime(strSt) : nullptr;
            if (pRt) {  // 20261031 ZJH 装配上了：取运行时手里那份
                fnFill(pRt->calib());  // 20261031 ZJH 从运行时的标定存储填
                return vec;            // 20261031 ZJH 交回
            }
            // 20261031 ZJH 没装配上：读方案库里这个工位的标定文件
            quartz::assembly::AsmCalibStore store(quartz::foundation::Paths::recipes() + QStringLiteral("/assembly/") + quartz::assembly::asmSafeDirName(strSt)
                                                  + QStringLiteral("/calib.json"));
            store.load(nullptr);   // 20261011 ZJH 不存在 = 空
            fnFill(store);         // 20261031 ZJH 从盘上那份填
            return vec;            // 20261031 ZJH 交回
        };
        wizHooks.fnBusy = [] { return s_pAsmAsm && !s_pAsmAsm->busyStation().isEmpty(); };   // 20261011 ZJH 任一装配工位动作进行中
        // 20261012 ZJH Q5-T7 一键调优（裁定 Q5-R8）：能调的工具按方案数；调的时候各工位用运行画面记录缓存里的最近一帧（没拍过的跳过）
        wizHooks.fnTunable = [&solution](const QString& strSt) {
            QStringList lst;   // 20261012 ZJH 「工位 · 工具」
            for (const quartz::assembly::AsmTuneTarget& t : quartz::assembly::asmTuneTargets(solution, strSt)) lst << t.strStation + QStringLiteral(" · ") + t.strNode;   // i18n: skip（拼名字）
            return lst;        // 20261031 ZJH 交给向导
        };
        // 20261012 ZJH Q5 评审 A-4 / A-5：一键调优的作业（专用执行器）——各工位按运行画面记录缓存里的最近一帧试跑一轮，取工具真读的图
        // （图像源转灰度 / 帧组取第几帧、预处理之后）与这一帧的基准再调；跑在执行器的工作线程上，界面不卡。随运行画面销毁
        auto* pTuneJob = new quartz::ui::AsmTuneJob(solution, registry, [&window](const QString& strPart) { return window.latestFrame(strPart); }, &window);
        // 20261025 ZJH P2-b5a：一键调优写方案那一下是撤销栈里的一步（同运行窗口给装配钩子包的那一套）
        pTuneJob->setUndoStepFns([&window] { return window.undoStepBegin(); },
                                 [&window](const QString& strText, const QByteArray& baBefore) { window.undoStepEnd(strText, baBefore); });
        // 20261031 ZJH 一键调优：起作业，完成后通知编辑器与各参数面板，再交回向导
        wizHooks.fnAutoTune = [pTuneJob, &editor, &window, &setup](const QString& strSt,
                                                                   std::function<void(const quartz::assembly::AsmAutoTuneReport&)> fnDone, QString* pErr) {
            // 20261031 ZJH 作业完成回调，参数是调优报告
            return pTuneJob->start(strSt, [fnDone, &editor, &window, &setup](const quartz::assembly::AsmAutoTuneReport& r) {
                // 20261012 ZJH Q5 评审 B-7：写了参数的工具逐个告诉编辑器（工作区页签、角标跟上——不刷的话步进按旧值加减，会把调好的值盖掉）；
                // 运行画面参数页与节点设置窗口重读（setParams 已热更新、记审计）
                for (const quartz::assembly::AsmTuneTarget& t : r.vecWritten) editor.onExternalParamCommitted(t.strStation, t.strNode, QString());
                if (!r.vecWritten.isEmpty()) {  // 20261031 ZJH 写了参数：几处面板重读
                    editor.refreshParams();     // 20261031 ZJH 编辑器参数面板
                    window.refreshParams();     // 20261031 ZJH 运行画面参数页
                    setup.refreshParams();      // 20261031 ZJH 节点设置窗口
                }
                if (fnDone) fnDone(r);   // 20261012 ZJH 交回向导
            // 20261031 ZJH 第三个参数：起不起来的原因
            }, pErr);
        };
        wizHooks.fnPermit = [] { return quartz::ui::PermGuard::instance().can(quartz::ui::Capability::EditFlow); };  // 20261031 ZJH 能不能用向导：要有编辑流程的权限
        // 20261107 ZJH ⑤「新建 PLC 通道…」（用户 11-07「这里改不了」）：交运行画面编排——编辑器里检测输出页同一个框与校验 → 写 comm 段 →
        // 六步页把点的那个下拉切过去（整份重装）→ 两件合成一步撤销
        wizHooks.fnCreatePlcChannel = [&window](std::function<bool(const QString&, QString*)> fnUse, QString* pName, QString* pSummary, QString* pWhy) {
            return window.createPlcChannelThen(fnUse, pName, pSummary, pWhy);   // 20261107 ZJH 运行画面接着编辑器与撤销栈
        };
        auto* pWizard = new quartz::ui::AsmWizardPage();   // 20261011 ZJH 运行画面认它作父（与模板制作页同一种交法）
        // 20261025 ZJH P2-b5c：向导第 3 步发标定——发之前取一份，等这一次完成再登记（同阶段板「标定」）
        if (wizHooks.fnFire) {
            // 20261031 ZJH 包一层：标定动作发出去后等完成再登记撤销
            wizHooks.fnFire = [fn = wizHooks.fnFire, &window](const QString& strSt, quartz::assembly::AsmAction eAction, quint64* pReq, QString* pErr) {
                if (eAction == quartz::assembly::AsmAction::Calibrate) {   // 20261026 ZJH 评审 3a：发出去了才开始等
                    return window.watchCalibForUndo(strSt, [&] { return fn(strSt, eAction, pReq, pErr); });  // 20261031 ZJH 登记标定撤销并发出
                }
                return fn(strSt, eAction, pReq, pErr);   // 20261025 ZJH 别的动作：照发
            };
        }
        pWizard->setHooks(wizHooks);                     // 20261031 ZJH 钩子交给向导页
        window.setAsmWizardPage(pWizard);                // 20261031 ZJH 挂成调机态的页
        // 20261014 ZJH Q10c 评审 B-m4：设备窗口导入了序列 / 改了方案：向导的候选跟上（只重取候选，不读回草稿）
        QObject::connect(&deviceWin, &quartz::ui::DeviceWindow::solutionEdited, pWizard, [pWizard] { pWizard->contextChanged(); });
    }
    // 20261012 ZJH Q6-T7 精度体检：接线（作业钩子接装配器、装配组合根、标定与资产目录；拆工位前先停体检）→ 页面控制器 → 调机态第四页。
    // 声明顺序即析构倒序：控制器（含作业线程）先于接线析构，接线先于装配器 / 装配组合根析构（摘掉拆工位钩子）
    quartz::app::PrecisionWiring precisionWiring(assembler, &asmAsm, solution, quartz::foundation::Paths::recipes(),
                                                 quartz::foundation::Paths::root() + QStringLiteral("/reports/precision"));
    quartz::ui::PrecisionPageController precisionCtl;              // 20261031 ZJH 精度体检页的控制器
    // 20261031 ZJH 页面钩子：操作人取法与审计写法
    precisionCtl.setHooks(precisionWiring.pageHooks(
        [] { return quartz::ui::PermGuard::instance().user(); },   // 操作人（报告、金样）
        [](const QString& strWhat, const QString& strBefore, const QString& strAfter) {   // 20261012 ZJH 评审 B-I5：改前 / 改后两栏
            quartz::foundation::Audit::record(strWhat, strBefore, strAfter);              // 20261031 ZJH 改前改后两栏记审计
        }));
    // 20261031 ZJH 拆工位前的停止器：控制器还在就中止并等收尾
    precisionWiring.setStopper([pCtl = QPointer<quartz::ui::PrecisionPageController>(&precisionCtl)] {
        if (pCtl) pCtl->abortAndWait();   // 拆工位前：中止并等作业线程收尾（走位步回起点、还中枢）
    });
    window.setPrecisionPage(new quartz::ui::PrecisionCheckPage(&precisionCtl));   // 运行画面认它作父（与模板制作页同一种交法）
    pPrecisionForHalt = &precisionCtl;   // 20261014 ZJH Q11b 评审 A-S2：设备窗口「停止」顺带中止体检（见上面停止钩子的包装）
    // 20261102 ZJH 决定 U2 删 BV：原来在这里的对位接线（「改模板」入口、运行数据改动刷新对位窗口、就地手动选点、FCPI 切显示、
    // FPEP / FPCP 品种动作同步定位模板、关窗收对位窗口）与它的 Debug 开发夹具（QUARTZ_DEV_ALIGN_IMPORT / _ALIGN_TAB / _MANUAL_PICK / _BV_TEMPLATE）随 BV 删除

    // 20260914 ZJH M1-T2（D4：方案编号制）：换型。RecipeManager 不认识 SolutionAssembler，停机/装配/启动
    // 三件事在这里以回调注入——组合根负责把两层粘起来，同 window.setRunControl 那三个 lambda 的分层要求。
    // **声明在 window 之后**：两者都是 main() 的栈对象，逆序析构 ⇒ recipeMgr 先死，它与 window 之间的
    // Qt 连接随之断开；window 那一侧另有 QPointer 兜底，两种顺序下都对（本项目已两次踩过"靠销毁顺序保命"）。
    // 装配那一步复用 assembleOnly 而不是只调 assembler.build()：build 之后还有 bindSolution/setPublisher/
    // setCameraLinkCallback 三跳，漏掉任何一跳换型之后界面就收不到记录了（那五步的相对顺序见该函数头注）
    quartz::vision::RecipeManager recipeMgr(solution, strSolutionPath);
    recipeMgr.setStartupStore(strRecipeStartupStore);   // 20261015 ZJH Q13b-T4：换型成功记「上次配方」；配方管理里设缺省
    // 20260925 ZJH B2（Ruling B2）：编辑器改节点名之前，点名同一流程的其它配方里谁存着这个节点的参数。
    // 现扫一遍目录（改名是低频动作，几十毫秒不碍事；清单若是开机时那份，期间新增的配方会漏掉）
    editor.setRecipesHoldingNodeFn([&recipeMgr, &registry](const QString& strStation, const QString& strNode) {
        if (!recipeMgr.recipeDir().isEmpty()) recipeMgr.rescan(recipeMgr.recipeDir());  // 20261031 ZJH 现扫一遍方案库，期间新增的配方也算上
        return recipeMgr.otherRecipesHoldingNode(strStation, strNode, &registry);   // 20260927 ZJH ②：按有效值探（稀疏节点也算）
    });
    pRecipeMgrForDiag = &recipeMgr;   // 20260916 ZJH M8-T5：诊断包从此取当前方案路径（换型后也对）
    // 20260922 ZJH **配方层**（用户 09-22：「流程是流程配方是配方」）。注入认得两种格式的装载器：
    // `.recipe.json` 先读配方再按 flow 名读流程然后合成，老的整份 `.json` 原路不动。
    // registry 在这里是长命对象（main 的栈上，比 recipeMgr 活得久），捕引用安全
    recipeMgr.setLoader([&registry, &alarmCenter](const QString& strPath, quartz::vision::Solution* pOut, QString* pErr) {
        QStringList lstWarn;        // 20261031 ZJH 装载告警（如配方里有已删节点）
        QStringList lstRecovered;   // 20261021 ZJH HC13-P1（设计 R1-4）：换型读的配方 / 流程坏了、退了备份的说明
        QStringList lstConnConflicts;   // 20261024 ZJH P2-a5：配方里的连线与方案不同、以方案为准的说明
        QStringList lstRetired;         // 20261103 ZJH 摘掉的位置修正（报警 + 审计）
        QStringList lstUpgraded;   // 20261103 ZJH 老存法换算说明（BV 粗定位 / pcLinkBv / 对位配置段；要人动手：报警台账）
        const QString strFlowDir = quartz::vision::flowDirOf(quartz::foundation::Paths::recipes());  // 20261031 ZJH 流程文件所在目录
        // 20261031 ZJH 按配方或老格式整份读入并合成方案，收集告警、退备份与连线冲突说明（20261103 ZJH 加摘掉的退役节点与换算说明）
        const bool bOk = quartz::vision::loadSolutionFile(strPath, strFlowDir, registry, pOut, pErr, &lstWarn, &lstRecovered, &lstConnConflicts,
                                                          &lstRetired, &lstUpgraded);
        // 20261024 ZJH P2-a5（评审重要 1）：同开机——报警 + 审计（装成了才报：没装成这些说法作废）
        if (bOk) {
            // 20261031 ZJH 逐条报警并记审计
            for (const QString& strNote : lstConnConflicts) {
                alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "配方连线"), strNote);   // 20261024 ZJH 来源「配方连线」
                quartz::foundation::Audit::record(QStringLiteral("配方连线以方案为准"), strPath, strNote);   // 20261024 ZJH 审计
            }
            // 20261103 ZJH 摘掉的位置修正：同开机——报警 + 审计
            for (const QString& strNote : lstRetired) {
                alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "工具退役"), strNote);   // 20261103 ZJH 来源「工具退役」
                quartz::foundation::Audit::record(QStringLiteral("工具退役/位置修正已摘除"), strPath, strNote);   // 20261103 ZJH 审计
            }
            // 20261103 ZJH 换算说明：原来只进日志，现场看不到「去模板页点训练」「固定点方式要重框」——报警台账（警告）+ 日志；
            // 审计已由换算函数各记一条，这里不重复
            for (const QString& strNote : lstUpgraded) {
                alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "方案换算"), strNote);   // 20261103 ZJH 来源「方案换算」
                QZ_LOGW("配方", strNote);   // 20261103 ZJH 日志照写一份（现场追查）
            }
        }
        // 20260922 ZJH 告警不拦装载（流程加了节点、配方里有已删节点，都不该让换型失败），
        // 但**必须留痕**：不然用户看到的是"换成功了"，而某个节点其实跑的是缺省参数
        for (const QString& strWarn : lstWarn) QZ_LOGW("配方", strWarn);
        // 20261021 ZJH 退了备份：换型照常（备份是上一次存成功的那一版），报警台账（警告）+ 审计
        for (const QString& strRec : lstRecovered) {
            alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "方案文件"), strRec);   // 20261021 ZJH 来源「方案文件」
            quartz::foundation::Audit::record(QStringLiteral("方案从备份载入"), strPath, strRec);   // 20261021 ZJH 审计：哪份、为什么
        }
        return bOk;  // 20261031 ZJH 返回是否装成
    });
    // 20260925 ZJH A1：换型前「脏则存」。目标路径与 RunWindow::closeEvent **逐字同一口径**
    //（solutionSavePath 现问 RecipeManager 当前是哪一份，空则退回 Solution::defaultPath），
    // 存法同样收口到 saveSolutionFile——两条存盘路径各写一套判据，迟早会有一条把 B 的内容存进 A。
    // 捕获 recipeMgr 自身的引用是安全的：这个 lambda 由 recipeMgr 持有，只会在它活着时被调
    // 20261006 ZJH 评审 m8：判据只写这一份（fnSaveSolutionTo），调用方各自只给「现在是哪一份配方」（20261102 ZJH 删 BV：原来的另一处 BV 导入后立即存盘已删）
    const auto fnSaveSolutionTo = [&solution, strSolutionPath](const QString& strCurrentRecipe, QString* pErr) {
        const QString strTarget = quartz::vision::solutionSavePath(strCurrentRecipe, strSolutionPath);  // 20261031 ZJH 按当前配方定存盘目标
        const QString strSavePath = strTarget.isEmpty() ? quartz::vision::Solution::defaultPath() : strTarget;  // 20261031 ZJH 没有目标就存到缺省方案路径
        // 20261031 ZJH 存到目标路径，流程文件目录一并交给存盘函数
        return quartz::vision::saveSolutionFile(solution, strSavePath,
                                                quartz::vision::flowDirOf(quartz::foundation::Paths::recipes()), pErr);
    };
    // 20261102 ZJH 第 2 刀 P3（U1：品种并进配方；用户 11-02 拍 D2）：另存为新配方时装配引擎变量怎么带——照抄当前 / 全部缺省的规则在 forkAssemblyRecipeVars
    recipeMgr.setAssetForker([&solution](const QString& strFrom, const QString& strTo, quartz::vision::RecipeManager::RecipeStart eStart, QStringList* pWarn) {
        // 20261102 ZJH 配方根同装配器的数据根；装配上了的工位取运行时内存那份
        quartz::app::forkAssemblyRecipeVars(solution, quartz::foundation::Paths::recipes(), strFrom, strTo,
                                            eStart == quartz::vision::RecipeManager::RecipeStart::CopyCurrent, s_pAsmAsm, pWarn);
    });
    recipeMgr.setSaver([fnSaveSolutionTo, &recipeMgr, &solution](QString* pErr) {   // 20261015 ZJH 换型前「脏则存」
        // 20261015 ZJH Q13b 评审 A-C2：开机退回的临时空方案换型前不存——它不是哪一份配方，改动没有可存的地方（存盘会盖掉 recipes/default.json）；
        // 算「没有可存的」而不是失败：不然 PLC 准备另一份会因为「存不下」回 0x2203、永远换不走
        if (quartz::vision::isBootFallback(solution)) {
            if (solution.isDirty()) QZ_LOGW("配方", QStringLiteral("换型：当前是开机退回的临时空方案，它上面的改动不存（丢弃）"));   // 20261015 ZJH 有改动：留痕说丢弃
            return true;   // 20261015 ZJH 成功
        }
        return fnSaveSolutionTo(recipeMgr.currentPath(), pErr);   // 20261015 ZJH 存回当前这一份
    });
    // 20261015 ZJH Q13b-T2：换型预检（读进合成之后、停线之前；纯检查）——触发工位成环 / 目标不对、方案通道与产线控制块抢同一个口。
    // 不过就不停线、不换（原来要停了线、装配时才炸，再回滚起来）
    recipeMgr.setPrecheck([&lineCtl, &lineIo](const quartz::vision::Solution& next, QString* pErr) {   // 20261018 ZJH 多捕 lineIo：预检也核 IO 设备冲突
        const QString strTrig = next.stationTriggerProblem();   // 20261015 ZJH 触发工位成环 / 目标不对
        if (!strTrig.isEmpty()) {   // 20261015 ZJH 有问题
            if (pErr) *pErr = strTrig;   // 20261015 ZJH 写原因（调用方要看）
            return false;   // 20261015 ZJH 失败（原因已写进出参）
        }
        if (!lineCtl.checkCommConflict(next.comm, pErr)) return false;   // 20261015 ZJH 方案通道与产线控制块抢同一个口
        return lineIo.checkIoConflict(next.io, pErr);   // 20261018 ZJH Q13e-T3：方案的 IO 设备与 IO 控制线是同一台
    });
    // 20261015 ZJH Q13a-T3：换型的停 / 装 / 起三个回调交给产线运行时（设计 §3.3）。起 = 与开机、顶栏同一份 lineStart——
    // 原来这里另写一份「链路 → 工位 → 对位」，漏了装配工位（换型 / 回滚之后 PLC 命令字轮询与机器人请求监听不起来）。
    // 换型前在跑才起，停着换完仍停着（原来一律起线）；停与起的顺序（两边都是链路先）在 lineStop / lineStart 里
    lineRt.attachRecipeManager(&recipeMgr);
    // 20261015 ZJH Q13a-T4：控制块报的当前配方号现问换型管理器（QPointer：管理器比控制服务先死，之后问不到就报 0）；换型完成推一次
    {
        const QPointer<quartz::vision::RecipeManager> pMgrForCtl(&recipeMgr);  // 20261031 ZJH 弱指针：管理器先死后问不到就报 0
        // 20261015 ZJH Q13b-T3：报「已准备的配方号」——卸载态报 0
        lineCtl.setRecipeNoFn([&lineRt] { return static_cast<qint32>(lineRt.preparedRecipeNo()); });
        lineCtl.setRecipeCountFn([pMgrForCtl] { return pMgrForCtl ? static_cast<qint32>(pMgrForCtl->recipeCount()) : 0; });   // 20261015 ZJH Q13b-T1
        QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::catalogChanged, &lineCtl, [&lineCtl] { lineCtl.pushStatus(); });   // 20261015 ZJH 扫描后推一次（配方数）
    }
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &lineCtl, [&lineCtl] { lineCtl.pushStatus(); });        // 20261031 ZJH 换型完成推一次状态
    // 20261020 ZJH Q15a：通讯插件的配方表（号与名字；准备着的由运行时判）——扫描后、换型后刷新快照。QPointer：管理器比宿主先死，之后给空表
    {
        const QPointer<quartz::vision::RecipeManager> pMgrForComm(&recipeMgr);  // 20261031 ZJH 弱指针：管理器先死后给空表
        // 20261031 ZJH 插件取配方表时现问管理器
        commHost.setRecipeSource([pMgrForComm] {
            QVector<quartz::app::CommRecipeEntry> vec;   // 20261020 ZJH 配方表
            if (!pMgrForComm) return vec;                // 20261020 ZJH 管理器没了
            // 20261031 ZJH 每份配方一条：号、名字，「准备着」由运行时判
            for (const quartz::vision::RecipeInfo& r : pMgrForComm->recipes()) vec.push_back(quartz::app::CommRecipeEntry{r.nRecipeNo, r.strName, false});
            return vec;  // 20261031 ZJH 返回配方表
        });
        // 20261031 ZJH 扫描后刷新插件的配方表快照
        QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::catalogChanged, &commHost, [&commHost] { commHost.refreshRecipes(); });
        // 20261031 ZJH 换型后刷新插件的配方表快照
        QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &commHost, [&commHost] { commHost.refreshRecipes(); });
    }
    // 20260922 ZJH **从机不给换型入口**（配方层 P4；架构设计 §8.2 的既有裁定：
    // 「运行画面与换型：主机**有**、从机**无，只有诊断页**」）。
    // 在此之前 main() 对主从不分岔，从机进程照样建了 RecipeManager、顶栏照样有换型下拉——
    // 也就是说**从机可以自行换型**，而主机只能事后从心跳的指纹里发现「两台机方案不是同一份」然后停线。
    // 那是 §8.2 明文禁止的局面，一并关掉。
    // 用户 09-22 要的「从机也要用配方切换」不是这个意思——那是**主机下发、从机跟随**
    // （见上面 recipeChanged 里的 pushFlowToSlaves），从机自己不该有这个按钮。
    // 20261018 ZJH Q13f-T3：「本机是不是从机」（bIsSlave）已挪到开机之前算好（受主机控制要在开机之前置上）
    // 20261015 ZJH Q13b-T3：从机的控制块收到准备 / 卸载配方回 0x2205（从机没有方案库，配方由主机下发）
    lineRt.setRecipeCommandsAvailable(!bIsSlave, QCoreApplication::translate("quartz::app::main", "本机是从机：配方由主机下发，不收准备 / 卸载配方"));
    std::function<void()> fnReloadUiDocAfterRename;   // 20261024 ZJH P2-a5：工位改名之后重读画面（读法在下面画面那一段才有，先占位、那里赋值）
    if (bIsSlave) {  // 20261031 ZJH 从机：不给换型入口
        QZ_LOGI("换型", QStringLiteral("本机是从机，按架构 §8.2 不提供换型入口——配方由主机下发"));  // 20261031 ZJH 记一句为什么没有
    } else {         // 20261031 ZJH 主机或单机：给换型入口与增删改工位
        window.setRecipeManager(&recipeMgr, quartz::foundation::Paths::recipes());  // 20261031 ZJH 顶栏挂上换型管理器与方案库目录
        // 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条）：「新建方案」框的缺省图像来源——本机真相机插件枚举到设备才缺省「相机」，
        // 否则缺省「图片文件夹」（先用图调）。假相机插件（品牌 Fake 开头）与模拟相机不算；开框时问一次（海康 GigE 发现要一小会儿，只在开框那一刻）
        window.setRealCameraProbe([fnEnum = devHooks.fnEnumerate] {
            if (!fnEnum) return false;   // 20261102 ZJH 没有枚举：当没有真相机
            for (const quartz::vision::CameraInfo& info : fnEnum()) {   // 20261102 ZJH 逐台枚举到的
                const bool bFake = info.strBrand.startsWith(QStringLiteral("Fake"), Qt::CaseInsensitive) || info.strBrand.compare(QStringLiteral("Sim"), Qt::CaseInsensitive) == 0;   // 20261102 ZJH 假的 / 模拟的
                if (!bFake) return true;   // 20261102 ZJH 有一台真的：缺省相机
            }
            return false;   // 20261102 ZJH 一台真的都没有：缺省图片文件夹
        });
        quartz::ui::RunWindow::StationEditUiHooks stationHooks;   // 20261024 ZJH 交给窗口的两样
        // 20261031 ZJH 加工位：交给增删工位逻辑，重铺时的提示写明新工位名并选到它
        stationHooks.fnAdd = [&solution, fnStationEditHooks](const quartz::ui::NewStationRow& row, QString* pErr) {
            const QString strName = row.strName.trimmed();   // 20261024 ZJH 新工位名（重铺后选到它）
            // 20261031 ZJH 在线加工位：过产线闸、改方案、重装、重铺
            return quartz::app::addStationRow(&solution, row, s_pAsmAsm,
                                              fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "加了工位「%1」").arg(strName), strName), pErr);
        };
        // 20261031 ZJH 删工位：同一流程的其它配方一起清掉这个工位的参数键
        // 20261024 ZJH 同一流程的其它配方（当前那份不碰：存盘时按新工位表写）。评审 A-1：从方案库挑（按内容认配方，不只认 .recipe.json 后缀）
        // 20261103 ZJH 抽成一个函数：删工位清参数键、图像源页移除相机查别的配方都用它
        fnSiblingRecipes = [&solution, &recipeMgr]() {
            quartz::app::SiblingRecipes sib;
            sib.strFlow = quartz::vision::flowNameOf(solution);   // 20261024 ZJH 当前流程
            sib.strCurrentRecipePath = recipeMgr.currentPath();   // 20261024 ZJH 当前那份
            for (const quartz::vision::RecipeInfo& info : recipeMgr.recipes()) {   // 20261024 ZJH 方案库（上一次扫描）
                if (info.strFlow == sib.strFlow) sib.lstRecipePaths << info.strPath;   // 20261024 ZJH 挂在同一流程上的
            }
            return sib;   // 20261103 ZJH 交回
        };
        stationHooks.fnRemove = [&solution, &fnSiblingRecipes, fnStationEditHooks](const QString& strStation, QString* pErr) {
            const quartz::app::SiblingRecipes sib = fnSiblingRecipes();   // 20261103 ZJH 同一流程的其它配方
            // 20261031 ZJH 在线删工位：过产线闸、改方案、清同流程其它配方的参数键、重装、重铺
            return quartz::app::removeStationFromLine(&solution, strStation, s_pAsmAsm, sib,
                                                      fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "删了工位「%1」").arg(strStation), QString()), pErr);
        };
        // 20261024 ZJH P2-a5 改工位名（设计 P2a-13）：StationEdit::renameStationOnLine——副本上试 → 盘上计划（同流程配方、布局、资产与版本库目录）→ 执行 →
        // 方案换成改名后的 → 存盘（没存成整体退回）→ 存图覆盖 → 审计 → 重装 → 重铺；重铺后从盘上重读界面布局（布局文件里的工位名改过了）
        stationHooks.fnRename = [&solution, &recipeMgr, &persist, &fnReloadUiDocAfterRename, fnStationEditHooks, fnSaveSolutionTo,
                                 &setup, &tplCtl, &editor, &deviceWin, &batchRunner, &bBatchStale](
                                    const QString& strStation, const QString& strNewName, QString* pErr) {
            const QString strTo = strNewName.trimmed();   // 20261024 ZJH 新名（重铺后选到它）
            // 20261024 ZJH 评审 4：现扫一遍方案库（现场手工拷进来的同流程配方也要跟着改；同节点改名那条）
            recipeMgr.rescan(quartz::foundation::Paths::recipes());
            quartz::app::StationRenameDisk disk;                       // 20261031 ZJH 改名要动的盘上内容
            disk.sib.strFlow = quartz::vision::flowNameOf(solution);   // 20261024 ZJH 当前流程
            disk.sib.strCurrentRecipePath = recipeMgr.currentPath();   // 20261024 ZJH 当前那份（参数随存盘写）
            // 20261024 ZJH 评审 6：方案库里全部配方都给（同一流程的改写；别的流程的只用来认受保护的资产目录与共享前缀）
            for (const quartz::vision::RecipeInfo& info : recipeMgr.recipes()) {   // 20261024 ZJH 方案库（按内容认配方）
                if (!info.strFlow.isEmpty()) disk.sib.lstRecipePaths << info.strPath;   // 20261024 ZJH 老格式单文件方案没有流程：不管
            }
            disk.strRecipeDir = quartz::foundation::Paths::recipes();                   // 20261031 ZJH 方案库目录
            disk.strFlowDir = quartz::vision::flowDirOf(disk.strRecipeDir);             // 20261031 ZJH 流程文件目录
            disk.fnSaveCurrent = [&recipeMgr, fnSaveSolutionTo](QString* pErrSave) { return fnSaveSolutionTo(recipeMgr.currentPath(), pErrSave); };   // 20261024 ZJH 同「脏则存」的口径
            // 20261024 ZJH 整机存图配置：覆盖项复制到新名（别的方案也有同名工位时旧的留着）→ 写盘 → 存储服务用上（可信与否原样）
            disk.fnStorageOverride = [&persist](const QString& strOld, const QString& strNew, bool bKeepOld, QString* pErrSt) {
                quartz::vision::StorageConfig cfg = persist.config();      // 20261031 ZJH 当前存储配置的拷贝
                if (!cfg.stationOverrides.contains(strOld)) return true;   // 20261024 ZJH 没有覆盖项：没东西可搬
                // 20261025 ZJH P2-b2 评审 1：新名下已经有、而且与原名那份相同（撤销一次「复制到新名、旧的留着」的改名）——不用搬，旧的按需删掉
                if (cfg.stationOverrides.contains(strNew) && cfg.stationOverrides.value(strNew) == cfg.stationOverrides.value(strOld)) {
                    if (bKeepOld) return true;   // 20261025 ZJH 原名还有别的方案用着：都留着
                    const quartz::vision::StorageConfig cfgOld = cfg;  // 20261031 ZJH 改前的配置，审计用
                    cfg.stationOverrides.remove(strOld);               // 20261031 ZJH 删掉原名那份
                    if (!cfg.save(quartz::vision::StorageConfig::defaultFilePath(), pErrSt)) return false;        // 20261031 ZJH 写回存储设置文件，失败就退回
                    quartz::foundation::Audit::record(QStringLiteral("存储设置"), cfgOld.summary(), cfg.summary());   // i18n: skip（审计照旧中文）
                    persist.applyConfig(cfg, persist.configTrusted());  // 20261031 ZJH 存储服务立即用上，可信与否照旧
                    return true;  // 20261031 ZJH 处理完
                }
                // 20261024 ZJH 评审 10：新名下已经有覆盖项（别的方案同名工位的）——不盖掉它，说一声
                if (cfg.stationOverrides.contains(strNew)) {
                    if (pErrSt) *pErrSt = QCoreApplication::translate("quartz::app::main", "新名「%1」下已经有一份存图覆盖（别的方案同名工位的），保留它、没搬").arg(strNew);  // 20261031 ZJH 说明原因，不覆盖别人的
                    return false;  // 20261031 ZJH 不搬，返回失败
                }
                const quartz::vision::StorageConfig cfgOld = cfg;    // 20261031 ZJH 改前的配置，审计用
                cfg.stationOverrides.insert(strNew, cfg.stationOverrides.value(strOld));                      // 20261031 ZJH 原名那份覆盖项复制到新名下
                if (!bKeepOld) cfg.stationOverrides.remove(strOld);  // 20261031 ZJH 原名没别的方案用着才删掉
                if (!cfg.save(quartz::vision::StorageConfig::defaultFilePath(), pErrSt)) return false;        // 20261031 ZJH 写回存储设置文件，失败则整体退回
                quartz::foundation::Audit::record(QStringLiteral("存储设置"), cfgOld.summary(), cfg.summary());   // i18n: skip（审计照旧中文）
                persist.applyConfig(cfg, persist.configTrusted());   // 20261031 ZJH 存储服务立即用上新配置，可信与否照旧
                return true;  // 20261031 ZJH 搬好了
            };
            // 20261031 ZJH 改名用的增删工位钩子，重铺时的提示写明原名与新名并选到新名
            quartz::app::StationEditHooks h = fnStationEditHooks(QCoreApplication::translate("quartz::app::main", "工位「%1」改名为「%2」").arg(strStation, strTo), strTo);
            const std::function<void()> fnAfterOld = h.fnAfter;   // 20261024 ZJH 重铺之后再从盘上重读界面布局
            const QString strFrom = strStation;                   // 20261024 ZJH 原名（收尾时改全局布局用）
            // 20261031 ZJH 改名收尾：作废各处按旧名攒着的快照，改全局布局里的工位名，再重读画面
            h.fnAfter = [fnAfterOld, &fnReloadUiDocAfterRename, &recipeMgr, strFrom, strTo, &setup, &tplCtl, &editor, &deviceWin, &batchRunner, &bBatchStale] {
                // 20261024 ZJH 评审 2：别处按旧名攒着的快照作废（原写「同 BV 导入之后那一套」，20261102 ZJH BV 导入已删）
                setup.abandonForNewSolution();   // 20261024 ZJH 节点设置窗口：快照全丢、开着就关
                tplCtl.reset();                  // 20261024 ZJH 模板制作页：草稿清空、在途回测作废、重列清单（目录搬过了）
                editor.resetTrialSend(QStringLiteral("工位改名"), QCoreApplication::translate("quartz::app::main", "工位改名"));   // 第一个进审计（i18n: skip）
                if (batchRunner.busy()) {        // 20261024 ZJH 在途的图集批次作废（统计按工位名攒的）
                    bBatchStale = true;          // 20261031 ZJH 标记这一批的统计作废
                    batchRunner.cancel();        // 20261031 ZJH 取消在途的批次
                }
                if (deviceWin.isVisible()) deviceWin.refresh();   // 20261024 ZJH 设备窗口：工位名换了
                // 20261024 ZJH 评审 9：当前配方旁没有自己的布局文件时画面读的是全局那份——它里面绑的工位名也换掉
                const QString strOwnLayout = quartz::ui::LayoutSet::pathForRecipe(recipeMgr.currentPath());
                // 20261031 ZJH 配方旁没有自己的布局文件：画面读的是全局那份
                if (strOwnLayout.isEmpty() || !QFileInfo::exists(strOwnLayout)) {
                    // 20261031 ZJH 读出全局布局的 JSON 对象
                    QJsonObject oGlobal = QJsonDocument::fromJson(quartz::ui::AppSettings::screenLayoutJson().toUtf8()).object();
                    // 20261031 ZJH 把布局里绑定的原名换成新名，有改动才写回
                    if (quartz::app::renameStationInLayout(oGlobal, quartz::app::makeRenameNames(strFrom, strTo, {}))) {
                        // 20261031 ZJH 写回全局设置
                        quartz::ui::AppSettings::setScreenLayoutJson(QString::fromUtf8(QJsonDocument(oGlobal).toJson(QJsonDocument::Compact)));
                    }
                }
                if (fnAfterOld) fnAfterOld();  // 20261031 ZJH 原有的收尾：重装后重铺
                if (fnReloadUiDocAfterRename) fnReloadUiDocAfterRename();  // 20261031 ZJH 从盘上重读画面
            };
            // 20261031 ZJH 在产线上执行改名：副本试、搬盘上文件、存盘、重装、重铺
            return quartz::app::renameStationOnLine(&solution, strStation, strNewName, s_pAsmAsm, disk, h, pErr);
        };
        window.setStationEditHooks(stationHooks);  // 20261031 ZJH 把增删改工位的钩子交给运行画面
        // 20261024 ZJH P2-a4「新建配方」框里那句：PLC 怎么按号换到这份配方（控制块地址表 lcbmap：B+0 命令码、B+1 配方号有效、B+2..3 配方号）
        window.setPlcRecipeHowFn([bLineCtlConfigured, bLineCtlOn, nLineCtlBase, strLineCtlProblem] {
            return quartz::app::recipeSwitchHowText(bLineCtlConfigured, bLineCtlOn, nLineCtlBase, quartz::app::lineControlConfigPath(), strLineCtlProblem);   // 20261024 ZJH 评审：抽成纯函数（有用例）
        });
    }
    // 20261015 ZJH Q13a：控制块报的配方号要等方案库扫过一遍才查得到（setRecipeManager 里扫）——原来推在扫描之前，开机后 B+18 一直报 0 到下一次状态变化
    lineCtl.pushStatus();
    // 20260927 ZJH ③ P3（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：试跑通信接线。
    // 校验件每次试跑请求按**当前**方案的 comm 段新建一份（换型后 solution.comm 变了，按引用捕获读到的就是新的）；
    // 编辑器另拿「打开试跑真发」的取法：只在产线停着时建试跑自有池（只含能主动去连的主站）。节点设置窗口与图集批跑只拿校验件——
    // 它们一律只拦截、不真发
    const quartz::ui::TrialDryRunFn fnTrialDryRun = [&solution] { return quartz::app::makeCommDryRun(solution.comm); };
    // 20261031 ZJH 给编辑器接试跑通信：只校验的取法、打开试跑真发的取法、产线是否在跑、本机是否从机
    editor.setTrialComm(
        fnTrialDryRun,
        [&solution, &assembler](QString* pErr) {
            quartz::ui::TrialLiveHandle handle;   // 空 = 没打开
            if (assembler.started()) {            // 编辑器那边查过一次，这里再核：试跑池与产线池不能同时连着同一台 PLC
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "产线正在运行：先停线");  // 20261031 ZJH 告诉调用方要先停线
                return handle;                    // 20261031 ZJH 返回空句柄：没打开
            }
            const std::shared_ptr<quartz::comm::CommPool> pPool = quartz::app::openTrialLivePool(solution.comm, pErr);  // 20261031 ZJH 按当前方案的 comm 段建试跑自有池
            if (!pPool) return handle;            // 20261031 ZJH 建不起来：返回空句柄，原因已写进 pErr
            handle.pAccess = pPool;               // 20261031 ZJH 句柄持有池，关开关时随句柄析构
            const std::weak_ptr<quartz::comm::CommPool> wpPool = pPool;   // 状态只看、不续命：关开关时池要能真的析构
            // 20261031 ZJH 状态取法：池还在就报连接情况，否则空串
            handle.fnStatus = [wpPool](bool* pbAllConnected) {
                const std::shared_ptr<quartz::comm::CommPool> pAlive = wpPool.lock();  // 20261031 ZJH 池已析构则拿到空
                return pAlive ? quartz::app::trialLivePoolStatus(*pAlive, pbAllConnected) : QString();  // 20261031 ZJH 池还在就报各通道连接情况
            };
            // 20260930 ZJH P6f：同一句的中文原文，编辑器写审计时用（裁定 P6-g）
            handle.fnStatusAudit = [wpPool] {
                // 20261031 ZJH 池已析构则拿到空
                const std::shared_ptr<quartz::comm::CommPool> pAlive = wpPool.lock();
                return pAlive ? quartz::app::trialLivePoolStatus(*pAlive, nullptr, true) : QString();  // 20261031 ZJH 第三个参数要中文原文
            };
            return handle;  // 20261031 ZJH 返回打开好的句柄
        },
        [&assembler] { return assembler.started(); }, bIsSlave);
    // 20261101 ZJH P2-2（用户 11-01 现场走查：界面上没有新建 PLC 通道的入口）：编辑器「新建 PLC 通道」写进 comm 段之前，按装配同一份解析校验
    // （09 不能包含 04 的头，校验经这里注入）；过不了对话框里红字说哪一项
    editor.setCommCheck([](const QJsonObject& comm, QString* pErr) {
        quartz::comm::CommConfig cfg;                                 // 20261101 ZJH 解析结果（只要过不过）
        return quartz::comm::CommConfig::fromJson(comm, &cfg, pErr);  // 20261101 ZJH 与 SolutionAssembler 装配时同一份口径
    });
    setup.setTrialDryRunProvider(fnTrialDryRun);  // 20261031 ZJH 节点设置窗口试跑也只拿校验件
    batchRunner.setTrialDryRunProvider(fnTrialDryRun);  // 20261031 ZJH 图集批跑也只拿校验件
    fnTrialDryRunForSamples = fnTrialDryRun;   // 20261027 ZJH A3-a3b：挑图逐张试跑同样一律拦下、不真发（批跑器惰性建，建时取它）
    if (pSampleRunner) pSampleRunner->setTrialDryRunProvider(fnTrialDryRun);   // 20261027 ZJH 已经建了（理论不会：此时窗口还没显示）
    // 20260927 ZJH ③ P4：批跑只拿到工位名——按当前方案查它的标定文件（与产线 StationRunner 装的同一个）
    batchRunner.setCalibrationProvider([&solution](const QString& strStation) {
        // 20261031 ZJH 按工位名在当前方案里找定义
        const quartz::vision::StationDef* pDef = solution.station(strStation);
        return pDef ? pDef->strCalibration : QString();  // 20261031 ZJH 有定义就给它的标定文件，否则空
    });
    // 20261111 ZJH P4：各相机的标定也抄进请求
    batchRunner.setCalibrationFiller([&solution](const QString& strStation, quartz::ui::LocalRunRequest* pReq) {
        if (const quartz::vision::StationDef* pDef = solution.station(strStation)) quartz::ui::applyStationCalibration(pReq, *pDef);
    });
    // 20260922 ZJH 编辑器也要知道"现在跑的是哪一份"（用户 09-22 挖出来的真缺陷：换型后点「保存」把
    // 新配方写进旧文件）。编辑器（editor）在前面早就构造了、那时 recipeMgr 还不存在，所以这里事后注入。
    // 注入的是**怎么问**不是答案——存一份答案就会陈旧，这个 bug 正是那么来的。
    // QPointer 而不是裸引用捕获：recipeMgr 声明在 window 之后（见 recipeMgr 声明处的注释），逆序析构时它先死，
    // 而 editor 比它活得久；捕引用就是悬垂，捕 QPointer 则退化成"问不到"，安全地回到启动路径
    {
        QPointer<quartz::vision::RecipeManager> pMgrForEditor(&recipeMgr);  // 20261031 ZJH 弱指针：配方管理器先析构时退化成问不到
        editor.setCurrentPathProvider([pMgrForEditor] { return pMgrForEditor ? pMgrForEditor->currentPath() : QString(); });  // 20261031 ZJH 每次问当前配方路径，不存答案
    }

    // 20260914 ZJH 用户 09-14 要求的「预览」态：相机脱离触发自由出图、期间**不做检测**。
    // 实现放在组合根而不是界面层，理由与 setRunControl/setRecipeManager 一样——它要同时碰装配器与相机，
    // 而运行画面两者都不认识。做法：把相机从检测链上摘下来（stopCamera）→ 关触发（TriggerMode=Off）→
    // 用一个只往预览桥里丢帧的 handler 重新 startGrab。退出时原路还回去（assembler.startCamera 会按方案
    // 的触发模式重新下发 triggerFeatureSequence 并接回检测的扇出 lambda，不必自己拼）。
    //
    // **这确实会停产**：预览期间那台相机的帧一条都不进工位。用户在选这一档时已经知道（顶栏 tooltip
    // 与底栏都写着），而它换来的是触发工位在不触发时也能看到画面——对焦、对位时非它不可
    quartz::ui::PreviewBridge previewBridge;
    // 20261031 ZJH 运行画面的预览开关：进入时把工位的相机转成自由出图送预览桥，退出时接回检测
    window.setPreviewControl(
        [&](const QString& strStation, bool bEnter, QString* pErrPv) {
            // 20260914 ZJH 工位的第一台相机就是它的取图来源（build() 里 setTriggerFn 也是认 first()，口径一致）
            const quartz::vision::StationDef* pDef = solution.station(strStation);
            // 20261031 ZJH 工位不存在或没配相机：进不了预览
            if (!pDef || pDef->lstCameras.isEmpty()) {
                if (pErrPv) *pErrPv = QCoreApplication::translate("quartz::app::main", "工位「%1」没有配相机").arg(strStation);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 失败
            }
            const QString strCam = pDef->lstCameras.first();  // 20261031 ZJH 取工位的第一台相机
            if (!assembler.camera(strCam)) {                  // 20261031 ZJH 相机还没装配上
                if (pErrPv) *pErrPv = QCoreApplication::translate("quartz::app::main", "相机「%1」尚未装配").arg(strCam);  // 20261031 ZJH 说明原因
                return false;  // 20261031 ZJH 失败
            }
            // 20260929 ZJH M9 C4：改走装配层的 beginPreview / endPreview（设备窗口的预览也用它）。原来在这里直接摆弄相机：
            // 关触发与起停取流都不经相机控制锁（会与断线重连并发）；预览中重连会被换回检测回调、预览无声中断；
            // 退预览不管产线停没停都把相机拉起来。三处都由装配层统一处理
            if (bEnter) {
                QString strPv;  // 20261031 ZJH 进预览失败的原因
                // 20261031 ZJH 装配层进预览：每帧只丢进预览桥，不进工位
                if (!assembler.beginPreview(strCam, [&previewBridge](const quartz::abi::FramePtr& pFrame) { previewBridge.postFrame(pFrame); }, &strPv)) {
                    if (pErrPv) *pErrPv = QCoreApplication::translate("quartz::app::main", "相机「%1」进预览失败：%2").arg(strCam, strPv);  // 20261031 ZJH 说明原因
                    return false;  // 20261031 ZJH 失败
                }
                return true;       // 20261031 ZJH 已进预览
            }
            // ---- 退出预览：产线在跑才接回检测 ----
            QString strBack;
            if (!assembler.endPreview(strCam, &strBack)) {  // 20261031 ZJH 装配层退预览，产线在跑才接回检测
                // 20260914 ZJH 还不回去是要紧的事：那台相机此刻既不预览也不检测，工位等于哑了。
                // 如实报上去，运行画面会把模式**留在预览**而不是假装已经回到实时（见 applyViewMode）
                if (pErrPv) *pErrPv = QCoreApplication::translate("quartz::app::main", "相机「%1」恢复检测失败：%2").arg(strCam, strBack);
                return false;  // 20261031 ZJH 失败，画面留在预览模式
            }
            return true;       // 20261031 ZJH 已退出预览
        },
        &previewBridge);

    // 20260914 ZJH 用户 09-14 要求的「界面编辑」：现场自己拖面板。
    // 20260915 ZJH M8-T3（U-01）：改成两套画面（操作员/工程师，按登录角色自动换）+ 随方案存（<方案>.layout.json，
    // 与方案文件并排）。09-14 那版存在全局设置里、理由是"屏怎么摆是这台机器的事"——但格子是分辨率无关的，换屏不用重拖，
    // 而不同方案的画面确实不同（尺寸方案要看 SPC，有无方案只要判定块），总体计划也定的是随方案存。
    // 没有方案文件（内建缺省方案）或方案还没自己的画面时退回全局那份（老用户升级后拖好的屏不丢：单份旧格式两套都取它）。
    // 坏布局由 LayoutSet/ScreenLayout 整份拒绝并回落出厂，这里只把它说出来
    // 20261019 ZJH Q14a（设计 R11）：读成画面文档（视图 / 运行视图）。两处都认 version 1 / 09-14 单份旧格式（读时换算成像素视图，下次保存写 version 2）
    // 20261019 ZJH 评审 B-3：读法抽成 uiLoadDocFor（方案旁那份 → 没有才全局那份 → 都没有出厂，可测），这里只给两个来源
    auto loadUiDoc = [&recipeMgr] {
        QString strNote;   // 20261019 ZJH 修过 / 换算过 / 读坏了的说明
        const quartz::ui::UiDoc doc = quartz::ui::uiLoadDocFor(quartz::ui::LayoutSet::pathForRecipe(recipeMgr.currentPath()),   // 20261019 ZJH 方案旁那份的路径
                                                               quartz::ui::AppSettings::screenLayoutJson(), &strNote);   // 20261019 ZJH 按此刻的方案读
        if (!strNote.isEmpty()) QZ_LOGW("main", QStringLiteral("界面布局：%1").arg(strNote));   // 20261019 ZJH 只进日志
        return doc;   // 20261019 ZJH 交给调用方（运行画面 setUiDoc 时再随方案类型适配）
    };
    window.setUiDoc(loadUiDoc());   // 20261019 ZJH 开机先读一次
    // 20261024 ZJH P2-a5：工位改名之后从盘上重读画面（布局文件里绑的工位名改过了；设计页在改名前已经存完关掉）
    fnReloadUiDocAfterRename = [&window, loadUiDoc] { window.reloadUiDoc(loadUiDoc); };
    // 20260925 ZJH P1 复查 R3：换了配方，节点设置窗口作废（快照全丢、开着就关、不回滚）。
    // 不接这一条，窗口里存的还是旧配方的快照，换型后点「取消」会把旧配方的值写进新配方的同名节点。
    // 放组合根的理由同上面降权那条：运行画面刻意不认识 NodeSetupWindow
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &setup,
                     [&setup] { setup.abandonForNewSolution(); });
    // 20260926 ZJH P3 复查 R11：在途的图集批次作废（见 bBatchStale 的注释）。只在真有批次在跑时置标记，
    // 否则会把换型之后用户起的第一批吞掉
    // 20260927 ZJH ③ P3：换型就关掉「试跑真发」（试跑池是按旧方案的 comm 段建的）。产线重新起来时启动前钩子也会关，
    // 这里多挂一次是为了产线原本停着、换型不拉起产线的情形
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &editor, [&editor] { editor.resetTrialSend(QStringLiteral("换型"), QCoreApplication::translate("quartz::app::main", "换型")); });   // 第一个进审计（i18n: skip）
    // 20260929 ZJH M9 C4b：换型后设备窗口开着就按新方案刷新（相机对象已重建，原来的预览也已结束）
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &deviceWin, [&deviceWin] { if (deviceWin.isVisible()) deviceWin.refresh(); });
    // 20261011 ZJH Q2c-T9：换型 → 模板制作页清空草稿、重列清单（在途回测按停止收尾、候选文件删掉）
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &tplCtl, [&tplCtl] { tplCtl.reset(); });
    // 20261031 ZJH 换型时图集批次在跑：取消并作废这一批的统计
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &window, [&batchRunner, &bBatchStale] {
        if (!batchRunner.busy()) return;  // 20261031 ZJH 没有批次在跑：什么都不做
        bBatchStale = true;               // 20261031 ZJH 作废这一批的统计
        batchRunner.cancel();             // 20261031 ZJH 取消批次
        QZ_LOGI("main", QStringLiteral("换型时图集批次还在跑：已取消，这一批的统计作废"));  // 20261031 ZJH 记一条日志
    });
    // 20260927 ZJH ②：换型成功之后（产线已重新起来）再做引用体检留痕——放进装载器会把新配方首次用到的算子实例化拖进停线窗口
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &window, [&solution, &registry] {
        // 20261031 ZJH 逐个工位做引用体检
        for (const quartz::vision::StationDef& st : solution.stations) {
            // 20261031 ZJH 有问题的引用逐条记警告
            for (const QString& strLine : quartz::vision::refIssueLogLines(st.strName, st.flow, registry)) QZ_LOGW("引用体检", strLine);
        }
    });
    // 20260915 ZJH 换型后画面跟着方案换；recipeChanged 在切换成功那一刻由 RecipeManager 发（主线程）
    QObject::connect(&recipeMgr, &quartz::vision::RecipeManager::recipeChanged, &window,
                     [loadUiDoc, &linkAsm, &solution, &window] {   // 20261019 ZJH 换型后重读画面
        window.reloadUiDoc(loadUiDoc);   // 20261019 ZJH Q14a：设计页开着先存到旧方案旁边再关（R7），再读新方案的画面（评审 B-3：先后收进运行画面，可测）
        // 20260922 ZJH 配方层 P4：**换完配方下发给各从机**（用户 09-22「从机也要用配方切换」）。
        // 为什么非下发不可：换配方时主机的 build() 会按新配方重算这一站的期望指纹，而从机还跑着
        // 自己那份旧的——不下发的话指纹对不上，记录逐条丢弃 + 停线。
        // 20261015 ZJH Q13a：不再当场推——停着换型时链路没起（Q13a 起停着换完仍停着），当场推必失败、原来还弹模态框；
        // 在跑时换型链路刚重启，推送可能在会话上线前被丢。改成登记欠推，链路下一次上线那一拍（tick）推；推失败进报警台账（见 setFlowPushFailedFn）
        linkAsm.requestFlowPush();
    });
    // 20261025 ZJH P2-b：方案会话的撤销栈接线——编辑器先接（它停掉自己那几处快捷键）、运行窗口后接（挂全窗口快捷键与顶栏「↶ / ↷」）
    editor.setUndoSession(&undoSession);
    window.setUndoSession(&undoSession);      // 20261031 ZJH 运行窗口后接，挂全窗口快捷键与顶栏按钮
    deviceWin.setUndoSession(&undoSession);   // 20261025 ZJH P2-b3：设备窗口改的相机参数、绑定、加相机、导入采集序列进栈
    // 20261025 ZJH P2-b4b：模板页写进方案的动作进栈（调机态才登记）
    tplCtl.setUndoSession(&undoSession, [] { return quartz::ui::AppMode::instance().mode() == quartz::ui::AppMode::Mode::Setup; });
    // 20261025 ZJH P2-b4c：老节点设置窗口（P2-h 退役前）调机态开窗到关窗是一步
    setup.setUndoSession(&undoSession, [] { return quartz::ui::AppMode::instance().mode() == quartz::ui::AppMode::Mode::Setup; });
    QObject::connect(&setup, &quartz::ui::NodeSetupWindow::undoNotice, &window, [&window](const QString& strText) { window.footerHint(strText, 8000); });   // 20261025 ZJH 评审 M4：主窗口底栏说
    // 20261025 ZJH P2-b3 评审 13：设备窗口是顶层窗口，里面按 Ctrl+Z / Ctrl+Y 走主窗口同一条路（闸、编辑区、底栏都一样），结果也写设备窗口的页脚
    deviceWin.setUndoRedoFn([&window](bool bUndo, bool* pOk) { return window.undoRedo(bUndo, pOk); });
    // 20261025 ZJH 闸（P2b-5）：调机态 → 编辑器没在框选 / 掩模编辑 → 产线闸（还原可能要重装：受控没接管、产线忙都拒，同改工位）
    undoSession.setGateFn([&window, &editor, &lineRt](QString* pWhy) {
        bool bCpkOnly = false;                          // 20261109 ZJH CPK 统计 P3：是不是「生产态统计页开着、只差 CPK」那一种放行
        if (!window.undoGate(pWhy, &bCpkOnly)) return false;   // 20261025 ZJH 生产态不撤
        // 20261109 ZJH 只差 CPK 的一步撤销走热换（applyCpkStep），不重装、不碰产线：编辑器框选 / 产线受控 / 产线忙这几道闸都不用核（见 RunWindow::undoGate）
        if (bCpkOnly) return true;
        if (!editor.undoAllowed(pWhy)) return false;    // 20261025 ZJH 框选 / 掩模编辑中
        // 20261025 ZJH P2-b4b：模板页训练 / 回测 / 撤回在途的闸由模板页自己挂在会话上（setUndoSession）
        if (!lineRt.uiMayControl(pWhy)) return false;   // 20261025 ZJH 受 PLC 控制没接管
        if (lineRt.busy()) {                            // 20261025 ZJH 产线忙（优雅停止在等、换型、重装）
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "产线忙：%1").arg(lineRt.busyWhat());  // 20261031 ZJH 说明产线在忙什么
            return false;  // 20261031 ZJH 不放行
        }
        // 20261025 ZJH P2-b2：装配工位动作进行中——撤 / 重做加删工位要整份重装，会把在跑的动作中止（同增删工位的闸）
        if (const QString strAsmBusy = s_pAsmAsm ? s_pAsmAsm->busyStation() : QString(); !strAsmBusy.isEmpty()) {
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "装配工位「%1」动作进行中：跑完再撤销 / 重做").arg(strAsmBusy);  // 20261031 ZJH 说明哪个装配工位在动
            return false;  // 20261031 ZJH 不放行
        }
        return true;   // 20261025 ZJH 放行
    });
    // 20261025 ZJH 快照还原之后（P2b-3）：只差参数——已经热更新过，几处参数面板重读；结构变了——经产线运行时全量重装（保持原运行态，同编辑器应用），
    // 再重铺、选回编辑器那个工位
    undoSession.setAfterRestoreFn([&lineRt, &window, &editor, &setup, &deviceWin](bool bStructural, QString* pWhy) {
        if (!bStructural) {  // 20261031 ZJH 只差参数：参数已热更新，几处面板重读即可
            window.refreshParams();                                                  // 20261025 ZJH 运行画面只读参数页签、开放参数控件、上下限总表
            editor.onExternalParamCommitted(editor.currentStation(), QString(), QString());   // 20261025 ZJH 编辑器属性面板、工作区、「尚未设定」角标
            setup.refreshParams();                                                   // 20261025 ZJH 节点设置窗口（开着同一个节点时）
            deviceWin.refreshAfterUndo(false);                                       // 20261025 ZJH P2-b3：设备窗口开着就按方案重读（轻量：不枚举相机）
            return true;  // 20261031 ZJH 还原完成
        }
        QString strErr;   // 20261025 ZJH 重装没成的原因
        // 20261029 ZJH 审核 P3c（P2e 报）：经 reassembleFromUi（策略同编辑器应用：保持原运行态；20261102 ZJH 删 BV：「起对位」随对位删除）——撤销闸在前面判过忙，但闸之后切工位可能弹
        // 20261029 ZJH 「没应用的改动」三选一，模态框里产线照常推进（PLC 的停止 / 换型会让它变忙）；原来直接 reassemble 这时被拒、不记欠装，
        // 20261029 ZJH 方案已经换回去、运行还是旧的。现在忙就记成欠装、忙完补做（真 = 已装上或已记下）
        const bool bOk = quartz::app::reassembleFromUi(lineRt, quartz::app::ReassemblePath::ApplyTopology, &strErr);
        window.reloadStations(QCoreApplication::translate("quartz::app::main", "撤销 / 重做换回了方案结构：编辑区已按方案重读"), editor.currentStation());  // 20261031 ZJH 编辑区按方案重读，选回编辑器当前工位
        // 20261025 ZJH P2-b3：设备窗口按方案重读（相机、工位表、采集序列）——放在重装之后：「相机」一列读的是新装上的相机此刻的值；排着的结构重装作废
        deviceWin.refreshAfterUndo(true);
        // 20261025 ZJH P2-b4b：模板页由它自己挂在会话上的还原监听重读（之后叫）
        if (!bOk && pWhy) *pWhy = QCoreApplication::translate("quartz::app::main", "方案已经换回去了，但重装没成：%1").arg(strErr);
        return bOk;  // 20261031 ZJH 真 = 已装上或已记成欠装
    });
    // 20261025 ZJH P2-b2b：换型清栈挪到运行窗口——界面自己换的配方进栈（撤销 = 切回去）、换了方案 / PLC 远程换型才清（见 RunWindow::recordRecipeStep 与换型信号那头）
    // 20261015 ZJH Q13a：上线补推失败（PLC 算子不许下放、参数规格不兼容、链路断）——那一站还在按旧配方跑，而操作员以为整条线都换过去了：
    // 进报警台账（原来是模态框；tick 里弹模态框会把界面线程与排着的 PLC 命令一起卡住）
    linkAsm.setFlowPushFailedFn([&alarmCenter](const QString& strStation, const QString& strWhy) {
        // 20261031 ZJH 报一条警告：模块「主从」，说明哪个工位没换过去及原因
        alarmCenter.raise(quartz::ui::AlarmLevel::Warn, QCoreApplication::translate("quartz::app::main", "主从"),
                          QCoreApplication::translate("quartz::app::main", "工位 %1 没能换配方，仍在按旧配方跑：%2").arg(strStation, strWhy));
    });
    QObject::connect(&window, &quartz::ui::RunWindow::uiEditRequested, &window, [&] {   // 20260915 ZJH 第三刀起还要读 solution 的工位表
        // 20261019 ZJH Q14a（设计 R6 / R7）：打开调机态第 4 号子页「界面设计」。上下文：此刻的画面文档、本机工位与见过的结果键、方案类型、存盘函数
        quartz::ui::UiDesignContext ctx;
        ctx.doc = window.uiDoc();   // 20261019 ZJH 此刻的画面文档
        ctx.bAssembly = std::any_of(solution.stations.cbegin(), solution.stations.cend(),   // 20261019 ZJH 方案有没有装配工位
                                    [](const quartz::vision::StationDef& st) { return quartz::vision::isAssemblyStation(st); });   // 20261011 ZJH Q3-T3：「恢复出厂」按方案类型取那一套
        for (const quartz::vision::StationDef& st : solution.stations) {   // 20260915 ZJH M8-T3 第三刀：本机跑的工位 + 各工位见过的结果键
            if (st.strExecutor != QStringLiteral("local")) continue;       // 20261031 ZJH 不是本机跑的工位：跳过
            ctx.lstStations << st.strName;   // 20261019 ZJH 本机工位
            ctx.mapSources.insert(st.strName, window.knownSources(st.strName));   // 20261019 ZJH 这个工位见过的结果键
        }
        // 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：工位画面骨架照生产网格此刻的格子画（格数、标题、行列同生产），
        // 不再拿本机工位名一个一格——装配工位不占格、同一台相机的位置工位合成一格，这些只有生产网格自己知道
        ctx.lstGridTitles = window.gridTileTitles();
        // 20261019 ZJH Q14c（设计 R8、取舍 T3-i）：开放项下拉——从机工位的不列（参数改了不下发、结果到不了本机；手填照样认、运行时悬停说原因）
        ctx.vecExposes = quartz::ui::uiExposeEntriesOf(solution, registry);
        ctx.strAssetPrefix = quartz::vision::assetPrefixOf(solution);   // 20261019 ZJH Q14e（R6）：选的图拷到这份方案的资产目录
        // 20261019 ZJH 存盘路径在打开这一刻定下（R7）：换型之后设计页的最后一次存盘仍写回打开时那份方案旁边，不会写进换上来的方案。
        // 20260914 ZJH 立刻落盘：现场拖完就该记住；20260915 ZJH 有方案文件就存到它旁边的 .layout.json；没有（内建缺省方案）才存全局设置。
        // 20261019 ZJH 评审 A-7：有方案文件的存不到就说出来（设计页不记成已存、下次再试），不再改存全局设置（全局那份会被别的方案读走）
        const QString strPath = quartz::ui::LayoutSet::pathForRecipe(recipeMgr.currentPath());
        const quartz::ui::UiDocSaveFn fnStore = quartz::ui::uiDocSaverFor(strPath, [](const QString& strJson) { quartz::ui::AppSettings::setScreenLayoutJson(strJson); });   // 20261019 ZJH 路径已绑定
        ctx.fnSave = [fnStore, strPath](const quartz::ui::UiDoc& doc, bool bFinal) {   // 20261019 ZJH 外面包一层日志
            const QString strErr = fnStore(doc, bFinal);   // 20261019 ZJH 存
            if (!strErr.isEmpty()) QZ_LOGW("main", QStringLiteral("界面布局没存上：%1").arg(strErr));   // 20261019 ZJH 存不到：记原因
            else if (bFinal) QZ_LOGI("main", QStringLiteral("界面布局已存到 %1").arg(strPath.isEmpty() ? QStringLiteral("全局设置") : strPath));   // 20261019 ZJH 停手存盘很频繁：只在收尾那次记日志
            return strErr;   // 20261019 ZJH 原因交给设计页
        };
        window.openUiDesigner(ctx);   // 20261019 ZJH 打开设计页（调机态第 4 号子页）
    });

    // 20260914 ZJH 跨线协调：把桥接到运行画面。三条推送在 assembleOnly 里（build 之后、start 之前）挂上，
    // 这里只负责让窗口订阅信号并拿到「复位对齐」与漏件计数两个口子。**不按 isActive 分支**：autoStart 为关
    // 时此刻还没装配、isActive 恒假，若据此传空指针，之后用户手点「启动」装配出主从，状态条也不会出现。
    // 状态条改成"第一条链路出现时自动显示"，单机上它照样一个像素都不占
    window.setLinkBridge(&linkBridge,
                         [&linkAsm] { linkAsm.realignParts(); },
                         [&linkAsm] { return linkAsm.partStats().nMissed; });
    // 20261018 ZJH Q13f-T5（设计 R9）：【主机侧】从机进出错态 / 停机——进报警台账（每次进入只报一次；回到就绪 / 运行不撤：台账没有撤销接口）。
    // 不知道（离线、刚上线）不判、也不改记着的：重连后同一个出错态不重报
    // 20261019 ZJH Q13f 评审 B-I5 / A-M2：去重抽成 SlaveLineAlarms（有用例）；停机不报——从机停机时链路随之拆掉，主机只看得到离线（原来那条是死分支）
    QObject::connect(&linkBridge, &quartz::ui::LinkBridge::slaveLineChanged, &alarmCenter,
                     [&alarmCenter, alarms = quartz::ui::SlaveLineAlarms()](const QString& strLink, bool bKnown, int nBits, const QString& strError) mutable {  // 20261019 ZJH 去重表按值放在槽里
                         if (!alarms.raiseOnChange(strLink, bKnown, nBits)) return;   // 20261019 ZJH 不是刚进出错态：不报
                         alarmCenter.raise(quartz::ui::AlarmLevel::Error, QCoreApplication::translate("quartz::app::main", "主从"),  // 20261019 ZJH 出错级，模块「主从」
                                           QCoreApplication::translate("quartz::app::main", "从机「%1」出错：%2").arg(strLink, strError));   // 20261018 ZJH 刚进出错态：报一条
                     });

    // 20260916 ZJH 用户要求：主窗口不要系统标题栏（那条白条），开机就全屏；退出走顶栏「退出」按钮（TopBar::exitClicked）。
    // 无边框 + showFullScreen 盖住任务栏，是产线 HMI 的标准姿态；编辑器 / 节点设置 / 弹窗仍是带标题栏的普通窗口
    window.setWindowFlag(Qt::FramelessWindowHint, true);
    window.showFullScreen();  // 20261031 ZJH 无边框全屏显示主窗口
    // 20260920 ZJH **兜底：窗口永远不许比屏幕宽/高**（用户 09-20 报的「退出按钮会离开出界面」）。
    //
    // 那次的直接原因是顶栏里几条运行时文案（SPC 判异、相机告警）是不省略的 QLabel，
    // 它们的最小宽度直接计进顶栏的最小宽——实测一条告警就把顶栏最小宽从 1251 顶到 2511，
    // 而本机屏幕逻辑宽度只有 1707。已经在 ElidedChip 里把那几条治住了。
    //
    // 但**根因不止那几个标签**：无边框 + showFullScreen 之下，Qt 仍会强制满足 minimumSizeHint，
    // 于是任何一个把最小宽撑过屏幕的控件都会把窗口整个撑宽，右半截落到屏幕外——
    // 而无边框窗口连拖回来都做不到，产线画面上唯一的退出出口就这么没了。
    // 中央那张 12×8 网格同样没有横向兜底（RailBar 的 setMinimumWidth(140) 占 2 列，
    // 按栅格摊开就是整屏约 840 的下限），将来任何人往面板里加一个宽下限都可能复现同一类事故。
    //
    // 所以这里钉一道与具体控件无关的闸：窗口最大不超过屏幕可用区。
    // 触顶之后 Qt 会改为**压缩**内部控件（按钮变窄但还在屏幕上、还点得到），
    // 而不是把它们推到屏幕外——"难看"与"点不到"之间，产线上只能选前者。
    if (const QScreen* pScreen = window.screen() ? window.screen() : QGuiApplication::primaryScreen()) {
        // 20260920 ZJH 用 geometry() 而不是 availableGeometry()：后者扣掉了任务栏，
        // 实测会把窗口从 1707x1067 钳成 1707x1019 —— 任务栏露出来，
        // 正好破坏本窗口存在的前提（无边框 + 全屏**盖住任务栏**，产线 HMI 的标准姿态，见上一段注释）。
        // 这里要挡的是"被布局撑得比屏幕还大"，不是"占满工作区"，所以比的是整块屏幕
        window.setMaximumSize(pScreen->geometry().size());
    }
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：日志 / 审计落不了盘要当面说——原来 Logger::start 的返回值直接丢掉，审计文件打不开也只是
    // 之后每条审计静默丢弃。不拦启动（产线照样能跑），也不用模态框（无人值守自启时会把启动卡在事件循环之前），弹非模态提示
    if (!bLoggerOk || !Logger::instance().auditHealthy()) {
        // 20261031 ZJH 日志没起来与审计写不进分别说明
        const QString strWhy = !bLoggerOk
                                   ? QCoreApplication::translate("quartz::app::main", "日志没有启动（%1）：本次运行不留日志与审计。").arg(strLoggerErr)
                                   : QCoreApplication::translate("quartz::app::main", "审计文件 %1 写不进去（目录不可写、磁盘满或被别的程序占用）：本次操作可能不留审计。")
                                         .arg(Paths::logs() + QStringLiteral("/audit.log"));
        // 20261031 ZJH 非模态警告框，附带试跑真发打不开的提示
        auto* pBox = new QMessageBox(QMessageBox::Warning, QStringLiteral("Quartz"),
                                     strWhy + QCoreApplication::translate("quartz::app::main", "\n\n审计恢复之前「试跑真发」打不开。"), QMessageBox::Ok, &window);
        pBox->setAttribute(Qt::WA_DeleteOnClose);  // 20261031 ZJH 关掉就自动删除
        pBox->setModal(false);                     // 20261031 ZJH 非模态，不卡启动
        pBox->show();  // 20261031 ZJH 显示出来
    }
    // 20260916 ZJH M8-T5（U-10）：首次运行三步引导。排到事件循环里再弹，不挡主窗口第一次绘制；勾了「不再显示」就记进设置
    // 20261024 ZJH P2-a2：开机没有方案、方案库也空 → 先弹「新建方案」框（建成即切过去；取消了顶栏「新建方案…」还能再开），引导排在它后面
    // （引导三步讲的是已经有方案之后的事）。方案库不空时不弹：下拉里选一份就行
    const bool bAskNewSolution = bNoSolutionAtBoot && recipeMgr.recipes().isEmpty();
    // 20261031 ZJH 要建方案或要弹首次引导：排到事件循环里做
    if (bAskNewSolution || quartz::ui::FirstRunGuide::shouldShow()) {
        // 20261031 ZJH 400 毫秒后在主窗口上下文里弹，不挡第一次绘制
        QTimer::singleShot(400, &window, [&window, bAskNewSolution] {
            const bool bCreated = bAskNewSolution && window.showNewSolutionDialog();   // 20261024 ZJH 先建方案
            // 20261024 ZJH 评审 A-4：引导讲的是有方案之后的事——该建方案却没建成（取消 / 没权限）就不弹，下次开机再说
            if (quartz::ui::FirstRunGuide::shouldShow() && (!bAskNewSolution || bCreated)) {   // 20261024 ZJH 再引导（照旧：勾了「不再显示」就不弹）
                quartz::ui::FirstRunGuide guide(&window);  // 20261031 ZJH 首次运行引导
                guide.exec();  // 20261031 ZJH 模态弹出
            }
        });
    }
    // 20260904 ZJH S1-b Task 6：关窗自动存发生在 window 的 closeEvent 里（设计 §6.5），也就是这次 app.exec()
    // 返回之前——那一刻工位与相机都还在跑，但方案对象（solution）只被主线程读写：StationRunner 只读自己那份
    // 热更新后的快照，不会跟主线程一起碰同一个 Solution 对象，所以在 stopAll() 之前存是安全的。
    // 20260907 ZJH U1-a Task 4 附记：本任务把运行画面的参数页签固定只读、ROI 在图编辑与训练链整体删除后，
    // 运行画面自身已经没有任何路径会再把 solution 改脏（isDirty() 在这条切片里实际上会一直是 false）——
    // 这段保存检查在当前切片形同防御性剩余逻辑，为将来（U1-b 编辑器接回写入路径、或方案支持外部热加载）
    // 预留，不删。stopAll() 仍然紧跟在 app.exec() 之后，先停工位与相机、再停底座这个顺序不变（架构 §9），
    // 关窗保存与停机顺序是两件独立的事，不能因为都在这一段就以为谁依赖谁
    // 20260914 ZJH HC7：件号汇总的超时靠这一拍推进（链路自己有线程，只有汇总要拥有者喂节拍）。100 ms 足够：汇总窗口缺省 2 s，判定最多晚这一拍。
    // 20261018 ZJH Q13f-T4（设计 R8）：改成无条件建——原来只在开机方案是主从时才建，换型换成主机方案就没有节拍（欠推、件号基准、汇总超时、
    // 从机对账都不走）。不是主从时 tick 里什么都不做（单机路径照旧一行网络代码都不跑）
    QTimer aggregateTimer;
    QObject::connect(&aggregateTimer, &QTimer::timeout, [&linkAsm] { linkAsm.tick(quartz::foundation::nowUs()); });  // 20261019 ZJH 每拍推进主从（汇总超时、欠推、对账）
    aggregateTimer.start(100);  // 20261019 ZJH 100 ms 一拍，无条件
    // 20261021 ZJH HC13-P2（设计 R2-4）：事件循环跑起来之后，停线 / 装配里的慢等待（工位收尾、相机监视器收尾、开真相机）放临时线程、
    // 界面线程在排除用户输入的局部循环里等——窗口不「未响应」、顶栏的「停止中」画得出来、PLC 排进来的命令按「忙」回。
    // 开机那一次装配在 exec 之前，照旧同步（窗口那时还不接输入）；exec 返回后关掉，退出收尾照旧同步
    quartz::foundation::ResponsiveWait::setEnabled(true);
    // 20261025 ZJH P2-b：开机这一路上方案被改过好几回（换型管理器接上、迁移、补推……）——从此刻的方案开始记，不说话
    undoSession.clear(QString());
    const int nExit = app.exec();  // 20261031 ZJH 进入事件循环，直到主窗口退出，返回值即进程退出码
    quartz::foundation::ResponsiveWait::setEnabled(false);   // 20261021 ZJH 退出收尾（stopAll、停出口）照旧同步
    lineRt.shutdown();   // 20261015 ZJH Q13a：产线运行时收尾（在等的优雅停止当场收、接管交还、之后的命令一律拒）
    // 20261020 ZJH Q15a：通讯插件全部停（各发 Shutdown 再 stop、插件线程 join）——在运行时收尾之后（在等的动作已经回了 ActionDone），
    // 在 IO 控制线与控制块之前（插件停得快，不让外部系统比 PLC 晚知道视觉走了；用例 source rule Q15a 守着这个顺序）
    commHost.stopAll();
    // 20261018 ZJH Q13e-T3：IO 控制线全部输出写 0（Ready 先落）、停线程、关设备。Q13e 评审 A-M1：排在控制块之前——控制块停线程与通道可能要等，
    // 这期间 IO 线上的 Ready 不能还挂着让 PLC 以为视觉还能接活（用例 source rule Q13e 守着这个顺序）
    lineIo.stop();
    lineCtl.stop();      // 20261015 ZJH Q13a-T4：控制块写停机状态（状态码 2、心跳 0）、停线程与通道——PLC 先知道视觉走了，再停产线
    // 20260927 ZJH ③ P3：事件循环已停——关掉「试跑真发」并等在途的真发调用做完（最多 3 s），真发的审计要赶在
    // shutdownFoundation 停日志之前写出去；排在停产线之前，与「先收试跑池、再动产线」同一个次序
    editor.shutdownTrialSend(3000);
    // 20260904 ZJH 缺陷 2 复核：用户可能已经按过界面上的「停止」，这一句于是成了第二次 stopAll()——安全。
    // stopAll() 幂等：SimCamera::stopGrab 首句 `m_bGrabbing.exchange(false)` 为假直接返回，
    // StationRunner::stop 首句 `m_bRunning.exchange(false)` 为假返回 NotRunning，两者都不会重复 join 已回收的线程。
    // 所以这一句无论如何都要留着：界面没停过时它是唯一的停机点
    // 20261018 ZJH Q13f-T4（设计 R6）：主机退出——停链路之前给在线的从机发 Stop、等送出（不是主机 / 链路没起：什么都不做）
    linkAsm.sendControlToSlaves(QStringLiteral("Stop"), 300);
    linkAsm.stop();           // 20260914 ZJH HC7：链路线程先停，再停工位与相机
    assembler.stopAll();      // 20260903 ZJH 先停工位与相机，再停底座
    persist.stop();           // 20260927 ZJH ① 工位停了再停出口：写图排空 → 清盘 → 写库提交，然后才关日志（修订 v2 R15）
    alarmJournal.stop();      // 20261021 ZJH HC13-P5：报警台账排空写完（最多 3 s），赶在关日志之前
    // 20260905 ZJH S2-b Task 3：清空看门狗回调，抢在 shutdownFoundation()（内部才真正调 Watchdog::instance().stop()
    // 去 join 巡检线程，见 Foundation.cpp「先停看门狗，再停日志」那句注释）之前显式做一次。stopAll() 与
    // shutdownFoundation() 之间巡检线程理论上仍在跑，不清掉的话，回调仍然裸引用着 alarmBridge——虽然眼下这两行
    // 紧挨着、窗口极小，但这份纪律不该依赖"两行离得近"这种脆弱假设，谁在中间插一段耗时逻辑都不该引入悬垂引用
    Watchdog::instance().setCallback(nullptr);
    shutdownFoundation();  // 20261031 ZJH 最后收底座：先停看门狗，再停日志
    return nExit;          // 20261031 ZJH 返回事件循环的退出码
}
