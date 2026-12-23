// Pens, palettes and the ways to pick a tool.
#include "verification.h"

// The radial menu on top of busy content.
int Verification::radialContrast() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QSettings().setValue("ui/namedPalettes","[]");
    const bool dark=args.contains("--dark");
    appearance.setTestScheme(dark?Qt::ColorScheme::Dark:Qt::ColorScheme::Light);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("Layout notes.canvas"))))return 8;
    window->resize(1024,680);
    window->requestActivate();canvas->forceActiveFocus();
    const auto pause=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    pause(230);
    const auto text="phenix.text.edit";
    if(!canvas->setParameter(text,"size",24.))return 8;
    if(!canvas->setParameter(text,"color",dark?QVariantList{168,181,212}:QVariantList{45,62,90}))return 8;
    for(const auto &[point,caption]:std::vector<std::pair<QPointF,QString>>{
        {{220,135},"Field notes / layout pass"},
        {{262,227},"Keep this heading aligned with the diagram"},
        {{290,280},"Check the labels around the curve"},
        {{232,356},"Prefer one clear grouping over several boxes"},
        {{457,418},"Keep these notes readable while editing"},
        {{323,486},"Connect the sketch to the notes on the right"},
        {{535,563},"Review at real size before shipping"},
    }){
        if(!canvas->action(text,QVariantMap{{"action","paste"},
            {"screen",QVariantMap{{"x",point.x()},{"y",point.y()}}},{"text",caption}}))return 8;
    }
    canvas->activate("phenix.selection.select");pause(280);
    const QPointF at(560.,350.);
    if(!canvas->requestToolPopup(at))return 8;
    pause(300);
    auto *wheel=window->findChild<QObject*>("radialQuickSettings");
    if(!wheel||!wheel->property("visible").toBool())return 8;
    for(const auto phase:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
        const auto held=phase==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,phase==QEvent::MouseButtonPress?1100:1160,at,QPointF(window->mapToGlobal(at.toPoint())),
            held,Qt::LeftButton,phase,Qt::NoModifier);
    }
    pause(270);
    if(wheel->property("page").toInt()!=1||
       wheel->property("currentToolEntryKey").toString().isEmpty())return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+(dark?"/Phenix-Radial-Rim-Dark.png":"/Phenix-Radial-Rim-Light.png")))return 8;
    std::fprintf(stderr,"Radial contrast: opened full Tools ring via pointer; active sector rendered on text fixture.\n");
    return 0;
}

// Dock, rail and radial menu show the same tools.
int Verification::presenters() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    if(!artifacts.isEmpty())QDir().mkpath(artifacts);
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Frontend presenters: %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    auto settle=[](){QEventLoop loop;QTimer::singleShot(110,&loop,&QEventLoop::quit);loop.exec();};
    const auto install=[&](const QString &source,const QString &name){
        QFile example(":/qt/qml/Phenix/Canvas/examples/"+source);
        QFile local(scratch.filePath(name));
        if(!example.open(QIODevice::ReadOnly)||!local.open(QIODevice::WriteOnly))return QUrl{};
        const auto code=example.readAll();
        if(local.write(code)!=code.size())return QUrl{};
        local.close();
        return QUrl::fromLocalFile(local.fileName());
    };
    const auto popup=install("ToolPopup.qml","ThirdPartyPopup.qml");
    const auto sidebar=install("Sidebar.qml","ThirdPartySidebar.qml");
    QFile defaults(":/qt/qml/Phenix/Canvas/presenters.json");
    if(popup.isEmpty()||sidebar.isEmpty()||!defaults.open(QIODevice::ReadOnly))return 8;
    const auto bundled=QJsonDocument::fromJson(defaults.readAll()).array();
    const auto compose=[&](const QString &slot,const QString &capability,const QUrl &component){
        QJsonArray profile;
        for(const auto &spec:bundled)if(spec.toObject().value("slot").toString()!=slot)profile.append(spec);
        if(!component.isEmpty())profile.append(QJsonObject{
            {"id","example.canvas."+slot},{"slot",slot},{"capability",capability},
            {"component",component.toString(QUrl::FullyEncoded)}
        });
        return QJsonDocument(profile).toJson(QJsonDocument::Compact);
    };
    const auto alternate=compose("tool-popup","canvas.surface.wheel",popup);
    const auto sidebarAlternate=compose("sidebar","canvas.surface.sidebar",sidebar);
    const auto sidebarOmitted=compose("sidebar","canvas.surface.sidebar",{});
    const auto exercise=[&](int mode)->bool{
        QQmlApplicationEngine engine;
        const auto profile=(mode==0||mode==5)?std::optional<QByteArray>{}:
            std::optional<QByteArray>(mode==1?alternate:(mode==3||mode==6)?sidebarAlternate:mode==4?sidebarOmitted:QByteArray("[]"));
        if(!loadShell(engine,appearance,profile))return false;
        auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
        if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath(QString::number(mode)+".canvas"))))return false;
        const auto visible=[&](const char *name){
            if(const auto *item=window->findChild<QObject*>(name))return item->property("visible").toBool();
            return false;
        };
        const auto screenshot=[&](const QString &name){
            if(artifacts.isEmpty())return true;
            return window->grabWindow().save(artifacts+"/"+name+".png");
        };
        const QString ink="phenix.ink.pen";
        window->requestActivate();
        canvas->setTool(ink);canvas->forceActiveFocus();settle();
        static ulong time=35000;
        const auto send=[&](QEvent::Type phase,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,time+=30,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
        };
        const auto findVisual=[&](auto &&self,QQuickItem *parent,const QString &name)->QQuickItem*{
            if(parent->objectName()==name)return parent;
            for(auto *child:parent->childItems())if(auto *result=self(self,child,name))return result;
            return nullptr;
        };
        const auto hasArtwork=[&]{
            const auto scene=canvas_detail::object(canvas_scene(canvas->tool().toUtf8().constData())).value("groups").toArray();
            return std::any_of(scene.cbegin(),scene.cend(),[](const auto &group){return group.toObject().value("object").isDouble();});
        };
        const auto orderedRail=[&](const QString &prefix,const QStringList &ids){
            qreal previous=-1;
            for(const auto &id:ids){
                auto *item=findVisual(findVisual,window->contentItem(),prefix+id);
                if(!item||!item->isVisible())return false;
                const qreal y=item->mapToScene(QPointF()).y();
                if(y<=previous)return false;
                previous=y;
            }
            return true;
        };
        const QString eraser="phenix.ink.eraser",guide="phenix.geometry.construct.line",
            selection="phenix.selection.select",layersId="phenix.layers.manage";
        if(mode==0||mode==3){
            const auto prefix=mode==0?QStringLiteral("dockTool-"):QStringLiteral("exampleSidebarPin-");
            auto *guideTile=findVisual(findVisual,window->contentItem(),prefix+guide);
            if(!check(orderedRail(prefix,{ink,eraser,guide,selection,layersId})&&guideTile&&
                      guideTile->property(mode==0?"label":"text").toString()=="Geometry",
                      "both presenters consume the standard pin order and compact caption"))return false;
        }
        if(mode==5){
            const QStringList expected{selection,eraser,guide,ink};
            if(!check(orderedRail("dockTool-",expected),"pins from an older version keep their order and show their groups"))return false;
            QMetaObject::invokeMethod(window,"toggleGroupPin",Qt::DirectConnection,Q_ARG(QVariant,QVariant("phenix.geometry.tools")));
            settle();
            return check(!findVisual(findVisual,window->contentItem(),"dockTool-"+guide)&&
                orderedRail("dockTool-",{selection,eraser,ink}),"unpin removes Geometry without disturbing other pins");
        }
        if(mode==6)
            return check(!findVisual(findVisual,window->contentItem(),"exampleSidebarPin-"+guide)&&
                orderedRail("exampleSidebarPin-",{selection,eraser,ink}),"the replacement sees the same custom order and saved unpin");
        if(mode==3){
            auto *replacement=findVisual(findVisual,window->contentItem(),"exampleSidebar");
            auto *tool=findVisual(findVisual,window->contentItem(),"exampleSidebarTool-phenix.ink.fineline");
            if(!check(replacement&&tool&&tool->isVisible()&&!visible("anchoredDock")&&
                      canvas->inputExclusion()==replacement&&screenshot("frontend-replacement-sidebar"),
                      "local sidebar replaces the bundled rail and owns its input footprint"))return false;
            const auto pos=tool->mapToScene(QPointF(tool->width()/2.,tool->height()/2.));
            send(QEvent::MouseButtonPress,pos,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,pos,Qt::LeftButton,Qt::NoButton);
            if(!check(canvas->tool()=="phenix.ink.fineline","replacement sidebar activates the shared tool"))return false;
            auto *example=findVisual(findVisual,window->contentItem(),"exampleSidebar");
            if(!check(example&&example->property("usesNarrowApi").toBool(),
                      "replacement tool list sees the ordinary API without adaptive layout state"))return false;
            const auto layerCount=[&]{
                return canvas->menu("phenix.layers.manage").value("rows_panel").toMap().value("rows").toList().size();
            };
            auto *addLayer=findVisual(findVisual,window->contentItem(),"exampleSidebarAddLayer");
            if(!check(addLayer&&addLayer->isVisible(),"replacement shows contributed layer action"))return false;
            const auto layerPos=addLayer->mapToScene(QPointF(addLayer->width()/2.,addLayer->height()/2.));
            const auto before=layerCount();
            send(QEvent::MouseButtonPress,layerPos,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,layerPos,Qt::LeftButton,Qt::NoButton);
            if(!check(before>0&&layerCount()==before+1&&canvas->tool()=="phenix.ink.fineline",
                      "replacement runs a non-drawing tool action without changing the brush or requiring a panel mount"))return false;
            send(QEvent::MouseButtonPress,{480,360},Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,{620,430},Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,{700,500},Qt::LeftButton,Qt::NoButton);
            settle();
            return check(hasArtwork()&&canvas->requestToolPopup({630,420})&&visible("radialQuickSettings"),
                "drawing and the bundled wheel still work with the alternate sidebar");
        }
        if(mode==4){
            if(!check(!visible("anchoredDock")&&!visible("exampleSidebar")&&!canvas->inputExclusion(),
                      "omitting the sidebar creates no fallback rail or input exclusion"))return false;
            send(QEvent::MouseButtonPress,{25,360},Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,{37,430},Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,{46,500},Qt::LeftButton,Qt::NoButton);
            settle();
            return check(hasArtwork()&&canvas->requestToolPopup({630,420})&&visible("radialQuickSettings"),
                "the old rail footprint draws and the wheel works when the sidebar is disabled");
        }
        const auto opened=canvas->requestToolPopup({630,420});settle();
        if(mode==0){
            return check(opened&&visible("anchoredDock")&&visible("radialQuickSettings")&&!visible("exampleToolPopup")&&
                screenshot("frontend-default-wheel"),"default profile loads both bundled presenters");
        }
        if(mode==1){
            if(!check(opened&&visible("exampleToolPopup")&&!visible("radialQuickSettings")&&
                      screenshot("frontend-replacement-wheel"),"an installed local presenter replaces the bundled wheel"))return false;
            auto *set=findVisual(findVisual,window->contentItem(),"exampleHalfOpacity");
            if(!set)set=window->findChild<QQuickItem*>("exampleHalfOpacity");
            if(!check(set&&set->isVisible(),"replacement action is reachable"))return false;
            const auto pos=set->mapToScene(QPointF(set->width()/2.,set->height()/2.));
            send(QEvent::MouseButtonPress,pos,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,pos,Qt::LeftButton,Qt::NoButton);
            // The Material popup's exit animation can outlive a frame.
            for(int i=0;i<6&&(visible("exampleToolPopup")||!canvas->hasActiveFocus());++i)settle();
            const auto params=canvas->menu(ink).value("panel").toMap().value("values").toMap();
            if(!check(qAbs(params.value("opacity").toDouble()-.5)<1e-8,"replacement changes shared settings"))return false;
            if(!canvas->hasActiveFocus())qWarning()<<"Focus probe"<<window->isActive()<<canvas->isEnabled()
                <<visible("exampleToolPopup")<<window->activeFocusItem();
            return check(!visible("exampleToolPopup")&&canvas->hasActiveFocus(),"host restores drawing focus after dismissal");
        }
        if(!check(!opened&&!visible("radialQuickSettings")&&!visible("exampleToolPopup"),"empty profile has no fallback wheel"))return false;
        if(!check(canvas->setParameter(ink,"opacity",.65),"opted-in tool remains usable without the surface"))return false;
        send(QEvent::MouseButtonPress,{480,360},Qt::LeftButton,Qt::LeftButton);
        send(QEvent::MouseMove,{620,430},Qt::NoButton,Qt::LeftButton);
        send(QEvent::MouseButtonRelease,{700,500},Qt::LeftButton,Qt::NoButton);
        settle();
        const auto scene=canvas_detail::object(canvas_scene(ink.toUtf8().constData())).value("groups").toArray();
        if(!check(std::any_of(scene.cbegin(),scene.cend(),[](const auto &group){return group.toObject().value("object").isDouble();}),
                  "drawing commits through the frontend without a tool popup"))return false;
        const auto tools=canvas->tools();
        const auto layers=std::find_if(tools.begin(),tools.end(),[](const auto &tool){
            return tool.toMap().value("id")=="phenix.layers.manage";});
        return check(layers!=tools.end()&&layers->toMap().value("surfaces").toStringList()==QStringList{"canvas.surface.sidebar"}&&
                     !canvas->menu("phenix.layers.manage").contains("radial"),"sidebar-only tool has no wheel data");
    };
    if(!(exercise(0)&&exercise(1)&&exercise(2)&&exercise(3)&&exercise(4)))return 8;
    QSettings().setValue("ui/sidebarPins",R"(["phenix.selection.select","phenix.ink.eraser","phenix.geometry.construct.line","phenix.ink.pen"])");
    return exercise(5)&&exercise(6)?0:8;
}

// Holding and pressing the pen button.
int Verification::penContext() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    auto *bubble=window?window->findChild<QObject*>("canvasContextBubble"):nullptr;
    if(!canvas||!bubble||!canvas->open(QUrl::fromLocalFile(scratch.filePath("hold.canvas"))))return 8;
    window->resize(1024,720);
    window->requestActivate();canvas->forceActiveFocus();
    const auto pause=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Pen context: %s: %s\n",label,pass?"PASS":"FAIL");return pass;
    };
    QPointingDevice pen("Context test pen",916,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,3);
    quint64 stamp=1000;
    const auto tablet=[&](QEvent::Type type,QPointF p){
        const auto scene=canvas->mapToScene(p);
        const bool released=type==QEvent::TabletRelease,move=type==QEvent::TabletMove;
        QTabletEvent event(type,&pen,scene,window->mapToGlobal(scene),released?0.:.4,0,0,0.,0.,0,
            Qt::NoModifier,move?Qt::NoButton:Qt::LeftButton,released?Qt::NoButton:Qt::LeftButton);
        event.setTimestamp(stamp+=20);
        QCoreApplication::sendEvent(window,&event);
    };
    const QString guide="phenix.geometry.construct.line",select="phenix.selection.select";
    const QPointF endpoint(320,270),other(550,270),body(502,270);
    const auto capture=[&](QPointF a,QPointF b){
        return canvas->action(guide,QVariantMap{{"construction",QVariantMap{
            {"kind","capture"},{"points",QVariantList{
                QVariantMap{{"x",a.x()},{"y",a.y()}},QVariantMap{{"x",b.x()},{"y",b.y()}}}}}}});
    };
    if(!capture(endpoint,other))return 8;
    canvas->setTool(select);
    if(!canvas->setParameter(select,"scope","construction")||
       !canvas->action(select,QVariantMap{{"context","clear"}}))return 8;
    // The guide recipe also creates movable defining points. Select
    // just the line, not the group made by Select All.
    tablet(QEvent::TabletPress,body);
    tablet(QEvent::TabletRelease,body);
    if(!check(canvas_detail::object(canvas_pen_context_menu(select.toUtf8().constData(),endpoint.x(),endpoint.y())).isEmpty(),
              "fixture selects a guide with an editable endpoint"))return 8;
    int openings=0;QVariantList offered;
    QObject::connect(canvas,&CanvasItem::contextRequested,&engine,[&](const QVariantList &sections,QPointF){
        ++openings;offered=sections;});
    const auto shown=[&]{return bubble->property("visible").toBool();};
    const auto waitOpened=[&]{
        for(int i=0;i<30&&!bubble->property("opened").toBool();++i)pause(20);
        pause(20); // allow the popup's queued focus handoff
    };
    const auto scene=[&]{return canvas_detail::object(canvas_scene(select.toUtf8().constData())).value("groups").toArray();};
    const auto original=scene();
    pause(40);
    tablet(QEvent::TabletPress,body);
    pause(700);
    if(!check(openings==1&&shown()&&offered.value(0).toMap().value("tool")==select,
              "stationary selection hold opens the real context bubble"))return 8;
    tablet(QEvent::TabletMove,{504,315});
    tablet(QEvent::TabletRelease,{504,315});
    pause(40);
    if(!check(shown()&&openings==1&&scene()==original,"hold consumes the original release without editing"))return 8;
    waitOpened();
    if(!artifacts.isEmpty()&&(!QDir().mkpath(artifacts)||
       !window->grabWindow().save(artifacts+"/qt-pen-selection-context.png")))return 8;
    auto key=[&](Qt::Key code,Qt::KeyboardModifiers mods=Qt::NoModifier){
        for(const auto type:{QEvent::KeyPress,QEvent::KeyRelease}){
            QKeyEvent event(type,code,mods);
            QCoreApplication::sendEvent(window,&event);
        }
        pause(30);
    };
    auto focusedAction=[&](const QString &label){
        auto *item=window->activeFocusItem();
        if(!item||item->objectName()!="canvasContextAction"||item->height()<48.){
            std::fprintf(stderr,"Context focus is %s '%s' (height %.1f, active window %d) instead of action '%s'\n",
                         item?item->metaObject()->className():"missing",item?qPrintable(item->objectName()):"",
                         item?item->height():0.,window->isActive(),qPrintable(label));
            return false;
        }
        auto *info=QAccessible::queryAccessibleInterface(item);
        if(!info)return false;
        const auto actions=info->actionInterface()?info->actionInterface()->actionNames():QStringList{};
        const bool valid=info->role()==QAccessible::Button&&info->text(QAccessible::Name)==label&&
            info->text(QAccessible::Description)=="Selection"&&info->state().focusable&&info->state().focused&&
            actions.count(QAccessibleActionInterface::pressAction())==1;
        if(!valid)std::fprintf(stderr,"Accessible role %d name '%s' description '%s' focused %d focusable %d actions '%s'\n",
                              int(info->role()),qPrintable(info->text(QAccessible::Name)),qPrintable(info->text(QAccessible::Description)),
                              int(info->state().focused),int(info->state().focusable),qPrintable(actions.join(",")));
        return valid;
    };
    if(!check(focusedAction("Properties"),"opens on a named, full-size, screen-reader actionable first row"))return 8;
    key(Qt::Key_Backtab,Qt::ShiftModifier);
    if(!check(focusedAction("Delete"),"Shift+Tab wraps to the last action"))return 8;
    key(Qt::Key_Tab);
    if(!check(focusedAction("Properties"),"Tab wraps to the first action"))return 8;
    key(Qt::Key_Up);
    if(!check(focusedAction("Delete"),"Up wraps to the last action"))return 8;
    key(Qt::Key_Down);
    if(!check(focusedAction("Properties"),"Down wraps to the first action"))return 8;
    key(Qt::Key_Escape);
    pause(320);
    if(!check(!shown()&&canvas->hasActiveFocus(),"Escape dismisses and restores drawing focus"))return 8;
    tablet(QEvent::TabletPress,endpoint);
    pause(700);
    if(!check(openings==1&&!shown(),"hold on a movable endpoint does not open actions"))return 8;
    tablet(QEvent::TabletMove,{320,311});
    tablet(QEvent::TabletRelease,{320,311});
    pause(40);
    const bool endpointMoved=scene()!=original;
    canvas->undo();
    tablet(QEvent::TabletPress,body);
    tablet(QEvent::TabletRelease,body);
    if(!check(endpointMoved&&scene()==original,"held endpoint still drags and undoes normally"))return 8;
    tablet(QEvent::TabletPress,body);
    tablet(QEvent::TabletMove,{body.x(),body.y()+5.});
    tablet(QEvent::TabletMove,body);
    pause(700);
    tablet(QEvent::TabletRelease,body);
    if(!check(openings==1&&!shown(),"movement cancels the hold even if the pen returns to its origin"))return 8;
    canvas->setTool("phenix.ink.pen");
    const QPointF blank(710,405);
    tablet(QEvent::TabletPress,blank);
    pause(700);
    tablet(QEvent::TabletRelease,blank);
    if(!check(openings==1&&!shown(),"holding the ink tool never invokes global selection actions"))return 8;
    QKeyEvent temporaryDown(QEvent::KeyPress,Qt::Key_Q,Qt::NoModifier);
    QCoreApplication::sendEvent(window,&temporaryDown);
    tablet(QEvent::TabletPress,body);
    pause(700);
    if(!check(openings==2&&shown()&&offered.value(0).toMap().value("tool")==select&&
              canvas->tool()=="phenix.ink.pen","temporary selection owns the hold without switching the active pen"))return 8;
    tablet(QEvent::TabletRelease,body);
    QKeyEvent temporaryUp(QEvent::KeyRelease,Qt::Key_Q,Qt::NoModifier);
    QCoreApplication::sendEvent(window,&temporaryUp);
    window->resize(1024,265);waitOpened();
    key(Qt::Key_Up);
    key(Qt::Key_Up);
    const auto *compactAction=window->activeFocusItem();
    const auto compactBottom=compactAction?compactAction->mapToScene({0,compactAction->height()}).y():-1.;
    const auto bubbleBottom=bubble->property("y").toReal()+bubble->property("height").toReal();
    if(!check(focusedAction("Duplicate")&&compactBottom<=bubbleBottom-7.,
              "arrow navigation scrolls the focused action into the compact bubble"))return 8;
    const auto beforeDuplicate=scene();
    key(Qt::Key_Return);
    pause(320);
    if(!check(!shown()&&canvas->hasActiveFocus()&&scene()!=beforeDuplicate,
              "Return runs the focused action and returns focus to the canvas"))return 8;
    canvas->undo();
    window->resize(1024,720);pause(50);
    if(!canvas->showContext(body))return 8;
    waitOpened();
    key(Qt::Key_Up);
    key(Qt::Key_Up);
    auto *duplicate=window->activeFocusItem();
    if(!check(focusedAction("Duplicate"),"same action is available to screen readers"))return 8;
    const auto beforeAccessible=scene();
    QAccessible::queryAccessibleInterface(duplicate)->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    pause(320);
    if(!check(!shown()&&canvas->hasActiveFocus()&&scene()!=beforeAccessible,
              "native accessibility press invokes the same action"))return 8;
    canvas->undo();
    canvas->setTool(select);
    canvas->forceActiveFocus();
    tablet(QEvent::TabletPress,body);
    tablet(QEvent::TabletRelease,body);
    const int beforeKey=openings;
    key(Qt::Key_F10,Qt::ShiftModifier);
    waitOpened();
    if(!check(openings==beforeKey+1&&shown()&&offered.value(0).toMap().value("tool")==select&&
              focusedAction("Properties"),
              "Shift+F10 opens and focuses the explicit selection menu without a pointer hit"))return 8;
    if(!QMetaObject::invokeMethod(bubble,"close"))return 8;
    pause(280);
    if(!check(!shown()&&canvas->isEnabled(),"the keyboard popup is closed before the finger fixture"))return 8;
    if(!canvas->open(QUrl::fromLocalFile(scratch.filePath("mixed-touch.canvas"))))return 8;
    window->requestActivate();
    canvas->forceActiveFocus();
    canvas->setTool(select);
    const auto pointMap=[](qreal x,qreal y){return QVariantMap{{"x",x},{"y",y}};};
    const auto camera=canvas_detail::viewTransform(canvas->extensionView());
    const auto textScreen=camera.map(QPointF(550,285));
    if(!canvas->setParameter(select,"scope","artwork")||
       !canvas->setParameter(select,"selection_frame","axis")||
       !canvas->action("phenix.diagram.edit",QVariantMap{{"start",pointMap(340,260)},{"end",pointMap(480,360)}})||
       !canvas->action("phenix.text.edit",QVariantMap{{"action","paste"},{"screen",pointMap(textScreen.x(),textScreen.y())},{"text","A typed note"}})||
       !canvas->action(select,QVariantMap{{"context","all"}})||
       !canvas->action(select,QVariantMap{{"context","copy"}}))return 8;
    const auto mixedBefore=scene();
    auto *finger=new QPointingDevice("Mixed context finger",9171,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,
        QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(finger);
    const auto local=camera.map(QPointF(340,300))-QPointF(20,0);
    const auto expected=canvas_detail::object(canvas_context_menu(select.toUtf8().constData(),local.x(),local.y(),true));
    const auto hit=canvas->mapToScene(local);
    const int beforeTouch=openings;
    for(const auto state:{QEventPoint::State::Pressed,QEventPoint::State::Released}){
        QWindowSystemInterface::TouchPoint contact;
        contact.id=1;contact.state=state;
        contact.area={QPointF(window->mapToGlobal(hit.toPoint()))-QPointF(5,5),QSizeF(10,10)};
        contact.normalPosition={hit.x()/window->width(),hit.y()/window->height()};
        contact.pressure=state==QEventPoint::State::Pressed?1.:0.;
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,stamp+=740,finger,{contact});
        pause(state==QEventPoint::State::Pressed?700:130);
    }
    QVariantMap actions;
    for(const auto &section:offered){
        if(section.toMap().value("tool")!=select)continue;
        for(const auto &choice:section.toMap().value("menu").toMap().value("choices").toList()){
            const auto row=choice.toMap();
            actions[row.value("label").toString()]=row.value("input");
        }
    }
    const auto targets=actions.value("Copy").toMap().value("ids").toList();
    if(!check(openings==beforeTouch+1&&shown()&&targets.size()==2&&
              actions.value("Cut").toMap().value("ids").toList()==targets&&
              actions.value("Delete").toMap().value("ids").toList()==targets&&
              actions.contains("Paste here")&&scene()==mixedBefore,
              "finger hold at the edge offers actions for the entire mixed selection without editing it")){
        qWarning()<<"Mixed touch menu"<<local<<expected<<QJsonDocument::fromVariant(offered).toJson(QJsonDocument::Compact)
                  <<(openings-beforeTouch)<<shown()<<(scene()==mixedBefore);
        return 8;
    }
    return 0;
}

// Drawing colors that follow the palette and the paper.
int Verification::paletteDrawing() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    appearance.setTestScheme(Qt::ColorScheme::Light);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas)return 8;
    const QString pencil="phenix.ink.pencil";
    const QString marker="phenix.ink.highlighter";
    auto settle=[](){QEventLoop loop;QTimer::singleShot(180,&loop,&QEventLoop::quit);loop.exec();};
    auto rgb=[&](const QString &tool){return canvas->menu(tool).value("panel").toMap().value("values").toMap().value("color").toList();};
    auto paper=[&]{return canvas->documentPaint().value("paper_rgb").toList();};
    auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Palette drawing: %s %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    const auto open=[&](const char *name){return canvas->open(QUrl::fromLocalFile(scratch.filePath(name)));};
    const auto shot=[&](const char *name,const QColor &expected,const QColor &panel,const QColor &rail,
                        const QColor &desk=QColor()){
        settle();
        const auto frame=window->grabWindow();
        if(frame.isNull())return false;
        const auto scale=frame.devicePixelRatio();
        const auto pixel=[&](int x,int y){return frame.pixelColor(qRound(x*scale),qRound(y*scale));};
        const auto paperPixel=pixel(desk.isValid()?670:800,420);
        const auto deskPixel=pixel(995,420);
        if(!check(paperPixel==expected&&pixel(125,510)==panel&&pixel(18,510)==rail&&
                  (!desk.isValid()||deskPixel==desk),
                  "rendered paper, pasteboard, settings, and rail match the palette")){
            qWarning()<<"Sampled paper/desk/settings/rail"<<paperPixel<<deskPixel<<pixel(125,510)<<pixel(18,510);
            return false;
        }
        if(artifacts.isEmpty())return true;
        QDir().mkpath(artifacts);
        return frame.save(artifacts+"/"+name+".png");
    };
    const QVariantList lattePaper{239,241,245},lattePencil{76,79,105};
    const QVariantList mochaPaper{30,30,46},mochaPencil{205,214,244};
    const auto fixedLatte=QJsonDocument::fromJson(R"({"presets":{},"active":null,"paper":{"slot":null,"fallback":[239,241,245]}})").object().toVariantMap();
    if(!open("legacy.canvas"))return 8;
    const auto markerColor=rgb(marker);
    canvas->enablePaletteDrawingDefaults();
    settle();
    if(!check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#eff1f5")&&rgb(pencil)==lattePencil,
              "legacy paper without a fixed color follows Latte")||
       !open("new.canvas")||!check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#eff1f5")&&
              rgb(pencil)==lattePencil&&rgb(marker)==markerColor,
              "new notebook follows device paper and pencil without storing RGB; highlighter remains independent"))return 8;
    auto sketch=[&]{
        canvas->setTool(pencil);
        const QList<QPointF> points{{530,330},{555,314},{583,303},{615,300},{647,306},
            {674,320},{699,339},{725,353},{750,354},{775,344},{805,323},{835,304}};
        static ulong time=2000;
        auto pointer=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
            time+=12;
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
        };
        pointer(QEvent::MouseButtonPress,points.first(),Qt::LeftButton,Qt::LeftButton);
        for(const auto point:points)pointer(QEvent::MouseMove,point,Qt::NoButton,Qt::LeftButton);
        pointer(QEvent::MouseButtonRelease,points.last(),Qt::LeftButton,Qt::NoButton);
        settle();
    };
    const auto openSettings=[&]{
        QQmlExpression reveal(qmlContext(window),window,QStringLiteral(
            "toggleDockSettings(activeToolDescriptor,false,false); requestSidebar('full'); syncToolSettings();"));
        reveal.evaluate();
        settle();
        return !reveal.hasError() && window->property("fullSettings").toBool();
    };
    sketch();
    if(!openSettings()||
       !shot("qt-latte-drawing-defaults",QColor("#eff1f5"),QColor("#e6e9ef"),QColor("#dce0e8")))return 8;
    appearance.setTestScheme(Qt::ColorScheme::Dark);
    settle();
    if(!check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#1e1e2e")&&rgb(pencil)==mochaPencil,
              "infinite paper changes to Mocha without editing the notebook")||
       !canvas->setDocumentPaint(fixedLatte))return 8;
    settle();
    if(!check(paper()==lattePaper&&canvas->effectivePaperColor()==QColor("#eff1f5")&&rgb(pencil)==mochaPaper,
              "fixed light paper stays light and receives a contrasting pencil")||
       !canvas->addNotebookPage({{"size","iso"},{"number",4}})||
       !check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#1e1e2e")&&rgb(pencil)==mochaPencil,
              "new A4 page uses the device theme, not the other page's fixed color"))return 8;
    if(!openSettings()||
       !shot("qt-mocha-finite-paper",QColor("#1e1e2e"),QColor("#181825"),QColor("#11111b"),QColor("#11111b")))return 8;
    if(!canvas->setParameter(pencil,"color",mochaPencil)||
       !check(QSettings().value("ui/explicitBrushColors").toMap().value(pencil).toList()==mochaPencil,
           "same-value pencil choice is saved as explicit"))return 8;
    appearance.setTestScheme(Qt::ColorScheme::Light);
    settle();
    if(!check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#eff1f5")&&rgb(pencil)==mochaPencil,
              "finite paper follows Latte while the explicit pencil color remains saved")||
       !shot("qt-latte-finite-paper",QColor("#eff1f5"),QColor("#e6e9ef"),QColor("#dce0e8"),QColor("#ccd0da"))||
       !canvas->selectNotebookPage("1")||
       !check(paper()==lattePaper&&rgb(pencil)==mochaPencil,"explicit pencil survives page switch")||
       !open("new.canvas")||
       !check(paper()==lattePaper&&rgb(pencil)==mochaPencil,"paper and chosen pencil survive reopening")||
       !canvas->usePaletteForeground(pencil,"color")||
       !check(rgb(pencil)==lattePencil,"explicit pencil choice can return to the palette default"))return 8;
    QQmlExpression optIn(qmlContext(window),window,QStringLiteral(
        "(()=>{const name='Drawing colors'; if(!createPalette(name,[]))return false;"
        " const variant=Object.assign({},themeRoles,{paper:'#203336',pencil:'#f6eadb'});"
        " setPaletteTheme(name,{light:variant,dark:variant}); selectThemePalette(name);"
        " return themePaletteName===name})()"));
    if(!optIn.evaluate().toBool()||!open("custom.canvas")||
       !check(paper().isEmpty()&&canvas->effectivePaperColor()==QColor("#203336")&&rgb(pencil)==QVariantList{246,234,219},
           "custom paper and pencil roles are independent of chrome"))return 8;
    return 0;
}

// Editing palettes and using them.
int ShellTest::palettesPanel() {
    constexpr auto pen="phenix.ink.pen";
    const auto file=QUrl::fromLocalFile(dir.filePath("paint.canvas"));
    if(!canvas->open(file))return 8;
    canvas->setTool(pen);
    if(!canvas->setParameter(pen,"width",16.))return 8;
    auto field=[&](const char *name,const char *value){
        auto *item=findUi(name);return item&&item->setProperty("text",QString::fromUtf8(value));
    };
    auto openPalette=[&]{
        return invoke("notebooksActionsButton","clicked")&&invoke("moreNotebookActionsButton","clicked")&&
               invoke("documentPalettesButton","clicked")&&visible("documentPaletteEditor");
    };
    auto create=[&](const char *name){
        return field("documentPaletteName",name)&&invoke("createDocumentPalette","clicked");
    };
    auto swatch=[&](const char *key,const char *rgb,bool edit){
        if(edit){const auto name=QByteArray("editDocumentSwatch-")+key;if(!invoke(name.constData(),"clicked"))return false;}
        else if(!field("documentSwatchKey",key))return false;
        return field("documentSwatchHex",rgb)&&invoke("storeDocumentSwatch","clicked");
    };
    auto activate=[&](const char *box,int index){
        auto *item=findUi(box);
        return item&&item->setProperty("currentIndex",index)&&
            QMetaObject::invokeMethod(item,"activated",Qt::DirectConnection,Q_ARG(int,index));
    };
    auto openPaper=[&]{
        return invoke("notebooksActionsButton","clicked")&&invoke("moreNotebookActionsButton","clicked")&&
               invoke("paperSettingsButton","clicked")&&visible("paperSettings");
    };
    auto stroke=[&](int y){
        QPointF start(380,y),end(650,y);
        static ulong time=1000;
        auto event=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
            time+=32;
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
              window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
        };
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        settle();
    };
    auto pixel=[&](QPoint p,const char *rgb){
        const auto img=window->grabWindow();
        if(img.isNull())return false;
        p=QPoint(p.x()*img.width()/window->width(),p.y()*img.height()/window->height());
        const auto color=img.pixelColor(p),expected=QColor(rgb);
        if(std::abs(color.red()-expected.red())<=4&&std::abs(color.green()-expected.green())<=4&&std::abs(color.blue()-expected.blue())<=4)return true;
        std::fprintf(stderr,"Document color pixel %d,%d: expected %s got %s\n",p.x(),p.y(),rgb,qPrintable(color.name()));
        return false;
    };
    if(!openPalette()||!create("Day")||!swatch("A","#b92d2d",false)||!swatch("B","#3852ad",false)||!swatch("C","#faf0d0",false)||
       !capture("qt-document-colors-editor")||!invoke("applyDocumentPalette","clicked"))return 8;
    if(!openPaper()||!activate("paperPaintSource",4)||!invoke("applyPaperSettings","clicked"))return 8;
    if(!invoke("quick-color","clicked")||!invoke("namedBrushSwatch-A","clicked"))return 8;
    stroke(250);
    if(!invoke("quick-color","clicked")||!capture("qt-document-colors-brush-choices")||
       !invoke("preset-color-2","clicked"))return 8;
    stroke(330);
    if(!pixel({500,250},"#b92d2d")||!pixel({500,330},"#b92d2d")||!pixel({800,210},"#faf0d0")||
       !capture("qt-document-colors-day"))return 8;
    const auto beforeDraft=canvas->documentPaint();
    if(!openPalette()||!create("Discard me")||!invoke("cancelDocumentPalette","clicked")||
       canvas->documentPaint()!=beforeDraft)return 8;
    // Keep the brush bound across the Day -> Night switch.
    // The wheel must use the resolved RGB, not its saved fallback.
    if(!invoke("quick-color","clicked")||!invoke("namedBrushSwatch-A","clicked"))return 8;
    if(!invoke("quick-color","clicked")||!invoke("manageLinkedPalettesButton","clicked")||
       !visible("documentPaletteEditor")||!create("Night")||!swatch("A","#329b55",true)||!swatch("C","#24385b",true)||
       !invoke("applyDocumentPalette","clicked"))return 8;
    if(!pixel({500,250},"#329b55")||!pixel({500,330},"#b92d2d")||!pixel({800,210},"#24385b")||
       !capture("qt-document-colors-night"))return 8;
    if(!canvas->requestToolPopup({700,450}))return 8;
    settle();
    auto *wheel=findUi("radialQuickSettings");
    if(!wheel||!visible("radialQuickSettings"))return 8;
    QQmlExpression rgb(qmlContext(wheel),wheel,QStringLiteral("JSON.stringify(currentPaletteRgb)"));
    if(rgb.evaluate().toString()!="[50,155,85]"||!capture("qt-document-colors-linked-radial")||
       !invoke("radialQuickSettings","close"))return 8;
    canvas->undo();settle();
    const bool undoInk=pixel({500,250},"#b92d2d"),undoPaper=pixel({800,210},"#faf0d0");
    if(!undoInk||!undoPaper){
        QImage probe(window->size(),QImage::Format_ARGB32_Premultiplied);probe.fill(canvas->fillColor());
        {QPainter painter(&probe);canvas->paint(&painter);}
        std::fprintf(stderr,"Palette undo painter ink=%s paper=%s snapshot: %s\n",
            qPrintable(probe.pixelColor(500,250).name()),qPrintable(probe.pixelColor(800,210).name()),
            canvas_detail::payload(canvas->documentPaint()).constData());return 8;
    }
    canvas->redo();settle();
    if(!openPaper()||!activate("paperPaintSource",1)||!field("paperColor","#ffffff")||
       !invoke("applyPaperSettings","clicked")||!pixel({800,210},"#ffffff"))return 8;
    if(!canvas->save()||!canvas->open(file))return 8;
    settle();
    if(!pixel({500,250},"#329b55")||!pixel({500,330},"#b92d2d")||!pixel({800,210},"#ffffff"))return 8;
    if(!capture("qt-document-colors-fixed-paper-reopened"))return 8;
    std::fprintf(stderr,"Document palette and paper UI replay: PASS\n");return 0;
}
