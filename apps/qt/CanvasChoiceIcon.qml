import QtQuick

Image {
    id:choiceGlyph
    property var presentation:null
    required property var theme
    property color ink:theme.uiOnSurface
    property color accentInk:theme.uiPrimary
    width:24;height:24
    source: presentation && presentation.path ? "image://construction-icons/"+Qt.btoa(JSON.stringify([presentation.path,presentation.accent||"",String(ink),String(accentInk)])).split("+").join("-").split("/").join("_").split("=").join("") : ""
    sourceSize.width:144;sourceSize.height:144
    cache:true
    fillMode:Image.PreserveAspectFit
}
