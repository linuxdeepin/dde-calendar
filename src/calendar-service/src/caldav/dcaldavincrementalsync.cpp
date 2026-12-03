// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "dcaldavincrementalsync.h"

#include "dcaldavdiscovery.h"
#include "dcaldavutils.h"
#include "commondef.h"


namespace {

const QString kNoSyncTokenMarker = QStringLiteral("dde-calendar:no-sync-token");

QString parseFailureMessage()
{
    return QStringLiteral(
        "Unable to parse the data returned by the server. Please verify the server address or try again later.");
}

QString uidFromCalendarData(const QString &calendarData)
{
    QString logicalLine;
    const auto uidFromLogicalLine = [](const QString &line) {
        const int separator = line.indexOf(QLatin1Char(':'));
        if (separator < 1) {
            return QString();
        }
        const QString propertyName = line.left(separator);
        if (propertyName.compare(QStringLiteral("UID"), Qt::CaseInsensitive) == 0
            || propertyName.startsWith(QStringLiteral("UID;"), Qt::CaseInsensitive)) {
            return line.mid(separator + 1);
        }
        return QString();
    };

    int lineStart = 0;
    while (lineStart <= calendarData.size()) {
        int lineEnd = calendarData.indexOf(QLatin1Char('\n'), lineStart);
        if (lineEnd < 0) {
            lineEnd = calendarData.size();
        }
        int lineLength = lineEnd - lineStart;
        if (lineLength > 0 && calendarData.at(lineEnd - 1) == QLatin1Char('\r')) {
            --lineLength;
        }
        const QStringView line = QStringView(calendarData).mid(lineStart, lineLength);
        const bool foldedLine = !line.isEmpty()
            && (line.at(0) == QLatin1Char(' ') || line.at(0) == QLatin1Char('\t'));
        if (foldedLine && !logicalLine.isEmpty()) {
            logicalLine.append(line.mid(1));
        } else {
            if (!logicalLine.isEmpty()) {
                const QString uid = uidFromLogicalLine(logicalLine);
                if (!uid.isEmpty()) {
                    return uid;
                }
            }
            logicalLine = line.toString();
        }

        if (lineEnd == calendarData.size()) {
            break;
        }
        lineStart = lineEnd + 1;
    }

    return uidFromLogicalLine(logicalLine);
}

bool hasEventComponent(const QString &calendarData)
{
    return calendarData.contains(QStringLiteral("BEGIN:VEVENT"), Qt::CaseInsensitive);
}


} // namespace

DCalDavIncrementalSync::DCalDavIncrementalSync(QObject *parent)
    : QObject(parent)
    , m_transport()
{
}

void DCalDavIncrementalSync::cancel(bool notifyCallback)
{
    if (!m_running) {
        return;
    }
    m_transport.cancel();
    if (notifyCallback) {
        finish(false, QStringLiteral("CalDAV calendar synchronization cancelled."),
               DCalDavErrorCode::Unknown);
        return;
    }
    m_request.password.clear();
    m_callback = Callback();
    m_running = false;
}

void DCalDavIncrementalSync::start(const Request &request, const Callback &callback)
{
    if (m_running) {
        return;
    }

    m_request = request;
    m_callback = callback;
    m_result = Result();
    m_pendingResources.clear();
    m_getFallbackResources.clear();
    m_getFallbackNextIndex = 0;
    m_getFallbackInFlight = 0;
    m_getFallbackFailed = false;
    m_mappingByHref.clear();
    m_remoteHrefs.clear();
    m_resourceIndex = 0;
    m_hasCompleteRemoteResourceList = false;
    m_running = true;

    if (!DCalDavTransport::isSecureUrl(request.calendarUrl) || request.username.isEmpty()) {
        finish(false, QStringLiteral("Invalid CalDAV calendar URL or username."));
        return;
    }

    for (const DCalDavEventMappingInfo &mapping : request.existingMappings) {
        if (!mapping.href.isEmpty()) {
            m_mappingByHref.insert(mapping.href, mapping);
        }
    }

    // Always reconcile against the complete calendar inventory so sync
    // completion means local resources match the server's current resource set.
    sendResourceListRequest();
}

void DCalDavIncrementalSync::sendResourceListRequest()
{
    const DCalDavTransport::Request request = DCalDavCalendarQuery::resourceListRequest(
        m_request.calendarUrl, m_request.username, m_request.password);
    m_transport.send(request, [this](const DCalDavTransport::Response &response) {
        if (response.httpStatus == 404) {
            m_hasCompleteRemoteResourceList = true;
            m_remoteHrefs.clear();
            appendDeletedResources();
            m_result.syncToken = kNoSyncTokenMarker;
            finish(true);
            return;
        }
        if (response.error != DCalDavTransport::NoError) {
            qCWarning(ServiceLogger) << "CalDAV resource list request failed"
                                     << "endpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                                     << "httpStatus:" << response.httpStatus
                                     << "transportError:" << static_cast<int>(response.error);
            m_result.failureResponse = response;
            finish(false, DCalDavUtils::transportErrorText(response));
            return;
        }

        DCalDavCalendarQuery::ResourceList resources;
        QString errorMessage;
        if (!DCalDavCalendarQuery::parseResourceList(response.body, resources, &errorMessage)) {
            qCWarning(ServiceLogger) << "Unable to parse CalDAV resource list"
                                     << "details:" << errorMessage;
            finish(false, parseFailureMessage(), DCalDavErrorCode::ParseError);
            return;
        }

        const QUrl baseUrl = response.finalUrl.isValid() ? response.finalUrl : m_request.calendarUrl;
        int collectionResourceCount = 0;
        int metadataOnlyResourceCount = 0;
        int pendingResourceCount = 0;
        for (DCalDavCalendarQuery::Resource resource : resources) {
            resource.href = DCalDavDiscovery::resolveHref(baseUrl, resource.href).toString();
            if (resource.href.isEmpty()) {
                qCWarning(ServiceLogger) << "CalDAV inventory contains an invalid resource URL"
                                         << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl);
                finish(false, parseFailureMessage(), DCalDavErrorCode::ParseError);
                return;
            }
            const QUrl resourceUrl(resource.href);
            if (resourceUrl == m_request.calendarUrl || resourceUrl.path().endsWith(QLatin1Char('/'))) {
                ++collectionResourceCount;
                continue;
            }
            if (resource.calendarData.isEmpty()) {
                ++metadataOnlyResourceCount;
            }
            m_remoteHrefs.insert(resource.href);
            const auto mapping = m_mappingByHref.constFind(resource.href);
            if (mapping == m_mappingByHref.constEnd() || resource.etag.isEmpty()
                || mapping->etag != resource.etag) {
                m_pendingResources.append(resource);
                ++pendingResourceCount;
            }
        }

        // Only treat the inventory as complete after every resource URL has
        // been validated; otherwise missing mappings must not be deleted.
        m_hasCompleteRemoteResourceList = true;
        qCDebug(ServiceLogger) << "CalDAV resource list processed"
                               << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                               << "responseResourceCount:" << resources.size()
                               << "collectionResourceCount:" << collectionResourceCount
                               << "metadataOnlyResourceCount:" << metadataOnlyResourceCount
                               << "pendingResourceCount:" << pendingResourceCount;
        fetchNextResource();
    });
}

void DCalDavIncrementalSync::appendResourceCalendarData(
    const DCalDavCalendarQuery::Resource &resource, const QString &calendarData)
{
    DCalDavCalendarQuery::RemoteEvent event;
    event.href = resource.href;
    event.etag = resource.etag;
    event.contentType = resource.contentType;
    event.calendarData = calendarData;
    appendRemoteEvent(event);
}

void DCalDavIncrementalSync::appendSkippedResource(
    const DCalDavCalendarQuery::RemoteEvent &event, const QString &reason)
{
    if (event.href.isEmpty()) {
        return;
    }

    DCalDavSkippedResource resource;
    resource.calendarId = m_request.calendarId;
    resource.href = event.href;
    resource.etag = event.etag;
    resource.reason = reason;
    m_result.skippedResources.append(resource);
}

void DCalDavIncrementalSync::appendRemoteEvent(DCalDavCalendarQuery::RemoteEvent event)
{
    event.uid = uidFromCalendarData(event.calendarData);
    const bool hasEvent = hasEventComponent(event.calendarData);
    QString malformedReason;
    if (event.calendarData.isEmpty()) {
        malformedReason = QStringLiteral("missing-calendar-data");
    } else if (!hasEvent) {
        malformedReason = QStringLiteral("missing-vevent");
    } else if (event.uid.isEmpty()) {
        malformedReason = QStringLiteral("missing-vevent-uid");
    }
    if (!malformedReason.isEmpty()) {
        qCWarning(ServiceLogger) << "Skipping malformed remote CalDAV resource"
                                 << "href:" << event.href
                                 << "calendarDataEmpty:" << event.calendarData.isEmpty()
                                 << "hasEventComponent:" << hasEvent
                                 << "uidPresent:" << !event.uid.isEmpty();
        appendSkippedResource(event, malformedReason);
        return;
    }

    DSchedule::Ptr schedule;
    QString mappingError;
    if (!DCalDavEventMapper::toSchedule(event, schedule, &mappingError)) {
        qCWarning(ServiceLogger) << "Skipping unparsable remote CalDAV resource"
                                 << "href:" << event.href
                                 << "details:" << mappingError;
        appendSkippedResource(event, QStringLiteral("event-mapping-failed"));
        return;
    }
    m_result.clearedSkippedResourceHrefs.append(event.href);
    m_result.remoteEvents.append(event);
    m_result.schedules.append(schedule);
}

void DCalDavIncrementalSync::fetchNextResource()
{
    if (m_resourceIndex >= m_pendingResources.size()) {
        if (!m_result.skippedResources.isEmpty()) {
            finish(false,
                   QStringLiteral("One or more CalDAV event resources could not be imported."),
                   DCalDavErrorCode::ParseError);
            return;
        }
        if (m_hasCompleteRemoteResourceList) {
            appendDeletedResources();
        }
        if (m_result.syncToken.isEmpty()) {
            m_result.syncToken = kNoSyncTokenMarker;
        }
        finish(true);
        return;
    }

    constexpr int kMultiGetBatchSize = 50;
    DCalDavCalendarQuery::ResourceList resourcesForMultiGet;
    while (m_resourceIndex < m_pendingResources.size()
           && resourcesForMultiGet.size() < kMultiGetBatchSize) {
        const DCalDavCalendarQuery::Resource resource = m_pendingResources.at(m_resourceIndex++);
        if (resource.calendarData.isEmpty()) {
            resourcesForMultiGet.append(resource);
            continue;
        }

        appendResourceCalendarData(resource, resource.calendarData);
    }

    if (resourcesForMultiGet.isEmpty()) {
        fetchNextResource();
        return;
    }
    requestCalendarDataBatch(resourcesForMultiGet);
}

void DCalDavIncrementalSync::requestCalendarDataBatch(
    const DCalDavCalendarQuery::ResourceList &resources)
{
    QStringList resourceHrefs;
    resourceHrefs.reserve(resources.size());
    for (const DCalDavCalendarQuery::Resource &resource : resources) {
        resourceHrefs.append(resource.href);
    }

    qCDebug(ServiceLogger) << "CalDAV fetching event data with calendar-multiget"
                             << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                             << "resourceCount:" << resources.size();
    const DCalDavTransport::Request request = DCalDavCalendarQuery::resourceMultiGetRequest(
        m_request.calendarUrl, m_request.username, m_request.password, resourceHrefs);
    m_transport.send(request, [this, resources](const DCalDavTransport::Response &response) {
        if (response.httpStatus == 403 || response.httpStatus == 404
            || response.httpStatus == 405 || response.httpStatus == 501) {
            qCWarning(ServiceLogger) << "CalDAV calendar-multiget is unavailable; using GET fallback"
                                     << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                                     << "resourceCount:" << resources.size()
                                     << "httpStatus:" << response.httpStatus;
            m_result.failureResponse = DCalDavTransport::Response();
            fetchResourceByGet(resources);
            return;
        }
        if (response.error != DCalDavTransport::NoError) {
            qCWarning(ServiceLogger) << "CalDAV calendar-multiget request failed"
                                     << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                                     << "resourceCount:" << resources.size()
                                     << "httpStatus:" << response.httpStatus
                                     << "transportError:" << static_cast<int>(response.error);
            m_result.failureResponse = response;
            finish(false, DCalDavUtils::transportErrorText(response));
            return;
        }

        DCalDavCalendarQuery::RemoteEventList events;
        QString errorMessage;
        if (!DCalDavCalendarQuery::parseResponse(response.body, events, &errorMessage)) {
            qCWarning(ServiceLogger) << "Unable to parse CalDAV calendar-multiget response"
                                     << "details:" << errorMessage;
            finish(false, parseFailureMessage(), DCalDavErrorCode::ParseError);
            return;
        }

        const QUrl baseUrl = response.finalUrl.isValid() ? response.finalUrl : m_request.calendarUrl;
        QHash<QString, DCalDavCalendarQuery::RemoteEvent> eventByHref;
        for (DCalDavCalendarQuery::RemoteEvent event : events) {
            event.href = DCalDavDiscovery::resolveHref(baseUrl, event.href).toString();
            if (!event.href.isEmpty()) {
                eventByHref.insert(event.href, event);
            }
        }

        DCalDavCalendarQuery::ResourceList fallbackResources;
        int fetchedCount = 0;
        for (DCalDavCalendarQuery::Resource resource : resources) {
            const auto eventIt = eventByHref.constFind(resource.href);
            if (eventIt == eventByHref.constEnd()) {
                fallbackResources.append(resource);
                continue;
            }
            if (eventIt->deleted) {
                appendDeletedResource(resource);
                continue;
            }
            if (eventIt->calendarData.isEmpty()) {
                fallbackResources.append(resource);
                continue;
            }

            const DCalDavCalendarQuery::RemoteEvent &event = eventIt.value();
            if (!event.etag.isEmpty()) {
                resource.etag = event.etag;
            }
            if (!event.contentType.isEmpty()) {
                resource.contentType = event.contentType;
            }
            appendResourceCalendarData(resource, event.calendarData);
            ++fetchedCount;
        }

        qCDebug(ServiceLogger) << "CalDAV calendar-multiget response processed"
                               << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                               << "requestedResourceCount:" << resources.size()
                               << "calendarDataCount:" << fetchedCount
                               << "getFallbackCount:" << fallbackResources.size();
        if (!fallbackResources.isEmpty()) {
            fetchResourceByGet(fallbackResources);
            return;
        }
        fetchNextResource();
    });
}

void DCalDavIncrementalSync::fetchResourceByGet(
    const DCalDavCalendarQuery::ResourceList &resources)
{
    m_getFallbackResources = resources;
    m_getFallbackNextIndex = 0;
    m_getFallbackInFlight = 0;
    m_getFallbackFailed = false;
    pumpResourceGetFallback();
}

void DCalDavIncrementalSync::pumpResourceGetFallback()
{
    // Bound parallelism to reduce serial GET fallback latency without
    // overwhelming CalDAV servers that reject calendar-multiget.
    constexpr int kMaximumConcurrentGets = 3;
    while (m_running && !m_getFallbackFailed
           && m_getFallbackInFlight < kMaximumConcurrentGets
           && m_getFallbackNextIndex < m_getFallbackResources.size()) {
        const DCalDavCalendarQuery::Resource resource =
            m_getFallbackResources.at(m_getFallbackNextIndex++);
        qCDebug(ServiceLogger) << "CalDAV event requires GET fallback after calendar-multiget"
                               << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                               << "resourcePresent:" << !resource.href.isEmpty()
                               << "contentType:" << resource.contentType
                               << "etagPresent:" << !resource.etag.isEmpty();
        const DCalDavTransport::Request request = DCalDavCalendarQuery::resourceGetRequest(
            QUrl(resource.href), m_request.username, m_request.password);
        ++m_getFallbackInFlight;
        m_transport.send(request, [this, resource](const DCalDavTransport::Response &response) {
            if (!m_running) {
                return;
            }
            --m_getFallbackInFlight;
            if (response.httpStatus == 404) {
                appendDeletedResource(resource);
            } else if (response.error != DCalDavTransport::NoError) {
                qCWarning(ServiceLogger) << "CalDAV event GET fallback failed"
                                         << "calendarEndpoint:" << DCalDavTransport::urlForLog(m_request.calendarUrl)
                                         << "resourcePresent:" << !resource.href.isEmpty()
                                         << "httpStatus:" << response.httpStatus
                                         << "transportError:" << static_cast<int>(response.error);
                if (!m_getFallbackFailed) {
                    m_getFallbackFailed = true;
                    m_result.failureResponse = response;
                    m_result.errorMessage = DCalDavUtils::transportErrorText(response);
                }
            } else {
                appendResourceCalendarData(resource, QString::fromUtf8(response.body));
            }

            if (m_getFallbackFailed) {
                if (m_getFallbackInFlight == 0) {
                    finish(false, m_result.errorMessage);
                }
                return;
            }
            pumpResourceGetFallback();
        });
    }

    if (m_running && !m_getFallbackFailed && m_getFallbackInFlight == 0
        && m_getFallbackNextIndex >= m_getFallbackResources.size()) {
        m_getFallbackResources.clear();
        m_getFallbackNextIndex = 0;
        fetchNextResource();
    }
}

void DCalDavIncrementalSync::appendDeletedResource(
    const DCalDavCalendarQuery::Resource &resource)
{
    if (!resource.href.isEmpty()) {
        m_result.clearedSkippedResourceHrefs.append(resource.href);
    }
    const auto mapping = m_mappingByHref.constFind(resource.href);
    if (mapping == m_mappingByHref.constEnd()) {
        return;
    }

    DCalDavCalendarQuery::RemoteEvent event;
    event.href = resource.href;
    event.uid = mapping->uid;
    event.deleted = true;
    m_result.remoteEvents.append(event);
}

void DCalDavIncrementalSync::appendDeletedResources()
{
    for (auto it = m_mappingByHref.constBegin(); it != m_mappingByHref.constEnd(); ++it) {
        if (m_remoteHrefs.contains(it.key())) {
            continue;
        }
        DCalDavCalendarQuery::RemoteEvent event;
        event.href = it.key();
        event.uid = it->uid;
        event.deleted = true;
        m_result.remoteEvents.append(event);
    }
    for (const DCalDavSkippedResource &resource : m_request.existingSkippedResources) {
        if (!resource.href.isEmpty() && !m_remoteHrefs.contains(resource.href)) {
            m_result.clearedSkippedResourceHrefs.append(resource.href);
        }
    }
}

void DCalDavIncrementalSync::finish(bool success, const QString &errorMessage,
                                    DCalDavErrorCode failureCode)
{
    if (!m_running) {
        return;
    }

    m_result.success = success;
    m_result.errorMessage = errorMessage;
    m_result.failureCode = success ? DCalDavErrorCode::NoError : failureCode;
    m_request.password.clear();
    m_running = false;
    if (m_callback) {
        const Callback callback = m_callback;
        m_callback = Callback();
        callback(m_result);
    }
}
