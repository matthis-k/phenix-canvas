import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A panel inside the sidebar. It is a real part of the layout and reserves canvas
// space like the tools do.
Pane {
    id:utilityPanel
    required property var services
    property int desiredWidth:384
    property int minimumPanelWidth:240
    readonly property var layouts:[
        {mode:"utility",minimum:Math.min(minimumPanelWidth,utilityPanel.services.sidebarCapacity)},
        {mode:"utility",minimum:Math.min(desiredWidth,utilityPanel.services.sidebarCapacity)}
    ]
    property string title:""
    readonly property bool opened:utilityPanel.services.sidebarUtility===utilityPanel
    signal panelOpened()
    signal closed()
    function open() {
        if(opened||!utilityPanel.services.showUtility(utilityPanel))return
        forceActiveFocus()
        panelOpened()
    }
    function close(){
        if(!opened)return
        utilityPanel.services.hideUtility()
        closed()
        utilityPanel.services.focusCanvas()
    }
    parent:utilityPanel.services.sidebarUtilitySlot
    anchors.fill:parent
    visible:opened&&utilityPanel.services.sidebarPresentation.mode==="utility"
    padding:14
    Keys.onEscapePressed:close()
    background:Rectangle{color:utilityPanel.services.uiSurface}
}
