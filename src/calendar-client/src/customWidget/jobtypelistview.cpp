// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "jobtypelistview.h"
#include "cscheduleoperation.h"
#include "commondef.h"
#include "scheduletypeeditdlg.h"
#include "schedulectrldlg.h"
#include "accountmanager.h"
#include "icscodec.h"
#include "memcalstore.h"


#include <DStyle>
#include <DToolButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QToolTip>
#include <QPainter>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QTimer>
#include <DSpinner>
#include <DDesktopServices>
#include <QStandardPaths>
#include <QRandomGenerator>

//Qt::UserRole + 1,会影响item的高度
static const int RoleJobTypeInfo = Qt::UserRole + 2;
static const int RoleJobTypeEditable = Qt::UserRole + 3;
static const int RoleJobTypeLine = Qt::UserRole + 4;
static const int OperationButtonsWidth = 90;

namespace {
QString lastIcsDirectory;

QString icsDialogDirectory()
{
    if (!lastIcsDirectory.isEmpty()) {
        return lastIcsDirectory;
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

void updateLastIcsDirectory(const QString &filePath)
{
    lastIcsDirectory = QFileInfo(filePath).absolutePath();
}

bool isCalDavRemoteScheduleType(const DScheduleType &info)
{
    return info.description() == QStringLiteral("CalDAV calendar")
        || info.description() == QStringLiteral("CalDAV category");
}
}

JobTypeListView::JobTypeListView(QWidget *parent) : QTableView(parent)
{
    qCDebug(ClientLogger) << "JobTypeListView constructor";
    initUI();
}

JobTypeListView::~JobTypeListView()
{
    qCDebug(ClientLogger) << "JobTypeListView destructor";
//    JobTypeInfoManager::instance()->removeFromNoticeBill(this);
}

void JobTypeListView::initUI()
{
    qCDebug(ClientLogger) << "JobTypeListView::initUI";
    m_modelJobType = new QStandardItemModel(this);
    setModel(m_modelJobType);
    setFrameStyle(QFrame::NoFrame);
    setEditTriggers(QListView::NoEditTriggers);
    setSelectionMode(QListView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setItemDelegate(new JobTypeListViewStyle(this));
    setShowGrid(false);
    setMouseTracking(true);
    verticalHeader()->setMinimumSectionSize(0);
    horizontalHeader()->setStretchLastSection(true);
    horizontalHeader()->hide();
    verticalHeader()->hide();
    //
    updateJobType();
    
    // 初始化等待对话框
    m_waitDialog = new DDialog(this);
    m_waitDialog->setFixedSize(400, 280);
    m_waitDialog->setModal(true);
    m_waitDialog->setCloseButtonVisible(false);
    auto progress = new DSpinner(m_waitDialog);
    progress->setFixedSize(100, 100);
    progress->start();
    m_waitDialog->addContent(progress, Qt::AlignCenter);

    connect(gAccountManager, &AccountManager::signalScheduleTypeUpdate, this, &JobTypeListView::updateJobType);
    connect(this, &QTableView::entered, this, [&](const QModelIndex & index) {
        if (!index.isValid()) {
            QToolTip::hideText();
            return;
        }
        DScheduleType info = index.data(RoleJobTypeInfo).value<DScheduleType>();
        const QString displayName = info.displayName();
        const int textWidth = visualRect(index).width() - OperationButtonsWidth;
        const QFontMetrics fontMetrics(font());
        if (displayName.isEmpty() || textWidth <= 0
            || fontMetrics.horizontalAdvance(displayName) <= textWidth) {
            QToolTip::hideText();
            return;
        }
        qCDebug(ClientLogger) << "Showing tooltip for schedule type:" << displayName;
        QToolTip::showText(QCursor::pos(), displayName, viewport(), visualRect(index));
    });
}

bool JobTypeListView::viewportEvent(QEvent *event)
{
    QTableView::viewportEvent(event);

    int indexCurrentHover;

    if (QEvent::HoverLeave == event->type()) {
        qCDebug(ClientLogger) << "JobTypeListView::viewportEvent HoverLeave";
        QStandardItemModel *itemModel = qobject_cast<QStandardItemModel *>(model());
        if (nullptr == itemModel) {
            return true;
        }
        DStandardItem *itemJobType = dynamic_cast<DStandardItem *>(itemModel->item(m_iIndexCurrentHover));

        if (nullptr == itemJobType) {
            return true;
        }
        //typedef QList<DViewItemAction *> DViewItemActionList;
        for (DViewItemAction *a : itemJobType->actionList(Qt::Edge::RightEdge)) {
            a->setVisible(false);
        }
        m_iIndexCurrentHover = -1;
    } else if (QEvent::HoverEnter == event->type() || QEvent::HoverMove == event->type()) {
        QStandardItemModel *itemModel = qobject_cast<QStandardItemModel *>(model());
        if (nullptr == itemModel) {
            return true;
        }
        indexCurrentHover = indexAt(static_cast<QHoverEvent *>(event)->pos()).row();

        if (indexCurrentHover != m_iIndexCurrentHover) {
            qCDebug(ClientLogger) << "JobTypeListView::viewportEvent hover index changed to:" << indexCurrentHover;
            DStandardItem *itemJobType;

            //隐藏此前鼠标悬浮行的图标
            if (m_iIndexCurrentHover >= 0) {
                itemJobType = dynamic_cast<DStandardItem *>(m_modelJobType->item(m_iIndexCurrentHover));
                if (nullptr != itemJobType) {
                    for (DViewItemAction *a : itemJobType->actionList(Qt::Edge::RightEdge)) {
                        a->setVisible(false);
                    }
                }
                //typedef QList<DViewItemAction *> DViewItemActionList;

            }

            if (indexCurrentHover < 0) {
                return true;
            }
            //展示此前鼠标悬浮行的图标
            m_iIndexCurrentHover = indexCurrentHover;
            itemJobType = dynamic_cast<DStandardItem *>(m_modelJobType->item(m_iIndexCurrentHover));
            if (nullptr == itemJobType) {
                return true;
            }
            if (itemJobType->actionList(Qt::Edge::RightEdge).size() > 0) {
                for (DViewItemAction *a : itemJobType->actionList(Qt::Edge::RightEdge)) {
                    a->setVisible(true);
                }
            } else {
                // 设置其他style时，转换指针为空
                if (DStyle *ds = qobject_cast<DStyle *>(style())) {
                    Q_UNUSED(ds)
                    const bool editable = itemJobType->data(RoleJobTypeEditable).toBool();
                    if (!editable && itemJobType->data(RoleJobTypeLine).toBool()) {
                        return true;
                    }

                    const int actionCount = editable ? 3 : 1;
                    auto actionGroup = new DViewItemAction(
                        Qt::AlignVCenter, QSize(actionCount * 30, 30), QSize(actionCount * 30, 30));
                    actionGroup->setParent(this);

                    QWidget *actionWidget = new QWidget(viewport());
                    actionWidget->setFixedSize(actionCount * 30, 30);
                    auto *actionLayout = new QHBoxLayout(actionWidget);
                    actionLayout->setContentsMargins(0, 0, 0, 0);
                    actionLayout->setSpacing(0);

                    auto createActionButton = [actionWidget](const QString &iconName,
                                                              const QString &toolTip) {
                        auto *button = new DToolButton(actionWidget);
                        button->setAutoRaise(true);
                        button->setAttribute(Qt::WA_Hover, true);
                        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
                        button->setFocusPolicy(Qt::NoFocus);
                        button->setFixedSize(30, 30);
                        button->setIconSize(QSize(16, 16));
                        button->setIcon(QIcon::fromTheme(iconName));
                        button->setToolTip(toolTip);
                        return button;
                    };

                    if (editable) {
                        auto *editButton = createActionButton(
                            QStringLiteral("dde_calendar_schedule_edit"),
                            tr("Edit"));
                        auto *deleteButton = createActionButton(
                            QStringLiteral("dde_calendar_delete"),
                            tr("Delete"));
                        auto *exportButton = createActionButton(
                            QStringLiteral("dde_calendar_schedule_export"),
                            tr("Export"));
                        // Disable delete button when only one schedule type remains.
                        {
                            AccountItem::Ptr acct = gAccountManager->getAccountItemByAccountId(m_account_id);
                            if (acct) {
                                int activeCount = 0;
                                for (const auto &t : acct->getScheduleTypeList()) {
                                    if (t->deleted() == 0) activeCount++;
                                }
                                if (activeCount <= 1) {
                                    deleteButton->setEnabled(false);
                                    deleteButton->setToolTip(
                                        tr("Each account must keep at least one schedule type"));
                                    deleteButton->setAccessibleDescription(
                                        tr("Each account must keep at least one schedule type"));
                                }
                            }
                        }
                        actionLayout->addWidget(editButton);
                        actionLayout->addWidget(deleteButton);
                        actionLayout->addWidget(exportButton);
                        connect(editButton, &DToolButton::clicked,
                                this, &JobTypeListView::slotUpdateJobType);
                        connect(deleteButton, &DToolButton::clicked,
                                this, &JobTypeListView::slotDeleteJobType);
                        connect(exportButton, &DToolButton::clicked,
                                this, &JobTypeListView::slotExportScheduleType);
                        qCDebug(ClientLogger) << "JobTypeListView: Adding edit, delete, and export actions to editable item";
                    } else {
                        auto *exportButton = createActionButton(
                            QStringLiteral("dde_calendar_schedule_export"),
                            tr("Export"));
                        actionLayout->addWidget(exportButton);
                        connect(exportButton, &DToolButton::clicked,
                                this, &JobTypeListView::slotExportScheduleType);
                        qCDebug(ClientLogger) << "JobTypeListView: Adding export action to non-editable item";
                    }

                    actionGroup->setWidget(actionWidget);
                    // DStandardItem destroys its actions when the model is rebuilt,
                    // but DViewItemAction does not own widgets parented to viewport().
                    // Tie the widget lifetime to the action to release it on rebuild.
                    connect(actionGroup, &QObject::destroyed, actionWidget, &QObject::deleteLater);
                    itemJobType->setActionList(Qt::Edge::RightEdge, {actionGroup});
                }
            }
        }
    }
    return true;
}

bool JobTypeListView::updateJobType()
{
    qCDebug(ClientLogger) << "JobTypeListView::updateJobType for account:" << m_account_id;
    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Failed to update job types: Account not found for id" << m_account_id;
        return false;
    }
    m_modelJobType->removeRows(0, m_modelJobType->rowCount());//先清理
    m_iIndexCurrentHover = -1;

    DScheduleType::List lstJobType = account->getScheduleTypeList();
    qCDebug(ClientLogger) << "JobTypeListView::updateJobType found" << lstJobType.size() << "schedule types";
    int viewHeight = 0;
    for (int i = 0; i < lstJobType.size(); i++) {
        viewHeight += addJobTypeItem(*lstJobType[i]);
    }

    setFixedHeight(viewHeight);
    emit signalAddStatusChanged(canAdd());
    return true;
}

void JobTypeListView::updateCalendarAccount(QString account_id)
{
    qCDebug(ClientLogger) << "JobTypeListView::updateCalendarAccount account_id:" << account_id;
    m_account_id = account_id;
    updateJobType();
}

void JobTypeListView::slotAddScheduleType()
{
    qCDebug(ClientLogger) << "JobTypeListView::slotAddScheduleType";
    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Failed to add schedule type: Account not found for id" << m_account_id;
        return;
    }
    if (account->getAccount() && account->getAccount()->accountType() == DAccount::Account_CalDav
        && !gAccountManager->canWriteCalDavAccount(m_account_id)) {
        qCWarning(ClientLogger) << "Cannot add schedule type to a read-only CalDAV account.";
        return;
    }

    ScheduleTypeEditDlg dialog(this);
    dialog.setAccount(account);
    //按保存键退出则触发保存数据
    if (QDialog::Accepted == dialog.exec()) {
        DScheduleType::Ptr type(new DScheduleType(dialog.newJsonType()));
        qCDebug(ClientLogger) << "Creating new schedule type:" << type->displayName();
        account->createJobType(type);
    }
}

void JobTypeListView::slotImportScheduleType()
{
    qCDebug(ClientLogger) << "JobTypeListView::slotImportScheduleType";
    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Import failed: Account not found for id" << m_account_id;
        return;
    }
    if (account->getAccount() && account->getAccount()->accountType() == DAccount::Account_CalDav
        && !gAccountManager->canWriteCalDavAccount(m_account_id)) {
        qCWarning(ClientLogger) << "Cannot import schedule type to a read-only CalDAV account.";
        return;
    }

    // 选择 ICS 文件。首次定位“文档”；本次应用中随后导入/导出共用最近目录。
    const QString filename = QFileDialog::getOpenFileName(
        nullptr, tr("import ICS file"), icsDialogDirectory(), tr("ICS files (*.ics)"));
    if (filename.isEmpty()) {
        qCDebug(ClientLogger) << "Import cancelled: No file selected";
        return;
    }
    updateLastIcsDirectory(filename);

    auto fileinfo = QFileInfo(filename);
    if (!fileinfo.exists()) {
        qCWarning(ClientLogger) << "Import failed: ICS file does not exist:" << filename;
        return;
    }

    const auto showImportError = [this](const QString &message) {
        CScheduleCtrlDlg dialog(this);
        dialog.setText(tr("Could not import calendar events"));
        dialog.setInformativeText(message);
        dialog.addPushButton(tr("OK", "button"), true);
        dialog.exec();
    };

    // 从ics文件读取内置的基本信息
    CalendarCore::IcsCodec icalformat;
    CalendarCore::MemCalStore::Ptr cal(new CalendarCore::MemCalStore(QTimeZone::systemTimeZone()));
    QString diagnostic;
    if (!icalformat.load(cal, filename, &diagnostic)) {
        qCWarning(ClientLogger) << "Cannot load ICS file:" << filename << diagnostic;
        showImportError(tr("The selected file could not be read as a calendar."));
        return;
    }
    if (cal->events().isEmpty()) {
        showImportError(tr("The selected file contains no calendar events."));
        return;
    }

    auto typeName = cal->nonKDECustomProperty("X-DDE-CALENDAR-TYPE-NAME");
    auto typeColor = cal->nonKDECustomProperty("X-DDE-CALENDAR-TYPE-COLOR");

    // 如果没有颜色，使用随机颜色
    if (typeColor.isEmpty()) {
        auto colorList = account->getColorTypeList();
        auto rindex = QRandomGenerator::global()->generate() % colorList.length();
        typeColor = colorList[rindex]->colorCode();
        qCDebug(ClientLogger) << "Using random color for import:" << typeColor;
    }

    // 如果没有显示名，使用推荐的显示名
    if (typeName.isEmpty()) {
        typeName = cal->nonKDECustomProperty("X-WR-CALNAME");
    }
    // 如果没有推荐显示名，使用文件名
    if (typeName.isEmpty()) {
        typeName = fileinfo.baseName();
    }
    // 仅使用前二十个字符，避免显示名过长
    typeName = typeName.mid(0, 20);
    qCDebug(ClientLogger) << "Importing schedule type:" << typeName << "with color:" << typeColor;

    // 显示等待对话框
    m_waitDialog->show();

    DScheduleType::Ptr type(new DScheduleType());
    type->setColorCode(typeColor);
    type->setDisplayName(typeName);

    QString typeID;
    QEventLoop event;
    // 创建日程类型
    account->createJobType(type, [&event, &typeID](CallMessge msg) {
        if (msg.code == 0) {
            // 记录创建的类型ID
            typeID = msg.msg.toString();
            qCDebug(ClientLogger) << "Created schedule type with ID:" << typeID;
        } else {
            qCWarning(ClientLogger) << "Failed to create schedule type:" << msg.msg.toString();
        }
        // 延迟一秒后再退出
        // 一来可以避免导入小文件时，进度过快引起等待对话框闪烁
        // 二来在导入大文件时堵塞dbus调用，延迟可以避免客户端在日程类型更新信号执行的槽函数被堵塞。
        QTimer::singleShot(1000, &event, &QEventLoop::quit);
    });

    event.exec();
    if (typeID.isEmpty()) {
        m_waitDialog->hide();
        showImportError(tr("The event type could not be created."));
        return;
    }

    CallMessge importResult{};
    account->importSchedule(filename, typeID, true, [&event, &importResult](CallMessge result) {
        importResult = result;
        event.quit();
    });
    event.exec();
    if (importResult.code == 0 && importResult.msg.toBool()) {
        m_waitDialog->hide();
        return;
    }

    QString errorMessage;
    if (importResult.code == 0 && importResult.msg.isValid()) {
        // A false response means the replacement transaction did not commit.
        bool removed = false;
        account->deleteScheduleTypeByID(typeID, [&event, &removed](CallMessge result) {
            removed = result.code == 0 && result.msg.toBool();
            event.quit();
        });
        event.exec();
        if (removed) {
            errorMessage = tr("The calendar service could not import the events in the selected file.");
        } else {
            qCWarning(ClientLogger) << "Could not remove event type after failed import:" << typeID;
            errorMessage = tr("The import failed and the new event type could not be removed.");
        }
    } else {
        // A transport error can occur after the server commits the import.
        errorMessage = tr("The import result could not be confirmed. Check the new event type before retrying.");
    }
    m_waitDialog->hide();
    showImportError(errorMessage);
}

void JobTypeListView::slotExportScheduleType()
{
    qCDebug(ClientLogger) << "JobTypeListView::slotExportScheduleType";
    DStandardItem *item = dynamic_cast<DStandardItem *>(m_modelJobType->item(m_iIndexCurrentHover));
    if (!item) {
        qCWarning(ClientLogger) << "Export failed: No item selected";
        return;
    }

    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Export failed: Account not found for id" << m_account_id;
        return;
    }

    DScheduleType info = item->data(RoleJobTypeInfo).value<DScheduleType>();
    const QString filename = QFileDialog::getSaveFileName(
        nullptr, tr("Export ICS file"), icsDialogDirectory() + "/" + info.displayName() + ".ics",
        tr("ICS files (*.ics)"));
    if (filename.isEmpty()) {
        qCDebug(ClientLogger) << "Export cancelled: No file selected";
        return;
    }
    updateLastIcsDirectory(filename);

    QEventLoop event;
    m_waitDialog->show();
    auto typeID = info.typeID();
    qCDebug(ClientLogger) << "Exporting schedule type:" << info.displayName() << "to file:" << filename;
    
    account->exportSchedule(filename, typeID, [&filename, &event](CallMessge msg) {
        if (msg.code == 0) {
            qCDebug(ClientLogger) << "Export successful, showing file:" << filename;
            DDesktopServices::showFileItem(filename);
        } else {
            qCWarning(ClientLogger) << "Export failed:" << msg.msg.toString();
        }
        QTimer::singleShot(1000, &event, &QEventLoop::quit);
    });
    event.exec();
    m_waitDialog->hide();
}

bool JobTypeListView::canAdd()
{
    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account)
        return false;

    if (account->getAccount() && account->getAccount()->accountType() == DAccount::Account_CalDav
        && !gAccountManager->canWriteCalDavAccount(m_account_id)) {
        return false;
    }
    //最多20个类型
    int count = account->getScheduleTypeList().count();
    qCDebug(ClientLogger) << "JobTypeListView::canAdd checking if can add more types, current count:" << count;
    return count < 20;
}

void JobTypeListView::setItemEnabled(bool b)
{
    qCDebug(ClientLogger) << "JobTypeListView::setItemEnabled enabled:" << b;
    if (!m_modelJobType) return;

    for (int i = 0; i < m_modelJobType->rowCount(); ++i) {
        QStandardItem *item = m_modelJobType->item(i);
        item->setEnabled(b);
    }
}

int JobTypeListView::addJobTypeItem(const DScheduleType &info)
{
    qCDebug(ClientLogger) << "JobTypeListView::addJobTypeItem adding type:" << info.displayName() << "ID:" << info.typeID();
    int itemHeight = 0;
    DStandardItem *item = new DStandardItem;
    item->setData(QVariant::fromValue(info), RoleJobTypeInfo);
    // All schedule types (default, custom, CalDAV) are editable and deletable.
    item->setData(true, RoleJobTypeEditable);
    item->setData(false, RoleJobTypeLine);

    //首个 非默认日程类型，前面 添加分割线
    if (m_modelJobType->rowCount() > 1
            && !m_modelJobType->item(m_modelJobType->rowCount() - 1)->data(RoleJobTypeEditable).toBool()
            && item->data(RoleJobTypeEditable).toBool()) {
        DStandardItem *itemLine = new DStandardItem;
        itemLine->setData(QVariant(), RoleJobTypeInfo);
        itemLine->setData(false, RoleJobTypeEditable);
        itemLine->setData(true, RoleJobTypeLine);
        m_modelJobType->appendRow(itemLine);
        setRowHeight(m_modelJobType->rowCount() - 1, 19);
        itemHeight += 19;
    }
    m_modelJobType->appendRow(item);
    setRowHeight(m_modelJobType->rowCount() - 1, 46);
    itemHeight += 46;

    return itemHeight;
}

void JobTypeListView::slotUpdateJobType()
{
    qCDebug(ClientLogger) << "JobTypeListView::slotUpdateJobType";
    int index = indexAt(mapFromGlobal(QCursor::pos())).row();
    if (index < 0 || index >= m_modelJobType->rowCount()) {
        qCWarning(ClientLogger) << "Update failed: Invalid index" << index;
        return;
    }

    QStandardItem *item = m_modelJobType->item(index);
    if (!item) {
        qCWarning(ClientLogger) << "Update failed: Item not found at index" << index;
        return;
    }

    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Update failed: Account not found for id" << m_account_id;
        return;
    }

    DScheduleType info = item->data(RoleJobTypeInfo).value<DScheduleType>();
    qCDebug(ClientLogger) << "Updating schedule type:" << info.displayName();
    
    ScheduleTypeEditDlg dialog(info, this);
    dialog.setAccount(account);
    if (QDialog::Accepted == dialog.exec()) {
        DScheduleType::Ptr type(new DScheduleType(dialog.newJsonType()));
        if (type->typeID() == "0") {
            qCDebug(ClientLogger) << "Creating new schedule type from update";
            account->createJobType(type);
        } else {
            qCDebug(ClientLogger) << "Updating existing schedule type:" << type->typeID();
            account->updateScheduleType(type);
        }
    }
}

void JobTypeListView::slotDeleteJobType()
{
    qCDebug(ClientLogger) << "JobTypeListView::slotDeleteJobType";
    DStandardItem *item = dynamic_cast<DStandardItem *>(m_modelJobType->item(m_iIndexCurrentHover));
    if (!item) {
        qCWarning(ClientLogger) << "Delete failed: No item selected";
        return;
    }

    AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(m_account_id);
    if (!account) {
        qCWarning(ClientLogger) << "Delete failed: Account not found for id" << m_account_id;
        return;
    }

    DScheduleType info = item->data(RoleJobTypeInfo).value<DScheduleType>();
    //TODO:获取日程编号
    QString typeNo = info.typeID();
    qCDebug(ClientLogger) << "Deleting schedule type:" << info.displayName() << "ID:" << typeNo;

    // Account guarantee: each account must keep at least one schedule type.
    DScheduleType::List typeList = account->getScheduleTypeList();
    int activeTypeCount = 0;
    for (const auto &t : typeList) {
        if (t->deleted() == 0) activeTypeCount++;
    }
    if (activeTypeCount <= 1) {
        qCDebug(ClientLogger) << "Cannot delete the last schedule type for account" << m_account_id;
        CScheduleCtrlDlg msgBox(this);
        msgBox.setText(tr("Cannot delete the last schedule type"));
        msgBox.setInformativeText(tr("Each account must keep at least one schedule type"));
        msgBox.addPushButton(tr("OK", "button"), true);
        msgBox.exec();
        return;
    }

    //TODO:根据帐户获取对应信息
    if (account->scheduleTypeIsUsed(typeNo)) {
        qCDebug(ClientLogger) << "Schedule type is in use, showing confirmation dialog";
        CScheduleCtrlDlg msgBox(this);
        msgBox.setText(tr("You are deleting an event type"));
        msgBox.setInformativeText(tr("All events under this type will be deleted and cannot be recovered"));
        msgBox.addPushButton(tr("Cancel", "button"), true);
        msgBox.addWaringButton(tr("Delete", "button"), true);
        msgBox.exec();
        if (msgBox.clickButton() == 0) {
            qCDebug(ClientLogger) << "Delete cancelled by user";
            return;
        } else if (msgBox.clickButton() == 1) {
            //删除日程类型时，后端会删除关联日程
            qCDebug(ClientLogger) << "User confirmed deletion of schedule type and associated events";
            account->deleteScheduleTypeByID(typeNo);
        }
    } else {
        qCDebug(ClientLogger) << "Schedule type not in use, deleting directly";
        account->deleteScheduleTypeByID(typeNo);
    }
}


void JobTypeListViewStyle::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // qCDebug(ClientLogger) << "JobTypeListViewStyle::paint";
    QStyleOptionViewItem opt = option;

    //draw line
    bool isDrawLine = index.data(RoleJobTypeLine).toBool();
    if (isDrawLine) {
        // qCDebug(ClientLogger) << "JobTypeListViewStyle::paint draw line";
        int y = opt.rect.y() + opt.rect.height() / 2;
        int x = opt.rect.x();
        int w = x + opt.rect.width();
        painter->fillRect(x, y, w, 1, qApp->palette().color(QPalette::Button));
        return;
    }
    opt.rect.adjust(0, 5, 0, -5);
    DStyledItemDelegate::paint(painter, opt, index);
    DScheduleType info = index.data(RoleJobTypeInfo).value<DScheduleType>();

    //draw icon
    painter->save();
    painter->setPen(QPen(QColor(0, 0, 0, int(255 * 0.1)), 2));
    painter->setBrush(QColor(info.typeColor().colorCode()));
    painter->drawEllipse(QRect(opt.rect.x() + 12, opt.rect.y() + 10, 16, 16));

    //draw text

    painter->setPen(qApp->palette().color(QPalette::Text));
    QFontMetrics fontMetr(painter->font());

    //如果为焦点,且不为系统自带颜色
    if (opt.state & QStyle::State_HasFocus && !info.typeColor().isSysColorInfo()) {
    }

    JobTypeListView *view = qobject_cast<JobTypeListView *>(parent());
    //如果当前的index为hover状态则空出图标位置
    QString displayName = info.displayName();
    // 获取当前字体的信息
    QFontMetrics fontMetrics(opt.font);
    // 当前文字长度是否大于显示框长度
    if (fontMetrics.horizontalAdvance(displayName) > (opt.rect.width() - OperationButtonsWidth)) {
        displayName = fontMetrics.elidedText(displayName, Qt::ElideRight, opt.rect.width() - OperationButtonsWidth); // 截取字符串长度用...代替
    }
    if (view && view->m_iIndexCurrentHover == index.row()) {
        painter->drawText(opt.rect.adjusted(38, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, displayName);
    } else {
        painter->drawText(opt.rect.adjusted(38, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, displayName);
    }

    painter->restore();
}


