import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Which palette the color swatches come from.
ComboBox {
    required property var services
    id:selector
    signal palettePicked()
    Layout.fillWidth:true
    Layout.minimumWidth:0
    Layout.preferredHeight:selector.services.touchTarget
    model:selector.services.paletteChoices
    textRole:"label";valueRole:"key"
    currentIndex:Math.max(0,selector.services.paletteChoices.findIndex(p=>p.key===selector.services.activePaletteName))
    displayText:selector.services.paletteChoices[currentIndex]?.shortLabel || currentText
    Accessible.name:qsTr("Color palette")
    contentItem:Label {
        text:selector.displayText
        color:selector.services.uiOnSurface
        leftPadding:8
        verticalAlignment:Text.AlignVCenter
        elide:Text.ElideRight
        font.pixelSize:13
    }
    // Keep full names readable over the swatch grid, including
    // on the software backend where elevation effects can disappear.
    popup.width:Math.max(selector.width,Math.min(264,selector.services.width-24))
    popup.y:selector.height+4
    popup.background:Rectangle {
        radius:8
        color:selector.services.uiSurface
        border.color:selector.services.uiOutline
    }
    onActivated:index=>{
        selector.services.selectSwatchPalette(valueAt(index))
        palettePicked()
    }
}
