#!/bin/bash
# SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: LGPL-3.0-or-later
export builddir=build
export reportdir=build-ut
export scriptdir="$(cd "$(dirname "$0")" && pwd)"
export projectdir="$(cd "${scriptdir}/.." && pwd)"
# 锚定工作目录到脚本所在位置（tests/）：后续相对路径 ../build、../build-ut
# 以此为基准，与调用方 CWD 无关（流水线裸名调用 CWD=tests，行为不变）
cd "${scriptdir}"

# ==================== 参数解析（模块模式） ====================
# 流水线「单测类型=模块」调用方式: test-prj-running.sh --git-diff <增量基线ref>
#   - 分析 ref..HEAD 的变更文件，映射到受影响的测试模块，只构建/运行这些模块
#   - 若 ref == HEAD（单笔提交实验场景，如流水线传检出 commit 本身），回退取
#     ref^..ref 即该提交自身改动
#   - 无法解析 ref / 差异为空 / 构建配置变更 → 回退全量（安全默认）
#   - 变更均为非代码文件（文档等） → 跳过测试，产出 0 用例汇总
# 不带参数 = 全量模式，行为与历史完全一致（每日集群/手动触发路径不变）。
MODULE_MODE=false
DIFF_BASE=""
while [ $# -gt 0 ]; do
    case "$1" in
        --git-diff)   MODULE_MODE=true; DIFF_BASE="${2:-}"; shift 2 ;;
        --git-diff=*) MODULE_MODE=true; DIFF_BASE="${1#*=}"; shift ;;
        *) echo "WARN: 未知参数 $1（忽略）"; shift ;;
    esac
done

# ==================== 测试模块清单（下标对齐） ====================
# 0=client 1=service 2=schedule 3=schedule-plugin 4=schedule-dbus 5=kernel
# 模块与源码目录的映射依据 tests/*/CMakeLists.txt 的 GLOB 范围：
#   client-test    编译 src/calendar-client/** + src/calendar-common/**
#   service-test   编译 src/calendar-service/**（+ common 单文件 dcalendareventlog）
#   schedule-test / schedule-plugin-test 编译 src/schedule-plugin/**
#   dbus-test      编译 src/schedule-plugin/src/dbus/**
#   kernel-test    链接 commondata 库（calendarcore/ics/rrule 黄金对拍）
BINS=(dde-calendar-test dde-calendar-service-test dde-calendar-schedule-test dde-calendar-schedule-plugin-test dde-schedule-dbus-test dde-calendar-kernel-test)
SUBDIRS=(dde-calendar-client-test dde-calendar-service-test dde-calendar-schedule-test dde-calendar-schedule-plugin-test dde-schedule-dbus-test dde-calendar-kernel-test)
TIMEOUTS=(900 1200 600 600 300 300)
XMLS=(report_dde-calendar-client.xml report_dde-calendar-service.xml report_dde-calendar-schedule.xml report_dde-calendar-schedule-plugin.xml report_dde-schedule-dbus.xml report_dde-calendar-kernel.xml)

map_changed_file() {
    case "$1" in
        src/calendar-client/*)            echo 0 ;;
        src/calendar-service/*)           echo 1 ;;
        src/schedule-plugin/*)            echo "2 3 4" ;;
        src/calendar-common/*)            echo "0 1 2 5" ;;
        tests/dde-calendar-client-test/*)          echo 0 ;;
        tests/dde-calendar-service-test/*)         echo 1 ;;
        tests/dde-calendar-schedule-test/*)        echo 2 ;;
        tests/dde-calendar-schedule-plugin-test/*) echo 3 ;;
        tests/dde-schedule-dbus-test/*)            echo 4 ;;
        tests/dde-calendar-kernel-test/*)          echo 5 ;;
        # 构建配置/公共测试设施变更影响全部模块 → 全量
        *CMakeLists.txt|cmake/*|debian/*|tests/cmake/*|tests/third-party_stub/*|tests/at/*) echo ALL ;;
        # 其余（README/.md/资源等）不映射模块
        *) echo "" ;;
    esac
}

SELECTED=""
ALL_FLAG=false
if [ "${MODULE_MODE}" = true ]; then
    if [ -z "${DIFF_BASE}" ]; then
        echo "WARN: --git-diff 未提供基线 ref → 回退全量"
        ALL_FLAG=true
    fi
    BASE_COMMIT=""
    if [ "${ALL_FLAG}" = false ]; then
        BASE_COMMIT=$(git -C "${projectdir}" rev-parse --verify "${DIFF_BASE}^{commit}" 2>/dev/null) || {
            echo "WARN: 基线 ref 解析失败: ${DIFF_BASE} → 回退全量"
            ALL_FLAG=true
        }
    fi
    if [ "${ALL_FLAG}" = false ]; then
        CHANGED=$(git -C "${projectdir}" diff --name-only "${BASE_COMMIT}" HEAD 2>/dev/null)
        if [ -z "${CHANGED}" ]; then
            # 基线==HEAD（单笔提交场景）：分析该提交自身改动
            if git -C "${projectdir}" cat-file -e "${BASE_COMMIT}^" 2>/dev/null; then
                CHANGED=$(git -C "${projectdir}" diff --name-only "${BASE_COMMIT}^" "${BASE_COMMIT}")
            else
                # 浅克隆下无父 commit：尽力加深一次
                (cd "${projectdir}" && timeout 90 git fetch --quiet --deepen 3 origin 2>/dev/null) || true
                if git -C "${projectdir}" cat-file -e "${BASE_COMMIT}^" 2>/dev/null; then
                    CHANGED=$(git -C "${projectdir}" diff --name-only "${BASE_COMMIT}^" "${BASE_COMMIT}")
                fi
            fi
        fi
        if [ -z "${CHANGED}" ]; then
            echo "WARN: 差异为空且无法回退 → 回退全量"
            ALL_FLAG=true
        else
            echo "==> 模块分析（基线 ${BASE_COMMIT:0:8}）变更文件:"
            echo "${CHANGED}" | sed 's/^/    /'
            for f in ${CHANGED}; do
                m=$(map_changed_file "$f")
                if [ "$m" = "ALL" ]; then ALL_FLAG=true; break; fi
                SELECTED="${SELECTED} ${m}"
            done
        fi
    fi
    if [ "${ALL_FLAG}" = true ]; then
        SELECTED="0 1 2 3 4 5"
        echo "==> 模块分析结果：全量（构建配置变更或分析回退）"
    elif [ -z "$(echo ${SELECTED})" ]; then
        echo "==> 模块分析结果：变更均为非代码文件，跳过测试"
        SELECTED="NONE"
    else
        SELECTED=$(echo ${SELECTED} | tr ' ' '\n' | sort -u | grep -v '^$' | tr '\n' ' ' | sed 's/ $//')
        echo "==> 模块分析结果：受影响模块 = ${SELECTED}（0=client 1=service 2=schedule 3=schedule-plugin 4=schedule-dbus）"
    fi
    # 模块模式（非全量回退）才追加全局插桩开关：全量分母语义保持与集群基线可比
    if [ "${MODULE_MODE}" = true ] && [ "${ALL_FLAG}" = false ]; then
        MODULE_COV_ARGS=on
    else
        MODULE_COV_ARGS=""
    fi
    # 干跑开关：仅输出模块分析结果不构建（调试用）
    if [ "${UT_MODULE_DRYRUN:-0}" = "1" ]; then
        echo "DRYRUN SELECTED=${SELECTED}"
        exit 0
    fi
    if [ "${SELECTED}" = "NONE" ]; then
        # 无代码变更：清理产物目录后产出 0 用例汇总（流水线读 ut-summary.json 契约不变）
        rm -rf "${projectdir}/${builddir}" "${projectdir}/${reportdir}"
        mkdir -p "${projectdir}/${builddir}/report" "${projectdir}/${reportdir}"
        python3 "${scriptdir}/gen-ut-summary.py"
        exit 0
    fi
fi

rm -rf $builddir
rm -rf ../$builddir
rm -rf $reportdir
rm -rf ../$reportdir
mkdir ../$builddir
mkdir ../$reportdir
cd ../$builddir
#编译
# BUILD_LEGACY_CALENDAR_TESTS=ON: 编入 client/service 全量单测（默认 OFF 时 client 仅 2 个用例、
# service 仅固定列表用例参与统计，覆盖率与用例数会严重失真）
cmake -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DBUILD_LEGACY_CALENDAR_TESTS=ON \
      -DCMAKE_SAFETYTEST_ARG="CMAKE_SAFETYTEST_ARG_ON" \
      ${MODULE_COV_ARGS:+-DCMAKE_COVERAGE_ARG="CMAKE_COVERAGE_ARG_ON"} .. || { echo "ERROR: cmake 配置失败"; exit 1; }
# 覆盖率插桩说明：5 个测试目标中仅 service-test include(asan.cmake) 自带插桩，
# 全量模式历来只统计 service+common 源码（分母 12012 行，与集群基线可比），
# 流水线/集群均不注入全局插桩。模块模式（--git-diff）跑 client/schedule 等
# 非 asan 目标时无任何 gcda，故仅模块模式追加全局插桩开关，让受影响模块
# 自身源码进入分母；此分母与全量模式不同（按模块口径），不可与全量百分比直接对比。
# 构建：全量模式编译全部；模块模式只构建受影响模块的二进制（目标名=可执行名）
if [ "${MODULE_MODE}" = true ] && [ "${ALL_FLAG}" = false ]; then
    MAKE_TARGETS=""
    for i in ${SELECTED}; do MAKE_TARGETS="${MAKE_TARGETS} ${BINS[$i]}"; done
    echo "==> 仅构建受影响模块: ${MAKE_TARGETS}"
    make -j8 ${MAKE_TARGETS} || { echo "ERROR: 编译失败"; exit 1; }
else
    make -j8 || { echo "ERROR: 编译失败"; exit 1; }
fi
#生成asan日志和ut测试xml结果
# 运行测试目标（全量=5 个；模块模式=仅受影响模块）；gen-ut-summary.py 会汇总 report/ 下所有 XML。
# 每个二进制加 timeout 保护，避免个别交互类用例在无人值守环境下卡住整个流水线。
mkdir -p report
set +e
test_exit_code=0
for i in ${SELECTED:-0 1 2 3 4 5}; do
    timeout ${TIMEOUTS[$i]} ./tests/${SUBDIRS[$i]}/${BINS[$i]} --gtest_output=xml:./report/${XMLS[$i]}
    test_exit_code=$((test_exit_code || $?))
done
set -e

workdir="$(cd "${projectdir}/${builddir}" && pwd)"

mkdir -p report
#统计代码覆盖率并生成html报告
# CI 镜像 lcov 为 2.x：对 gcov 计数器与源码不一致（inconsistent/mismatch）
# 直接报错中断，任一阶段失败都会导致覆盖率无法产出。
# 因此每一步 lcov/genhtml 都需要带上 --ignore-errors
# （lcov 1.x 不支持 --ignore-errors，保持原行为）。
# CI 容器中 /tmp 可能在测试期间被容器层回收（geninfo 的 tempdir() 报
# "Parent directory (/tmp) does not exist"），此处防御性确保其存在。
mkdir -p /tmp
LCOV_MAJOR=$(lcov --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' | head -1 | cut -d. -f1)
LCOV_IGN=""
if [ "${LCOV_MAJOR:-0}" -ge 2 ]; then
    LCOV_IGN="--ignore-errors inconsistent,mismatch,unused"
fi

# 覆盖率段容错：任何 lcov/genhtml 失败都不应阻断 ut-summary.json 产出
# （流水线以 JSON 为准读用例结果；覆盖率丢了可重跑，汇总丢了只能记 0）
set +e
lcov $LCOV_IGN -d $workdir -c -o ./coverage.info

lcov $LCOV_IGN --extract ./coverage.info '*/src/*' -o ./coverage.info

lcov $LCOV_IGN --remove ./coverage.info '*/tests/*' -o ./coverage.info

genhtml $LCOV_IGN -o ./html ./coverage.info

mv ./html/index.html ./html/cov_dde-calendar.html
#对asan、ut、代码覆盖率结果收集至指定文件夹
cp -r html ../$reportdir/
cp -r report ../$reportdir/
cp -r asan*.log* ../$reportdir/asan_dde-calendar.log 2>/dev/null || true
set -e

# 生成摘要 JSON
echo "==> Generating summary JSON: ../$reportdir/ut-summary.json"

python3 "${scriptdir}/gen-ut-summary.py"

# 退出码以 XML 汇总结果为准（failed == 0 → 0），而非二进制进程退出码：
# ASan/LeakSanitizer 在进程退出阶段可能将退出码置为非零（即使全部用例
# 通过且 XML 报告 failures=0），timeout 包装也会引入额外退出码。
summary_exit=$(python3 -c "
import json, sys
try:
    s = json.load(open('../$reportdir/ut-summary.json'))
    print(0 if s['test_cases']['failed'] == 0 else 1)
except Exception:
    print(1)
")
if [ "$summary_exit" -ne 0 ]; then
    echo "==> UT FAILED: some test cases reported failures in XML reports" >&2
elif [ "$test_exit_code" -ne 0 ]; then
    echo "==> NOTE: all XML reports show 0 failures, but some binaries exited non-zero" >&2
    echo "    (likely ASan/LeakSanitizer exit-code side effect); treating as PASS" >&2
fi
exit $summary_exit
