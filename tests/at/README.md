# dde-calendar AT 测试套件

## 来源与权威数据

- 应用：日历 V6（dde-calendar）
- 仓库：https://github.com/linuxdeepin/dde-calendar
- 分支：master
- 基线提交：b624001bb46b3a73fc7f4ee30c3630a4e6f0f691
- 源用例数：10 条（第二批）
- normalized 路径：`tests/at/normalized/`（4 个模块文件）
- element-map 路径：`tests/at/element-map.yaml`（26 个元素）

## 复现命令

```bash
# Stage A: 源码扫描
python3 <skill>/scripts/coverage_stats.py --src . --cpp-only

# Stage B: 用例规范化校验
python3 <skill>/scripts/validate_cases.py tests/at/normalized/ --element-map tests/at/element-map.yaml

# Stage C: 生成管线
python3 <skill>/scripts/parse_cases_standard.py --input tests/at/normalized/ --output tests/at/.work/modules/ --app dde-calendar
python3 <skill>/scripts/element_manifest.py --element-map tests/at/element-map.yaml --output tests/at/element-coverage-manifest.yaml
# 主 agent 逐模块映射 → .work/modules/*.output.json
python3 <skill>/scripts/pipeline_assemble.py --modules tests/at/.work/modules/ --output tests/at/ --manifest tests/at/element-coverage-manifest.yaml --generate-mapped tests/at/cases_mapped.yaml
python3 <skill>/scripts/cover.py --element-map tests/at/element-map.yaml --testdir tests/at/yaml/ --coverage-report tests/at/coverage-report.yaml --threshold 100 --unreachable tests/at/unreachable.yaml

# Stage D: 验证
youqu at validate --gate 4 --generate-output tests/at/yaml/
youqu at validate --gate 5 --cases-mapped tests/at/cases_mapped.yaml
xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session -- youqu at smoke --modules-dir tests/at/yaml/ --skip-env-check
```

## 执行与依赖

- Python >= 3.10 + PyYAML
- youqu-ai（Gate 校验 + smoke）
- xvfb + dbus（离屏 smoke）
- dde-calendar 已安装

## 交接与缺口

- 已完成阶段：A（扫描）→ B（规范化）→ C（生成）→ D（验证）
- 验证结果：Gate 3 PASS、Gate 4 PASS、Gate 5 PASS；运行时 smoke 沿用原有记录
- 用例覆盖：4 条完整、4 条部分、2 条人工
- 元素覆盖率：100%（25/25，1 unreachable 豁免）
- 不可自动化用例：1501009（重启电脑）、1500849（切换系统语言）
- 能力缺口：无（backlog 为空）
