import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Heading above a group of rows.
Label {
    id:section
    required property var services
    Layout.fillWidth: true
    Layout.topMargin: SettingGap.section
    Layout.leftMargin: 12
    font.pixelSize: 12
    font.weight: Font.DemiBold
    color: section.services.uiOnSurfaceVariant
}
