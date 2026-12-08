import QtQuick
import QtTest
import ".." as CanvasUi
import "../RadialGeometry.js" as Radial

Rectangle {
    id: view
    width: 560
    height: 280
    color: "#171822"
    readonly property color body: "#456b9f"
    readonly property color band: "#669060"

    Component {
        id: wheelChoice
        CanvasUi.RadialChoiceWedge {
            width: 280
            height: 280
            origin: 140
            scaleFactor: 1
            title: ""
            selectedIndex: -1
            panelColor: view.body
            trackColor: view.band
            selectionColor: view.band
            outlineColor: view.band
            accent: view.band
            ink: view.band
            fitBox: function() { return {x: 0, y: 0, halfWidth: 0} }
        }
    }

    Item {
        id: full
        width: 280
        height: 280
        Component.onCompleted: wheelChoice.createObject(full, {
            sector: {start: 0, end: 360, inner: 48, outer: 132},
            options: [{label: ""}, {label: ""}]
        })
    }
    Item {
        x: 280
        width: 280
        height: 280
        id: halves
        Component.onCompleted: {
            for(let i=0;i<2;++i){
                wheelChoice.createObject(halves, {
                    sector: {start: i*180, end: (i+1)*180, inner: 48, outer: 132},
                    options: [{label: ""}]
                })
            }
        }
    }

    TestCase {
        name: "RadialSeparators"
        when: windowShown
        function test_child_sectors_align_when_close() {
            compare(Radial.childSpan(90, 3, 32), 90)
            compare(Radial.childSpan(96, 3, 30), 96)
            compare(Radial.childSpan(60, 6, 24), 144)
            compare(Radial.childSpan(180, 2, 24), 48)
            compare(Radial.childSpan(120, 25, 24), 360)
        }
        function test_single_parent_has_no_seam_two_choices_have_two() {
            tryVerify(() => Qt.colorEqual(grabImage(view).pixel(208,140),view.body))
            const img=grabImage(view)
            // Primary annulus is solid at all four cardinal directions.
            for(const p of [[140,72],[208,140],[140,208],[72,140]])
                compare(img.pixel(p[0],p[1]),view.body)
            compare(img.pixel(140,140),view.color)
            // Two option segments on the same ring still have two gaps.
            compare(img.pixel(140,32),view.body)
            compare(img.pixel(140,248),view.body)
            compare(img.pixel(248,140),view.band)
            compare(img.pixel(32,140),view.band)
        }
        function test_single_option_is_also_a_closed_ring() {
            const choice=full.children[0]
            const prior=choice.options
            try {
                choice.options=[{label: ""}]
                tryVerify(() => Qt.colorEqual(grabImage(view).pixel(140,32),view.band))
                const img=grabImage(view)
                for(const p of [[140,32],[248,140],[140,248],[32,140]])
                    compare(img.pixel(p[0],p[1]),view.band)
                compare(img.pixel(140,140),view.color)
            } finally { choice.options=prior }
        }
        function test_two_parents_have_symmetric_two_gaps() {
            tryVerify(() => Qt.colorEqual(grabImage(view).pixel(488,140),view.body))
            const img=grabImage(view)
            compare(img.pixel(420,72),view.color)  // 12 o'clock
            compare(img.pixel(420,208),view.color) // 6 o'clock
            compare(img.pixel(488,140),view.body)
            compare(img.pixel(352,140),view.body)
        }
    }
}
