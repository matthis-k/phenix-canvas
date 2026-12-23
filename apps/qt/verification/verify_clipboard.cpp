// Clipboard, diagrams and designs.
#include "verification.h"
#include "construction_variant_verification.h"

// Pasting, diagrams, designs and the quick inspector.
int Verification::frames() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QSettings().setValue("ui/sidebarPins",R"(["phenix.ink.pen","phenix.diagram.edit"])");
    QSettings().setValue("ui/namedPalettes","[]");
    appearance.setTestScheme(Qt::ColorScheme::Light);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("diagram.canvas"))))return 8;
    window->resize(1160,760);
    const auto pause=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Diagram %s: %s\n",label,pass?"PASS":"FAIL");return pass;
    };
    const auto find=[&](auto &&self,QQuickItem *item,const QString &name)->QQuickItem*{
        if(item->objectName()==name&&item->isVisible())return item;
        for(auto *child:item->childItems())if(auto *result=self(self,child,name))return result;
        return nullptr;
    };
    const auto visual=[&](const QString &name){return find(find,window->contentItem(),name);};
    auto pointer=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
        static ulong time=2000;
        time+=type==QEvent::MouseButtonPress?600:24;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
    };
    const auto gesture=[&](std::initializer_list<QPointF> points,int hold=0){
        if(!points.size())return;
        pointer(QEvent::MouseButtonPress,*points.begin(),Qt::LeftButton,Qt::LeftButton);
        if(hold)pause(hold);
        for(auto it=std::next(points.begin());it!=points.end();++it){
            pointer(QEvent::MouseMove,*it,Qt::NoButton,Qt::LeftButton);pause(22);
        }
        pointer(QEvent::MouseButtonRelease,*std::prev(points.end()),Qt::LeftButton,Qt::NoButton);
        pause(140);
    };
    const auto click=[&](const QString &name,int hold=0){
        auto *item=visual(name);
        if(!item){std::fprintf(stderr,"Diagram control missing: %s\n",qPrintable(name));return false;}
        const auto center=[&]{return item->mapToScene({item->width()/2.,item->height()/2.});};
        if(name.startsWith("toolRowAction-")){
            auto *scroll=visual("fullSettingsScroll");
            auto *view=scroll?qobject_cast<QQuickItem*>(scroll->property("contentItem").value<QObject*>()):nullptr;
            if(view){
                const auto point=view->mapFromScene(center());
                if(!view->contains(point)){
                    const auto y=view->property("contentY").toDouble();
                    const auto max=std::max(0.,view->property("contentHeight").toDouble()-view->height());
                    view->setProperty("contentY",std::clamp(y+point.y()-view->height()/2.,0.,max));
                    pause(100);
                }
            }
        }
        gesture({center()},hold);
        return true;
    };
    const auto shot=[&](const QString &name){
        // A capture checkpoint is also a UI settle point. CI should
        // replay the same timing even when it does not save images.
        pause(200);
        if(artifacts.isEmpty())return true;
        QDir().mkpath(artifacts);
        return window->grabWindow().save(QDir(artifacts).filePath(name+".png"));
    };
    if(const auto i=args.indexOf("--video-poster-test");i>=0){
        if(i+1>=args.size())return 8;
        const auto file=QFileInfo(args.at(i+1)).absoluteFilePath().toUtf8();
        pause(150);
        const auto result=canvas_detail::object(canvas_media_frame_create(file.constData(),
            R"({"kind":"video","mime":"video/mp4","label":"Poster preview","rect":[365,138,430,292]})"));
        if(!check(result.value("ok").toBool(),"seed a local video fixture")){qWarning()<<result;return 8;}
        canvas->extensionDocumentChanged();
        const auto posterReady=[&]{
            for(int attempt=0;attempt<65;++attempt){
                const auto *poster=visual("multimedia-video-poster");
                if(poster&&poster->property("status").toInt()==1){
                    const auto source=poster->property("source").toUrl();
                    return source.isLocalFile()&&!QImage(source.toLocalFile()).isNull();
                }
                pause(85);
            }
            return false;
        };
        if(!check(posterReady(),"a real local video decodes a still in the card without a click"))return 8;
        const auto *card=visual("multimedia-frame-view");
        if(!check(card&&card->property("localUrl").toUrl().isEmpty()&&visual("multimedia-thumbnail-action")&&
                  !visual("multimedia-activate")&&!visual("multimedia-play-toggle"),"the still does not start playback or acquire its lease"))return 8;
        if(!shot("Video - still on insert")||!canvas->save()||
           !canvas->open(QUrl::fromLocalFile(scratch.filePath("diagram.canvas"))))return 8;
        if(!check(posterReady(),"a saved local video previews again on reopen without pressing Play"))return 8;
        if(!click("multimedia-thumbnail-action"))return 8;
        for(int attempt=0;attempt<30&&!visual("multimedia-play-toggle");++attempt)pause(85);
        if(!check(visual("multimedia-play-toggle")&&!visual("multimedia-thumbnail-action"),
                  "tapping the thumbnail opens real playback controls"))return 8;
        return 0;
    }
    const QString pen="phenix.ink.pen",diagram="phenix.diagram.edit";
    if(args.contains("--quick-inspector-test")){
        const QString wire="phenix.wireframe.edit";
        const QString kind="phenix.wireframe.screen";
        const auto payload=[&]{
            return canvas->frameRows(kind).value(0).toMap().value("payload").toMap();
        };
        const auto component=[&](int i){
            return payload().value("root").toMap().value("children").toList().value(i).toMap();
        };
        const auto radius=[](const QVariantMap &node){return node.value("style").toMap().value("radius").toDouble();};
        const auto enter=[&](const QString &field,const QString &value){
            auto *found=visual("selectionProperty-"+field);
            if(!found){qWarning()<<"Missing selection property"<<field;return false;}
            found->forceActiveFocus();
            if(!found->setProperty("text",value))return false;
            QKeyEvent press(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease,Qt::Key_Return,Qt::NoModifier);
            QCoreApplication::sendEvent(window,&press);
            QCoreApplication::sendEvent(window,&release);
            pause(160);return true;
        };
        canvas->setTool(wire);pause(160);
        gesture({{450,125},{620,275},{785,425},{950,590}});
        const auto inspectorReady = [&] { return visual("selectionProperty-corners") != nullptr; };
        for (int attempt = 0; attempt < 30 && !inspectorReady(); ++attempt) pause(20);
        const int screenCount = canvas->frameRows(kind).size();
        if (!check(screenCount == 1 && inspectorReady(), "drawing a screen opens its Quick Settings sidebar")) {
            qWarning() << "screens" << screenCount << "tool" << canvas->tool()
                       << "sidebar available" << window->property("inspectorAvailable")
                       << "selection" << window->property("inspectorSelection")
                       << "sidebar span" << window->property("sidebarSpan")
                       << "shown" << window->property("inspectorShown");
            if (auto *panel=window->findChild<QQuickItem*>("toolSettingsPanel")) {
                QQmlExpression state(qmlContext(panel), panel, QStringLiteral(
                    "JSON.stringify({tool:toolId,opened:opened,contextual:contextual,keys:inlineKeys,"
                    "actions:rowActions.length,menuActions:menuData.rows_panel?.actions?.length,visible:visible})"));
                qWarning() << "settings panel" << state.evaluate().toString();
            }
            return 8;
        }
        if(!enter("corners","18")||!check(radius(payload().value("root").toMap())==18.,
                  "inline radius edits the current screen"))return 8;
        if(!click("toolRowAction-Add button")||!check(visual("selectionProperty-label")&&component(0).value("kind")=="button",
                  "a new component is immediately selected in the same sidebar"))return 8;
        if(!enter("label","Save draft")||!enter("corners","12")||
            !check(component(0).value("label")=="Save draft"&&radius(component(0))==12.,
                   "inline edits reach only the button"))return 8;
        if(!click("toolRowAction-Add slider")||!check(component(1).value("kind")=="slider"&&radius(component(1))==0.&&
                inspectorReady()&&visual("selectionProperty-corners")->property("text").toString()=="0",
                "a new slider gets its own values, not the button's radius"))return 8;
        const auto row=canvas->frameRows(kind).value(0).toMap();
        const auto stale=canvas->actionResult(wire,QVariantMap{
            {"action","corners"},{"id",QVariant::fromValue(row.value("id").toString().toULongLong())},
            {"path",QVariantList{0}},{"selection_only",true},{"value","30"}});
        if(!check(!stale.value("ok").toBool()&&radius(component(0))==12.,
                  "a stale edit is rejected after changing selection"))return 8;
        gesture({{490,156}});
        auto *corners=visual("selectionProperty-corners");
        if(!check(corners&&corners->property("text").toString()=="12",
                  "tapping the button restores its own settings"))return 8;
        if(!shot("Quick Settings - selected button"))return 8;
        return 0;
    }
    if(args.contains("--design-test")||args.contains("--mermaid-frame-test")){
        const QString wire="phenix.wireframe.edit";
        const QString wireType="phenix.wireframe.screen";
        const QString diagramType="phenix.diagram.mermaid-frame";
        const auto one=[&](const QString &type){return canvas->frameRows(type).value(0).toMap();};
        const auto content=[&](const QString &type){return one(type).value("payload").toMap();};
        const auto act=[&](const QString &tool,const QVariantMap &input){
            auto result=canvas->actionResult(tool,input);
            if(!result.value("ok").toBool())qWarning()<<result;
            pause(160);return result.value("ok").toBool();
        };
        if(args.contains("--design-test")){
        canvas->setTool(wire);pause(160);
        if(!act(wire,{{"action","demo"},{"at",QVariantList{370.,105.}}})||
           !check(content(wireType).value("width").toDouble()==560.,"wireframe preset"))return 8;
        const auto wi=one(wireType).value("id").toString().toULongLong();
        const auto style=[&](QVariantList path,QString action,QString value){
            return act(wire,{{"id",QVariant::fromValue(wi)},{"path",path},{"action",action},{"value",value}});
        };
        for(const auto &[op,value]:std::initializer_list<std::pair<QString,QString>>{
                {"corners","22"},{"fill","#F3F4FF"},{"border","#929BBC"}})
            if(!style({},op,value))return 8;
        for(const auto &path:QList<QVariantList>{{1,0},{1,1}}){
            if(!style(path,"corners","13")||!style(path,"fill","#FFFFFF")||
               !style(path,"border","#BCC5DC")||!style(path,"margin","0, 3"))return 8;
        }
        if(!style({1,0,2},"corners","12")||!style({1,0,2},"fill","#395AA6")||
            !style({1,0,2},"text_color","#FFFFFF"))return 8;
        if(!shot("Wireframe - tablet width"))return 8;
        gesture({{930,345},{880,345},{820,345},{770,345},{730,345}});
        if(!check(std::abs(content(wireType).value("width").toDouble()-360.)<2.,
            "native resize handle reflows the screen at 360 px"))return 8;
        if(!shot("Wireframe - phone width"))return 8;
        canvas->undo();pause(160);
        if(!check(content(wireType).value("width").toDouble()==560.,"undo restores wireframe width"))return 8;
        if(!act(wire,{{"id",QVariant::fromValue(wi)},{"action","select"},{"path",QVariantList{}}}))return 8;
        const auto inspector=canvas_detail::object(canvas_menu(wire.toUtf8().constData()));
        if(!check(inspector.value("rows_panel").toObject().value("actions").toArray().size()>3,
                  "selected wireframe exposes styling and export controls"))return 8;
        QQmlExpression openWireSettings(qmlContext(window),window,"openSettings({id:'phenix.wireframe.edit'})");
        openWireSettings.evaluate();pause(250);
        if(openWireSettings.hasError())qWarning()<<openWireSettings.error();
        if(!click("toolRowAction-Copy design spec")||!click("rowActionCopy"))return 8;
        const auto spec=QJsonDocument::fromJson(QGuiApplication::clipboard()->text().toUtf8()).object();
        if(!check(spec.value("format").toString()=="phenix.canvas.wireframe-handoff"&&
                  spec.value("screen").toObject().value("root").toObject().value("style").toObject().value("radius").toDouble()==22.&&
                  spec.value("resolved_layout").toObject().value("elements").toArray().size()>6,
                  "clipboard export contains styled components and resolved bounds"))return 8;
        if(!artifacts.isEmpty()){
            QFile output(QDir(artifacts).filePath("Wireframe - design spec.json"));
            if(!output.open(QIODevice::WriteOnly)||output.write(QJsonDocument(spec).toJson())<0)return 8;
        }
        if(!click("rowActionClose"))return 8;
        QQmlExpression closeWireSettings(qmlContext(window),window,"resizeSidebar(0)");
        closeWireSettings.evaluate();pause(170);
        const QString figma=QString::fromUtf8(R"fig({"type":"FRAME","name":"Settings from Figma","layoutMode":"VERTICAL",
                "width":320,"height":480,"paddingTop":16,"paddingLeft":16,"paddingRight":16,"itemSpacing":10,
                "children":[{"type":"TEXT","characters":"Preferences"},{"type":"INSTANCE","name":"Slider / Brightness","layoutSizingHorizontal":"FILL"}]})fig");
        if(!act(wire,{{"action","import_figma"},{"source",figma},{"at",QVariantList{75.,105.}}})||
           !check(canvas->frameRows(wireType).size()==2,"Figma Auto Layout JSON creates a second editable screen"))return 8;
        }
        if(!canvas->open(QUrl::fromLocalFile(scratch.filePath("frame.canvas"))))return 8;
        canvas->setTool(pen);pause(160);
        const QString original="flowchart LR\n%% keep this comment\nA[Start] --> B[Next]\n";
        if(!act(diagram,{{"action","frame_create"},{"source",original},{"screen",QVariantMap{{"x",345.},{"y",160.}}}})||
           !check(content(diagramType).value("source").toString()==original,"Mermaid frame preserves source"))return 8;
        const auto graphPainted=[&]{
            const QImage actual=window->grabWindow();
            if(actual.isNull())return false;
            int shaded=0;
            for(int y=215;y<475;++y)for(int x=365;x<855;++x){
                const auto c=actual.pixelColor(x,y);
                if(c.blue()>c.red()+5&&c.red()<175)++shaded;
            }
            std::fprintf(stderr,"Mermaid pixels: %d; Canvas error: %s\n",shaded,qPrintable(canvas->error()));
            return shaded>150;
        };
        const auto rendered=canvas_detail::object(canvas_scene(pen.toUtf8().constData())).value("groups").toArray();
        if(!check(rendered.size()>=2,"Mermaid object has native paint groups"))return 8;
        if(!shot("Mermaid - diagram view")||!check(graphPainted(),"initial Diagram tab has visible node and edge pixels")){
            QImage direct(window->size(),QImage::Format_ARGB32_Premultiplied);
            direct.fill(canvas->fillColor());
            {QPainter draw(&direct);canvas->paint(&draw);}
            if(!artifacts.isEmpty())direct.save(QDir(artifacts).filePath("Mermaid - direct paint debug.png"));
            return 8;
        }
        if(!click("mermaidFrameEditLabels")||!click("mermaidLabelTarget-0"))return 8;
        auto *label=visual("mermaidNodeLabel");
        if(!label||!label->setProperty("text",QString("Review"))||!click("mermaidLabelApply")||
            !check(content(diagramType).value("source").toString().contains("Review"),"visual label edit updates Mermaid source"))return 8;
        const auto editedSource=content(diagramType).value("source").toString();
        if(!shot("Mermaid - edited diagram")||!click("mermaidFrameSourceTab"))return 8;
        auto *editor=visual("mermaidFrameSource");
        if(!editor)return 8;
        editor->forceActiveFocus();
        editor->setProperty("text",QString("flowchart LR\nA[unterminated"));
        pause(100);
        if(!click("mermaidFrameApply")||!visual("mermaidFrameError")||
           !check(content(diagramType).value("source").toString()==editedSource,"invalid source keeps the last good diagram"))return 8;
        editor->forceActiveFocus();
        const QString updated="classDiagram\nA <|-- B\n";
        editor->setProperty("text",updated);pause(100);
        const auto viewBeforePan=canvas->extensionView();
        auto viewAway=viewBeforePan;
        viewAway.insert("offset",QJsonObject{{"x",-9000},{"y",0}});
        auto setView=[&](const QJsonObject &view){
            const auto json=QJsonDocument(view).toJson(QJsonDocument::Compact);
            if(!canvas_view(json.constData()))return false;
            canvas->extensionViewChanged();pause(220);return true;
        };
        if(!setView(viewAway)||!check(!visual("mermaidFrameSource"),"offscreen Mermaid frame releases its UI")||
           !setView(viewBeforePan))return 8;
        editor=visual("mermaidFrameSource");
        if(!check(editor&&editor->property("visible").toBool()&&editor->property("text").toString()==updated&&
                  content(diagramType).value("source").toString()==editedSource,
                  "panning away and back preserves an unapplied draft without committing it"))return 8;
        if(!click("mermaidFrameApply")||!check(content(diagramType).value("source").toString()==updated,
            "Apply updates the native graph from the source editor"))return 8;
        if(!shot("Mermaid - source view")||!click("mermaidFrameDiagramTab")||!check(graphPainted(),"source edit repaints the diagram")||!shot("Mermaid - updated diagram"))return 8;
        return 0;
    }
    if(args.contains("--diagram-test")){
    bool finished=false;
    const auto evidence=qScopeGuard([&]{
        if(!finished&&!artifacts.isEmpty())
            window->grabWindow().save(QDir(artifacts).filePath("Diagram - first failure.png"));
    });
    const auto group=[&](int id)->QJsonObject{
        auto groups=canvas_detail::object(canvas_scene(diagram.toUtf8().constData())).value("groups").toArray();
        for(auto item:groups)if(item.toObject().value("object").toInt(-1)==id)return item.toObject();
        return {};
    };
    pause(280);
    if(!check(click("dockTool-"+diagram)&&canvas->tool()==diagram,"one tap opens Diagram mode"))return 8;
    gesture({{350,237},{480,319},{570,375}});
    gesture({{725,260},{820,345},{935,397}});
    gesture({{570,306},{650,318},{725,329}});
    if(!click("dockTool-"+pen))return 8;
    // A handwritten 'OK' in the first node, a check in the second and a
    // separate underline. The underline remains on the page.
    gesture({{405,292},{394,296},{391,307},{394,320},{402,324},{415,319},{419,306},{414,294},{405,292}});
    gesture({{434,290},{434,306},{435,323}});
    gesture({{452,290},{435,306},{453,323}});
    gesture({{804,325},{819,338},{845,313}});
    gesture({{368,428},{389,426},{414,423},{443,424}});
    if(!click("dockTool-"+diagram)||!shot("Diagram - before moving"))return 8;
    gesture({{475,340},{497,415},{536,480}});
    if(!check(shot("Diagram - handwriting moves with the node"),"native draw, connect and move frame"))return 8;
    const auto oldInk=group(4),oldConnector=group(3);
    const auto width=[](const QJsonObject &item){const auto b=item.value("bounds").toArray();return b.size()==4?b[2].toDouble()-b[0].toDouble():0.;};
    const auto oldWidth=width(group(1));
    gesture({{631,515},{648,539},{679,559}});
    if(!check(oldWidth>0.&&width(group(1))>oldWidth+40.&&group(4)==oldInk&&group(3)!=oldConnector,
            "dragging the corner resizes the frame and reroutes the connector without stretching ink"))return 8;
    if(!shot("Diagram - resized by corner"))return 8;
    // The row controls are the real inspector, including the actual text prompt and clipboard.
    if(!dragSidebarTo(window,"full",pointer))return 8;
    gesture({{825,283}});
    if(!click("toolRowAction-Edit node label"))return 8;
    auto *label=visual("rowActionLineInput");
    if(!label||!label->setProperty("text","Checked")||!click("rowActionApply"))return 8;
    pause(280);
    gesture({{520,432}});
    if(!click("toolRowAction-Edit node label"))return 8;
    label=visual("rowActionLineInput");
    if(label)std::fprintf(stderr,"Selected label is '%s'\n",qPrintable(label->property("text").toString()));
    if(!check(label&&label->property("text").toString().isEmpty()&&click("rowActionClose"),
            "label actions follow selection without reopening settings"))return 8;
    pause(280);
    if(!click("toolRowAction-Fit to content"))return 8;
    if(!check(width(group(1))<oldWidth-20.&&group(4)==oldInk,"fit to content snugs the frame around stationary handwriting"))return 8;
    if(!shot("Diagram - fit to handwriting"))return 8;
    if(!click("toolRowAction-Remove node"))return 8;
    if(!check(group(1).isEmpty()&&group(3).isEmpty()&&group(4).isEmpty()&&!group(2).isEmpty(),
            "removing a node removes its own ink and arrows, not the other node"))return 8;
    canvas->undo();pause(200);
    if(!check(!group(1).isEmpty()&&group(4)==oldInk,"undo restores the editable group"))return 8;
    if(!click("toolRowAction-Import Mermaid"))return 8;
    auto *area=visual("rowActionMultilineInput");
    if(!check(area&&area->setProperty("text",QString("flowchart LR\n A --> B\n click A invalid")),"the import dialog accepts multiline input"))return 8;
    if(!click("rowActionApply"))return 8;
    auto *errorLabel=visual("rowActionError");
    if(!check(errorLabel&&errorLabel->property("text").toString().contains("3")&&visual("rowActionMultilineInput"),
            "invalid source shows a line-specific error without dismissing the dialog"))return 8;
    area=visual("rowActionMultilineInput");
    if(!area||!area->setProperty("text",QString::fromUtf8(R"mermaid(flowchart LR
 A["Sketch"] --> B{"Ready?"}
 B -->|"Yes"| C("Ship")
 B -->|"Not yet"| D["Revise"]
)mermaid")))return 8;
    if(!click("rowActionApply"))return 8;
    pause(280);
    if(auto *error=visual("rowActionError"))std::fprintf(stderr,"Import response: %s\n",qPrintable(error->property("text").toString()));
    auto *dialog=window->findChild<QObject*>("rowActionDialog");
    if(!check(dialog&&!dialog->property("opened").toBool(),"valid Mermaid creates editable diagram objects"))return 8;
    if(!click("toolRowAction-Export Mermaid")||!click("rowActionCopy"))return 8;
    const auto copied=QGuiApplication::clipboard()->text();
    if(!check(copied.contains("Checked")&&copied.contains("Ready?")&&copied.contains("Not yet")&&copied.contains("Ship")&&copied.count("-->")==4,
            "copies both the pen-built and source-imported graph to the clipboard"))return 8;
    if(!check(shot("Diagram - copy Mermaid"),"capture Mermaid export dialog")||
       !check(click("rowActionClose")&&!dialog->property("opened").toBool(),"close Mermaid export dialog"))return 8;
    // A closing popup stops being opened before its modal blocker exits.
    for(int i=0;i<20&&dialog->property("visible").toBool();++i)pause(25);
    if(!check(!dialog->property("visible").toBool(),"wait for export dialog to release modal input")||
       !check(dragSidebarTo(window,"quick",pointer),"drag full Diagram inspector to Quick Settings"))return 8;
    QQmlExpression collapse(qmlContext(window),window,"resizeSidebar(0)");
    collapse.evaluate();
    if(!shot("Diagram - imported flowchart"))return 8;
    if(!artifacts.isEmpty()){
        const auto dst=QDir(artifacts).filePath("Phenix Canvas - Diagram demo.canvas");
        QFile::remove(dst);
        if(!canvas->save()||!QFile::copy(scratch.filePath("diagram.canvas"),dst))return 8;
    }
    auto fresh=[&](const QString& name){
        if(!canvas->open(QUrl::fromLocalFile(scratch.filePath(name+".canvas"))))return false;
        pause(250);
        return click("dockTool-"+diagram)&&dragSidebarTo(window,"full",pointer);
    };
    auto paste=[&](const QString& source){
        if(!click("toolRowAction-Import Mermaid"))return false;
        auto *input=visual("rowActionMultilineInput");
        if(!input||!input->setProperty("text",source)||!click("rowActionApply"))return false;
        pause(280);
        if(auto *error=visual("rowActionError"))std::fprintf(stderr,"Typed import: %s\n",qPrintable(error->property("text").toString()));
        return !dialog->property("opened").toBool();
    };
    auto copySource=[&]{
        if(!click("toolRowAction-Export Mermaid")||!click("rowActionCopy"))return QString();
        auto text=QGuiApplication::clipboard()->text();
        click("rowActionClose");pause(280);
        return text;
    };
    if(!fresh("classes")||!paste(QString::fromUtf8(R"mermaid(classDiagram
 direction LR
 class Cart {
   +String id
   +add(Item)
 }
 class Item {
   +String name
   +price()
 }
 Cart "1" *-- "0..*" Item : contains
)mermaid")))return 8;
    gesture({{448,147}});
    if(!click("toolRowAction-Edit class members"))return 8;
    auto *members=visual("rowActionMultilineInput");
    if(!members||!members->setProperty("text",QString("+String id\n+add(Item)\n+total()"))||!click("rowActionApply"))return 8;
    pause(280);
    if(!check(group(1).value("paths").toArray().size()>=7,
            "every edited class member has a rendered row"))return 8;
    const auto classSource=copySource();
    if(!check(classSource.startsWith("classDiagram")&&classSource.contains("total()")&&classSource.contains("0..*")&&
              (classSource.contains("*--")||classSource.contains("--*")),
              "UML class members remain editable and export with composition and multiplicity"))return 8;
    if(!shot("Diagram - editable UML classes"))return 8;
    if(!fresh("states")||!paste(QString::fromUtf8(R"mermaid(stateDiagram-v2
 direction TB
 [*] --> Draft
 Draft --> Review : Submit
 Review --> Draft : Revise
 Review --> [*] : Approve
)mermaid")))return 8;
    const auto stateSource=copySource();
    if(!check(stateSource.startsWith("stateDiagram-v2")&&stateSource.count("[*]")==2&&stateSource.contains("Approve")&&
              stateSource.contains("Revise"),"state transitions and distinct start/end markers round-trip"))return 8;
    if(!shot("Diagram - editable state machine"))return 8;
        finished=true;
    return 0;
    }
    // Actual native long-press path and context controls, not a direct import.
    canvas->setTool(pen);
    pause(160);
    const QPointF pasteAt(570,280);
    QPointingDevice stylus("Clipboard test pen",9161,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1);
    ulong stamp=27000;
    const auto holdPaste=[&]{
        const auto scene=canvas->mapToScene(pasteAt);
        for(const auto type:{QEvent::TabletPress,QEvent::TabletRelease}){
            const bool down=type==QEvent::TabletPress;
            QTabletEvent event(type,&stylus,scene,window->mapToGlobal(scene),down?.45:0.,0,0,0.,0.,0,
                Qt::NoModifier,Qt::LeftButton,down?Qt::LeftButton:Qt::NoButton);
            stamp+=down?40:720;event.setTimestamp(stamp);
            QCoreApplication::sendEvent(window,&event);
            pause(down?700:120);
        }
    };
    const auto row=[&](auto &&self,QQuickItem *item,const QString &label)->QQuickItem*{
        if(!item->isVisible())return nullptr;
        if(item->objectName()=="canvasContextAction"&&item->property("text").toString()==label)return item;
        for(auto *child:item->childItems())if(auto *result=self(self,child,label))return result;
        return nullptr;
    };
    const auto findChoice=[&](const QString &label){return row(row,window->contentItem(),label);};
    const auto choose=[&](const QString &label){
        auto *item=findChoice(label);
        if(!item)return false;
        gesture({item->mapToScene({item->width()/2.,item->height()/2.})});
        return true;
    };
    const auto sceneGroups=[&]{
        const auto payload=canvas_detail::object(canvas_scene(pen.toUtf8().constData())).value("groups").toArray();
        QJsonArray objects;
        for(const auto item:payload)
            if(item.toObject().value("object").toInt()>0)objects.append(item);
        return objects;
    };
    auto *touch=new QPointingDevice("Clipboard test touch",9162,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,
        QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(touch);
    const auto contextClosed=[&]{
        const auto *bubble=window->findChild<QObject*>("canvasContextBubble");
        if(!bubble)return false;
        for(int i=0;i<50&&(bubble->property("visible").toBool()||!canvas->isEnabled());++i)pause(20);
        return !bubble->property("visible").toBool()&&canvas->isEnabled();
    };
    const auto holdTouch=[&]{
        if(!contextClosed()){
            std::fprintf(stderr,"Canvas touch target remains blocked after closing the context menu\n");
            return false;
        }
        for(const auto state:{QEventPoint::State::Pressed,QEventPoint::State::Released}){
            const auto scene=canvas->mapToScene(pasteAt);
            QWindowSystemInterface::TouchPoint contact;
            contact.id=1;contact.state=state;
            contact.area={QPointF(window->mapToGlobal(scene.toPoint()))-QPointF(5,5),QSizeF(10,10)};
            contact.normalPosition={scene.x()/window->width(),scene.y()/window->height()};
            contact.pressure=state==QEventPoint::State::Pressed?1.:0.;
            QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,stamp+=740,touch,{contact});
            pause(state==QEventPoint::State::Pressed?700:130);
        }
        return true;
    };
    const QString asDiagram="Paste as diagram",asText="Paste as text";
    const QString original="\x60\x60\x60mermaid\nflowchart LR\nA[Sketch] --> B[Review]\n\x60\x60\x60";
    auto *clipboard=QGuiApplication::clipboard();
    clipboard->clear();
    holdPaste();
    if(!check(!findChoice(asText)&&!findChoice(asDiagram),"empty clipboard offers no paste action"))return 8;
    // A stationary pen may make a dot when no menu is available.
    if(!sceneGroups().isEmpty())canvas->undo();
    clipboard->setText(original);
    holdPaste();
    if(!check(findChoice(asDiagram)&&findChoice(asText)&&sceneGroups().isEmpty(),
        "a stylus hold on blank canvas offers both interpretations without inking"))return 8;
    if(!shot("Clipboard - paste choice"))return 8;
    // The popup holds a snapshot: changing the OS clipboard must not
    // change what the already displayed action inserts.
    clipboard->setText(QStringLiteral("changed after opening"));
    if(!choose(asDiagram)||!check(sceneGroups().size()==1&&canvas->tool()==pen&&
        clipboard->text()=="changed after opening","diagram inserts a single editable Mermaid frame without switching tools"))return 8;
    if(!shot("Clipboard - editable diagram"))return 8;
    canvas->undo();pause(120);
    if(!check(sceneGroups().isEmpty(),"one undo removes the pasted diagram"))return 8;
    clipboard->setText(original);
    holdPaste();
    if(!choose(asText)||!check(sceneGroups().size()==1,"Paste as text inserts one editable text object"))return 8;
    canvas->undo();pause(120);
    clipboard->setText("flowchart LR\nA[unterminated");
    holdPaste();
    if(!check(!findChoice(asDiagram)&&findChoice(asText),
        "invalid Mermaid is only offered as text"))return 8;
    if(!choose(asText))return 8;
    canvas->undo();pause(120);
    QFile file(scratch.filePath("example.mmd"));
    if(!file.open(QIODevice::WriteOnly)||file.write(original.toUtf8())<0)return 8;
    file.close();
    auto *mmd=new QMimeData;
    mmd->setUrls({QUrl::fromLocalFile(file.fileName())});
    clipboard->setMimeData(mmd);
    holdPaste();
    if(!check(findChoice(asDiagram)&&findChoice(asText),"a copied .mmd file offers both choices"))return 8;
    if(!choose(asDiagram)||!check(sceneGroups().size()==1,"copied file imports as native Mermaid frame"))return 8;
    canvas->undo();pause(120);
    clipboard->clear();
    canvas->setTool("phenix.selection.select");pause(120);
    if(!holdTouch())return 8;
    if(!check(findChoice("Insert image…")&&findChoice("Insert PDF…")&&
              findChoice("Insert audio or video…")&&findChoice("Insert Mermaid diagram")&&
              !findChoice("Paste image"),
              "a blank finger hold with Normal exposes inserts without a clipboard"))return 8;
    if(!shot("Context - blank canvas insert"))return 8;
    auto *insertBubble=window->findChild<QObject*>("canvasContextBubble");
    if(!insertBubble||!QMetaObject::invokeMethod(insertBubble,"close"))return 8;
    // Material's exit scale animation can retain its hit target after it
    // is visually faded. Send the next native touch once input is free.
    if(!check(contextClosed(),
              "dismissing the context menu releases the canvas touch target"))return 8;
    canvas->setTool(pen);pause(80);
    QImage screenshot(64,48,QImage::Format_ARGB32_Premultiplied);
    screenshot.fill(Qt::cyan);
    clipboard->setImage(screenshot);
    if(!holdTouch())return 8;
    if(!check(findChoice("Paste image")&&!findChoice(asText)&&!findChoice(asDiagram),
              "image-only clipboard offers paste image through a finger hold"))return 8;
    clipboard->setText("changed after opening");
    const QString raster="phenix.media.raster";
    if(!choose("Paste image")||!check(canvas->frameRows(raster).size()==1,
              "image snapshot inserts one raster frame using normal image import")) {
        std::fprintf(stderr,"Image paste error: %s\n",qPrintable(canvas->error()));
        return 8;
    }
    canvas->undo();canvas->setTool(pen);pause(120);
    if(!check(canvas->frameRows(raster).isEmpty(),"undo removes one pasted raster frame"))return 8;
    const QString wireType="phenix.wireframe.screen";
    const QString asWireframe="Paste as wireframe", asFigma="Paste Figma wireframe";
    const QString wireSource=R"({"format":"phenix.canvas.wireframe-handoff","version":1,"screen":{"title":"Pasted specimen","width":380,"height":450,"root":{"kind":"column","children":[{"kind":"button","label":"Apply","style":{"radius":12,"fill":[42,90,120]}}]}}})";
    clipboard->setText(wireSource);
    holdPaste();
    if(!check(findChoice(asWireframe)&&findChoice(asText)&&!findChoice(asFigma)&&!findChoice(asDiagram),
        "valid Canvas design spec is offered as wireframe and text only"))return 8;
    clipboard->setText("changed after opening");
    if(!choose(asWireframe)||!check(canvas->frameRows(wireType).size()==1&&canvas->tool()==pen&&
        clipboard->text()=="changed after opening","wireframe paste retains the clipboard snapshot and active tool"))return 8;
    const auto wire=canvas->frameRows(wireType).value(0).toMap().value("payload").toMap();
    const auto child=wire.value("root").toMap().value("children").toList().value(0).toMap();
    if(!check(wire.value("title").toString()=="Pasted specimen"&&child.value("label").toString()=="Apply"&&
        child.value("style").toMap().value("radius").toDouble()==12.,"pasted wireframe keeps its editable tree and style"))return 8;
    canvas->undo();pause(120);
    if(!check(canvas->frameRows(wireType).isEmpty(),"one undo removes the pasted wireframe"))return 8;
    clipboard->setText(QString(wireSource).replace("\"version\":1","\"version\":2"));
    holdPaste();
    if(!check(!findChoice(asWireframe)&&findChoice(asText),"unsupported design spec offers only text"))return 8;
    if(!choose(asText))return 8;
    canvas->undo();pause(120);
    clipboard->setText(R"({"type":"FRAME","name":"Copied from Figma","layoutMode":"VERTICAL","children":[{"type":"TEXT","characters":"Preferences"}]})");
    holdPaste();
    if(!check(findChoice(asFigma)&&findChoice(asText)&&!findChoice(asWireframe),
        "valid Figma Auto Layout clipboard JSON offers a separate interpretation"))return 8;
    if(!choose(asFigma)||!check(canvas->frameRows(wireType).size()==1,
        "Figma JSON pastes as an editable wireframe"))return 8;
    canvas->undo();pause(120);
    clipboard->setText("https://example.invalid/preview.gif");
    if(!holdTouch())return 8;
    if(!check(findChoice("Paste as web image")&&findChoice(asText)&&!findChoice(asDiagram),
        "finger hold recognizes direct GIF links without probing a server"))return 8;
    if(!choose("Paste as web image"))return 8;
    auto *web=visual("multimedia-frame-view");
    if(!check(web&&web->property("status").toString().contains("public HTTPS"),
              "pasting requests the preview once; the reserved test address is rejected without network"))return 8;
    if(!canvas->save()||!canvas->open(QUrl::fromLocalFile(scratch.filePath("diagram.canvas"))))return 8;
    pause(180);
    web=visual("multimedia-frame-view");
    if(!check(web&&web->property("status").toString().isEmpty()&&!web->property("loading").toBool(),
              "reopening the pasted frame does not automatically retry the failed fetch"))return 8;
    if(!canvas->open(QUrl::fromLocalFile(scratch.filePath("keyboard-paste.canvas"))))return 8;
    canvas->setTool(pen);pause(140);
    const auto keyPaste=[&]{
        canvas->forceActiveFocus();
        for(const auto kind:{QEvent::KeyPress,QEvent::KeyRelease}){
            QKeyEvent key(kind,Qt::Key_V,Qt::ControlModifier,"v");
            key.setTimestamp(stamp+=20);
            QCoreApplication::sendEvent(window,&key);
        }
        pause(160);
    };
    const auto copiedFile=[&](const QString &path){
        auto *data=new QMimeData;
        data->setUrls({QUrl::fromLocalFile(path)});
        data->setText(path); // File managers often include a second, plain path flavor.
        clipboard->setMimeData(data);
    };
    const auto scenePoint=canvas->mapToScene(pasteAt);
    QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
        window,stamp+=20,scenePoint,window->mapToGlobal(scenePoint),Qt::NoButton,Qt::NoButton,
        QEvent::MouseMove,Qt::NoModifier);
    pause(40);
    clipboard->setImage(screenshot);
    keyPaste();
    if(!check(canvas->frameRows(raster).size()==1&&!findChoice("Paste image")&&
              canvas->contextPlacement(pasteAt,false).value("type").toString()==raster,
        "Ctrl+V pastes a single screenshot directly at the pointer")){
        std::fprintf(stderr,"Ctrl+V screenshot: %lld raster(s), hit '%s', offered %d, error '%s'\n",
            static_cast<long long>(canvas->frameRows(raster).size()),
            qPrintable(canvas->contextPlacement(pasteAt,false).value("type").toString()),
            findChoice("Paste image")!=nullptr,qPrintable(canvas->error()));
        return 8;
    }
    canvas->undo();canvas->setTool(pen);pause(100);
    const auto imageFile=scratch.filePath("no-image-extension.data");
    if(!screenshot.save(imageFile,"PNG"))return 8;
    copiedFile(imageFile);
    keyPaste();
    if(!check(canvas->frameRows(raster).size()==1&&!findChoice("Paste image"),
              "a copied file with only a URI is identified as PNG by its contents"))return 8;
    canvas->undo();canvas->setTool(pen);pause(100);
    const auto plainFile=scratch.filePath("no-diagram-extension");
    if(!QFile::copy(file.fileName(),plainFile))return 8;
    copiedFile(plainFile);
    keyPaste();
    if(!check(findChoice(asDiagram)&&findChoice(asText)&&!findChoice("Insert PDF…"),
              "Ctrl+V offers the same valid diagram and text choices without unrelated actions"))return 8;
    if(!shot("Clipboard - Ctrl V paste choice")||
       !check(window->activeFocusItem()==findChoice(asDiagram),"keyboard paste focuses the first valid option"))return 8;
    for(const auto kind:{QEvent::KeyPress,QEvent::KeyRelease}){
        QKeyEvent key(kind,Qt::Key_Return,Qt::NoModifier);
        QCoreApplication::sendEvent(window,&key);
    }
    pause(160);
    if(!check(canvas->frameRows("phenix.diagram.mermaid-frame").size()==1,
              "choosing Diagram from Ctrl+V inserts an editable frame"))return 8;
    canvas->undo();canvas->setTool(pen);pause(100);
    const auto pdfPath=scratch.filePath("manual-without-pdf-extension.data");
    {
        QPdfWriter writer(pdfPath);
        QPainter painter(&writer);
        if(!painter.isActive())return 8;
        painter.drawText(100,150,"Clipboard PDF fixture");
    }
    copiedFile(pdfPath);keyPaste();
    for(int i=0;i<30&&canvas->frameRows("phenix.media.pdf-frame").isEmpty();++i)pause(25);
    if(!check(canvas->frameRows("phenix.media.pdf-frame").size()==1,
              "Ctrl+V recognizes a copied PDF file by its bytes and places a live frame"))return 8;
    canvas->undo();canvas->setTool(pen);pause(100);
    const QString artText="One clear text interpretation";
    clipboard->setText(artText);keyPaste();
    if(!check(canvas->frameRows("phenix.text.box").size()==1&&!findChoice(asText),
              "plain text pastes directly without opening the chooser"))return 8;
    const auto invalidPath=scratch.filePath("not-an-image.png");
    QFile invalid(invalidPath);
    if(!invalid.open(QIODevice::WriteOnly)||invalid.write(QByteArray(32,'\0'))!=32)return 8;
    invalid.close();
    const auto previous=sceneGroups().size();
    copiedFile(invalidPath);keyPaste();
    if(!check(sceneGroups().size()==previous&&!findChoice(asText)&&!findChoice("Paste image"),
              "an unsupported binary gets no paste choice, even with an image extension"))return 8;
    if(!canvas->open(QUrl::fromLocalFile(scratch.filePath("clipboard-objects.canvas"))))return 8;
    pause(100);
    clipboard->setText(artText);keyPaste();
    const QString select="phenix.selection.select";
    if(!canvas->action(select,QVariantMap{{"context","all"}})||
       !canvas->action(select,QVariantMap{{"context","copy"}}))return 8;
    clipboard->setText("A separate clipboard string");keyPaste();
    if(!check(findChoice(asText)&&findChoice("Paste Canvas objects"),
              "OS content and an editable Canvas fragment are offered separately"))return 8;
    if(!choose("Paste Canvas objects")||
       !check(canvas->frameRows("phenix.text.box").size()==2,
              "Ctrl+V preserves existing Canvas objects as editable fragments"))return 8;
    return 0;
}
