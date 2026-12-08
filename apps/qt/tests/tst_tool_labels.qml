import QtQuick
import QtTest
import "../ToolLabels.js" as Names

TestCase {
    name: "ToolLabels"
    readonly property var guides: ({id:"canvas.construction.references",label:"Construction guides",compact_label:"Guides"})
    readonly property var circle: ({id:"circle",label:"Construct circle",group:guides,variant:{family_label:"Ellipse",primary:"ellipse"}})
    function test_nested() {
        compare(Names.name(circle), "Circle")
        compare(Names.family(circle), "Ellipse")
        compare(Names.local(circle,"Guides: Radius and diameter"), "Radius and diameter")
        compare(Names.name({label:"Construct oval",browse_label:"Stadium",group:guides}), "Stadium")
    }
    function test_keepMeaningfulWords() {
        compare(Names.name({label:"Infinite line",group:guides}), "Infinite line")
        compare(Names.name({label:"Construct note",group:{id:"example",label:"Notes"}}), "Construct note")
        compare(Names.local(circle, "Guides"), "Guides")
    }
    function test_search() {
        compare(Names.qualified(circle,Names.name(circle)), "Guides / Circle")
        verify(Names.matches(circle,"guides / circle"))
        verify(Names.matches(circle,"circle guides"))
        verify(Names.matches(circle,"construct circle"))
        verify(!Names.matches(circle,"shapes circle"))
        verify(!Names.matches(circle,"ellipse"))
    }
}
