# 用例覆盖报告

生成时间：2026-12-22T21:41:59+08:00
基线：normalized

完整覆盖由语义审查确认；本报告校验引用并统计，不代表运行通过率。
缺少对照结论的用例标为待评估；适用性未知项不计入自动化适用数。

| 模块 | 原始用例数 | 自动化适用数 | 完整覆盖数 | 部分覆盖数 | 完整覆盖率 | 自动化覆盖率 |
|---|---:|---:|---:|---:|---:|---:|
| 设置页跳转控制中心 | 4 | 1 | 0 | 1 | 0.0% | 100.0% |
| 合计 | 4 | 1 | 0 | 1 | 0.0% | 100.0% |

| 原始ID | 标题 | 对应YouQu用例 | 状态 | 验证内容／原因 |
|---|---|---|---|---|
| AT-42997-01 | 【设置页跳转控制中心】控制中心未打开时点击链接跳转语言和区域 | 设置页跳转控制中心/设置页跳转控制中心.suite.yaml :: suite_设置页跳转控制中心_001_s1；设置页跳转控制中心/设置页跳转控制中心.suite.yaml :: suite_设置页跳转控制中心_002_s1 | 部分覆盖 | suite_001 覆盖打开设置弹窗、在 NavigationBar 导航列表显式点击“通用设置”→“通用”，以及 SettingDialog / FirstDayofWeekCombobox / TimeTypeCombobox 的 showing/visible/enabled 属性断言；suite_002 覆盖 visual_action 点击控制中心链接后的 assert_process_running(app=dde-control-center)、DBus ShowPage 参数断言（system/langAndFormat，禁止 datetime/region 与 system/datetime，无调用亦失败）与 ControlCenter1.Page 属性断言（system/langAndFormat）。未在实机隔离桌面（dde-calendar + JEV + AT-SPI）执行验证；“控制中心未运行”前置未在用例中断言；链接无 accessibleName，点击仍依赖 JEV visual_action。 |
| AT-42997-02 | 【人工】控制中心已打开时激活置顶并切页 | — | 人工 | 跨应用：需预置控制中心其他页面并通过窗口管理接口验证激活置顶与跨应用切页，超出单应用 AT-SPI 会话能力；控制中心链接无 accessibleName 也需 JEV 视觉定位。 |
| AT-42997-03 | 【人工】区域配置双向联动 | — | 人工 | 破坏性系统设置：需修改并恢复共享系统设置（一周首日、短时间格式），AT 环境禁止污染共享设置，需人工验收。 |
| AT-42997-04 | 【人工】版本边界兼容（V23-/V24/V25+） | — | 人工 | 系统环境：AT 环境无法切换系统版本（V23-/V24/V25+）；controlCenterPagePathForVersion 三分支已由 test_settingdialog.cpp UT 覆盖。 |
