<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en" sourcelanguage="zh_CN">
    <context>
        <name>quartz::ui::SettingsDialog</name>
        <message>
            <source>系统设置</source>
            <translation>System Settings</translation>
        </message>
        <message>
            <source>启动后自动运行工位</source>
            <translation>Run stations automatically on startup</translation>
        </message>
        <message>
            <source>勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，由顶栏「启动」手动开始（调试期用）。下次启动生效，本次运行不受影响。</source>
            <translation>Checked: all stations are assembled and started as soon as Quartz starts (for unattended lines). Unchecked: stations stay "Stopped" after startup and are started with "Start" on the top bar (for debugging). Takes effect on the next startup; the current run is not affected.</translation>
        </message>
        <message>
            <source>改参数后自动重跑这个节点</source>
            <translation>Re-run the node automatically after a parameter change</translation>
        </message>
        <message>
            <source>勾选：节点设置窗口里、以及主窗口试跑之后，改一个参数停手 0.3 秒就自动重跑这个节点，图上立刻看到效果；不勾选：改完手动点运行（大图或慢算子时用）。立即生效。</source>
            <translation>Checked: in the node setup window, and after a trial run in the main window, the node re-runs 0.3 s after you stop editing a parameter, so the image shows the effect at once. Unchecked: run it manually after editing (for large images or slow tools). Takes effect immediately.</translation>
        </message>
        <message>
            <source>无人操作时自动退回操作员，闲置</source>
            <translation>Return to Operator automatically when idle for</translation>
        </message>
        <message>
            <source> 分钟</source>
            <translation> min</translation>
        </message>
        <message>
            <source>勾选：工程师或管理员登录后，整台电脑超过这么久没有键盘鼠标输入，就退回操作员——离开调机态，节点设置窗口里没点「确定」的改动按「取消」退回。到点前 30 秒底栏先提示，动一下即取消。盯着实时画面调机、长时间不碰键鼠的现场别勾，或把时间放长。立即生效。</source>
            <translation>Checked: after an engineer or administrator logs in, if the computer gets no keyboard or mouse input for this long, the session returns to Operator: setup mode is left, and changes not confirmed with "OK" in the node setup window are reverted as with "Cancel". The bottom bar warns 30 s before; any input cancels it. Leave this off, or use a longer time, where engineers watch the live view for long periods without touching the keyboard or mouse. Takes effect immediately.</translation>
        </message>
        <message>
            <source>界面语言</source>
            <translation>Language</translation>
        </message>
        <message>
            <source>界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。</source>
            <translation>Language of the user interface. Takes effect after restarting Quartz; the current run is unchanged. Logs, audit records and exports do not change with the language.</translation>
        </message>
        <message>
            <source>存储与存图…</source>
            <translation>Storage and Image Saving…</translation>
        </message>
        <message>
            <source>检测记录写库、按全部 / OK / NG / 抽样存图、按日期分目录、磁盘配额与自动清理、导出 CSV</source>
            <translation>Inspection records to the database; save all / OK / NG / sampled images in date folders; disk quota and automatic cleanup; CSV export</translation>
        </message>
        <message>
            <source>用户管理…</source>
            <translation>User Management…</translation>
        </message>
        <message>
            <source>查看日志…</source>
            <translation>View Logs…</translation>
        </message>
        <message>
            <source>导出诊断包…</source>
            <translation>Export Diagnostic Package…</translation>
        </message>
        <message>
            <source>把最近的日志、审计、崩溃转储、当前方案与环境信息打成一包（logs 旁的 diag 目录），报障时发给我们</source>
            <translation>Pack recent logs, audit records, crash dumps, the current recipe and environment info into one package (the diag folder next to logs); send it to us when reporting a problem</translation>
        </message>
        <message>
            <source>导出失败：%1</source>
            <translation>Export failed: %1</translation>
        </message>
        <message>
            <source>已导出：%1</source>
            <translation>Exported: %1</translation>
        </message>
        <message>
            <source>打开文件夹</source>
            <translation>Open Folder</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
    </context>
</TS>
