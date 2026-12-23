import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// How the app behaves, on this device and for every notebook.
CanvasDockPanel {
    id:panel
    required property var editor
    required property var inputPanel
    required property var saveDialog
    required property var consentDialog
    required property var discardDialog
    required property bool sidebarTips
    required property bool toolPopup
    required property var tipsTheme
    objectName:"appSettingsSidebar"
    // "home", "tips" or "diagnostics"
    property string section:"home"
    readonly property bool home:section==="home"
    readonly property bool tips:section==="tips"
    readonly property bool diagnostics:section==="diagnostics"
    function toggle() {
        if(opened){close();return}
        section="home"
        open()
    }
    onSectionChanged:if(scroller.contentItem)scroller.contentItem.contentY=0
    component Entry: CanvasUtilityRow {services:panel.services}
    component Heading: CanvasUtilitySection {services:panel.services}
    contentItem:ColumnLayout {
        spacing:8
        RowLayout {
            Layout.fillWidth:true
            CanvasRailButton{services:panel.services;visible:!panel.home;glyph:panel.services.glyphSet.chevronLeft
                label:qsTr("Back to app settings");onClicked:panel.section="home"}
            Label {
                text:panel.home?qsTr("App settings"):panel.tips?qsTr("Drawing tips"):qsTr("Diagnostics")
                font.pixelSize:23;font.weight:Font.Medium;Layout.fillWidth:true
                Layout.minimumWidth:0;elide:Text.ElideRight
            }
            ToolButton {
                objectName:"openDrawingTips"
                visible:panel.home&&panel.sidebarTips
                text:qsTr("Tips")
                Accessible.name:qsTr("Drawing tips")
                implicitHeight:panel.services.touchTarget
                Layout.minimumWidth:panel.services.touchTarget
                onClicked:panel.section="tips"
            }
            CanvasRailButton{services:panel.services;glyph:panel.services.glyphSet.close;label:qsTr("Close panel");onClicked:panel.close()}
        }
        CanvasScrollView {
            id:scroller
            Layout.fillWidth:true;Layout.fillHeight:true
            clip:true
            contentWidth:availableWidth
            ColumnLayout {
                width:parent ? panel.availableWidth : 0
                spacing:2
                CanvasDrawingTips {
                    objectName:"drawingTips"
                    visible:panel.tips
                    Layout.fillWidth:true
                    Layout.topMargin:8
                    theme:panel.tipsTheme
                    fingerDrawing:panel.editor.fingerDraw
                    onToggleDrawing:panel.editor.fingerDraw=!panel.editor.fingerDraw
                    pageSwipe:panel.editor.threeFingerPageSwipe
                    toolPopup:panel.toolPopup
                }
                Label {
                    visible:panel.diagnostics
                    Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12
                    text:"Record a reproducible drawing or pen interaction for troubleshooting. The recording stays on this device until you share it."
                    wrapMode:Text.WordWrap;color:panel.services.uiOnSurfaceVariant
                }
                Entry {
                    objectName:"diagnosticRecordButton"
                    visible:panel.diagnostics
                    text:panel.editor.diagnosticRecording?"Stop diagnostic recording":"Record diagnostic"
                    enabled:!panel.editor.diagnosticAvailable
                    onClicked:{
                        panel.close()
                        if(panel.editor.diagnosticRecording){if(panel.editor.stopDiagnostic())panel.saveDialog.open()}
                        else panel.consentDialog.open()
                    }
                }
                Entry {
                    text:panel.editor.diagnosticPartial===true?"Save partial diagnostic":"Save pending diagnostic";visible:panel.diagnostics&&panel.editor.diagnosticAvailable
                    onClicked:{panel.close();panel.saveDialog.open()}
                }
                Entry {
                    objectName:"discardDiagnosticSidebarButton"
                    text:"Discard pending diagnostic";visible:panel.diagnostics&&panel.editor.diagnosticAvailable
                    onClicked:{panel.close();panel.discardDialog.open()}
                }
                Heading{text:"INTERACTION";visible:panel.home}
                Entry{text:panel.services.dockX>0.5?"Move sidebar to left":"Move sidebar to right";visible:panel.home;onClicked:panel.services.changeDockSide()}
                Entry{objectName:"appInputBindings";text:"Input bindings";visible:panel.home;onClicked:{panel.close();panel.inputPanel.draft=JSON.parse(JSON.stringify(panel.editor.bindings));panel.inputPanel.open()}}
                ColumnLayout {
                    visible:panel.home
                    Layout.fillWidth:true
                    Layout.bottomMargin:SettingGap.setting
                    spacing:SettingGap.related
                    Switch {
                        objectName:"quickDrawSetting"
                        text:qsTr("Quick draw");checked:panel.editor.quickDraw;visible:panel.home
                        enabled:!panel.editor.diagnosticRecording
                        Accessible.description:quickDrawDescription.text
                        onToggled:panel.editor.quickDraw=checked
                    }
                    Label {
                        id:quickDrawDescription
                        visible:panel.home
                        Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12
                        wrapMode:Text.WordWrap;font.pixelSize:11;color:panel.services.uiOnSurfaceVariant
                        text:qsTr("Skip selection after placing shapes or construction geometry. Required steps and confirmation still apply.")
                    }
                }
                Switch {
                    text:"Finger drawing";checked:panel.editor.fingerDraw;visible:panel.home
                    onToggled:panel.editor.fingerDraw=checked
                }
                Switch {
                    objectName:"threeFingerPageSwipe"
                    text:qsTr("Three-finger page swipe");checked:panel.editor.threeFingerPageSwipe;visible:panel.home
                    Accessible.description:qsTr("Swipe left or right across the panel.editor. Turn off if the system reserves this gesture.")
                    onToggled:panel.editor.threeFingerPageSwipe=checked
                }
                Switch {
                    text:"Allow canvas rotation";checked:panel.editor.rotationEnabled;visible:panel.home
                    onToggled:panel.editor.rotationEnabled=checked
                }
                Switch {
                    text:qsTr("Allow canvas zoom");checked:panel.editor.zoomEnabled;visible:panel.home
                    onToggled:panel.editor.zoomEnabled=checked
                }
                Switch {
                    objectName:"snapViewportRotation"
                    text:qsTr("Snap near quarter turns");checked:panel.editor.snapViewRotation;visible:panel.home
                    enabled:panel.editor.rotationEnabled
                    Accessible.description:qsTr("Magnetically align near 0°, 90°, 180°, or 270° while leaving other angles free.")
                    onToggled:panel.editor.snapViewRotation=checked
                }
                Entry {
                    text:"Reset canvas rotation";visible:panel.home
                    enabled:Math.abs(panel.editor.viewRotation)>0.000001
                    onClicked:{panel.close();panel.editor.resetViewRotation()}
                }
                Switch {
                    objectName:"snapViewportZoom"
                    text:qsTr("Snap to common zoom levels");checked:panel.editor.snapViewZoom;visible:panel.home
                    Accessible.description:qsTr("Gently snap near familiar zoom ratios without limiting free zoom.")
                    onToggled:panel.editor.snapViewZoom=checked
                }
                Switch {
                    objectName:"snapViewportPan"
                    text:qsTr("Snap to page alignment");checked:panel.editor.snapViewPan;visible:panel.home
                    Accessible.description:qsTr("Slowly align a finite page to viewport centre or edges. Infinite pages move freely.")
                    onToggled:panel.editor.snapViewPan=checked
                }
                Heading{text:qsTr("APPEARANCE");visible:panel.home}
                ComboBox {
                    id:appAppearanceChoice
                    objectName:"appAppearancePalette"
                    visible:panel.home
                    Layout.fillWidth:true
                    Accessible.name:qsTr("App theme palette")
                    textRole:"label";valueRole:"key"
                    model:[{label:qsTr("System · Catppuccin"),key:""}].concat(
                        panel.services.themePalettes.map(p=>({label:p.name,key:p.name})))
                    currentIndex:Math.max(0,panel.services.themePalettes.findIndex(p=>p.name===panel.services.themePaletteName)+1)
                    onActivated:panel.services.selectThemePalette(currentValue)
                }
                Label {
                    visible:panel.home
                    Layout.fillWidth:true;wrapMode:Text.WordWrap
                    color:panel.services.uiOnSurfaceVariant
                    text:qsTr("%1 · %2 system mode").arg(panel.services.currentThemeVariant)
                        .arg(panel.services.systemDark?qsTr("dark"):qsTr("light"))
                }
                Heading{text:"TROUBLESHOOTING";visible:panel.home}
                Entry {
                    objectName:"openDiagnosticsSidebarButton"
                    visible:panel.home
                    text:panel.editor.diagnosticRecording?"Diagnostics · Recording":panel.editor.diagnosticAvailable?"Diagnostics · Unsaved recording":"Diagnostics"
                    disclosure:true
                    onClicked:panel.section="diagnostics"
                }
                Label {
                    Layout.fillWidth:true;visible:panel.diagnostics
                    text:panel.editor.rendererVersion+" · "+(panel.editor.gpuTexturesActive?"Accelerated":"Software")
                    font.pixelSize:11;wrapMode:Text.WordWrap;color:panel.services.uiOnSurfaceVariant
                }
            }
        }
    }
}
