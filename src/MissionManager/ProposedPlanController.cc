#include "ProposedPlanController.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QtMath>
#include <QtPositioning/QGeoCoordinate>

#include "AppSettings.h"
#include "QGCFileWatcher.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"

QGC_LOGGING_CATEGORY(ProposedPlanControllerLog, "PlanManager.ProposedPlanController")

namespace {

const QString kProposedPlanFolderName = QStringLiteral("Proposals");
const QString kReviewedPlanFolderName = QStringLiteral("Reviewed");
const QString kDiscardedPlanFolderName = QStringLiteral("Discarded");
constexpr double kProposedPlanDefaultSpeed = 5.0;

struct ProposedPlanRoute
{
    QList<QGeoCoordinate> points;
    bool returnsHome = false;
};

bool proposedPlanIsNavCommand(int command)
{
    switch (command) {
        case 16:  // MAV_CMD_NAV_WAYPOINT
        case 17:  // MAV_CMD_NAV_LOITER_UNLIM
        case 18:  // MAV_CMD_NAV_LOITER_TURNS
        case 19:  // MAV_CMD_NAV_LOITER_TIME
        case 21:  // MAV_CMD_NAV_LAND
        case 22:  // MAV_CMD_NAV_TAKEOFF
        case 31:  // MAV_CMD_NAV_LOITER_TO_ALT
        case 82:  // MAV_CMD_NAV_SPLINE_WAYPOINT
        case 84:  // MAV_CMD_NAV_VTOL_TAKEOFF
        case 85:  // MAV_CMD_NAV_VTOL_LAND
            return true;
        default:
            return false;
    }
}

void proposedPlanAddItems(const QJsonArray& items, ProposedPlanRoute& route)
{
    for (const QJsonValue& itemValue : items) {
        const QJsonObject item = itemValue.toObject();
        if (item.contains(QStringLiteral("TransectStyleComplexItem"))) {
            proposedPlanAddItems(
                item[QStringLiteral("TransectStyleComplexItem")].toObject()[QStringLiteral("Items")].toArray(), route);
            continue;
        }
        if (item.contains(QStringLiteral("Items"))) {
            proposedPlanAddItems(item[QStringLiteral("Items")].toArray(), route);
            continue;
        }

        const int command = item[QStringLiteral("command")].toInt();
        if (command == 20) {  // MAV_CMD_NAV_RETURN_TO_LAUNCH
            route.returnsHome = true;
            continue;
        }
        if (!proposedPlanIsNavCommand(command)) {
            continue;
        }

        const QJsonArray params = item[QStringLiteral("params")].toArray();
        if (params.count() < 7 || !params[4].isDouble() || !params[5].isDouble()) {
            continue;
        }
        const QGeoCoordinate coord(params[4].toDouble(), params[5].toDouble(), params[6].toDouble());
        if (!coord.isValid() || (coord.latitude() == 0 && coord.longitude() == 0)) {
            continue;
        }
        route.points.append(coord);
    }
}

QPointF proposedPlanProject(const QGeoCoordinate& origin, const QGeoCoordinate& coord)
{
    const double distance = origin.distanceTo(coord);
    const double azimuth = qDegreesToRadians(origin.azimuthTo(coord));
    return QPointF(distance * qSin(azimuth), -distance * qCos(azimuth));
}

}  // namespace

ProposedPlanController::ProposedPlanController(QObject* parent)
    : QObject(parent)
    , _watcher(new QGCFileWatcher(this))
{
    _watcher->setDebounceDelay(300);

    AppSettings* appSettings = SettingsManager::instance()->appSettings();
    connect(appSettings, &AppSettings::savePathsChanged, this, &ProposedPlanController::_updateFolder);

    _updateFolder();
}

ProposedPlanController::~ProposedPlanController() = default;

void ProposedPlanController::_updateFolder()
{
    const QString savePath = SettingsManager::instance()->appSettings()->savePath()->rawValue().toString();
    const QString folder = savePath.isEmpty() ? QString() : QDir(savePath).filePath(kProposedPlanFolderName);
    if (folder == _folder) {
        return;
    }

    _watcher->clear();
    _folder = folder;
    emit folderChanged();

    if (!_folder.isEmpty()) {
        if (!QDir().mkpath(_folder)) {
            qCWarning(ProposedPlanControllerLog) << "Unable to create proposals folder:" << _folder;
        } else {
            _watcher->watchDirectory(_folder, [this](const QString&) { refresh(); });
        }
    }

    refresh();
}

void ProposedPlanController::refresh()
{
    QFileInfoList files;
    if (!_folder.isEmpty()) {
        files =
            QDir(_folder).entryInfoList({QStringLiteral("*.") + QString::fromLatin1(AppSettings::planFileExtension)},
                                        QDir::Files | QDir::Readable, QDir::Time);
    }

    _pendingCount = static_cast<int>(files.count());

    // Newest first; a file that is still being written or is not a Plan is skipped until it changes again
    for (const QFileInfo& fileInfo : files) {
        if (_loadProposal(fileInfo.absoluteFilePath())) {
            emit proposalChanged();
            return;
        }
    }

    _clearProposal();
    emit proposalChanged();
}

QString ProposedPlanController::takeProposal(bool discard)
{
    if (_filePath.isEmpty()) {
        return QString();
    }

    const QString destFolder = QDir(_folder).filePath(discard ? kDiscardedPlanFolderName : kReviewedPlanFolderName);
    if (!QDir().mkpath(destFolder)) {
        qCWarning(ProposedPlanControllerLog) << "Unable to create folder:" << destFolder;
        return QString();
    }

    const QFileInfo sourceInfo(_filePath);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString destPath = QDir(destFolder)
                                 .filePath(QStringLiteral("%1-%2.%3")
                                               .arg(sourceInfo.completeBaseName(), stamp,
                                                    QString::fromLatin1(AppSettings::planFileExtension)));

    if (!QFile::rename(_filePath, destPath)) {
        qCWarning(ProposedPlanControllerLog) << "Unable to move proposal"
                                             << "from:" << _filePath << "to:" << destPath;
        return QString();
    }

    refresh();
    return destPath;
}

void ProposedPlanController::_clearProposal()
{
    _filePath.clear();
    _planName.clear();
    _source.clear();
    _prompt.clear();
    _validated = false;
    _waypointCount = 0;
    _distance = 0;
    _estimatedTime = 0;
    _maxAltitude = 0;
    _previewPath.clear();
    _previewWaypoints.clear();
    _hasPreviewHome = false;
    _previewHome = QPointF();
}

bool ProposedPlanController::_loadProposal(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qCDebug(ProposedPlanControllerLog) << "Skipping unreadable proposal:" << filePath << parseError.errorString();
        return false;
    }

    const QJsonObject json = doc.object();
    const QJsonObject mission = json[QStringLiteral("mission")].toObject();
    if (json[QStringLiteral("fileType")].toString() != QStringLiteral("Plan") || mission.isEmpty()) {
        qCDebug(ProposedPlanControllerLog) << "Skipping file that is not a Plan:" << filePath;
        return false;
    }

    ProposedPlanRoute route;
    proposedPlanAddItems(mission[QStringLiteral("items")].toArray(), route);
    if (route.points.isEmpty()) {
        qCDebug(ProposedPlanControllerLog) << "Skipping Plan with no waypoints:" << filePath;
        return false;
    }

    QGeoCoordinate home;
    const QJsonArray homeArray = mission[QStringLiteral("plannedHomePosition")].toArray();
    if (homeArray.count() >= 2 && homeArray[0].isDouble() && homeArray[1].isDouble()) {
        home = QGeoCoordinate(homeArray[0].toDouble(), homeArray[1].toDouble());
        if (home.latitude() == 0 && home.longitude() == 0) {
            home = QGeoCoordinate();
        }
    }

    QList<QGeoCoordinate> path = route.points;
    if (home.isValid()) {
        path.prepend(home);
        if (route.returnsHome) {
            path.append(home);
        }
    }

    _clearProposal();

    const QJsonObject meta = json[QStringLiteral("blackBlade")].toObject();
    _filePath = filePath;
    _planName = meta[QStringLiteral("name")].toString(QFileInfo(filePath).completeBaseName());
    _source = meta[QStringLiteral("source")].toString();
    _prompt = meta[QStringLiteral("prompt")].toString();
    _validated = meta[QStringLiteral("validated")].toBool(false);
    _waypointCount = static_cast<int>(route.points.count());

    for (qsizetype i = 1; i < path.count(); i++) {
        _distance += path[i - 1].distanceTo(path[i]);
    }
    for (const QGeoCoordinate& coord : std::as_const(route.points)) {
        _maxAltitude = qMax(_maxAltitude, coord.altitude());
    }

    constexpr int kMavTypeFixedWing = 1;
    const bool fixedWing = mission[QStringLiteral("vehicleType")].toInt() == kMavTypeFixedWing;
    double speed = mission[fixedWing ? QStringLiteral("cruiseSpeed") : QStringLiteral("hoverSpeed")].toDouble();
    if (speed <= 0) {
        speed = kProposedPlanDefaultSpeed;
    }
    _estimatedTime = _distance / speed;

    const QGeoCoordinate& origin = path.first();
    for (const QGeoCoordinate& coord : std::as_const(path)) {
        _previewPath.append(proposedPlanProject(origin, coord));
    }
    for (const QGeoCoordinate& coord : std::as_const(route.points)) {
        _previewWaypoints.append(proposedPlanProject(origin, coord));
    }
    if (home.isValid()) {
        _hasPreviewHome = true;
        _previewHome = proposedPlanProject(origin, home);
    }

    qCDebug(ProposedPlanControllerLog) << "Proposal:" << filePath << "waypoints:" << _waypointCount
                                       << "distance:" << _distance;
    return true;
}
