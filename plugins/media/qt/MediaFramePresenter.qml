pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../../frame-ui/qt" as FrameUi

Item {
    id: media
    required property var services
    required property var chrome
    MediaFrameRuntime { id: runtime; objectName: "mediaFrameRuntime"; surface: media.services }
    readonly property bool dialogVisible: imageFile.visible || pdfFile.visible || multimediaFile.visible
    property var placement: null
    function filePlacement(area, point) {
        const scope=point ? services.contextPlacement(point,false) : null
        return {area:area||chrome.viewArea,point:point||null,scope:scope}
    }
    function placementIsCurrent() {
        if (!placement?.scope) return true
        const current=services.contextPlacement(placement.point,true)
        if (current.context === placement.scope.context && current.layer === placement.scope.layer) return true
        chrome.notice(qsTr("The insertion location changed. Hold again to choose a new location."))
        return false
    }

    function colors() {
        return {
            services: runtime,
            surfaceColor: Qt.binding(() => media.chrome.surface),
            textColor: Qt.binding(() => media.chrome.text),
            accentColor: Qt.binding(() => media.chrome.accent)
        }
    }
    readonly property var providers: [
        {id: "phenix.media.pdf", rows: runtime.pdfFrames,
         component: Qt.resolvedUrl("PdfFrameView.qml"), minSize: _ => [150,120],
         initialProperties: () => media.colors()},
        {id: "phenix.media.multimedia", rows: runtime.multimediaFrames,
         component: Qt.resolvedUrl("MultimediaFrameView.qml"),
         minSize: frame => [150,frame?.kind === "audio" ? 84 : 120],
         initialProperties: () => Object.assign(media.colors(), {
             allowInlinePlayer: Qt.binding(() => media.chrome.allowInteractiveOverlay && !media.dialogVisible),
             inlineClipRect: Qt.binding(() => media.chrome.viewArea)
         })}
    ]
    readonly property var indexTypes:[
        {id:"phenix.media.pdf-frame",label:qsTr("PDF")},
        {id:"phenix.media.raster",label:qsTr("Image")},
        {id:"phenix.media.playback-frame",label:qsTr("Media"),kinds:{
            audio:qsTr("Audio"),video:qsTr("Video"),youtube:qsTr("YouTube"),web_image:qsTr("Web image / GIF")}}
    ].map(descriptor=>Object.assign({notebookTab:"media"},descriptor))
    readonly property var actions: [
        {id: "placePdfFrame", order:20, shortLabel:qsTr("PDF"), label: qsTr("Place PDF frame…"),
         contextLabel:qsTr("Insert PDF…")},
        {id: "placeMultimediaFrame", order:30, shortLabel:qsTr("Audio / video"), label: qsTr("Place audio or video…"),
         contextLabel:qsTr("Insert audio or video…")},
        {id: "openWebFramePanel", order:40, shortLabel:qsTr("Web media"), label: qsTr("Place from web…")},
        {id:"placeImageFrame",order:10,shortLabel:qsTr("Image"),label:qsTr("Image…"),
         contextLabel:qsTr("Insert image…")}
    ].map(action=>Object.assign({notebookTab:"media"},action))
    function invokeAction(id, area, point) {
        if (id === "openWebFramePanel") {
            chrome.showPanel(webForm)
            return true
        }
        const picker=id==="placeImageFrame" ? imageFile : id==="placePdfFrame" ? pdfFile :
            id==="placeMultimediaFrame" ? multimediaFile : null
        if (!picker) return false
        placement=filePlacement(area,point)
        picker.open()
        return true
    }
    function destinationLabel(entry) {
        return entry.provider === "canvas.pdf"
            ? qsTr("PDF page %1").arg(Number(entry.payload.pdf_page)+1) : ""
    }
    function resolveDestination(provider,schema,target,area,checkOnly) {
        return provider === "canvas.pdf" && schema === 1 && (checkOnly || runtime.resolveDestination(target,area))
    }
    function clipboardChoices(snapshot) {
        if (snapshot.hasImage) return {choices:[{label:qsTr("Paste image"),
            input:{pasteImage:true,imageKey:snapshot.imageKey,imageUri:snapshot.imageUri}}]}
        const link = snapshot.hasUrls ? snapshot.url.toString() : snapshot.text.trim()
        const kind = runtime.clipboardLinkKind(link)
        if (!kind) return null
        return {choices:[{label:kind === "youtube" ? qsTr("Paste as video") : qsTr("Paste as web image"),
            input:{link:link}}]}
    }
    function invokeClipboard(input, point) {
        const scene=services.mapToItem(null,point.x,point.y)
        if (input.pasteImage) return {ok:runtime.pasteClipboardImageAt(scene,input.imageKey,input.imageUri)}
        return {ok:runtime.pasteMediaLinkAt(scene,input.link)}
    }

    FileDialog {
        id: imageFile
        objectName: "imageFrameFileDialog"
        title: qsTr("Insert image")
        fileMode: FileDialog.OpenFile
        nameFilters: media.services.imageImportFilters()
        onAccepted: if (media.placementIsCurrent()) runtime.placeImageFile(selectedFile,media.placement.point)
    }
    FileDialog {
        id: pdfFile
        objectName: "pdfFrameFileDialog"
        title: qsTr("Place a PDF frame")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("PDF files (*.pdf)")]
        onAccepted: if (media.placementIsCurrent())
            runtime.insertPdfFrame(selectedFile,media.placement.area,media.placement.point)
    }
    FileDialog {
        id: multimediaFile
        objectName: "multimediaFileDialog"
        title: qsTr("Place audio or video")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Media files (*.mp3 *.m4a *.aac *.flac *.wav *.ogg *.opus *.webm *.mp4 *.mkv *.mov *.mpg *.mpeg *.ogv)")]
        onAccepted: if (media.placementIsCurrent())
            runtime.addMultimediaFile(selectedFile,"",media.placement.area,media.placement.point)
    }
    Component {
        id: webForm
        ColumnLayout {
            objectName: "webFramePanel"
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("Place from web"); font.pixelSize: 23; Layout.fillWidth: true }
                FrameUi.VectorAction {
                    symbol: "close"; iconColor: media.chrome.text; Accessible.name: qsTr("Close")
                    onClicked: media.chrome.hidePanel()
                }
            }
            ComboBox {
                id: webMediaKind
                objectName: "webMediaKind"
                Layout.fillWidth: true
                Accessible.name: qsTr("Media type")
                model: [qsTr("Image or GIF"), qsTr("YouTube video")]
            }
            TextField {
                id: webMediaUrl
                objectName: "webMediaUrl"
                Layout.fillWidth: true
                implicitHeight: media.chrome.touchTarget
                maximumLength: 2048
                inputMethodHints: Qt.ImhUrlCharactersOnly
                placeholderText: qsTr("Paste an HTTPS link")
                Accessible.name: placeholderText
                onAccepted: if (webFrameAdd.enabled) webFrameAdd.clicked()
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap
                color: media.chrome.secondaryText
                text: webMediaKind.currentIndex === 0
                    ? qsTr("The image host is contacted only when you load the frame.")
                    : (runtime.youTubeInlineSupported
                        ? qsTr("Placing the frame fetches a preview. The player loads only when you tap Play.")
                        : qsTr("Placing the frame fetches a preview. This build opens the player in your browser."))
            }
            Button {
                id: webFrameAdd
                objectName: "placeWebFrame"
                Layout.fillWidth: true; highlighted: true
                text: qsTr("Place frame")
                enabled: webMediaUrl.text.trim().length > 0
                onClicked: {
                    const url = webMediaUrl.text.trim()
                    const area = media.chrome.viewArea
                    const ok = webMediaKind.currentIndex === 0
                        ? runtime.addWebImageFrame(url, area) : runtime.addYouTubeFrame(url, area)
                    if (ok) media.chrome.hidePanel()
                }
            }
            Item { Layout.fillHeight: true }
        }
    }
}
