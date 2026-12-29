// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "scheduledlg.h"
#include "schedulectrldlg.h"
#include "scheduledatamanage.h"
#include "timeedit.h"
#include "constants.h"
#include "cscheduleoperation.h"
#include "cdynamicicon.h"
#include "configsettings.h"
#include "accountmanager.h"
#include "units.h"
#include "commondef.h"
#include "dcaldavaccountstatus.h"
#include "dcaldavprofile.h"


#include <DFontSizeManager>
#include <DGuiApplicationHelper>
#include <DRadioButton>
#include <DLabel>
#include <DMessageManager>

#include <QAbstractButton>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QShortcut>
#include <QVBoxLayout>
#include <QKeyEvent>
#include <QPointer>
#include <QTimer>

const int  dialog_width = 468;      //对话框宽度
static const char *kQuickAddLastAccountKey = "quickadd.lastAccountID";
constexpr int kDateTimeColumnGap = 8;
constexpr int kDateTimeRowGap = 6;
constexpr int kDateEditWidth = 210;
constexpr int kTimeEditWidth = 150;

DGUI_USE_NAMESPACE
CScheduleDlg::CScheduleDlg(int type, QWidget *parent, const bool isAllDay)
    : DCalendarDDialog(parent)
    , m_createAllDay(isAllDay)
{
    qCDebug(ClientLogger) << "CScheduleDlg::CScheduleDlg, type:" << type << "isAllDay:" << isAllDay;
    setContentsMargins(0, 0, 0, 0);
    m_type = type;
    initUI();
    initConnection();
    setTabFouseOrder();
    slotAccountUpdate();

    if (type == 1) {
        qCDebug(ClientLogger) << "Setting up new event dialog";
        setTitle(tr("New Event"));
        m_beginDateEdit->setDate(QDate::currentDate());
        int hours = QTime::currentTime().hour();
        int minnutes = QTime::currentTime().minute() % DDECalendar::QuarterOfAnhourWithMinute;

        if (minnutes != 0) {
            minnutes = QTime::currentTime().minute() / DDECalendar::QuarterOfAnhourWithMinute *
                       DDECalendar::QuarterOfAnhourWithMinute + DDECalendar::QuarterOfAnhourWithMinute;
        }
        m_beginTimeEdit->setTime(QTime(hours, minnutes));
        m_endDateEdit->setDate(QDate::currentDate());
        m_endTimeEdit->setTime(QTime(hours, minnutes).addSecs(3600));
    } else {
        qCDebug(ClientLogger) << "Setting up edit event dialog";
        setTitle(tr("Edit Event"));
    }
    setFixedSize(dialog_width, 591);

}

CScheduleDlg::~CScheduleDlg()
{
    qCDebug(ClientLogger) << "CScheduleDlg::~CScheduleDlg";
}

void CScheduleDlg::setQuickAddMode()
{
    qCDebug(ClientLogger) << "CScheduleDlg::setQuickAddMode";
    m_isQuickAdd = true;
    setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint | Qt::Dialog);
    m_quickAddFocusPending = true;
}

void CScheduleDlg::setData(const DSchedule::Ptr &info)
{
    qCDebug(ClientLogger) << "Setting schedule data for editing:" << (info ? info->summary() : "null");
    m_scheduleDataInfo = info;

    if (m_type == 1) {
        //如果为新建则设置为提示信息
        m_textEdit->setPlaceholderText(info->summary());
        m_accountItem = gAccountManager->getLocalAccountItem();
        qCDebug(ClientLogger) << "New schedule mode, using local account";
    } else {
        //如果为编辑则显示
        m_textEdit->setPlainText(info->summary());
        //光标移动到文末
        m_textEdit->moveCursor(QTextCursor::End, QTextCursor::MoveAnchor);
        m_accountItem = gAccountManager->getAccountItemByScheduleTypeId(info->scheduleTypeID());
        qCDebug(ClientLogger) << "Edit mode, using account type:" << info->scheduleTypeID();
        //编辑状态下帐户不可切换，因此将帐户选择框置灰
        m_accountComBox->setEnabled(false);
    }

    if (m_accountItem && m_accountItem->getAccount()) {
        qCDebug(ClientLogger) << "Updating account and type selection for account:" << m_accountItem->getAccount()->accountName();
        //更新帐户下拉框和类型选择框
        const int accountIndex = m_accountComBox->findData(m_accountItem->getAccount()->accountID());
        m_accountComBox->setCurrentIndex(accountIndex);
        m_typeComBox->updateJobType(m_accountItem);
        if (m_type == 0) {
            getButtons()[1]->setEnabled(canWriteCurrentCalDavCollection());
        } else {
            setOkBtnEnabled();
        }
    } else {
        qCWarning(ClientLogger) << "No account found, falling back to local account";
        m_accountItem = gAccountManager->getLocalAccountItem();
    }

    if (m_scheduleDataInfo) {
        qCDebug(ClientLogger) << "Setting job type number from schedule data";
        m_typeComBox->setCurrentJobTypeNo(m_scheduleDataInfo->scheduleTypeID());
    }

    const QDateTime displayStart = info->allDay() ? info->dtStart() : info->dtStart().toLocalTime();
    const QDateTime displayEnd = info->allDay() ? info->dtEnd() : info->dtEnd().toLocalTime();
    m_beginDateEdit->setDate(displayStart.date());
    m_beginTimeEdit->setTime(displayStart.time());
    m_endDateEdit->setDate(displayEnd.date());
    m_endTimeEdit->setTime(displayEnd.time());
    m_allDayCheckbox->setChecked(info->allDay());
    m_endRepeatDate->setMinimumDate(displayStart.date());

    m_currentDate = info->dtStart();
    m_EndDate = info->dtEnd();

    updateEndTimeListAndTimeDiff(m_currentDate, m_EndDate);
    slotallDayStateChanged(info->allDay());

    if (info->lunar()) {
        qCDebug(ClientLogger) << "Setting lunar calendar mode";
        m_lunarRadioBtn->click();
    } else {
        qCDebug(ClientLogger) << "Setting solar calendar mode";
        m_solarRadioBtn->click();
    }

    //根据是否为农历更新重复选项
    updateRepeatCombox(info->lunar());
    initRmindRpeatUI();
    setShowState(info->lunar());
}

void CScheduleDlg::setDate(const QDateTime &date)
{
    qCDebug(ClientLogger) << "CScheduleDlg::setDate, date:" << date;
    m_currentDate = date;
    if (m_isQuickAdd) {
        // 快速添加模式：向上取整到下一半点或整点
        int hours = date.time().hour();
        int minutes = date.time().minute();
        if (minutes == 0) {
            // 已经是整点，保持不变
        } else if (minutes <= 30) {
            minutes = 30;
        } else {
            minutes = 0;
            hours += 1;
        }
        if (hours >= 24) {
            m_currentDate.setTime(QTime(0, 0));
            m_currentDate = m_currentDate.addDays(1);
        } else {
            m_currentDate.setTime(QTime(hours, minutes));
        }
    } else {
        // 原有逻辑：取15的整数倍
        int hours = date.time().hour();
        int minnutes = 0;
        //取15的整数倍
        minnutes = date.time().minute() / DDECalendar::QuarterOfAnhourWithMinute *
                   DDECalendar::QuarterOfAnhourWithMinute;
        //如果有余数则添加15分钟
        minnutes = minnutes + (date.time().minute() % DDECalendar::QuarterOfAnhourWithMinute == 0 ? 0 : 15);
        if (minnutes == 60) {
            if (hours + 1 == 24) {
                qCDebug(ClientLogger) << "Minute is 60, hour is 23, rolling over to next day";
                m_currentDate.setTime(QTime(0, 0));
                m_currentDate = m_currentDate.addDays(1);
            } else {
                qCDebug(ClientLogger) << "Minute is 60, incrementing hour";
                m_currentDate.setTime(QTime(hours + 1, 0));
            }
        } else {
            m_currentDate.setTime(QTime(hours, minnutes));
        }
    }
    m_beginDateEdit->setDate(m_currentDate.date());
    m_beginTimeEdit->setTime(m_currentDate.time());

    QDateTime datetime = m_currentDate.addSecs(3600);
    m_EndDate = datetime;
    m_endDateEdit->setDate(datetime.date());
    m_endTimeEdit->setTime(m_EndDate.time());
    m_endRepeatDate->setMinimumDate(date.date());
    updateEndTimeListAndTimeDiff(m_currentDate, m_EndDate);
    setShowState(false);
}

void CScheduleDlg::setAllDay(bool flag)
{
    qCDebug(ClientLogger) << "CScheduleDlg::setAllDay, flag:" << flag;
    m_allDayCheckbox->setChecked(flag);
}

/**
 * @brief CScheduleDlg::clickOkBtn      对话框确定按钮处理
 * @return              返回true表示隐藏对话框  false表示不隐藏对话框
 */
bool CScheduleDlg::clickOkBtn()
{
    qCDebug(ClientLogger) << "CScheduleDlg::clickOkBtn";
    const bool editingExistingSchedule = m_type == 0;
    if (m_accountItem.isNull() || !m_accountItem->isCanSyncShedule()
        || (editingExistingSchedule && !canWriteCurrentCalDavCollection())) {
        qCWarning(ClientLogger) << "Cannot save an existing schedule for the current read-only account or collection.";
        return false;
    }
    return selectScheduleType();
}

/**
 * @brief CScheduleDlg::selectScheduleType
 * 选择日程类型
 * @return 是否可关闭弹窗
 */
bool CScheduleDlg::selectScheduleType()
{
    qCDebug(ClientLogger) << "CScheduleDlg::selectScheduleType";
    if (m_typeComBox->isEditable() && m_accountItem && m_accountItem->getAccount()
        && m_accountItem->getAccount()->accountType() == DAccount::Account_CalDav) {
        qCWarning(ClientLogger) << "Cannot create a schedule type for a CalDAV account.";
        return false;
    }
    //编辑状态，需要创建日程
    if (m_typeComBox->isEditable()) {
        qCDebug(ClientLogger) << "Type combobox is editable, creating new schedule type";
        DScheduleType::Ptr type;
        type.reset(new DScheduleType());
        type->setTypeID("0");
        type->setDisplayName(m_typeComBox->lineEdit()->text());
        type->setTypeColor(*m_colorSeletorWideget->getSelectedColorInfo().data());
        if (m_bCanCreateType) {
            m_bCanCreateType = false;
            QPointer<CScheduleDlg> self(this);
            if (m_isQuickAdd) {
                setSaveInProgress(true);
            }
            //创建日程类型，等待回调
            m_accountItem->createJobType(type, [self](CallMessge call) {
                if (!self) {
                    qCWarning(ClientLogger) << "Schedule dialog destroyed before createJobType callback";
                    return;
                }
                if (call.code != 0) {
                    qCWarning(ClientLogger) << "Failed to create job type, error code:" << call.code;
                    self->m_bCanCreateType = true;
                    if (self->m_isQuickAdd) {
                        self->setSaveInProgress(false);
                    }
                    return;
                }

                qCDebug(ClientLogger) << "Successfully created job type, creating schedule with new type";
                if (self->m_isQuickAdd) {
                    self->m_quickAddSaving = false;
                    //返回值为日程类型id
                    self->createSchedule(call.msg.toString());
                    if (!self->m_quickAddSaving) {
                        self->setSaveInProgress(false);
                    }
                    return;
                }

                //返回值为日程类型id
                self->createSchedule(call.msg.toString());
                //关闭本弹窗
                self->close();
            });
        }

    } else if (m_typeComBox->currentIndex() >= 0) {
        qCDebug(ClientLogger) << "Type combobox is not editable, using existing schedule type";
        //选择已有日程，直接创建日程
        return createSchedule(m_typeComBox->getCurrentJobTypeNo());
    }
    qCWarning(ClientLogger) << "No schedule type selected, cannot create schedule";
    return false;
}

/**
 * @brief CScheduleDlg::createSchedule
 * 创建日程
 * @param scheduleTypeId 日程所属日程类型的id
 * @return
 */
bool CScheduleDlg::createSchedule(const QString &scheduleTypeId)
{
    qCDebug(ClientLogger) << "Creating schedule with type:" << scheduleTypeId;
    //创建新的日程实例
    DSchedule::Ptr schedule;
    schedule.reset(new DSchedule());
    //设置所属日程类型id
    schedule->setScheduleTypeID(scheduleTypeId);

    QDateTime beginDateTime, endDateTime;
    beginDateTime.setDate(m_beginDateEdit->date());
    beginDateTime.setTime(m_beginTimeEdit->getTime());
    endDateTime.setDate(m_endDateEdit->date());
    endDateTime.setTime(m_endTimeEdit->getTime());

    schedule->setDtStart(beginDateTime);
    schedule->setDtEnd(endDateTime);

    //设置是否为农历日程
    switch (m_calendarCategoryRadioGroup->checkedId()) {
    case 1:
        //农历日程
        schedule->setLunar(true);
        qCDebug(ClientLogger) << "Setting lunar calendar schedule";
        break;
    default:
        //公历日程
        schedule->setLunar(false);
        qCDebug(ClientLogger) << "Setting solar calendar schedule";
        break;
    }

    if (m_textEdit->toPlainText().isEmpty()) {
        qCDebug(ClientLogger) << "Using placeholder text for summary";
        schedule->setSummary(m_textEdit->placeholderText());
    } else {
        qCDebug(ClientLogger) << "Using user-entered text for summary";
        schedule->setSummary(m_textEdit->toPlainText().trimmed());
    }

    if (schedule->summary().isEmpty()) {
        qCWarning(ClientLogger) << "Schedule summary is empty";
        return false;
    }

    if (beginDateTime > endDateTime) {
        qCWarning(ClientLogger) << "Invalid schedule time: end time" << endDateTime << "is before start time" << beginDateTime;
        DCalendarDDialog *prompt = new DCalendarDDialog(this);
        prompt->setIcon(QIcon(":/icons/deepin/builtin/icons/dde_calendar_warning.svg"));
        prompt->setMessage(tr("End time must be greater than start time"));
        prompt->addButton(tr("OK", "button"), true, DDialog::ButtonNormal);
        prompt->exec();
        return false;
    }
    schedule->setAllDay(m_allDayCheckbox->isChecked());

    //设置提醒规则
    DSchedule::AlarmType alarmType;
    if (schedule->allDay()) {
        alarmType = static_cast<DSchedule::AlarmType>(m_rmindCombox->currentIndex() + 8);
    } else {
        alarmType = static_cast<DSchedule::AlarmType>(m_rmindCombox->currentIndex());
    }
    schedule->setAlarmType(alarmType);
    qCDebug(ClientLogger) << "Setting alarm type:" << alarmType;

    //设置重复规则
    DSchedule::RRuleType rruleType;
    if (schedule->lunar()) {
        //0:从不 1:每月 2:每年
        if (m_beginrepeatCombox->currentIndex() == 1) {
            rruleType = DSchedule::RRule_Month;
        } else if (m_beginrepeatCombox->currentIndex() == 2) {
            rruleType = DSchedule::RRule_Year;
        } else {
            rruleType = DSchedule::RRule_None;
        }
    } else {
        //0:从不 1:每天 2:每个工作日 3:每周 4:每月 5:每年
        rruleType = static_cast<DSchedule::RRuleType>(m_beginrepeatCombox->currentIndex());
    }
    schedule->setRRuleType(rruleType);
    qCDebug(ClientLogger) << "Setting repeat rule type:" << rruleType;

    if (m_endrepeatCombox->currentIndex() == 1) {
        //结束与次数
        if (m_endrepeattimes->text().isEmpty()) {
            qCWarning(ClientLogger) << "Repeat count is empty";
            return false;
        }
        schedule->recurrence()->setDuration(m_endrepeattimes->text().toInt() + 1);

    } else if (m_endrepeatCombox->currentIndex() == 2) {
        //结束与日期
        QDateTime endrpeattime = beginDateTime;
        endrpeattime.setDate(m_endRepeatDate->date());

        if (beginDateTime > endrpeattime) {
            qCWarning(ClientLogger) << "Invalid repeat end date:" << endrpeattime << "is before start time" << beginDateTime;
            return false;
        }
        schedule->recurrence()->setDuration(0);
        schedule->recurrence()->setEndDateTime(endrpeattime);
        qCDebug(ClientLogger) << "Setting repeat end date:" << endrpeattime;
    } else {
        //永不
        schedule->recurrence()->setDuration(-1);
        qCDebug(ClientLogger) << "Setting infinite repeat";
    }

    CScheduleOperation _scheduleOperation(m_accountItem, this);

    bool res = false;
    if (m_type == 1) {
        //创建日程
        schedule->setUid("0");
        qCDebug(ClientLogger) << "Creating new schedule:" << schedule->summary();
        if (m_isQuickAdd) {
            // 快速添加模式：使用回调等待异步 D-Bus createSchedule 完成后再关闭
            setSaveInProgress(true);
            QPointer<CScheduleDlg> self(this);
            m_accountItem->createSchedule(schedule, [self](CallMessge call) {
                if (!self) {
                    qCInfo(ClientLogger) << "Quick-add dialog destroyed before save callback";
                    return;
                }
                const QString createdScheduleID = call.msg.toString();
                const bool saveSucceeded = call.code == 0 && !createdScheduleID.isEmpty();
                if (saveSucceeded) {
                    qCInfo(ClientLogger) << "Quick-add schedule saved successfully, id:" << createdScheduleID;
                    self->m_quickAddSaving = false;
                    self->m_setAccept = true;
                    emit self->signalScheduleUpdate(0);
                    self->close();
                } else {
                    qCWarning(ClientLogger) << "Quick-add schedule save failed, code:" << call.code
                                            << "returnedIDEmpty:" << createdScheduleID.isEmpty();
                    self->setSaveInProgress(false);
                    self->showSaveFailureMessage();
                }
            });
            res = false; // 不立即关闭弹窗，等待回调
        } else {
            res = _scheduleOperation.createSchedule(schedule);
        }

    } else if (m_type == 0) {
        schedule->setUid(m_scheduleDataInfo->uid());
        qCDebug(ClientLogger) << "Updating existing schedule:" << schedule->summary();
        //如果有重复规则则将原来数据的忽略列表添加进来
        if (schedule->recurs() && m_scheduleDataInfo->recurs()) {
            qCDebug(ClientLogger) << "Copying exDates from old schedule";
            schedule->recurrence()->setExDateTimes(m_scheduleDataInfo->recurrence()->exDateTimes());
        }
        res = _scheduleOperation.changeSchedule(schedule, m_scheduleDataInfo);
    }
    return res;
}

void CScheduleDlg::updateEndTimeListAndTimeDiff(const QDateTime &begin, const QDateTime &end)
{
    qCDebug(ClientLogger) << "CScheduleDlg::updateEndTimeListAndTimeDiff, begin:" << begin << "end:" << end;
    //更新是否超过一天标识
    updateIsOneMoreDay(begin, end);
    m_timeDiff = begin.msecsTo(end);
    updateEndTimeList(begin.time(), !m_isMoreThenOneDay);
    m_endTimeEdit->setTime(end.time());
    m_endTimeEdit->setCurrentText(m_endTimeEdit->lineEdit()->text());
}

void CScheduleDlg::updateEndTimeList(const QTime &begin, bool isShowTimeInterval)
{
    qCDebug(ClientLogger) << "CScheduleDlg::updateEndTimeList, begin time:" << begin << "show interval:" << isShowTimeInterval;
    m_endTimeEdit->setMineTime(begin);
    m_endTimeEdit->updateListItem(isShowTimeInterval);
}

void CScheduleDlg::slotBeginTimeChange()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotBeginTimeChange";
    if (m_currentDate.time() == m_beginTimeEdit->getTime()) {
        qCDebug(ClientLogger) << "Begin time not changed, returning";
        return;
    }
    //根据联动修改结束时间下拉列表内容和结束时间
    m_currentDate.setTime(m_beginTimeEdit->getTime());
    m_EndDate = m_currentDate.addMSecs(m_timeDiff);
    //开始时间改变需要更新是否超过一天标识，根据该标识判断结束时间下拉列表是否展示（xxx:xxx hours）
    //由于结束时间（endTimeEdit）自己不参加联动，所以该标识需要在开始时间中更新
    updateIsOneMoreDay(m_currentDate, m_EndDate);
    updateEndTimeList(m_currentDate.time(), !m_isMoreThenOneDay);
    m_endTimeEdit->setTime(m_EndDate.time());
    m_endDateEdit->setDate(m_EndDate.date());
}

void CScheduleDlg::slotEndTimeChange()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotEndTimeChange";
    if (m_EndDate.time() == m_endTimeEdit->getTime()) {
        qCDebug(ClientLogger) << "End time not changed, returning";
        return;
    }
    m_EndDate.setTime(m_endTimeEdit->getTime());
    //根据结束时间修改联动时间和结束日期
    //如果时间没有超过一天
    if (!m_isMoreThenOneDay) {
        //如果时间小于一天则需要根据结束时间（time）是否大于开始时间判断计算结束日期
        QTime endTime = m_endTimeEdit->getTime();
        if (endTime < m_currentDate.time()) {
            qCDebug(ClientLogger) << "End time is earlier than start time, setting end date to next day";
            m_EndDate.setDate(m_currentDate.date().addDays(1));
        } else {
            qCDebug(ClientLogger) << "End time is on the same day as start time";
            m_EndDate.setDate(m_currentDate.date());
        }
        m_endDateEdit->setDate(m_EndDate.date());
    }
    m_timeDiff = m_currentDate.msecsTo(m_EndDate);
}

void CScheduleDlg::slotEndDateChange(const QDate &date)
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotEndDateChange, date:" << date;
    if (m_EndDate.date() == date) {
        qCDebug(ClientLogger) << "End date not changed, returning";
        return;
    }
    //修改联动时间和结束时间下拉列表内容
    m_EndDate.setDate(date);
    // 如果开始时间晚于结束时间，则将结束时间修改为开始时间
    if (m_currentDate.msecsTo(m_EndDate) < 0) {
        qCDebug(ClientLogger) << "End date is before start date, adjusting end datetime";
        m_EndDate = m_currentDate;
    }
    updateEndTimeListAndTimeDiff(m_currentDate, m_EndDate);
}

void CScheduleDlg::slotBtClick(int buttonIndex, const QString &buttonName)
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotBtClick, buttonIndex:" << buttonIndex << "buttonName:" << buttonName;
    Q_UNUSED(buttonName)
    //是否隐藏对话框
    switch (buttonIndex) {
    case 0: {
        //取消
        qCDebug(ClientLogger) << "Cancel button clicked";
        if (m_quickAddSaving) {
            qCWarning(ClientLogger) << "Ignoring cancel while quick-add save is in progress";
            break;
        }
        close();
        break;
    }
    case 1: {
        //确定
        if (m_quickAddSaving) {
            qCDebug(ClientLogger) << "Ignoring duplicate save while quick-add save is in progress";
            break;
        }
        //自动化测试会出现短时间内按钮click2次的情况。添加第一次触发后将保存按钮置灰的设置。
        //若保存按钮不启用则不处理
        if (getButton(1)->isEnabled()  && !this->isHidden()) {
           qCDebug(ClientLogger) << "OK button clicked";
           m_setAccept = clickOkBtn();
            if (m_quickAddSaving) {
                // 快速添加模式：异步保存进行中，禁用取消/关闭并等待回调
                setSaveInProgress(true);
            } else {
                //若新建或编辑成功则将保存按钮置灰
                getButton(1)->setEnabled(!m_setAccept);
                //如果确定创建(修改)成功则关闭对话框
                if (m_setAccept) {
                    qCDebug(ClientLogger) << "Schedule saved successfully, closing dialog";
                    close();
                } else {
                    qCDebug(ClientLogger) << "Schedule save failed, keeping dialog open";
                    setFocusProxy(getButton(1));
                }
            }
        }
        break;
    }
    default:
        break;
    }
}

void CScheduleDlg::reject()
{
    if (m_quickAddSaving) {
        qCWarning(ClientLogger) << "Ignoring reject while quick-add save is in progress";
        return;
    }
    DCalendarDDialog::reject();
}

void CScheduleDlg::triggerSave()
{
    if (m_quickAddSaving || isHidden()) {
        return;
    }
    QAbstractButton *saveButton = getButton(1);
    if (!saveButton || !saveButton->isEnabled()) {
        return;
    }
    slotBtClick(1, saveButton->text());
}

void CScheduleDlg::setSaveInProgress(bool saving)
{
    m_quickAddSaving = saving;
    setWidgetEnabled(!saving);
    m_accountComBox->setEnabled(!saving);
    m_solarRadioBtn->setEnabled(!saving);
    m_lunarRadioBtn->setEnabled(!saving);
    m_colorSeletorWideget->setEnabled(!saving);
    if (QAbstractButton *cancelButton = getButton(0)) {
        cancelButton->setEnabled(!saving);
    }
    if (QAbstractButton *saveButton = getButton(1)) {
        if (saving) {
            saveButton->setEnabled(false);
        }
    }
    if (!saving) {
        setShowState(m_lunarRadioBtn->isChecked());
        setOkBtnEnabled();
        if (QAbstractButton *cancelButton = getButton(0)) {
            cancelButton->setEnabled(true);
        }
    }
}

void CScheduleDlg::showSaveFailureMessage()
{
    DMessageManager::instance()->sendMessage(
        this,
        QIcon(QStringLiteral(":/icons/deepin/builtin/icons/dde_calendar_sync_failed_32px.svg")),
        tr("Unable to save calendar data. Please try again later."));
}

void CScheduleDlg::slotTextChange()
{
    qCDebug(ClientLogger) << "Text content changed";
    QString textContent = m_textEdit->toPlainText();
    int length = textContent.count();
    QString tStitlename = textContent;

    int maxLength = 256; // 最大字符数
    //去除回车字符
    if (tStitlename.contains("\n")) {
        qCDebug(ClientLogger) << "Removing newline characters from text";
        //设置纯文本显示原始内容
        tStitlename.replace("\n", "");
        m_textEdit->setPlainText(tStitlename);
        //将焦点移动到最后
        m_textEdit->moveCursor(QTextCursor::End, QTextCursor::MoveAnchor);
        //因设置text会再次触发textchange信号,在此直接return
        return;
    }
    //如果长度大于最大长度则显示原来的字符
    if (length > maxLength) {
        qCWarning(ClientLogger) << "Text exceeds maximum length:" << length << ">" << maxLength;
        m_textEdit->setPlainText(m_context);
        //将焦点移动到最后
        m_textEdit->moveCursor(QTextCursor::End, QTextCursor::MoveAnchor);
        return;
    }

    setOkBtnEnabled();

    m_context = m_textEdit->toPlainText().trimmed();
}

void CScheduleDlg::slotendrepeatTextchange()
{
    qCDebug(ClientLogger) << "Repeat end text changed";
    setOkBtnEnabled();
}

void CScheduleDlg::slotBDateEidtInfo(const QDate &date)
{
    qCDebug(ClientLogger) << "Begin date changed to:" << date;
    m_endRepeatDate->setMinimumDate(date);
    m_endDateEdit->setMinimumDate(date);
    m_currentDate.setDate(m_beginDateEdit->date());
    m_EndDate.setDate(m_endDateEdit->date());

    if (m_EndDate < m_currentDate) {
        qCDebug(ClientLogger) << "End date < begin date, adjusting end time";
        m_endTimeEdit->setTime(m_beginTimeEdit->getTime().addSecs(3600));
        m_EndDate.setTime(m_endTimeEdit->getTime());
    }
    //修改联动时间和结束时间下拉列表内容
    updateEndTimeListAndTimeDiff(m_currentDate, m_EndDate);
}

void CScheduleDlg::slotallDayStateChanged(int state)
{
    qCDebug(ClientLogger) << "All day state changed to:" << state;
    m_rmindCombox->clear();

    if (!state) {
        qCDebug(ClientLogger) << "Setting up time-specific reminder options";
        m_rmindCombox->addItem(tr("Never"));
        m_rmindCombox->addItem(tr("At time of event"));
        m_rmindCombox->addItem(tr("15 minutes before"));
        m_rmindCombox->addItem(tr("30 minutes before"));
        m_rmindCombox->addItem(tr("1 hour before"));
        m_rmindCombox->addItem(tr("1 day before"));
        m_rmindCombox->addItem(tr("2 days before"));
        m_rmindCombox->addItem(tr("1 week before"));
        m_rmindCombox->setCurrentIndex(2);
        m_beginTimeEdit->setVisible(true);
        m_endTimeEdit->setVisible(true);

        if (m_type == 0) {
            qCDebug(ClientLogger) << "Restoring edit mode time values";
            const QDateTime displayStart = m_scheduleDataInfo->allDay()
                ? m_scheduleDataInfo->dtStart() : m_scheduleDataInfo->dtStart().toLocalTime();
            const QDateTime displayEnd = m_scheduleDataInfo->allDay()
                ? m_scheduleDataInfo->dtEnd() : m_scheduleDataInfo->dtEnd().toLocalTime();
            m_beginDateEdit->setDate(displayStart.date());
            m_beginTimeEdit->setTime(displayStart.time());
            m_endDateEdit->setDate(displayEnd.date());
            m_endTimeEdit->setTime(displayEnd.time());
            if (displayStart.time() == displayEnd.time()
                    && displayEnd.time().toString() == "00:00:00") {
                qCDebug(ClientLogger) << "Adjusting end time to end of day for zero time";
                m_endTimeEdit->setTime(QTime(23, 59, 59));
            }

        } else {
            qCDebug(ClientLogger) << "Setting new mode time values";
            m_beginDateEdit->setDate(m_currentDate.date());
            m_beginTimeEdit->setTime(m_currentDate.time());
            m_endDateEdit->setDate(m_EndDate.date());
            m_endTimeEdit->setTime(m_EndDate.time());
        }
    } else {
        qCDebug(ClientLogger) << "Setting up all-day reminder options";
        m_rmindCombox->addItem(tr("Never"));
        m_rmindCombox->addItem(tr("On start day (9:00 AM)"));
        m_rmindCombox->addItem(tr("1 day before"));
        m_rmindCombox->addItem(tr("2 days before"));
        m_rmindCombox->addItem(tr("1 week before"));
        m_rmindCombox->setCurrentIndex(2);
        m_beginTimeEdit->setVisible(false);
        m_endTimeEdit->setVisible(false);

        if (m_type == 0) {
            qCDebug(ClientLogger) << "Setting edit mode all-day time values";
            m_beginDateEdit->setDate(m_scheduleDataInfo->dtStart().date());
            m_beginTimeEdit->setTime(QTime(0, 0));
            m_endDateEdit->setDate(m_scheduleDataInfo->dtEnd().date());
            m_endTimeEdit->setTime(QTime(23, 59));
        } else {
            qCDebug(ClientLogger) << "Setting new mode all-day time values";
            m_beginDateEdit->setDate(m_currentDate.date());
            m_endDateEdit->setDate(m_EndDate.date());
            m_beginTimeEdit->setTime(QTime(0, 0));
            m_endTimeEdit->setTime(QTime(23, 59));
        }
    }
    resize();
}

void CScheduleDlg::slotbRpeatactivated(int index)
{
    qCDebug(ClientLogger) << "Begin repeat activated with index:" << index;
    if (index > 0) {
        qCDebug(ClientLogger) << "Showing end repeat widget for repeat mode";
        m_endrepeatWidget->setVisible(true);
    } else {
        qCDebug(ClientLogger) << "Hiding end repeat widget for no-repeat mode";
        m_endrepeatWidget->setVisible(false);
    }
    //不论重复日程选哪种模式，结束重复都是从不
    m_endrepeatCombox->setCurrentIndex(0);
    sloteRpeatactivated(0);
    setOkBtnEnabled();
    resize();
}

void CScheduleDlg::sloteRpeatactivated(int index)
{
    qCDebug(ClientLogger) << "End repeat activated with index:" << index;
    if (index == 0) {
        qCDebug(ClientLogger) << "Hiding repeat time settings for never-end mode";
        m_endrepeattimesWidget->setVisible(false);
        m_endRepeatDate->setVisible(false);
    } else if (index == 1) {
        qCDebug(ClientLogger) << "Showing repeat count settings for count-based end mode";
        m_endrepeattimesWidget->setVisible(true);
        m_endRepeatDate->setVisible(false);
        QFont mlabelF;
        mlabelF.setWeight(QFont::Medium);
        QFontMetrics fontWidth_endrepeattimesLabel(mlabelF);
        QString endrepeattimesStr = fontWidth_endrepeattimesLabel.elidedText(tr("time(s)"), Qt::ElideRight,
                                                                             m_endrepeattimesLabel->width());
        m_endrepeattimesLabel->setText(endrepeattimesStr);
    } else {
        qCDebug(ClientLogger) << "Showing date picker for date-based end mode";
        m_endrepeattimesWidget->setVisible(false);
        m_endRepeatDate->setVisible(true);
        m_endRepeatDate->setEditCursorPos(0);
    }
    setOkBtnEnabled();
    resize();
}

void CScheduleDlg::slotJobComboBoxEditingFinished()
{
    qCDebug(ClientLogger) << "Job combo box editing finished";
    if (m_typeComBox->lineEdit()->text().isEmpty()) {
        //名称为空
        qCDebug(ClientLogger) << "Empty job name, showing alert";
        m_typeComBox->showAlertMessage(tr("Enter a name please"));
        m_typeComBox->setAlert(true);
    }
}

void CScheduleDlg::slotAccoutBoxActivated(const QString &text)
{
    qCDebug(ClientLogger) << "Account selected:" << text;
    Q_UNUSED(text)
    m_accountItem = gAccountManager->getAccountItemByAccountId(
        m_accountComBox->currentData().toString());
    m_typeComBox->updateJobType(m_accountItem);
    resetColor(m_accountItem);
    // 新建日程允许先保存到本地，由服务端在实际写入时返回权限结果
    setOkBtnEnabled();
    //将焦点转移到类型选择框上
    m_typeComBox->setFocus();
    setShowState(m_lunarRadioBtn->isChecked());
    // 快速添加模式：持久化最后使用的账户ID
    if (m_isQuickAdd) {
        QString accountID = m_accountComBox->currentData().toString();
        if (!accountID.isEmpty()) {
            CConfigSettings::getInstance()->setOption(kQuickAddLastAccountKey, accountID);
        }
    }
}

void CScheduleDlg::signalLogout(DAccount::Type type)
{
    if (DAccount::Account_UnionID == type && gUosAccountItem == m_accountItem) {
        if (m_type) {
            qCInfo(ClientLogger) << "Account" << m_accountComBox->currentText() << "logged out";
            getButtons()[1]->setEnabled(false);
            m_accountItem.reset(nullptr);
        } else {
            qCDebug(ClientLogger) << "Switching to new event mode after account logout";
            m_accountComBox->setEnabled(true);
            m_type = 1;
            setTitle(tr("New Event"));
        }
    }
}

void CScheduleDlg::slotTypeRpeatactivated(int index)
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotTypeRpeatactivated, index:" << index;
    Q_UNUSED(index);
    if (m_typeComBox->isEditable()) {
        qCDebug(ClientLogger) << "Type combobox is editable, showing color selector";
        m_typeComBox->setIconSize(QSize(0, 0));
        m_colorSeletorWideget->show();
    } else {
        //若下拉选择隐藏提醒消息
        qCDebug(ClientLogger) << "Type combobox is not editable, hiding color selector";
        m_typeComBox->hideAlertMessage();
        m_typeComBox->setIconSize(QSize(16, 16));
        m_typeEditStatus = false;
        m_colorSeletorWideget->hide();
    }
    //设置保存按钮状态
    setOkBtnEnabled();
    resize();
}

void CScheduleDlg::slotRadioBtnClicked(int btnId)
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotRadioBtnClicked, btnId:" << btnId;
    //与上一次选项一致不做重置处理
    if (m_prevCheckRadioID == btnId) {
        qCDebug(ClientLogger) << "Radio button not changed, returning";
        return;
    }
    m_prevCheckRadioID = btnId;
    bool jobIsLunar = RadioLunarId == btnId;
    setShowState(jobIsLunar);
    //更新重复规则下拉显示和保存按钮的显示状态
    updateRepeatCombox(jobIsLunar);
}

void CScheduleDlg::slotBtnAddItemClicked()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotBtnAddItemClicked";
    m_colorSeletorWideget->show();
    m_typeEditStatus = true;
    //添加日程类型的时候需要判断保存按钮是否可用
    setOkBtnEnabled();
    resize();
}

void CScheduleDlg::slotTypeEditTextChanged(const QString &text)
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotTypeEditTextChanged, text:" << text;
    if (!m_typeEditStatus) {
        qCDebug(ClientLogger) << "Type edit not active, returning";
        return;
    }
    QString tStitlename = text;
    //去除回车字符
    if (tStitlename.contains("\n")) {
        qCDebug(ClientLogger) << "Removing newline from type text";
        //设置纯文本显示原始内容
        tStitlename.replace("\n", "");
        m_typeComBox->setEditText(tStitlename);
        return;
    }
    //最大限制20个字符，超出后过滤掉
    if (tStitlename.length() > 20) {
        qCWarning(ClientLogger) << "Type text exceeds max length, reverting";
        m_typeComBox->setEditText(m_TypeContext);
        return;
    } else {
        m_TypeContext = tStitlename;
    }
    //如果内容不为空且去除空格内容为空表示为全空格
    if (!tStitlename.isEmpty() && tStitlename.trimmed().isEmpty()) {
        qCDebug(ClientLogger) << "Type text contains only whitespace, showing alert";
        //名称为全空格，返回
        m_typeComBox->showAlertMessage(tr("The name can not only contain whitespaces"));
        m_typeComBox->setAlert(true);
    } else {
        //如果日程类型编辑框存在焦点（没有编辑结束）且有警告则取消警告和提示信息
        if (m_typeComBox->hasFocus() && m_typeComBox->isAlert()) {
            qCDebug(ClientLogger) << "Hiding type combobox alert";
            m_typeComBox->hideAlertMessage();
            m_typeComBox->setAlert(false);
        }
    }
    setOkBtnEnabled();
    m_TypeContext = tStitlename;
}

bool CScheduleDlg::eventFilter(QObject *obj, QEvent *pEvent)
{
    if (obj == m_textEdit) {
        if (pEvent->type() == QEvent::KeyPress) {
            QKeyEvent *keyEvent = dynamic_cast<QKeyEvent *>(pEvent);
            if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
                if ((keyEvent->modifiers() & Qt::ControlModifier) && !keyEvent->isAutoRepeat()) {
                    triggerSave();
                }
                return true;
            }
            if (keyEvent->key() == Qt::Key_Tab) {
                //如果为tab则切换到全天checkbox
                m_allDayCheckbox->setFocus(Qt::TabFocusReason);
                return true;
            }
        }
    }
    return DCalendarDDialog::eventFilter(obj, pEvent);
}

void CScheduleDlg::showEvent(QShowEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleDlg::showEvent";
    DDialog::showEvent(event);
    //更新窗口大小
    resize();
    // 快速添加模式：窗口显示后尝试聚焦描述框（账户可能已就绪）
    if (m_isQuickAdd && m_quickAddFocusPending && m_textEdit && m_textEdit->isEnabled()) {
        m_textEdit->setFocus();
        m_quickAddFocusPending = false;
    }
}

void CScheduleDlg::closeEvent(QCloseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleDlg::closeEvent";
    if (m_quickAddSaving) {
        qCWarning(ClientLogger) << "Ignoring close while quick-add save is in progress";
        event->ignore();
        return;
    }
    if (m_isQuickAdd) {
        // QDialog close handling rejects first; quick-add must finish exactly once
        // with the result already decided by the asynchronous save flow.
        event->accept();
        if (m_setAccept) {
            qCDebug(ClientLogger) << "Dialog accepted";
            accept();
        } else {
            qCDebug(ClientLogger) << "Dialog rejected";
            reject();
        }
        return;
    }
    DDialog::closeEvent(event);
    //如果为true 这设置返回值为Accepted 否则设置为Rejected
    if (m_setAccept) {
        qCDebug(ClientLogger) << "Dialog accepted";
        accept();
    } else {
        qCDebug(ClientLogger) << "Dialog rejected";
        reject();
    }
}

void CScheduleDlg::changeEvent(QEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleDlg::changeEvent, type:" << event->type();
    Q_UNUSED(event);
    QFont mlabelF;
    mlabelF.setWeight(QFont::Medium);

    QFontMetrics fontWidth_typeLabel(mlabelF);
    QString str_typelabel = fontWidth_typeLabel.elidedText(tr("Type:"), Qt::ElideRight,
                                                           DDECalendar::NewScheduleLabelWidth);
    m_typeLabel->setText(str_typelabel);

    QFontMetrics fontWidth_contentlabel(mlabelF);
    QString str_contentlabel = fontWidth_contentlabel.elidedText(tr("Description:"), Qt::ElideRight,
                                                                 DDECalendar::NewScheduleLabelWidth);
    m_contentLabel->setText(str_contentlabel);

    QFontMetrics fontWidth_allDayLabel(mlabelF);
    QString str_allDayLabel = fontWidth_allDayLabel.elidedText(tr("All Day:"), Qt::ElideRight,
                                                               DDECalendar::NewScheduleLabelWidth);
    m_adllDayLabel->setText(str_allDayLabel);

    QFontMetrics fontWidth_beginTimeLabel(mlabelF);
    QString str_beginTimeLabel = fontWidth_beginTimeLabel.elidedText(tr("Starts:"), Qt::ElideRight,
                                                                     DDECalendar::NewScheduleLabelWidth);
    m_beginTimeLabel->setText(str_beginTimeLabel);

    QFontMetrics fontWidth_endTimeLabel(mlabelF);
    QString str_endTimeLabel = fontWidth_endTimeLabel.elidedText(tr("Ends:"), Qt::ElideRight,
                                                                 DDECalendar::NewScheduleLabelWidth);
    m_endTimeLabel->setText(str_endTimeLabel);

    QFontMetrics fontWidth_remindSetLabel(mlabelF);
    QString str_remindSetLabel = fontWidth_remindSetLabel.elidedText(tr("Remind Me:"), Qt::ElideRight,
                                                                     DDECalendar::NewScheduleLabelWidth);
    m_remindSetLabel->setText(str_remindSetLabel);

    QFontMetrics fontWidth_beginRepeatLabel(mlabelF);
    QString str_beginRepeatLabel = fontWidth_beginRepeatLabel.elidedText(tr("Repeat:"), Qt::ElideRight,
                                                                         DDECalendar::NewScheduleLabelWidth);
    m_beginrepeatLabel->setText(str_beginRepeatLabel);

    QFontMetrics fontWidth_endrepeatLabel(mlabelF);
    QString str_endrepeatLabel = fontWidth_endrepeatLabel.elidedText(tr("End Repeat:"), Qt::ElideRight,
                                                                     DDECalendar::NewScheduleLabelWidth);
    m_endrepeatLabel->setText(str_endrepeatLabel);

    if (m_endrepeattimesWidget->isVisible()) {
        //如果结束与次数显示,则根据label大小设置显示内容
        QFontMetrics fontWidth_endrepeattimesLabel(mlabelF);
        QString endrepeattimesStr = fontWidth_endrepeattimesLabel.elidedText(tr("time(s)"), Qt::ElideRight,
                                                                             m_endrepeattimesLabel->width());
        m_endrepeattimesLabel->setText(endrepeattimesStr);
    }
}

/**
 * @brief CScheduleDlg::updateDateTimeFormat 更新日期显示格式
 */
void CScheduleDlg::updateDateTimeFormat()
{
    qCDebug(ClientLogger) << "CScheduleDlg::updateDateTimeFormat";
    m_beginDateEdit->setDisplayFormat(m_dateFormat);
    m_endDateEdit->setDisplayFormat(m_dateFormat);
    m_endRepeatDate->setDisplayFormat(m_dateFormat);
}

void CScheduleDlg::initUI()
{
    qCDebug(ClientLogger) << "CScheduleDlg::initUI";
    const int label_Fixed_Width = 78;
    const int item_Fixed_Height = 36;

    //设置对象名称和辅助显示名称
    this->setObjectName("ScheduleEditDialog");
    this->setAccessibleName("ScheduleEditDialog");
    //在点击任何对话框上的按钮后不关闭对话框，保证关闭子窗口时不被一起关掉
    setOnButtonClickedClose(false);

    const auto updateDialogIcon = [this]() {
        setIcon(QIcon::fromTheme(QStringLiteral("dde-calendar"),
                                 QIcon(CDynamicIcon::getInstance()->getPixmap())));
    };
    updateDialogIcon();
    connect(DGuiApplicationHelper::instance(),
            &DGuiApplicationHelper::themeTypeChanged,
            this,
            updateDialogIcon);


    setSpacing(0);
    QFont mlabelF;
    mlabelF.setWeight(QFont::Medium);

    QVBoxLayout *maintlayout = new QVBoxLayout;
    maintlayout->setContentsMargins(0, 20, 0, 0);
    maintlayout->setSpacing(10);
    //帐户
    {
        QHBoxLayout *hlayout = new QHBoxLayout;
        hlayout->setSpacing(0);
        hlayout->setContentsMargins(0, 0, 0, 0);

        DLabel *aLabel = new DLabel(tr("Calendar account:"));
        aLabel->setToolTip(tr("Calendar account"));
        DFontSizeManager::instance()->bind(aLabel, DFontSizeManager::T6);
        aLabel->setElideMode(Qt::ElideRight);
        aLabel->setFont(mlabelF);
        aLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        aLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);

        m_accountComBox = new DComboBox(this);
        m_accountComBox->setObjectName("AccountComBox");
        m_accountComBox->setAccessibleName("AccountComBox");
        m_accountComBox->setFixedSize(370, item_Fixed_Height);
        hlayout->addWidget(aLabel);
        hlayout->addWidget(m_accountComBox);
        QWidget *widget = new QWidget;
        widget->setLayout(hlayout);
        widget->setFixedHeight(item_Fixed_Height);
        maintlayout->addWidget(widget);
        // Third-party CalDAV accounts are independent of UOS ID support.
        // Keep this selector visible even on systems without UOS ID.
    }

    //类型
    {
        //使用网格布局
        QGridLayout *typelayout = new QGridLayout;
        typelayout->setSpacing(0);
        typelayout->setContentsMargins(0, 0, 0, 0);
        m_typeLabel = new QLabel();
        m_typeLabel->setToolTip(tr("Type"));
        DFontSizeManager::instance()->bind(m_typeLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_typeLabel(mlabelF);
        QString str_typelabel = fontWidth_typeLabel.elidedText(tr("Type:"), Qt::ElideRight,
                                                               DDECalendar::NewScheduleLabelWidth);
        m_typeLabel->setText(str_typelabel);
        m_typeLabel->setFont(mlabelF);
        m_typeLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_typeLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);
        //m_typeComBox = new DComboBox(this);
        m_typeComBox = new JobTypeComboBox(this);
        //设置对象名称和辅助显示名称
        m_typeComBox->setObjectName("ScheduleTypeCombobox");
        m_typeComBox->setAccessibleName("ScheduleTypeCombobox");
        m_typeComBox->setFixedSize(370, item_Fixed_Height);

        m_colorSeletorWideget = new ColorSeletorWidget();
        m_colorSeletorWideget->hide();

        typelayout->addWidget(m_typeLabel, 0, 0);
        typelayout->addWidget(m_typeComBox, 0, 1);
        typelayout->addWidget(m_colorSeletorWideget, 1, 1);
        //添加垂直间隔
        typelayout->setVerticalSpacing(10);
        QWidget *widget = new QWidget;
        widget->setLayout(typelayout);
        maintlayout->addWidget(widget);
    }

    //内容
    {
        QHBoxLayout *contentLabellayout = new QHBoxLayout;
        contentLabellayout->setSpacing(0);
        contentLabellayout->setContentsMargins(0, 0, 0, 0);

        m_contentLabel = new QLabel(this);
        DFontSizeManager::instance()->bind(m_contentLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_contentlabel(mlabelF);
        QString str_contentlabel = fontWidth_contentlabel.elidedText(tr("Description:"), Qt::ElideRight,
                                                                     DDECalendar::NewScheduleLabelWidth);
        m_contentLabel->setText(str_contentlabel);
        m_contentLabel->setFont(mlabelF);
        m_contentLabel->setToolTip(tr("Description"));
        m_contentLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_contentLabel->setFixedSize(label_Fixed_Width, 25);

        m_textEdit = new DTextEdit(this);
        //设置对象名称和辅助显示名称
        m_textEdit->setObjectName("ScheduleTitleEdit");
        m_textEdit->setAccessibleName("ScheduleTitleEdit");
        m_textEdit->setFixedSize(370, 86);
        m_textEdit->setAcceptRichText(false);

        m_textEdit->setPlaceholderText(tr("New Event"));
        //设置关联控件，用于QTextEdit控件捕获MouseButtonPress等事件
        QWidget *mpContentWidget = m_textEdit->viewport();
        //设置事件过滤器
        m_textEdit->installEventFilter(this);
        mpContentWidget->installEventFilter(this);

        contentLabellayout->addWidget(m_contentLabel, 0, Qt::AlignTop);
        contentLabellayout->addWidget(m_textEdit, 0, Qt::AlignTop);
        contentLabellayout->addStretch();
        QWidget *contentWidget = new QWidget;
        contentWidget->setLayout(contentLabellayout);
        contentWidget->setContentsMargins(0, 0, 0, 0);
        contentWidget->setFixedHeight(86);
        maintlayout->addWidget(contentWidget);
    }

    //全天
    {
        QHBoxLayout *alldayLabellayout = new QHBoxLayout;
        alldayLabellayout->setSpacing(0);
        alldayLabellayout->setContentsMargins(0, 10, 0, 0);
        m_adllDayLabel = new QLabel(this);
        m_adllDayLabel->setToolTip(tr("All Day"));
        DFontSizeManager::instance()->bind(m_adllDayLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_allDayLabel(mlabelF);
        QString str_allDayLabel = fontWidth_allDayLabel.elidedText(tr("All Day:"), Qt::ElideRight,
                                                                   DDECalendar::NewScheduleLabelWidth);
        m_adllDayLabel->setText(str_allDayLabel);
        m_adllDayLabel->setFont(mlabelF);
        m_adllDayLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_adllDayLabel->setFixedSize(label_Fixed_Width, 25);
        m_allDayCheckbox = new DCheckBox(this);
        m_allDayCheckbox->setFixedHeight(25);
        //设置对象名称和辅助显示名称
        m_allDayCheckbox->setObjectName("AllDayCheckBox");
        m_allDayCheckbox->setAccessibleName("AllDayCheckBox");
        alldayLabellayout->addWidget(m_adllDayLabel);
        alldayLabellayout->addWidget(m_allDayCheckbox);
        QWidget *widget = new QWidget;
        widget->setLayout(alldayLabellayout);
        widget->setFixedHeight(35);
        maintlayout->addWidget(widget);
    }

    //时间
    {
        DLabel *tLabel = new DLabel(tr("Time:"));
        tLabel->setToolTip(tr("Time"));
        DFontSizeManager::instance()->bind(tLabel, DFontSizeManager::T6);
        tLabel->setElideMode(Qt::ElideRight);
        tLabel->setFont(mlabelF);
        tLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        tLabel->setFixedSize(DDECalendar::NewScheduleLabelWidth, 25);

        m_solarRadioBtn = new DRadioButton(tr("Solar"));
        m_solarRadioBtn->setObjectName("SolarRadioBtn");
        m_solarRadioBtn->setAccessibleName("SolarRadioBtn");
        m_lunarRadioBtn = new DRadioButton(tr("Lunar"));
        m_lunarRadioBtn->setObjectName("LunarRadioBtn");
        m_lunarRadioBtn->setAccessibleName("LunarRadioBtn");
        m_solarRadioBtn->setMinimumWidth(72);
        m_lunarRadioBtn->setMinimumWidth(72);
        m_solarRadioBtn->setFixedHeight(25);
        m_lunarRadioBtn->setFixedHeight(25);

        m_calendarCategoryRadioGroup = new QButtonGroup(this);
        m_calendarCategoryRadioGroup->setObjectName("CalendarCategoryRadioGroup");
        m_calendarCategoryRadioGroup->setExclusive(true);
        m_calendarCategoryRadioGroup->addButton(m_solarRadioBtn, RadioSolarId);
        m_calendarCategoryRadioGroup->addButton(m_lunarRadioBtn, RadioLunarId);

        QHBoxLayout *tLayout = new QHBoxLayout;
        tLayout->setSpacing(8);
        tLayout->setContentsMargins(0, 0, 0, 0);
        tLayout->addWidget(tLabel);
        tLayout->addWidget(m_solarRadioBtn);
        tLayout->addWidget(m_lunarRadioBtn);
        tLayout->addStretch(1);
        tLayout->setAlignment(m_solarRadioBtn, Qt::AlignVCenter);
        tLayout->setAlignment(m_lunarRadioBtn, Qt::AlignVCenter);

        QWidget *widget = new QWidget;
        widget->setLayout(tLayout);
        widget->setFixedHeight(25);
        maintlayout->addWidget(widget);
    }

    //开始时间
    {
        m_beginDateTimeLayout = new QGridLayout;
        m_beginDateTimeLayout->setContentsMargins(0, 0, 0, 0);
        m_beginDateTimeLayout->setHorizontalSpacing(0);
        m_beginDateTimeLayout->setVerticalSpacing(kDateTimeRowGap);
        m_beginDateTimeLayout->setColumnMinimumWidth(2, kDateTimeColumnGap);
        m_beginDateTimeLayout->setColumnStretch(4, 1);
        m_beginTimeLabel = new QLabel(this);
        m_beginTimeLabel->setToolTip(tr("Starts"));
        DFontSizeManager::instance()->bind(m_beginTimeLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_beginTimeLabel(mlabelF);
        QString str_beginTimeLabel = fontWidth_beginTimeLabel.elidedText(tr("Starts:"), Qt::ElideRight,
                                                                         DDECalendar::NewScheduleLabelWidth);
        m_beginTimeLabel->setText(str_beginTimeLabel);
        m_beginTimeLabel->setFont(mlabelF);
        m_beginTimeLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_beginTimeLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);
        m_beginDateEdit = new CDateEdit(this);
        m_beginDateEdit->setDisplayFormat(m_dateFormat);
        //设置对象名称和辅助显示名称
        m_beginDateEdit->setObjectName("ScheduleBeginDateEdit");
        m_beginDateEdit->setAccessibleName("ScheduleBeginDateEdit");
        m_beginDateEdit->setFixedSize(kDateEditWidth, item_Fixed_Height);
        m_beginDateEdit->setCalendarPopup(true);

        m_beginTimeEdit = new CTimeEdit(this);
        //设置对象名称和辅助显示名称
        m_beginTimeEdit->setObjectName("ScheduleBeginTimeEdit");
        m_beginTimeEdit->setAccessibleName("ScheduleBeginTimeEdit");
        m_beginTimeEdit->setFixedSize(kTimeEditWidth, item_Fixed_Height);

        m_beginDateTimeLayout->addWidget(m_beginTimeLabel, 0, 0);
        m_beginDateTimeLayout->addWidget(m_beginDateEdit, 0, 1);
        m_beginDateTimeLayout->addWidget(m_beginTimeEdit, 0, 3);

        QWidget *widget = new QWidget;
        widget->setLayout(m_beginDateTimeLayout);
        widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        maintlayout->addWidget(widget);
    }

    //结束时间
    {
        m_endDateTimeLayout = new QGridLayout;
        m_endDateTimeLayout->setContentsMargins(0, 0, 0, 0);
        m_endDateTimeLayout->setHorizontalSpacing(0);
        m_endDateTimeLayout->setVerticalSpacing(kDateTimeRowGap);
        m_endDateTimeLayout->setColumnMinimumWidth(2, kDateTimeColumnGap);
        m_endDateTimeLayout->setColumnStretch(4, 1);
        m_endTimeLabel = new QLabel(this);
        m_endTimeLabel->setToolTip(tr("Ends"));
        DFontSizeManager::instance()->bind(m_endTimeLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_endTimeLabel(mlabelF);
        QString str_endTimeLabel = fontWidth_endTimeLabel.elidedText(tr("Ends:"), Qt::ElideRight,
                                                                     DDECalendar::NewScheduleLabelWidth);
        m_endTimeLabel->setText(str_endTimeLabel);
        m_endTimeLabel->setFont(mlabelF);
        m_endTimeLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_endTimeLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);
        m_endDateEdit = new CDateEdit(this);
        m_endDateEdit->setDisplayFormat(m_dateFormat);
        //设置对象名称和辅助显示名称
        m_endDateEdit->setObjectName("ScheduleEndDateEdit");
        m_endDateEdit->setAccessibleName("ScheduleEndDateEdit");
        m_endDateEdit->setFixedSize(kDateEditWidth, item_Fixed_Height);
        m_endDateEdit->setCalendarPopup(true);

        m_endTimeEdit = new CTimeEdit(this);
        //设置对象名称和辅助显示名称
        m_endTimeEdit->setObjectName("ScheduleEndTimeEdit");
        m_endTimeEdit->setAccessibleName("ScheduleEndTimeEdit");
        m_endTimeEdit->setFixedSize(kTimeEditWidth, item_Fixed_Height);

        m_endDateTimeLayout->addWidget(m_endTimeLabel, 0, 0);
        m_endDateTimeLayout->addWidget(m_endDateEdit, 0, 1);
        m_endDateTimeLayout->addWidget(m_endTimeEdit, 0, 3);

        QWidget *widget = new QWidget;
        widget->setLayout(m_endDateTimeLayout);
        widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        maintlayout->addWidget(widget);
    }

    //提醒
    {
        QHBoxLayout *rminQLabellayout = new QHBoxLayout;
        rminQLabellayout->setSpacing(0);
        rminQLabellayout->setContentsMargins(0, 0, 0, 0);
        m_remindSetLabel = new QLabel();
        DFontSizeManager::instance()->bind(m_remindSetLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_remindSetLabel(mlabelF);
        QString str_remindSetLabel = fontWidth_remindSetLabel.elidedText(tr("Remind Me:"), Qt::ElideRight,
                                                                         DDECalendar::NewScheduleLabelWidth);
        m_remindSetLabel->setToolTip(tr("Remind Me"));
        m_remindSetLabel->setText(str_remindSetLabel);
        m_remindSetLabel->setFont(mlabelF);
        m_remindSetLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_remindSetLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);

        m_rmindCombox = new DComboBox(this);
        //设置对象名称和辅助显示名称
        m_rmindCombox->setObjectName("RmindComboBox");
        m_rmindCombox->setAccessibleName("RmindComboBox");
        m_rmindCombox->setFixedSize(210, item_Fixed_Height);
        m_rmindCombox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        rminQLabellayout->addWidget(m_remindSetLabel);
        rminQLabellayout->addWidget(m_rmindCombox);
        rminQLabellayout->addStretch();
        QWidget *widget = new QWidget;
        widget->setLayout(rminQLabellayout);
        widget->setFixedHeight(item_Fixed_Height);
        maintlayout->addWidget(widget);
    }

    //重复
    {
        QHBoxLayout *repeatLabellayout = new QHBoxLayout;
        repeatLabellayout->setSpacing(0);
        repeatLabellayout->setContentsMargins(0, 0, 0, 0);
        m_beginrepeatLabel = new QLabel();
        m_beginrepeatLabel->setToolTip(tr("Repeat"));
        DFontSizeManager::instance()->bind(m_beginrepeatLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_beginRepeatLabel(mlabelF);
        QString str_beginRepeatLabel = fontWidth_beginRepeatLabel.elidedText(tr("Repeat:"), Qt::ElideRight,
                                                                             DDECalendar::NewScheduleLabelWidth);
        m_beginrepeatLabel->setText(str_beginRepeatLabel);
        m_beginrepeatLabel->setFont(mlabelF);
        m_beginrepeatLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_beginrepeatLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);
        m_beginrepeatCombox = new DComboBox(this);
        //设置对象名称和辅助显示名称
        m_beginrepeatCombox->setObjectName("BeginRepeatComboBox");
        m_beginrepeatCombox->setAccessibleName("BeginRepeatComboBox");
        m_beginrepeatCombox->setFixedSize(210, item_Fixed_Height);
        m_beginrepeatCombox->addItem(tr("Never"));
        m_beginrepeatCombox->addItem(tr("Daily"));
        m_beginrepeatCombox->addItem(tr("Weekdays"));
        m_beginrepeatCombox->addItem(tr("Weekly"));
        m_beginrepeatCombox->addItem(tr("Monthly"));
        m_beginrepeatCombox->addItem(tr("Yearly"));
        repeatLabellayout->addWidget(m_beginrepeatLabel);
        repeatLabellayout->addWidget(m_beginrepeatCombox);
        repeatLabellayout->addStretch();
        QWidget *widget = new QWidget;
        widget->setLayout(repeatLabellayout);
        widget->setFixedHeight(item_Fixed_Height);
        maintlayout->addWidget(widget);
    }

    //结束重复
    {
        m_endRepeatLayout = new QGridLayout;
        m_endRepeatLayout->setContentsMargins(0, 0, 0, 0);
        m_endRepeatLayout->setHorizontalSpacing(0);
        m_endRepeatLayout->setVerticalSpacing(kDateTimeRowGap);
        m_endRepeatLayout->setColumnMinimumWidth(2, kDateTimeColumnGap);
        m_endRepeatLayout->setColumnStretch(4, 1);
        m_endrepeatLabel = new QLabel();
        DFontSizeManager::instance()->bind(m_endrepeatLabel, DFontSizeManager::T6);
        QFontMetrics fontWidth_endrepeatLabel(mlabelF);
        QString str_endrepeatLabel = fontWidth_endrepeatLabel.elidedText(tr("End Repeat:"), Qt::ElideRight,
                                                                         DDECalendar::NewScheduleLabelWidth);
        m_endrepeatLabel->setToolTip(tr("End Repeat"));
        m_endrepeatLabel->setText(str_endrepeatLabel);
        m_endrepeatLabel->setFont(mlabelF);
        m_endrepeatLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_endrepeatLabel->setFixedSize(label_Fixed_Width, item_Fixed_Height);
        m_endrepeatCombox = new DComboBox(this);
        //设置对象名称和辅助显示名称
        m_endrepeatCombox->setObjectName("EndRepeatComboBox");
        m_endrepeatCombox->setAccessibleName("EndRepeatComboBox");
        m_endrepeatCombox->setFixedSize(210, item_Fixed_Height);
        m_endrepeatCombox->addItem(tr("Never"));
        m_endrepeatCombox->addItem(tr("After"));
        m_endrepeatCombox->addItem(tr("On"));
        m_endRepeatLayout->addWidget(m_endrepeatLabel, 0, 0);
        m_endRepeatLayout->addWidget(m_endrepeatCombox, 0, 1);

        QHBoxLayout *endrepeattimeslayout = new QHBoxLayout;
        endrepeattimeslayout->setSpacing(0);
        endrepeattimeslayout->setContentsMargins(0, 0, 0, 0);
        endrepeattimeslayout->setContentsMargins(0, 0, 0, 0);
        m_endrepeattimes = new DLineEdit(this);
        //设置对象名称和辅助显示名称
        m_endrepeattimes->setObjectName("EndRepeatTimeEidt");
        m_endrepeattimes->setAccessibleName("EndRepeatTimeEidt");
        m_endrepeattimes->setFixedSize(71, item_Fixed_Height);
        m_endrepeattimes->setText(QString::number(10));
        m_endrepeattimes->setClearButtonEnabled(false);
        QRegularExpression rx("^[1-9]\\d{0,2}$");
        QValidator *validator = new QRegularExpressionValidator(rx, this);
        m_endrepeattimes->lineEdit()->setValidator(validator);
        m_endrepeattimesLabel = new QLabel(tr("time(s)"));
        m_endrepeattimesLabel->setToolTip(tr("time(s)"));
        m_endrepeattimesLabel->setFont(mlabelF);
        m_endrepeattimesLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_endrepeattimesLabel->setFixedHeight(item_Fixed_Height);
        endrepeattimeslayout->addWidget(m_endrepeattimes);
        endrepeattimeslayout->addWidget(m_endrepeattimesLabel);
        m_endrepeattimesWidget = new DWidget;
        //设置对象名称和辅助显示名称
        m_endrepeattimesWidget->setObjectName("EndRepeatTimeWidget");
        m_endrepeattimesWidget->setAccessibleName("EndRepeatTimeWidget");
        m_endrepeattimesWidget->setLayout(endrepeattimeslayout);
        m_endrepeattimesWidget->setVisible(false);
        m_endrepeattimesWidget->setFixedSize(150, item_Fixed_Height);
        m_endRepeatLayout->addWidget(m_endrepeattimesWidget, 0, 3);

        m_endRepeatDate = new CDateEdit;
        //设置对象名称和辅助显示名称
        m_endRepeatDate->setObjectName("EndRepeatDateEdit");
        m_endRepeatDate->setAccessibleName("EndRepeatDateEdit");
        m_endRepeatDate->setCalendarPopup(true);
        m_endRepeatDate->setFixedSize(150, item_Fixed_Height);
        m_endRepeatDate->setDate(QDate::currentDate());
        m_endRepeatDate->setDisplayFormat(m_dateFormat);
        m_endRepeatDate->setCurrentSectionIndex(2);
        QFont enddatefont;
        enddatefont.setWeight(QFont::Medium);
        m_endRepeatDate->setFont(enddatefont);
        m_endRepeatLayout->addWidget(m_endRepeatDate, 0, 3);
        m_endRepeatDate->setVisible(false);
        //设置最大日期
        m_endRepeatDate->setMaximumDate(QDate(2100, 12, 31));
        m_endrepeatWidget = new DWidget;
        //设置对象名称和辅助显示名称
        m_endrepeatWidget->setObjectName("EndRepeatDateWidget");
        m_endrepeatWidget->setAccessibleName("EndRepeatDateWidget");
        m_endrepeatWidget->setLayout(m_endRepeatLayout);
        m_endrepeatWidget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        maintlayout->addWidget(m_endrepeatWidget);
        m_endrepeatWidget->setVisible(false);
    }

    m_gwi = new DFrame(this);
    m_gwi->setFrameShape(QFrame::NoFrame);
    m_gwi->setLayout(maintlayout);
    setContentLayoutContentsMargins(QMargins(10, 0, 10, 0));
    addContent(m_gwi);
    addSpacing(20);
    initDateEdit();
    if (m_type == 1)
        slotallDayStateChanged(0);
    //添加按钮
    addButton(tr("Cancel", "button"));
    addButton(tr("Save", "button"), false, DDialog::ButtonRecommend);
    for (int i = 0; i < buttonCount(); i++) {
        QAbstractButton *button = getButton(i);
        button->setFixedSize(214, 36);
    }
}

void CScheduleDlg::initConnection()
{
    qCDebug(ClientLogger) << "CScheduleDlg::initConnection";
    QObject::connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged,
                     this,
                     &CScheduleDlg::setTheMe);
    connect(this, &DDialog::buttonClicked, this, &CScheduleDlg::slotBtClick);
    connect(m_textEdit, &DTextEdit::textChanged, this, &CScheduleDlg::slotTextChange);
    connect(m_endrepeattimes, &DLineEdit::textChanged, this, &CScheduleDlg::slotendrepeatTextchange);

    connect(m_allDayCheckbox, &DCheckBox::stateChanged, this,
            &CScheduleDlg::slotallDayStateChanged);
    connect(m_beginrepeatCombox, QOverload<int>::of(&QComboBox::activated), this,
            &CScheduleDlg::slotbRpeatactivated);
    connect(m_endrepeatCombox, QOverload<int>::of(&QComboBox::activated), this,
            &CScheduleDlg::sloteRpeatactivated);
    connect(m_typeComBox, QOverload<int>::of(&QComboBox::activated), this,
            &CScheduleDlg::slotTypeRpeatactivated);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    // Qt5.14+: 使用 textActivated 信号
    connect(m_accountComBox, &QComboBox::textActivated, this,
            &CScheduleDlg::slotAccoutBoxActivated);
#else
    // Qt5.11.3 兼容：使用 activated 信号，需指定 const QString& 版本
    void (QComboBox::*activatedSignal)(const QString &) = &QComboBox::activated;
    connect(m_accountComBox, activatedSignal, this, &CScheduleDlg::slotAccoutBoxActivated);
#endif
    connect(m_beginDateEdit, &DDateEdit::userDateChanged, this, &CScheduleDlg::slotBDateEidtInfo);
    QShortcut *shortcut = new QShortcut(this);
    shortcut->setKey(QKeySequence(QLatin1String("ESC")));
    connect(shortcut, SIGNAL(activated()), this, SLOT(close()));

    connect(m_beginTimeEdit, &CTimeEdit::signaleditingFinished, this, &CScheduleDlg::slotBeginTimeChange);
    connect(m_endTimeEdit, &CTimeEdit::signaleditingFinished, this, &CScheduleDlg::slotEndTimeChange);
    connect(m_endDateEdit, &QDateEdit::userDateChanged, this, &CScheduleDlg::slotEndDateChange);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    // Qt5.15+: 使用 idClicked 信号（推荐方式）
    connect(m_calendarCategoryRadioGroup, &QButtonGroup::idClicked, this, &CScheduleDlg::slotRadioBtnClicked);
#else
    // Qt5.11.3 兼容：使用 buttonClicked 信号，手动获取按钮ID
    void (QButtonGroup::*buttonClickedSignal)(QAbstractButton *) = &QButtonGroup::buttonClicked;
    connect(m_calendarCategoryRadioGroup, buttonClickedSignal, this,
            [this](QAbstractButton *button) {
                slotRadioBtnClicked(m_calendarCategoryRadioGroup->id(button));
            });
#endif
    connect(m_typeComBox, &JobTypeComboBox::signalAddTypeBtnClicked, this, &CScheduleDlg::slotBtnAddItemClicked);
    connect(m_typeComBox, &JobTypeComboBox::editTextChanged, this, &CScheduleDlg::slotTypeEditTextChanged);
    connect(m_typeComBox, &JobTypeComboBox::editingFinished, this, &CScheduleDlg::slotJobComboBoxEditingFinished);
    connect(gAccountManager, &AccountManager::signalLogout, this, &CScheduleDlg::signalLogout);
    connect(gAccountManager, &AccountManager::signalAccountUpdate, this, &CScheduleDlg::slotAccountUpdate);
    connect(gAccountManager, &AccountManager::signalAccountStateChange, this, &CScheduleDlg::slotAccountStateChange);
    connect(gAccountManager, &AccountManager::signalScheduleTypeUpdate, this, &CScheduleDlg::slotScheduleTypeUpdate);
}

void CScheduleDlg::slotAccountUpdate()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotAccountUpdate";
    const QString previousAccountID = m_accountComBox->currentData().toString();
    m_accountComBox->clear();
    const QList<AccountItem::Ptr> accountList = gAccountManager->getAccountList();
    QList<AccountItem::Ptr> localAccounts;
    QList<AccountItem::Ptr> unionAccounts;
    QList<AccountItem::Ptr> calDavAccounts;
    for (const AccountItem::Ptr &item : accountList) {
        if (item.isNull()) {
            continue;
        }
        const DAccount::Ptr account = item->getAccount();
        if (account.isNull()) {
            qCWarning(ClientLogger) << "Skipping account without account data";
            continue;
        }
        switch (account->accountType()) {
        case DAccount::Account_Local:
            localAccounts.append(item);
            break;
        case DAccount::Account_UnionID:
            unionAccounts.append(item);
            break;
        case DAccount::Account_CalDav:
            calDavAccounts.append(item);
            break;
        }
    }

    auto addAccount = [this](const AccountItem::Ptr &item) {
        const DAccount::Ptr account = item->getAccount();
        QString label = account->accountType() == DAccount::Account_Local
            ? tr("Local calendar")
            : (account->accountType() == DAccount::Account_UnionID
                ? account->accountName()
                : (account->displayName().isEmpty() ? account->accountName()
                                                    : account->displayName()));
        if (account->accountType() == DAccount::Account_CalDav) {
            const DCalDavAccountStatus status = gAccountManager->getCalDavAccountStatus(account->accountID());
            label = DCalDavProviderProfile::accountDisplayName(
                static_cast<DCalDavProviderProfile::ProviderType>(status.providerType), label);
        }
        m_accountComBox->addItem(label, account->accountID());
    };
    for (const AccountItem::Ptr &item : localAccounts) {
        addAccount(item);
    }
    for (const AccountItem::Ptr &item : unionAccounts) {
        addAccount(item);
    }
    for (const AccountItem::Ptr &item : calDavAccounts) {
        addAccount(item);
    }
    int index = m_accountComBox->findData(previousAccountID);
    if (index < 0) {
        // 快速添加模式：尝试读取上次使用的账户
        if (m_isQuickAdd) {
            QString lastAccountID = CConfigSettings::getInstance()->value(kQuickAddLastAccountKey).toString();
            if (!lastAccountID.isEmpty()) {
                index = m_accountComBox->findData(lastAccountID);
            }
        }
        m_accountComBox->setCurrentIndex(index >= 0 ? index : 0);
    } else {
        m_accountComBox->setCurrentIndex(index);
    }
    initJobTypeComboBox();
    // 快速添加模式：账户就绪后尝试聚焦描述框
    if (m_isQuickAdd && m_quickAddFocusPending && m_textEdit && m_textEdit->isEnabled()) {
        m_textEdit->setFocus();
        m_quickAddFocusPending = false;
    }
}

void CScheduleDlg::slotScheduleTypeUpdate()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotScheduleTypeUpdate";
    // 账户日程类型异步加载完成后更新类型下拉框
    if (m_accountItem) {
        m_typeComBox->updateJobType(m_accountItem);
        setOkBtnEnabled();
    }
}

/**
 * @brief CScheduleDlg::slotAccountStateChange
 * 帐户状态发生改变，刷新界面显示
 */
void CScheduleDlg::slotAccountStateChange()
{
    qCDebug(ClientLogger) << "CScheduleDlg::slotAccountStateChange";
    setShowState(m_lunarRadioBtn->isChecked());
}

void CScheduleDlg::initDateEdit()
{
    qCDebug(ClientLogger) << "CScheduleDlg::initDateEdit";
    m_beginDateEdit->setMinimumDate(QDate(DDECalendar::QueryEarliestYear, 1, 1)); // 0天
    m_beginDateEdit->setMaximumDate(QDate(DDECalendar::QueryLatestYear, 12, 31));
    m_endDateEdit->setMinimumDate(QDate(DDECalendar::QueryEarliestYear, 1, 1)); // 0天
    m_endDateEdit->setMaximumDate(QDate(DDECalendar::QueryLatestYear, 12, 31));
    return;
}

void CScheduleDlg::initJobTypeComboBox()
{
    qCDebug(ClientLogger) << "CScheduleDlg::initJobTypeComboBox";
    m_accountItem = gAccountManager->getAccountItemByAccountId(
        m_accountComBox->currentData().toString());
    m_typeComBox->updateJobType(m_accountItem);
    resetColor(m_accountItem);
    setShowState(m_lunarRadioBtn->isChecked());
    setOkBtnEnabled();
}

void CScheduleDlg::initRmindRpeatUI()
{
    qCDebug(ClientLogger) << "CScheduleDlg::initRmindRpeatUI";
    //提醒规则
    if (m_scheduleDataInfo->allDay()) {
        qCDebug(ClientLogger) << "Setting reminder for all-day event";
        m_rmindCombox->setCurrentIndex(m_scheduleDataInfo->getAlarmType() - 8);
    } else {
        qCDebug(ClientLogger) << "Setting reminder for timed event";
        m_rmindCombox->setCurrentIndex(m_scheduleDataInfo->getAlarmType());
    }

    //重复规则
    if (m_scheduleDataInfo->lunar()) {
        qCDebug(ClientLogger) << "Setting repeat rule for lunar event";
        //如果为农历
        switch (m_scheduleDataInfo->getRRuleType()) {
        case DSchedule::RRule_Month:
            m_beginrepeatCombox->setCurrentIndex(1);
            break;
        case DSchedule::RRule_Year:
            m_beginrepeatCombox->setCurrentIndex(2);
            break;
        default:
            m_beginrepeatCombox->setCurrentIndex(0);
            break;
        }

    } else {
        qCDebug(ClientLogger) << "Setting repeat rule for solar event";
        //如果为公历
        m_beginrepeatCombox->setCurrentIndex(m_scheduleDataInfo->getRRuleType());
    }
    slotbRpeatactivated(m_beginrepeatCombox->currentIndex());
    if (m_scheduleDataInfo->recurrence()->duration() < 0) {
        qCDebug(ClientLogger) << "Setting repeat end to 'Never'";
        //永不
        m_endrepeatCombox->setCurrentIndex(0);
    } else if (m_scheduleDataInfo->recurrence()->duration() == 0) {
        qCDebug(ClientLogger) << "Setting repeat end to date";
        //结束于日期
        m_endrepeatCombox->setCurrentIndex(2);
        m_endRepeatDate->setDate(m_scheduleDataInfo->recurrence()->endDateTime().date());
    } else {
        qCDebug(ClientLogger) << "Setting repeat end to count";
        //结束与次数
        m_endrepeatCombox->setCurrentIndex(1);
        m_endrepeattimes->setText(QString::number(m_scheduleDataInfo->recurrence()->duration() - 1));
    }
    sloteRpeatactivated(m_endrepeatCombox->currentIndex());
}

void CScheduleDlg::setTheMe(const int type)
{
    qCDebug(ClientLogger) << "CScheduleDlg::setTheMe, theme type:" << type;
    //日程标题编辑框文字颜色
    QColor titleColor;
    if (type == 2) {
        qCDebug(ClientLogger) << "Using dark theme text color";
        titleColor = "#C0C6D4";
    } else {
        qCDebug(ClientLogger) << "Using light theme text color";
        titleColor = "#414D68";
    }
    DPalette pa = m_textEdit->palette();
    //设置颜色
    pa.setColor(DPalette::Text, titleColor);
    m_textEdit->setPalette(pa);
}

/**
 * @brief CScheduleDlg::setTabFouseOrder
 *      设置tab顺序
 */
void CScheduleDlg::setTabFouseOrder()
{
    qCDebug(ClientLogger) << "CScheduleDlg::setTabFouseOrder";
    setTabOrder(m_typeComBox, m_textEdit);
    setTabOrder(m_textEdit, m_allDayCheckbox);
    setTabOrder(m_allDayCheckbox, m_solarRadioBtn);
    setTabOrder(m_solarRadioBtn, m_lunarRadioBtn);
    setTabOrder(m_lunarRadioBtn, m_beginDateEdit);
    setTabOrder(m_beginDateEdit, m_beginTimeEdit);
//    setTabOrder(m_beginTimeEdit, m_endDateEdit);
    setTabOrder(m_endDateEdit, m_endTimeEdit);
//    setTabOrder(m_endTimeEdit, m_rmindCombox);
    setTabOrder(m_rmindCombox, m_beginrepeatCombox);
    setTabOrder(m_beginrepeatCombox, m_endrepeatCombox);
    //结束于次数，设置tab顺序
    //如果为重复日程
    if (!m_scheduleDataInfo.isNull() && m_scheduleDataInfo->getRRuleType() != DSchedule::RRule_None) {
        qCDebug(ClientLogger) << "Setting tab order for repeat schedule";
        //如果为结束于次数
        if (m_scheduleDataInfo->recurrence()->duration() > 0) {
            qCDebug(ClientLogger) << "Setting tab order for repeat count";
            setTabOrder(m_endrepeatCombox, m_endrepeattimes);
        } else if (m_scheduleDataInfo->recurrence()->duration() == 0) {
            qCDebug(ClientLogger) << "Setting tab order for repeat end date";
            setTabOrder(m_endrepeatCombox, m_endRepeatDate);
        }
    }
}

void CScheduleDlg::updateIsOneMoreDay(const QDateTime &begin, const QDateTime &end)
{
    qCDebug(ClientLogger) << "Checking if event spans more than one day";
    // 一天毫秒数
    static qint64 oneDayMses = 24 * 60 * 60 * 1000;
    m_isMoreThenOneDay = begin.msecsTo(end) >= oneDayMses;
    qCDebug(ClientLogger) << "Event spans more than one day:" << m_isMoreThenOneDay;
}

void CScheduleDlg::updateRepeatCombox(bool isLunar)
{
    qCDebug(ClientLogger) << "Updating repeat combo box for lunar mode:" << isLunar;
    if (nullptr == m_beginrepeatCombox) {
        qCWarning(ClientLogger) << "Repeat combo box is null, cannot update";
        return;
    }
    m_beginrepeatCombox->clear();
    if (isLunar) {
        qCDebug(ClientLogger) << "Setting lunar repeat options";
        m_beginrepeatCombox->addItem(tr("Never"));
        m_beginrepeatCombox->addItem(tr("Monthly"));
        m_beginrepeatCombox->addItem(tr("Yearly"));
    } else {
        qCDebug(ClientLogger) << "Setting solar repeat options";
        m_beginrepeatCombox->addItem(tr("Never"));
        m_beginrepeatCombox->addItem(tr("Daily"));
        m_beginrepeatCombox->addItem(tr("Weekdays"));
        m_beginrepeatCombox->addItem(tr("Weekly"));
        m_beginrepeatCombox->addItem(tr("Monthly"));
        m_beginrepeatCombox->addItem(tr("Yearly"));
    }
    //重置重复规则
    m_beginrepeatCombox->setCurrentIndex(0);    //默认选择第一个
    slotbRpeatactivated(0);     //更新"结束重复"状态
}

/**
 * @brief CScheduleDlg::isShowLunar
 * 系统语言检查，根据语言类型更改控件状态和显示状态，规则如下
 * 中文环境下所有功能正常显示
 */
bool CScheduleDlg::isShowLunar()
{
    bool result = QLocale::system().name().startsWith("zh_");
    // qCDebug(ClientLogger) << "Checking if lunar calendar should be shown based on locale:" << result;
    return result;
}

/**
 * @brief CScheduleDlg::setShowState
 * @param jobIsLunar
 * 非中文环境下若新建日程则不农历按钮置灰不可选
 * 非中文环境下若编辑农历日程则仅公历按钮可选，其他的都置灰,当选择公历后,控件都可使用
 */
void CScheduleDlg::setShowState(bool jobIsLunar)
{
    qCDebug(ClientLogger) << "Setting show state for lunar mode:" << jobIsLunar;
    const bool editingExistingSchedule = m_type == 0;
    const bool canEdit = !m_accountItem.isNull()
        && m_accountItem->isCanSyncShedule()
        && (!editingExistingSchedule || canWriteCurrentCalDavCollection());

    m_solarRadioBtn->setEnabled(canEdit);
    m_lunarRadioBtn->setEnabled(canEdit);
    setWidgetEnabled(canEdit);
    getButton(1)->setEnabled(canEdit);

    if (!canEdit) {
        qCDebug(ClientLogger) << "Current account or CalDAV collection is read-only, disabling controls";
        m_solarRadioBtn->setEnabled(false);
        m_lunarRadioBtn->setEnabled(false);
    } else if (isShowLunar()) {
        qCDebug(ClientLogger) << "Locale supports lunar calendar, enabling lunar radio button";
        m_lunarRadioBtn->setEnabled(true);
        m_beginDateEdit->setLunarCalendarStatus(jobIsLunar);
        m_endDateEdit->setLunarCalendarStatus(jobIsLunar);
        m_endRepeatDate->setLunarCalendarStatus(jobIsLunar);
    } else {
        //在不显示农历环境下,取消农历显示
        qCDebug(ClientLogger) << "Locale doesn't support lunar calendar, disabling lunar features";
        m_beginDateEdit->setLunarCalendarStatus(false);
        m_endDateEdit->setLunarCalendarStatus(false);
        m_endRepeatDate->setLunarCalendarStatus(false);
        m_lunarRadioBtn->setEnabled(false);
        //在不显示农历情况下，需要根据编辑日程是否为农历日程来判断显示状态
        setWidgetEnabled(!jobIsLunar);
        //只有在不显示农历情况下才会根据是否显示农历来设置按钮状态
        //在不显示农历情况下是无法切换到农历的，所以只有在切换公历和编辑日程时才会设置
        getButton(1)->setEnabled(!jobIsLunar);
    }

    if (jobIsLunar) {
        //为农历日程
        qCDebug(ClientLogger) << "Setting lunar radio button checked";
        m_lunarRadioBtn->setChecked(true);
    } else {
        //公历日程
        qCDebug(ClientLogger) << "Setting solar radio button checked";
        m_solarRadioBtn->setChecked(true);
    }

    updateDateTimeLayout(jobIsLunar && isShowLunar());
    resize();

    if (m_quickAddSaving) {
        getButton(1)->setEnabled(false);
        getButton(0)->setEnabled(false);
    }
}

void CScheduleDlg::setWidgetEnabled(bool isEnabled)
{
    qCDebug(ClientLogger) << "Setting all form widgets enabled:" << isEnabled;
    m_typeComBox->setEnabled(isEnabled);
    m_textEdit->setEnabled(isEnabled);
    m_allDayCheckbox->setEnabled(isEnabled);
    m_beginDateEdit->setEnabled(isEnabled);
    m_beginTimeEdit->setEnabled(isEnabled);
    m_endDateEdit->setEnabled(isEnabled);
    m_endTimeEdit->setEnabled(isEnabled);
    m_rmindCombox->setEnabled(isEnabled);
    m_beginrepeatCombox->setEnabled(isEnabled);
    m_endrepeatCombox->setEnabled(isEnabled);
    m_endrepeattimes->setEnabled(isEnabled);
    m_endRepeatDate->setEnabled(isEnabled);
}

void CScheduleDlg::resetColor(const AccountItem::Ptr &account)
{
    qCDebug(ClientLogger) << "Resetting color selector for account";
    m_colorSeletorWideget->resetColorButton(account);
    //将用户上一次选择的自定义颜色添加进去
    QString colorName = CConfigSettings::getInstance()->value("LastUserColor", "").toString();
    if (!colorName.isEmpty()) {
        qCDebug(ClientLogger) << "Setting last user custom color:" << colorName;
        //设置颜色
        DTypeColor::Ptr typeColor;
        typeColor.reset(new DTypeColor);
        typeColor->setColorCode(colorName);
        typeColor->setPrivilege(DTypeColor::PriUser);
        m_colorSeletorWideget->setUserColor(typeColor);
    }
    
    //选中上一次选中的颜色
    QVariant colorId = CConfigSettings::getInstance()->value("LastSysColorTypeNo", -1);
    int colorNum = 0;
    if (colorId.type() == QVariant::Int) {
        //如果是int型表示为旧颜色编号
        colorNum = colorId.toInt();
        qCDebug(ClientLogger) << "Using legacy color number:" << colorNum;
    } else {
        QString &&colorIdStr = colorId.toString();
        //如果都为空表示为初始状态，则选中第一个
        if (colorName.isEmpty() && colorIdStr.isEmpty()) {
            qCDebug(ClientLogger) << "No saved color preferences, using default color";
            colorNum = -1;
        } else if (!colorIdStr.isEmpty()) {
            //如果颜色id不为空则表示颜色为内置颜色
            colorNum = GTypeColor.keys().indexOf(colorIdStr);
            qCDebug(ClientLogger) << "Using built-in color with ID:" << colorIdStr << "index:" << colorNum;
        } else {
            qCDebug(ClientLogger) << "Using user custom color (index 9)";
            colorNum = 9;
        }
    }
    m_colorSeletorWideget->setSelectedColorById(colorNum);
}

void CScheduleDlg::updateDateTimeLayout(bool showLunar)
{
    const int fullDateWidth = kDateEditWidth + kDateTimeColumnGap + kTimeEditWidth;
    const auto updateRow = [showLunar, fullDateWidth](QGridLayout *layout, CDateEdit *date, CTimeEdit *time) {
        layout->removeWidget(date);
        layout->removeWidget(time);
        date->setFixedWidth(showLunar ? fullDateWidth : kDateEditWidth);
        layout->addWidget(date, 0, 1, 1, showLunar ? 3 : 1, Qt::AlignLeft);
        if (showLunar) {
            layout->addWidget(time, 1, 1, Qt::AlignLeft);
        } else {
            layout->addWidget(time, 0, 3);
        }
    };
    updateRow(m_beginDateTimeLayout, m_beginDateEdit, m_beginTimeEdit);
    updateRow(m_endDateTimeLayout, m_endDateEdit, m_endTimeEdit);

    m_endRepeatLayout->removeWidget(m_endRepeatDate);
    m_endRepeatDate->setFixedWidth(showLunar ? fullDateWidth : kTimeEditWidth);
    if (showLunar) {
        m_endRepeatLayout->addWidget(m_endRepeatDate, 1, 1, 1, 3, Qt::AlignLeft);
    } else {
        m_endRepeatLayout->addWidget(m_endRepeatDate, 0, 3);
    }
    m_lunarDateTimeLayout = showLunar;
}

void CScheduleDlg::resize()
{
    qCDebug(ClientLogger) << "Resizing dialog based on visible widgets";
    int h = 0;
    if (m_endrepeatWidget->isVisible()) {
        qCDebug(ClientLogger) << "End repeat widget visible, adding height";
        h += 36 + 10;
    }

    if (m_colorSeletorWideget->isVisible()) {
        qCDebug(ClientLogger) << "Color selector widget visible, adding height";
        h += 18 + 10;
    }
    if (m_lunarDateTimeLayout) {
        if (!m_beginTimeEdit->isHidden()) {
            h += m_beginTimeEdit->height() + kDateTimeRowGap;
        }
        if (!m_endTimeEdit->isHidden()) {
            h += m_endTimeEdit->height() + kDateTimeRowGap;
        }
        if (m_endrepeatWidget->isVisible() && !m_endRepeatDate->isHidden()) {
            h += m_endRepeatDate->height() + kDateTimeRowGap;
        }
    }
    qCDebug(ClientLogger) << "Setting dialog size:" << dialog_width << "x" << (603 + h);
    setFixedSize(dialog_width, 603 + h);
}

bool CScheduleDlg::canWriteCurrentCalDavCollection() const
{
    if (m_accountItem.isNull()) {
        return true;
    }
    const DAccount::Ptr account = m_accountItem->getAccount();
    if (account.isNull() || account->accountType() != DAccount::Account_CalDav) {
        return true;
    }

    const QString accountID = account->accountID();
    const bool accountWritable = gAccountManager->canWriteCalDavAccount(accountID);
    qCDebug(ClientLogger) << "CalDAV account write capability:" << accountWritable
                          << "accountID:" << accountID;
    if (!accountWritable) {
        return false;
    }

    // The account status is the authoritative editor capability. Per-calendar
    // privileges are validated by the service before it sends the remote PUT.
    return true;
}


void CScheduleDlg::setOkBtnEnabled()
{
    qCDebug(ClientLogger) << "Checking if OK button should be enabled";
    QAbstractButton *m_OkBt = getButton(1);
    if (m_OkBt == nullptr) {
        return;
    }
    if (m_quickAddSaving) {
        m_OkBt->setEnabled(false);
        return;
    }
    const bool editingExistingSchedule = m_type == 0;
    if (editingExistingSchedule && !canWriteCurrentCalDavCollection()) {
        m_OkBt->setEnabled(false);
        return;
    }

    //根据类型输入框的内容判断保存按钮是否有效
    if (m_OkBt != nullptr && m_typeComBox->lineEdit() != nullptr) {
        const QString &typeStr = m_typeComBox->lineEdit()->text();
        if (typeStr.isEmpty() || typeStr.trimmed().isEmpty()) {
            qCDebug(ClientLogger) << "Type text is empty, disabling OK button";
            m_OkBt->setEnabled(false);
            //若内容无效直接退出，不判断结束次数是否为空
            return;
        } else {
            m_OkBt->setEnabled(true);
        }
    }
    //如果结束与次数为空，则保存按钮置灰
    if (m_beginrepeatCombox->currentIndex() > 0 && m_endrepeatCombox->currentIndex() == 1) {
        bool enabled = !m_endrepeattimes->text().isEmpty();
        qCDebug(ClientLogger) << "Repeat count mode, setting OK button enabled:" << enabled;
        m_OkBt->setEnabled(enabled);
    } else {
        //日期  //永不
        qCDebug(ClientLogger) << "Repeat date/never mode, enabling OK button";
        m_OkBt->setEnabled(true);
    }

    if (!m_textEdit->toPlainText().isEmpty() && m_textEdit->toPlainText().trimmed().isEmpty()) {
        qCDebug(ClientLogger) << "Description text contains only whitespace, disabling OK button";
        m_OkBt->setEnabled(false);
    } else {
        qCDebug(ClientLogger) << "Description text valid, enabling OK button";
        m_OkBt->setEnabled(true);
    }
}
