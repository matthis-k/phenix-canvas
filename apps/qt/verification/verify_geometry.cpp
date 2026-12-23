// Shapes, curves and constructions.
#include "verification.h"
#include "construction_variant_verification.h"

// A fitted curve: split, reduce and pull single spans.
int Verification::curveChain() {
    QTemporaryDir scratch;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QQmlApplicationEngine engine;
    if(!scratch.isValid()||!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("Curve fit.canvas"))))return 8;
    window->resize(1024,680);
    window->requestActivate();canvas->forceActiveFocus();
    const auto pause=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    const QString pen="phenix.ink.pen",select="phenix.selection.select",fit="phenix.paths.fit-bezier";
    canvas->setTool(pen);
    pause(280);
    auto event=[&](QEvent::Type phase,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
        static ulong time=2000;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=32,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
    };
    const auto at=[](int i){ return QPointF(335.+i*8.,335.+80*qSin(i*.13)); };
    event(QEvent::MouseButtonPress,at(0),Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=35;++i){event(QEvent::MouseMove,at(i),Qt::NoButton,Qt::LeftButton);pause(8);}
    event(QEvent::MouseButtonRelease,at(35),Qt::LeftButton,Qt::NoButton);
    pause(200);
    canvas->setTool(select);
    if(!canvas->action(select,QVariantMap{{"context","all"}}))return 8;
    const auto menu=canvas->menu(fit);
    QVariantMap payload;
    for(const auto &v:menu.value("choices").toList()){
        const auto row=v.toMap(), input=row.value("input").toMap();
        if(input.value("spans").toInt()==4){payload=input;break;}
    }
    if(payload.isEmpty()||!canvas->action(fit,payload))return 8;
    pause(250);
    auto strokes=[&]{
        const auto scene=canvas_detail::object(canvas_scene(select.toUtf8().constData()));
        int cubics=0;
        for(const auto value:scene.value("groups").toArray()){
            const auto group=value.toObject();
            if(group.value("object").toVariant().toULongLong()!=payload.value("object").toULongLong())continue;
            for(const auto path:group.value("paths").toArray()){
                for(const auto command:path.toObject().value("commands").toArray())
                    if(command.toArray().first().toString()=="C")++cubics;
            }
        }
        return cubics;
    };
    const auto count=strokes();
    if(count!=4){qWarning()<<"Expected four cubic spans, got"<<count;return 8;}
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/Phenix-Canvas-Bezier-Chain.png"))return 8;
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Bézier app %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    const QString chain="phenix.paths.bezier-chain";
    const auto row=[&]() -> QVariantMap {
        const auto objects=canvas->frameRows(chain);
        if(objects.size()!=1)return {};
        const auto result=objects.first().toMap();
        return result.value("id").toULongLong()==payload.value("object").toULongLong()?result:QVariantMap{};
    };
    const auto curve=[&]{return row().value("payload").toMap();};
    const auto spans=[&]{return curve().value("spans").toList();};
    const auto point=[](const QVariant &p){const auto v=p.toMap();return QPointF(v.value("x").toDouble(),v.value("y").toDouble());};
    const auto screen=[&](QPointF p){
        const auto object=QJsonArray::fromVariantList(row().value("transform").toList());
        const auto world=canvas_detail::decodeTransform(object).map(p);
        return canvas->mapToScene(canvas_detail::viewTransform(canvas->extensionView()).map(world));
    };
    const auto onFirst=[&](qreal t){
        const auto geometry=curve();
        const auto spans=geometry.value("spans").toList();
        if(spans.isEmpty())return QPointF();
        const auto first=spans.first().toMap();
        const auto start=point(geometry.value("start"));
        const auto end=point(first.value("end"));
        const auto out=point(first.value("out"));
        const auto in=point(first.value("incoming"));
        const qreal u=1.-t;
        return start*(u*u*u)+out*(3.*u*u*t)+in*(3.*u*t*t)+end*(t*t*t);
    };
    auto *finger=new QPointingDevice("Bézier test finger",9172,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,
        QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(finger);
    const auto hold=[&](QPointF p){
        static ulong time=20000;
        for(const auto state:{QEventPoint::State::Pressed,QEventPoint::State::Released}){
            QWindowSystemInterface::TouchPoint contact;
            contact.id=1;contact.state=state;
            contact.area={QPointF(window->mapToGlobal(p.toPoint()))-QPointF(5,5),QSizeF(10,10)};
            contact.normalPosition={p.x()/window->width(),p.y()/window->height()};
            contact.pressure=state==QEventPoint::State::Pressed?1.:0.;
            QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,time+=740,finger,{contact});
            pause(state==QEventPoint::State::Pressed?700:160);
        }
    };
    const auto findAction=[&](auto &&self,QQuickItem *item,const QString &label)->QQuickItem*{
        if(!item->isVisible())return nullptr;
        if(item->objectName()=="canvasContextAction"&&item->property("text").toString()==label)return item;
        for(auto *child:item->childItems())if(auto *result=self(self,child,label))return result;
        return nullptr;
    };
    const auto clickAction=[&](const QString &label){
        auto *item=findAction(findAction,window->contentItem(),label);
        if(!item)return false;
        item->forceActiveFocus();
        pause(100); // Its focus handler scrolls it into view.
        const auto at=item->mapToScene({item->width()/2.,item->height()/2.});
        event(QEvent::MouseButtonPress,at,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,at,Qt::LeftButton,Qt::NoButton);
        pause(240);
        return true;
    };
    if(!check(spans().size()==4,"fit creates four spans on the original object"))return 8;
    const auto before=curve();
    const auto firstBefore=spans().at(1);
    const auto atCurve=screen(onFirst(.36));
    hold(atCurve);
    if(!check(clickAction("Insert editable knot")&&spans().size()==5&&spans().at(2)==firstBefore,
              "touch hold offers N+ and exact split leaves other spans unchanged"))return 8;
    hold(atCurve);
    if(!check(clickAction("Reduce by one span")&&spans().size()==4&&spans().at(1)==firstBefore,
              "touch hold offers N− and removes only the exact split"))return 8;
    const auto beforePull=curve();
    const auto pullAt=screen(onFirst(.42));
    hold(pullAt);
    if(!check(clickAction("Pull curve here")&&curve()==beforePull,"arming the local pull does not write geometry"))return 8;
    const auto target=pullAt+QPointF(13,31);
    event(QEvent::MouseButtonPress,pullAt,Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=5;++i){
        event(QEvent::MouseMove,pullAt+(target-pullAt)*(i/5.),Qt::NoButton,Qt::LeftButton);
        pause(28);
    }
    if(!check(curve()==beforePull,"live grip movement keeps the document unchanged until release"))return 8;
    event(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
    pause(270);
    if(!check(curve()!=beforePull&&curve().value("start")==beforePull.value("start")&&spans().at(1)==firstBefore,
              "native mouse drag edits only the chosen span"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/Phenix-Canvas-Bezier-Pulled.png"))return 8;
    canvas->undo();pause(220);
    if(!check(curve()==beforePull&&curve().value("start")==before.value("start"),
              "application undo returns to the preceding exact curve"))return 8;
    return 0;
}

// Every method of every construction.
int Verification::constructionVariants() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QSettings().setValue("ui/namedPalettes","[]");
    if(!artifacts.isEmpty())QDir().mkpath(artifacts);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("variants.canvas"))))return 8;
    return constructionVariantsTest(window,canvas,artifacts)?0:8;
}

// Adjusting a new shape before it is accepted.
int Verification::acceptShape() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas)return 8;
    auto settle=[](){QEventLoop loop;QTimer::singleShot(40,&loop,&QEventLoop::quit);loop.exec();};
    auto check=[](bool pass,const QString &label){
        std::fprintf(stderr,"Shape Tab: %s %s\n",qPrintable(label),pass?"PASS":"FAIL");
        return pass;
    };
    auto tab=[&]{
        static ulong time=20000;
        for(const auto type:{QEvent::KeyPress,QEvent::KeyRelease}){
            QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,time+=20,type,Qt::Key_Tab,Qt::NoModifier);
        }
        settle();
    };
    auto accepts=[&]{const auto input=canvas->interaction().value("accept_adjustment");return input.isValid()&&!input.isNull();};
    auto pending=[&]{return canvas->interaction().value("pending").toBool();};
    int serial=0;
    auto start=[&](const QString &tool){
        if(!canvas->open(QUrl::fromLocalFile(scratch.filePath(QString::number(++serial)+".canvas"))))return false;
        canvas->setTool(tool);canvas->forceActiveFocus();
        return canvas->tool()==tool&&canvas->hasActiveFocus();
    };
    auto capture=[&](const QString &tool,std::initializer_list<QPointF> points){
        QVariantList coords;
        for(const auto point:points)coords.push_back(QVariantMap{{"x",point.x()},{"y",point.y()}});
        return canvas->action(tool,QVariantMap{{"construction",QVariantMap{{"kind","capture"},{"points",coords}}}});
    };
    auto acceptsNow=[&](const QString &label){
        if(!check(accepts(),label+" offers an actionable adjustment"))return false;
        tab();
        return check(!accepts()&&!pending()&&canvas->hasActiveFocus(),label+" Tab accepts without leaving canvas focus");
    };

    // This fixture sends the physical drawing and Tab events through
    // the actual Qt window. The matrix below also exercises each
    // provider's completed capture independent of pointer style.
    const QString line="phenix.geometry.line-tool";
    if(!start(line))return 8;
    const QPointF a(300,220),b(390,260);
    static ulong t=12000;
    auto mouse=[&](QEvent::Type phase,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,t+=20,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
    };
    mouse(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
    if(!acceptsNow("Quick line after pointer draw"))return 8;

    auto stroke=[&](QPointF from,QPointF to){
        mouse(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);
        settle();
    };
    for(const auto &tool:{line,QString("phenix.geometry.construct.line")}){
        canvas->setQuickDraw(false);
        if(!start(tool))return 8;
        stroke(a,b);
        if(!check(accepts(),tool+" selects for adjustment with Quick draw off"))return 8;
        const QPointF outside(420,340);
        stroke(outside,outside);
        if(!check(!accepts()&&!pending(),tool+" outside tap dismisses without starting a draft"))return 8;
        stroke(outside,{480,385});
        if(!check(accepts()&&canvas_undo()&&canvas_undo()&&!canvas_undo(),tool+" outside tap creates no undo entry"))return 8;

        canvas->setQuickDraw(true);
        if(!check(start(tool)&&canvas->quickDraw()&&QSettings().value("input/quickDraw").toBool(),
                 tool+" shares the persisted preference"))return 8;
        stroke(a,b);
        if(!check(!accepts()&&!pending(),tool+" commits without selecting in Quick draw"))return 8;
        stroke(b,{465,305});
        if(!check(!accepts()&&!pending()&&canvas_undo()&&canvas_undo()&&!canvas_undo(),
                 tool+" next stroke from the previous endpoint creates separate geometry"))return 8;
    }
    canvas->setQuickDraw(false);

    for(const auto *id:{"phenix.geometry.line-tool","phenix.geometry.circle-tool","phenix.geometry.rectangle-tool",
        "phenix.geometry.ellipse-tool","phenix.geometry.oval-tool","phenix.geometry.construct.line",
        "phenix.geometry.construct.circle","phenix.geometry.construct.rectangle","phenix.geometry.construct.ellipse",
        "phenix.geometry.construct.oval","phenix.geometry.construct.infinite-line","phenix.geometry.construct.ray"}){
        const auto tool=QString::fromUtf8(id);
        if(!check(start(tool)&&capture(tool,{{60,60},{143,109}}),tool+" captures")||!acceptsNow(tool))return 8;
    }
    for(const auto *id:{"phenix.paths.cubic-tool","phenix.paths.construct.cubic"}){
        const auto tool=QString::fromUtf8(id);
        if(!check(start(tool)&&canvas->setParameter(tool,"cubic_method","control-points")&&
                  capture(tool,{{60,60},{90,28},{122,124},{156,81}}),tool+" captures")||!acceptsNow(tool))return 8;
    }

    const auto statusItem=window->findChild<QObject*>("interactionStatusText");
    const auto visibleHint=[&](const QString &fragment){
        return statusItem&&statusItem->property("visible").toBool()&&
            statusItem->property("text").toString().contains(fragment);
    };
    const auto snapshot=[&](const QString &name){
        settle();
        if(artifacts.isEmpty())return true;
        const auto frame=window->grabWindow();
        return !frame.isNull()&&QDir().mkpath(artifacts)&&frame.save(artifacts+"/"+name+".png");
    };
    const QString point="phenix.geometry.construct.point",angle="phenix.geometry.construct.angle";
    if(!start(point))return 8;
    settle();
    mouse(QEvent::MouseMove,a,Qt::NoButton,Qt::NoButton);
    if(!check(visibleHint("Tap to place a point"),"Point first step is visible before a capture")||
       !snapshot("qt-construction-point-first-step"))return 8;
    stroke(a,a);
    if(!check(visibleHint("tap away to finish"),"Point tap enters an explicit adjustment stage"))return 8;
    const auto initialPalette=canvas->paletteDrawingDefaults();
    auto testPointPaper=[&](const QString &paper,const QColor &expected,const QString &frameName){
        auto palette=initialPalette;
        palette["paper"]=paper;
        canvas->setPaletteDrawingDefaults(palette);
        settle();
        const auto frame=window->grabWindow();
        if(frame.isNull())return false;
        const auto scale=frame.devicePixelRatio();
        const auto color=frame.pixelColor(QPoint(qRound(scale*a.x()),qRound(scale*a.y())));
        return canvas->effectivePaperColor()==QColor(paper)&&
            std::abs(color.red()-expected.red())<=5&&std::abs(color.green()-expected.green())<=5&&
            std::abs(color.blue()-expected.blue())<=5&&snapshot(frameName);
    };
    if(!check(testPointPaper("#162238",QColor(163,203,255),"qt-construction-point-device-dark"),
              "device dark paper changes the on-canvas point accent")||
       !check(testPointPaper("#f8fbff",QColor(28,73,165),"qt-construction-point-device-light"),
              "device light paper changes the on-canvas point accent"))return 8;
    canvas->setPaletteDrawingDefaults(initialPalette);
    if(!snapshot("qt-construction-point-adjusting")||!acceptsNow("Construction Point")||!start(point))return 8;
    const QString guide="phenix.geometry.construct.line";
    const auto addGuide=[&](QPointF from,QPointF to){
        return canvas->action(guide,QVariantMap{{"start",QVariantMap{{"x",from.x()},{"y",from.y()}}},
                                                 {"end",QVariantMap{{"x",to.x()},{"y",to.y()}}}});
    };
    if(!addGuide({250,220},{415,220})||!addGuide({300,170},{300,300}))return 8;
    stroke(a,a);
    auto *detach=qobject_cast<QQuickItem*>(window->findChild<QObject*>("interactionStatusSecondary"));
    if(!check(detach&&detach->isVisible()&&detach->property("text")=="Detach"&&
              detach->width()>=detach->property("implicitContentWidth").toDouble()+
                  detach->property("leftPadding").toDouble()+detach->property("rightPadding").toDouble()&&
              visibleHint("Follows both guides"),"crossing exposes a visible Detach action")||
       !snapshot("qt-construction-crossing-attached"))return 8;
    const auto button=detach->mapToScene({detach->width()/2,detach->height()/2});
    stroke(button,button);
    if(!check(!detach->isVisible()&&visibleHint("Drag the point")&&accepts(),
              "Detach leaves the point selected and independently draggable")||
       !snapshot("qt-construction-crossing-detached")||!start(angle)||
       !capture(angle,{{80,120},{156,120}})||!check(pending()&&!accepts(),"incomplete Angle stays a draft"))return 8;
    tab();
    if(!check(pending()&&!accepts(),"Tab does not commit incomplete geometry"))return 8;
    canvas->forceActiveFocus();
    if(!capture(angle,{{80,120},{156,120},{130,72}})||!acceptsNow("Construction Angle"))return 8;
    if(!start(angle)||!addGuide({250,220},{415,220}))return 8;
    stroke(a,a);
    if(!check(pending()&&visibleHint("Guide sets first arm")&&detach->isVisible()&&
              detach->property("text")=="Position only",
              "Angle tap borrows the guide and exposes Position only")||
       !snapshot("qt-angle-borrow-guide"))return 8;
    mouse(QEvent::MouseMove,{360,160},Qt::NoButton,Qt::NoButton);
    if(!snapshot("qt-angle-borrow-preview"))return 8;
    stroke({360,160},{360,160});
    if(!check(accepts()&&!detach->isVisible(),"Angle tap commits the second arm")||
       !snapshot("qt-angle-borrow-committed"))return 8;

    if(!start(angle)||!addGuide({250,220},{415,220}))return 8;
    stroke(a,{390,280});
    if(!check(pending()&&!detach->isVisible(),"Angle drag from the same guide draws an independent arm"))return 8;
    stroke({380,170},{380,170});
    if(!acceptsNow("Independent Angle"))return 8;
    const QString rectangle="phenix.geometry.construct.rectangle";
    if(!start(rectangle)||!canvas->setParameter(rectangle,"free_orientation",true)||
       !addGuide({250,220},{415,220}))return 8;
    stroke(a,a);
    if(!check(pending()&&visibleHint("Segment reused"),"Rectangle tap reuses the full segment")||
       !snapshot("qt-rectangle-segment-picked"))return 8;
    const QPointF side(350,292);
    mouse(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseMove,side,Qt::NoButton,Qt::LeftButton);
    if(!snapshot("qt-rectangle-segment-drag"))return 8;
    mouse(QEvent::MouseButtonRelease,side,Qt::LeftButton,Qt::NoButton);
    settle();
    if(!check(accepts()&&!pending(),"Rectangle sideways drag commits a shape")||
       !snapshot("qt-rectangle-segment-committed"))return 8;
    if(!check(detach->isVisible()&&detach->property("text")=="Detach base",
              "Rectangle exposes one action for both base bindings"))return 8;
    const QString normalSelect="phenix.selection.select";
    if(!canvas->action(guide,QVariantMap{{"construction",QVariantMap{{"kind","select"},{"id",1}}}}))return 8;
    canvas->setTool(normalSelect);
    if(!canvas->setParameter(normalSelect,"scope","construction")||
       !canvas->setParameter(normalSelect,"alignment_distance",0.))return 8;
    const auto guidePixels=[&](int row){
        const auto frame=window->grabWindow();
        if(frame.isNull())return 0;
        const auto scale=frame.devicePixelRatio();
        int hits=0;
        for(int x=315;x<400;++x){
            for(int y=row-2;y<=row+2;++y){
                const auto p=frame.pixelColor(QPoint(qRound(x*scale),qRound(y*scale)));
                const auto background=canvas->effectivePaperColor();
                // Idle guides use a light stroke at reduced opacity,
                // antialiased across two rows at 1x.
                if(p.blue()>background.blue()+12&&p.blue()-p.red()>background.blue()-background.red()+8){++hits;break;}
            }
        }
        return hits;
    };
    settle();
    if(!snapshot("qt-rectangle-base-before-slide")||
       !check(guidePixels(292)>30,"Rectangle boundary is at the original position"))return 8;
    const QPointF baseContact(380,220), firstSlide(395,244), secondSlide(410,257);
    mouse(QEvent::MouseButtonPress,baseContact,Qt::LeftButton,Qt::LeftButton);
    for(const auto &[contact,row]:{std::pair{firstSlide,316},std::pair{secondSlide,329}}){
        mouse(QEvent::MouseMove,contact,Qt::NoButton,Qt::LeftButton);
        bool updated=false;
        for(int sample=0;sample<8&&!updated;++sample){
            settle();
            updated=guidePixels(row)>30&&guidePixels(292)<10;
        }
        if(!check(updated,"Rectangle boundary follows a base drag before release"))return 8;
    }
    if(!snapshot("qt-rectangle-base-moves-while-held"))return 8;
    mouse(QEvent::MouseButtonRelease,secondSlide,Qt::LeftButton,Qt::NoButton);
    settle();
    if(!check(guidePixels(329)>30&&guidePixels(292)<10,"Release keeps the same dependent preview position"))return 8;
    if(!canvas->setParameter(normalSelect,"scope","auto"))return 8;
    canvas->setTool(guide);
    canvas->setTool("phenix.navigation.pan");
    canvas->setTool(normalSelect);
    settle();
    if(!check(visibleHint("Construction ·"),"Normal Auto follows Guides through Pan")||
       !snapshot("qt-normal-auto-construction"))return 8;
    canvas->setTool("phenix.ink.pen");
    canvas->setTool(normalSelect);
    settle();
    if(!check(visibleHint("Artwork ·"),"Normal Auto follows the pen, not the previous guide")||
       !snapshot("qt-normal-auto-artwork"))return 8;
    if(!canvas->setParameter(normalSelect,"scope","both"))return 8;
    canvas->setTool(guide);
    canvas->setTool(normalSelect);
    settle();
    if(!check(visibleHint("Artwork and construction ·"),"Explicit Both overrides the last tool")||
       !canvas->setParameter(normalSelect,"scope","auto"))return 8;
    settle();
    if(!check(visibleHint("Construction ·"),"Auto resumes following the current context"))return 8;





    const QString circle="phenix.geometry.circle-tool";
    if(!start(circle)||!canvas->setParameter(circle,"circle_method","square_bounds")||
       !capture(circle,{{62,63},{62,63}}))return 8;
    settle();
    if(!check(pending()&&!accepts()&&visibleHint("Invalid draft"),"invalid draft is visible but cannot commit")||
       !snapshot("qt-construction-invalid-draft"))return 8;
    if(!start(circle)||!canvas->setParameter(circle,"circle_method","square_bounds")||
       !capture(circle,{{62,63},{124,130}})||!check(pending()&&accepts(),"complete square-bounds draft can commit"))return 8;
    QQuickItem field(window->contentItem());
    field.setActiveFocusOnTab(true);field.forceActiveFocus();
    if(canvas->hasActiveFocus())return 8;
    tab();
    if(!check(pending()&&accepts(),"Tab outside the canvas does not commit the draft"))return 8;
    canvas->forceActiveFocus();
    if(!acceptsNow("Square-bounds Circle"))return 8;
    return 0;
}

// Rotating and scaling with previews of the result.
int Verification::rotationSweep() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    if(qEnvironmentVariableIsSet("CANVAS_RECORD_LIGHT_THEME"))
        appearance.setTestScheme(Qt::ColorScheme::Light);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("rotation.canvas"))))return 8;
    canvas->setFingerDraw(false);
    canvas->setRotationEnabled(true);
    canvas->setSnapViewPan(false);
    canvas->setSnapViewZoom(false);
    canvas->setSnapViewRotation(true);
    window->requestActivate();canvas->forceActiveFocus();
    const auto settle=[](int ms=20){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    settle(90);
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Rotation sweep: %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    auto *device=new QPointingDevice("Rotation sweep touchscreen",3951,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,
        2,0,QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(device);
    using State=QEventPoint::State;
    const QPointF pivot{canvas->width()*.54,canvas->height()*.52};
    const auto points=[&](double angle,double ratio,QPointF center){
        const auto rad=angle*canvas_zoom::degree;
        const QPointF h(ratio*118.*std::cos(rad),ratio*118.*std::sin(rad));
        return std::array<QPointF,2>{center-h,center+h};
    };
    const auto matrix=[&]{
        const auto m=canvas->documentToItem();
        return QTransform(m[0].toDouble(),m[1].toDouble(),m[2].toDouble(),m[3].toDouble(),m[4].toDouble(),m[5].toDouble());
    };
    ulong time=9000;
    const auto recording=qEnvironmentVariable("CANVAS_RECORD_ROTATION_DIR");
    if(!recording.isEmpty()&&!QDir().mkpath(recording))return 8;
    if(!recording.isEmpty()){
        // Draw directly on the real surface for the recorded overlay replay.
        const auto ink=[&](std::initializer_list<QPointF> offsets){
            const auto send=[&](QEvent::Type phase,QPointF offset,Qt::MouseButton trigger,Qt::MouseButtons held){
                const auto at=canvas->mapToScene(pivot+offset);
                QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window,time+=20,at,QPointF(window->mapToGlobal(at.toPoint())),held,trigger,phase,Qt::NoModifier);
            };
            send(QEvent::MouseButtonPress,*offsets.begin(),Qt::LeftButton,Qt::LeftButton);
            for(const auto offset:offsets)send(QEvent::MouseMove,offset,Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,*std::prev(offsets.end()),Qt::LeftButton,Qt::NoButton);
        };
        ink({{-142,8},{-104,-74},{-66,-36},{-14,-104},{16,-72},{53,-103},{97,-40},{135,-74},{160,4}});
        ink({{-151,21},{-90,31},{-52,16},{-7,36},{41,21},{87,33},{131,16},{165,22}});
        ink({{-123,57},{-76,46},{-25,59},{20,46},{71,58},{113,43},{143,58}});
        settle();
    }

    const auto frame=[&](State state,double angle,double ratio,QPointF center,ulong delay){
        QList<QWindowSystemInterface::TouchPoint> input;
        int id=0;
        for(const auto &at:points(angle,ratio,center)){
            QWindowSystemInterface::TouchPoint contact;
            const auto scene=canvas->mapToScene(at);
            contact.id=++id;
            contact.area=QRectF(QPointF(window->mapToGlobal(QPoint(0,0)))+scene-QPointF(5,5),QSizeF(10,10));
            contact.normalPosition=QPointF(scene.x()/window->width(),scene.y()/window->height());
            contact.pressure=1.;contact.state=state;
            input.append(contact);
        }
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=delay,device,input);
        settle();
    };
    const auto cancel=[&]{
        QWindowSystemInterface::handleTouchCancelEvent(window,time+=60,device);
        QWindowSystemInterface::flushWindowSystemEvents();settle();
    };
    const auto nearAngle=[&](double degrees,double margin=.17){
        return std::abs(std::remainder(canvas->viewRotation()/canvas_zoom::degree-degrees,360.))<margin;
    };
    const auto prepare=[&](double initial){
        if(!canvas->resetViewRotation()||!canvas->resetViewZoom())return false;
        if(initial==0.)return true;
        frame(State::Pressed,0.,1.,pivot,35);
        // Set the reference angle without arming a detent.
        frame(State::Updated,initial,1.,pivot,8);
        cancel();
        return nearAngle(initial);
    };
    for(bool reverse:{false,true})for(bool fast:{false,true}){
        const auto start=reverse?295.:65., sign=reverse?-1.:1.;
        if(!check(prepare(start),"preparation keeps the requested initial angle"))return 8;
        frame(State::Pressed,0.,1.,pivot,35);
        std::vector<int> catches;
        bool held=false,freeTracks=true;
        for(int i=2;i<=230;i+=2){
            frame(State::Updated,sign*i,1.,pivot,fast?8:118);
            const auto now=canvas->viewRotationSnapLatched();
            if(now&&!held)catches.push_back((int(std::lround(canvas->viewRotation()/canvas_zoom::degree))+360)%360);
            held=now;
            if(fast&&i>8)freeTracks=freeTracks&&nearAngle(start+sign*i);
            if(!recording.isEmpty()&&!window->grabWindow().save(QString("%1/%2-%3-%4.png")
                .arg(recording,reverse?"reverse":"forward",fast?"fast":"slow")
                .arg(i/2,4,10,QChar('0'))))return 8;
        }
        const auto expected=fast?std::vector<int>{}:reverse?std::vector<int>{270,225,180,135,90}
                                                         :std::vector<int>{90,135,180,225,270};
        const bool pass=catches==expected&&!held&&freeTracks&&nearAngle(start+sign*230);
        if(!pass){
            std::fprintf(stderr,"  Capture order:");
            for(int value:catches)std::fprintf(stderr," %d",value);
            std::fprintf(stderr,"; end angle %.2f, held %d, free tracks %d\n",
                         canvas->viewRotation()/canvas_zoom::degree,held,freeTracks);
        }
        if(!check(pass,fast?(reverse?"fast reverse stays free":"fast clockwise stays free"):
               (reverse?"slow reverse catches and releases all five":"slow clockwise catches and releases all five")))return 8;
        cancel();
    }

    canvas->setSnapViewRotation(false);
    if(!prepare(0.))return 8;
    auto *axis=window->findChild<QObject*>("viewportContactAxis");
    const auto initial=matrix().inverted();
    frame(State::Pressed,0.,1.,pivot,40);
    if(!check(axis&&nearAngle(0.)&&std::abs(axis->property("angle").toDouble())<1.e-6&&
              std::abs(axis->property("orientation").toDouble())<1.e-6,
              "horizontal contact line and displayed angle agree at 0 degrees"))return 8;
    auto *landmarks=window->findChild<QObject*>("viewportZoomLandmarksCanvas");
    if(!landmarks)return 8;
    QQmlExpression opacityPolicy(qmlContext(landmarks),landmarks,QStringLiteral(
        "(() => {"
        " const r=viewportFeedback.activeRadius;"
        " const stop=above;"
        " return stop>0 && detailOpacity(stop,r+20)>detailOpacity(stop,r+110)"
        " && detailOpacity(stop,r+150)>0 && labelOpacity(stop,r+20)>0"
        " && labelOpacity(stop,r+150)===0 && labelOpacity(stop,r)===0"
        " && detailOpacity(8,r+240)>0;"
        "})()"));
    if(!check(opacityPolicy.evaluate().toBool()&&!opacityPolicy.hasError(),
              "labels fade before rings; exact overlap suppresses the label and far major rings remain visible"))return 8;
    if(!artifacts.isEmpty()){
        QDir().mkpath(artifacts);
        if(!window->grabWindow().save(artifacts+"/qt-rotation-horizontal-zero.png"))return 8;
    }
    frame(State::Updated,2.,.89,pivot,150);
    const auto first=points(0.,1.,pivot), second=points(2.,.89,pivot);
    for(std::size_t i=0;i<2;++i)
        if(!check(QLineF(matrix().map(initial.map(first[i])),second[i]).length()<.5,
                  "free pinch preserves original fingertip anchor even below the old angular dead zone"))return 8;
    cancel();

    canvas->setSnapViewRotation(true);
    canvas->setSnapViewZoom(true);
    if(!prepare(0.))return 8;
    const auto startMatrix=matrix().inverted();
    const auto midpoint=startMatrix.map(pivot);
    const QPointF moved=pivot+QPointF(16.,-11.);
    const auto midAt=[&](QPointF p){return QLineF(matrix().map(midpoint),p).length()<.5;};
    const auto nearZoom=[&](double s){return std::abs(canvas->viewScale()-s)<.003;};
    frame(State::Pressed,0.,1.,pivot,40);
    frame(State::Updated,50.,.82,pivot,9);
    frame(State::Updated,84.,.86,pivot,9);
    frame(State::Updated,88.,.88,pivot,250);
    frame(State::Updated,91.,.94,pivot,200);
    if(!check(canvas->viewRotationSnapLatched()&&nearAngle(90.)&&nearZoom(.94)&&!canvas->viewZoomSnapLatched()&&midAt(pivot),
              "zoom continues independently while the angle is held"))return 8;
    frame(State::Updated,92.,.994,pivot,450);
    frame(State::Updated,92.2,.995,moved,110);
    const bool both=canvas->viewRotationSnapLatched()&&canvas->viewZoomSnapLatched()&&nearAngle(90.)&&nearZoom(1.)&&midAt(moved);
    if(!both)std::fprintf(stderr,"  angle %.3f (held %d), zoom %.5f (held %d), midpoint error %.3f\n",
        canvas->viewRotation()/canvas_zoom::degree,canvas->viewRotationSnapLatched(),
        canvas->viewScale(),canvas->viewZoomSnapLatched(),QLineF(matrix().map(midpoint),moved).length());
    if(!check(both,"returning to the starting zoom can hold both snaps while midpoint pans"))return 8;
    frame(State::Updated,102.,.995,moved,150);
    frame(State::Updated,108.,1.005,moved,200);
    if(!check(!canvas->viewRotationSnapLatched()&&canvas->viewZoomSnapLatched()&&nearAngle(108.)&&nearZoom(1.)&&midAt(moved),
              "rotation releases and turns while zoom stays held"))return 8;
    frame(State::Updated,108.,1.08,moved,500);
    const auto end=points(108.,1.08,moved);
    if(!check(!canvas->viewRotationSnapLatched()&&!canvas->viewZoomSnapLatched()&&nearAngle(108.)&&nearZoom(1.08)&&
              QLineF(matrix().map(startMatrix.map(first[0])),end[0]).length()<.5&&
              QLineF(matrix().map(startMatrix.map(first[1])),end[1]).length()<.5,
              "after release the two original points return to the real fingertips"))return 8;
    cancel();
    return 0;
}
