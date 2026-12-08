import QtQuick
import QtTest
import "../../../plugins/media/qt" as CanvasUi

Item {
    width: 400
    height: 440
    QtObject {
        id: service
        property bool pdfTextSupported: true
        property var lastUpdate
        property int requested: -1
        signal pdfPageReady(string id, int page, var result)
        signal pdfSearchReady(string id, string query, var result)
        signal pdfSelectionReady(string id, int page, var result)
        function requestPdfPage(id) {
            requested = frameView.page
            // A 4x4 opaque white PNG embedded here to keep the Qt test self-contained.
            pdfPageReady(id, requested, {
                ok: true, point_width: 150, point_height: 200,
                image: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAD0lEQVR4nGP4jwQYiOMAANuQL9FuRbCyAAAAAElFTkSuQmCC"
            })
        }
        function updatePdfFrame(id, update) {
            lastUpdate = update
            if (update.page !== undefined)
                frameView.frame = Object.assign({}, frameView.frame, {page:update.page})
            return true
        }
        function selectPdfFrame(id, from, to) {
            lastUpdate = {from:from,to:to}
            pdfSelectionReady(id, frameView.page, {ok:true,text:"PDF text",rects:[[0.1,0.2,0.5,0.05]]})
        }
        function searchPdfFrame(id, query) {
            pdfSearchReady(id, query, {ok:true,matches:[{page:2,text:"matches",rects:[[0.2,0.2,0.5,0.05]]}]})
        }
    }

    CanvasUi.PdfFrameView {
        id: frameView
        anchors.fill: parent
        services: service
        frame: ({id:"25",editable:true,page_count:5,page:0,strokes:[]})
    }
    TestCase {
        name: "PdfFrame"
        when: windowShown
        function test_navigationAndCapture() {
            tryCompare(service, "requested", 0)
            verify(frameView.interceptsCanvasInput(Qt.point(180, 18)))
            verify(!frameView.interceptsCanvasInput(Qt.point(200, 200)))
            mouseClick(findChild(frameView, "pdf-frame-next"))
            tryCompare(service, "requested", 1)
            compare(frameView.page, 1)
            frameView.setMode("ink")
            const input = findChild(frameView, "pdf-frame-page-input")
            tryCompare(input, "enabled", true)
            verify(frameView.interceptsCanvasInput(Qt.point(200, 200)))
            mousePress(input, 100, 100)
            mouseMove(input, 120, 120)
            mouseMove(input, input.width + 12, 132)
            mouseRelease(input, input.width + 16, 138)
            const mark = service.lastUpdate.stroke
            compare(service.lastUpdate.stroke_page, 1)
            verify(mark.points.length >= 2)
            verify(mark.color[2] > 100)
            compare(mark.points[mark.points.length - 1][0], 1)
            frameView.setMode("select")
            mousePress(input, 100, 100)
            mouseMove(input, 120, 120)
            mouseRelease(input, 140, 140)
            compare(frameView.selectionText, "PDF text")
            const findField = findChild(frameView, "pdf-frame-search")
            findField.text = "matches"
            frameView.runSearch()
            tryCompare(service, "requested", 2)
            compare(frameView.searchRects.length, 1)
            compare(frameView.selectionText, "")
            service.pdfPageReady("25", 1, {ok:false,error:"Stale page failure"})
            compare(frameView.loadMessage, "")
            frameView.selectRange()
            wait(100)
            keyClick(Qt.Key_Escape)
        }
    }
}
