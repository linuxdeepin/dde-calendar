# 能力缺口：自绘控件与视觉断言

| 优先级 | 源用例 ID | 模块 | 缺口 | 补齐方式 | 完成条件 |
|--------|----------|------|------|---------|---------|
| P2 | 1500377 | 年视图 | 年视图日期单元格为自绘控件，AT-SPI 无法直接定位点击 | 使用 visual_action 定位点击；或为 CYearView 日期单元格补 setAccessibleName | 运行时可唯一定位年视图日期单元格 |
| P2 | 1500377 | 年视图 | 年视图日程浮窗（DArrowRectangle + CYearScheduleView）为自绘浮窗，内容不可 AT-SPI 断言 | 使用 assert_visual 视觉断言；或为浮窗控件补 setAccessibleName | 运行时可读取浮窗内容文本 |
| P2 | 1500405 | 日视图 | 日视图日程标签为 QGraphicsItem 自绘项，AT-SPI 无法直接定位点击 | 使用 visual_action 定位点击；或为 DragInfoGraphicsView 日程项补 setAccessibleName | 运行时可唯一定位日程标签 |
| P2 | 1500405 | 日视图 | 日程详情浮窗（CMyScheduleView）无 accessible name，不可 AT-SPI 断言 | 使用 assert_visual 视觉断言；或为 CMyScheduleView 补 setAccessibleName | 运行时可定位日程浮窗 |
| P3 | 1500811, 1500821 | 农历 | 日期选择弹窗中的日历控件为自绘，选择特定农历日期需视觉定位 | 使用 visual_action 定位选择；或为日历弹窗控件补 setAccessibleName | 运行时可唯一定位并选择农历日期 |
| P3 | 1500865, 1500867 | 农历 | 右键日程项为自绘 QGraphicsItem，需 visual_action 右键定位 | 使用 visual_action right_click 定位；或为日程项补 setAccessibleName | 运行时可唯一定位右键目标 |
| P3 | 1500797, 1500865, 1500867 | 农历 | 双击日程标签打开详情，日程标签为自绘项 | 使用 visual_action double_click 定位；或为日程项补 setAccessibleName | 运行时可唯一定位双击目标 |
| P4 | 1500847 | 农历 | 需切换系统语言为正体中文，AT-SPI 无法独立执行和恢复系统设置 | 人工或受控环境执行；如需自动化需 DBus 调用控制中心设置语言 | 可通过 DBus 自动切换并恢复系统语言 |
| P4 | 1500851 | 农历 | 需切换系统语言为英文并修改系统时间，AT-SPI 无法独立执行和恢复 | 人工或受控环境执行 | 可通过 DBus 自动切换并恢复系统语言和时间 |
