pragma ComponentBehavior: Bound
import QtQuick
Item {
    required property var services
    required property var chrome
    function plainTextChoice(source) {
        return {label:qsTr("Paste as text"),input:{action:"paste",text:source}}
    }
    function invokeClipboard(input, point) {
        return services.actionResult("phenix.text.edit",
            Object.assign({},input,{screen:{x:point.x,y:point.y}}))
    }
}
