# Q2 调研：MERLIC 26.03 手册里的工具流程、工作区、触发器、群组、训练与保护

> 只读子代理 10-11 调研原文（分支 worktree-q2-align-bface，基于 main 50e0ad3）。行号会随代码变，用前核对。

I找到了手册材料，是 26.03.0 中文 HTML 帮助，不是 PDF。另外我没有往 `merlic_frames\` 抽新帧：我的系统规则禁止创建任何文件（包括临时文件），这一条优先于任务里的许可。视频只用 cv2 在内存里读，用到的帧是 10-10 已经抽好的。

## 材料位置
- 手册：`C:\Users\XL\AppData\Local\Temp\claude\E--DevelopmentTools-Quartz\81581cc8-d674-440a-8b46-17fd2e546481\scratchpad\merlic_doc\help\manual\zh-cn\Content\`（下称 `C\`）。图片在 `I\`=`C\Resources\Images\`，视频在 `V\`=`C\Resources\Multimedia\zh_CN\`。共 748 png、664 html、14 mp4。
- 原包是 `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`，本机安装版已经卸载。
- 已抽好的帧（每段 5%/50%/95%）：`C:\Users\XL\AppData\Local\Temp\claude\E--DevelopmentTools-Quartz\81581cc8-d674-440a-8b46-17fd2e546481\scratchpad\frames\`（下称 `F\`）。

## 文件清单（共 60 个，png 省略扩展名）
- **流程 / 库**
  - `I\Creator\Creator_overview\`：gui_with_numbers、tool_flow_ui、toolflow_toolbar
  - `I\Creator\zh_CN\Creator_overview\`：tool_flow_panel、tool_library、tool_library_search、skipped_tool_in_tool_flow、skipped_tool_in_tool_workspace
  - `I\Creator\zh_CN\Merlic_concepts\`：example_data_and_trigger_connection、tool_types_in_tool_flow_selected、condition_tool_visualization、tool_state_warning
  - `I\Creator\Merlic_concepts\`：connection_states、tool_with_mvapp_parameter_and_result
  - `I\Creator\zh_CN\Building_mvapps\`：tool_position_add_tool、tool_position_add_tool_down、tool_position_add_tool_right、insert_tool_menu、rename_in_toolflow
  - 另有 `I\Creator\zh_CN\Parallel_processing\tool_flow_check_pen_parts`、`I\Tools\zh_CN\System\measure_tool_execution_time_trigger`
- **工作区 / 触发器**
  - `I\Creator\Creator_overview\`：workspace_connections、workspace_data_connectors、workspace_trigger_connectors
  - `I\Creator\zh_CN\Building_mvapps\`：connections_in_workspace、connect_tools_context_menu、disconnect_tools_context_menu
  - `I\Creator\zh_CN\Merlic_concepts\`：input_trigger_connector、output_trigger_connector、branch_trigger_connector
  - 另有 `I\Tools\zh_CN\processing_time_status_bar`
- **群组 / 训练**
  - `I\Creator\zh_CN\Building_mvapps\`：group_tools_menu、group_in_mvapp、group_in_mvapp_renamed、ungroup_tools_menu、show_group_parameter_name、training_mode
  - 另有 `I\Creator\Merlic_concepts\groups_in_workspace`、`I\Creator\zh_CN\Merlic_concepts\group_in_tool_flow`
- **视频与帧**
  - `V\Creator\`：connect_result_to_parameter（17.3 s）、delete_connection_drag_drop（9.7 s）、move_tool_between_tools（7.4 s）、move_tool_to_empty_space（12.1 s）、search_tool_flow（25.7 s）
  - `F\`：connect_result_to_parameter_50、_95，move_tool_between_tools_50、_95，search_tool_flow_50
- **正文页（.html）**
  - `C\Creator\User_interface_creator\`：tool_flow、tool_workspace
  - `C\Creator\Building_mvapps\`：adding_deleting_tools、moving_tools、working_with_connections、grouping_tools、protecting_mvapps、Configuring_tools\working_with_training_mode
  - `C\Creator\Merlic_concepts\`：Connectors\trigger_connectors、Connections\connection_types
  - `C\Tool_reference\Evaluation\branch_on_condition`

## 1. 工具流程面板
- **整体布局**：左栏上半是工具流程，页签依次为「工具流程｜MVApp 参数和结果｜图像源配置」；下半是工具库；右边是工作区；最下面是状态栏（gui_with_numbers）。
- **工具框**：灰底圆角矩形。
  - 没改名时只有一行：类别图标＋工具类型。同类型的第二个会加编号，如「获取执行信息 1」。
  - 改名后变两行：左上角压着边框有个小标签（图标＋类型），框里写实例名（example_data_and_trigger_connection、search_tool_flow_50）。
  - 在流程里改名：按 F2 或右键「重命名」，直接在框内编辑（rename_in_toolflow）。
  - 条件分支画成左右带尖角的六边形；群组画成三层叠放的框。
- **工具状态**：焦点工具是浅蓝底蓝边，其余被选工具是白底蓝边。信息、警告、错误图标在框的右下角。表达式出错时整个框变红。设了 MVApp 参数或结果的工具，右上角有个圆形图标。
- **排布规则**：工具放在网格（行×列）里，位置由用户决定，不是全自动分层。
  - 拖到两个相邻工具之间：插入新行或新列，用蓝色虚线加三角标出插入位置。
  - 删除工具后，空行和空列会自动去掉。
  - 拖到空位：系统自动建连接，尽量保留原有连接，并按「自上而下」原则调整位置。
  - 拖动时预览颜色：蓝色表示所有连接都能保留，橙色表示会丢连接（moving_tools；move_tool_between_tools_95 帧里插入了新列，右边的工具整体右移）。
  - 横向位置不影响执行顺序。结果只能连到下面行的工具，同行和上面的都不行。
- **连线**：系统画直角折线，与工作区里的弧线不同。
  - 走法：从源框底边出，在行与行之间横走，再从目标框顶边竖直进入，箭头朝下。
  - 跨好几行的线会绕到列外侧（左边或右边）竖走，再折回来。
  - 同一个目标有多条入线时，顶边上并排好几个箭头，各条线的横段错开高度（tool_flow_check_pen_parts、search_tool_flow_50）。
- **选中时**：选中工具的所有入线和出线变蓝，其余是黑色。结构错误标红，且只标第一个（connection_states）。
- **触发器连接**：画虚线，从源框底边的小圆点出发。条件分支有两个点：实心是「条件」，空心是「默认」。
- **并行**：和前面工具既没有数据连接、也没有触发连接的工具自动并行。同一来源分出的支路并排在一行。要同步，就汇到同一个下游工具，或者加触发器。
- **本次没执行的工具**：在设定里勾「突出显示未执行的工具」后，这些框显示斜线阴影、文字发灰。工作区里对应的卡片和连线也变灰。
- **搜索和缩放**：右上角放大镜展开后是 ↑、↓、输入框、「2/3」计数和 ×。右下角缩放条从左到右是：^（缩略图）、滑块、100%、1:1、导出图片。Ctrl＋滚轮也能缩放，缩放级别重启后保留。

## 2. 工具库
- **分类树**：一级类别是 采集、标定、对齐、预处理、处理、后处理、评估、文件访问权限、系统、概念工具、旧版。预处理和处理下面还有二级类别，每级都有图标和展开箭头（tool_library）。
- **搜索**：结果按类别路径列出，类别名匹配也算；点 ⊗ 清除。
- **把工具加进流程**有五种方式（手册里没有「先点工具、再点位置」这种做法）：
  1. 双击：插到当前选中工具的下方。
  2. 拖进流程：虚线框标出落点。
  3. 选中后按 Enter 或空格：插到焦点工具下方，没有焦点时插到最底部。
  4. 在流程里右键「插入工具 ▸ 类别 ▸ 工具」：插在点右键的位置。
  5. 复制粘贴。
- 新加的工具自动选中，它的图像参数自动连到上一个工具的图像结果（粘贴的不会自动连）。

## 3. 工具工作区
- **面板**：深蓝边框（connections_in_workspace）。
  - 左缘是竖排的蓝色名称页签，写工具类型＋实例名。
  - 左侧有一列竖工具栏：缩放按钮和 5 种 ROI。
  - 中间是图形窗口，右边是快速信息，用 ›/‹ 展开或折叠（对所有工具一起生效）。
  - 右上角的 × 是删除工具。
- **连接器（页签）的位置**：
  - 左上：工具参数；右上：训练参数和输入触发器。
  - 左下：结果和分支触发器；右下：训练结果和输出触发器。
  - 每组末尾有「+」，用来加「其他参数 / 其他结果」。
  - 参数名写在页签下面，结果名写在页签上面。数值参数是「↳ ‹0.5›」这样的步进器，结果是「↙ 值」。
  - 注意：data_connectors.html 写的是「位于右上角」，和截图、tool_workspace.html 都不符，应以截图为准。
- **前后工具卡片**：
  - 上方是前序卡片：上半蓝底（实例名＋类型），下半白底（连过来的结果名）。
  - 下方是后续卡片：上下颠倒，上半白底写参数名，下半蓝底写工具。
  - 卡片和页签之间用蓝色弧形粗线相连，页签那头有个 ▼ 手柄。双击卡片就切到那个工具。
- **放置区**：底部灰色虚线框，写着「放在此处以创建连接」。把 ▼ 手柄拖进去，再选目标工具和连接器。
  - 视频约 1.9–6.4 s 和 9.9–15.2 s 拖动时，整个放置区变蓝；约 5 s 时里面出现一个浅色列表。这是按像素推断的，文字没看清；要确认可以抽 3 s、5 s、12–14 s 的帧。
- **「连接至…」**：右键结果页签，是「连接至 ▸ 工具 ▸ 连接器」三级菜单；参数页签上对应的是「连接自」。
  - 候选只有后续工具（按规则就是下面行的），且只列语义类型和取值范围兼容的连接器。
  - 条件分支和评估表达式多一项「< 添加连接 >」，会按结果自动新建参数。
- **断开连接**：把连线拖到变透明再松手；或右键「断开连接」；或点中箭头按 Del。
- **状态栏**：右下角显示「工具名：0.76 毫秒」，即最近一次执行的处理时间；群组不显示。

## 4. 触发器连接器
- **三种连接器**：
  - 输入「触发器」：在右上，默认没有，点「+」添加，可加任意多个；每个都收到触发后工具才执行。
  - 输出「默认触发器」：在右下，每次执行都发。
  - 「条件 / 默认」分支：只有条件分支工具有，在左下。
- **条件分支**：面板里是条件输入框，没有图像。激活的分支显示绿色勾，未激活的是灰色闪电。条件为假、没写条件或工具报错时，由「默认」发触发。
- **配置**：做法和数据连接一样，拖到放置区或用「连接至」，选目标工具的输入触发器。另一条并行流程里的前序工具也可以触发本工具。手册给的用途是排顺序、同步、控制开始时机（connection_types）。
- **显示**：流程里是虚线；工作区里，上方卡片写源工具和分支名（如「条件分支 / 默认」），连到右上的「触发器」页签。

## 5. 群组
- **建组和拆组**：选中几个工具后，右键「组合」或按 Ctrl+G。群组放在选区第一行最左边那个工具的位置，默认叫「组合」，改名后也是两行显示。拆组用右键「取消组合」或 Ctrl+U。
- **没有展开 / 折叠**：流程里一律画成叠放框，要看里面只能取消组合。建好以后不能再往里加工具。
- **建不了组的情况**：群组套群组、组合会丢连接、Frontend 里连了多个 easyTouch 或训练小组件。
- **在工作区里**：群组只露出连到组外的、已设为 MVApp 参数或结果的、在 Frontend 里连过的参数和结果。名字写成「工具名.参数名」。没有「+」按钮。

## 6. 训练模式与 MVApp 保护
- **训练**：面板左侧的训练区分「处理」「训练」两段，点哪段就切到哪个模式。
  - 按「+」或 F3 把当前图像加成训练图，每张带编号，最新一张标蓝。
  - 当前图已在训练集里时显示「插入」，重复添加时显示「副本属于 n」。
  - 有的工具要点「应用训练数据」才训练，训练完自动回到处理模式。
  - 训练参数在右上，训练结果在右下。前面工具传进来的 ROI 只在处理模式下能用。
- **保护**：编辑 →「保护 MVApp」（只在没保护时显示），设密码。
  - 之后加载必须输密码，否则不加载；标题栏显示「（已保护）」；.mvapp 里的文件也无法再访问。
  - 编辑菜单里还有「更改密码」「移除保护」。
  - 手册没有这些对话框的截图，原文也没用「加密」这个词。

## 7. Designer / Frontend 与 RTE（只列文件名）
- **Designer**：
  - `I\Designer\Designer_user_interface\designer_ui`
  - `I\Designer\zh_CN\` 下：workspace、widget_library、properties_panel、view_bar_ui
  - `Designing_frontends\` 24 张，`User_management\` 20 张
  - `I\Designer\zh_CN\Widget_reference\training_example`
  - 视频 `V\Designer\` 4 个
- **Frontend**：`I\Frontend\user_interface_frontend`；`I\Frontend\zh_CN\` 下：add_write_access、frontend_user_login。
- **RTE**：
  - 状态机：`I\RTE\merlic_states.svg`
  - 写入权限：`I\RTE\zh_CN\Frontend\` 下 acquire_write_access、release_write_access、release_write_access_menu；另有 `I\Frontend\zh_CN\write_access_concept.svg`、`I\Whats_new\zh_CN\write_access`
  - RTE Setup：`I\RTE_Setup\zh_CN\` 下 recipes_tab_unavailable_rte_running、session_expired_by_another_user
