pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// Shows a Plan written to the Proposals folder by another app (for example Claude through an MCP server)
/// so it can be reviewed before it is loaded or uploaded. Nothing reaches the vehicle until Upload is pressed.
Rectangle {
    id: root

    required property var planMasterController
    required property var proposedPlanController

    readonly property real _margin: ScreenTools.defaultFontPixelWidth * 1.5
    readonly property bool _offline: root.planMasterController.offline
    readonly property bool _syncInProgress: root.planMasterController.syncInProgress
    readonly property var _units: QGroundControl.unitsConversion

    function _headerText() {
        var source = root.proposedPlanController.source
        return (source !== "" ? qsTr("Proposed by %1").arg(source) : qsTr("Proposed plan")).toUpperCase()
    }

    function _timeText(seconds) {
        var totalSeconds = Math.round(seconds)
        var minutes = Math.floor(totalSeconds / 60)
        if (minutes >= 60) {
            return qsTr("%1 h %2 min").arg(Math.floor(minutes / 60)).arg(minutes % 60)
        }
        return qsTr("%1 min %2 s").arg(minutes).arg(totalSeconds % 60)
    }

    function _loadProposal(upload) {
        var loadIt = function() {
            var path = root.proposedPlanController.takeProposal(false /* discard */)
            if (path === "") {
                QGroundControl.showMessageDialog(root, qsTr("Proposed Plan"),
                                                 qsTr("The proposed plan could not be opened. It may have been moved or deleted."))
                return
            }
            root.planMasterController.loadFromFile(path)
            if (upload) {
                root.planMasterController.upload()
            }
        }
        if (root.planMasterController.dirtyForSave || (root.planMasterController.dirtyForUpload && !_offline)) {
            QGroundControl.showMessageDialog(root, qsTr("Replace Current Plan"),
                                             qsTr("You have unsaved or unsent changes. Loading the proposed plan will replace them. Are you sure?"),
                                             Dialog.Yes | Dialog.Cancel,
                                             loadIt)
        } else {
            loadIt()
        }
    }

    color: qgcPal.windowPanel

    QGCPalette { id: qgcPal }

    // Swallow clicks so they do not reach the map underneath
    MouseArea {
        anchors.fill: parent
        preventStealing: true
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root._margin
        spacing: root._margin

        QGCLabel {
            Layout.fillWidth: true
            text: root._headerText()
            color: qgcPal.accent
            font.bold: true
            font.pointSize: ScreenTools.smallFontPointSize
            elide: Text.ElideRight
        }

        QGCLabel {
            Layout.fillWidth: true
            text: root.proposedPlanController.planName
            font.pointSize: ScreenTools.largeFontPointSize
            font.bold: true
            wrapMode: Text.WordWrap
        }

        QGCLabel {
            Layout.fillWidth: true
            text: "“" + root.proposedPlanController.prompt + "”"
            color: qgcPal.textSecondary
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
            visible: root.proposedPlanController.prompt !== ""
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelHeight * 0.25

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: width * 0.53
                color: qgcPal.windowInset
                radius: ScreenTools.defaultBorderRadius

                Canvas {
                    id: previewCanvas
                    anchors.fill: parent
                    anchors.margins: ScreenTools.defaultFontPixelWidth * 1.5

                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()

                        var path = root.proposedPlanController.previewPath
                        if (path.length === 0) {
                            return
                        }

                        var minX = path[0].x, maxX = path[0].x, minY = path[0].y, maxY = path[0].y
                        for (let i = 1; i < path.length; i++) {
                            minX = Math.min(minX, path[i].x)
                            maxX = Math.max(maxX, path[i].x)
                            minY = Math.min(minY, path[i].y)
                            maxY = Math.max(maxY, path[i].y)
                        }
                        var spanX = Math.max(maxX - minX, 1)
                        var spanY = Math.max(maxY - minY, 1)
                        var scale = Math.min(width / spanX, height / spanY)
                        var offsetX = (width - spanX * scale) / 2 - minX * scale
                        var offsetY = (height - spanY * scale) / 2 - minY * scale
                        var toX = function(p) { return offsetX + p.x * scale }
                        var toY = function(p) { return offsetY + p.y * scale }

                        ctx.strokeStyle = qgcPal.accent
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        ctx.moveTo(toX(path[0]), toY(path[0]))
                        for (let j = 1; j < path.length; j++) {
                            ctx.lineTo(toX(path[j]), toY(path[j]))
                        }
                        ctx.stroke()

                        var radius = ScreenTools.defaultFontPixelWidth * 0.5
                        var waypoints = root.proposedPlanController.previewWaypoints
                        ctx.fillStyle = qgcPal.windowInset
                        for (let k = 0; k < waypoints.length; k++) {
                            ctx.beginPath()
                            ctx.arc(toX(waypoints[k]), toY(waypoints[k]), radius, 0, 2 * Math.PI)
                            ctx.fill()
                            ctx.stroke()
                        }

                        if (root.proposedPlanController.hasPreviewHome) {
                            const home = root.proposedPlanController.previewHome
                            ctx.fillStyle = qgcPal.colorGreen
                            ctx.beginPath()
                            ctx.arc(toX(home), toY(home), radius * 1.4, 0, 2 * Math.PI)
                            ctx.fill()
                        }
                    }
                }
            }

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("Preview. Nothing changes on the vehicle until you upload.")
                color: qgcPal.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: ScreenTools.defaultFontPixelWidth
            rowSpacing: ScreenTools.defaultFontPixelWidth

            Repeater {
                model: [
                    { label: qsTr("Waypoints"),    value: root.proposedPlanController.waypointCount.toString() },
                    { label: qsTr("Distance"),     value: root._units.metersToAppSettingsHorizontalDistanceUnitsString(root.proposedPlanController.distance) },
                    { label: qsTr("Est. time"),    value: root._timeText(root.proposedPlanController.estimatedTime) },
                    { label: qsTr("Max altitude"), value: root._units.metersToAppSettingsVerticalDistanceUnitsString(root.proposedPlanController.maxAltitude) }
                ]

                Rectangle {
                    id: statTile

                    required property var modelData

                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: statColumn.implicitHeight + ScreenTools.defaultFontPixelWidth * 1.5
                    color: qgcPal.windowInset
                    radius: ScreenTools.defaultBorderRadius

                    Column {
                        id: statColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: ScreenTools.defaultFontPixelWidth

                        QGCLabel {
                            text: statTile.modelData.label
                            color: qgcPal.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                        }

                        QGCLabel {
                            text: statTile.modelData.value
                            font.bold: true
                        }
                    }
                }
            }
        }

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("Checked by the app that made it")
            color: qgcPal.successText
            wrapMode: Text.WordWrap
            visible: root.proposedPlanController.validated
        }

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("%n more proposed plan(s) waiting", "", root.proposedPlanController.pendingCount - 1)
            color: qgcPal.textSecondary
            wrapMode: Text.WordWrap
            visible: root.proposedPlanController.pendingCount > 1
        }

        Item {
            Layout.fillHeight: true
        }

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("Connect a vehicle to upload this plan.")
            color: qgcPal.warningText
            wrapMode: Text.WordWrap
            visible: root._offline
        }

        QGCButton {
            Layout.fillWidth: true
            text: qsTr("Upload to vehicle")
            primary: true
            enabled: !root._offline && !root._syncInProgress
            onClicked: root._loadProposal(true /* upload */)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelWidth

            QGCButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("Edit first")
                enabled: !root._syncInProgress
                onClicked: root._loadProposal(false /* upload */)
            }

            QGCButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("Discard")
                onClicked: root.proposedPlanController.takeProposal(true /* discard */)
            }
        }
    }

    Connections {
        target: root.proposedPlanController
        function onProposalChanged() {
            previewCanvas.requestPaint()
        }
    }
}
