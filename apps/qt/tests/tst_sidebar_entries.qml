import QtQuick
import QtTest
import "../SidebarEntries.js" as S

TestCase {
    name:"SidebarEntries"
    // Pins, groups in groups, and what each kind of drop does to them.
    function test_entries() {
        const b={id:"b",label:"B"};
        const T=["pen","pencil"].map(id=>({id,gesture:true,group:b})).concat([{id:"er",gesture:true},{id:"x"}]);
        const eq=(a,e)=>compare(JSON.stringify(a),JSON.stringify(e));
        const d=(E,inside,s,t,w)=>S.dropped(E,inside,s,t,w,T,"new");
        const mv=(E,from,to)=>{const r=S.rows(E,T);return S.moved(E,r.findIndex(x=>x.id===from),r.findIndex(x=>x.id===to),T)};
        const E=[{id:"b"},"er","gone","x"];
        eq(S.fromPins(["pen","er","pencil","gone"],T),[{id:"b"},"er","gone"]);
        eq(d(E,"","tool:x","tool:er","before"),[{id:"b"},"x","er","gone"]);
        eq(d(E,"","group:b","tool:x","after"),["er","gone","x",{id:"b"}]);
        eq(d(E,"","tool:x","tool:er","into"),[{id:"b"},{id:"new",name:"My tools",tools:["er","x"]},"gone"]);
        eq(d(E,"","tool:er","group:b","into"),[{id:"b",tools:["pen","pencil","er"]},"gone","x"]);
        eq(d(["pen",{id:"b"}],"","tool:pen","group:b","into"),[{id:"b"}]);
        eq(d(E,"","tool:use","tool:er","into")[1].tools,["er","use"]);
        eq(d(E,"","tool:er","tool:use","after"),[{id:"b"},"gone","x","er"]);
        eq(d(E,"","group:b","tool:er","into"),[{id:"new",name:"My tools",tools:["er",{id:"b"}]},"gone","x"]);
        const N=[{id:"o",name:"Outer",tools:["er",{id:"i",tools:["x","pen"]}]},"x"];
        eq(d([{id:"b"},{id:"o",tools:["er"]}],"","group:b","group:o","into"),[{id:"o",tools:["er",{id:"b"}]}]);
        eq(d(N,"o","tool:er","group:i","after"),[{id:"o",name:"Outer",tools:[{id:"i",tools:["x","pen"]},"er"]},"x"]);
        eq(d(N,"i","tool:x","tool:pen","after")[0].tools[1].tools,["pen","x"]);
        eq(d(N,"i","tool:pen","","out"),[{id:"o",name:"Outer",tools:["er",{id:"i",tools:["x"]},"pen"]},"x"]);
        eq(d(N,"o","group:i","","out"),[{id:"o",name:"Outer",tools:["er"]},{id:"i",tools:["x","pen"]},"x"]);
        eq(d([{id:"o",tools:["x"]},"er","x"],"o","tool:x","","out"),["x","er"]);
        eq(d([{id:"b"}],"b","tool:pen","","out"),[{id:"b",tools:["pencil"]},"pen"]);
        eq(S.toggled(N,"er","i",T)[0].tools[1].tools,["x","pen","er"]);
        eq(S.renamed(N,"i","In")[0].tools[1].name,"In");
        eq(S.groupToggled(N,"i"),[{id:"o",name:"Outer",tools:["er"]},"x"]);
        eq(S.groupToggled(N,"b").length,3);
        eq(S.groups(N).map(g=>[g.group.id,g.inside]),[["o",""],["i","o"]]);
        eq(S.rows(N,T).map(r=>r.id+r.depth),["group:o0","o:er1","group:i1","i:x2","i:pen2","end:i2","end:o1",":x0"]);
        eq(mv(N,":x","o:er"),[{id:"o",name:"Outer",tools:["x","er",{id:"i",tools:["x","pen"]}]}]);
        eq(mv(N,"group:i",":x"),[{id:"o",name:"Outer",tools:["er"]},"x",{id:"i",tools:["x","pen"]}]);
        eq(mv(N,"group:o","i:pen"),N);
        eq(mv([{id:"b"},{id:"o",tools:["er"]}],"group:b","o:er"),[{id:"o",tools:["er",{id:"b"}]}]);
        eq(mv(["er",{id:"b"}],"er","b:pen"),["er",{id:"b"}]);
        eq(mv(["er",{id:"b"}],":er","b:pen"),[{id:"b",tools:["pen","er","pencil"]}]);
        eq(S.parse('[{"id":"o","tools":["a",{"id":3}]},"x",5]'),["x"]);
        eq(S.parse("nope"),null);
    }
}
