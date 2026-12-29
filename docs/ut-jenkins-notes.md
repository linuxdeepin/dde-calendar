# UT 在 Jenkins 上运行的常见问题与编写注意事项

> 适用范围：dde-calendar（Gerrit-unittest-check 流水线）单元测试的编写与 CI 运行。
> 本文所有条目均来自 2026-12 实际踩坑案例，每条可直接对应到具体构建号或提交。

---

## 一、Jenkins 上运行 UT 的常见问题

### 1. 投递阶段

| 问题 | 现象 | 原因与处理 |
| --- | --- | --- |
| 项目名路由错误 | 构建秒败于"获取代码"阶段，clone 报 403 | gerrit 上本项目以**裸名 `dde-calendar`** 托管（与 deepin-mail、base/systemd 同惯例）。带 `linuxdeepin/` 前缀投递会被仓库来源推断路由到 `http://gerrit.uniontech.com/linuxdeepin/dde-calendar.git` → 403。诊断手法：查相邻健康构建（clone URL 段）对比 |
| refspec 不可达 | clone/checkout 失败 | GitHub 项目的 refspec commitid 必须在 upstream 可达（fork 上未合入的 commit 不可达；PR 合入后的 squash commit 可以） |
| 同 commit 去重 | 投递后不执行 | 流水线按 commitid 去重，重复投递需带 `unit_test_ignore_processed: "true"` |
| 编译依赖缺失 | 死在 pbuilder-satisfydepends | 用 `--vars` 覆盖 apt 源（`ppa/dde-snipe` 池最新），注意 alternative 依赖（`a \| b`）策略的限制 |

### 2. 运行环境

| 问题 | 现象 | 案例与处理 |
| --- | --- | --- |
| **XDG 配置目录不可写/不存在** | SQLite 大面积 `database not open`，本地绿 CI 红 | `getDBPath()` = `$XDG_CONFIG_HOME/deepin/dde-calendar-service` 在 CI 容器上打开失败，且失败连接按连接名缓存后**不再重试打开**（`DDataBase::dbOpen` 复用分支从不调用 `open()`）。开发机能通过是因为目录早已存在。修复见[三、封闭化](#三测试环境封闭化hermetic) |
| /tmp 直接建库失败 | sqlite open 新建 .db 报错（本地通过） | CI 节点环境差异（#1896/#1899 的 `Success_InitData`）。数据库文件放 `QTemporaryDir` 内（保证可写 + RAII 清理） |
| 无图形会话 | 弹窗用例挂死拖垮全量 timeout；paint/focus/animation 崩溃（PC=0 段错误） | `QT_QPA_PLATFORM=offscreen`；对话框 `exec` 必须桩化。**QMenu 需同时桩 `exec()` 与 `exec(QPoint, QAction*)` 两个重载**，只桩无参版本右键菜单用例照样挂死 |
| 无 session bus | DBus 调用每用例阻塞 ~700ms 超时；嵌套异步回调静默丢失 | 桩 `callWithArgumentList` / sessionBus 无效连接；真实总线依赖走 BusGuard + `GTEST_SKIP` 优雅降级 |
| lcov 版本差异 | inconsistent/mismatch 直接中断 | CI 镜像 lcov 2.x 需要 `--ignore-errors`（本地 lcov 1.x 不能加该参数，脚本需版本门控） |
| /tmp 被容器回收 | geninfo 报 `Parent directory (/tmp) does not exist`，覆盖率记 0 | 采集前防御性 `mkdir -p /tmp` |

### 3. 结果统计

| 问题 | 说明 |
| --- | --- |
| 覆盖率口径不可直接对比 | 集群只统计插桩目标覆盖的源（dde-calendar 口径 = service+common 约 12081 行）；本地全口径（client/service/common/schedule-plugin 约 45k 行）数字更大。lcov 1.x/2.x 对头文件重复行的去重语义也不同——每个数字只在自身口径内自洽 |
| 构建成功 ≠ 用例全过 | 构建结果 SUCCESS 但 ut-summary `failed > 0` 仍判失败（退出码以 XML 汇总为准） |
| 排查关键字 | `403`（gerrit 权限/镜像路径）、`database not open`（XDG/目录不可写）、`Unexpected reply signature`（本地构造 DBus 消息解组失败）、`无可用覆盖率数据`（聚合阶段无 real.info）、`lcov inconsistent`（版本门控缺失） |

实际案例对照：

| 构建号 | 检出 commit | 结果 | 行覆盖 | 用例 | 说明 |
| --- | --- | --- | --- | --- | --- |
| #1894/#1895 | — | FAILURE | — | — | 带前缀投递，gerrit 镜像 403 |
| #1896 | 82f6981f | SUCCESS | 73.2% | 5033 中 35 失败 | XDG 目录不可写（第一轮） |
| #1899 | f5a7aec1 | SUCCESS | 74.8% | 5033 中 1 失败 | 封闭化修复后（剩 /tmp 建库问题） |

---

## 二、写 UT 的注意事项

### 1. 环境封闭化（hermetic）——最重要

- **本地绿 ≠ CI 绿**：开发机残留的账户库、配置文件、已装服务会让用例"假通过"。夹具必须自建所需环境。
- DB 类测试的标准做法：夹具 `SetUp` 里 `qputenv("XDG_CONFIG_HOME", 临时目录)` + `QDir().mkpath(getDBPath())`（产品代码通常不创建父目录），`TearDown` 恢复原值。
- 需要种子数据的**显式插入**且 NOT NULL 字段齐全（如 accountManager 表的 `dBusPath`/`dBusInterface`）。
- 时间用**动态未来日期**（固定日期是时间炸弹——2026-12 中旬 6 个 GetNewInfo 用例集体过期爆雷）；布局断言钉死尺寸，不依赖字体度量。
- **hostile 环境模拟法**：把 `XDG_CONFIG_HOME` 指向只读目录即可在本地 1:1 复现 CI 失败——新用例建议过一遍。

### 2. 离屏（offscreen）安全

- 测试入口统一 `qputenv("QT_QPA_PLATFORM", "offscreen")`；不 `show()`、不弹窗、不碰焦点/动画。
- 对话框 `exec` 必须桩化（dialog_stub）。**QMenu 需同时桩 `exec()` 与 `exec(QPoint, QAction*)`**，只桩无参版本右键菜单用例会挂死。
- 确实无法桩化的 paint/popup/focus 用例才 `GTEST_SKIP`，且**守卫只包住必要用例**——整文件守卫会把纯逻辑用例也跳掉（yearscheduleview 曾 28 处守卫，收窄后 21 个用例离屏直跑）。
- headless 守卫辅助函数模式：`headlessQpaPlatform()` 判断 `QT_QPA_PLATFORM` 为 offscreen/minimal。

### 3. DBus 相关

- 优先离屏桩路径：桩 `QDBusAbstractInterface::callWithArgumentList` / sessionBus 无效连接。
- 直调 `slotCallFinished` 必须给 **watcher** 调 `setCallbackFunc`（分发器只读 watcher 级回调）；链式刷新使用的成员（如 `m_priParams`）需预置，否则空指针段错误。
- 本地构造的 `QDBusMessage` 签名为空 → `argumentAt` 解组返回默认值（QString 为空串、bool 走签名错误）——**依赖真实负载的断言离屏测不了**，只能走总线模式（BusGuard 注册 mock 服务，无总线时自动跳过）。
- `QSignalSpy` 记不到未注册元类型的信号——信号计数用 `connect` + lambda（直连同步）。
- 嵌套 DBus 回调经事件循环异步投递，无事件泵时丢失——这类用例**必须连跑 3 遍验证稳定性，不稳就桩化或删除**。

### 4. 数据库

- 项目惯例：`QTemporaryDir` + 真实 QSQLITE，**不对数据库层打桩**。
- 连接名全局注册：失败连接按名缓存后不再重试打开；每用例用唯一 DB 路径，必要时 `cleanupConnection`。
- sqlite 打开前**父目录必须存在**（产品代码通常不 mkpath），夹具负责补齐。

### 5. 稳定性与工程化

- 新用例连跑 2-3 遍确认确定性；引入新夹具时同步跑一遍 hostile 环境（只读 XDG）验证。
- 新测试文件在下一次 cmake configure 后才被 GLOB 捕获（构建中途新建文件会被 AUTOMOC 重扫捕获——因此**必须保证任意时刻可编译**，否则流水线直接编译失败）。
- stub 打桩、QSqlDatabase 连接名、环境变量都是**进程级**的，上一用例的残留会污染下一用例——TearDown 恢复/重置。
- ODR：同一测试目标内禁止同名不同布局的测试替身类（plugin-test 的 test_helpers.h 与本目录 mock 曾因链接器折叠同名符号导致构造/析构踩内存——PC=0 段错误的真实根因）。替身类放本目标专用头文件。
- 产品代码缺陷导致套件被禁时，修复后**必须解除跳过并让用例跑起来**（如 schedulebasetask 析构条件反写修复 + 解禁 20 用例）。

---

## 三、测试环境封闭化（hermetic）代码模板

```cpp
// 夹具 SetUp：把 XDG_CONFIG_HOME 指向套件独立的临时目录
void SetUp() override
{
    // DB 路径经 getDBPath() = $XDG_CONFIG_HOME/deepin/dde-calendar-service，
    // CI 容器上默认配置目录不可写会导致 SQLite prepare 失败
    m_origXdg = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    // sqlite 打开前父目录必须存在（产品代码不建目录）
    QDir().mkpath(getDBPath());

    // ... 构造被测对象 ...
}

void TearDown() override
{
    // ... 清理 ...
    if (m_origXdg.isEmpty()) {
        qunsetenv("XDG_CONFIG_HOME");
    } else {
        qputenv("XDG_CONFIG_HOME", m_origXdg);
    }
}
```

成员声明：`QTemporaryDir dir; QByteArray m_origXdg;`

---

## 四、覆盖率口径说明

| 口径 | 分母 | 当前数字 | 说明 |
| --- | --- | --- | --- |
| 集群（Jenkins ut-summary） | 约 12081 行（service+common 插桩目标） | 74.8% | 流水线门禁口径，lcov 2.x |
| 本地全口径 | 约 45288 行（全部 4 模块源码） | 80.1% | 本地 build-cov 全插桩，lcov 1.x |

两者分母与去重语义不同，**数字不可直接对比**；汇报时需注明口径。本地测量方法：`build-cov` 目录（`CMAKE_COVERAGE_ARG=ON`）增量编译 → 清 `*.gcda` → 跑全部测试二进制 → `lcov -d . -c` + extract `*/src/*` + remove `*/tests/*`。
