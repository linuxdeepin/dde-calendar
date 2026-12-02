// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "caldavaccountlistwidget.h"

#include "accountitem.h"
#include "accountmanager.h"
#include "dcaldavaccountstatus.h"
#include "dcaldavprofile.h"
#include "caldavprovidericon.h"

#include <QCoreApplication>
#include <QIcon>
#include <DFloatingMessage>
#include <DLabel>
#include <DGuiApplicationHelper>
#include <DMessageManager>
#include <DPalette>
#include <DFontSizeManager>
#include <QHBoxLayout>
#include <QPalette>
#include <QTimer>
#include <QVBoxLayout>

#include <DSpinner>
#include <DToolButton>

#include <DBackgroundGroup>
#include <DPushButton>




namespace {


QString accountTitle(const DAccount::Ptr &account, const DCalDavAccountStatus &status)
{
    QString title = account->displayName();
    title = DCalDavProviderProfile::accountDisplayName(
        static_cast<DCalDavProviderProfile::ProviderType>(status.providerType), title);
    return title;
}

QString syncTimeLabel()
{
    return QCoreApplication::translate("CalDavAccountListWidget", "Last sync time");
}

QString syncTimeValue(const DCalDavAccountStatus &status)
{
    if (status.syncStatus != DCalDavSyncStatus::Succeeded
        || !status.lastSuccessfulSync.isValid()) {
        return {};
    }

    const QString time = status.lastSuccessfulSync.toLocalTime().toString(
        QStringLiteral("yyyy/MM/dd HH:mm"));
    return QStringLiteral("(%1)").arg(time);
}

QIcon syncFailureIcon()
{
    return QIcon(QStringLiteral(
        ":/icons/deepin/builtin/icons/dde_calendar_sync_failed_32px.svg"));
}

void updateEmptyStateTextStyle(Dtk::Widget::DLabel *label)
{
    Dtk::Widget::DFontSizeManager::instance()->bind(
        label, Dtk::Widget::DFontSizeManager::T8);
    QColor textColor = Dtk::Gui::DGuiApplicationHelper::instance()->themeType()
            == Dtk::Gui::DGuiApplicationHelper::DarkType
        ? QColor(Qt::white)
        : QColor(Qt::black);
    textColor.setAlphaF(0.5);
    Dtk::Gui::DPalette palette = label->palette();
    palette.setColor(Dtk::Gui::DPalette::WindowText, textColor);
    label->setPalette(palette);
}


} // namespace

CalDavAccountListWidget::CalDavAccountListWidget(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    QWidget *cards = new QWidget(this);
    m_cardsLayout = new QVBoxLayout(cards);
    m_cardsLayout->setContentsMargins(0, 0, 0, 0);
    m_cardsLayout->setSpacing(10);
    layout->addWidget(cards);

    connect(gAccountManager, &AccountManager::signalAccountUpdate,
            this, &CalDavAccountListWidget::slotAccountUpdate);
    connect(gAccountManager, &AccountManager::signalCalDavAccountStatusChanged,
            this, &CalDavAccountListWidget::slotStatusChanged);
    connect(gAccountManager, &AccountManager::signalCalDavSyncPendingChanged,
            this, &CalDavAccountListWidget::rebuildCards);
    connect(gAccountManager, &AccountManager::signalCalDavAccountStatusReady,
            this, &CalDavAccountListWidget::rebuildCards);
    rebuildCards();
    for (const AccountItem::Ptr &item : gAccountManager->getAccountList()) {
        if (!item.isNull() && item->getAccount()->accountType() == DAccount::Account_CalDav) {
            showConflictNotice(item->getAccount()->accountID());
        }
    }
}

bool CalDavAccountListWidget::eventFilter(QObject *watched, QEvent *event)
{
    QWidget *accountRow = qobject_cast<QWidget *>(watched);
    if (accountRow == nullptr) {
        return QWidget::eventFilter(watched, event);
    }

    Dtk::Widget::DToolButton *deleteButton = accountRow->findChild<Dtk::Widget::DToolButton *>();
    if (deleteButton == nullptr) {
        return QWidget::eventFilter(watched, event);
    }

    if (event->type() == QEvent::Enter) {
        deleteButton->show();
    } else if (event->type() == QEvent::Leave) {
        deleteButton->hide();
    }

    return QWidget::eventFilter(watched, event);
}

void CalDavAccountListWidget::rebuildCards()
{
    while (QLayoutItem *item = m_cardsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    QList<AccountItem::Ptr> calDavAccounts;
    for (const AccountItem::Ptr &item : gAccountManager->getAccountList()) {
        if (!item.isNull() && item->getAccount()->accountType() == DAccount::Account_CalDav) {
            calDavAccounts.append(item);
        }
    }

    if (calDavAccounts.isEmpty()) {
        QVBoxLayout *emptyLayout = new QVBoxLayout;
        Dtk::Widget::DBackgroundGroup *emptyGroup = new Dtk::Widget::DBackgroundGroup(
            emptyLayout, m_cardsLayout->parentWidget());
        emptyGroup->setItemSpacing(0);
        emptyGroup->setItemMargins(QMargins(0, 0, 0, 0));
        emptyGroup->setBackgroundRole(QPalette::Window);
        emptyGroup->setUseWidgetBackground(false);

        QWidget *emptyRow = new QWidget(emptyGroup);
        emptyRow->setFixedHeight(48);
        QHBoxLayout *emptyRowLayout = new QHBoxLayout(emptyRow);
        emptyRowLayout->setContentsMargins(10, 0, 10, 0);
        emptyRowLayout->setSpacing(6);

        Dtk::Widget::DLabel *iconLabel = new Dtk::Widget::DLabel(emptyRow);
        iconLabel->setFixedSize(36, 36);
        iconLabel->setPixmap(QIcon(QStringLiteral(":/icons/deepin/builtin/icons/dde_calendar_third_party_36px.svg"))
                                 .pixmap(36, 36));
        emptyRowLayout->addWidget(iconLabel);

        Dtk::Widget::DLabel *emptyLabel = new Dtk::Widget::DLabel(tr("Not added"), emptyRow);
        emptyLabel->setTextFormat(Qt::PlainText);
        emptyLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        updateEmptyStateTextStyle(emptyLabel);
        connect(Dtk::Gui::DGuiApplicationHelper::instance(),
                &Dtk::Gui::DGuiApplicationHelper::themeTypeChanged,
                emptyLabel,
                [emptyLabel]() { updateEmptyStateTextStyle(emptyLabel); });
        emptyRowLayout->addWidget(emptyLabel);
        emptyRowLayout->addStretch();

        Dtk::Widget::DPushButton *addButton = new Dtk::Widget::DPushButton(tr("Add"), emptyRow);
        addButton->setFixedSize(98, 36);
        addButton->setObjectName("AddButton");
        addButton->setAccessibleName("AddButton");
        connect(addButton, &Dtk::Widget::DPushButton::clicked,
                this, &CalDavAccountListWidget::addAccountRequested);
        emptyRowLayout->addWidget(addButton);

        emptyLayout->addWidget(emptyRow);
        m_cardsLayout->addWidget(emptyGroup);
        return;
    }

    for (const AccountItem::Ptr &item : calDavAccounts) {
        const DAccount::Ptr account = item->getAccount();
        const DCalDavAccountStatus status = gAccountManager->getCalDavAccountStatus(
            account->accountID());
        const QString accountID = account->accountID();

        QVBoxLayout *accountLayout = new QVBoxLayout;
        Dtk::Widget::DBackgroundGroup *accountGroup = new Dtk::Widget::DBackgroundGroup(
            accountLayout, m_cardsLayout->parentWidget());
        accountGroup->setItemSpacing(1);
        accountGroup->setItemMargins(QMargins(0, 0, 0, 0));
        accountGroup->setBackgroundRole(QPalette::Window);
        accountGroup->setUseWidgetBackground(false);

        QWidget *accountRow = new QWidget(accountGroup);
        accountRow->setFixedHeight(36);
        accountRow->installEventFilter(this);
        QHBoxLayout *accountRowLayout = new QHBoxLayout(accountRow);
        accountRowLayout->setContentsMargins(10, 0, 10, 0);
        accountRowLayout->setSpacing(8);

        Dtk::Widget::DLabel *iconLabel = new Dtk::Widget::DLabel(accountRow);
        iconLabel->setFixedSize(24, 24);
        iconLabel->setPixmap(CalDavAccountUi::providerIcon(static_cast<DCalDavProviderProfile::ProviderType>(status.providerType))
                                 .pixmap(24, 24));
        accountRowLayout->addWidget(iconLabel);

        Dtk::Widget::DLabel *nameLabel = new Dtk::Widget::DLabel(accountTitle(account, status), accountRow);
        nameLabel->setTextFormat(Qt::PlainText);
        nameLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        accountRowLayout->addWidget(nameLabel);
        accountRowLayout->addStretch();

        Dtk::Widget::DToolButton *deleteButton = new Dtk::Widget::DToolButton(accountRow);
        deleteButton->setAutoRaise(true);
        deleteButton->setAttribute(Qt::WA_Hover, true);
        deleteButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        deleteButton->setFocusPolicy(Qt::NoFocus);
        deleteButton->setFixedSize(28, 28);
        deleteButton->setIcon(QIcon::fromTheme("dde_calendar_delete"));
        deleteButton->setIconSize(QSize(16, 16));
        deleteButton->hide();
        const bool pendingOperations = status.pendingOperationCount > 0;
        deleteButton->setToolTip(pendingOperations ? tr("Pending synchronization") : tr("Delete"));
        deleteButton->setEnabled(true);
        connect(deleteButton, &Dtk::Widget::DToolButton::clicked, this, [this, accountID]() {
            emit deleteAccountRequested(accountID);
        });
        accountRowLayout->addWidget(deleteButton);
        accountLayout->addWidget(accountRow);

        QWidget *statusRow = new QWidget(accountGroup);
        statusRow->setFixedHeight(48);
        QHBoxLayout *statusLayout = new QHBoxLayout(statusRow);
        statusLayout->setContentsMargins(10, 0, 10, 0);
        statusLayout->setSpacing(6);

        const AccountManager::CalDavSyncUiState syncState =
            gAccountManager->calDavSyncUiState(accountID, status.syncStatus);
        const bool pendingSync = syncState.pending;
        const bool running = syncState.running;
        const bool pendingDelete = status.pendingDeleteCount > 0;
        const bool failed = syncState.failed;

        const bool showResultIcon = (!pendingSync && status.conflictCount > 0) || failed;
        QWidget *timeWidget = new QWidget(statusRow);
        QHBoxLayout *timeLayout = new QHBoxLayout(timeWidget);
        timeLayout->setContentsMargins(0, 0, 0, 0);
        timeLayout->setSpacing(6);

        Dtk::Widget::DLabel *timeLabel = new Dtk::Widget::DLabel(syncTimeLabel(), timeWidget);
        timeLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        timeLayout->addWidget(timeLabel);

        if (showResultIcon) {
            Dtk::Widget::DLabel *resultIconLabel = new Dtk::Widget::DLabel(timeWidget);
            resultIconLabel->setFixedSize(16, 16);
            resultIconLabel->setPixmap(syncFailureIcon().pixmap(16, 16));
            timeLayout->addWidget(resultIconLabel);
        } else if (running || pendingDelete) {
            Dtk::Widget::DSpinner *stateSpinner = new Dtk::Widget::DSpinner(timeWidget);
            stateSpinner->setFixedSize(16, 16);
            stateSpinner->start();
            timeLayout->addWidget(stateSpinner);
        }

        const QString timeValue = running ? QString() : syncTimeValue(status);
        if (!timeValue.isEmpty()) {
            Dtk::Widget::DLabel *timeValueLabel = new Dtk::Widget::DLabel(timeValue, timeWidget);
            Dtk::Widget::DFontSizeManager::instance()->bind(timeValueLabel,
                                                             Dtk::Widget::DFontSizeManager::T8);
            timeValueLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
            timeLayout->addWidget(timeValueLabel);
        }
        statusLayout->addWidget(timeWidget);

        if (status.conflictCount > 0 && !pendingSync) {
            Dtk::Widget::DLabel *stateLabel = new Dtk::Widget::DLabel(tr("Sync conflict"), statusRow);
            stateLabel->setToolTip(tr("A synchronization conflict was detected. The server version will replace the local changes."));
            statusLayout->addWidget(stateLabel);
        } else if (running || pendingDelete || failed) {
            const QString failureReason = AccountManager::calDavFailureReason(status);
            const QString stateText = failed
                ? tr("Sync Failed")
                : tr("Syncing...");
            Dtk::Widget::DLabel *stateLabel = new Dtk::Widget::DLabel(stateText, statusRow);
            stateLabel->setForegroundRole(Dtk::Gui::DPalette::TextTips);
            Dtk::Widget::DFontSizeManager::instance()->bind(stateLabel,
                                                             Dtk::Widget::DFontSizeManager::T8);
            stateLabel->setToolTip(failed ? failureReason : QString());
            stateLabel->setElideMode(Qt::ElideRight);
            stateLabel->setMinimumWidth(0);
            stateLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            statusLayout->addWidget(stateLabel);
        }

        statusLayout->addStretch();
        Dtk::Widget::DPushButton *syncButton = new Dtk::Widget::DPushButton(tr("Sync Now"), statusRow);
        syncButton->setFixedSize(98, 36);
        syncButton->setEnabled(!running);
        connect(syncButton, &Dtk::Widget::DPushButton::clicked, this, [accountID, syncButton]() {
            syncButton->setEnabled(false);
            gAccountManager->downloadByAccountID(accountID);
        });
        statusLayout->addWidget(syncButton);
        accountLayout->addWidget(statusRow);

        m_cardsLayout->addWidget(accountGroup);
    }
}

void CalDavAccountListWidget::slotAccountUpdate()
{
    rebuildCards();
}

void CalDavAccountListWidget::slotStatusChanged(const QString &accountID)
{
    const DCalDavAccountStatus status = gAccountManager->getCalDavAccountStatus(accountID);
    if (status.conflictCount <= 0) {
        m_conflictNotices.remove(accountID);
    }

    rebuildCards();
    showConflictNotice(accountID);
}

void CalDavAccountListWidget::showConflictNotice(const QString &accountID)
{
    if (accountID.isEmpty() || m_conflictNotices.contains(accountID)) {
        return;
    }
    const DCalDavAccountStatus status = gAccountManager->getCalDavAccountStatus(accountID);
    if (status.conflictCount <= 0) {
        return;
    }
    m_conflictNotices.insert(accountID);
    QTimer::singleShot(0, this, [this, accountID]() {
        Dtk::Widget::DFloatingMessage *message = new Dtk::Widget::DFloatingMessage(
            Dtk::Widget::DFloatingMessage::TransientType);
        message->setIcon(QIcon::fromTheme(QStringLiteral("dialog-error")));
        message->setMessage(
            tr("A synchronization conflict was detected. The server version will replace the local changes."));
        message->setDuration(2000);
        Dtk::Widget::DMessageManager::instance()->sendMessage(window(), message);

        gAccountManager->resolveAllCalDavConflicts(accountID, false);
    });
}
