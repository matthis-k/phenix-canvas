import QtQuick
import QtTest
import "../SidebarEntries.js" as S

TestCase {
    name:"SidebarEntries"
    readonly property var tools:["pen","pencil"].map(id=>({id,tags:["brush"]})).concat([{id:"er",tags:["eraser"]},{id:"x",tags:[]},
        {id:"line",tags:["shape"],variant:{family:"l"}},{id:"ray",tags:["shape","guide"],variant:{family:"l"}}])
    readonly property var pinned:[{id:"b",tag:"brush"},"er","gone","x"]
    readonly property var nested:[{id:"o",name:"Outer",tools:["er",{id:"i",tools:["x","pen"]}]},"x"]
    function eq(a,e) { compare(JSON.stringify(a),JSON.stringify(e)) }

    function test_reading() {
        eq(S.parse('[{"id":"o","tools":["a",{"id":3}]},"x",5,{"id":"unknown"}]'),[{id:"o",tools:["a"]},"x"]);
        eq(S.parse("nope"),null);
        eq(S.parse('[{"id":"phenix.ink.brushes"}]'),[{id:"phenix.ink.brushes",tag:"brush"}]);
    }
    function test_tags() {
        const b=pinned[0];
        eq(S.content(b,tools),["pen","pencil"]);
        eq(S.content({id:"s",tag:"shape"},tools),["line"]);
        eq(S.tagsOf(tools),["brush","eraser","shape","guide"]);
        eq([S.name(b),S.name({id:"q",tools:[]}),S.name({id:"b",tag:"brush",name:"Mine"})],["Brush","Group","Mine"]);
        eq(S.tagToggled(["er"],"brush","",tools,"n"),["er",{id:"n",tag:"brush"}]);
        eq(S.tagToggled(pinned,"brush","",tools,"n"),["er","gone","x"]);
        eq(S.tagToggled(nested,"brush","i",tools,"n")[0].tools[1].tools,["x","pen",{id:"n",tag:"brush"}]);
        // Its own list once something in it changed.
        eq(S.toggled(pinned,"pen","b",tools)[0],{id:"b",name:"Brush",tools:["pencil"]});
    }
    function test_groups() {
        eq(S.toggled(nested,"er","i",tools)[0].tools[1].tools,["x","pen","er"]);
        eq(S.renamed(nested,"i","In")[0].tools[1].name,"In");
        eq(S.without(nested,"i"),[{id:"o",name:"Outer",tools:["er"]},"x"]);
        eq(S.groups(nested).map(g=>[g.group.id,g.inside]),[["o",""],["i","o"]]);
        eq([S.area(nested,"",tools).length,S.area(nested,"i",tools),S.area(nested,"none",tools)],[2,["x","pen"],[]]);
    }
    function test_dropping() {
        const d=(E,from,source,to,target,where)=>S.dropped(E,{inside:from,key:source},{inside:to,key:target},where,tools,"new");
        const b=pinned[0],mine=t=>({id:"new",name:"My tools",tools:t}),P=pinned,N=nested;
        eq(d(P,"","tool:x","","tool:er","before"),[b,"x","er","gone"]);
        eq(d(P,"","group:b","","tool:x","after"),["er","gone","x",b]);
        eq(d(P,"","tool:x","","tool:er","into"),[b,mine(["er","x"]),"gone"]);
        eq(d(P,"","tool:er","","group:b","into"),[{id:"b",name:"Brush",tools:["pen","pencil","er"]},"gone","x"]);
        eq(d(["pen",b],"","tool:pen","","group:b","into"),[b]);
        eq(d(P,"","group:b","","tool:er","into"),[mine(["er",b]),"gone","x"]);
        // Tools that are only shown because they are in use.
        eq(d(P,"","tool:use","","tool:er","into")[1].tools,["er","use"]);
        eq(d(P,"","tool:er","","tool:use","after"),[b,"gone","x","er"]);
        eq(d(P,"","tool:er","","tool:use","into"),[b,"gone","x",mine(["use","er"])]);
        // Within a group, and between it and the sidebar.
        eq(d(N,"o","tool:er","o","group:i","after"),[{id:"o",name:"Outer",tools:[{id:"i",tools:["x","pen"]},"er"]},"x"]);
        eq(d(N,"i","tool:x","i","tool:pen","after")[0].tools[1].tools,["pen","x"]);
        eq(d(N,"i","tool:pen","o","group:i","after"),[{id:"o",name:"Outer",tools:["er",{id:"i",tools:["x"]},"pen"]},"x"]);
        eq(d(N,"o","group:i","","group:o","after"),[{id:"o",name:"Outer",tools:["er"]},{id:"i",tools:["x","pen"]},"x"]);
        eq(d(N,"o","group:i","","group:o","into"),N);
        eq(d(P,"","tool:er","b","tool:pencil","before"),[{id:"b",name:"Brush",tools:["pen","er","pencil"]},"gone","x"]);
        eq(d([{id:"e",tools:[]},"x"],"","tool:x","e","","before"),[{id:"e",tools:["x"]}]);
        eq(d([{id:"o",tools:["x"]},"er","x"],"o","tool:x","","group:o","after"),["x","er"]);
        // A tag keeps its tools.
        eq(d([b],"b","tool:pen","","group:b","after"),[b,"pen"]);
        eq(d([b],"b","tool:pen","b","tool:pencil","after"),[{id:"b",name:"Brush",tools:["pencil","pen"]}]);
        // Not into itself.
        eq(d(N,"","group:o","o","tool:er","before"),N);
        eq(d(N,"","group:o","i","tool:pen","before"),N);
    }
    function test_rows() {
        const b={id:"b",tag:"brush"},N=nested;
        const mv=(E,from,to)=>{const r=S.rows(E,tools);return S.moved(E,r.findIndex(x=>x.id===from),r.findIndex(x=>x.id===to),tools)};
        eq(S.rows(N,tools).map(r=>r.id+r.depth),["group:o0","o:er1","group:i1","i:x2","i:pen2","end:i2","end:o1",":x0"]);
        eq(mv(N,":x","o:er"),[{id:"o",name:"Outer",tools:["x","er",{id:"i",tools:["x","pen"]}]}]);
        eq(mv(N,"group:i",":x"),[{id:"o",name:"Outer",tools:["er"]},"x",{id:"i",tools:["x","pen"]}]);
        eq(mv(N,"group:o","i:pen"),N);
        eq(mv([b,{id:"o",name:"O",tools:["er"]}],"group:b","o:er"),[{id:"o",name:"O",tools:["er",b]}]);
        eq(mv(["er",b],"er","b:pen"),["er",b]);
        eq(mv(["er",b],":er","b:pen"),[{id:"b",name:"Brush",tools:["pen","er","pencil"]}]);
    }
}
