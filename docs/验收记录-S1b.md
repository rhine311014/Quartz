# S1-b 验收记录：运行画面（HALCON 视图、窄栏、属性抽屉、检查项、训练链）

> 记录时间：2026-09-04 06:47
> 对应计划：docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md
> 设计：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md §6
> 自动化基线：scripts/run_tests.ps1 → RESULT total=122 passed=122 failed=0；干净重编零警告
> 提交：T1(920401d)、T2(2f8ba5a+b3fa532)、T3(3fe7941)、T4(fff5938)、T5(c2c1198+321d6e0)、T6(8fdc7e1+ec52d57+7784e90)

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 视图几何：适配/以鼠标为锚缩放（带上下限）/平移兜底/屏幕转图像坐标 | 通过 | TestViewGeometry |
| 2 | ROI JSON ↔ drawing object 参数三种形状互转、缺键报错 | 通过 | TestViewGeometry |
| 3 | 属性表模型：层/分组/六种编辑器类型/依赖键可见性 | 通过 | TestPropertyModel |
| 4 | 提交唯一走 Solution::setParam，钳制回显、拒绝不改值、置脏 | 通过 | TestPropertyModel |
| 5 | HALCON 窗口显示帧与叠加、缩放平移冻结 | 部分 | 人工：冒烟起停正常；交互见下方人工验收 |
| 6 | 窄栏工位/节点着色与选中联动 | 部分 | 人工 |
| 7 | 检查项表实测/限值/不合格标红 | 部分 | 人工 |
| 8 | 训练链：当前帧存参考图 → trainRequest 递增 → 重建模型 | 部分 | 人工 |
| 9 | 关窗自动存方案、停机顺序 | 通过 | 冒烟日志（保存 + stopped + 底座停机） |
| 10 | 只重编卡尺 DLL 重启即生效（架构 §14 验收句） | 部分 | 人工 |

## 人工验收（用户执行，逐条打勾）

1. 起 `build\Debug\quartz.exe`：左栏出现「工位1」与五个节点圆点，图像区实时显示刹车盘并有绿色轮廓/圆/卡尺框叠加，底部检查项表三行（分数/直径/宽度）随帧刷新
2. 点某个节点：叠加只剩该节点的图元，右侧抽屉出现该算子的参数（只展开「现场」层），底部只剩该节点的检查项
3. 改卡尺上限到一个会 NG 的值：抽屉提示钳制（若越界），窄栏该节点变红，检查项那行标红，工位行「通过」不再增长
4. 点「冻结」：图像停住，计数继续走；再点取消冻结，图像跟上
5. 形状匹配节点 → 「模型区域」→「在图上编辑」：图像自动冻结并出现可拖手柄的矩形，拖好后确定，抽屉里的摘要数字变了
6. 点「训练」：`recipes/assets/工位1/形状匹配.ref.png` 出现，下一轮匹配分数仍正常
7. 关窗：`recipes/default.json` 的修改被保存，`build\Debug\logs\quartz.log` 末尾依次是工位 stopped、SimCamera 停流、底座停机
8. 改 `src/06检测工具/03卡尺/CaliperParams.cpp` 里一个缺省值 → `cmake --build --preset debug --target quartz_tool_caliper` → 重启 `quartz.exe`，属性表里该参数的缺省值已变

## 遗留 Minor（本切片评审记录）

- Task 1 (T1): ①panRect 的头注释「图像至少一半还在视野里」在放大 2 倍以上时兑现不了，实际保证是「屏幕上至少一半是真图像 + 图永不全丢」，改注释不改码；②fitRect 里多了一行澄清注释未在报告披露（零行为影响）
- Task 2 (T2): Important: HalconView.cpp:204 resizeEvent 的 SetWindowExtents 是全文唯一未包 try/catch 的 HALCON 调用（异常穿出 Qt 事件处理器＝崩溃），已在 resizeEvent 补异常防护；Minor: ①fitToWindow 未校验控件自身宽高为 0 的退化情形（有 setMinimumSize 兜底，下次 resize 自愈）；②drawOverlays 先 SetColor 再判点数，跳过项白设一次颜色，已改 SetColor 移到各分支内；③报告签名表里三个 Create… 的行号与名字顺序未一一对应（事实各自正确）；④WriteString 中文文本待人工验证
- Task 4 (T4): ①依赖键提交会在编辑器自己的信号处理器里同步 rebuild 并销毁该编辑器——评审推断安全（Qt index widget 走 deleteLater，且调用后不再碰指针）但未实证，T6 冒烟要专门走一次依赖键编辑；②空 strGroup 渲染无名分组；③收紧范围后旧值被 spin box 预钳、无修正提示；④整树重建丢展开状态与未提交编辑
- Task 5 (T5): 四个圆点 RGB 是实施者自选，T6 接进窗口后做一次视觉确认
- Task 6 (T6) 评审遗留: ①节点选中为空串时抽屉弹出空占位（RailBar 合并未命中时清选中）；②极窄窗口下浮动件坐标可能重叠；③训练路径不做文件名安全检查（本地配置可信，与其它控件同信任级）；④训练两步提交失败不回滚 refImage（错误文案已注明「建模未执行」）

## 控制端裁定（执行期）

- Ruling 1: 模型：T1/T3（有完整代码与用例，逻辑密集）sonnet，T2/T4/T5/T6（Qt 外壳，要点式，需判断）sonnet，T7 haiku；评审 sonnet；终审与终审修复波 opus — 代价若错：成本
- Ruling 2: 日期 2026-09-04，新注释一律 20260904 ZJH；DEVLOG 当日段已存在，条目加在顶部 — 代价若错：无
- Ruling 3: 计划里的 HalconCpp/Qt 方法名与实际头文件不符时按头文件改，报告写明，不算偏离 — 代价若错：无
- Ruling 4: T2/T4/T5/T6 没有自动化用例（QWidget 与原生 HWindow 无法离屏构造），闸门定为「零警告构建 + 全量用例仍绿 + 带超时的界面冒烟（起进程 12 秒 → CloseMainWindow → 查日志）」；界面交互本身进人工验收清单 — 代价若错：界面缺陷要靠人工验收发现
- Ruling 5: 提交署名用 Co-Authored-By: Claude Opus 5（与用户当前所选模型一致）；子代理若沿用自身署名不返工，收尾在台账记一笔 — 代价若错：无
- Ruling 6: ③控制端独立验算确认：640×480 图放进 800×400 窗口，限制维是高 → 行 0..479 精确、列撑开居中（pillarbox），实现正确、计划用例断言反了；接受改用例，计划正文随收尾同步 — 代价若错：无
- Ruling 7: 接受③——两个语义（增量平移的上一点 vs 本次按下的起点）本就该是两个字段，计划头文件漏了一个，属计划缺口不是偏离；计划正文随收尾同步 — 代价若错：无
- Ruling 8: Roi 结构校验缺口——评审建议在 abi/ParamSet.cpp 的 Roi 分支按 ParamSpec.h 注释里那张三形状字段表做必填键校验（像 Enum 那样拒绝）。判定：真实但低风险（已知生产路径都按形状构造完整 map，roiToDrawingParams 下游也会报错），不在 S1-b 范围内改 abi；记为遗留 minor 交终审分诊 — 代价若错：无
- Ruling 9: ⑤属计划措辞错误（控制端已复核 ParamSpec.h:9 确为 Field/Judge/Expert/Display），显式表实现更稳，接受并随收尾同步计划；①②③④接受为记录项 — 代价若错：无
- Ruling 10: ①判为正确性问题，评审前先修：setNodes 改为合并；②接受启发式与新增成员（签名只给快照，属计划缺口）；③裁定 4 的固有代价，T6 冒烟与人工验收覆盖 — 代价若错：观感层面，可回退

## 自动化基线

- 118 → 120（T1）→ 120（T2）→ 122（T3）→ 122（T4–T6）；RESULT total=122 passed=122 failed=0；干净重编零警告
- T2/T4/T5/T6 无自动化用例（QWidget 与原生 HWindow 无法离屏构造，裁定 4），闸门是零警告构建 + 全量绿 + 带超时的界面冒烟
- 界面冒烟覆盖范围：应用启动、插件加载、工位启动、相机回放、帧显示、停机；未覆盖：节点选中切换、属性表交互、ROI 编辑、训练按钮（所有鼠标交互及可视确认事项进人工验收清单）
