import QtQuick
import QtQuick.Controls

// A tool or group in the sidebar: tap to use it, hold to open what is behind it.
CanvasRailButton {
    id:tile
    required property var modelData
    readonly property var tool:tile.services.rememberedMember(modelData)
    readonly property bool group:modelData.dock.opens
    // The remembered tool's glyph stands for a group; the corner cue and the
    // group's name tell it apart.
    glyph:tool.icon||""
    glyphColorSample:tool.icon_color_sample||""
    label:modelData.dock.label
    padding:2
    stackedVariantLabel:true
    checked:tile.services.dockActive(modelData)
    hasVariants:group
    toolColor:tile.services.toolColor(tool.id,tile.services.colorRevision)
    ToolTip.text:label+"\n"+Accessible.description
    Accessible.description:(group?qsTr("Tap to use %1, hold to show the group").arg(tool.label)
        :tool.menu?qsTr("Tap to use, hold for settings"):qsTr("Tap to use"))
        +(toolColor?qsTr("; color %1").arg(tile.services.hex(toolColor)):"")
}
