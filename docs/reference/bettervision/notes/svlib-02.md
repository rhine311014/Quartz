# svlib-02 底层算法库 sv* 头文件（API 与数据结构，第 2 部分）

> 范围：`Include/` 下 77 个头文件（svGui* 共 63 个 + svHandle … svJoint 14 个），合计 12,452 行，**全部读完**。
> 编码：除 `svImageAnalysisDef.h`（纯 ASCII）外全部是 GBK，已按 gbk 解码另存到 `notes/_tmp/svlib02/` 再读；行号与原文件一一对应。
> 库本身闭源（只有头文件 + .lib）。下文凡写“推断”的，是由头文件注释、VisionASM10 / vsAlignTool10 调用点、`Bin/x64/VSConfig` 真实配置反推出来的，复刻前需用黑盒数据核对。
> 调用量统计口径：对 `VisionASM10`、`vsAlignTool10`、`VisionConfig10` 三个工程共 490 个 .cpp/.h 去掉注释后按单词边界计数（`VisionConfig10` 全部为 0）。

## 覆盖清单

记号：**G 集** = 每个 scGui 图形类都有的同一组重写：`构造/析构, GetType(内联), BoundingRect, GetTipText()/GetTipText(int)/GetTipText(CPoint), Transform, Draw, DrawLabel, HitTest, SetCursor, DragStart, DragAnimate, DragStop, DragCancel, DrawNormal, DrawSelected, DrawAnimate, LoadCursor, InitTipText, HitTestHandles, GetHandleRect`；**F 集** = `SetFillEnabled/IsFillEnabled/SetFillColor/GetFillColor`；**S 集**（阵列/分段 ROI 的子 ROI 状态）= `Set/Get…Visible, SetAll…LabelVisible/IsAll…LabelVisible, Set/Get…Label, SetAll…Status(bool)/SetAll…Status(vector)/GetAll…Status, Set/Get…Status, Set/Get…IndexFontHeight, Set/Is…IndexZoomEnable, SetLineStyle2/SetLineWidth2/SetLineColor2`。

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| **svGuiDef.h** 宏 `SVGUI_API` | 8–12 | svGui.dll 导出/导入 |
| 宏 `GuiDisplay` / `GuiMaskEdit` | 17–18 | 注册窗口类名 "GUIDisp" / "GUIMEdit" |
| 宏 `WM_SV_USER`、`WM_SV_DISPLAY_*`（23 个） | 20–43 | 自定义消息号 = `WM_USER + 123 + n`，n=1..23 |
| 宏 `SV_DISPLAY_*`（16 个） | 46–61 | 订阅掩码 0x0001…0x8000 |
| 宏 `RGBA` | 63 | 带 alpha 的 COLORREF 打包 |
| enum `SVPixelFormat` / `CustomMsg` / `DispBGMode` | 66–72 / 75–80 / 83–87 | 像素格式 -1/8/16/24/32；自定义菜单 -1..2；背景 纯色/棋盘/网格 |
| **svGuiObject.h** `scGuiObject` | 14–34 | 交互基类；`~scGuiObject`(17)、protected `scGuiObject`(20) |
| `scGuiObject::OnMouseDownEvent/OnMouseUpEvent/OnMouseMoveEvent/OnClickedEvent/OnDblClickedEvent/OnSelectedEvent/OnDragStartEvent/OnDragStopEvent` | 24–32 | 8 个空内联虚函数（事件钩子） |
| **svGuiGraphic.h** enum `GraphicType` | 16–75 | 图形类型 0..57（值 = 行号−17） |
| `scGuiGraphic` | 77–378 | 全部交互图形的抽象基类 |
| `scGuiGraphic::StyleFlags` / `CTipTextNode` / `CTipTextNode::CTipTextNode` / `PaintMode` | 86–93 / 96–108 / 102–107 / 111–115 | 线型 0..4；提示文字节点（默认 Enable=FALSE, Default=TRUE）；GDI/GDI+ |
| `scGuiGraphic::SetContext/GetContext/ClearContext` | 120–122 | 绑定绘制窗口 |
| `scGuiGraphic::Set/IsVisible, Set/IsInteractive, Set/IsSelected, Set/IsMultiSelectable, Set/IsMultiSelected, Set/IsDragging, Set/IsCanceled, Set/GetVicinitySize` | 125–148 | 交互状态位与命中容差 |
| `scGuiGraphic::Set/GetLineStyle|Width|Color`(+`2`、`3`)、`…Selected…`、`…Dragging…`、`…Mask…`、`SetHandleSize/…/GetVertexHandleColor` | 151–209 | 多套画笔：常规/第 2/第 3/选中/拖动/掩模/Handle |
| `scGuiGraphic::SetCenterCrossVisible/IsCenterCrossVisible, SetLabel/GetLabel, SetLabelVisible/IsLabelVisible, SetLabelFont/GetLabelFont` | 213–225 | 中心十字与标签 |
| `scGuiGraphic::GetHandleCount, SetTipTextEnabled×2/IsTipTextEnabled×2/SetTipTextDefault×2/IsTipTextDefault×2/SetTipText×2/GetTipText×3` | 228–248 | 全局/逐 Handle 提示文字 |
| `scGuiGraphic::GetScale/GetOffset/BoundingRect/Transform` | 251–257 | 图像→屏幕映射（先缩放后平移） |
| `scGuiGraphic::DragStart/DragAnimate/DragStop/DragCancel/HitTest` + 纯虚 `SetCursor/Draw/DrawLabel` | 259–267 | 拖拽协议与命中测试 |
| `scGuiGraphic::SetPopMenuEnabled/IsPopMenuEnabled` | 269–270 | 右键菜单开关 |
| `scGuiGraphic::OnGraphicMaskDelete/OnGraphicMaskClear/OnGraphicParamEdit`（内联空实现） | 272–274 | 右键菜单回调，默认不处理/返回 FALSE |
| `scGuiGraphic::SetGraphicParamEditEnabled/IsGraphicParamEditEnabled`（内联） | 276–277 | 是否允许右键改参 |
| `scGuiGraphic::SetGraphicPaintMode/GetGraphicPaintMode` | 279–280 | GDI/GDI+ |
| `scGuiGraphic::EnableHitInnerRegion/IsHitInnerRegionEabled`（内联） | 282–283 | 是否允许点内部区域选中 |
| `scGuiGraphic::SetDraggingSelectedStatusVisible/GetDragginShowSelectedGraphicVisible/SetDraggingSelectedStatusFillEnable/IsDraggingSelectedStatusFillEnable` | 285–289 | 拖动中是否画选中态/填充 |
| `scGuiGraphic::SetDefaults/DrawNormal/DrawSelected/DrawAnimate/IsOnSegment` | 292–299 | 内部绘制与线段命中 |
| 成员区（m_dScale、m_dOffsetX/Y、m_xFormLinear…m_bDraggingSelectedStatusFillEnable） | 302–376 | 见“工作原理 §2” |
| **svGuiGraphicCollection.h** `scGuiGraphicCollection::Reserve/AddItem/GetItem/GetCount/FindItem/Move/Remove/Clear` | 18–40 | `vector<scGuiGraphic*>` 包装，AddItem 默认 nIndex=-1 追加 |
| **svGuiStringCollection.h** `scGuiStringCollection::Reserve/AddItem/GetItem/GetCount/FindItem/Move/Remove/Clear` | 17–39 | `vector<CString>` 包装（Z 序键表） |
| **svGuiInteractiveContainer.h** `scGuiInteractiveContainer::EnableContainerDuplicateNameJudge/Reserve/AddItem/GetCount/GetItemKey/GetItem/GetZOrder/MoveBackward/MoveForward/MoveToBack/MoveToFront/RemoveItem/Clear`，typedef `GraphicMap` | 17–50 | 按字符串 key 管理的交互图形容器（Z 序） |
| **svGuiStaticContainer.h** `scGuiStaticContainer::`（同上 13 个方法） | 17–50 | 静态（只显示）图形容器 |
| **svGuiGraphicData.h** `scGuiGraphicData` 3 个构造、析构、`operator=, AddGuiGraphic×2, MoveGuiGraphic×2, ClearGuiGraphic, SetGuiGraphic, GetGuiGraphic×3, GetGuiGraphicNum, GuiGraphicToShape, DeleteGuiGraphic` | 10–48 | GUI 图形数组 ↔ `scShapeData`（导出于 SVDXFFILE_API） |
| **svGuiGraphicGroup.h** `scGuiGraphicGroup`：GetType(20) + enum TrackerHit/GuiGraphicDOF + `EnableGuiDOF, SetShapeGroup, GetShapeGroup, SetSelectIndex, GetGuiGraphic, GetGuiGraphicCount`, 画笔重写 12 个, G 集, `Invalidate, FreeGraphic, CreateGraphicFromShape, CreateShapeFromGraphic` | 14–106 | 把 `scShapeGroup` 展成一组子图形整体拖动 |
| **svGuiDisplay.h** `scGuiDisplay`（CWnd + scGuiObject） | 24–571 | 图像显示/缩放/图形容器宿主控件 |
| enum `TransformMode/PaintMode/PaletteMapMode/AutoFitMode/PopupMenu/MouseMoveIdlePanMode`，struct `tagWndMsg`（ctor 104–108） | 32–109 | 见 §3 |
| `scGuiDisplay::RegisterWndClass, Create×3, RegisterWndMsg×2, GetID` | 112–125 | 创建与消息订阅 |
| `scGuiDisplay::SetImage×4, SaveImage/SaveImageToPng/ToJpeg/ToVdb, SaveScreen/…ToPng/ToJpeg/ToVdb, IsCopyImage, HasImage, GetImagePixelFormat, GetImage, GetImageCP, GetImageAddr, GetImageWidth/Height, GetImagePixelValue, IsImageVisible, ShowImage, RemoveImage, RemoveGraphics, HideAllGraphics, ClearScreen, EnableDrawGraphicWithNoImage, EnableContainerDuplicateNameJudge` | 127–160 | 图像设置/保存/清屏 |
| `scGuiDisplay::Set/GetInteractiveContainer, ReserveInteractiveContainer, Set/GetStaticContainer, ReserveStaticContainer, Set/GetConstContainer, ReserveConstContainer, GetSelectedGraphics, GetSelectedGraphicCount, GetSelectedGraphicKey, GetSelectedGraphic` | 163–181 | 三类图形容器 |
| `scGuiDisplay::TransformPos, Set/GetScaleFactor, Scale, FitImage, FitImageWidth, FitImageHeight, FitGraphic, FitImageGraphic, GetScale, GetTranslate, PanXY, GetPanXY, Set/IsAutoFit, Set/GetAutoFitMode, SetFitRect, CancelFitRect, GetFitRect, Set/GetTransformMode` | 184–213 | 视图变换 |
| `scGuiDisplay::Set/GetImagePaintMode, Set/GetGraphicPaintMode, Set/GetPaletteMapMode, SetCustomPalette×3, GetCustomPalette, SetPopupMenuEnable/GetPopupMenuEnable, SetPopupMenuStatus/GetPopupMenuStatus, IsHorzScrollBarEnabled, IsVertScrollBarEnabled, SetPopMenuEnabled/IsPopMenuEnabled, SetLanguage/GetLanguage, SetKeyBoardEnable/GetKeyBoardEnable, SetInteractiveGraphicTipsEnabled/Is…, SetBackgroundColor/Get…, SetBackgroundParam/Get…, MyInvalidate, SetCustomMenuVisableAndName, GetCustomMenuVisableAndName, EnableSaveImageCustomName, IsSaveImageCustomNameEnabled, EnableSaveScreenImageCustomName, IsSaveScreenImageCustomNameEnabled, OnMouseDownEvent, EnableMouseWheelZoom, IsMouseWheelZoomEnabled, Set/GetMouseMoveIdlePanMode, GetDisplayImageDrawRect, GetDisplayClientRect, Set/GetPopUpMenuJudgeDeltaXY, Set/GetRButtonUpDragCancelEnabled` | 215–295 | 绘制、菜单、背景、杂项 |
| protected `UpdateMyDibFromImageData, DrawBackground, DrawImage, DrawInteractiveGraphics, DrawStaticGraphics, DrawConstGraphics, UpdateView×2, UpdateViewMouseWheel, UpdateMaxScale, AdjustViewImage, AdjustScrollBarPos×2, AdjustScrollBarPosMouseWheel, AdjustScrollBar, AdjustInteractiveGraphics, AdjustStaticGraphics, AdjustConstGraphics, SetToolBarEnabled, IsToolBarEnabled, GetEditableMaskIndex, InitToolTip, InitToolBar, UpdateToolCmdUI, LoadDefaultCursor, PrintClient, WriteBmpToFile/…Png/…Jpeg/…Vdb, FitImage2, FitImageWidth2, FitImageHeight2` | 298–467 | 内部实现 |
| `PreTranslateMessage, PreSubclassWindow`；afx_msg `OnPaint … OnExitEditMask`（52 个）；`OnSaveImage, OnSaveScreen, WindowProc` | 502–570 | MFC 消息映射 |
| **svGuiDIBBase.h** 宏 `smGUIDIBHEADERMARKER/smGUIWIDTHBYTES/smGUIRECTWIDTH/smGUIRECTHEIGHT/smGUIPALVERSION`；全局 `g_clrJetMap/g_clrRGB332Map/g_clrThalMap[256]` | 11–21 | DIB 辅助宏与 3 张伪彩表 |
| `scGuiDIBBase::Init×7, Write, GetImage×2, GetPixelValue, IsValid, Width, Height, BitCount, GetImageAddr, Paint, UpdateBlend, PaintBlend, Paint(4 参)`（全部内联桩，返回 HInvalidImage/0/FALSE） | 32–88 | 虚接口，由派生 DIB 实现 |
| `scGuiDIBBase::SetPaletteMapMode`(内联 92)、`SetCustomPalette`、static `RGB565ToRGB888/RGB888ToRGB565/RGB555ToRGB888/RGB888ToRGB555` | 92–101 | 调色板与 16 位色转换 |
| **svGuiCaliperResult.h** `scGuiCaliperResult`：GetType(23)、TrackerHit、`SetCaliperResult×2, SetImage, SetProjection, SetPos, SetDrawRect×2, GetDrawRect, SetHitCaliperResult, GetHitCaliperResult`, G 集, `GetBoundRect, DrawCurve, DrawAxes, DrawText, DrawImage` | 17–127 | 卡尺投影曲线/边缘结果显示 |
| **svGuiCaliperScore.h** `scGuiCaliperScore`：GetType(21)、TrackerHit、DOF、`EnableGuiDOF, SetXYParameters×2, GetXYParameters×2, SetDrawRect×2, GetDrawRect×2`, G 集 | 15–112 | 卡尺评分函数曲线编辑 |
| **svGuiCircle.h** `scGuiCircle`：GetType(22)、TrackerHit/Transparency/DOF、`EnableGuiDOF, SetCenterRadius×2, GetCenterRadius×2, SetCircle, GetCircle, SetCenterCrossExtent, GetetCenterCrossExtent, GetCircleDrag`, G 集, F 集 | 16–135 | 圆 |
| **svGuiCircularArc.h** `scGuiCircularArc`：GetType(23)、TrackerHit/DiectionAdorment/DOF、`SetCenterRadiusAngleStartAngleSpan×2, Get…×2, SetCircularArc, GetCircularArc, SetCenterCrossExtent, GetetCenterCrossExtent, SetDirectionAdornment, GetDirectionAdornment(内联 117–118), GetCircularArcDrag`, G 集 | 17–167 | 圆弧 |
| **svGuiCircleArcArrayCircleRoi.h** `scGuiCircleArcArrayCircleRoi`：GetType(21)、`EnableGuiDOF, Set/GetCircleArcArrayCircleRoi, Set/GetArrayCircleArcParam×2, Set/GetArrayCircleArc, Set/GetCenterCrossExtent, SetDirectionAdornment, GetDirectionAdornment(内联 82–83), Set/GetCircleRoiParam, GetCircleRoi`, S 集, G 集, F 集, `GetHandleCircleRoi` | 15–183 | 圆弧阵列圆形 ROI |
| **svGuiCircleArcArrayRectRoi.h** `scGuiCircleArcArrayRectRoi`：同上但 `Set/GetRectRoiParam, Set/GetRectRoiAngleChange, GetRectRoi, GetHandleRectRoi`，GetDirectionAdornment 内联 85–86 | 15–189 | 圆弧阵列矩形 ROI |
| **svGuiCircleArrayCircleRoi.h** `scGuiCircleArrayCircleRoi`：GetType(21)、`EnableGuiDOF, Set/GetCircleArrayCircleRoi, Set/GetArrayCircleCenterRadius×2, Set/GetArrayCircle, Set/GetArrayCircleStartPhi, Set/GetCenterCrossExtent, Set/GetCircleRoiParam, GetCircleRoi`, S 集, G 集, F 集, `GetHandleCircleRoi` | 15–167 | 整圆阵列圆形 ROI |
| **svGuiCircleArrayRectRoi.h** `scGuiCircleArrayRectRoi`：同上 + `Set/GetRectRoiParam, Set/GetRectRoiAngleChange, GetRectRoi, GetHandleRectRoi` | 15–173 | 整圆阵列矩形 ROI |
| **svGuiContour.h** `scGuiContour`：GetType(20)、`SetContourBoundary, SetHitHandle, GetHitHandle(内联 41)`, G 集, F 集 | 14–77 | Blob 轮廓/质心显示 |
| **svGuiCoordCross.h** `scGuiCoordCross`：GetType(22)、TrackerHit/DiectionAdornment/DOF、`EnableGuiDOF, SetCrossPoint, SetCenterRotationLengths×2, GetCenterRotationLengths×2, SetCenter, SetRotation, SetXLength, SetYLength, GetCenter, GetRotation, GetXLength, GetYLength, SetXDirectionAdornment, GetXDirectionAdornment(内联 117), SetYDirectionAdornment, GetYDirectionAdornment(内联 121), Set/GetRulerVisible, Set/GetRulerStep, Set/GetRotationEnable, Set/GetXLenEnable, Set/GetYLenEnable, GetBoundRect`, G 集 | 16–190 | 带角度的坐标十字（XY 轴 + 刻度） |
| **svGuiCross.h** `scGuiCross`：GetType(23)、`EnableGuiDOF, SetCrossPoint, SetCenterXYWidthHeight, GetCenterXYWidthHeight, GetCenterXY, GetExtent×2, SetCenterExtent, GetCenter`, G 集 | 17–118 | 十字标记（默认 16×16） |
| **svGuiEditMask.h** 宏 `MAX_UNDO_STEP`=8；`scGuiEditMask`：GetType(22)、TrackerHit/MaskType/MaskEditMode/DrawType/ToolBarStyle、`SetMaskImageSize, SetImage×2, EnableEditMask, IsEditMaskEnable, GetMaskImage, SaveMaskImage, GetMaskImageWidth/Height, Set/GetMaskImageOffset, Set/GetMaskType, Set/GetMaskEditMode, Set/GetGraphicFillPolarity, Set/GetToolBarStyle, Set/GetToolBarLanguage, Set/GetToolBarBkgColor, Set/GetToolBarCustomTitle, Set/GetBrushLineWidth, Set/GetBrushLineWidthRange, Set/GetMaskTransparency, Set/GetMaskTransparencyRange, Set/GetDrawType, SetBoundVisible/IsBoundVisible, EnableConfirmSetDrawIdleMode/Is…, GetDialogDrawToolBar, UpdateGraphicFillMode, UpdateSliderBrushSizePos, ClearContext, SetVisible, BackupImage, UndoImage, RedoImage, FillImage×3, FillImageAffineRect, FillImageEllipse, Invalidate, InitImage, FreeImage, DrawEdit, DrawBrushRect`, G 集 | 10–209 | 就地画笔/橡皮/仿射矩形/椭圆编辑掩模 |
| **svGuiEllipse.h** `scGuiEllipse`：GetType(21)、`EnableGuiDOF, SetCenterXYRadiusXYRotation×2, Get…×2, SetEllipse, GetEllipse, SetCenterCrossExtent, GetetCenterCrossExtent, DrawEllipse, GetEllipseDrag`, G 集, F 集 | 15–139 | 椭圆 |
| **svGuiEllipseAnnulus.h** `scGuiEllipseAnnulus`：GetType(21)、`EnableGuiDOF, SetCenterRadiiRotationRadialScale×2, Get…×2, Set/GetEllipseAnnulus, SetCenterCrossExtent, GetetCenterCrossExtent, DrawEllipse`, G 集, F 集 | 15–160 | 椭圆环 |
| **svGuiEllipseArc.h** `scGuiEllipseArc`：GetType(15)、`EnableGuiDOF, SetCenterRadiiAngleStartAngleEnd×2, Get…×2, Set/GetEllipseArc, Set/GetCenterCrossExtent, BoundingBox, DrawEllipseArc, Trans3PointsAndSpanToEllipseArc, CentrifugalToCentral, CentralToCentrifugal, EllipseArcTrimAngle, IsOnEllipseArc`, G 集, F 集 | 9–147 | 椭圆弧（离心角/圆心角互转） |
| **svGuiFeaturelet.h** `scGuiFeaturelet`：GetType(20)、`SetFeaturelet, GetFeaturelet, SetHitHandle, GetHitHandle(内联 43)`, G 集 | 14–70 | 轮廓特征（模板边缘链）显示 |
| **svGuiFindCircle.h** `scGuiFindCircle`：GetType(23)、TrackerHit(0..17)/DOF、`EnableGuiDOF, Set/IsGuiDOFMaskEnable, Set/GetCenterRadiusAngleStartAngleSpan×2, Set/GetCircularArc, SetCaliperParams, SetCaliperNum/SearchDirection/SearchLength/ProjectionLength/Visible, SetCircularArcArrowVisible, SetAnnulusFindCircleVisible, GetCaliperNum/…/IsCaliperVisible/IsCircularArcArrowVisible/IsAnnulusFindCircleVisible, SetMaskData, GetMaskData, GetCaliperMasked×2, GetCaliper×2, Set/GetCaliperSpacing, Set/GetDragSpacingChange, GetAnnulusFindCircle, SetCenterCrossExtent, GetetCenterCrossExtent, EnableFindCircleParamEdit, IsEnableFindCircleParamEdit, SetFindCircleParam, GetFindCircleParam, OnGraphicMaskDelete, OnGraphicMaskClear, OnGraphicParamEdit, ModifyMaskOffset, GetMaskOffset, GetMaskPoint`, G 集, F 集 | 17–255 | 找圆卡尺布局交互 |
| **svGuiFindEllipse.h** `scGuiFindEllipse`：GetType(16)、TrackerHit(0..14)/DOF、`EnableGuiDOF, Set/GetCenterRadiiAngleStartAngleEnd×2, Set/GetEllipseArc, SetCaliperParams, SetCaliper*×5, SetEllipseArcArrowVisible, GetCaliper*, IsEllipseArcArrowVisible, SetMaskData, GetMaskData, GetCaliperMasked×2, GetCaliper×2, SetCenterCrossExtent, GetetCenterCrossExtent, OnGraphicMaskDelete, OnGraphicMaskClear, ModifyMaskOffset, GetMaskOffset×2, GetMaskPoint, DrawEllipseArc, EllipseArcTrimAngle, IsOnEllipseArc, static CentrifugalToCentral/CentralToCentrifugal, GetEllipseArcSpan, CalculateOuterInnerArc`, G 集, F 集 | 10–206 | 找椭圆卡尺布局交互 |
| **svGuiFindGenRect.h** `scGuiFindGenRect`：GetType(23)、`EnableGuiDOF, Set/GetCenterLengthsRotationRound×2, SetAffineRect, GetAffineRect, GetRound, Set/GetGenRect, SetCaliperParams, SetCaliperNum/SearchLength/ProjectionLength/SearchDirection, Set/GetCaliperParamsLineX/LineY/Circle, SetCaliper{Num,SearchLength,ProjectionLength,SearchDirection}{LineX,LineY,Circle}, GetCaliper{…}{LineX,LineY,Circle}, SetCaliperVisible{LineX,LineY,Circle}/Is…, GetCaliperOY/YOPP/OPPX/XO, SelectTest, GetBoundRect, IsOnSegment, IsNormalAffineRect, GetCircularArcPo/Px/Py/Popp, GetLineSegOY/YOPP/OPPX/XO, DrawGenRect, DrawCaliper, DrawArrowNormal, DrawArrowSelected, UpdateLineCaliperDirection(+LineX/LineY/Circle)`, G 集, F 集 | 17–292 | 找圆角矩形（4 边 + 4 圆角分组卡尺） |
| **svGuiFindLine.h** `scGuiFindLine`：GetType(23)、TrackerHit(0..12)/DOF、`EnableGuiDOF, Set/IsGuiDOFMaskEnable, Set/GetStartXYEndXY×2, Set/GetLineSeg, SetCaliperParams, SetCaliperNum/SearchDirection/SearchLength/ProjectionLength/Visible, SetLineSegArrowVisible, SetAffineRectFindLineVisible, GetCaliperNum/…/IsLineSegArrowVisible/IsAffineRectFindLineVisible, SetMaskData, GetMaskData, GetCaliperMasked×2, GetCaliper×2, Set/GetCaliperSpacing, Set/GetDragSpacingChange, GetAffineRectFindLine, EnableFindLineParamEdit, IsEnableFindLineParamEdit, SetFindLineParam, GetFindLineParam, OnGraphicMaskDelete, OnGraphicMaskClear, OnGraphicParamEdit, ModifyMaskOffset, GetMaskOffset, GetMaskPoint`, G 集, F 集 | 17–229 | 找线卡尺布局交互 |
| **svGuiFindMarkedCircle.h** 宏 `MarkRegionMinLength`=16；`scGuiFindMarkedCircle`：同 FindCircle（无 Enable/IsEnable…ParamEdit、无 OnGraphicParamEdit）+ `Set/GetMarkRegionData, SetAnnulusFindMarkedCircleVisible, IsAnnulusFindMarkedCircleVisible, GetAnnulusFindMarkedCircle, Set/GetFindMarkedCircleParam, InitMarkRegionReange` | 16–268 | 带缺口标记区的找圆 |
| **svGuiFindObround.h** `scGuiFindObround`：GetType(22)、`EnableGuiDOF, Set/GetCenterLengthsRotation×2, Set/GetAffineRect, Set/GetObround, Set/GetCaliperParams, SetCaliperNum/SearchLength/ProjectionLength/SearchDirection, GetCaliper*, SetCaliperVisible/IsCaliperVisible, GetCaliperOY/YOPP/OPPX/XO, SelectTest, GetBoundRect, IsOnSegment, IsNormalAffineRect, GetXOCirArc, GetYOPPCirArc, GetOYLineSeg, GetOPPXLineSeg, DrawObround, DrawCaliper, DrawArrowNormal, DrawArrowSelected, UpdateLineCaliperDirection`, G 集, F 集 | 16–201 | 找长圆（腰形） |
| **svGuiFindPolylineArc.h** `scGuiFindPolyLineArc`：GetType(19)、TrackerHit(0..11)/DOF、struct `tagMaskList`(49–55, ctor 52–54)、`EnableGuiDOF, GetGuiDOF, SetClosed, IsClosed, SetVertexData, SetVertexDataOnlyConvert, GetVertexData×2, Set/GetPolylineArc, AddVertex, InsertVertex×2, RemoveVertex, RemoveVertices, GetVertexNum, GetLineArcNum, SetCaliperParams, SetCaliperSpacing/SearchDirection/SearchLength/ProjectionLength/Visible, SetMaskedCaliperVisible, Set/GetSegmentCaliperSpacing, Set/GetSegmentSearchLength, Set/GetSegmentProjectLength, GetCaliper*, GetMaskedCaliperVisible, GetCaliperAllNum, GetCaliper, GetAllCaliper, GetSegmentCaliperNum, GetSegmentCaliper×2, GetAllSegmentCaliper, SetIsConvertToCircle, SetIsConvertToCircleByDisplay, GetIsConvertToCircle, SetMaskData×2, GetMaskData×2, GetCaliperMasked×4, ReorderVertex, Set/GetFirstVertexColor, Set/GetLastVertexColor, EnableParamEditMenu, IsEnableParamEditMenu, DeleSelectedMaskInCurrentLine, ClearAllMaskInCurrentLine`；private `GetAreaShapeListAffineReact(+DragAnimate), GetAreaShapeListAnnulusSection(+DragAnimate), GetCaliperToDraw(+DragAnimate), DrawFindPolylineArc(+DragAnimate/GDIPlus/_Circle 共 8 个), IsMaskCross, GetCircleMaskDataConverToSk2pi, GetMaskOffset_Line, ModifyMaskOffset_Line, GetMaskPoint_Line, ModifyMaskOffset_Circle, GetMaskOffset_Circle, GetMaskPoint_Circle, InitMaskList, AddMaskDefualt, InsertMaskDefualt, DeleteMask, ReorderMaskIndex, ReCalculateMouseCursor_PolyRotate, GetCaliperMasked_Circle×2, GetCaliperMaskedDrag×2, GetCaliperMasked_CircleDrag, GetVertexDataDrag×2, GetSegmentCaliperDrag, GetMaskDataDrag`, G 集, F 集 | 13–259 | 找多段线（线+弧段，逐段卡尺/掩模） |
| **svGuiFindPolylineArc3D.h** `scGuiFindPolyLineArc3D`：同上 + enum `hitOptRectRes/hitBenchMarkRectRes`、`SetOptRecParam, GetOptSize, GetOptRotate, GetLeft/Center/RightOptRectOffsetPosition, SetLeft/RightBenchMarkRectSize/Rotate/OffsetPosition, GetLeft/RightBenchMarkRectSize/Rotate/OffsetPosition, GetLeft/RightBenchMarkRect, Set/GetOptRectColor/LineStyle/LineWidth, SetEnableShowBenchMarkRect, GetEnbaleShowBenchMarkRect, SetAllSectionStatus×2, GetAllSectionStatus, SetSectionStatus, GetSectionStatus`；private `DrawOptRectAndBenchMarkRect(+_Drag/GDIPlus 等 16 个), DrawLeftAndRightMark(+GDIPlus), HitTestPolylineArcVertexHandleAndArcBendHandle, HitTestPolylineArcMask, HitTestPolylineArcAreaShape, HitTestPolylineArcLineAndCaliperLine, HitTestOptRect, HitTestBenchMarkRect, HitAffineRectHandle, HitAffineRectXYLine`（无 RemoveVertices） | 13–416 | 3D 线扫用找多段线：带左/中/右操作矩形与基准面矩形 |
| **svGuiFrameText.h** enum `AnchorMode/FrameShowMode/AlignmentHorizontal/AlignmentVertical`(14–40)；`scGuiFrameText`：GetType(55)、`Set/IsTextZoomEnable, Set/IsOutRangeShowEnable, Set/GetText, GetTextRow, GetTextRowCount, Set/GetFont, Set/GetTextRowSpace, SetTextAlignment, GetTextAlignmentHorizontal/Vertical, Set/GetTextMargin, GetTextRegion, GetTextRowRegion, Transform, Draw, DrawLabel, SetCursor, SetFrameEnable/IsFrameEnable, Set/GetFrameShowMode, SetFramePos, GetAnchorMode, GetFramePos×2, Set/GetFrameSize, Set/GetRotation, SetFramePosSizeRotation×2, Set/GetFrameLineStyle/Width/Color, Set/IsBackgroundFillEnable, Set/GetBackgroundFillColor, EnableRelativePosUnchange, IsRelativePosUnchange, BoundingRect, DrawNormal` | 49–175 | 带背景框的多行文字 |
| **svGuiGenRect.h** `scGuiGenRect`：GetType(24)、`EnableGuiDOF, Set/GetCenterLengthsRotationRound×2, SetAffineRect, GetAffineRect, GetRound, Set/GetGenRect, SelectTest, GetBoundRect, IsOnSegment, IsNormalAffineRect, GetCircularArcPo/Px/Py/Popp, GetLineSegOY/YOPP/OPPX/XO, DrawObround`, G 集, F 集 | 18–173 | 圆角矩形 |
| **svGuiGrayScaleCurve.h** `scGuiGrayscaleCurve`：GetType(24)、`BoundingRect, Draw, DrawLabel, SetCursor, Transform, Set/GetTick/Gray/R/G/B/CrossLine{Style,Width,Color}, Set/GetX/YLineVisible, Set/GetR/G/B/CrossLineVisible, DrawNormal, LoadCursor` | 18–143 | 鼠标处灰度剖面曲线 |
| **svGuiHistogram.h** `scGuiHistogram`：GetType(21)、`SetHistogram, SetDrawRect×2, GetDrawRect×2, Set/GetAxisScaleNum, GetBoundRect, DrawAxes`, G 集 | 15–93 | 直方图显示 |
| **svGuiLabelPen.h** `scGuiLabelPen`：GetType(15)、`Set/GetLabelPen, EnableDrawState, IsDrawStateEnable, Set/GetDrawLabel, Set/GetLabelColor, Set/GetLabelPalette, Set/GetDrawLineWidth, Set/GetCurrentLabelRegionLabelValue, Set/GetLabelRegionTransparecy, Set/GetLabelRegionSelectTransparecy, SetBoundVisible/IsBoundVisible, Set/GetCurrectLabelRegionIndex, SetCurrectLabelRegionFromPos, EnableDrawDoneLabelRegionSelected/Is…, GetImageWidth/Height, FreeImage, FillImage×2, UpdateLabelRegionIndex, UpdateImageData, UpdateCurrentLabelRegionImage, HitTestRegion, DrawEdit, DrawBrushRect`, G 集 | 9–119 | 标注笔（逐像素打标签） |
| **svGuiLine.h** `scGuiLine`：GetType(20)、`EnableGuiDOF, Set/GetXYRotation×2, GetXY×2, GetRotation, Set/GetLine, IsOnLine, GetLineDrag`, G 集 | 14–121 | 无限长直线 |
| **svGuiLineRay.h** `scGuiLineRay`：GetType(20)、`EnableGuiDOF, Set/GetXYRotation×2, GetXY×2, GetRotation, SetRay, GetRay`, G 集 | 14–115 | 射线 |
| **svGuiLineSeg.h** `scGuiLineSeg`：GetType(21)、`EnableGuiDOF, Set/GetStartXYEndXY×2, GetStartXY×2, GetEndXY×2, Set/GetLineSeg, GetRotation, SetLineSegArrowVisible, IsLineSegArrowVisible, GetLineSegDrag`, G 集 | 15–136 | 线段 |
| **svGuiMask.h** `scGuiMask`：GetType(21)、PaintMode/Transparency/TrackerHit、`SetImage×3, SaveImage, GetImage, GetImageAddr, GetImageWidth/Height, UpdateImage, BackupImage, RestoreImage, IsImageChanged, Set/GetImageOffset, GetRect, GetImageBoundRect, Set/GetColorMap, Set/GetTransparencyMap, SetDrawState/IsDrawState, Set/GetDrawLineWidth, Set/GetDrawLineMaskColor, Set/GetDrawMode, AllocateImageMemory, CopyImageData×2, AllocateBakImageMemory, CopyBakImageData, AllocateTrueImage, CopyTrueImageData, FillImage, Invalidate`, G 集 | 15–150 | 8 位掩模图像层（值→颜色/透明度） |
| **svGuiMaskAffineRect.h** `scGuiMaskAffineRect`：GetType(21)、`EnableGuiDOF, Set/GetMaskAffineRect, GetAffineRect, GetAffineRect_Mask, SetCenterLengthsRotationSkew×2, GetCenterLengthsRotationSkew×4, Set/GetetCenterCrossExtent(_Mask), SetCenterCrossVisible_Mask/Is…, GetBoundRect`, G 集, F 集 | 15–206 | 仿射矩形 + 内部掩模子矩形 |
| **svGuiMaskEdit.h** `scGuiMaskEdit`（CWnd）：`scGuiMaskEdit, ~scGuiMaskEdit`、afx_msg `OnCreate … OnEraseBkgnd, OnToolTipNotify`（约 70 个）、`RegisterWndClass, Create×2, SetMaskCustomColors, GetMaskNum, GetMaskVal, GetMaskColor, GetMaskTransparency, GetMaskTipText, SetRefImage×4, GetRefImage×4, GetRefImageAddr/Width/Height/PixelFormat, SetMaskImage×2(+私有 1), GetMaskImage×2, GetMaskImageAddr/Width/Height/PixelFormat, Set/GetMaskImageOffset, SetMaskPosWindowEnabled/Is…, Set/GetMaskPaintMode, Set/GetBkgdColor, Set/GetDisplayBackgroundParam, UpdateToolCmdUI, InitDlgItem, InitPaletteToolBar, SetStaticBrushBmpVisible, SetStaticBrushSizeVisible, SetMaskGraphic, CopyMaskImage, CutMaskImage, PasteMaskImage, FillMaskImage×3, ResizeMaskImage, InvalidateDisplay`；struct `tagMaskPalette`(237–243)、enum `MaxNum`=8 | 25–257 | 独立掩模编辑窗口（工具条+调色板） |
| **svGuiMaskRect.h** `scGuiMaskRect`：GetType(22)、TrackerHit(0..27)、`EnableGuiDOF, SetMaskRect, GetMaskRect, Set/GetCenterWidthHeight×2(+_Mask×2), Set/GetXYWidthHeight×2(+_Mask×2), Set/GetRect(+_Mask), Set/GetCenterCrossExtent(+_Mask), SetCenterCrossVisible_Mask/Is…, GetBoundRect`, G 集, F 集 | 16–173 | 轴向矩形 + 掩模子矩形 |
| **svGuiObround.h** `scGuiObround`：GetType(23)、`EnableGuiDOF, Set/GetCenterLengthsRotation×2, Set/GetAffineRect, Set/GetObround, SelectTest, GetBoundRect, IsOnSegment, IsNormalAffineRect, GetXOCirArc, GetYOPPCirArc, GetOYLineSeg, GetOPPXLineSeg, DrawObround`, G 集, F 集 | 17–155 | 长圆（腰形） |
| **svGuiPolyline.h** `scGuiPolyline`：GetType(22)、`EnableGuiDOF, SetClosed, IsClosed, SetVertex, GetVertex, GetVertexNum, GetLineSegNum, InsertVertex×3, AddVertex×2, RemoveVertex, RemoveVertices, Set/GetPolyline, SetHitVertex, SetHitLine, GetHitVertex, GetHitLine, ReorderVertex, HitTestHandles, Set/GetFirstVertexColor, Set/GetLastVertexColor, EnableParamEditMenu, IsEnableParamEditMenu, AddTipText, RemoveTipText, GetPolylineDrag`, G 集, F 集 | 16–150 | 折线/多边形 |
| **svGuiPolylineArc.h** `scGuiPolylineArc`：GetType(21)、`EnableGuiDOF, SetClosed, IsClosed, Set/GetVertexData, AddVertex, InsertVertex×2, RemoveVertex, RemoveVertices, Set/GetPolylineArc, GetVertexNum, GetLineArcNum, Set/GetFirstVertexColor, Set/GetLastVertexColor, EnableParamEditMenu, IsEnableParamEditMenu, ReorderVertex, DrawPolylineArc`, G 集, F 集 | 15–130 | 线弧多段线 |
| **svGuiRect.h** `scGuiRect`：GetType(22)、TrackerHit(0..14)、`EnableGuiDOF, Set/GetCenterWidthHeight×2, Set/GetXYWidthHeight×2, Set/GetRect, SetCenterCrossExtent, GetetCenterCrossExtent, GetBoundRect, GetRectDrag`, G 集, F 集 | 16–142 | 轴向矩形 |
| **svGuiRectArrayCircleRoi.h** `scGuiRectArrayCircleRoi`：GetType(21)、`EnableGuiDOF, Set/GetRectArrayCircleRoi, Set/GetArrayRectCenterWidthHeight×2, Set/GetArrayRectXYWidthHeight×2, SetArrayRect, GetArrayRect, Set/GetCenterCrossExtent, Set/GetArrayLineSegStartXYEndXY×2, GetArrayLineSegStartXY×2, GetArrayLineSegEndXY×2, SetArrayLineSeg, GetArrayLineSeg, Set/GetCircleRoiParam, GetCircleRoiNum, GetCircleRoi×2, UpdateCircleRoiLabel, GetHandleCircleRoi`, S 集(行列版), G 集, F 集 | 15–200 | 矩形/线段阵列圆形 ROI |
| **svGuiRectArrayRectRoi.h** `scGuiRectArrayRectRoi`：同上 Rect 版（`Set/GetRectRoiParam, GetRectRoiNum, GetRectRoi×2` 返回 scRect, `UpdateRectRoiLabel, GetHandleRectRoi`） | 15–203 | 矩形/线段阵列矩形 ROI |
| **svGuiRotRectArrayCircleRoi.h** `scGuiRotRectArrayCircleRoi`：GetType(21)、`EnableGuiDOF, Set/GetRotRectArrayCircleRoi, SetArrayRotRectCenLenRot×2, GetArrayRotRectCenLenRot×2, SetArrayRotRectPoLenRot×2, GetArrayRotRectPoLenRot×2, SetArrayRotRect×2, GetArrayRotRect×2, Set/GetCenterCrossExtent, Set/GetArrayLineSeg*（同上 9 个）, Set/GetCircleRoiParam, GetCircleRoiNum, GetCircleRoi×2, UpdateCircleRoiLabel, GetHandleCircleRoi`, S 集, G 集, F 集 | 15–205 | 旋转矩形阵列圆形 ROI |
| **svGuiRotRectArrayRectRoi.h** `scGuiRotRectArrayRectRoi`：同上 Rect 版（GetRectRoi 返回 scAffineRect） | 15–209 | 旋转矩形阵列矩形 ROI |
| **svGuiSeriesRoiAnnulus.h** `scGuiSeriesRoiAnnulus`：GetType(21)、`EnableGuiDOF, Set/GetSeriesRoiAnnulus, Set/GetCenterRadiusRadialScale, Set/GetAnnulus, Set/GetCenterCrossExtent, Set/GetSectionParam, Set/GetSectionTrend, Set/GetSectionSize, Set/GetMoveDistance, Set/GetMaxSectionNum, Set/GetSectionStartAngle, GetActualSectionNum, GetSection×2, SetSectionVisible/IsSectionVisible`, S 集(段版), G 集, F 集 | 15–193 | 圆环按弧长连续分段 |
| **svGuiSeriesRoiAnnulusSection.h** `scGuiSeriesRoiAnnulusSection`：GetType(21)、`EnableGuiDOF, Set/GetSeriesRoiAnnulusSection, Set/GetCenterRadiusAngleStartAngleSpanRadialScale×2, Set/GetAnnulusSection, Set/GetCenterCrossExtent, SetDirectionAdornment, GetDirectionAdornment(内联 107–108), Set/GetSectionParam, …(同上分段接口，无起始角), GetSection×2, SetSectionVisible/IsSectionVisible`, S 集, G 集, F 集 | 15–228 | 圆环段连续分段 |
| **svGuiSeriesRoiCircle.h** `scGuiSeriesRoiCircle`：GetType(21)、`EnableGuiDOF, Set/GetSeriesRoiCircle, Set/GetCenterRadius×2, Set/GetCircle, Set/GetCenterCrossExtent, Set/GetSectionParam×2(弧度对象/double 两版), Set/GetScanningDirection, Set/GetSectionRad, Set/GetScanIntervalRad, Set/GetMaxSectionNum, Set/GetScanningRange, Set/GetScanStartRad, GetActualSectionNum, GetSection×2, SetSectionVisible/IsSectionVisible`, S 集, G 集, F 集 | 15–214 | 圆周扫描分段（每段=两段圆弧） |
| **svGuiSeriesRoiMaskCircle.h** `scGuiSeriesRoiMaskCircle`：同上但基于圆环（`Set/GetCenterRadiusRadialScale, Set/GetAnnulus`），段 = 两个圆环段 | 15–214 | 圆环扫描分段 |
| **svGuiSeriesRoiRect.h** `scGuiSeriesRoiRect`：GetType(22)、`EnableGuiDOF, Set/GetSeriesRoiRect, Set/GetCenterWidthHeight×2, Set/GetXYWidthHeight×2, Set/GetRect, Set/GetCenterCrossExtent, Set/GetSectionParam, Set/GetSectionTrend/SectionSize/MoveDistance/MaxSectionNum, GetActualSectionNum, GetSection×2, SetSectionVisible/IsSectionVisible, SetSectionCenterCrossVisible/Is…, Set/GetSectionCenterCrossExtent`, S 集, G 集, F 集 | 16–202 | 矩形连续分段 |
| **svGuiSeriesRoiRotRect.h** `scGuiSeriesRoiRotRect`：GetType(20)、`EnableGuiDOF, Set/GetSeriesRoiRotRect, SetCenterLengthsRot×2, GetCenterLengthsRot×2, SetCornerPoLengthsRot×2, GetCornerPoLengthsRot×2, SetRotateRect×2, GetRotateRect×2, …(同 SeriesRoiRect 分段接口)` | 14–225 | 旋转矩形连续分段 |
| **svGuiSplineCurve.h** `scGuiSplineCurve`：GetType(19)、`EnableGuiDOF, SetSplineCurveInfo×3, GetSplineCurveInfo×4, SetClosed, IsClosed, SetControlPoints, SetControlPoint, GetControlPoint, GetControlPointNum, InsertControlPoint, AddControlPoint, RemoveControlPoint, RemoveControlPoints, SetFitPoints, SetFitPoint, GetFitPoint, GetFitPointNum, InsertFitPoint, AddFitPoint, RemoveFitPoint, RemoveFitPoints, SetSpline, GetSpline, IsSuccessed, SetDistance`, G 集, F 集 | 13–140 | NURBS 样条（控制点/拟合点两种编辑） |
| **svGuiText.h** `scGuiText`：GetType(20)、`SetXYRotationTextFont, SetXYRotationText×2, SetXYRotation×2, GetXYRotation×2, GetPos, GetRotation, SetText, GetText, SetTextFont, GetTextFont, Transform, Draw, DrawLabel, SetCursor, BoundingRect, DrawNormal` | 14–72 | 可旋转文字 |
| **svHandle.h** `sfRelease` / `sfRefDec` / `sfRefInc` | 22 / 26–27 / 31–32 | 删除对象；原子减/加引用计数 |
| `scRepBase::Refc`、`~scRepBase`、`scRepBase()`、`scRepBase(const&)`、`operator=` | 44 / 47 / 50 / 51 / 52 | 被引用对象基类（计数不随拷贝） |
| `scPtrHandleBaseRepAccessor::Refc`、`~scPtrHandleBaseRepAccessor` | 68 / 69 | 计数访问器 |
| `scPtrHandleBase_const::operator==/operator!=/Refc/scPtrHandleBase_const()/Rep/Decrement/Increment` | 83–99 | 句柄基类内联成员 |
| `scPtrHandleBase_const::scPtrHandleBase_const(const&)` / `~scPtrHandleBase_const` / `operator=(const&)` / `operator=(T*)` / `DisconnectRep` | 106–113 / 116–121 / 124–139 / 142–156 / 159–168 | 拷贝加计数、析构减到 0 删除、赋值、解绑不删除 |
| `scPtrHandleBase` | 172–175 | 非 const 空派生 |
| `scPtrHandle_const::scPtrHandle_const/operator=×2/Rep/DisconnectRep/operator*/operator->/operator!/operator const void*` | 185–211 | const 句柄 |
| `scPtrHandle::scPtrHandle/operator=×2/Rep/DisconnectRep/operator*/operator->/operator!/operator const void*` | 223–252 | 非 const 句柄 |
| 宏 `smDerivedPtrHdlDcl` / `smInstantiatePointerHandle` / `smInstantiateDerivedPtrh` | 258–260 / 264–268 / 271–276 | 派生句柄 typedef 与显式实例化 |
| **svHistogram.h** `sfHistogram`（10 个“不夹边”重载） | 18–27 | 灰度直方图，灰度直接作下标 |
| `sfHistogram`（4 个带 `bool& flag` 的“夹边”重载） | 33–36 | 越界灰度记入最近 bin |
| `scHistoStats` 类、`scHistoStats()`、`scHistoStats(vector)`、`IsValid/Samples/Mode/Median/HistMin/HistMax/Mean/Variance/StdDev/Histogram`（内联 48–75）、`GetRelativeThreshold`、`GetDynamicThreshold`、`ComputeStatistics` | 38–97 | 直方图统计 |
| **svHomography.h** enum `HomographyDOF`(9–16) / `HomographyDOF3D`(18–22) / `AlignMethod`(24–28) | 9–28 | 变换自由度 / 3D / 刚体求解方式 |
| `sfGetHomography`(2D) / `sfGetHomography`(3D) | 31 / 32 | 点对求 3×3 / 4×4 变换 |
| `sfGetHomographyOutLine` | 35 | 剔除 outcount 个局外点后求 H |
| `sfHomographyProject`×2 / `sfHomographyInverseProject`×2 | 38–43 | 正/逆投影 |
| `sfGetHomographyMaxError` / `sfGetHomographyMaxErrorInverseProject` | 45 / 46 | 映射残差与最大误差 |
| `sfGetRigidTransformation` / `sfGetRigidTransformationProduct` | 49 / 50 | 刚体（XY+θ）最小二乘 |
| `sfGetRotationCenter` | 58–59 | 多位置共圆心拟合旋转中心 |
| **svImage.h** enum `svBayerType` | 20–26 | RG/GB/GR/BG = 0..3 |
| `scPackedRGB24Pixel` 两个构造、`r/g/b` 取/设、`cvt`、`operator==/!=` | 28–61 | 24 位像素（内存序 b,g,r） |
| `scPackedRGB32Pixel` 两个构造、`a/r/g/b` 取/设、`operator const unsigned long&`、`operator unsigned long&`、`operator==/!=`、friend `sfConvertPixel`×3 | 63–94 | 32 位 ARGB 打包像素 |
| `scImage::Width/Height/RowUpdate/AlignModulus/PixelSize/RowSize/ImageBufferSize/IsValid`（内联）、纯虚 `Release` | 96–147 | 图像基类 |
| `scImage::PointToRow` / `PointToPixel` / `Attach` / `Disattach` | 149–154 / 156–161 / 163–169 / 171–179 | 行/像素指针、绑定外部缓冲 |
| `scImage8`：构造×5、`CreateImageBuffer×3, SetImageValue, Clone, GetSubImage, operator=, Release, GetPixel/SetPixel(内联 229–230), SwitchForm`；`GetPixelValue`/`SetPixelValue` | 181–234；236–248 | 8 位灰度图 |
| `scImage16`：同上；`GetPixelValue`/`SetPixelValue` | 250–300；302–314 | 16 位灰度 |
| `scImage24`：构造×5、`CreateImageBuffer×3, SetImageValue, Clone, GetSubImage, GetGrayImage, operator=, Release, ChannelR/G/B, SwitchForm`；`GetPixelValue`/`SetPixelValue`/`GetPixel`/`SetPixel`/`CVT` | 316–379；381–388/390–397/399–408/410–418/420–436 | 24 位 BGR 彩图 |
| `scImage32`：同上；`GetPixelValue`/`SetPixelValue`/`GetPixel`/`SetPixel` | 438–490；492–518 | 32 位 |
| `sfConvertPixel`（13 个重载） | 520–598 | 像素格式互转公式（见 §9） |
| `sfCopyImage` | 600–645 | 按 PixelSize 1/2/3/4 调对应 operator= |
| typedef `scImageGray`/`scImageRGB`、`sfBayer2RGB24` | 647–650 | 别名；Bayer 去马赛克 |
| **svImageAnalysisDef.h** 宏 `SVIMAGEANALYSIS_API` | 3–7 | 导出宏 |
| **svImageConvert.h** enum `epConvertMode`（1..41） | 9–56 | 位深/通道转换模式 |
| `scImageConvert::scImageConvert/~/Convert/Gray8Convert/Gray16Convert/RGB555Convert/RGB565Convert/RGB24Convert/RGB32Convert` | 58–81 | 静态转换器 |
| **svImageFile.h** `scImageFile::FileAnalyzeMode, scImageFile, Set/GetFileAnalyzeMode, Read×2, Set/GetImageCompressMode, Set/GetImageCompressQuality, Write` | 12–48 | bmp/png/jpeg/tiff 读写 |
| **svImageSharpness.h** `scImageSharpness::scImageSharpness/~/Execute×3` | 8–20 | 清晰度评价 |
| **svImageWarp.h** `scImageWarp::scImageWarp/~/SetCalibrateResult/GetCalibrateResult/GetImageSize/ExecuteLensWarp×3/ExecuteLensWarpPoints/ExecuteLensWarpPointsInverse/ExecuteProjectAndLensWarp×3/ExecuteProjectAndLensWarpPoints/ExecuteProjectAndLensWarpPointsInverse/CreateLensWarpLut/CreateLensWarpLutClipped/CreateProjectAndLensWarpLut/CreateProjectAndLensWarpLutNoRotateWarp/IsCreate…×4` | 11–54 | 畸变/投影校正（图像与点） |
| **svImageWarpProject.h** `scImageWarpProject::scImageWarpProject/~/SetCalibrateResult/GetCalibrateResult/GetBeforeImageSize/ExecuteImageWarpProject×2/CreateWarpLut` | 11–37 | 投影校正（LUT） |
| **svIntensityBlobTool.h** `scIntensityBlobTool`：enum `BaseThreType/ObjectType/FilterType/SortType`、`SetAvgSize, SetBaseThre, SetObjectType, SetThreshold, SetInspectNum, SetFilterParam, SetSortParam, SetConnectivityType, SetConnectivityCleanup, SetConnectivityMinPels, Execute, GetResultIntensityBlob, GetResultTotalArea, GetAveImage(内联 77), GetMaskImage(内联 78), RoiFilter, AvgFilter, CalIntensityParam, Filter`；struct `IntensityBlob` | 14–113；115–128 | 浓淡 Blob 检测 |
| **svInterlock.h** `sfInterlockedIncrement/Decrement/Exchange` | 14–20 | 原子计数 |
| **svIntersect.h** `sfInterSectCircleCircle/LineLine/LineCircle/LineEllipse/SegmentSegment/SegmentLine/SegmentCircle/SegmentEllipse` | 13–34 | 几何求交 |
| **svJoint.h** `scJoint::scJoint/~/EnableSubPixel/SetRatio/GetRatio/Start×2/Jointing×2/GetResultImage×2/GetXYInResultImage/PutImageOnNewSize×2/PutSubPixelImageOnNewSize×2` | 18–90 | 按平台位移拼图 |

## 工作原理

### 1. 模块归属与实际使用面（决定复刻优先级）

导出宏说明 DLL 归属：`SVGUI_API`→svGui（所有 svGui*）、`SVCORE_API`→svCore（svImage/svHistogram/svHandle/svImageConvert/svImageSharpness/svInterlock）、`SV2DMEASURE_API`→sv2DMeasure（svHomography/svIntersect/svImageWarp*）、`SVIMAGEANALYSIS_API`、`SVJOINT_API`、`SVIMAGEFILLTIFF`、`SVDXFFILE_API`（scGuiGraphicData）。

| API | 调用量（去注释） | 所在工程 | 复刻用 HALCON / Qt 对应 |
|---|---|---|---|
| `sfInterSectLineLine` | 150（9 文件） | ASM 78 / AlignTool 72 | `intersection_lines`（注意 IsOverlapping） |
| `sfHomographyProject` | 119（3 文件） | AlignTool | `projective_trans_point_2d`（仿射时 `affine_trans_point_2d`） |
| `scImageSharpness` | 130（16 文件，均为 `tool.Execute(img, rect, d)` 两参版） | ASM | 无直接算子，见 §11 |
| `sfHistogram` / `scHistoStats` | 67 / 19（4 文件） | ASM（灰度检测、角点、Blob 检测工具） | `gray_histo`/`intensity`/`min_max_gray` |
| `sfGetHomography` | 41（40 在 AlignTool；ASM 那 1 处是 svCodeCalibrate 的 7 参重载） | AlignTool | 见 §10 |
| `sfGetRigidTransformation` / `…Product` / `sfGetRotationCenter` | 14 / 4 / 1 | AlignTool（`GetAlginOffset_Optimize*`、二维码整体标定） | `vector_to_rigid` + 换旋转中心；共圆心拟合自写 |
| `sfGetHomographyMaxError` / `…InverseProject` / `sfHomographyInverseProject` / `sfGetHomographyOutLine` | 11 / 13 / 11 / 6 | AlignTool | 自写残差；`hom_mat2d_invert` |
| `sfInterSectLineCircle` / `SegmentLine` / `SegmentSegment` | 12 / 2 / 1 | ASM | `intersection_line_circle` / `intersection_segment_line` / `intersection_segments` |
| `scImageWarp` | 6（`ExecuteProjectAndLensWarp` 2、`…Points` 2） | ASM `DlgDistorCorrImage`、AlignTool `ExecuteDisCorPoint` | `change_radial_distortion_*` + `map_image` / 点变换 |
| `scGuiDisplay` | 370（103 文件） | ASM | Quartz 自有渲染控件 |
| `scGuiCoordCross` / `scGuiCross` / `scGuiEditMask` / `scGuiFindLine` / `scGuiRect` / `scGuiLineSeg` / `scGuiText` / `scGuiFindCircle` / `scGuiFeaturelet` | 150 / 144 / 133 / 76 / 52 / 47 / 47 / 36 / 36 | ASM | 自绘 ROI；形状生成见 §6 |
| `scGuiInteractiveContainer` / `scGuiStaticContainer` | 35 / 54 | ASM | 场景图层 |
| `scGuiLine` 18、`scGuiCircle` 12、`scGuiCircularArc` 7、`scGuiPolyline` 7、`scGuiContour` 2、`scGuiEllipse` 1、`scGuiMaskEdit` 1 | 少量 | ASM | — |
| 其余 37 个 svGui 类（阵列/分段 ROI、FindEllipse/GenRect/Obround/MarkedCircle/PolylineArc(3D)、LabelPen、Mask、MaskRect、MaskAffineRect、FrameText、SplineCurve、Histogram、GrayscaleCurve、CaliperResult/Score、GraphicGroup/Data、DIBBase…） | 0 | — | 不必复刻 |
| `scJoint`、`scIntensityBlobTool`、`scImageConvert`、`scImageFile`、`scImageWarpProject`、`svHandle`、`svInterlock`、`sfBayer2RGB24`、`sfConvertPixel`、`sfCopyImage`、`sfInterSectCircleCircle/LineEllipse/SegmentCircle/SegmentEllipse`、`GetRelativeThreshold/GetDynamicThreshold`、`HomographyDOF3D`、`eScaleRotateMirror`、`AlignMethod` | 0 | — | 不必复刻（可选能力） |

`scImageGray` 11、`scImageRGB` 12、`scImage8` 2 处出现（旧图像类，头文件第 1 行自称“已废弃，请用 vpImage.h”）。

### 2. 交互图形基类 `scGuiGraphic` 的模型（svGuiGraphic.h:77–378）

- **坐标**：图形自身存图像坐标；`Transform(dScale, dOffsetX, dOffsetY)` 按“先缩放后平移”得屏幕坐标：$p_{scr} = s\,p_{img} + (o_x,o_y)$（:257），缩放/偏移缓存在 `m_dScale/m_dOffsetX/m_dOffsetY` 与 `m_xFormLinear`（:305–309）。显示控件每次缩放/平移后对容器内所有图形调 `Transform`（`AdjustInteractiveGraphics/AdjustStaticGraphics/AdjustConstGraphics`，svGuiDisplay.h:319–321）；Const 容器的图形相对客户区固定，不随图像变换（:442–443）。
- **状态位**：Visible / Interactive / Selected / MultiSelectable / MultiSelected / Dragging / Canceled（:125–145）；`m_nVicinitySize` 为命中容差像素（:147, 349）。
- **拖拽状态机**：`HitTest(point)` 返回本类 `TrackerHit` 码（-1=未中）→ `DragStart(point)` 返回 BOOL（是否开始）→ 多次 `DragAnimate(ptStart, ptStop)` 只改 `…Drag` 影子对象并用拖动画笔画 → `DragStop()` 把影子写回正式对象；`DragCancel()` 丢弃影子（:259–263）。几乎每个类都有一对 `m_pXxx / m_pXxxDrag`（例 svGuiCircle.h:124–125），这就是“拖动中不改真值”的实现。显示控件右键弹起默认触发拖拽取消（`SetRButtonUpDragCancelEnabled`，svGuiDisplay.h:294）。
- **自由度 DOF**：每类自带位掩码枚举，`EnableGuiDOF(dof)` 组合使用；拖哪个 Handle 受 DOF 限制。
- **画笔分层**：常规 / 第 2 套 / 第 3 套 / 选中 / 拖动 / 掩模 / Handle（:151–209）。阵列与分段 ROI 约定：子 ROI 状态 OK 用 `LineColor2`，NG 用 `LineColor3`（例 svGuiRectArrayRectRoi.h:126）；3D 找多段线的段状态 1→Color2、0→Color3、-1 未设→Color1（svGuiFindPolylineArc3D.h:267）。
- **提示文字**：统一一条或逐 Handle 一条，`CTipTextNode{bEnable=FALSE,bDefault=TRUE,strText=""}`（:96–108）。
- **右键菜单钩子**：`OnGraphicMaskDelete/OnGraphicMaskClear/OnGraphicParamEdit` 基类空实现（:272–274），FindLine/FindCircle 等覆写用于删/清卡尺掩模和弹出参数编辑；对应显示控件消息 `WM_SV_DISPLAY_MENU_MASK_DELETE/CLEAR/PARAM_EDIT`（svGuiDef.h:36–38）。
- **GraphicType**：0..57，值即枚举序（:16–75），app 里未按类型分支（`GetType` 仅 1 处、`eGui*` 0 处），不需要保持数值。

### 3. 显示控件 `scGuiDisplay`（svGuiDisplay.h:24–571）

- **图像所有权**：`SetImage(img, bCopy=FALSE)` 默认**只记地址不拷贝**（:127–130），调用方必须保证图像在显示期间存活；四种重载 scImage8/24/scImage*/cpImage。
- **视图**：`m_dScale` 当前比例，`SetScaleFactor(f)` 缩放步进因子须 > 1.0（:186）；`m_nFitMode` 0=图像适应、1=图形适应、2=图像+图形适应、3=宽适应、4=高适应（:384）；`AutoFitMode` 0 图像/1 宽/2 高（:57–63）；`TransformPos(winX,winY → imgX,imgY)`（:184），app 12 处用于鼠标取坐标。变换状态 `tmIdle=-1, tmPanWait, tmPanMove, tmZoomIn, tmZoomOut`（:32–38）；空闲拖图模式 0 无/1 左键/2 右键/3 双键（:92–98）。
- **右键菜单位**：`eMenuPointer=1<<0 … eMenuCustom3=1<<18`，`eMenuAll = 2·eMenuCustom3−1 = 0x7FFFF`（:66–89）。3 个自定义菜单由 `SetCustomMenuVisableAndName` 命名（app 61 处），例：Custom1“清空定位工具”、Custom2“拷贝定位工具到...”、Custom3“获取模板库定位工具”（VisionASM10/DlgSysKindAlignCalibTarget.cpp:264–266）。
- **调色板**：8 位图可选 灰度/Jet/RGB332/Thal/自定义（:48–55），自定义表至少 256 色（:224–226）；三张内置表是 svGuiDIBBase.h:19–21 的全局数组。背景 纯色/棋盘/网格，默认背景 RGB(250,250,250)、前景 RGB(200,200,200)、格 10×10（:254）。语言 0=英 1=中（:241）。
- **消息**：宿主窗口调用 `RegisterWndMsg(this, 掩码)` 订阅（app 31 处），控件以 `WM_USER+123+n` 发消息：MOUSEMOVE=+1, MOUSEDOWN=+2, MOUSEUP=+3, CLICK=+4, DBLCLICK=+5, DRAGSTART=+6, DRAGSTOP=+7, HSCROLL=+8, VSCROLL=+9, TMCHANGE=+10, MENU_CUSTOM1..3=+11..13, LBUTTON_DOWN=+14, RBUTTON_DOWN=+15, MASK_DELETE/CLEAR/PARAM_EDIT=+16..18, CONFUSION_CHANGE=+19, HEIGHT_PARAM_CHANGE=+20, LUMINANCE_PARAM_CHANGE=+21, EXIT_EDIT_MASK=+22, UPDATE=+23（svGuiDef.h:20–43）。订阅掩码 SV_DISPLAY_MOUSEMOVE=0x1 … TMCHANGE=0x200, CUSTOM1..3=0x400/0x800/0x1000, LBUTTON_DOWN=0x2000, RBUTTON_DOWN=0x4000, TRANS_PARAM_CHANGE=0x8000（:46–61）。app 常用组合：`MOUSEMOVE|DBLCLICK`、`MOUSEMOVE|DRAGSTOP|CLICK`（VisionASM10/DlgCalibTargetUseBoard.cpp:311）。
- **保存**：`SaveImage*` 存原图，`SaveScreen*` 存带图形的屏幕（bmp/png/jpeg 默认质量 100/vdb）（:131–138）。
- **容器**：交互（可拖）、静态（只画）、Const（贴客户区）三类；均以字符串 key 管理并维护 Z 序（svGuiInteractiveContainer.h:31–44），默认做重名判断（svGuiDisplay.h:160）。app 的典型用法：`SetInteractiveContainer/SetStaticContainer` 后 `AddItem(&gui, key)`、`RemoveItem(key)`、`ClearScreen()`（254 处）、`RemoveImage()`（184 处）、`MyInvalidate()`（100 处）。

### 4. DIB 与像素工具（svGuiDIBBase.h）

- 行字节对齐 $\text{WIDTHBYTES}(bits) = \lfloor (bits+31)/32 \rfloor \cdot 4$（:12），即 BMP 4 字节对齐；DIB 头标记 `'BM'`（:11）；调色板版本 0x300（:17）。
- `scGuiDIBBase` 所有虚函数在基类返回 `HInvalidImage/false/0/NULL`（:32–88），真实现在库内派生类。`GetImage(…, alignModulus=32)` 默认 32 像素对齐导出（:54–57）。调色板模式 0 灰/1 Jet/2 RGB332/3 Thal（:90–92）。

### 5. 卡尺类 GUI（找线/找圆/找椭圆/找圆角矩形/找长圆/找多段线）——复刻重点

这些类只负责**卡尺布局与参数编辑**，真正的边缘提取与拟合在 svFindLine/svFindCircle 等工具（不在本分片）。语义：

- **找线 `scGuiFindLine`**（svGuiFindLine.h）：基线为线段 Start→End；沿线等分放 `nCaliperNum` 个卡尺，每个卡尺是一个仿射矩形，`GetCaliper(i)` 给出中心、X 边长、Y 边长、旋转、切变（:131–138）。`SearchLength` 为沿搜索方向的长度，`ProjectionLength` 为沿线方向的投影宽度；搜索方向是相对线方向的角度 `scRadian`（:103–110）。app 默认 `SetCaliperParams(20, scDegree(90), 50, 5, TRUE)`：20 个卡尺、垂直于线、搜索长 50 px、投影宽 5 px（VisionASM10/BaseRoughRectSearchTool.cpp:1678）。`hitMirror`/`eGuiDOFMirror` 为“卡尺镜像”（翻转搜索方向）；`hitMarker` 拖动改卡尺尺寸；`Set/GetCaliperSpacing` 与 `SetDragSpacingChange`（拖端点时间距是否改变）（:140–144）。
- **找圆 `scGuiFindCircle`**：基于圆弧（圆心、半径、起始角∈[−π,π)、张角∈[−4π,4π)，:96–100），卡尺沿弧等分，搜索方向 `CaliperSearchDirection`（eInward/eOutward）。app 默认 圆心(350,240)、R=100、起始 0、张角 2π、20 卡尺、eInward、搜索 50、投影 20（VisionASM10/BaseRoughCircleSearchTool.cpp:1195–1196）。`GetAnnulusFindCircle()` 返回卡尺覆盖的环段（:166）。
- **掩模（屏蔽部分卡尺）**：`SetMaskData(vector<double>)` 存若干段 [起,止] 偏移（找线为沿线偏移，找圆为角度偏移；单位闭源未知，`GetMaskOffset/GetMaskPoint` 是点↔偏移换算，:195–197），`GetCaliperMasked(vector<bool>)` 输出每个卡尺是否被盖住。app 持久化两份：`MaskDataNum`+`MaskData%d`（%f）与 `EnableMaskDataNum`+`EnableMaskData%d`（0/1）（VisionASM10/BaseRoughCornerSearchTool.cpp:424–440）；现场配置里只见到 EnableMaskData 全 0，`MaskData0` 无样本（`Bin/x64/VSConfig/WS2/Jobs/001/InspectModels/Pos1_M0/Model.xml:111`）。**复刻以 EnableMaskData 逐卡尺布尔为准**。多段线版掩模结构 `MaskList{m_nMaskType: 0=矩形段(到起点距离), 1=圆弧段(相对起点角差,顺时针为负)}`（svGuiFindPolylineArc.h:49–55, 205）。
- **右键参数编辑**（FindLine/FindCircle/FindMarkedCircle）：`bOneEdgeOrTwoEdge`(true=单边)、`dContrastThreshold`、`EdgePolarity1/2`、`lFilterSize`、`nOutLinePrecent`（离群点百分比）、`bSortByScore`（svGuiFindLine.h:220–228）。app 只有 1 处用 `SetFindLineParam/EnableFindLineParamEdit`。
- **找圆角矩形 / 找长圆**：卡尺按边分组（OY / YOPP / OPPX / XO 四边，GenRect 再分 LineX、LineY、Circle 三组参数），默认 3 卡尺、eInward、搜索 60、投影 20（svGuiFindGenRect.h:113–121；svGuiFindObround.h:106–120）。app 未用。
- **找多段线 3D**：在每段上额外有左/中/右“操作矩形”（共用尺寸与角度，:153–159）和每段左右“基准面矩形”（二维数组，:162–181），供 3D 线扫高度测量；app 未用。

HALCON 复刻：`create_metrology_model` + `add_metrology_object_line_measure/circle_measure/ellipse_measure`，`MeasureLength1 = SearchLength/2`、`MeasureLength2 = ProjectionLength/2`，`set_metrology_object_param(…,'num_measures', nCaliperNum)`、`'measure_transition'`（极性）、`'measure_threshold'`（对比度）、`'measure_sigma'`（由 FilterSize 换算，需标定）、`'measure_select'`、`'distance_threshold'`；被掩模的卡尺需逐个禁用——metrology 不支持逐 measure 禁用，建议自建：`gen_measure_rectangle2` 逐卡尺 + `measure_pos/measure_pairs` + 剔除 nOutLinePrecent% 最大残差点后最小二乘拟合（`fit_line_contour_xld`/`fit_circle_contour_xld` 的 'regression'）。卡尺评分函数 GUI（`scGuiCaliperScore` 的 X0/X1/XC/Y0/Y1，双边再一组 H，svGuiCaliperScore.h:53–64）对应 HALCON `create_funct_1d_pairs` + `set_fuzzy_measure` + `fuzzy_measure_pos`；app 未用。

### 6. 静态形状 GUI 的参数化（复刻 ROI 用）

| 类 | 参数 | 角度约定 | HALCON 生成 |
|---|---|---|---|
| scGuiRect | 中心+宽高 或 左上+宽高 | — | `gen_rectangle1` |
| scGuiCircle | 圆心+半径；中心十字默认 16×16 | — | `gen_circle` |
| scGuiCircularArc | 圆心、半径、起始角、张角；箭头 无/普通/实心 | 起始 [−π,π)，张角 [−4π,4π)（:89–90） | `gen_circle_contour_xld` |
| scGuiEllipse | 中心、RadiusX/Y、旋转 | 弧度 | `gen_ellipse` |
| scGuiEllipseAnnulus | 中心、基准半轴 X/Y、旋转、径向缩放比 | — | 两个 `gen_ellipse` 求 `difference` |
| scGuiEllipseArc | 中心、半轴、旋转、起始角、角跨度（名为 AngleEnd 实为 Span） | 离心角↔圆心角互转（:124–125） | `gen_ellipse_contour_xld` |
| scGuiCross / scGuiCoordCross | 中心+宽高 / 中心+旋转+X/Y 长度（**屏幕像素，不随缩放**，svGuiCoordCross.h:77） | 弧度 | `gen_cross_contour_xld`、`gen_arrow_contour_xld` |
| scGuiLine / LineRay / LineSeg | 参考点+角 / 起点+角 / 起止点 | 弧度 | `gen_contour_polygon_xld` |
| scGuiObround | 中心、X/Y 边长、旋转；切变强制 0 | — | rectangle2 ∪ 两端圆 |
| scGuiGenRect | 中心、X/Y 边长、旋转、圆角半径 Round | — | 圆角矩形 XLD → `gen_region_contour_xld` |
| scGuiPolyline / PolylineArc | 顶点列（PolylineArc 顶点带凸度 scVertexData）、是否闭合 | — | `gen_region_polygon_filled` / 线+弧拼接 |
| scGuiSplineCurve | 节点向量、控制点、权重、阶次、开闭；或拟合点+节点算法（默认 SubtenseAdd） | — | `gen_contour_nurbs_xld` |
| scGuiMaskRect / MaskAffineRect | 外框 + 内部掩模子框 | — | `difference` |
| 阵列 ROI（Rect/RotRect/Circle/CircleArc × Rect/Circle） | 阵列框或阵列线段 + 行×列（或个数）+ 子 ROI 尺寸；`SetRectRoiAngleChange` 子矩形是否随阵列旋转（默认 false） | 圆弧阵列张角 [−2π,2π) | 元组化 `gen_rectangle2`/`gen_circle` |
| 分段 ROI（SeriesRoi*） | 趋势、段大小、移动量（步距）、最大段数 → 实际段数；圆扫描版：方向、段弧度、间隔弧度、范围、起始角 | 弧度 | 元组化生成 |

### 7. 掩模编辑（scGuiEditMask，app 133 处；scGuiMask/MaskEdit/LabelPen 未用）

- 掩模类型 正/负（svGuiEditMask.h:34–38）；编辑模式 只正/只负/两者（:41–46）；绘制类型 画刷 0/橡皮 1/仿射矩形 2/椭圆 3/空闲 4（:49–56）；图形填充极性 0=填充 1=清空（:90）；透明度 0~100（:113）；工具条语言 -1 随显示/0 英/1 中（:98）；**撤销深度 8 步**（`MAX_UNDO_STEP`，:10, 177）；内部用 GDI+ 8 位调色板位图存掩模（:176–178）。
- app 用法：`SetMaskImageSize(w,h)`（19 处）→ `EnableEditMask(TRUE/FALSE)`（19 处）→ `GetMaskImage()` 取 cpImage（159 处计数含同名方法）。HALCON 侧：最终把掩模图 `threshold(Mask, 1, 255)` 得区域参与 `reduce_domain`/`difference`。
- 旧版 `scGuiMaskEdit` 窗口：掩模值最多 8 个（0<nNum≤8，svGuiMaskEdit.h:133, 244），画刷 4/8/16/32/64（:94–98）。`scGuiMask` 只有映射为纯黑 RGB(0,0,0) 的掩模值才能完全透明（svGuiMask.h:65–66）。

### 8. 只读显示类

`scGuiCaliperResult` 画投影曲线、滤波曲线（高度为投影曲线 2 倍）、对比度阈值上下线、单/双边结果（svGuiCaliperResult.h:26–56）；`scGuiHistogram` 画直方图与灰度均值线（:24–29）；`scGuiGrayscaleCurve` 画鼠标处 X/Y 方向灰度剖面，彩色图分 RGB 三条（:42–94）；`scGuiContour` 画 Blob 边界与质心（:25–26）；`scGuiFeaturelet` 画模板特征链（:25–28，app 36 处，模板训练结果显示）；`scGuiText` 位置+旋转+字体（:22–53）；`scGuiFrameText` 背景框模式 适应文本/固定尺寸，锚点 左上/左下/右上/右下，行距、边距、超框是否显示（svGuiFrameText.h:14–47）。

### 9. 旧图像类 svImage（svImage.h）

- 内存：行跨度 `RowSize = m_lWidthPadded · m_lPixelSize`，`m_lWidthPadded ≥ Width`（按 alignModulus 扩展），缓冲 `= WidthPadded·Height·PixelSize`（:105–119）；像素地址 $ptr = base + (y\cdot W_{pad} + x)\cdot PixelSize$（:160）。`IsValid` = 数据非空且三尺寸 >0（:129）。
- **24 位按 B,G,R 顺序存**（:385–387），`scPackedRGB24Pixel` 成员顺序 b_,g_,r_（:58–60）；32 位打包 0xAARRGGBB（:72–80）。
- 转换公式（:520–598）：RGB→灰 $g=\lfloor (R+2G+B)/4 \rfloor$；16→8 取高字节 $(v\ \&\ 0xFF00)\gg 8$；8→16 $v\ll 8 \mid v$；8→32 四字节全填灰（含 alpha）；RGB→16 仍是 $(R+2G+B)/4$（结果只在 0..255）。HALCON 的 `rgb1_to_gray` 用 0.299/0.587/0.114，**数值不同**；若需逐像素一致，用 `decompose3` 后按 0.25/0.5/0.25 加权再向下取整。
- `sfBayer2RGB24(src,dst,type)` type: RG8=0, GB8=1, GR8=2, BG8=3（:20–26）→ HALCON `cfa_to_rgb('bayer_rg'…)`。

### 10. 单应 / 刚体 / 旋转中心（svHomography.h）——对位数值核心

- **矩阵布局**：`h[9]` 为**行主序** 3×3，$\begin{pmatrix}x'\\y'\\w\end{pmatrix}=\begin{pmatrix}h_0&h_1&h_2\\h_3&h_4&h_5\\h_6&h_7&h_8\end{pmatrix}\begin{pmatrix}x\\y\\1\end{pmatrix}$，结果 $(x'/w, y'/w)$；证据：app 把仿射写成 `h[0]=A11;h[1]=A12;h[3]=A21;h[4]=A22;h[8]=1`（vsAlignTool10/vsBaseAlignTool.cpp:8847），并按行主序手算 $H = H_2 H_1$（同文件 :15536–15546，H1=图像→标定板，H2=标定板→平台）。x 为列、y 为行（sc2Vector）。
- **DOF**：`eAuto=0, eScaleRotate=1`（相似：尺度+旋转+平移）, `eScaleXYRotateXY=2`（仿射）, `eProject=3`（投影 8 自由度）, `eScaleRotateMirror=4`（:9–16）。配置键 `CalibHomographyDOF`（`JobCalib.xml` 第 3 行），vcBaseAlignTool::SetHomographyDOF 把超出 [0,3] 的值改为 eAuto（vsBaseAlignTool.cpp:1017–1022）。现场所有 JobCalib 均为 0（eAuto），且已存的标定结果 `PlatTMH` 为 `h6=0.000051, h7=-0.000010, h8=1`（`Bin/x64/VSConfig/WS0/JobCalibs/001/JobCalib.xml`）——**eAuto 在 9 点标定下实际给出完整投影矩阵并归一化 h8=1**。HALCON：eProject/eAuto(≥4 点) → `hom_vector_to_proj_hom_mat2d(…,'normalized_dlt')`（再除以 h8）；eScaleXYRotateXY → `vector_to_hom_mat2d`；eScaleRotate → `vector_to_similarity`；eScaleRotateMirror 无对应。eAuto 在 2~3 点时的行为闭源，需黑盒测试。
- **局外点**：`sfGetHomographyOutLine(src,dst,h,outcount,used,dof)` 不支持 eAuto（:34）；app 用 `outcount = int(N · m_dCalibTargetDMCodeOutLinePercent)`（截断取整），dof=eProject，`used[i]` 标记保留点，随后只用保留点求最大误差（vsBaseAlignTool.cpp:10949–10974）。推断算法：拟合→去残差最大的点→重拟合，直到剔除 outcount 个。
- **误差**：`sfGetHomographyMaxError(src,dst,h,dMax,offset)`：$\Delta_i = \mathrm{Proj}_h(src_i) - dst_i$，$d_{max}=\max_i\lVert\Delta_i\rVert$（推断），`…InverseProject` 用 $\mathrm{Proj}^{-1}_h(dst_i)-src_i$。
- **刚体**：`sfGetRigidTransformation(src,dst,Tx,Ty,θ°,O,method)` 求使 $dst \approx R(\theta)(src-O)+O+T$ 的 θ（`scDegree`）与 T；app 的平台运动模型同式（vsAlignTool10/vsAlignBase.cpp:109–121：$x'=\cos\theta(x-O_x)-\sin\theta(y-O_y)+O_x+T_x$，$y'=\sin\theta(x-O_x)+\cos\theta(y-O_y)+O_y+T_y$）。`…Product` 以 src 质心为旋转中心（:50）。HALCON：`vector_to_rigid(Px,Py,Qx,Qy)` 得 $Q=R P + t$，换算 $T = t + R O - O$，$\theta$=atan2(HomMat[3],HomMat[0])（度）。method 默认 eAverageDistance（最小二乘，推断）。app 的 XYPD 平台两步法：先 `Rigid(Tgt→Obj)` 得 θ，把目标点按 θ 绕 O 旋转后再 `Rigid(Obj→tempTgt)` 得 XY（vsBaseAlignTool.cpp:41078–41112）。
- **旋转中心**：`sfGetRotationCenter(points, nums, center, dMaxRms)`：points 按组拼接，每组 nums[k]≥3 个点为同一 mark 转不同角度的位置，求**所有组共用一个圆心**的最小二乘：$x^2+y^2+Dx+Ey+F_k=0$（D,E 共享，F_k 每组一个），center=$(-D/2,-E/2)$，残差 $|\,\lVert p-c\rVert - r_k|$ 的最大值为 dMaxRms（公式为推断）。app 每组 3 点（vsBaseAlignTool.cpp:14413），算出后经 H2 投到平台并取负作基准 Mark 平台坐标（:14445–14452）。

### 11. 直方图与清晰度（灰度检测、搜索后验）

- `sfHistogram(image, roi, hist)`：要求 `hist.size()>0`；**灰度直接当下标、不做越界保护**（:15–17），调用方必须先 `vector<long>(256,0)`；带 `flag` 的 4 个重载对 ≥size 的灰度夹到最近 bin，size=0 返回 `HInvalidHistogramSize`（:29–32）；图像无效返回 `HInvalidImage`，成功 `HSuccess`。ROI 可为 scRect / scAffineRect / scPolyline / 掩模图。
- `scHistoStats`：Samples、Mode（并列取较小灰阶，:53）、Median（小于中值的像素占一半，:56）、HistMin/HistMax、Mean、Variance、StdDev（:41–72）。方差分母 N 还是 N−1 闭源；HALCON `intensity` 的 Deviation 为总体标准差（分母 N），需用已知图核对。
- app 灰度检测（BaseRoughGrayInspectTool.cpp:2855–2936）：每个阵列仿射矩形 256-bin 直方图 → `Mean/StdDev` → 若启用则判 `[MinMean,MaxMean]`、`[MinStd,MaxStd]`；**比较用未取整值**，界面显示值按 `%.3f` 取整；错误码 直方图失败 −23、均值越界 −24、标准差越界 −25。HALCON：`gen_rectangle2`/`gen_region_polygon_filled` + `intensity`。
- `scImageSharpness::Execute(img, roi, d)`：“相关法”，范围 0~1000，>80 一般视为清晰；另有“边缘法”带背景阈值（svImageSharpness.h:14–19）。app 用法（BaseRoughSearchTool.cpp:2118–2141）：训练时算 `m_TrainResult.m_dSharpness`，搜索时对每个匹配框算 d，**相对值 d/训练值 < SharpThre 则丢弃该结果**；`Execute` 返回 false 时**跳过此项检查**（不判 NG）。配置键 `EnableSharpScore`（默认 0）、`SharpThre`（默认 0.5）（BaseRoughGrayRectSearchTool.cpp:878–881，.h:216–217）。HALCON 无同名算子：可用 `sobel_amp` 均值或 Laplace 方差；因只用比值，单调量即可近似，但非线性度会改变 0.5 阈值的含义，需按样图标定。

### 12. 求交（svIntersect.h）

8 个函数签名统一：`bool f(A, B, bool& bIntersect, vector<sc2Vector>& points)`，返回值 = 计算是否成功，bIntersect = 是否相交，points = 交点（0/1/2 个）。app 典型：两条拟合线求角点，失败（返回 false 或 points 为空）置错误码 **−35** “求交点失败”（BaseRoughCornerSearchTool.cpp:3062–3068, 3766–3771）。HALCON：`intersection_lines`（平行时 IsOverlapping）、`intersection_line_circle`、`intersection_segment_line`、`intersection_segments`、`intersection_circles`、椭圆用 `gen_ellipse_contour_xld`+`intersection_line_contour_xld`。

### 13. 畸变/投影校正（svImageWarp*.h）

`scImageWarp(calibResult, imageSize, bCreatAllLut=true)`：基于 `scCalibrateResult`（svCalibrate.h，另分片）建 4 种 LUT（镜头、镜头裁剪、投影+镜头、投影+镜头不旋转）（:36–46）。`ExecuteLensWarp*` 只去畸变，`ExecuteProjectAndLensWarp*` 去畸变并投影正射，`bWarpRotate` 控制是否连旋转一起校正，`bClip` 裁剪到原尺寸；点版本有逆变换。app：`DlgDistorCorrImage` 校正图像 `(…, false)`；对位链路 `ExecuteDisCorPoint` 每次 new 一个 `scImageWarp(result, size, false)`（不预建 LUT）并对主点+辅助点做 `ExecuteProjectAndLensWarpPoints(in,out,false)`（vsBaseAlignTool.cpp:16484–16520）。HALCON：`change_radial_distortion_cam_par` + `change_radial_distortion_points`，投影部分 `projective_trans_point_2d`；整图 `gen_radial_distortion_map`/`gen_image_to_world_plane_map` + `map_image`。`scImageWarpProject` 的 `bBilinear` 对应 `map_image` 的插值方式（未用）。

### 14. 其余（未被调用，记录接口语义）

- **scIntensityBlobTool**（浓淡 Blob）：流程（推断）ROI 裁剪 → 均值滤波 (AvgSizeX×AvgSizeY) → 基准阈值（指定值，默认 128 / 均值 / 中值 / 众数）→ 按明、暗、明暗、明暗(个别) 用 上/下 幅值阈值二值化 → 连通（连通性/修剪填充/最小面积）→ 过滤（面积、圆度、体积、平均浓淡、最大浓淡、规范圆度，可多条）→ 排序 → 取 InspectNum 个；结果含 体积、平均/最大浓淡等级、基准/检测阈值、明暗、角度（svIntensityBlobTool.h:20–128）。HALCON：`mean_image`、`dyn_threshold` 或相对基准的 `threshold`、`connection`、`select_shape`、`area_center_gray`（体积）、`min_max_gray`、`sort_region`。
- **scJoint**（拼图）：`Start(img1)` → 多次 `Jointing(img2, dMoveX, dMoveY, method=eBrighter)`（位移为物理单位，用 `SetRatio(mm/px X, Y)` 换算像素；彩图只支持 eImage1/eImage2）→ `GetResultImage`；`GetXYInResultImage` 把第一幅图坐标映射到结果图（svJoint.h:24–46）。HALCON：`tile_images_offset`（整数）或 `affine_trans_image`+`max_image`（eBrighter）。
- **scImageConvert**：`Convert(Src,Dst,mode,align=1)`，mode 1..41（Gray8/16/24/32、RGB555/565/24/32 两两互转，svImageConvert.h:9–56）。**scImageFile**：读写 bmp/png/jpeg/tiff，解析方式 自动/按后缀；压缩质量 0~100，默认 100（svImageFile.h:16–39）；`Read(FILE*)` 不支持 tiff。
- **svHandle/svInterlock**：侵入式引用计数句柄，计数放在 `scRepBase::m_lRefc`，拷贝/赋值时原子加减，减到 0 `delete`；`DisconnectRep` 解绑并减计数但不删除（svHandle.h:159–168）。复刻用 `std::shared_ptr` 即可。

## 接口与调用关系

- 本范围依赖（头文件 include）：`sv2XformLinear.h`、`svShapeData.h`、`svShapeGroup.h`、`svDxfFileDef.h`、`svCaliperResult.h`、`svCircle.h`、`svCircularArc.h`、`svAffineRect.h`、`svAnnulusSection.h`、`svEllipse*.h`、`svGenRect.h`、`svObround.h`、`svPolylineArc.h`、`svLabelPen.h`、`svFeature.h`、`svBlobSceneDescription.h`、`svCrossPoint.h`、`svText.h`、`svSplineCurve.h`、`svSeriesRoi*.h`、`sv*Array*Roi.h`、`svMaskRect.h`、`svMaskAffineRect.h`、`svGuiAffineRect.h`、`vpImage.h`、`svJpeg.h`、`svDIB.h`/`svPng.h`/`svTIFF2.h`、`svCalibrate.h`、`svBlob.h`、`svJointDef.h`、`svDef.h`/`svError.h`/`svMath.h`/`svVector.h`/`svRect.h`（均在其他 svlib 分片）。
- 谁调用本范围（主要入口）：
  - vsAlignTool10/vsBaseAlignTool.cpp：标定 `sfGetHomography`（:5886, 6348, 6687…17613，共 ~40 处）、关联 `sfGetHomographyOutLine`（:10953…13151）、旋转中心 `sfGetRotationCenter`（:14437）、对位偏差 `sfGetRigidTransformation(Product)`（:41050–41280）、畸变点 `scImageWarp`（:16502, 16533）；vsXYDAlignTool.cpp:2327, 2744, 3175, 3439（标定 H，dof=GetHomographyDOF）。
  - VisionASM10/BaseRough*SearchTool.cpp（Search/Rect/SpeciPick/Second/GrayRect…）：`scImageSharpness` 后验；BaseRoughGrayInspectTool / BlobInspect / Corner / GrayRect：`sfHistogram + scHistoStats`；Corner/Rect/SpeciPick/GrayRect/Circle/CornerCircle/Combine、DlgGluePathPlan、svGuiCrossVar：`sfInterSect*`；DlgDistorCorrImage：`scImageWarp`。
  - VisionASM10 全部配置/搜索对话框：`scGuiDisplay`（103 文件）与 scGuiFindLine/FindCircle/Rect/Cross/CoordCross/EditMask/Featurelet/Text/LineSeg 等。
  - 配置：`CalibHomographyDOF`（vsBaseVisionAlign.cpp:19487/20492/55181）→ `vcBaseAlignTool::SetHomographyDOF`（vsXYDVisionAlign.cpp:30659）。

## 复刻要点

1. **H 矩阵**：行主序 3×3，x=列、y=行；投影结果除以 w；保存时 h8 归一化为 1（现场 PlatTMH 即如此）。eAuto（现场唯一取值）在 ≥4 点时按完整投影求解；必须用 BV 现场的 9 点标定数据做回归，确认 `hom_vector_to_proj_hom_mat2d('normalized_dlt')` 与 BV 结果差 < 1e-6。
2. **刚体偏差**：$dst = R(\theta)(src-O)+O+T$，θ 以度输出（`scDegree`），旋转正向为 $x'=x\cos-y\sin$（图像坐标 y 向下即顺时针为正）；Product 版旋转中心 = src 质心。两步法（XYPD 平台）顺序不能换。
3. **局外点个数**：`int(N × percent)` 截断，不是四舍五入；eProject。
4. **直方图**：固定 256 bin；均值/标准差比较用原值、显示用 `%.3f`；错误码 −23/−24/−25；求交失败 −35。
5. **清晰度后验**：比值 = 搜索清晰度 / 训练清晰度，`< SharpThre`（默认 0.5）丢弃；计算失败不判 NG；`EnableSharpScore` 默认关。
6. **找线/找圆 GUI 默认值**：找线 20 卡尺 / 90° / 搜索 50 / 投影 5；找圆 中心(350,240) R100 / 0~2π / 20 卡尺 / 向内 / 搜索 50 / 投影 20；找圆角矩形、找长圆 3 / 向内 / 60 / 20。新建工具时照搬，旧 Job 由 XML 覆盖。
7. **卡尺掩模**：以 `EnableMaskData%d` 逐卡尺布尔为准，`MaskData%d` 原样读写保留。
8. **RGB→灰**：若需与 BV 逐像素一致，用 $(R+2G+B)/4$ 向下取整，而不是 HALCON 默认加权。
9. **显示控件不拷贝图像**：Quartz 侧用共享所有权，避免 BV 那种悬垂指针。
10. **消息号/菜单位/GraphicType 值**都只在进程内用，不进协议、不进配置，可不保持数值；但显示控件的右键三项自定义菜单（清空定位工具/拷贝定位工具到/获取模板库定位工具）是操作习惯，应保留功能。

## 疑点与缺陷

1. **`#pragma pack` 不配对**：10 个头文件 `push` 后没有 `pop`（svGuiCircleArcArrayCircleRoi/RectRoi、svGuiCircleArrayCircleRoi/RectRoi、svGuiRectArrayCircleRoi/RectRoi、svGuiRotRectArrayCircleRoi/RectRoi、svGuiSeriesRoiRect、svGuiSeriesRoiRotRect，均在文件末尾缺 pop）；svJoint.h 用 `#pragma pack(8)`…`#pragma pack()`（:16, 92）会把对齐重置为默认而非恢复。若被 include 进对齐敏感的结构体，会静默改变布局。
2. **RGB565 绿色掩码错误**：`RGB565Convert` 默认 `gMask = 0x03E0`（svImageConvert.h:74），565 应为 `0x07E0`（0x03E0 是 555 的）。
3. **输出参数传值**：`scGuiEllipseAnnulus::GetCenterRadiiRotationRadialScale(sc2Vector&, double dRadiusX, double dRadiusY, scRadian&, double dRadialScale)`（svGuiEllipseAnnulus.h:97–101）三个输出是值传递，取不回；`scGuiSplineCurve::GetSplineCurveInfo` 的 `nOrder/bFlagOpenClose/method` 同样传值（svGuiSplineCurve.h:46, 50, 54, 57–58）。
4. **输入参数用非 const 引用**：`SetArrayRotRectPoLenRot`、`SetCornerPoLengthsRot` 的边长是 `double&`（svGuiRotRectArray*.h:71–72 / 74–75，svGuiSeriesRoiRotRect.h:75–81）；`scGuiEllipseArc/scGuiFindEllipse::SetCenterRadiiAngleStartAngleEnd(sc2Vector&, …, scRadian&…)` 同（svGuiEllipseArc.h:64–68）。名为 AngleEnd、参数实为 AngleSpan。
5. **注释与签名不符**：`sfGetRotationCenter` 注释写输出 `rms`（每点误差，size 同 points），签名里没有该参数（svHomography.h:56–59）。`scImage::m_lPixelSize` 注释“Gray:8，RGB:24”，实际按字节 1/2/3/4 使用（svImage.h:144 vs 612–641）。svHandle.h:98–99 `Decrement/Increment` 注释互换。
6. **找线 DOF 全集漏旋转**：`eGuiDOFAll` 不含 `eGuiDOFRotation(8)`（svGuiFindLine.h:69），全开时也不能拖改搜索方向；可能是有意（固定垂直），复刻时注意默认 DOF。
7. **像素转换不一致**：RGB→16 位灰仍输出 0..255（svImage.h:585–592），而 8→16 是复制到高低字节（:579–583）；8→32 把灰度也写进 alpha（:558–562）。`scImage::Attach` 只在无数据时挂接且不设宽高（:163–169）。
8. **引用计数**：`scRepBase` 析构非虚（虚析构被注释掉，svHandle.h:46–47），`sfRelease<T>` 以模板类型删除；若派生句柄按基类类型删除派生 Rep，存在未定义行为风险。
9. **调用方隐患（非库本身）**：`ExecuteProjectAndLensWarpPoints` 返回值被忽略后直接 `outPoints.at(0)`（vsBaseAlignTool.cpp:16504–16512），失败时会抛异常；关联后 `vOffset.at(i)` 固定取 4 个（:11008–11011），剔除局外点后不足 4 点会越界；角点工具有的分支不检查 `bIntersect` 只检查 points 非空（BaseRoughCornerSearchTool.cpp:3766–3771 对比 3065）。
10. **拼写/复制残留**：`GetetCenterCrossExtent`（多个类）、`IsHitInnerRegionEabled`、`DiectionAdorment`、`Visable`、`InitMarkRegionReange`、`AddMaskDefualt`；文件头注释写错文件名（svGuiCoordCross.h:1 写 svGuiGraphic.h、svGuiFrameText.h:1 写 svGuiText.h、svGuiLineRay.h:1 写 svGuiRay.h、svGuiMaskAffineRect.h:1 写 svGuiAffineRect.h、svGuiPolyline/PolylineArc.h:1 写 svPolyline/svPolylineArc.h）。
11. **闭源待测**：eAuto 在 <4 点时的退化策略、`sfGetHomographyOutLine` 剔点策略、`AlignMethod` 两种方法的差别、`scHistoStats` 方差分母、`GetRelativeThreshold/GetDynamicThreshold` 算法、`scImageSharpness` 具体公式、卡尺掩模偏移单位——全部需用 BV 现场数据黑盒回归。
