# SPDX-FileCopyrightText: 2021-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: LGPL-3.0-or-later
utdir=build-ut
rm -r $utdir
rm -r ../$utdir
mkdir ../$utdir
cd ../$utdir

cmake -DCMAKE_BUILD_TYPE=Debug ..
make -j16

./tests/dde-calendar-client-test/dde-calendar-test --gtest_output=xml:./report/report_calendar_client.xml
./tests/dde-calendar-service-test/dde-calendar-service-test --gtest_output=xml:./report/report_calendar_service.xml

workdir=$(cd ../$(dirname $0)/$utdir; pwd)

mkdir -p report
# CI 镜像 lcov 为 2.x：对 gcov 计数器与源码不一致（inconsistent/mismatch）
# 直接报错中断，任一阶段失败都会导致覆盖率无法产出。
# 因此每一步 lcov/genhtml 都需要带上 --ignore-errors
# （lcov 1.x 不支持 --ignore-errors，保持原行为）。
LCOV_MAJOR=$(lcov --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' | head -1 | cut -d. -f1)
LCOV_IGN=""
if [ "${LCOV_MAJOR:-0}" -ge 2 ]; then
    LCOV_IGN="--ignore-errors inconsistent,mismatch,unused"
fi

lcov $LCOV_IGN -d $workdir -c -o ./report/coverage.info

lcov $LCOV_IGN --extract ./report/coverage.info '*/calendar-basicstruct/*' '*/src/calendar-client/*' '*/src/calendar-service/*' '*/src/schedule-plugin/*' -o ./report/coverage.info
lcov $LCOV_IGN --remove ./report/coverage.info '*/tests/*' -o  ./report/coverage.info

genhtml $LCOV_IGN -o ./report ./report/coverage.info

exit 0