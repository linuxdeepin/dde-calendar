// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "environments.h"
#include "calendarmainwindow.h"
#include "exportedinterface.h"
#include "configsettings.h"
#include "accessible/accessible.h"
#include "tabletconfig.h"
#include "schedulemanager.h"
#include "commondef.h"
#include "logger.h"
#include "calendarmanage.h"
#include "lunarmanager.h"
#include "constants.h"
#include "calendarglobalshortcut.h"
#include "dialog/scheduledlg.h"
#include "accountmanager.h"

#include <DApplication>
#include <DLog>
#include <DGuiApplicationHelper>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusInterface>
#include <QDBusServiceWatcher>
#include <QTimer>
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <QPointer>

DWIDGET_USE_NAMESPACE
DCORE_USE_NAMESPACE

static constexpr int LUNAR_INFO_READY_TIMEOUT_MS = 800;

int main(int argc, char *argv[])
{
    // 日志处理要放在app之前，否则QApplication内部可能进行了日志打印，导致环境变量设置不生效
    CalendarLogger("org.deepin.dde.calendar.client");

    // qCDebug(ClientLogger) << "Starting dde-calendar application";
    //在root下或者非deepin/uos环境下运行不会发生异常，需要加上XDG_CURRENT_DESKTOP=Deepin环境变量；
    if (!QString(qgetenv("XDG_CURRENT_DESKTOP")).toLower().startsWith("deepin")) {
        // qCInfo(ClientLogger) << "Setting XDG_CURRENT_DESKTOP to Deepin environment";
        setenv("XDG_CURRENT_DESKTOP", "Deepin", 1);
    }
    QGuiApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication::setAttribute(Qt::AA_ForceRasterWidgets, true);
    //适配deepin-turbo启动加速
    DApplication *app = nullptr;
#if(DTK_VERSION < DTK_VERSION_CHECK(5,4,0,0))
    app = new DApplication(argc, argv);
#else
    app = DApplication::globalApplication(argc, argv);
#endif

    app->setAutoActivateWindows(true);
    //如果dtk版本为5.2.0.1以上则使用新的dtk接口
#if (DTK_VERSION > DTK_VERSION_CHECK(5, 2, 0, 1))
    //设置为-1将永久等待
    DGuiApplicationHelper::setSingleInstanceInterval(-1);
#endif

    // 提前解析命令行参数（在单实例检查前），以便第二实例能转发 --quick-add 请求
    QCommandLineParser _commandLine;
    _commandLine.addHelpOption();
    _commandLine.addVersionOption();
    _commandLine.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    _commandLine.addOption(QCommandLineOption("quick-add", QApplication::translate("CalendarWindow", "Quick add a new event")));
    _commandLine.parse(QCoreApplication::arguments());
    bool quickAdd = _commandLine.isSet("quick-add");

    // --quick-add is an independent transient instance. It must not claim the
    // main application's single-instance key, otherwise a cold quick-add window
    // blocks normal calendar startup and the main window/legacy D-Bus object.
    const QString singleInstanceKey = quickAdd
        ? QStringLiteral("dde-calendar-quick-add")
        : app->applicationName();
    const QDBusConnection sessionBus = QDBusConnection::sessionBus();
    const bool mainInstanceRunning = quickAdd
        && sessionBus.interface()
        && sessionBus.interface()->isServiceRegistered(QStringLiteral("com.deepin.Calendar"))
        && sessionBus.interface()->isServiceRegistered(QStringLiteral("org.deepin.calendar.Shortcut"));
    if (mainInstanceRunning) {
        // The main window already owns both services. Forward quick-add to it
        // and do not create a second transient quick-add instance.
        qCInfo(ClientLogger) << "Forwarding --quick-add to running main calendar instance";
        QDBusMessage msg = QDBusMessage::createMethodCall(
            "org.deepin.calendar.Shortcut", "/org/deepin/calendar/Shortcut",
            "org.deepin.calendar.Shortcut", "Activate");
        sessionBus.call(msg, QDBus::NoBlock);
        return 0;
    }
    if (DGuiApplicationHelper::setSingleInstance(singleInstanceKey, DGuiApplicationHelper::UserScope)) {
        // qCDebug(ClientLogger) << "Initializing application as single instance";

        app->setOrganizationName("deepin");
        app->setApplicationName("dde-calendar");
        app->loadTranslator();
        qCInfo(ClientLogger) << "Application initialized with name: dde-calendar, version:" << VERSION;
#ifdef QT_DEBUG
        // 在开发调试时使用项目内的翻译文件
        auto tf = "../translations/dde-calendar_zh_CN";
        // qCDebug(ClientLogger) << "load translate" << tf;
        QTranslator translator;
        translator.load(tf);
        app->installTranslator(&translator);
#endif
        app->setApplicationVersion(VERSION);
        // meta information that necessary to create the about dialog.
        app->setProductName(QApplication::translate("CalendarWindow", "Calendar"));
        QIcon t_icon = QIcon::fromTheme("dde-calendar");
        app->setProductIcon(t_icon);
        app->setApplicationDescription(QApplication::translate("CalendarWindow", "Calendar is a tool to view dates, and also a smart daily planner to schedule all things in life. "));
        app->setApplicationAcknowledgementPage("https://www.deepin.org/acknowledgments/dde-calendar");
        //处理命令行参数（含 --help/--version 退出）
        _commandLine.process(*app);

        app->setAutoActivateWindows(true);

        // Initialize logging system
        CalendarLogger::initLogger();

        bool isOk = false;
        int viewtype = CConfigSettings::getInstance()->value("base.view").toInt(&isOk);
        if (!isOk)
            viewtype = 2;

        QDBusConnection dbus = QDBusConnection::sessionBus();
        if (!quickAdd) {
            // Only the normal calendar instance owns the main service identity.
            if (!dbus.registerService("com.deepin.Calendar")) {
                qCWarning(ClientLogger) << "Failed to register DBus service:" << dbus.lastError().message();
            }
        }

        // 注册全局快捷键 DBus 服务（无论快速添加模式还是正常启动模式都注册）
        CalendarGlobalShortcut globalShortcut;
        if (!globalShortcut.registerService()) {
            qCWarning(ClientLogger) << "Failed to register global shortcut DBus service";
        }

        // If a transient --quick-add instance owns the shortcut service when
        // the main window starts, take it over once that instance exits.
        QDBusServiceWatcher shortcutWatcher(
            QStringLiteral("org.deepin.calendar.Shortcut"),
            dbus,
            QDBusServiceWatcher::WatchForUnregistration,
            app);
        QObject::connect(&shortcutWatcher, &QDBusServiceWatcher::serviceUnregistered,
                         app, [&globalShortcut]() {
            globalShortcut.registerService();
        });

        if (quickAdd) {
            // 快速添加模式：不创建主窗口，立即弹出独立日程对话框，账户数据由弹窗异步刷新
            qCInfo(ClientLogger) << "Quick add mode: creating schedule dialog without main window";
            gAccountManager->resetAccount();

            QObject::connect(&globalShortcut, &CalendarGlobalShortcut::activated, app, [app]() {
                static QPointer<CScheduleDlg> quickDlg;
                if (quickDlg) {
                    quickDlg->raise();
                    quickDlg->activateWindow();
                    return;
                }
                quickDlg = new CScheduleDlg(1, nullptr, false);
                quickDlg->setQuickAddMode();
                QDateTime beginTime(QDate::currentDate(), QTime::currentTime());
                quickDlg->setDate(beginTime);
                quickDlg->setAttribute(Qt::WA_DeleteOnClose);
                QObject::connect(quickDlg.data(), &QDialog::finished, app, [app]() {
                    app->quit();
                });
                quickDlg->show();
            });

            // 冷启动立即触发一次快速添加；外部 D-Bus Activate 请求由上面的连接处理，
            // 防重入逻辑会复用已有弹窗，不等待账户数据返回。
            QTimer::singleShot(0, app, [&globalShortcut]() {
                emit globalShortcut.activated();
            });

            return app->exec();
        }

        //为了与老版本配置兼容
        Calendarmainwindow ww(viewtype - 1);
        ExportedInterface einterface(&ww);
        einterface.registerAction("CREATE", "create a new schedule");
        einterface.registerAction("VIEW", "check a date on calendar");
        einterface.registerAction("QUERY", "find a schedule information");
        einterface.registerAction("CANCEL", "cancel a schedule");
        qCDebug(ClientLogger) << "DBus actions registered: CREATE, VIEW, QUERY, CANCEL";

        if (!dbus.registerObject("/com/deepin/Calendar", &ww)) {
            qCWarning(ClientLogger) << "Failed to register DBus object:" << dbus.lastError().message();
        }

      // 主窗口模式下：快捷键触发时调用主窗口的快速添加槽
      QObject::connect(&globalShortcut, &CalendarGlobalShortcut::activated, &ww,
                       [&ww]() {
           QMetaObject::invokeMethod(&ww, "slotQuickAddSchedule", Qt::QueuedConnection);
       });

        ww.slotTheme(DGuiApplicationHelper::instance()->themeType());
        //中文环境下等待预取的农历数据就绪后再显示窗口，避免首帧无农历、
        //数据返回后再补画；超时兜底保证服务异常时窗口仍能及时显示。
        if (CalendarManager::getInstance()->getShowLunar()) {
            // The callback is intentionally idempotent. The window context
            // removes the connection when it is destroyed, so no local
            // connection handle needs to be captured by reference.
            auto showOnce = [&ww]() {
                if (!ww.isVisible())
                    ww.show();
            };
            QTimer::singleShot(LUNAR_INFO_READY_TIMEOUT_MS, &ww, showOnce);

            int defaultViewIndex = viewtype - 1;
            if (defaultViewIndex < DDECalendar::CalendarYearWindow
                || defaultViewIndex > DDECalendar::CalendarDayWindow) {
                defaultViewIndex = DDECalendar::CalendarMonthWindow;
            }
            const QDate selectedDate = CalendarManager::getInstance()->getSelectDate();
            QDate requiredStart = selectedDate;
            QDate requiredEnd = selectedDate;
            switch (defaultViewIndex) {
            case DDECalendar::CalendarYearWindow:
                requiredStart = QDate(selectedDate.year(), 1, 1);
                requiredEnd = QDate(selectedDate.year(), 12, 31);
                break;
            case DDECalendar::CalendarMonthWindow: {
                const QVector<QDate> monthDates =
                    CalendarManager::getInstance()->getMonthDate(selectedDate.year(), selectedDate.month());
                requiredStart = monthDates.first();
                requiredEnd = monthDates.last();
                break;
            }
            case DDECalendar::CalendarWeekWindow: {
                const QVector<QDate> weekDates = CalendarManager::getInstance()->getWeekDate(selectedDate);
                requiredStart = weekDates.first();
                requiredEnd = weekDates.last();
                break;
            }
            case DDECalendar::CalendarDayWindow:
                break;
            default:
                break;
            }

            if (gLunarManager->hasHuangLiRange(requiredStart, requiredEnd)) {
                showOnce();
            } else {
                QObject::connect(gLunarManager, &LunarManager::lunarInfoReady,
                                 &ww, [showOnce, requiredStart, requiredEnd](const QDate &startDate,
                                                                              const QDate &endDate) {
                    if (startDate <= requiredStart && endDate >= requiredEnd) {
                        showOnce();
                    }
                }, Qt::QueuedConnection);
            }
        } else {
            ww.show();
        }

        // Defer account data loading to event loop for faster startup
        QMetaObject::invokeMethod(gAccountManager, &AccountManager::resetAccount,
                                   Qt::QueuedConnection);

        qCInfo(ClientLogger) << "dde-calendar application started successfully";
        return app->exec();
    }
    // 第二实例：--quick-add 转发给已运行的实例。若主窗口已存在，则通过快捷键服务
    // 触发主窗口的独立快速添加；若不存在，由已运行的快速添加实例复用弹窗。
    if (quickAdd) {
        const QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.interface()
            && bus.interface()->isServiceRegistered(QStringLiteral("org.deepin.calendar.Shortcut"))) {
            qCInfo(ClientLogger) << "Forwarding --quick-add to running instance";
            QDBusMessage msg = QDBusMessage::createMethodCall(
                "org.deepin.calendar.Shortcut", "/org/deepin/calendar/Shortcut",
                "org.deepin.calendar.Shortcut", "Activate");
            bus.call(msg, QDBus::NoBlock);
        } else {
            qCWarning(ClientLogger) << "Quick-add shortcut service is not registered; ignoring duplicate launch";
        }
    }
    return 0;
}
