# dde-calendar AT 测试套件

## 来源与权威数据

- 应用：日历 V6（dde-calendar）
- 仓库：https://github.com/linuxdeepin/dde-calendar
- 分支：master
- 基线提交：b624001bb46b3a73fc7f4ee30c3630a4e6f0f691
- 关联需求：V-11064、V-11074
- 源用例数：10 条（用例号 1500377–1500867）
- normalized 目录：`tests/at/normalized/`（year_view / day_view / lunar 三个模块）
- element-map：`tests/at/element-map.yaml`（14 个本批次实际引用 UI 元素，双字段从源码扫描回填）
- 场景：场景四（定向生成）形态 A——用户提供 10 条用例步骤，无可复用分片

## 复现命令

```bash
# Stage A: 源码扫描
python3 <skill>/scripts/coverage_stats.py --src . --cpp-only

# Stage B: 规范化（模式 A，AI 直接编写 normalized/ + element-map）
python3 <skill>/scripts/validate_cases.py tests/at/normalized/ --element-map tests/at/element-map.yaml

# Stage C: 生成
python3 <skill>/scripts/parse_cases_standard.py --input tests/at/normalized/ --output tests/at/.work/modules/ --app dde-calendar
python3 <skill>/scripts/element_manifest.py --element-map tests/at/element-map.yaml --output tests/at/element-coverage-manifest.yaml
# 主 agent 逐模块映射 input.json → output.json
python3 <skill>/scripts/pipeline_assemble.py --modules tests/at/.work/modules/ --output tests/at/ --manifest tests/at/element-coverage-manifest.yaml --generate-mapped tests/at/cases_mapped.yaml
python3 <skill>/scripts/cover.py --element-map tests/at/element-map.yaml --testdir tests/at/yaml/ --coverage-report tests/at/coverage-report.yaml --threshold 100

# Stage D: 验证
youqu at validate --gate 4 --generate-output tests/at/yaml/
youqu at validate --gate 5 --cases-mapped tests/at/cases_mapped.yaml
# 运行时 smoke（需桌面环境）：
# xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session -- youqu at smoke --modules-dir tests/at/yaml/
```

## 执行与依赖

- Python >= 3.10、PyYAML
- youqu CLI（`pip install youqu-ai`）
- dde-calendar 已安装（运行时 smoke 需要 DDE 桌面环境）
- 离屏执行：`xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session --`

## 交接与缺口

- 已完成阶段：A（扫描）、B（规范化）、C（生成）、D（Gate 4/5 静态校验通过）
- 运行时 smoke：需在有桌面环境后执行验收
- 本次用例覆盖：2 条完整、6 条部分、2 条人工；定向批次元素覆盖 14/14（100%）
- 能力缺口详见 `case_backlog.md`
