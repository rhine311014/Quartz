## C1 [medium 3/3] src/01视觉内核/NodeRefCheck.cpp:47 像素转物理「两点」模式下 nodeB 被当成必填：误报 Error，还会拦下清空 nodeB 的正常写入
isRequired 必填表里有 "PixelToPhysical/nodeB"（第 47 行），注释写的是「只在两点模式可见」，把可见和必填当成了一回事。可是在运行期 nodeB 是可选的：PixelToPhysicalTool.cpp:164 写的是 bTwoNodes = !nodeB().trimmed().isEmpty()，nodeB 留空时改读 nodeA 自己的 row1/col1/row2/col2（规格提示 PixelToPhysicalParams.cpp:43 的原话是「留空则改从上游节点的 row2/col2 取（拟合直线、几何运算给的就是这一对）」）。kind 的缺省值就是 twoPoints，所以 slotActive 为真，于是第 252-253 行对空着的 nodeB 报 RequiredEmpty Error。
SCEN: 流程为 图像源 → 拟合直线 → 像素转物理，参数 kind=twoPoints（缺省）、nodeA=拟合直线、nodeB 留空，用来量线段长度，是文档推荐的用法，运行正常。结果有四处出问题：(1) 画布卡片上一直挂着红标「第二节点必须填」，属性面板常驻行显示红字，装载日志也记成「错误」。(2) 新拖入这个节点后点「应用到运行」，弹窗把它列成要确认的错误。(3) 用户原先填过 nodeB，想清空它、改用 row2/col2 的读法时，面板提交闸会拦下，提示「没有写入」。(4) 用户为了消掉红标去填一个 nodeB，测量就从「A 的两个端点」悄悄变成「A.row/col 到 B.row/col」，量的东西变了。
FIX: 把 PixelToPhysical/nodeB 从 isRequired 里拿掉（Fixture/nodeB 在 pointAngle/twoPoints 模式下确实是必填，保留）；再补一条用例：twoPoints 模式、nodeB 为空时零 Error。

## C2 [medium 3/3] src/09界面/编辑器/FlowEditController.cpp:1008 应用前确认的「新增错误」差集不看级别：勾回一个停用节点，它原有的引用错误升级成 Error 也不会弹确认
confirmRefIssuesBeforeApply 在第 1001-1003 行把方案现行流程的全部问题（包括 Warning）放进 setBefore，第 1008 行只要 identity 已在 setBefore 里就跳过。refIssueIdentity（NodeRefCheck.cpp:445-447）只由持有者、键、code、目标组成，不含级别。持有者停用时 checkNode 会把它的问题全部降成 Warning（NodeRefCheck.cpp:228-233）。所以节点在方案里是停用的、到草稿里勾回启用时，同一个问题从 Warning 升成 Error，identity 不变，被当成「原有问题」放过去，一次确认也不弹。
SCEN: 方案里「判定」处于停用状态，它的 rule1Left="旧卡尺.value"，而「旧卡尺」早就删了。这时体检报 NodeMissing Warning，文案带「（本节点已停用，不影响这一轮）」。用户在画布上把「判定」的勾选框勾上（草稿 structureDirty 变为真），然后点「应用到运行」。应用后的流程里这一条是 NodeMissing Error，但 identity 与方案里那条 Warning 相同，第 1008 行跳过，不弹框直接 replaceFlow 并重建。产线从此每件都判 NG，而这正是应用前确认该拦的情况。
FIX: setBefore 只收 level==Error 的问题（或者把级别拼进 identity），让 Warning→Error 的升级算作新增。

## C3 [medium 3/3] src/09界面/编辑器/FlowCanvasModel.cpp:289 按有效值改写让「改名再手工改回」留下显式 imageFrom：草稿一直算脏，点应用会白白停线重建一次
renameNode 现在带注册表调 rewriteNodeRefs（NodeRefs.cpp:158-165）。节点没写 imageFrom 时，先按缺省补出有效值，改到了就写成显式键。改回原名时，这个显式键还是写回去，不会回到「没写」。改动之前不带注册表，稀疏节点不受改名影响，手工改回后 m_flow.toJson()==m_baseline，草稿是干净的。现在稀疏节点多出一个 imageFrom="图像源.image"，dirty()/structureDirty() 一直为真，而这个值和缺省完全相同，运行语义没有任何变化。
SCEN: 用随仓库发的 default.json（找圆/卡尺/形状匹配都没写 imageFrom）打开编辑器，把「图像源」改名为「相机」，再手工改回「图像源」（没用 Ctrl+Z；只有撤销会按快照还原）。之后：应用按钮一直亮，切工位或关编辑器都弹「草稿脏」三选一。点「应用到运行」时 structureDirty 为真，于是 bNeedRebuild（FlowEditController.cpp:1175）触发 stopAll→build→startAll，产线停帧、相机重开、模型重载，还把方案置脏、关窗时提示存盘。flowForApply 取的是方案参数，实际内容一个字没变，这一整套都是白做。
FIX: 改写后如果新值等于规格缺省、而原来就没写这个键，就不写成显式键（或者再删掉这个键）；也可以只在有效值确实指向被改名节点、且改名后不等于缺省时才写显式键。

## C4 [low 3/3] src/09界面/编辑器/FlowCanvas.cpp:567 删节点后的点名只认 NodeMissing：删掉「图像源」时，靠缺省读它的节点一个都不点名
reportDanglingAfterDelete 只挑 code==NodeMissing 的问题。有效值等于规格缺省、而目标不在的引用，体检报的是 DefaultPlaceholder（NodeRefCheck.cpp:319-325，strTargetNode 同样填了），这里被过滤掉了。这类引用正是 ② 要补上的缺口（稀疏节点靠缺省「图像源.image」在跑）；设计稿 2.4 写的是按「nodesReferencing 判据 + 有效值补缺省」点名引用者。
SCEN: default.json 的流程为 图像源 → 形状匹配 → 找圆/卡尺，这三个节点都没写 imageFrom。用户在画布上删掉「图像源」。「图像源」没有前驱，P1/P4 不会改绑，下游三个节点有效值仍是 "图像源.image"，体检报 DefaultPlaceholder。reportDanglingAfterDelete 过滤后结果为空，不发「删掉『图像源』后，『形状匹配』『找圆』『卡尺』里引用它的地方悬空了」这条提示。删光度立体缺省引用的「光1」也是同样情况。
FIX: 过滤条件改成 code 为 NodeMissing 或 DefaultPlaceholder，strTargetNode 在被删集合里就点名。

## C5 [low 2/3] src/01视觉内核/NodeRefCheck.cpp:312 判定规则引用本节点前面规则的 ruleNValue 时一律放行，没看规则 N 是不是空的
第 309-314 行只要 N<当前规则号就放行。但 JudgeTool.cpp 在规则 N 为空（左右都空，r.empty()）时执行 setScalar(ruleNValue, {})，写进去的是空列表；scalarOf 取到空列表时返回 NaN 并记进 lstMissing，引用它的规则每件都判不合格。体检对此一声不吭；在面板上清空规则 N 时，提交闸只比被编辑的那个键，也不会重新检查后面引用 ruleNValue 的规则。
SCEN: 判定参数：rule2Left="判定.rule1Value"，rule2Right="卡尺.value"，rule1Left 和 rule1Right 都为空（比如用户后来把规则 1 清掉了）。运行期每件都 NG，strError 显示「缺字段：判定.rule1Value」。体检零问题，画布不亮红标，应用前也不弹确认。
FIX: 放行前再查规则 N 的左右有效值，至少一侧非空才放行；两侧都空时报 SelfRef 或新加一种 code（例如「规则 N 未设置」）。

## C6 [low 3/3] src/01视觉内核/NodeRefCheck.cpp:354 「名.」末尾带点的引用被当成整节点引用，跳过字段与种类检查，形成漏报
splitFieldRef（NodeRefs.cpp:18-24）只要求点不在最前，所以 "卡尺." 切出来是节点「卡尺」、字段为空串；shapedFieldRef 也判它为合法写法，不报 BadShape。进入目标循环后，第 354 行 if (t.strField.isEmpty()) continue; 把它当成 nodeA/nodeB 那种整节点引用直接跳过，FieldMissing 和种类检查都不做。运行期 hasScalar("卡尺.") / hasImage("图像源.") 必然查不到。
SCEN: 判定 rule1Left 敲成 "卡尺."（漏了字段名），或者 PLC 写表的 key 填成 "找圆."、单键 imageFrom 填成 "图像源."。运行期判定每件 NG（或 PLC 整条失败、吃图算子报没有输入图）。体检零问题，面板提交闸放行，画布不亮红标。
FIX: splitFieldRef 或体检一侧要求字段非空；对字段类格式（FieldRef/FieldRefList/Template/JsonRowsKey），字段为空的项报 BadShape。

## C7 [low 3/3] src/01视觉内核/NodeRefs.cpp:29 模板空占位符「{}」「{ }」体检不报，运行期在缺字段策略为 fail 时整条发送失败
体检用的 templateRe 是 \{([^{}]+)\}，匹配不到 {}；{ } 能匹配上，但 refItemsIn 和 refsIn 去掉空白后得到空项，直接丢弃。运行期 expandSendTemplate 用的正则是 \{([^{}]*)\}（SendResultParams.cpp:41），两种写法都匹配；strName 去空白后为空串，不是内建占位符，hasScalar("") 为假。onMissing=fail（缺省）时整条发送失败。
SCEN: 发送结果 template="R,{station},{ },{找圆.diameter}"（多敲了一对空花括号），onMissing 为缺省的 fail。运行期每件都报「模板占位符 {}：结果表里没有这个字段」，报文一条都发不出去。体检零问题。
FIX: 两处正则对齐成 [^{}]*，或者在 refItemsIn(Template) 里保留空项，交给 TemplatePlaceholder 按 onMissing 分级报出。

## C8 [medium 3/3] src/09界面/编辑器/FlowEditController.cpp:1003 应用前确认的差集身份不含级别：把停用的持有者重新勾上后，它的引用错误不弹确认就上线
confirmRefIssuesBeforeApply 把方案现行流程的全部问题（不分级别）按 refIssueIdentity 放进 setBefore（998-1004 行），身份只含 持有者|键|code|目标|字段（NodeRefCheck.cpp:445），不含级别。持有者停用时 checkNode 把它的问题全降成 Warning（NodeRefCheck.cpp:231）。于是方案里停用、草稿里重新启用的节点：问题在草稿里重新变成 Error，但身份已在 setBefore 里，1008 行直接跳过，确认框不弹。面板闸同样不管停用节点（全是 Warning），所以节点停用期间写进去的坏引用，两道闸都拦不到。
SCEN: 方案里「判定」已停用，rule1Left=「卡尺.widht」（字段拼错，体检是 FieldMissing，停用所以是 Warning；也可能是停用期间在面板里写的，面板闸不拦）。在画布上把「判定」的勾选框勾回来，点「应用到运行」。structureDirty 为真，照常体检：应用后这条是 Error，身份与 setBefore 里那条 Warning 相同，被当成原有问题 → 不弹确认直接应用 → 「判定」每件都判 NG。画布角标此时是红的，但确认框没弹。
FIX: setBefore 只收方案里的 Error（或把级别并进身份），这样 Warning→Error 会算成新引入。

## C9 [medium 3/3] src/09界面/编辑器/FlowEditController.cpp:983 应用的其它入口（换工位、关窗、换型前三选一、节点设置窗口「现在应用」）不体检，也没有提示和日志，与设计修订不符
设计修订要求：其它调用方（askDraft / requestClose / 换型 / 节点设置窗口）照常应用，但问题要写进提示和日志。实现只在 onApplyClicked 里体检（984 行）。applyTopology（1135-1250 行）在 671/880/906/1572/1125 这几个入口都不体检，不写提示，也不写日志。main.cpp 只在启动、换型成功、从机收到推送时写「引用体检」日志。983 行注释给的理由是「角标与面板常驻行已经把问题摆在明面上」，但换工位这条路应用之后画布立刻换成另一个工位，关窗这条路窗口直接关掉，角标根本没机会被看到。
SCEN: 草稿里删掉「卡尺」（「判定」rule1Left=「卡尺.width」），接着在顶栏工位下拉切到「工位2」→ askDraft 弹框，缺省按钮就是「应用」→ applyTopology 直接生效，「判定」每件 NG。删节点时那条 5 秒红字早就消失了，画布显示的是工位2，日志里也没有任何「引用体检」记录。关窗时选「应用」、节点设置窗口里点「现在应用并继续」也是同样结果。
FIX: 在 applyTopology 成功之后（或非按钮入口里），对新引入的 Error 写 QZ_LOGW("引用体检", …)，并在提示行点名。

## C10 [medium 3/3] src/09界面/编辑器/FlowCanvasModel.cpp:289 按有效值改名：图像源改名再改回原名后，稀疏节点多出显式 imageFrom，草稿无端变脏，应用会停线重建
renameNode 现在带注册表按有效值改写，没写的键碰到了就写成显式键。第一次把「图像源」改名成「相机」，所有稀疏吃图节点的草稿参数被写成显式 imageFrom=「相机.image」。再改回「图像源」（这是一次新的改名，不是撤销，所以不走快照还原）时，这些显式键被改成「图像源.image」，但仍然是显式键。基线里是稀疏的，所以 dirty() 和 structureDirty()（198-203 行，只去掉 pos 后比 JSON）都为真。改名映射此时已经擦空，flowForApply 仍取方案里的稀疏参数，运行内容其实没有任何变化。提交说明写的「撤销回到稀疏不脏」只覆盖了撤销，改回原名没覆盖。
SCEN: 随仓库发的方案（找圆 / 卡尺都没写 imageFrom）。画布上把「图像源」改名「相机」，再把「相机」改回「图像源」。「应用到运行」按钮一直高亮；切工位或关窗会弹「有未应用的拓扑改动」。点应用后：确认框不弹（没有新错误），但 bNeedRebuild=structureDirty 为真，于是 replaceFlow 置脏，并且 fnApplyTopology 停机重装工位（相机重开、模型重载），而运行内容一字未变。改之前（不带注册表）改回原名后草稿等于基线，是干净的。
FIX: 改写后若新值等于该键规格缺省且原先没写这个键，就删掉显式键回到稀疏；或者 dirty/structureDirty 按有效值比较。

## C11 [low 3/3] src/09界面/编辑器/FlowCanvas.cpp:567 删节点后的「悬空」点名漏掉最常见的两种：删图像源（缺省占位）、删改过名的已应用节点
reportDanglingAfterDelete 只挑 code==NodeMissing 且目标在本批被删名单里的问题。(1) 稀疏节点靠缺省读「图像源.image」（显式写成缺省值也一样），删掉「图像源」后体检给出的是 DefaultPlaceholder，不是 NodeMissing，直接被 567 行过滤掉。(2) 体检在删除之后才做（566 行），而 removeNode 会擦掉改名映射（FlowCanvasModel.cpp:247-249；removeNodeInternal 470 行的注释也写了删完之后有效值会换回方案名空间）。改过名的已应用节点被删后，持有者引用的目标是方案里的旧名，不在 setDeleted（草稿名）里，所以点不到。设计修订写的是「开宏前按批算一次」，实现改成了删完再算。
SCEN: (1) 流程「图像源→找圆→判定」，找圆没写 imageFrom。选中「图像源」按 Delete：图像源没有前驱，不会改绑，找圆悬空，但顶栏没有「删掉…后…悬空」提示（只剩角标）。(2) 方案里「卡尺」在草稿里改名成「左卡尺」，「判定」rule1Left=「卡尺.width」。删掉「左卡尺」后体检报的是「「卡尺」不在流程里」，setDeleted={左卡尺}，不匹配，同样不提示；角标和应用确认框里写的也是用户已经看不到的旧名「卡尺」。
FIX: 在删除命令入栈前用 effectiveFlow 按批算引用者（去掉同批持有者和已改绑的下游），并把 DefaultPlaceholder 也算进来。

## C12 [low 3/3] src/09界面/运行画面/PropertyPanel.cpp:312 「仍然写入」的待写状态只按工位名 / 节点名核对：关窗、取消回滚、换型后还在，点下去会把旧值写进新配方
rebuild() 只在工位名或节点名变了时才清掉 m_pendingForce 并收起按钮（312-315 行）。按钮处理（241-250 行）也只核对这两个名字。节点设置窗口 closeEvent、取消回滚（rollbackParams 调 refresh，节点相同）、abandonForNewSolution（换型，只调 close()）都不清面板状态；m_pHint 里那句红字也从不被 rebuild 清掉。反过来，编辑器里换选节点时，rebuild 收起了按钮，但提示条还挂着「确认无误可点「仍然写入」」，而且显示在另一个节点下面。
SCEN: 节点设置窗口打开「工位1/判定」，在「参与节点」里敲「卡尺9」后直接点顶栏「确定」。按钮抢焦点 → 失焦提交 → 闸拦下（不写入）→ 窗口立刻关闭，用户没看到拦截，以为已经保存。之后换型到另一份配方（流程同名），再打开「工位1/判定」：上次的红字和「仍然写入」原样还在，一点就把 useNodes=「卡尺9」热更新进新配方的产线。
FIX: showNode 真正换目标、setReadOnly、关窗 / abandonForNewSolution 时清掉待写状态、按钮和提示条；或给 PendingForce 加上方案代次 / 装载世代号来核对。

## C13 [low 2/3] src/09界面/节点设置/NodeSetupWindow.cpp:1934 节点设置窗口取消 / 降权回滚不通知编辑器：画布引用角标和面板常驻行一直停在回滚前
rollbackParams（1931-1940 行）用 setParam 把方案参数写回，只刷新自己的面板，不 emit paramCommitted。cancelClicked（289-299 行）和 revokeOnDowngrade 也都不发。这样 main.cpp:638 那条到 editor.onExternalParamCommitted 的连接不会触发，编辑器的 refreshNodeBadges 与面板的 refreshRefNote 都不会重算。提交说明声称角标在「外部提交」后都会刷新；回滚正是一次外部提交，却漏掉了。
SCEN: 编辑器开着工位1，节点设置窗口打开「判定」，把「参与节点」改成「卡尺9」并点「仍然写入」→ 编辑器画布上「判定」出现红角标。然后在设置窗口点「取消」→ 方案回滚到原来的正确值，但画布红角标和编辑器面板里「引用问题（运行中的方案）」那一行仍然写着「「卡尺9」不在流程里」，要等到下一次画布改动才会消失。
FIX: rollbackParams 回滚成功（nDone>0）后 emit paramCommitted(m_strStation, m_strNode, QString())。

## C14 [low 3/3] src/09界面/运行画面/PropertyPanel.cpp:778 常驻引用行 / 拦截提示每条问题占一行且没有条数上限，把面板的最小高度撑高（minimumSizeHint 只限了宽度）
refreshRefNote（778 行）和闸的提示（698 行）用「\n· 」把每条问题拼成单独一行。自动换行的 QLabel，其 minimumSizeHint 的高度等于最大宽度下的行数，所以每条问题都会抬高面板的最小高度。PropertyPanel::minimumSizeHint（286-290 行）只把宽度钳到 260，高度原样上交。这个面板运行画面（只读，也会调 rebuild→refreshRefNote）和编辑器都在用，嵌在等拉伸网格里。项目记忆里已记过「无边框全屏窗口被 minimumSizeHint 撑出屏幕」这一类问题。应用确认框限了 12 条，面板这里没有限制。
SCEN: PLC 写节点的分配表有 30 行，都指向「卡尺」。「卡尺」被删掉，或插件没装上（逐行报 TypeUnregistered）后，在运行画面或编辑器里选中这个 PLC 节点：常驻行 30+ 行，面板最小高度增加 500 多 px，再被网格行跨度放大，全屏主窗口可能被撑得比屏幕还高，底部控件被推出屏幕外。
FIX: 常驻行和拦截提示最多列 N 条，其余写「…另有 N 条」（与应用确认框一致），或改成省略的单行加 tooltip。

## C15 [medium 3/3] src/01视觉内核/RecipeManager.cpp:169 「另存为新配方」绕过「不覆盖更新版本」守卫，会把更新版本存的流程文件盖掉；而 saveSolutionFile 的拒绝提示恰好把用户引到这条路上
0185a79 的标题和提交说明都写着「更新版本的程序存的方案 / 流程 / 配方……不覆盖」，但守卫 fnRefuseNewer 只加在 saveSolutionFile 里（RecipeDoc.cpp:261-282）。RecipeManager::saveAsRecipe 会自己写流程文件：第 169 行的条件是 `!QFileInfo::exists(strFlowPath) || m_solution.isDirty()`，满足后在 175 行直接调 `flow.save(strFlowPath)`，而 Solution::save（Solution.cpp:73-91）不查盘上版本。所以只要方案是脏的，flows/<流程>.flow.json 不管是几版都会被本程序的格式整份覆盖。这也是全仓唯一绕过守卫的方案 / 流程写入口：配方改名和固化编号改的是原始 JSON，推参数和装载都经 RecipeDoc/Solution::fromJson 拒绝。更糟的是，saveSolutionFile 拒绝时的报错（RecipeDoc.cpp:265）写着「请升级程序，或另存为别的文件」，界面上唯一的「另存为」就是配方对话框的「另存为新配方」（RunWindow.cpp:696），也就是这条没守卫的路。
SCEN: 两台机共用网络盘上的 recipes/。A 机是旧程序，正跑配方「φ8」（流程 F），操作员在属性面板改过一个阈值，方案变脏。B 机装了新版 Quartz，改了流程 F 并存成 version=2。A 机点「保存」或关窗，saveSolutionFile 拒绝，并提示「请升级程序，或另存为别的文件」。操作员照提示在配方对话框里点「另存为新配方」→ saveAsRecipe：F 存在但方案脏，满足 169 行条件，175 行 flow.save 把 v2 的 F 覆盖成 v1。随后按「要现在就切到新配方吗」走 AlreadyForked 换型，装载成功、没有任何告警，主机还会把这份流程推给从机。B 机再打开 F，读到的是 v1，新版本的语义（条件跳过、逐实例声明等）已经丢了，也就是版本号本来要防的那种静默丢失。
FIX: 在 saveAsRecipe 写流程文件之前（169 行分支内）同样调 fileFormatVersionOf(strFlowPath) > kFileFormatVersion 就拒绝。更稳的做法是把「覆盖前查版本」收进 Solution::save / RecipeDoc::save 本身，所有写方案的出口一次覆盖到；同时把 saveSolutionFile 的提示改成不会把人引到另一条会覆盖的路径上。

## C16 [low 2/3] src/09界面/编辑器/FlowEditController.cpp:1135 设计修订要求其它应用路径「问题写提示与日志」，实现里这几条路径不体检、不留痕
设计稿修订节（design_refcheck.md:112）写的是：应用前确认只放在 onApplyClicked，「其它调用方（askDraft / requestClose / 换型 / 节点设置窗口）照常应用，问题写提示与日志」。实际上 applyTopology（1135 行起）没有调 checkNodeRefs / refIssueLogLines。以下几个调用方也都没有：askDraft 换工位（674 / 885 / 908 行）、节点设置窗口的一键应用 applyDraftForStation（1125 行）、关窗 requestClose（1584 行）。全仓「引用体检」日志只在三处：main.cpp:364-367（启动）、main.cpp:567-570（从机收推送）、main.cpp:1138-1143（换型成功）。所以经这几条路径把新增的引用错误热更新到在跑的产线时，既没有确认框（按设计），也没有日志留痕（与设计不符）。事后翻日志找不到「哪次应用引入了悬空引用」。关窗之后画布角标也看不到了。
SCEN: 调机态在画布上删掉节点「卡尺」，判定的 rule1Left 还写着「卡尺.distance」。不点「应用到运行」，直接在节点设置窗口点「替我应用草稿」（applyDraftForStation），或者关编辑器时在三选一里选「应用」（requestClose）。草稿经 replaceFlow 立即生效，判定每件都 NG；quartz.log 里没有任何「引用体检」行。下次启动或换型才会第一次记下这条问题，而那时已经分不清是哪次应用引入的。
FIX: 在 applyTopology 里 replaceFlow 成功之后，对新旧流程体检结果求差集，把新增的 Error 用 QZ_LOGW("引用体检", …) 记下，并写进工具条提示。onApplyClicked 已经确认过的也照样留痕，保持与设计修订一致。
