# ui-platform-02 平台参数对话框（XYD / UVW / YD+X / 布局预览，第 2 部分）

> 范围：`VisionASM10/` 下 17 个文件，全部逐行读完。
> `DlgSysPlatformOptionParam.cpp`（3746 行）**不在 VisionASM.vcxproj 中、头文件也没人 include**，是死代码；现役的“平台选项”界面是 `DlgPlatformOptionParamEx` + `DlgPlatformOption_*.cpp`（其他分片）。这里仍完整列出它，因为它把 `CPlatformOptionInfo` 的大部分字段和校验规则写得很集中，可作字段字典参考。
> 行号格式 `文件:行`，文件名省略 `VisionASM10/`。

## 覆盖清单

行号无前缀者指该节 .cpp；`.h:` 指同名头文件。函数名列省略类名（类名见小节标题）。

### DlgSysPlatformParam.h / .cpp — CDlgSysPlatformParam（抽象基类）
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformParam（声明，.h） | .h:15-82 | 抽象基类：三份 Info 副本+软键盘/权限开关；纯虚 InitDlgItem/UpdateDlgData/SetPlatformInfo/UpdateDialogLanguage |
| EnableSysKeyboard / SetSysInfoStringsRef（.h 内联） | .h:63-64 | 开关软键盘 / 注入语言串 |
| CDlgSysPlatformParam(CWnd*) | 19-34 | 默认构造，全部成员初始化 |
| CDlgSysPlatformParam(UINT,CWnd*) | 36-47 | 子类实际所用构造；漏初始化 m_bKillFocusEnabled/m_pVisionASM/m_pParent |
| BEGIN_MESSAGE_MAP | 58-61 | 空 |
| ~CDlgSysPlatformParam | 132-149 | 释放三份副本 |
| ::DoDataExchange | 49-55 | 控件↔成员 DDX 绑定 |
| ::GetPlatformInfo | 63-66 | 返回平台信息副本指针 |
| ::SetVisionASMRef | 68-71 | 注入 vcBaseVisionAlign 指针 |
| ::GetCamPlatformInfo | 73-76 | 返回相机平台副本 |
| ::SetCamPlatformInfo | 78-90 | 深拷贝相机平台信息 |
| ::SetCamPlatformInfoEnable | 92-95 | 置“启用相机平台区”标志（中间平台传 FALSE） |
| ::GetCamPlatformInfoEnable | 97-100 | 读该标志 |
| ::SetFitPlatformInfoEnable | 102-105 | 置“启用贴合轴区”标志 |
| ::GetFitPlatformInfoEnable | 107-110 | 读该标志 |
| ::GetFitPlatformInfo | 113-116 | 返回贴合平台副本 |
| ::SetFitPlatformInfo | 118-130 | 深拷贝贴合平台信息 |
| ::SetParentWnd | 151-156 | 记录父窗口（软键盘回焦） |
| ::IsStringNumerical | 158-180 | 数字串粗校验（§6） |

### DlgSysPlatformXYDParam.h / .cpp — CDlgSysPlatformXYDParam
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformXYDParam（声明，.h） | .h:15-116 | 17 个下拉、10 个位置单选、旋转长度框、日志用旧值串、4 个权限标志 |
| CDlgSysPlatformXYDParam（构造） | 19-32 | 权限显示/启用标志置 true |
| BEGIN_MESSAGE_MAP | 123-153 | 单选只映射 CAMERA0..7 |
| ::UpdateDialogLanguage | 34-94 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::DoDataExchange | 96-120 | 控件↔成员 DDX 绑定 |
| ::OnInitDialog | 158-224 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::InitDlgItem | 226-368 | 填 17 个下拉；相机区/贴合区显隐；PostMessage 回焦父窗 |
| ::UpdateDlgData | 370-775 | 双向；FALSE 时按相机平台类型/权限/贴合开关显隐（§3） |
| ::SetPlatformInfo | 777-799 | 接受 XYD/XDPY/XDPY1/XYPD/XY/X/Y，一律按 CPlatformXYDInfo 拷贝 |
| ::OnCameraChange | 802-867 | 切位置号，刷新该位置的相机方向下拉 |
| ::OnSelchangeComboCamXCoordType | 869-898 | 相机轴 X（3 态）选中即写 m_pCamPlatformInfo |
| ::OnSelchangeComboCamYCoordType | 900-928 | 相机轴 Y（3 态）选中即写；日志标签误写成 X |
| ::OnSelchangeComboCamXCoordType2 | 930-949 | 相机所在平台轴 X（3 态）选中即写 |
| ::OnSelchangeComboCamYCoordType2 | 951-969 | 相机所在平台轴 Y（3 态）选中即写 |
| ::OnSetfocusEditRotationLength | 970-994 | 软键盘输入连接点坐标（RotationLength） |
| ::OnKillfocusEditRotationLength | 996-1013 | 校验并规整 %.3f，非法回退原值（RotationLength） |
| ::PreTranslateMessage | 1015-1023 | 吞掉 Alt+F4 / Esc / Enter |
| ::OnCbnSelchangeComboDriveType | 1026-1043 | 记日志；直线驱动才启用长度框与直线类型框 |
| ::OnCbnSelchangeComboXCoordType | 1046-1059 | 仅记日志 |
| ::OnCbnSelchangeComboYCoordType | 1062-1075 | 仅记日志 |
| ::OnCbnSelchangeComboRDirection | 1078-1091 | 仅记日志 |
| ::OnCbnSelchangeComboDriveLineType | 1094-1107 | 仅记日志 |
| ::SetGroupBoxStatus | 1109-1146 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 1148-1177 | 按权限树刷新分组显隐/启禁 |
| ::OnCbnSelchangeComboObjectFitXCoordType | 1180-1210 | 对象贴合轴1 X，选中即写 m_pFitPlatformInfo |
| ::OnCbnSelchangeComboObjectFitYCoordType | 1212-1241 | 对象贴合轴1 Y，选中即写 |
| ::OnCbnSelchangeComboObjectFitXCoordType2 | 1243-1272 | 对象贴合轴2 X，选中即写 |
| ::OnCbnSelchangeComboObjectFitYCoordType2 | 1274-1303 | 对象贴合轴2 Y，选中即写 |
| ::OnCbnSelchangeComboTargetFitXCoordType | 1305-1334 | 目标贴合轴1 X，选中即写 |
| ::OnCbnSelchangeComboTargetFitYCoordType | 1336-1365 | 目标贴合轴1 Y，选中即写 |
| ::OnCbnSelchangeComboTargetFitXCoordType2 | 1367-1396 | 目标贴合轴2 X，选中即写 |
| ::OnCbnSelchangeComboTargetFitYCoordType2 | 1398-1427 | 目标贴合轴2 Y，选中即写 |

### DlgSysPlatformX1X2Y1Y2Param.h / .cpp — CDlgSysPlatformX1X2Y1Y2Param
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformX1X2Y1Y2Param（声明，.h） | .h:7-92 | 4 轴 UVW 面板 |
| IMPLEMENT_DYNAMIC | 14 | 基类误写 CDialog |
| CDlgSysPlatformX1X2Y1Y2Param / ~CDlgSysPlatformX1X2Y1Y2Param | 16-36 | 构造/析构 |
| BEGIN_MESSAGE_MAP | 64-103 | 单选 CAMERA0..9 全映射；无 PreTranslateMessage |
| ::DoDataExchange | 38-61 | 控件↔成员 DDX 绑定 |
| ::SetGroupBoxStatus | 108-145 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 147-170 | 按权限树刷新分组显隐/启禁 |
| ::InitDlgItem | 172-235 | 填下拉项、按开关显隐控件、权限刷新 |
| ::UpdateDlgData | 237-385 | 双向；Y/Y1/Y2 映射反向（§2），坐标 %.3f |
| ::SetPlatformInfo | 387-406 | 校验平台类型后深拷贝 |
| ::UpdateDialogLanguage | 408-411 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::OnInitDialog | 414-426 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::OnCbnSelchangeComboUvwSliderType | 428-431 | 记日志（X1X2Y1Y2 为空函数；XY1Y2 标签误为“命令”） |
| ::OnCbnSelchangeComboX1DriveDirection | 433-436 | 记日志（X1X2Y1Y2 为空函数） |
| ::OnCbnSelchangeComboX2DriveDirection | 439-442 | 记日志（X1X2Y1Y2 为空函数） |
| ::OnCbnSelchangeComboY1DriveDirection | 445-448 | 记日志（X1X2Y1Y2 为空；XY1Y2 标签误为 X1） |
| ::OnCbnSelchangeComboY2DriveDirection | 450-453 | 记日志（X1X2Y1Y2 为空；XY1Y2 标签误为 X1） |
| ::OnCameraChange | 456-462 | 切位置号刷新相机方向（X1X2Y/XY1Y2 日志数组仅 6 元） |
| ::OnCbnSelchangeComboCamXCoordType | 464-472 | 相机 X（2 态）选中即写 |
| ::OnCbnSelchangeComboCamYCoordType | 475-483 | 相机 Y（2 态）选中即写 |
| ::OnSetfocusEditX1CoordX | 485-509 | 软键盘输入连接点坐标（X1CoordX） |
| ::OnSetfocusEditX1CoordY | 511-535 | 软键盘输入连接点坐标（X1CoordY） |
| ::OnSetfocusEditX2CoordX | 537-561 | 软键盘输入连接点坐标（X2CoordX） |
| ::OnSetfocusEditX2CoordY | 563-587 | 软键盘输入连接点坐标（X2CoordY） |
| ::OnSetfocusEditY1CoordX | 589-613 | 软键盘输入连接点坐标（Y1CoordX） |
| ::OnSetfocusEditY1CoordY | 615-639 | 软键盘输入连接点坐标（Y1CoordY） |
| ::OnSetfocusEditY2CoordX | 641-666 | 软键盘输入连接点坐标（Y2CoordX） |
| ::OnSetfocusEditY2CoordY | 668-693 | 软键盘输入连接点坐标（Y2CoordY） |
| ::OnKillfocusEditX1CoordX | 695-713 | 校验并规整 %.3f，非法回退原值（X1CoordX） |
| ::OnKillfocusEditX1CoordY | 715-733 | 校验并规整 %.3f，非法回退原值（X1CoordY） |
| ::OnKillfocusEditX2CoordX | 735-753 | 校验并规整 %.3f，非法回退原值（X2CoordX） |
| ::OnKillfocusEditX2CoordY | 755-773 | 校验并规整 %.3f，非法回退原值（X2CoordY） |
| ::OnKillfocusEditY1CoordX | 775-793 | 校验并规整 %.3f，非法回退原值（Y1CoordX） |
| ::OnKillfocusEditY1CoordY | 795-813 | 校验并规整 %.3f，非法回退原值（Y1CoordY） |
| ::OnKillfocusEditY2CoordX | 815-833 | 校验并规整 %.3f，非法回退原值（Y2CoordX） |
| ::OnKillfocusEditY2CoordY | 835-853 | 校验并规整 %.3f，非法回退原值（Y2CoordY） |

### DlgSysPlatformX1X2YParam.h / .cpp — CDlgSysPlatformX1X2YParam
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformX1X2YParam（声明，.h） | .h:14-96 |  |
| CDlgSysPlatformX1X2YParam（构造） | 19-33 |  |
| BEGIN_MESSAGE_MAP | 61-95 | 单选只映射 0..5 |
| ::UpdateDialogLanguage | 35-38 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::DoDataExchange | 40-58 | 控件↔成员 DDX 绑定 |
| ::OnInitDialog | 100-134 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::InitDlgItem | 136-197 | 填下拉项、按开关显隐控件、权限刷新 |
| ::UpdateDlgData | 199-338 | 双向；Y/Y1/Y2 映射反向（§2），坐标 %.3f |
| ::SetPlatformInfo | 340-356 | 校验平台类型后深拷贝 |
| ::OnCameraChange | 359-372 | 切位置号刷新相机方向（X1X2Y/XY1Y2 日志数组仅 6 元） |
| ::OnSelchangeComboCamXCoordType | 374-390 | 相机 X（2 态）选中即写 |
| ::OnSelchangeComboCamYCoordType | 392-407 | 相机 Y（2 态）选中即写；日志打印 X 旧值 |
| ::OnSetfocusEditX1CoordX | 409-433 | 软键盘输入连接点坐标（X1CoordX） |
| ::OnSetfocusEditX1CoordY | 435-459 | 软键盘输入连接点坐标（X1CoordY） |
| ::OnSetfocusEditX2CoordX | 461-485 | 软键盘输入连接点坐标（X2CoordX） |
| ::OnSetfocusEditX2CoordY | 487-511 | 软键盘输入连接点坐标（X2CoordY） |
| ::OnSetfocusEditYCoordX | 513-537 | 软键盘输入连接点坐标（YCoordX） |
| ::OnSetfocusEditYCoordY | 539-563 | 软键盘输入连接点坐标（YCoordY） |
| ::OnKillfocusEditX1CoordX | 565-583 | 校验并规整 %.3f，非法回退原值（X1CoordX） |
| ::OnKillfocusEditX1CoordY | 585-603 | 校验并规整 %.3f，非法回退原值（X1CoordY） |
| ::OnKillfocusEditX2CoordX | 605-623 | 校验并规整 %.3f，非法回退原值（X2CoordX） |
| ::OnKillfocusEditX2CoordY | 625-643 | 校验并规整 %.3f，非法回退原值（X2CoordY） |
| ::OnKillfocusEditYCoordX | 645-663 | 校验并规整 %.3f，非法回退原值（YCoordX） |
| ::OnKillfocusEditYCoordY | 665-683 | 校验并规整 %.3f，非法回退原值（YCoordY） |
| ::PreTranslateMessage | 685-693 | 吞掉 Alt+F4 / Esc / Enter |
| ::OnCbnSelchangeComboUvwSliderType | 696-709 | 记日志（X1X2Y1Y2 为空函数；XY1Y2 标签误为“命令”） |
| ::OnCbnSelchangeComboX1DriveDirection | 712-725 | 记日志（X1X2Y1Y2 为空函数） |
| ::OnCbnSelchangeComboX2DriveDirection | 728-741 | 记日志（X1X2Y1Y2 为空函数） |
| ::OnCbnSelchangeComboYDriveDirection | 744-757 | 记日志 |
| ::SetGroupBoxStatus | 759-796 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 798-821 | 按权限树刷新分组显隐/启禁 |

### DlgSysPlatformXY1Y2Param.h / .cpp — CDlgSysPlatformXY1Y2Param
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformXY1Y2Param（声明，.h） | .h:14-93 |  |
| CDlgSysPlatformXY1Y2Param（构造） | 19-33 |  |
| BEGIN_MESSAGE_MAP | 119-146 | 单选只映射 0..5 |
| ::UpdateDialogLanguage | 35-96 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::DoDataExchange | 98-116 | 控件↔成员 DDX 绑定 |
| ::OnInitDialog | 151-168 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::InitDlgItem | 170-232 | 填下拉项、按开关显隐控件、权限刷新 |
| ::UpdateDlgData | 234-373 | 双向；Y/Y1/Y2 映射反向（§2），坐标 %.3f |
| ::SetPlatformInfo | 375-391 | 校验平台类型后深拷贝 |
| ::OnCameraChange | 394-409 | 切位置号刷新相机方向（X1X2Y/XY1Y2 日志数组仅 6 元） |
| ::OnSelchangeComboCamXCoordType | 411-426 | 相机 X（2 态）选中即写 |
| ::OnSelchangeComboCamYCoordType | 428-444 | 相机 Y（2 态）选中即写；日志打印 X 旧值 |
| ::OnSetfocusEditXCoordX | 446-470 | 软键盘输入连接点坐标（XCoordX） |
| ::OnSetfocusEditXCoordY | 472-496 | 软键盘输入连接点坐标（XCoordY） |
| ::OnSetfocusEditY1CoordX | 498-522 | 软键盘输入连接点坐标（Y1CoordX） |
| ::OnSetfocusEditY1CoordY | 524-548 | 软键盘输入连接点坐标（Y1CoordY） |
| ::OnSetfocusEditY2CoordX | 550-574 | 软键盘输入连接点坐标（Y2CoordX） |
| ::OnSetfocusEditY2CoordY | 576-600 | 软键盘输入连接点坐标（Y2CoordY） |
| ::OnKillfocusEditXCoordX | 603-621 | 校验并规整 %.3f，非法回退原值（XCoordX） |
| ::OnKillfocusEditXCoordY | 623-641 | 校验并规整 %.3f，非法回退原值（XCoordY） |
| ::OnKillfocusEditY1CoordX | 643-661 | 校验并规整 %.3f，非法回退原值（Y1CoordX） |
| ::OnKillfocusEditY1CoordY | 663-681 | 校验并规整 %.3f，非法回退原值（Y1CoordY） |
| ::OnKillfocusEditY2CoordX | 683-701 | 校验并规整 %.3f，非法回退原值（Y2CoordX） |
| ::OnKillfocusEditY2CoordY | 703-721 | 校验并规整 %.3f，非法回退原值（Y2CoordY） |
| ::PreTranslateMessage | 723-731 | 吞掉 Alt+F4 / Esc / Enter |
| ::OnCbnSelchangeComboUvwSliderType | 734-747 | 记日志（X1X2Y1Y2 为空函数；XY1Y2 标签误为“命令”） |
| ::OnCbnSelchangeComboXDriveDirection | 750-763 | 记日志（标签误为 X1） |
| ::OnCbnSelchangeComboY1DriveDirection | 766-779 | 记日志（X1X2Y1Y2 为空；XY1Y2 标签误为 X1） |
| ::OnCbnSelchangeComboY2DriveDirection | 782-795 | 记日志（X1X2Y1Y2 为空；XY1Y2 标签误为 X1） |
| ::SetGroupBoxStatus | 798-835 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 837-860 | 按权限树刷新分组显隐/启禁 |

### DlgSysPlatformYDPX1X2Param.h / .cpp — CDlgSysPlatformYDPX1X2Param
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformYDPX1X2Param（声明，.h） | .h:14-72 |  |
| CDlgSysPlatformYDPX1X2Param（构造） | 19-27 |  |
| BEGIN_MESSAGE_MAP | 178-188 |  |
| ::UpdateDialogLanguage | 29-89 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::InitDlgItem | 91-114 | 填下拉项、按开关显隐控件、权限刷新 |
| ::UpdateDlgData | 116-144 | 双向：X1/X2/Y/θ/驱动/长度（%.3f） |
| ::SetPlatformInfo | 146-162 | 校验平台类型后深拷贝 |
| ::DoDataExchange | 164-175 | 控件↔成员 DDX 绑定 |
| ::OnInitDialog | 193-223 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::OnSetfocusEditRotationLength | 225-249 | 软键盘输入连接点坐标（RotationLength） |
| ::OnKillfocusEditRotationLength | 251-268 | 校验并规整 %.3f，非法回退原值（RotationLength） |
| ::PreTranslateMessage | 270-278 | 吞掉 Alt+F4 / Esc / Enter |
| ::OnCbnSelchangeComboCh0xCoordType | 281-294 | X1 方向，仅记日志 |
| ::OnCbnSelchangeComboCh1xCoordType | 297-310 | X2 方向，仅记日志 |
| ::OnCbnSelchangeComboYCoordType | 313-326 | Y 方向，仅记日志 |
| ::OnCbnSelchangeComboRDirection | 329-342 | θ 方向，仅记日志 |
| ::OnCbnSelchangeComboDriveType | 345-358 | 驱动方式，仅记日志 |
| ::SetGroupBoxStatus | 361-398 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 400-422 | 按权限树刷新分组显隐/启禁 |

### DlgSysPlatformYX1X2PDParam.h / .cpp — CDlgSysPlatformYX1X2PDParam
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysPlatformYX1X2PDParam（声明，.h） | .h:14-73 | 声明了 OnEnChangeEditRotationLength（.h:69）但无定义 |
| CDlgSysPlatformYX1X2PDParam（构造） | 19-27 |  |
| BEGIN_MESSAGE_MAP | 179-189 |  |
| ::InitDlgItem | 30-53 | 填下拉项、按开关显隐控件、权限刷新 |
| ::UpdateDlgData | 55-83 | 双向：X1/X2/Y/θ/驱动/长度（%.3f） |
| ::SetPlatformInfo | 85-101 | 校验平台类型后深拷贝 |
| ::UpdateDialogLanguage | 103-163 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::DoDataExchange | 165-176 | 控件↔成员 DDX 绑定 |
| ::OnInitDialog | 194-224 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::OnSetfocusEditRotationLength | 226-250 | 软键盘输入连接点坐标（RotationLength） |
| ::OnKillfocusEditRotationLength | 252-269 | 校验并规整 %.3f，非法回退原值（RotationLength） |
| ::PreTranslateMessage | 271-279 | 吞掉 Alt+F4 / Esc / Enter |
| ::OnCbnSelchangeComboCh0xCoordType | 281-294 | X1 方向，仅记日志 |
| ::OnCbnSelchangeComboCh1xCoordType | 297-310 | X2 方向，仅记日志 |
| ::OnCbnSelchangeComboYCoordType | 313-326 | Y 方向，仅记日志 |
| ::OnCbnSelchangeComboRDirection | 329-342 | θ 方向，仅记日志 |
| ::OnCbnSelchangeComboDriveType | 345-358 | 驱动方式，仅记日志 |
| ::SetGroupBoxStatus | 361-398 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::UpdateDlgByAuthorize | 400-422 | 按权限树刷新分组显隐/启禁 |

### DlgViewPosLayoutMode.h / .cpp — CDlgViewPosLayoutMode
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| #define VIEW_LAYOUT_TYPE_NUM 8（.h） | .h:6 | 布局类型数 |
| class CDlgViewPosLayoutMode（声明，.h） | .h:8-67 | SetSysInfoStringsRef 内联 .h:65 |
| IMPLEMENT_DYNAMIC / CDlgViewPosLayoutMode / ~CDlgViewPosLayoutMode | 12-28 | 构造：单格 40×40；析构 FreeResource |
| BEGIN_MESSAGE_MAP | 36-40 | OK/Cancel/WM_SIZE |
| ::DoDataExchange | 30-33 | 控件↔成员 DDX 绑定 |
| ::OnBnClickedOk | 46-50 | CDialogEx::OnOK |
| ::OnBnClickedCancel | 53-57 | CDialogEx::OnCancel |
| ::OnInitDialog | 60-69 | 隐藏全部格子后 InitLayout |
| ::PreTranslateMessage | 72-88 | 吞 Esc / Enter |
| ::SetLayoutType | 92-95 | 设置布局类型号 0..7 |
| ::SetPosNum | 98-101 | 设置位置数 |
| ::UpdateLayout | 104-112 | 释放→隐藏→按新类型/位置数重建 |
| ::LayoutIsValid | 114-122 | 主布局非空即有效 |
| ::FreeResource | 124-131 | delete 主布局 |
| ::SetControlHide | 134-149 | 隐藏 10 个位置格与 2 个空格 |
| ::SetControlVisible | 152-159 | 显示前 PosNum 个位置格 |
| ::InitLayout | 162-194 | 按位置数 1/2/3/4/6/8/10 分派 |
| ::InitLayoutPos1 | 196-206 | 1 位置：H[P1] |
| ::InitLayoutPos2 | 209-229 | 2 位置：type0 水平 / type1 垂直 |
| ::InitLayoutPos3 | 232-312 | 3 位置：6 种（横/竖/左1右2/左2右1/上1下2/上2下1） |
| ::InitLayoutPos4 | 315-334 | 4 位置：2×2（第二行高 35 魔数） |
| ::InitLayoutPos6 | 337-394 | 6 位置：对象/目标两组，上1下2 或 上2下1 |
| ::InitLayoutPos8 | 397-431 | 8 位置：两组 2×2 |
| ::InitLayoutPos10 | 434-938 | 10 位置：5 种（643-937 为注释旧方案） |
| ::OnSize | 940-949 | 重排 |
| ::UpdateDialogLanguage | 951-1011 | 多语言 |

### DlgSysPlatformOptionParam.cpp — CDlgSysPlatformOptionParam（dead:true，未编译）
| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CDlgSysPlatformOptionParam（构造）/ ~CDlgSysPlatformOptionParam | 21-129 | 约 60 个字段缺省；析构 DeleteObject 位图 |
| BEGIN_MESSAGE_MAP | 228-319 |  |
| （注释）OnNMDblclkSearchToolList | 1288-1368 | 死代码 |
| （注释）OnBnClickedCheckEnableCommMultiCalibExtension | 2378-2390 | 死代码 |
| ::DoDataExchange | 131-226 | 控件↔成员 DDX 绑定 |
| ::UpdateDialogLanguage | 323-326 | LoadWindowRes 加载多语言（其余为注释旧代码） |
| ::OnInitDialog | 328-336 | InitDlgItem→语言→UpdateDlgData(FALSE)，记录下拉“旧值” |
| ::UpdateDlgData | 338-802 | 与 CPlatformOptionInfo 双向搬运；重建对位方式列表 |
| ::GetDlgSearchToolData | 804-807 | 取定位工具勾选表 |
| ::SetDlgSearchToolData | 809-812 | 设定位工具勾选表 |
| ::GetAlignerTypeInfo | 815-818 | 取对位方式表 |
| ::SetAlignerTypeInfo | 820-823 | 设对位方式表 |
| ::SetPlatformOptionInfo | 825-828 | 注入选项副本 |
| ::GetPlatformOptionInfo | 830-833 | 取选项副本 |
| ::PreTranslateMessage | 835-842 | 吞掉 Alt+F4 / Esc / Enter |
| ::InitDlgItem | 844-979 | 建定位工具列表/对位方式列表/目标自动标定对位方式下拉 |
| ::UpdateDlgSearchToolDataState | 981-996 | 勾选状态同步到列表 |
| ::UpdateAlignerTypeInfoState | 999-1046 | 对位方式勾选同步到列表 |
| ::SetVisionASMRef | 1048-1051 | 注入 vcBaseVisionAlign 指针 |
| ::OnNMClickSearchToolList | 1053-1135 | 勾选定位工具；全不选时恢复旧首选并弹框 |
| ::IsAllSearchToolSelected | 1137-1150 | 是否全选 |
| ::OnBnClickedCheckSelectAll | 1152-1183 | 全选 |
| ::OnBnClickedButtonResetSearchTool | 1185-1286 | 恢复默认 11 种定位工具 |
| ::OnBnClickedBtnSetOffsetPicture | 1370-1396 | 选 BMP 拷到 VSConfig\WSn 作补偿示意图 |
| ::ShowOffsetthumbnail | 1398-1415 | 加载缩略图到静态框 |
| ::GetAndCheckOffsetPicturePath | 1417-1446 | exe 目录+平台详情路径是否存在 |
| ::OnPaint | 1448-1454 | 空绘制 |
| ::IsStringNumerical | 1456-1478 | 数字串粗校验（§6） |
| ::IsStringPositiveNumerical | 1480-1502 | 非负数字串校验（不允许 -） |
| ::OnEnSetfocusEditOffsetMaxX | 1504-1530 | 软键盘输入（OffsetMaxX） |
| ::OnEnKillfocusEditOffsetMaxX | 1532-1549 | 非负数字校验，%f |
| ::OnEnSetfocusEditOffsetMaxY | 1551-1577 | 软键盘输入（OffsetMaxY） |
| ::OnEnKillfocusEditOffsetMaxY | 1579-1596 | 数字校验，%f |
| ::OnEnSetfocusEditOffsetMaxD | 1598-1624 | 软键盘输入（OffsetMaxD） |
| ::OnEnKillfocusEditOffsetMaxD | 1626-1643 | 数字校验，%f |
| ::OnEnSetfocusEditAxisMoveMaxX | 1645-1671 | 软键盘输入（AxisMoveMaxX） |
| ::OnEnKillfocusEditAxisMoveMaxX | 1673-1690 | 上限：数字且 > 下限，否则回退；%f |
| ::OnEnSetfocusEditAxisMoveMaxY | 1692-1718 | 软键盘输入（AxisMoveMaxY） |
| ::OnEnKillfocusEditAxisMoveMaxY | 1720-1737 | 上限：数字且 > 下限，否则回退；%f |
| ::OnEnSetfocusEditAxisMoveMaxD | 1739-1765 | 软键盘输入（AxisMoveMaxD） |
| ::OnEnKillfocusEditAxisMoveMaxD | 1767-1784 | 上限：数字且 > 下限，否则回退；%f |
| ::OnEnSetfocusEditAxisMoveMaxX2 | 1786-1812 | 软键盘输入（AxisMoveMaxX2） |
| ::OnEnKillfocusEditAxisMoveMaxX2 | 1814-1832 | 下限：数字且 < 上限，否则回退；%f |
| ::OnEnSetfocusEditAxisMoveMaxY2 | 1834-1860 | 软键盘输入（AxisMoveMaxY2） |
| ::OnEnKillfocusEditAxisMoveMaxY2 | 1862-1879 | 下限：数字且 < 上限，否则回退；%f |
| ::OnEnSetfocusEditAxisMoveMaxD2 | 1881-1907 | 软键盘输入（AxisMoveMaxD2） |
| ::OnEnKillfocusEditAxisMoveMaxD2 | 1909-1926 | 下限：数字且 < 上限，否则回退；%f |
| ::OnEnSetfocusEditRepickOffsetMaxX | 1928-1954 | 软键盘输入（RepickOffsetMaxX） |
| ::OnEnKillfocusEditRepickOffsetMaxX | 1956-1973 | 数字校验，%f |
| ::OnEnSetfocusEditRepickOffsetMaxY | 1975-2001 | 软键盘输入（RepickOffsetMaxY） |
| ::OnEnKillfocusEditRepickOffsetMaxY | 2003-2020 | 数字校验，%f |
| ::OnEnSetfocusEditRepickOffsetMaxXMm | 2022-2042 | 软键盘输入（RepickOffsetMaxXMm） |
| ::OnEnKillfocusEditRepickOffsetMaxXMm | 2044-2061 | 数字校验，%f |
| ::OnEnSetfocusEditRepickOffsetMaxYMm | 2063-2083 | 软键盘输入（RepickOffsetMaxYMm） |
| ::OnEnKillfocusEditRepickOffsetMaxYMm | 2085-2102 | 数字校验，%f |
| ::OnEnSetfocusEditValAxisMoveRangeX | 2104-2121 | 软键盘输入（ValAxisMoveRangeX） |
| ::OnEnKillfocusEditValAxisMoveRangeX | 2123-2139 | 非负数字校验，%f |
| ::OnEnSetfocusEditValAxisMoveRangeY | 2141-2158 | 软键盘输入（ValAxisMoveRangeY） |
| ::OnEnKillfocusEditValAxisMoveRangeY | 2160-2176 | 非负数字校验，%f |
| ::OnEnSetfocusEditValAxisMoveRangeD | 2178-2195 | 软键盘输入（ValAxisMoveRangeD） |
| ::OnEnKillfocusEditValAxisMoveRangeD | 2197-2213 | 非负数字校验，%f |
| ::OnNMClickListAlignerType | 2215-2376 | 勾选对位方式，全不选时恢复并弹框 |
| ::OnBnClickedCheckVisionStatus | 2392-2404 | 复选框，变化时记日志 |
| ::OnBnClickedCheckEnableAlignBenchCenter | 2406-2418 | 复选框，变化时记日志 |
| ::OnBnClickedCheckSetVisionManualSearchToPlc | 2420-2432 | 复选框，变化时记日志 |
| ::OnBnClickedCheckAlignOneTime | 2434-2446 | 复选框，变化时记日志 |
| ::OnBnClickedCheckEnableMutiTarget | 2448-2460 | 复选框，变化时记日志 |
| ::OnBnClickedCheckObjMulSearchPosXypd | 2462-2475 | 复选框，变化时记日志 |
| ::OnBnClickedCheckTargetAngleMulAlignerXypd | 2477-2490 | 复选框，变化时记日志 |
| ::OnBnClickedCheckLastPickSetting | 2492-2504 | 复选框，变化时记日志 |
| ::OnBnClickedCheckPickPosUpdate | 2506-2518 | 复选框，变化时记日志 |
| ::OnBnClickedCheckAskStagePosEachMove | 2520-2532 | 复选框，变化时记日志 |
| ::OnBnClickedCheckTargetPosSame | 2534-2546 | 复选框，变化时记日志 |
| ::OnBnClickedCheckObjectPosSame | 2548-2560 | 复选框，变化时记日志 |
| ::OnBnClickedCheckSaveAlignPos | 2562-2574 | 复选框，变化时记日志 |
| ::OnBnClickedCheckSearchCindidateEnable | 2576-2588 | 复选框，变化时记日志 |
| ::OnBnClickedCheckSearchtime | 2590-2602 | 复选框，变化时记日志 |
| ::OnSetfocusEditSearchtime | 2604-2631 | 软键盘输入重定位次数（PostMessage 给了自己） |
| ::OnKillfocusEditSearchtime | 2633-2644 | 钳位 [1,5] |
| ::OnBnClickedCheckEnableSearchShutter | 2646-2658 | 复选框，变化时记日志 |
| ::OnBnClickedCheckShowPcb | 2660-2669 | 复选框，变化时记日志 |
| ::OnBnClickedCheckShowFwel | 2671-2680 | 复选框，变化时记日志 |
| ::OnBnClickedCheckManualTargetSearchFailed | 2682-2694 | 复选框，变化时记日志 |
| ::OnBnClickedCheckManualObjectSearchFailed | 2696-2708 | 复选框，变化时记日志 |
| ::OnBnClickedCheckManualTargetSearchFailedShowButton | 2710-2722 | 复选框，变化时记日志 |
| ::OnBnClickedCheckManualObjectSearchFailedShowButton | 2724-2736 | 复选框，变化时记日志 |
| ::OnBnClickedBtnCalibDirection | 2738-2756 | 弹 CDlgCalibAxisDirection 设 X/Y/D 反向 |
| ::SetGroupBoxStatus | 2758-2795 | 按分组框矩形批量显隐/启禁子控件（§7） |
| ::OnBnClickedCheckCalibSendRelativePos | 2797-2804 | UpdateData 往返（原强制绝对位已注释） |
| ::OnRButtonDblClk | 2806-2814 | 切换“全部控件可用”标志（后续调用已注释） |
| ::SetEnableAllControl | 2816-2850 | 超级权限：全部分组启用 |
| ::UpdateDlgByAuthorize | 2852-3013 | 按 ePlatformOptionAuthorize_* 刷 9 个分组 |
| ::OnBnClickedButtonOffsetOtherSet | 3015-3074 | DynDialog：补偿提示 2 项 |
| ::OnBnClickedButtonInspectSet2 | 3077-3136 | DynDialog：检测 3 项 |
| ::OnBnClickedButtonSnapSet | 3139-3249 | DynDialog：拍照 12 项+重定位次数 |
| ::OnBnClickedButtonAlignerOptionSet2 | 3252-3388 | DynDialog：对位 13 项+异 PC 通信方式单选 |
| ::OnBnClickedButtonPlatformCommSet3 | 3391-3455 | DynDialog：平台通信 4 项 |
| ::OnBnClickedButtonCalibtateSet4 | 3458-3589 | DynDialog：标定 4 项+随轴移动 XYD 范围 |
| ::OnEnSetfocusEditGlueAxisMoveXMin | 3590-3610 | 软键盘输入（GlueAxisMoveXMin） |
| ::OnEnKillfocusEditGlueAxisMoveXMin | 3611-3628 | 数字校验，%f |
| ::OnEnSetfocusEditGlueAxisMoveXMax | 3629-3649 | 软键盘输入（GlueAxisMoveXMax） |
| ::OnEnKillfocusEditGlueAxisMoveXMax | 3650-3667 | 数字校验，%f |
| ::OnEnSetfocusEditGlueAxisMoveYMin | 3668-3688 | 软键盘输入（GlueAxisMoveYMin） |
| ::OnEnKillfocusEditGlueAxisMoveYMin | 3689-3706 | 数字校验，%f |
| ::OnEnSetfocusEditGlueAxisMoveYMax | 3707-3727 | 软键盘输入（GlueAxisMoveYMax） |
| ::OnEnKillfocusEditGlueAxisMoveYMax | 3729-3746 | 数字校验，%f |

## 工作原理

### 1. 总体架构与数据流

1. **创建**：系统设置对话框 `CDlgSysEnvironSetting` 为每个工位建两块面板（DlgSysEnvironSetting.cpp:356-541）：
   - 左半块是**主平台**，按 `GetPlatformInfo()->GetPlatformType()` 选面板类，并注入 PlatformInfo、CamPlatformInfo，XYD 还注入 FitPlatformInfo。
   - 右半块是**中间平台**（真正做对位的执行机构），按 `GetMidPlatformInfo()` 的类型选面板，并 `SetCamPlatformInfoEnable(FALSE)`，XYD 还关掉贴合区。
2. **主平台实际上恒为 XYD**：
   - 加载时只认 `ePlatformXYD`，否则 return FALSE（vsBaseVisionAlign.cpp:1778-1782）。
   - `vcBaseVisionAlign::SetPlatformInfo` 无论传入什么都 `new CPlatformXYDInfo` 再逐字段拷贝（vsBaseVisionAlign.cpp:1413-1435）。
   - 中间平台只有 XYD、XY1Y2、X1X2Y、X1X2Y1Y2 四种，其余都落成 XYD（vsBaseVisionAlign.cpp:1789-1816、30300-30340）。
   - 所以 **YDPX1X2、YX1X2PD 两个面板在现役配置里实际不可达**。XYD 面板 `SetPlatformInfo` 接受 XDPY/XYPD/XY 等“兼容类型”的分支，实际也只会遇到 XYD。
3. **数据流**：面板持有深拷贝副本 → `UpdateDlgData(FALSE)` 刷显示 → 用户编辑 → `UpdateDlgData(TRUE)` 写回副本 → 父窗口取副本，调 `SetPlatformInfo / SetCamPlatformInfo / SetFitPlatformInfo / SetMidPlatformInfo`。触发时机有两个：切换工位（DlgSysEnvironSetting.cpp:1294-1331）和确定（1702-1712）。随后由 vision 写入 `WorkStationConfig.xml`（vsBaseVisionAlign.cpp:4666-5150）。
4. **两种写回时机，要区分**：
   - 平台本体参数（轴方向、驱动方式、旋转长度、UVW 连接点、滑块类型）只在 `UpdateDlgData(TRUE)` 时**批量**写回。
   - 相机平台轴方向和贴合轴方向在 `OnSelchange` 里**选中即写**副本，例如 DlgSysPlatformXYDParam.cpp:897、1209。因为它们按“当前选中的位置号”分别存储，切位置号前必须先落盘。
5. 除 `OnBnClickedOk/Cancel`（布局预览里的空壳）外，**本分片没有任何按钮触发工艺、标定或通信动作**。全部是参数编辑，外加操作日志 `g_opLogFile.SaveLogText(…, 3)`。

### 2. 轴方向编码（复刻核心）

枚举 `PlatformAxisDirectType`（vsAlignToolDef.h:362-367）：`eDirectNegative=-1`、`eDirectPositive=+1`、`eDirectNone=2`（“不动”，只用于相机轴和贴合轴）。XML 里直接存这个整数。

源码注释给出的参考系（vsAlignToolDef.h:352-358）：计算用的假想坐标系是 **X 向右、Y 向下、顺时针为正**；实际轴和它同向记 +1，反向记 -1。

下拉框序号与存储值的映射：

| 面板 / 轴 | 下拉项（序号 0 / 1 / 2） | 存储值 | 出处 |
|---|---|---|---|
| XYD 平台 X | 向右 / 向左 | +1 / -1 | XYDParam.cpp:230-231, 381 |
| XYD 平台 Y | **向下 / 向上** | **+1 / -1** | :234-235, 382 |
| XYD 平台 θ | 顺时针 / 逆时针 | +1 / -1 | :238-239, 383 |
| XYD 相机轴 X、相机所在平台轴 X | 向右 / 向左 / 不动 | +1 / -1 / 2 | :250-262, 884-895 |
| XYD 相机轴 Y、相机所在平台轴 Y | 向下 / 向上 / 不动 | +1 / -1 / 2 | :254-266, 915-926 |
| XYD 贴合轴（8 个） | 右(下) / 左(上) / 不动 | +1 / -1 / 2 | :271-306, 1196-1209 |
| UVW 三面板 X、X1、X2 | 向右 / 向左 | +1 / -1 | X1X2YParam.cpp:211-212 |
| UVW 三面板 Y、Y1、Y2 | **向下 / 向上** | **-1 / +1（反过来）** | X1X2YParam.cpp:213；XY1Y2Param.cpp:247-248；X1X2Y1Y2Param.cpp:253-254 |
| UVW 三面板相机 X / Y | 右/左、下/上（只有 2 态） | +1 / -1 | X1X2YParam.cpp:388, 405 |
| YDPX1X2 / YX1X2PD 的 X1、X2 | 向右 / 向左 | +1 / -1 | YDPX1X2Param.cpp:127-128 |
| YDPX1X2 / YX1X2PD 的 Y | 向下 / 向上 | +1 / -1 | :129 |
| YDPX1X2 / YX1X2PD 的 θ | 顺 / 逆 | +1 / -1 | :130 |

- UVW 的 Y 方向反着映射，是因为 UVW 类自己的约定是“**Y 向上为正**”（vsAlignToolDef.h:1177、1239、1279、1302）。XYD 的约定是“向下为正”（:952、970）。
- 显示时的反向映射：UVW 的 Y 是 `== +1 ? 1 : 0`（X1X2YParam.cpp:255）；XYD 三态是 `+1→0、-1→1、其余→2`（XYDParam.cpp:542-553）。
- UVW 相机方向只有两项，显示用 `== +1 ? 0 : 1`。存了 `eDirectNone(2)` 时会**显示成“向左”**，但只要不去动它就不会被覆盖。

**缺省值**：
- CPlatformXYDInfo（vsAlignToolDef.h:951-958）：X=+1、Y=-1（向上）、D=-1（逆时针）、DDType=0（直接驱动）、DDLineType=0（固定）、RLength=100.0 mm。
- 相机方向：`SetCamNumPlatformType` 把相机方向和平台轴方向都填成 +1（vsAlignToolDef.h:1438-1448）。
- 贴合方向缺省全为 2（:1551-1562）。

### 3. XYD 面板参数表

| 控件 | 字段 | XML 键（PlatInfo 或 PlatXYDInfo 下） | 含义 / 单位 | 校验 |
|---|---|---|---|---|
| IDC_COMBO_X_COORD_TYPE | m_nPlatformXCoordType | XCType | 平台 X 正向 | 下拉 |
| IDC_COMBO_Y_COORD_TYPE | m_nPlatformYCoordType | YCType | 平台 Y 正向 | 下拉 |
| IDC_COMBO_R_DIRECTION | m_nPlatformDCoordType | DCType | θ 正向 | 下拉 |
| IDC_COMBO_DRIVE_TYPE | m_nPlatformDDriveType | DDType | 0 直接驱动（DD 马达）/ 1 直线驱动（丝杆推θ） | 直接取 CurSel |
| IDC_COMBO_DRIVE_LINE_TYPE | m_nPlatformDDriveLineType | DDLineType | 0 连接点固定在直线轴上 / 1 连接点相对直线轴滑动 | 仅直线驱动时可编辑 |
| IDC_EDIT_ROTATION_LENGTH | m_dPlatformRotationLength | RLength | 平台旋转中心到 θ 驱动轴的垂直距离 L，单位 mm | §6；仅直线驱动时可编辑 |

XML 写入位置：vsBaseVisionAlign.cpp:4675-4704（主平台）、4724-4753（中间平台）。

**直线驱动的换算**（真正使用这些参数的地方，vsXYDAlignTool.cpp:1432-1456）：
- 先按方向翻号：X、Y、D 任一轴为 -1 时，对应偏移取反。
- 若 DDType=1 且 L > ε，设 $D_0$ 为当前 D 轴读数（线性量），Δθ 单位为度：
  - 滑动型（DDLineType=1）：$\theta_0=\arcsin(D_0/L)$，$\Delta D=L\,[\sin(\theta_0+\Delta\theta)-\sin\theta_0]$
  - 固定型（DDLineType=0）：$\theta_0=\arctan(D_0/L)$，$\Delta D=L\,[\tan(\theta_0+\Delta\theta)-\tan\theta_0]$
- 面板上只有当 CurSel==eDriveLine 时，长度框和直线类型框才启用（XYDParam.cpp:457-458、1041-1042）。

**相机平台区**（只有 m_bCamPlatformInfoEnable 时有效，也就是主平台面板）：
- 按 `GetCamPlatformType()` 决定显示什么：
  - SepFix（0）：整区隐藏。
  - SepX（1）：只显示 X 与“相机所在平台轴 X”。
  - SepXY（2）：X、Y 都显示（:488-651）。
- 位置单选框数量 = `m_pVisionASM->GetPosNum()`（:393、524）；UVW 面板用的是 `GetCamNum()`。
- 每个位置保存 4 个量：
  - `m_vnCamDirectXs/Ys`，XML 键 `CamPlatInfo/CamPlatInfo{i}/CamXCType, CamYCType`
  - `m_vnCamPlatformAxisDirectXs/Ys`，XML 键 `CamPlatAxisInfo{i}/CamPXCType, CamPYCType`
  - 写入代码见 vsBaseVisionAlign.cpp:5031-5111。
- 这一区的可见性还要和权限 `ePlatformAuthorize_Camplatform` 的 show 位相与（:472-483）。

**贴合轴区**（Summer0310）：
- 显示条件：`CPlatformOptionInfo::m_bEnablePlatformFit && m_bFitPlatformInfoEnable`（:356-365），并受 ParamSet 权限约束（:1167）。
- 对象、目标各有“轴1 / 轴2”两组 X、Y 方向（代码里叫“小 X / 大 X”），共 8 个三态量。
- XML 键：`FitPlatInfo/ObjectFitPlatInfo|TargetFitPlatInfo/FitXType, FitYType, FitXType2, FitYType2`（vsBaseVisionAlign.cpp:5115-5150）。

**权限**（UpdateDlgByAuthorize :1148-1177，每次 UpdateDlgData 开头都会调）：
- `ePlatformAuthorize_ParamSet` → GRP_PLATFORM_COORD、GRP_PLATFORM_DETAIL、PLATFORM_FIT
- `ePlatformAuthorize_Camplatform` → GRP_CAM_PLATFORM_CONFIG

### 4. UVW 三面板（X1X2Y / XY1Y2 / X1X2Y1Y2）

| 控件 | 字段 | XML 键 | 说明 |
|---|---|---|---|
| IDC_COMBO_UVW_SLIDER_TYPE | m_nPlatformUVWSliderType | SliderType | 0 固定滑块（类型1，转动副连在下层轴上）/ 1 移动滑块（类型2，连在上层平台上）（vsAlignToolDef.h:369-373） |
| 方向下拉 | X1/X2/X/Y/Y1/Y2 CoordType | X1CType、X2CType、XCType、YCType、Y1CType、Y2CType | 见 §2；Y 反向 |
| IDC_EDIT_*_COORD_X/Y | m_X1Pos、m_X2Pos、m_YPos、m_XPos、m_Y1Pos、m_Y2Pos（CCoordPos，角度固定 0） | X1PosX、X1PosY…… | 各轴连接点在平台坐标系中的坐标，mm |
| IDC_CHECK_RELATIVE_OFFSET（仅 4 轴，标签“启用”） | m_bRelativeOffset | RelativeOffset | 见下 |

- 连接点缺省值（mm）：
  - X1X2Y：X1(67.5,-57)、X2(67.5,57)、Y(-57,67.5)（vsAlignToolDef.h:1179-1186）
  - XY1Y2：Y1(-78.5,79)、Y2(78.5,79)、X(70,-78.5)（:1243-1250）
  - X1X2Y1Y2：X1(67.5,-57)、X2(-67.5,57)、Y1(57,67.5)、Y2(-57,-67.5)（:1305-1315）
- `RelativeOffset` 的语义：在通信层 XYD→4 轴换算时：
  - FALSE：把“起点 = 当前位 − 补偿”和“终点 = 当前位”两个 XYD 位姿分别换算成 4 轴绝对量再求差（CommProtocolXYDFast.cpp:902-933）。
  - TRUE：走直接换算偏移的路径（具体公式属另一分片）。
- XML 写入：vsBaseVisionAlign.cpp:4770-4945。XYD↔UVW 的几何换算在 `ConvertXYDPltfmPosToX1X2YPltfmPos` 等函数里（vsAlignTool，另一分片）。

### 5. YDPX1X2 / YX1X2PD 面板
- 字段：X1/X2 正向（`m_nPlatformXCoordType[0/1]`，界面标 CH0X / CH1X）、Y、θ、DDType、RLength。没有相机区，没有直线类型。
- 缺省：DDType=1（直线驱动），RLength=100（vsAlignToolDef.h:1100-1108、1136-1144）。
- 显示精度：两份面板都用 %.3f（YDPX1X2Param.cpp:141），XYD 用 %.6f（XYDParam.cpp:455）。
- 主平台路径下两份面板的对话框模板被**交叉使用**：YDPX1X2 类配 YX1X2PD 模板，反之亦然（DlgSysEnvironSetting.cpp:417、428）。中间平台路径则是对的（513、524）。两份模板的控件 ID 相同，所以不会崩。

### 6. 输入校验与软键盘（所有面板通用）
- `IsStringNumerical`（DlgSysPlatformParam.cpp:158-180）：
  - 非空。
  - 每个字符必须是 `0-9` 或 `.`；首字符额外允许 `+`/`-`。
  - **不限制小数点个数，不支持指数**。`"-"`、`"."`、`"1.2.3"` 都判为合法，atof 之后分别是 0、0、1.2。
- KillFocus：
  - 非法 → 用副本中的原值按 `%.3f` 回填。
  - 合法 → `atof` 后按 `%.3f` 回填（例如 XYDParam.cpp:996-1013）。
  - 也就是说，编辑过的值保留 **3 位小数**。
  - 真正写回发生在 `UpdateDlgData(TRUE)`，用 `atof(编辑框文本)`。
- 软键盘：`m_bSysKeyboardEnabled` 时，SetFocus 先向父窗口 PostMessage(WM_SETFOCUS) 把焦点抢走，然后弹 `ShowNumeralDotSymbolKeyBoard`（带正负号），返回后记日志，再手动调一次 KillFocus 校验。用 `m_bKillFocusEnabled` 防重入。
- 操作日志格式：`修改[字段名]由%s到%s\n`，级别 3。下拉框的“旧值”在 OnInitDialog 里抓取，每次 SelChange 后更新。

### 7. SetGroupBoxStatus 算法
- 取分组框的客户区矩形 R，先设置分组框自身。
- 再遍历对话框所有子窗口：子窗口矩形的左上角**且**右下角都在 R 内，就同步 Enable 和 Show（XYDParam.cpp:1109-1146）。
- 死代码版本用的是“**或**”，并且不处理分组框自身（OptionParam.cpp:2778-2788）。

### 8. 视图位置布局预览 CDlgViewPosLayoutMode
- 宿主：`CDlgSysLayoutParamSetting` 建 8 个实例，`SetLayoutType(i)`，i=0..7（DlgSysLayoutParamSetting.cpp:182-217）。某种布局无效时（`LayoutIsValid()==false`），对应的单选框被禁用（:148-149）。
- 选中结果存进 `m_PlatformLayoutInfo.m_nViewLayoutType`，主界面通过 `SetViewLayoutType` 使用（VisionASMDLG.cpp:1103、4465）。
- 单格尺寸 40×40 像素（构造 :21-22）。下表中 Pn = “位置 n”，H=水平排列，V=垂直排列。

| 位置数 | type | 结构 |
|---|---|---|
| 1 | 0 | H[P1] |
| 2 | 0 / 1 | H[P1 P2] / V[P1 P2] |
| 3 | 0 / 1 | H[P1 P2 P3] / V[P1 P2 P3] |
| 3 | 2 左1右2 / 3 左2右1 | H[P1(40×80), V[P2 P3]] / H[V[P1 P2], P3(40×80)] |
| 3 | 4 上1下2 / 5 上2下1 | V[P1(80×40), H[P2 P3]] / V[H[P1 P2], P3(80×40)] |
| 4 | 0 | V[H[P1 P2], H[P3 P4]]，第二行高度写死为 35 |
| 6 | 0 / 1 | H[对象组 V[P1, H[P2 P3]], 目标组 V[P4, H[P5 P6]]] / H[V[H[P1 P2],P3], V[H[P4 P5],P6]] |
| 8 | 0 | H[V[H[P1 P2],H[P3 P4]], V[H[P5 P6],H[P7 P8]]] |
| 10 | 0 | V[H[P1..P5], H[P6..P10]] |
| 10 | 1 / 2 | 两组（对象 P1–5、目标 P6–10），每组 3+2 / 2+3 |
| 10 | 3（2025-03-11 加） | 每组 2+2+1，第 5 格宽 80 |
| 10 | 4（2025-03-11 加） | 每组首行 P1 P2 固定 100×40；次行 P3 \| V[空 H, P5] \| P4，用负边距 −20 / −15 收拢 |

- 位置数为 5、7、9 时没有任何布局，全部无效。
- 6、8、10 的布局都是“左半对象、右半目标”。

### 9. 死代码 CDlgSysPlatformOptionParam 的选项语义（参考）
- 定位工具：
  - 至少勾选一个，全部取消时恢复成上次第一个勾选的，并弹框（:1099-1113）。
  - “恢复默认”勾选 11 种：Quick、Pattern、Corner、Circle、FixedPos、PatternCorner、MPattern、MQuick、MQuickCorner、MPatternCorner、PatternCircle（:1216-1273）。
- 对位方式列表的选择条件（:554-586），沿用到现役代码时可直接照搬。设 sep = 目标与对象相机分离，n = 位置数：
  - 2vs2：(sep=F ∧ n=2) ∨ (sep=T ∧ n=4)
  - 3vs3：(F ∧ 3) ∨ (T ∧ 6)
  - 4vs4：(F ∧ 4) ∨ (T ∧ 8)
  - 至少勾选一个。
- 最大移动量：
  - 上限必须 **>** 下限，下限必须 **<** 上限，否则回退（:1680、1822）。
  - 最大补偿 X 不允许负号，Y、D 允许负号（:1539 与 1586 不一致）。
- 重定位次数钳位到 [1,5]（:2641）。
- 标定“随轴移动校验”只在以下情况启用（:3503-3509）：拾取且拾取相机是独立固定安装；或中间平台类型 ∈ {XYD, X1X2Y, XY1Y2, XY, XD, YD}。
- 补偿示意图：只允许 BMP，拷贝到 `exe 目录 + m_strPlatformDetailSavePath`（形如 `\VSConfig\WS0`），以文件名保存（:1370-1446）。
- 已改用 CDynDialogEx 弹出的复选框组（可作选项清单参考）：
  - 拍照设置 12 项（:3161-3175）
  - 对位参数 13 项 + 异 PC 目标信息通信方式三选一单选（:3275-3348）
  - 平台通信 4 项：读写轴位置走指令、视觉在线状态（寄存器）、对位完成发居中结果、定位失败通知 PLC 弹手动框（:3412-3415）
  - 标定 4 项 + XYD 三个范围（:3479-3574）

## 接口与调用关系
- **本范围调用**：
  - `vcBaseVisionAlign::GetPosNum / GetVSconfig / GetPlatformOptionInfo / GetSysPlatformInfo`
  - `CVisionASMConfig::GetCheckedByItem`（权限树）
  - `CCamPlatformInfo::Get/SetCamDirectX/Y`、`Get/SetCamPlatformAxisDirectX/Y`、`GetCamNum`、`GetCamPlatformType`（vsAlignToolDef.h:1415-1545）
  - `CFitPlatformInfo::Get/Set*FitDirect*`（:1548-1675）
  - `CKeyBoard::ShowNumeralDotSymbolKeyBoard`
  - `g_vsLanguage.LoadWindowRes / GetString`
  - `g_opLogFile.SaveLogText`
  - `CLayout / CHorizontalLayout / CVerticalLayout::AddWnd / AddLayout / SetParent / OnSize`（Layout.h:91-95）
  - 死代码另外还调用 `CDlgCalibAxisDirection`、`CDynDialogEx`
- **谁调用本范围**：
  - `CDlgSysEnvironSetting`：建面板 DlgSysEnvironSetting.cpp:356-541；提交 1294-1331、1702-1712；显示/隐藏 2067-2068、2132-2133；销毁 1586-1603
  - `CDlgSysLayoutParamSetting`：InitViewPosLayoutMode 182-217、UpdateDlgData 128-150
- **下游消费者**：
  - 平台参数：vsBaseVisionAlign.cpp 存取 XML；vsXYDAlignTool.cpp 用方向翻号和直线驱动换算
  - UVW 参数：CommProtocolXYDFast.cpp 做 XYD↔UVW 换算

## 复刻要点
1. **方向值的整数编码**必须一致：-1、+1、2；XML 键名也照抄（XCType、YCType、DCType、DDType、DDLineType、RLength、SliderType、X1CType、Y1CType、X1PosX……、CamXCType、CamPXCType、FitXType2、RelativeOffset）。这样现场的 WorkStationConfig.xml 能直接导入。
2. **XYD 的 Y：“向下”= +1；UVW 的 Y：“向下”= -1**。Quartz 界面若统一成“向上 / 向下”文案，映射必须分平台处理，否则 UVW 机台会整体反向。
3. 相机轴、贴合轴是**三态**，“不动”= 2。不能用 bool 表示。
4. 直线驱动 θ 换算要用 §3 的 asin/atan 公式，L 的单位是 mm，L ≤ ε 时退化为不换算（ΔD = Δθ）。下拉框禁用逻辑：只有直线驱动才能编辑 L 和直线类型。
5. 数值输入：接受前导 ±、小数点；编辑后保留 3 位小数；非法时回退原值。是否沿用“多个小数点也放行”的宽松规则由 Quartz 自行决定，但导入老配置时不能拒收。
6. 相机方向按位置号 0..PosNum-1 分别存。位置单选框的数量：XYD 面板用 PosNum，UVW 面板用 CamNum。
7. 主平台恒为 XYD，中间平台四选一。首期 XYD 只需复刻“主 + 中间都是 XYD”的组合，以及相机平台 SepFix/SepX/SepXY 三种可见性。
8. 布局预览的 type 序号与位置数的组合（§8 表）就是 `m_nViewLayoutType` 的取值语义。Quartz 若要兼容老配置里的布局号，需要按此表映射。

## 疑点与缺陷
1. **基类构造漏初始化**（DlgSysPlatformParam.cpp:36-47）：m_bKillFocusEnabled、m_pVisionASM、m_pParent 都是未定义值。KillFocus 校验能否生效全靠堆上的垃圾值非零。
2. XYD `SetPlatformInfo` 把 XY / X / Y / XYPD 等类强转成 CPlatformXYDInfo 拷贝（XYDParam.cpp:779-797）。这些类的内存布局不同，会越界读，旋转长度变成垃圾值。好在现役配置走不到。
3. `DlgSysEnvironSetting` 的 default 分支没有调 `SetFitPlatformInfo`，而 m_bFitPlatformInfoEnable 仍为 TRUE。`UpdateDlgData(FALSE)` 在 XYDParam.cpp:660 会对空指针取值；现役走不到。
4. 主平台路径下 YDPX1X2 与 YX1X2PD 的模板交叉使用（DlgSysEnvironSetting.cpp:417、428）。
5. 单选框消息映射不全：XYD 只映射 0..7，X1X2Y、XY1Y2 只映射 0..5，而循环会显示到 MAXPOSNUM=10。另外 `OnCameraChange` 里的日志串数组只有 8 个或 6 个元素，当旧位置号 ≥ 数组长度时 `strVal[nCameraIndexOld]` 越界（XYDParam.cpp:806；X1X2YParam.cpp:363；XY1Y2Param.cpp:398）。
6. 旧值或日志标签写错：
   - XYD 相机 Y 的旧值从 X 控件取（XYDParam.cpp:171）
   - XYD 相机 Y 的日志写成“X轴正方向”（:908）
   - X1X2Y、XY1Y2 的 Y 日志打印的是 X 的旧值（X1X2YParam.cpp:129、400；XY1Y2Param.cpp:436）
   - XY1Y2 的滑块日志写成“[命令]”，X、Y1、Y2 都写成“X1正方向”（:743-791）
   - X1X2Y1Y2 的 Y2 软键盘日志写成“[Y轴连接点坐标]”（:659、686）
7. 显示精度不一致：XYD 的旋转长度初显用 %.6f，编辑后变 %.3f（XYDParam.cpp:455 与 1009）。
8. X1X2Y1Y2 面板没有重写 PreTranslateMessage，Enter/Esc 会走 CDialog 默认的 OnOK/OnCancel，可能让子面板被关掉。`IMPLEMENT_DYNAMIC` 的基类写成了 CDialog（:14）。
9. YX1X2PD 把对象强转为 CPlatformYDPX1X2Info（:62）。两者布局相同，属于侥幸可用。`OnEnChangeEditRotationLength` 只有声明。
10. UVW 面板相机方向只有 2 态，存成“不动(2)”的值会被显示成“向左/向上”。
11. 布局预览：4 位置第二行高度魔数 35（ViewPosLayoutMode.cpp:330）；type 4 的负边距 −20 / −15+5 是魔数。宿主里 ShowMode 与位置数的对应关系，在 Init（DlgSysLayoutParamSetting.cpp:197-205：0→CamNum）和 Update（:138-146：0→PositionNum）中**正好相反**。
12. 死代码里的缺陷（仅供参考）：
    - 点胶 Y Min/Max 的 SetFocus 回调了 X Max 的 KillFocus（OptionParam.cpp:3686、3725）
    - 重定位次数的 SetFocus 把 WM_SETFOCUS 发给了自己（:2611）
    - 检测、对位方式分组复用上一次的 bFind（:2903、2917）
    - 点胶分组的 show 和 enable 参数传反（:2912）
    - 最大补偿 X 与 Y/D 的正负校验不一致（:1539、1586）
