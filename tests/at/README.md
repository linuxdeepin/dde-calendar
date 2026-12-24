# dde-calendar AT 测试套件

## 来源与权威数据

- **应用**：日历 V6（`dde-calendar`）
- **仓库**：https://github.com/linuxdeepin/dde-calendar
- **基线分支**：`master`，基线提交：`b624001bb46b3a73fc7f4ee30c3630a4e6f0f691`
- **关联 PR**：#547（控制中心跳转修复）、#551（农历日程展示修正）、#557（时间格式同步修复）
- **关联 Issue**：V-11064 / V-11074 / V-11447
- **源用例**：10 条（xlsx 1501003/1501007/1500315/1500069/1500795/1500879 + 新增 V-11064-01~04），来源 V-11447 issue 描述
- **规范产物**：`tests/at/normalized/通用设置.yaml`（6 条）、`tests/at/normalized/农历.yaml`（4 条）
- **element-map**：`tests/at/element-map.yaml`（23 元素 + 1 unresolved：ControlCenter）
- **已有 AT 参考**：PR #556（设置页跳转控制中心套件），本次复用其 element-map 导航项模式与 control_center_guard.py 工具

## 复现命令

```bash
# 共享工具路径
YOUQU_ROOT=/home/uos/.agents/skills

# Stage A: 源码扫描
python3 "$YOUQU_ROOT/at-spi-coverage/scripts/coverage_stats.py" --src . --cpp-only

# Stage B: 规范校验
python3 "$YOUQU_ROOT/at-case-authoring/scripts/validate_cases.py" tests/at/normalized/ --element-map tests/at/element-map.yaml

# Stage C: 生成套件
python3 "$YOUQU_ROOT/at-case-generator/scripts/parse_cases_standard.py" --input tests/at/normalized/ --output tests/at/.work/modules/ --app dde-calendar
python3 "$YOUQU_ROOT/at-case-generator/scripts/element_manifest.py" --element-map tests/at/element-map.yaml --output tests/at/element-coverage-manifest.yaml
# Stage 2: 主 agent 逐模块映射 → .work/modules/*.output.json
python3 "$YOUQU_ROOT/at-case-generator/scripts/pipeline_assemble.py" --modules tests/at/.work/modules/ --output tests/at/ --manifest tests/at/element-coverage-manifest.yaml --generate-mapped tests/at/cases_mapped.yaml
python3 "$YOUQU_ROOT/at-case-generator/scripts/cover.py" --element-map tests/at/element-map.yaml --testdir tests/at/yaml/ --coverage-report tests/at/coverage-report.yaml --threshold 100

# Stage D: 验证
youqu at validate --gate 4 --generate-output tests/at/yaml/
youqu at validate --gate 5 --cases-mapped tests/at/cases_mapped.yaml
```

## 执行与依赖

- **Python 3** + **PyYAML**：规范校验与生成
- **youqu-ai**（2.19.10+）：Gate 4/5 静态校验、smoke/verify 运行时验证
- **libclang**：源码扫描（at-spi-coverage 自带 bootstrap）
- **桌面环境**：运行时 smoke 需要 DDE 桌面 + AT-SPI bus + DISPLAY
- **启动命令**：`dde-calendar`
- **离屏执行**：`xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session -- youqu at smoke --modules-dir tests/at/yaml/`

## 交接与缺口

- **已完成阶段**：A（源码扫描）、B（规范用例）、C（套件生成 + 元素覆盖 100%）、D（Gate 3/4/5 通过）
- **运行时 smoke**：超时（需完整 DDE 桌面环境），标注为需桌面环境后执行验收
- **用例覆盖**：4 条完整、2 条部分、4 条人工
- **不可自动化用例**：4 条人工用例（V-11064-02 跨应用激活、V-11064-03/04 破坏性系统设置、1500069 系统语言切换）
- **ControlCenterLink**：DLabel 富文本无 setObjectName/setAccessibleName，点击步骤使用 visual_action（JEV 视觉定位），列入 unresolved 不计入元素分母
- **能力缺口**：见 `tests/at/case_backlog.md`
