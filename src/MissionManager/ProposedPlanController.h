#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointF>
#include <QtCore/QString>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

class QGCFileWatcher;

/// Watches the Proposals folder for Plan files written by other apps (for example an AI assistant's MCP server)
/// and exposes the newest one so Plan view can show it for review before anything is uploaded to the vehicle.
///
/// A proposal is a normal .plan file. It may carry an optional top-level "blackBlade" object:
/// { "source": "Claude", "name": "...", "prompt": "...", "validated": true }
class ProposedPlanController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    Q_PROPERTY(bool hasProposal READ hasProposal NOTIFY proposalChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY proposalChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY proposalChanged)
    Q_PROPERTY(QString planName READ planName NOTIFY proposalChanged)
    Q_PROPERTY(QString source READ source NOTIFY proposalChanged)
    Q_PROPERTY(QString prompt READ prompt NOTIFY proposalChanged)
    Q_PROPERTY(bool validated READ validated NOTIFY proposalChanged)
    Q_PROPERTY(int waypointCount READ waypointCount NOTIFY proposalChanged)
    Q_PROPERTY(double distance READ distance NOTIFY proposalChanged)            ///< meters
    Q_PROPERTY(double estimatedTime READ estimatedTime NOTIFY proposalChanged)  ///< seconds
    Q_PROPERTY(double maxAltitude READ maxAltitude NOTIFY proposalChanged)      ///< meters
    // Preview points are QPointF in meters east (x) and south (y) of the first point of the path
    Q_PROPERTY(QVariantList previewPath READ previewPath NOTIFY proposalChanged)
    Q_PROPERTY(QVariantList previewWaypoints READ previewWaypoints NOTIFY proposalChanged)
    Q_PROPERTY(bool hasPreviewHome READ hasPreviewHome NOTIFY proposalChanged)
    Q_PROPERTY(QPointF previewHome READ previewHome NOTIFY proposalChanged)

public:
    explicit ProposedPlanController(QObject* parent = nullptr);
    ~ProposedPlanController() override;

    /// Moves the current proposal out of the inbox and returns its new path.
    /// @param discard true: moves it to Discarded, false: moves it to Reviewed so it can be loaded
    Q_INVOKABLE QString takeProposal(bool discard);
    Q_INVOKABLE void refresh();

    QString folder() const { return _folder; }

    bool hasProposal() const { return !_filePath.isEmpty(); }

    int pendingCount() const { return _pendingCount; }

    QString filePath() const { return _filePath; }

    QString planName() const { return _planName; }

    QString source() const { return _source; }

    QString prompt() const { return _prompt; }

    bool validated() const { return _validated; }

    int waypointCount() const { return _waypointCount; }

    double distance() const { return _distance; }

    double estimatedTime() const { return _estimatedTime; }

    double maxAltitude() const { return _maxAltitude; }

    QVariantList previewPath() const { return _previewPath; }

    QVariantList previewWaypoints() const { return _previewWaypoints; }

    bool hasPreviewHome() const { return _hasPreviewHome; }

    QPointF previewHome() const { return _previewHome; }

signals:
    void folderChanged();
    void proposalChanged();

private:
    void _updateFolder();
    void _clearProposal();
    bool _loadProposal(const QString& filePath);

    QGCFileWatcher* _watcher = nullptr;
    QString _folder;
    int _pendingCount = 0;
    QString _filePath;
    QString _planName;
    QString _source;
    QString _prompt;
    bool _validated = false;
    int _waypointCount = 0;
    double _distance = 0;
    double _estimatedTime = 0;
    double _maxAltitude = 0;
    QVariantList _previewPath;
    QVariantList _previewWaypoints;
    bool _hasPreviewHome = false;
    QPointF _previewHome;
};
