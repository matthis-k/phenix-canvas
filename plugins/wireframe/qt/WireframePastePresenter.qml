pragma ComponentBehavior: Bound
import QtQuick

Item {
    required property var services
    required property var chrome

    readonly property var indexTypes:[{id:"phenix.wireframe.screen",label:qsTr("Wireframe")}]
    readonly property var actions:[{id:"newWireframe",order:60,label:qsTr("Wireframe")}]
    function invokeAction(id){
        return id==="newWireframe"&&services.actionResult("phenix.wireframe.edit",{action:"blank"}).ok
    }

    function clipboardChoices(snapshot) {
        const source = snapshot.text
        if (!source || snapshot.hasUrls) return null
        const format = WireframeClipboard.format(source)
        if (!format) return null
        return {choices:[{label:format === 1 ? qsTr("Paste as wireframe") : qsTr("Paste Figma wireframe"),
            input:{action:"paste_wireframe",source:source}}]}
    }
    function invokeClipboard(input, point) {
        return services.actionResult("phenix.wireframe.edit",
            Object.assign({},input,{screen:{x:point.x,y:point.y}}))
    }
}
