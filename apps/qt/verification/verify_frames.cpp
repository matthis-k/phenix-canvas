// Frames on a page: boards, layers and live views.
#include "verification.h"

// The list of drawing boards and diagrams on a page.
int ShellTest::framesIndex() {
    constexpr auto layers="phenix.layers.manage";
    constexpr auto board="phenix.layers.canvas-frame";
    constexpr auto diagram="phenix.diagram.mermaid-frame";
    const auto fixture=QUrl::fromLocalFile(dir.filePath("Frame collection.canvas"));
    if(!canvas->open(fixture))return 8;
    auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Frames index: %s: %s\n",label,pass?"PASS":"FAIL");return pass;
    };
    auto click=[&](const QByteArray &name){
        auto *item=qobject_cast<QQuickItem *>(findUi(name.constData()));
        if(!item||!item->isVisible())return false;
        const QPointF p=item->mapToScene({item->width()/2.,item->height()/2.});
        static ulong t=56000;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,t+=30,p,QPointF(window->mapToGlobal(p.toPoint())),Qt::LeftButton,Qt::LeftButton,QEvent::MouseButtonPress,Qt::NoModifier);
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,t+=30,p,QPointF(window->mapToGlobal(p.toPoint())),Qt::NoButton,Qt::LeftButton,QEvent::MouseButtonRelease,Qt::NoModifier);
        settle();return true;
    };
    auto enter=[&]{return click("notebooksActionsButton")&&click("moreNotebookActionsButton")&&click("openFramesIndex")&&visible("framesIndexPanel");};
    auto rows=[&]{return canvas->indexPlacements({board,diagram});};
    auto shot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    settle();
    auto draw=[&](QPointF a,QPointF b,Qt::MouseButton button=Qt::LeftButton){
        static ulong t=66000;
        auto event=[&](QPointF p,QEvent::Type phase,Qt::MouseButton trigger,Qt::MouseButtons held){
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,t+=30,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
        };
        event(a,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        event(a,QEvent::MouseButtonPress,button,button);
        if(a!=b)for(int i=1;i<=8;++i)event(a+(b-a)*i/8.,QEvent::MouseMove,Qt::NoButton,button);
        event(b,QEvent::MouseButtonRelease,button,Qt::NoButton);settle();
    };
    auto choose=[&](const QString &label){
        auto *overlay=qobject_cast<QQuickItem*>(window->contentItem());
        auto find=[&](auto &&self,QQuickItem *parent)->QQuickItem*{
            if(parent->isVisible()&&parent->objectName()=="canvasContextAction"&&parent->property("text")==label)return parent;
            for(auto *child:parent->childItems())if(auto *result=self(self,child))return result;
            return nullptr;
        };
        auto *item=find(find,overlay);
        if(!item)return false;
        const auto p=item->mapToScene({item->width()/2.,item->height()/2.});
        draw(p,p);return true;
    };
    if(!canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
    canvas->extensionViewChanged();
    if(!check(enter()&&click("addIndexedFrame")&&rows().isEmpty()&&canvas->tool()=="phenix.layers.frame",
              "Notebook → Frames → Draw arms the ordinary frame gesture"))return 8;
    draw({465,180},{465,180});
    if(!check(rows().isEmpty(),"a tap does not create an accidental board"))return 8;
    draw({465,180},{695,395});
    if(!check(rows().size()==1,"drag creates the board at the drawn bounds"))return 8;
    canvas->setTool("phenix.ink.pen");
    if(!canvas->action(layers,QVariantMap{{"op","page"}}))return 8;
    draw({465,235},{465,235},Qt::RightButton);
    if(!check(visible("canvasContextBubble")&&shot("qt-board-context")&&choose("Edit inside")&&
              canvas->menu(layers).value("rows_panel").toMap().value("title")=="Layers · Frame 1",
              "right-click board border enters its layers without switching tools"))return 8;
    draw({465,235},{465,235},Qt::RightButton);
    if(!check(choose("Back to page")&&canvas->menu(layers).value("rows_panel").toMap().value("title")=="Layers · Page",
              "the focused board's border offers a direct return to the page"))return 8;
    draw({465,235},{465,235},Qt::RightButton);
    if(!choose("Edit inside"))return 8;
    const auto id=rows().first().toMap().value("id").toString();
    auto key=[&](const char *prefix){return QByteArray(prefix)+id.toUtf8();};
    if(!enter()||!check(visible(key("glyph-renameIndexFrame-"))&&visible(key("glyph-duplicateIndexFrame-")),
        "frame actions render bundled vector glyphs instead of font symbols")||
       !click(key("renameIndexFrame-")))return 8;
    auto *name=findUi("indexedFrameRenameField");
    if(!name||!name->setProperty("text","Rising")||!click("saveIndexedFrameName"))return 8;
    if(!check(rows().first().toMap().value("name").toString()=="Rising"&&
              canvas->menu(layers).value("rows_panel").toMap().value("title")=="Layers · Rising",
              "renaming updates both the index and the layer scope title"))return 8;
    if(!check(click(key("duplicateIndexFrame-"))&&rows().size()==2&&
              rows().last().toMap().value("name").toString()=="Rising copy",
              "Duplicate creates a separately named drawing board"))return 8;
    if(!canvas->action("phenix.diagram.edit",QVariantMap{{"action","frame_create"},{"screen",QVariantMap{{"x",780},{"y",160}}},
        {"source","flowchart LR\n    A[Start] --> B[Next]\n"}}))return 8;
    if(!check(rows().size()==3&&shot("qt-frames-index"),
              "drawing boards and a plugin diagram share the same index"))return 8;
    auto *search=findUi("framesIndexSearch");
    if(!search||!search->setProperty("text","Rising")||!click(key("indexFrame-")))return 8;
    if(!check(visible("framesIndexPanel")&&canvas->extensionView().value("scale").isDouble(),
              "a search result reveals its frame without leaving the index"))return 8;
    if(!click("frameViewsTab"))return 8;
    auto *view=findUi("newIndexedViewName");
    if(!view||!view->setProperty("text","Review viewport")||!click("addIndexedView"))return 8;
    const auto views=canvas->savedDestinations();
    if(views.size()!=1)return 8;
    const auto vid=views.first().toMap().value("id").toString().toUtf8();
    if(!check(click("duplicateIndexFrame-"+vid)&&canvas->savedDestinations().size()==2&&shot("qt-frames-index-views"),
              "a saved view is created and duplicated as a shortcut, not a placement"))return 8;
                        // Exercise the common placement lifecycle with several real
                        // providers mounted on one page. No network media requests.
                        if(!check(invoke("framesIndexPanel","close")&&
                           canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"),"return from the index to the canvas"))return 8;
                        canvas->extensionViewChanged();
                        constexpr auto pdfType="phenix.media.pdf-frame";
                        constexpr auto mediaType="phenix.media.playback-frame";
                        constexpr auto wireType="phenix.wireframe.screen";
                        constexpr auto previewType="phenix.layers.viewport-frame";
                        const auto page=canvas->notebookPages().value("active").toString();
                        auto all=[&]{return canvas->indexPlacements({board,diagram,pdfType,mediaType,wireType,previewType});};
                        const auto pdfPath=dir.filePath("Two pages.pdf");
                        {
                            QPdfWriter pdf(pdfPath);
                            pdf.setResolution(72);
                            QPainter paint(&pdf);
                            if(!paint.isActive())return 8;
                            paint.drawText(QPoint(90,120),"First page");
                            if(!pdf.newPage())return 8;
                            paint.drawText(QPoint(90,120),"Second page");
                        }
                        if(!canvas->action(layers,QVariantMap{{"op","page"}}))return 8;
                        // Seed real persisted resources without opening native
                        // file dialogs; the interactive viewers below are genuine.
                        const auto pdf=canvas_detail::object(canvas_pdf_frame_create(pdfPath.toUtf8().constData(),
                            R"({"rect":[155,485,210,231],"page_count":2,"page":0})"));
                        if(!check(pdf.value("ok").toBool(),"seed a two-page PDF frame")){qWarning()<<pdf;return 8;}
                        const auto web=canvas_detail::object(canvas_media_frame_create("",
                            R"({"kind":"web_image","url":"https://example.invalid/review.gif","rect":[625,485,235,185]})"));
                        if(!check(web.value("ok").toBool(),"seed an unloaded web-image frame")){qWarning()<<web;return 8;}
                        const auto youtube=canvas_detail::object(canvas_media_frame_create("",
                            R"({"kind":"youtube","video_id":"dQw4w9WgXcQ","rect":[895,465,300,230]})"));
                        if(!check(youtube.value("ok").toBool(),"add an unloaded YouTube frame")){qWarning()<<youtube;return 8;}
                        canvas->extensionDocumentChanged();
                        if(!check(canvas->action("phenix.wireframe.edit",QVariantMap{{"action","demo"},{"at",QVariantList{95.,115.}}}),
                                  "add a wireframe to the same notebook")){qWarning()<<canvas->error();return 8;}
                        if(!check(canvas->action(layers,QVariantMap{{"op","add_viewport"},{"name","Board view"},
                            {"screen",QVariantMap{{"x",690.},{"y",718.}}},{"width",220},
                            {"target",QVariantMap{{"page_id",page},{"center",QVariantList{560.,240.}},
                                {"size",QVariantList{245.,180.}},{"rotation",0.}}}}),
                            "add a live viewport to the mixed page")){qWarning()<<canvas->error();return 8;}
                        settle();
                        if(!check(all().size()==8&&visible("mermaidFrameDiagramTab")&&visible("pdf-frame-next"),
                            "eight mixed placements coexist with active native PDF and Mermaid controls"))return 8;
                        if(!click("pdf-frame-next"))return 8;
                        const auto currentPdf=[&]{return canvas->frameRows(pdfType).first().toMap().value("payload").toMap().value("page").toInt();};
                        if(!check(currentPdf()==1,"PDF page turn changes only its own placement"))return 8;
                        const auto pdfRow=canvas->frameRows(pdfType).first().toMap();
                        auto renamed=canvas->managePlacement(pdfRow.value("context").toString(),
                            pdfRow.value("id").toString(),"rename","Mixed PDF");
                        if(!check(renamed.value("ok").toBool()&&all().size()==8&&currentPdf()==1,
                            "shared management preserves the PDF page and neighbouring placements"))return 8;
                        canvas->undo();settle();
                        if(!check(all().size()==8&&currentPdf()==1&&shot("qt-mixed-frames"),
                            "undo of rename leaves neighbouring providers intact"))return 8;
                        if(!canvas->save()||!canvas->open(fixture))return 8;
                        settle();
                        if(!check(all().size()==8&&currentPdf()==1,
                            "all eight mixed placements and the PDF page survive notebook reopen"))return 8;
    return canvas->save()?0:8;
}

// Layers inside a drawing board.
int ShellTest::frameLayers() {
    constexpr auto layers="phenix.layers.manage";
    constexpr auto frameTool="phenix.layers.frame";
    constexpr auto frameObject="phenix.layers.canvas-frame";
    constexpr auto pen="phenix.ink.pen";
    constexpr auto select="phenix.selection.select";
    const auto fixture=QUrl::fromLocalFile(dir.filePath("Phoenix frames.canvas"));
    if(!canvas->open(fixture)||!canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
    canvas->extensionViewChanged();
    auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Frame layers: %s: %s\n",label,pass?"PASS":"FAIL");return pass;
    };
    auto mouse=[&](QEvent::Type phase,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
        static ulong t=48000;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,t+=30,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
    };
    auto drag=[&](QPointF a,QPointF b){
        mouse(QEvent::MouseMove,a,Qt::NoButton,Qt::NoButton);
        mouse(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
        if(a!=b)for(int i=1;i<=8;++i)mouse(QEvent::MouseMove,a+(b-a)*i/8.,Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
        settle();
    };
    auto click=[&](const char *name){
        auto *item=qobject_cast<QQuickItem *>(findUi(name));
        if(!item||!item->isVisible())return false;
        drag(item->mapToScene({item->width()/2.,item->height()/2.}),
             item->mapToScene({item->width()/2.,item->height()/2.}));
        return true;
    };
    auto menu=[&]{return canvas->menu(layers).value("rows_panel").toMap();};
    auto title=[&]{return menu().value("title").toString();};
    auto shot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    auto tag=[&](const char *name){
        const auto rows=canvas->frameRows(frameObject);
        if(rows.isEmpty())return false;
        bool ok=false;
        const auto id=rows.last().toMap().value("id").toString().toLongLong(&ok);
        return ok&&canvas->action(layers,QVariantMap{{"op","rename_frame"},{"id",id},{"name",name}});
    };
    auto layer=[](const QString &name){return QVariantMap{{"op","add"},{"name",name}};};
    auto count=[&]{return canvas->frameRows("phenix.ink.stroke").size();};
    settle();
    canvas->setTool(frameTool);drag({470,180},{760,455});
    if(!check(title()=="Layers · Frame 1"&&tag("Rising")&&canvas->action(layers,layer("Feathers")),
              "dragging a freeform frame creates and focuses its layer stack"))return 8;
    canvas->setTool(pen);drag({510,305},{715,250});
    if(!check(count()==1,"drawing uses the focused frame's layer"))return 8;
    canvas->setTool(select);drag({800,510},{800,510});
    if(!check(title()=="Layers · Page","Select tap outside returns to the page stack"))return 8;
    canvas->setTool(frameTool);drag({840,180},{1130,455});
    if(!check(tag("Turning")&&canvas->action(layers,layer("Feathers")),
              "a second frame can reuse the same layer name"))return 8;
    canvas->setTool(pen);drag({880,310},{1080,252});
    if(!check(count()==2,"both frame strokes render together"))return 8;
    canvas->setTool(select);drag({800,510},{800,510});
    if(!click("dockTool-phenix.layers.manage")||!visible("sidebarToolSettingsHost"))return 8;
    drag({575,180},{575,180});
    const auto *panel=findUi("toolSettingsPanel");
    if(!check(title()=="Layers · Rising"&&panel&&panel->property("title").toString()==title()&&
              visible("sidebarToolSettingsHost")&&shot("qt-frame-layer-both"),
              "border tap updates the open Layers sidebar from Page to Rising"))return 8;
    const auto beforeImage=window->grabWindow();
    const QRect risingInk(500,237,226,86),turningInk(870,237,230,92);
    const auto rows=menu().value("rows").toList();
    if(rows.size()!=2||rows.first().toMap().value("label")!="Feathers")return 8;
    const auto key=rows.first().toMap().value("key").toString();
    auto command=QString("rowAction-%1-visible").arg(key).toUtf8();
    if(!click(command.constData())||count()!=1)return 8;
    const auto afterImage=window->grabWindow();
    if(!check(afterImage.copy(risingInk)!=beforeImage.copy(risingInk)&&
              afterImage.copy(turningInk)==beforeImage.copy(turningInk)&&shot("qt-frame-layer-rising-hidden"),
              "the eye button hides Rising's Feathers and leaves Turning pixel-identical"))return 8;
    if(!check(click("toolRowAction-Page")&&title()=="Layers · Page"&&shot("qt-frame-layer-page"),
              "the sidebar's Page action returns to root layers"))return 8;
    if(!canvas->save())return 8;
    return 0;
}

// Frames that show another part of the page, live.
int ShellTest::liveViewports() {
    constexpr auto type="phenix.layers.viewport-frame";
    constexpr auto layers="phenix.layers.manage";
    constexpr auto pen="phenix.ink.pen";
    const auto fixture=QUrl::fromLocalFile(dir.filePath("Viewport review.canvas"));
    if(!canvas->open(fixture)||!canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
    canvas->extensionViewChanged();
    auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Live viewports: %s: %s\n",label,pass?"PASS":"FAIL");return pass;
    };
    auto drag=[&](QPointF p,QPointF b){
        static ulong t=89000;
        auto event=[&](QPointF at,QEvent::Type phase,Qt::MouseButtons held,Qt::MouseButton trigger) {
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,t+=30,at,QPointF(window->mapToGlobal(at.toPoint())),held,trigger,phase,Qt::NoModifier);
        };
        event(p,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        event(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        if(p!=b)for(int i=1;i<=12;++i)event(p+(b-p)*i/12.,QEvent::MouseMove,Qt::LeftButton,Qt::NoButton);
        event(b,QEvent::MouseButtonRelease,Qt::NoButton,Qt::LeftButton);
        settle();
    };
    auto click=[&](const char *name){
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        if(!item||!item->isVisible())return false;
        const auto p=item->mapToScene({item->width()/2.,item->height()/2.});
        drag(p,p);return true;
    };
    auto shot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    auto rows=[&]{return canvas->frameRows(type);};
    auto camera=[](const QString &id,double x,double y,double w,double h,double angle=0.){
        return QVariantMap{{"page_id",id},{"center",QVariantList{x,y}},{"size",QVariantList{w,h}},{"rotation",angle}};
    };
    auto position=[&](const char *name,QPointF at,const QVariantMap &target,int width=300){
        return canvas->action(layers,QVariantMap{{"op","add_viewport"},{"target",target},
            {"screen",QVariantMap{{"x",at.x()},{"y",at.y()}}},{"name",name},{"width",width}});
    };
    auto await=[&](const QVariantMap &row){
        QVariantMap result;
        for(int i=0;i<200;++i){
            result=canvas->requestViewportPreview(row.value("context").toString(),row.value("id").toString(),
                row.value("payload").toMap().value("target").toMap());
            const auto state=result.value("status").toString();
            if(state=="ready"||state=="missing")return result;
            QCoreApplication::processEvents();QThread::msleep(10);
        }
        return result;
    };
    auto last=[&]{const auto list=rows();return list.isEmpty()?QVariantMap{}:list.last().toMap();};
    auto image=[](const QVariantMap &row){return row.value("frame").value<QImage>();};
    const auto first=canvas->notebookPages().value("active").toString();
#include "frame_limit_test.inc"
    const auto subject=camera(first,657,282,360,260);
    if(qEnvironmentVariableIsSet("CANVAS_TEST_FAILED_CLOSE") &&
       !canvas_export_notebook(dir.filePath("blank.canvas").toUtf8().constData()))return 8;
    settle();
    canvas->setTool(pen);
    if(!canvas->setParameter(pen,"color",QVariantList{220,30,30}))return 8;
    // Not a mockup: actual pointer strokes in the real Canvas view.
    drag({521,355},{657,213});drag({657,213},{793,355});drag({793,355},{521,355});
    drag({603,355},{603,309});drag({603,309},{710,309});drag({710,309},{710,355});
    if(!check(canvas->frameRows("phenix.ink.stroke").size()==6,"source artwork authored with real pointer input"))return 8;
#include "notebook_regression_test.inc"
    if(!canvas->saveViewportDestination("Roof study",QRectF(477,152,360,260)))return 8;
    if(!click("notebooksActionsButton")||!click("moreNotebookActionsButton")||!click("openFramesIndex"))return 8;
    auto *picker=findUi("frameTypePicker");
    if(!picker||!picker->setProperty("currentIndex",1)||!click("addIndexedFrame"))return 8;
    auto *source=findUi("viewportSourcePicker");
    if(!source||!source->setProperty("currentIndex",1))return 8;
    auto *thumb=findUi("viewportSourceThumbnail");
    for(int i=0;i<120&&thumb&&!thumb->property("hasFrame").toBool();++i){
        QCoreApplication::processEvents();QThread::msleep(10);
    }
    if(!check(thumb&&thumb->property("hasFrame").toBool()&&shot("qt-viewport-create"),
              "source selector previews the actual source before placing it")||!click("createViewportFrame"))return 8;
    if(!check(rows().size()==1&&last().value("name").toString()=="Roof study","Frames picker creates a viewport from a saved camera"))return 8;
    auto row=last();
    auto firstImage=image(await(row));
    if(!check(!firstImage.isNull(),"presenter renders the saved source camera"))return 8;
    const auto bookmark=canvas->savedDestinations().first().toMap().value("id").toString();
    if(!canvas->removeSavedDestination(bookmark))return 8;
    canvas->setTool(pen);drag({670,245},{670,295});
    auto secondImage=image(await(row));
    if(!check(!secondImage.isNull()&&firstImage!=secondImage&&
            firstImage.size()==secondImage.size(),"ink commit refreshes the frame even after deleting its bookmark"))return 8;
    canvas->undo();auto restored=image(await(row));
    if(!check(restored==firstImage,"undo invalidates the viewport and gives pixel-exact source restoration"))return 8;
    canvas->redo();if(!check(image(await(row))==secondImage,"redo updates the viewport again"))return 8;
    auto *view=findUi(("viewportFrame-"+row.value("id").toString()).toUtf8().constData());
    for(int i=0;i<80&&view&&view->property("status").toString()!="ready";++i){
        QCoreApplication::processEvents();QThread::msleep(10);
    }
    if(!check(view&&view->property("status").toString()=="ready"&&shot("qt-viewport-live"),"real Qt presenter shows the rendered image"))return 8;
    const auto matrix=row.value("transform").toList();
    const QPointF topLeft(matrix.at(4).toDouble(),matrix.at(5).toDouble());
    const QRect markRect((topLeft+QPointF(90,115)).toPoint(),QSize(140,46));
    const auto beforeMark=window->grabWindow().copy(markRect);
    drag(topLeft+QPointF(105,134),topLeft+QPointF(205,145));
    if(!check(image(await(row))==secondImage&&window->grabWindow().copy(markRect)!=beforeMark,
             "ink over a viewport paints above it and leaves the source untouched"))return 8;
    canvas->undo();if(image(await(row))!=secondImage)return 8;
    auto right=[&](QPointF at){
        static ulong t=120000;
        for(const auto phase:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease})
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,t+=30,at,QPointF(window->mapToGlobal(at.toPoint())),
                phase==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::RightButton,phase,Qt::NoModifier);
        settle();
    };
    auto choose=[&](const QString &label){
        auto find=[&](auto &&self,QQuickItem *parent)->QQuickItem*{
            if(parent->isVisible()&&parent->objectName()=="canvasContextAction"&&parent->property("text")==label)return parent;
            for(auto *child:parent->childItems())if(auto *result=self(self,child))return result;
            return nullptr;
        };
        auto *item=find(find,window->contentItem());
        if(!item)return false;
        const auto p=item->mapToScene({item->width()/2.,item->height()/2.});
        drag(p,p);return true;
    };
    if(!canvas->saveViewportDestination("Detail",QRectF(550,210,210,125)))return 8;
    const auto at=topLeft+QPointF(0,83);
    right(at);
    if(!check(shot("qt-viewport-context")&&choose("Change source…"),
              "viewport border opens its native context with Change source"))return 8;
    source=findUi("viewportSourcePicker");
    if(!source||!source->setProperty("currentIndex",2)||!click("createViewportFrame"))return 8;
    auto altered=last();
    if(!check(altered.value("id")==row.value("id")&&altered.value("transform")==row.value("transform")&&
              altered.value("name")==row.value("name")&&image(await(altered))!=secondImage,
              "Change source keeps placement identity, transform and name"))return 8;
    canvas->undo();
    if(!check(image(await(last()))==secondImage,"one undo restores the old source"))return 8;
    QPointingDevice penDevice("Frame context pen",9171,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1);
    ulong stamp=130000;
    for(const auto phase:{QEvent::TabletPress,QEvent::TabletRelease}){
        const bool down=phase==QEvent::TabletPress;
        QTabletEvent event(phase,&penDevice,at,window->mapToGlobal(at),down?.45:0.,0,0,0.,0.,0,
            Qt::NoModifier,Qt::LeftButton,down?Qt::LeftButton:Qt::NoButton);
        stamp+=down?40:720;event.setTimestamp(stamp);
        QCoreApplication::sendEvent(window,&event);
        if(down){QEventLoop loop;QTimer::singleShot(690,&loop,&QEventLoop::quit);loop.exec();}
        else settle();
    }
    if(!check(canvas->frameRows("phenix.ink.stroke").size()==7&&choose("Rename…"),
              "a held pen opens the same viewport context without making an ink dot"))return 8;
    auto *name=findUi("rowActionLineInput");
    if(!name||!name->setProperty("text","Renamed through context")||!click("rowActionApply")||
       !check(last().value("name").toString()=="Renamed through context","rename uses the shared native dialog"))return 8;
    canvas->undo();
    right(at);
    if(!choose("Delete…")||!click("rowActionApply")||
       !check(rows().isEmpty(),"delete removes just the viewport, not its source ink"))return 8;
    if(canvas->frameRows("phenix.ink.stroke").size()!=7)return 8;
    canvas->undo();if(rows().size()!=1)return 8;
    right({395,520});
    if(!check(choose("Add viewport…"),"blank-canvas context can start viewport creation"))return 8;
    auto *add=findUi("createViewportFrame");
    if(!check(add&&add->property("enabled").toBool(),"context viewport source can be confirmed"))return 8;
    if(!click("createViewportFrame"))return 8;
    const auto contextTransform=last().value("transform").toList();
    if(rows().size()!=2||std::abs(contextTransform.value(4).toDouble()-395)>=1.)
        std::fprintf(stderr,"context placement: %s\n",QJsonDocument::fromVariant(rows()).toJson(QJsonDocument::Compact).constData());
    if(!check(rows().size()==2&&std::abs(contextTransform.value(4).toDouble()-395)<1.,
              "context creation places the viewport at the gesture rather than the default corner"))return 8;
    canvas->undo();if(rows().size()!=1)return 8;
    const auto duplicate=canvas->managePlacement(row.value("context").toString(),row.value("id").toString(),"duplicate","Side by side");
    if(!check(duplicate.value("ok").toBool()&&image(await(last()))==secondImage,"duplicated viewport has independent placement and the same camera"))return 8;
    canvas->undo();
    if(!canvas->save()||!canvas->addNotebookPage({{"size","infinite"}}))return 8;
    const auto board=canvas->notebookPages().value("active").toString();
    if(board==first||!canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
    canvas->extensionViewChanged();
    if(!position("Roof detail",{535,178},subject)||!position("Rotated study",{875,178},camera(first,657,282,360,260,0.35)))return 8;
    if(!check(!image(await(last())).isNull()&&image(await(rows().first().toMap()))!=image(await(last())),
              "cross-page twins render independently, including rotated camera"))return 8;
    // Export only the cross-page frame interior: neither the source page
    // nor its frame border can provide the expected red artwork pixels.
    const auto exportRow=rows().first().toMap();
    const auto exportPayload=exportRow.value("payload").toMap();
    const auto exportTransform=exportRow.value("transform").toList();
    const QRectF exportRect(exportTransform.at(4).toDouble()+3,exportTransform.at(5).toDouble()+3,
                           exportPayload.value("width").toDouble()-6,exportPayload.value("height").toDouble()-6);
    auto exportRegion=[&](const QString &format)->QString{
        const auto output=dir.filePath("Viewport interior."+format);
        bool finished=false,ok=false;
        const auto connection=QObject::connect(canvas,&CanvasItem::pageExportFinished,canvas,[&](bool success,const QUrl &ret){
            if(ret.toLocalFile()==output){finished=true;ok=success;}
        });
        if(canvas->exportPages(QUrl::fromLocalFile(output),format,{},exportRect,false)){
            for(int i=0;i<500&&!finished;++i){QCoreApplication::processEvents();QThread::msleep(10);}
        }
        QObject::disconnect(connection);
        return ok?output:QString{};
    };
    const auto png=exportRegion("png");
    const auto jpeg=exportRegion("jpeg");
    const auto pdf=exportRegion("pdf");
    const QImage exportPixels(png);
    const auto colors=[](const QImage &im){
        if(im.isNull())return qsizetype(0);
        qsizetype ink=0;
        for(int y=0;y<im.height();y+=4)for(int x=0;x<im.width();x+=4){
            const auto c=im.pixelColor(x,y);
            if(c.alpha()>224&&c.red()>c.green()+75&&c.red()>c.blue()+75)++ink;
        }
        return ink;
    };
    const auto exportReference=image(await(exportRow));
    const auto normalized=exportPixels.scaled(exportReference.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    const auto expectedInk=colors(exportReference), exportedInk=colors(normalized);
    if(!artifacts.isEmpty()){
        QFile::remove(artifacts+"/qt-viewport-export.pdf");
        if(!exportPixels.isNull())exportPixels.save(artifacts+"/qt-viewport-export.png");
        if(!pdf.isEmpty())QFile::copy(pdf,artifacts+"/qt-viewport-export.pdf");
    }
    std::fprintf(stderr,"Viewport export: PNG %dx%d; source and export red samples %lld/%lld\n",
                 exportPixels.width(),exportPixels.height(),static_cast<long long>(expectedInk),static_cast<long long>(exportedInk));
    const QImage jpegPixels(jpeg);
    QFile exportedPdf(pdf);
    if(!check(!exportPixels.isNull()&&expectedInk>12&&exportedInk>expectedInk/2&&exportedInk<expectedInk*2,
              "native PNG region export retains cross-page viewport pixels")||
       !check(!jpegPixels.isNull()&&colors(jpegPixels.scaled(exportReference.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation))>expectedInk/2,
              "native JPEG region export retains cross-page viewport pixels")||
       !check(exportedPdf.open(QIODevice::ReadOnly)&&exportedPdf.peek(5)=="%PDF-",
              "native PDF export completes for a cross-page viewport region"))return 8;
#ifndef Q_OS_ANDROID
    QPdfDocument viewportPdf(nullptr);
    if(!check(viewportPdf.load(pdf)==QPdfDocument::Error::None&&viewportPdf.pageCount()==1&&
              colors(viewportPdf.render(0,{640,452}))>12,
              "native PDF export shows cross-page viewport pixels"))return 8;
#endif
    if(!shot("qt-viewport-side-by-side"))return 8;
    if(!position("Missing source",{525,535},camera("99999",657,282,360,260),160)||
       !check(await(last()).value("status")=="missing","missing target fails closed"))return 8;
    canvas->undo();

    // Two same-page frames point at each other's areas. Add a third that
    // sees itself, then compare the direct cached result for both root orders.
    if(!position("Loop A",{470,490},camera(board,850,590,260,230),230))return 8;
    const auto a=last();
    if(!position("Loop B",{750,490},camera(board,590,590,260,230),230))return 8;
    const auto b=last();
    auto rb=await(b),ra=await(a);
    if(!check(ra.value("cycles").toInt()>=1&&rb.value("cycles").toInt()>=1&&
        ra.value("renders").toInt()<=12&&rb.value("renders").toInt()<=12,
        "mutual recursion terminates when warmed B before A"))return 8;
    canvas->undo();if(!position("Loop B",{750,490},camera(board,590,590,260,230),230))return 8;
    auto sa=await(a),sb=await(last());
    if(!check(image(sa)==image(ra)&&image(sb)==image(rb),"cycle images are pixel-identical in the opposite render order"))return 8;
    if(!position("Self view",{1005,515},camera(board,1100,600,230,200),185)||
        !check(await(last()).value("cycles").toInt()>=1,"direct recursion stops at the frame edge"))return 8;
    settle();
    if(!shot("qt-viewport-recursion"))return 8;
    const auto rootContext=canvas->extensionContextKey();
    if(!canvas->save()||!canvas->open(fixture)||!canvas->selectNotebookPage(board))return 8;
    if(!check(canvas->extensionContextKey()!=rootContext&&rows().size()==5&&
         await(last()).value("cycles").toInt()>=1,"save and reopen preserve camera targets and cycle handling"))return 8;
    auto *openSource=findUi("openViewportSource");
    for(int i=0;i<80&&openSource&&!openSource->property("enabled").toBool();++i){
        QCoreApplication::processEvents();QThread::msleep(10);
    }
    if(!check(click("openViewportSource")&&canvas->notebookPages().value("active").toString()==first,
        "frame header button navigates to the original page"))return 8;
    if(!canvas->selectNotebookPage(board)||!canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
    canvas->extensionViewChanged();
    for(int i=0;i<16;++i){
        if(!position("Fan-out preview",{1600.+240.*(i%4),120.+150.*(i/4)},subject,125))return 8;
    }
    if(!position("Fan-out root",{1050,600},camera(board,2000,360,950,550),200))return 8;
    const auto fanout=await(last());
    if(!check(fanout.value("renders").toInt()==12&&fanout.value("limited").toInt()==5&&
              fanout.value("cycles").toInt()==0,"16 sibling previews honor total work budget without false cycles"))return 8;
    const auto repeat=await(last());
    if(!check(image(fanout)==image(repeat),"bounded warm result is pixel-identical"))return 8;
    const auto brand=qEnvironmentVariable("CANVAS_VIEWPORT_REVIEW_NOTEBOOK");
    if(!brand.isEmpty()){
        if(!canvas->open(QUrl::fromLocalFile(brand))||!canvas->addNotebookPage({{"size","infinite"}})||
            !canvas_view(R"({"scale":1,"offset":{"x":0,"y":0}})"))return 8;
        canvas->extensionViewChanged();
        const auto rose=camera("2",400,400,800,800);
        const auto detail=camera("2",436,306,330,330);
        if(!position("Turning Phoenix · full",{430,168},rose,340)||
            !position("Turning Phoenix · wing detail",{820,168},detail,340))return 8;
        for(const auto &value:rows())if(image(await(value.toMap())).isNull())return 8;
        for(int i=0;i<30;++i){QCoreApplication::processEvents();QThread::msleep(10);}
        if(!shot("qt-viewport-phoenix"))return 8;
        QElapsedTimer atlasTimer;atlasTimer.start();
        if(!position("UI Atlas · shell",{430,564},camera("5",534,515,1040,620),360))return 8;
        if(!check(!image(await(last())).isNull(),"renders a crop of the 196-screen UI atlas"))return 8;
        std::fprintf(stderr,"Live viewports: atlas request and worker elapsed %lld ms\n",
            static_cast<long long>(atlasTimer.elapsed()));
        for(int i=0;i<30;++i){QCoreApplication::processEvents();QThread::msleep(10);}
        if(!click("notebooksActionsButton")||!click("moreNotebookActionsButton")||!click("openFramesIndex")||!shot("qt-viewport-index"))return 8;
        if(!canvas->save())return 8;
    }
    return 0;
}
