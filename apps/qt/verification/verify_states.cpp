// Every state of the shell, with pictures.
#include "verification.h"
#include "construction_variant_verification.h"

// A walk through the whole shell with a picture of every state.
int ShellTest::states() {
    // Check semantic theme roles, not screenshot-dependent
    // antialiasing pixels. WCAG relative luminance.
    auto luminance=[](const QColor &c){
        auto linear=[](double v){return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
        return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF());
    };
    auto contrast=[&](const char *a,const char *b,double minimum){
        auto x=luminance(window->property(a).value<QColor>()),y=luminance(window->property(b).value<QColor>());
        const auto ratio=(std::max(x,y)+.05)/(std::min(x,y)+.05);
        std::fprintf(stderr,"Material contrast %s/%s %.2f: %s\n",a,b,ratio,ratio>=minimum?"PASS":"FAIL");
        return ratio>=minimum;
    };
    if(!contrast("uiOnSurface","uiSurface",4.5)||!contrast("uiOnSurfaceVariant","uiContainer",4.5)||
       !contrast("uiPrimary","uiSelected",4.5)||!contrast("uiFocus","uiSelected",3.)||
       !contrast("uiIndicator","uiIndicatorTrack",3.))return 8;
    canvas->setTool("phenix.ink.pen");
    settle();
    auto shellStep=[&](bool pass,const char *label){
        std::fprintf(stderr,"Shell %s: %s\n",label,pass?"PASS":"FAIL");
        if(!pass&&!artifacts.isEmpty())capture("qt-shell-first-failure");
        return pass;
    };
    if(!shellStep(capture("qt-material-shell")&&visible("mainToolRail")&&
       !visible("toolFamilyRail")&&!visible("compactSettingsPanel")&&!visible("toolSettingsPanel"),
       "collapsed start shows only the root tool rail"))return 8;
    // Send real pointer events through the QQuickWindow, not just
    // invoke QML signals. Check opening and reversal from the
    // root on the left-docked desktop/tablet layout.
    auto event=[&](QEvent::Type type,QPointF position,Qt::MouseButton button,Qt::MouseButtons buttons){
        // Use the same platform delivery path as QtTest. Raw sendEvent
            // bypasses the GUI application's pressed-button and grab state.
            static ulong timestamp=1000;
            timestamp+=type==QEvent::MouseButtonPress?500:32;
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,timestamp,position,QPointF(window->mapToGlobal(position.toPoint())),
                buttons,button,type,Qt::NoModifier);
        QCoreApplication::processEvents();
    };
    auto pointerSwipe=[&](const char *name,std::initializer_list<QPointF> offsets){
        settle();
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        if(!item||!item->isVisible())return false;
        const auto start=item->mapToScene(QPointF(item->width()/2,item->height()/2));

        event(QEvent::MouseMove,start,Qt::NoButton,Qt::NoButton);
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        QPointF end=start;
        for(const auto &offset:offsets){
            end=start+offset;
            event(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        }
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        event(QEvent::MouseMove,QPointF(window->width()/2,window->height()/2),Qt::NoButton,Qt::NoButton);
        settle();
        return true;
    };
    auto centerOf=[&](const char *name){
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        return item&&item->isVisible()?item->mapToScene(QPointF(item->width()/2,item->height()/2)):QPointF(-1,-1);
    };
    auto pointerClick=[&](const char *name){
        settle();
        const auto p=centerOf(name);
        if(p.x()<0)return false;
        event(QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
        event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        settle();
        return true;
    };
    auto pointerHold=[&](const char *name){
        const auto p=centerOf(name);
        if(p.x()<0)return false;
        event(QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
        event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        QEventLoop wait;QTimer::singleShot(1050,&wait,&QEventLoop::quit);wait.exec();
        event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        event(QEvent::MouseMove,QPointF(window->width()/2,window->height()/2),Qt::NoButton,Qt::NoButton);
        settle();
        return true;
    };
    auto closeDock=[&]{
        return !visible("toolFamilyRail")&&!visible("compactSettingsPanel")&&!visible("toolSettingsPanel")
            ?true:pointerSwipe("sidebarWidthGrip",{QPointF(-32,0),QPointF(-150,0),QPointF(-450,0)});
    };
    if(!pointerSwipe("dockTool-phenix.ink.pen",{QPointF(18,0),QPointF(42,0),QPointF(72,0)})||
       visible("toolFamilyRail")||visible("compactSettingsPanel")||
       !pointerClick("dockTool-phenix.ink.pen")||visible("toolFamilyRail")||
       !pointerHold("dockTool-phenix.ink.pen")||!visible("toolFamilyRail")||
       visible("compactSettingsPanel")||canvas->tool()!="phenix.ink.pen"||
       !capture("qt-dock-tap-family")){
        std::fprintf(stderr,"Tap navigation or swipe separation failed\n");return 8;
    }
    // Each brush publishes a distinct vector body and in-place color
    // sample. Live color writes must only affect that brush.
    const QList<QString> brushIds{"phenix.ink.pen","phenix.ink.fineline","phenix.ink.highlighter","phenix.ink.pencil"};
    const auto backdrop=window->property("uiSurface").value<QColor>();
    const QList<QVariantList> brushColors{{171,23,96},{24,113,179},
        {backdrop.red(),backdrop.green(),backdrop.blue()},{41,47,51}};
    QList<QVariant> previousColors;
    for(qsizetype i=0;i<brushIds.size();++i){
        previousColors.push_back(canvas->menu(brushIds[i]).value("panel").toMap().value("values").toMap().value("color"));
        if(!canvas->setParameter(brushIds[i],"color",brushColors[i]))return 8;
    }
    settle();
    QSet<QString> bodies,samples;
    auto checkBrushGlyph=[&](const QString &name,const QVariantList &rgb){
        auto *glyph=qobject_cast<QQuickItem*>(findUi(qPrintable(name)));
        const QColor color(rgb[0].toInt(),rgb[1].toInt(),rgb[2].toInt());
        const int dockSize=name.startsWith("glyph-familyTool-")?30:name.startsWith("glyph-dockTool-")?24:0;
        if(!glyph||!glyph->isVisible()||!glyph->property("colorSampleVisible").toBool()||
           (dockSize&&glyph->width()!=dockSize)||glyph->property("sampleColorHex").toString()!=color.name()||
           glyph->property("sampleInk").value<QColor>()!=color){
            std::fprintf(stderr,"Brush glyph %s did not retain its selected color\n",qPrintable(name));
            return false;
        }
        // The chosen color reaches the screen, even when it is the backdrop's.
        const auto shot=window->grabWindow();
        const auto area=QTransform::fromScale(shot.devicePixelRatio(),shot.devicePixelRatio())
            .mapRect(glyph->mapRectToScene(glyph->boundingRect())).toAlignedRect()&shot.rect();
        bool painted=false;
        for(int y=area.top();!painted&&y<=area.bottom();++y)for(int x=area.left();!painted&&x<=area.right();++x)
{
                // A thin accent may only have blended pixels.
                const auto pixel=shot.pixelColor(x,y);
                painted=std::abs(pixel.red()-color.red())<24&&std::abs(pixel.green()-color.green())<24&&
                    std::abs(pixel.blue()-color.blue())<24;
            }
        if(!painted){
            std::fprintf(stderr,"Brush glyph %s does not show %s\n",qPrintable(name),qPrintable(color.name()));
            return false;
        }
        bodies.insert(glyph->property("svg").toString());samples.insert(glyph->property("colorSample").toString());
        for(auto *child:glyph->parentItem()->childItems()){
            if(child->objectName()=="toolColorIndicator"&&child->isVisible()){
                std::fprintf(stderr,"Brush glyph %s unexpectedly kept an independent color badge\n",qPrintable(name));
                return false;
            }
        }
        return true;
    };
    for(qsizetype i=0;i<brushIds.size();++i){
        if(!checkBrushGlyph("glyph-familyTool-"+brushIds[i],brushColors[i]))return 8;
    }
    if(bodies.size()!=4||samples.size()!=4||
       !checkBrushGlyph("glyph-dockTool-phenix.ink.pen",brushColors[0])||!capture("qt-colored-brush-glyphs")){
        std::fprintf(stderr,"Distinct brush glyphs or their live color missing\n");return 8;
    }
    for(qsizetype i=0;i<brushIds.size();++i)
        if(!canvas->setParameter(brushIds[i],"color",previousColors[i]))return 8;
    settle();
    auto *graphiteLabel=qobject_cast<QQuickItem*>(findUi("variantLabel-familyTool-phenix.ink.pencil"));
    auto *family=qobject_cast<QQuickItem*>(findUi("toolFamilyRail"));
    auto *graphiteTile=qobject_cast<QQuickItem*>(findUi("familyTool-phenix.ink.pencil"));
    if(centerOf("familyTool-phenix.ink.pencil").x()<0||!graphiteLabel||!graphiteLabel->isVisible()||
       graphiteLabel->property("truncated").toBool()||!family||family->width()!=68.||
       !graphiteTile||graphiteTile->width()!=64.||graphiteTile->height()!=76.||
       graphiteLabel->mapToItem(graphiteTile,QPointF()).y()<46.||
       graphiteLabel->mapToItem(graphiteTile,QPointF(0,graphiteLabel->height())).y()>graphiteTile->height()){
        std::fprintf(stderr,"Stacked variant tile label geometry invalid\n");return 8;
    }
    if(!pointerHold("familyTool-phenix.ink.pencil")||canvas->tool()!="phenix.ink.pencil"||
       !visible("toolFamilyRail")||!visible("compactSettingsPanel")||!capture("qt-dock-graphite-quick")||
       !pointerClick("familyTool-phenix.ink.highlighter")||canvas->tool()!="phenix.ink.highlighter"||
       !visible("toolFamilyRail")||!visible("compactSettingsPanel")||!capture("qt-dock-highlighter-quick"))return 8;
    if(visible("interactionProfileButton")||!visible("dockTool-phenix.geometry.construct.point")||
       !pointerClick("dockTool-phenix.geometry.construct.point")||canvas->tool()!="phenix.geometry.construct.point"||
       !visible("familyTool-phenix.geometry.construct.line")||visible("compactSettingsPanel")||
       !pointerClick("familyTool-phenix.geometry.construct.line")||
       canvas->tool()!="phenix.geometry.construct.line"||!capture("qt-dock-construction-family")||
       !pointerClick("dockTool-phenix.ink.pen")||canvas->tool()!="phenix.ink.highlighter"||
       !pointerHold("familyTool-phenix.ink.pen")||
       canvas->tool()!="phenix.ink.pen"||!visible("compactSettingsPanel"))return 8;
    if(!pointerClick("familyTool-phenix.ink.pen")||visible("compactSettingsPanel")||
       !visible("toolFamilyRail")||!pointerHold("familyTool-phenix.ink.pen")||
       !visible("compactSettingsPanel")||!capture("qt-dock-pointer-hold"))return 8;
    // A width gesture must never commit a canvas stroke.
    auto committedGroups=[&]()->std::optional<QJsonArray>{
        const QByteArray id=canvas->tool().toUtf8();
        std::unique_ptr<char,decltype(&canvas_free_string)> raw(canvas_scene(id.constData()),canvas_free_string);
        if(!raw)return std::nullopt;
        const auto scene=QJsonDocument::fromJson(QByteArray(raw.get())).object();
        if(!scene.value("groups").isArray())return std::nullopt;
        QJsonArray groups;
        for(const auto &value:scene.value("groups").toArray()){
            const auto group=value.toObject();
            if(!group.value("object").isNull()&&!group.value("object").isUndefined())groups.append(group);
        }
        return groups;
    };
    const auto beforeDisclosure=committedGroups();
    if(!beforeDisclosure)return 8;
    auto unchangedDisclosure=[&]{
        if(committedGroups()==beforeDisclosure)return true;
        std::fprintf(stderr,"Settings disclosure changed committed canvas content\n");return false;
    };
    for(bool right:{false,true}){
        if(right){if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;settle();}
        const double direction=right?-1.:1.;
        if(!pointerSwipe("sidebarWidthGrip",{QPointF(direction*110,0),QPointF(direction*210,0),QPointF(direction*360,0)})||
           !visible("toolSettingsPanel")||!unchangedDisclosure()||!capture(right?"qt-settings-width-expanded-right":"qt-settings-width-expanded-left")||
           !dragSidebarTo(window,"quick")||visible("toolSettingsPanel")||
           !visible("compactSettingsPanel")||!unchangedDisclosure()||
           !capture(right?"qt-settings-width-compact-right":"qt-settings-width-compact-left")){
            std::fprintf(stderr,"Settings width gesture failed (%s dock)\n",right?"right":"left");return 8;
        }
        if(right){if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;settle();}
    }
    if(!closeDock()||visible("toolFamilyRail")||visible("compactSettingsPanel")||
       canvas->tool()!="phenix.ink.pen"||!capture("qt-dock-branch-closed")||
       !pointerHold("dockTool-phenix.ink.pen")||!pointerHold("familyTool-phenix.ink.pen")||
       !visible("toolFamilyRail")||!visible("compactSettingsPanel"))return 8;
    auto checkTouchTarget=[&](const char *name){
        auto *item=findUi(name);
        const bool ok=item&&item->property("width").toDouble()>=48&&item->property("height").toDouble()>=48;
        if(!ok)std::fprintf(stderr,"Material touch target below 48dp: %s\n",name);
        return ok;
    };
    if(!checkTouchTarget("allToolsButton")||!checkTouchTarget("dockTool-phenix.ink.pen")||
       !checkTouchTarget("familyTool-phenix.ink.pen")||!checkTouchTarget("fingerDrawButton")||findUi("fullSettingsToggle")||findUi("collapseFullSettings")||
       !checkTouchTarget("direct-color-2"))return 8;
    if(!invoke("allToolsButton","clicked")||!capture("qt-tool-library"))return 8;
    auto *tile=qobject_cast<QQuickItem*>(findUi("library-tool-phenix.ink.pen"));
    auto *pin=qobject_cast<QQuickItem*>(findUi("library-pin-phenix.ink.pen"));
    if(!tile||!pin||tile->height()<48||pin->height()<48||
       tile->mapToScene(QPointF()).y()+.1<pin->mapToScene(QPointF(0,pin->height())).y()){
        std::fprintf(stderr,"Library tool and pin targets overlap or are too small\n");return 8;
    }
    auto *search=findUi("toolSearchField");
    if(!search||!search->setProperty("text","rectangle")||!invoke("toolSearchField","textEdited")||
       visible("tool-tag-brush")||visible("emptyToolSearch")||!capture("qt-tool-search"))return 8;
    if(!search->setProperty("text","no-such-tool-123")||!invoke("toolSearchField","textEdited")||
       !visible("emptyToolSearch")||visible("toolTagScroll")||!capture("qt-tool-search-empty"))return 8;
    // Tags narrow together, and leave out what would find nothing new.
    if(!invoke("clearToolSearch","clicked")||!visible("toolTagScroll")||visible("emptyToolSearch")||
       !pointerClick("tool-tag-geometry")||visible("tool-tag-brush")||!visible("tool-tag-line")||
       !visible("library-tool-phenix.geometry.line-tool")||!visible("library-tool-phenix.geometry.construct.point")||
       visible("library-tool-phenix.ink.pen")||!capture("qt-tool-library-geometry")||
       !pointerClick("tool-tag-guide")||!visible("library-tool-phenix.geometry.construct.point")||
       visible("library-tool-phenix.geometry.line-tool")||!capture("qt-tool-library-guides")||
       !pointerClick("tool-tag-line")||visible("library-tool-phenix.geometry.construct.point")||
       !visible("library-tool-phenix.geometry.construct.line")||canvas->tool()!="phenix.ink.pen"||
       !invoke("toolLibraryPopup","close"))return 8;
    canvas->setTool("phenix.ink.pen");
    if(!visible("compactSettingsPanel")||!dragSidebarTo(window,"full")||
       !capture("qt-brush-options")||!visible("toolSettingsPanel")||
       visible("inspectorVariants")||visible("compactSettingsPanel")||visible("quickPaletteSection")||findUi("toolOptionsPopup"))return 8;
    if(!invoke("full-palette-color","clicked")||!capture("qt-layered-palette")||visible("toolSettingsPanel")||!visible("quickSettingsPopup"))return 8;
    if(!invoke("customColorButton","clicked")||!capture("qt-layered-custom-color")||visible("toolSettingsPanel")||!visible("quickSettingsPopup")||!visible("advancedColorPopup"))return 8;
    if(!invoke("advancedColorPopup","close")||!visible("quickSettingsPopup")||visible("toolSettingsPanel"))return 8;
    auto value=[&](const QString &key){
        return canvas->menu("phenix.ink.pen").value("panel").toMap().value("values").toMap().value(key);
    };
    auto colorHex=[](const QVariant &value){
        const auto rgb=value.toList();
        return rgb.size()==3?QColor(rgb[0].toInt(),rgb[1].toInt(),rgb[2].toInt()).name():QString();
    };
    const auto initialHighlighterColor=canvas->menu("phenix.ink.highlighter").value("panel").toMap().value("values").toMap().value("color");
    auto checkValue=[&](const char *key,const QVariant &expected){
        const auto actual=value(key);
        if(actual==expected)return true;
        std::fprintf(stderr,"UI parameter mismatch %s: expected %s actual %s\n",key,
            qPrintable(QString::fromUtf8(payload(expected))),qPrintable(QString::fromUtf8(payload(actual))));
        return false;
    };
    if(!invoke("preset-color-2","clicked")||!checkValue("color",QVariantList{185,45,45})||!visible("toolSettingsPanel"))return 8;
    if(!capture("qt-applied-color"))return 8;
    if(!capture("qt-brush-settings")||!dragSidebarTo(window,"quick")||visible("toolSettingsPanel"))return 8;
    if(!invoke("quick-width","clicked")||!capture("qt-quick-size")||!pointerClick("popup-tick-width-6")||
       !checkValue("width",12.)||!invoke("quickSettingsPopup","close"))return 8;
    if(!invoke("quick-opacity","clicked")||!capture("qt-quick-opacity"))return 8;
    if(auto *slider=findUi("quickParameterSlider");!slider||
       !slider->setProperty("value",(.8-.01)/.99)||
       !invoke("quickParameterSlider","moved")||!checkValue("opacity",.75))return 8;
    if(!pointerClick("popup-tick-opacity-2")||!checkValue("opacity",0.5)||
       !invoke("quickSettingsPopup","close"))return 8;
    if(!canvas->shellParameterStroke()||!capture("qt-adjusted-stroke"))return 8;
    if(!invoke("quick-color","clicked")||!capture("qt-quick-color")||!invoke("customColorButton","clicked"))return 8;
    auto *hex=findUi("customHexField");
    if(!hex||!hex->setProperty("text","#36965c")||!invoke("customHexField","accepted")||!invoke("advancedColorPopup","accept")||!checkValue("color",QVariantList{54,150,92}))return 8;
    if(!invoke("quickSettingsPopup","close")||!capture("qt-applied-custom-color"))return 8;
    // Exercise the real popup and pointer dispatch, including
    // crossing the sector boundary after a slider is latched.
    const auto beforeRadialWidth=value("width"),beforeRadialOpacity=value("opacity");
    // Exercise the wheel in its intended drawing context, with
    // the dock closed; restore the separate dock fixture below.
    if(!visible("compactSettingsPanel")||!closeDock()||
       visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel"))return 8;
    settle();
    const auto bareRadialCanvas=window->grabWindow();
    if(!canvas->requestToolPopup({window->width()/2.,window->height()/2.})||
       !capture("qt-radial-quick-settings")||!visible("radialQuickSettings"))return 8;
    auto *radialInput=qobject_cast<QQuickItem*>(findUi("radialSectorInput"));
    auto *radialPopup=findUi("radialQuickSettings");
    if(!radialInput||!radialPopup)return 8;
    const auto radialInner=radialPopup->property("innerRadius").toDouble();
    const auto radialOuter=radialPopup->property("outerRadius").toDouble();
    const auto radialThickness=radialPopup->property("ringThickness").toDouble();
    const auto designCenter=radialPopup->property("center").toDouble();
    const auto radialScale=radialPopup->property("wheelScale").toDouble();
    auto radialPoint=[&](double angle,double radius){
        const double a=(angle-90.)*3.14159265358979323846/180.;
        return radialInput->mapToScene({(designCenter+radius*std::cos(a))*radialScale,
                                       (designCenter+radius*std::sin(a))*radialScale});
    };
    QQmlExpression evenHome(qmlContext(radialPopup),radialPopup,QStringLiteral(
        "(() => {"
        "const close=(a,b)=>Math.abs(a-b)<.001;"
        "return sectors.length===5 && paletteOpen && close(quickStep,72) &&"
        " sectors.every((s,i)=>close(s.start,i*quickStep)&&close(s.end,(i+1)*quickStep));"
        "})()"));
    if(!evenHome.evaluate().toBool()||evenHome.hasError()){
        std::fprintf(stderr,"Radial home sectors do not divide the full ring evenly\n");return 8;
    }
    const auto quickStep=radialPopup->property("quickStep").toDouble();
    const auto first=radialPoint(quickStep/2.,(radialInner+radialOuter)/2.),
        second=radialPoint(quickStep*1.5,radialInner+(radialOuter-radialInner)*(102./114.));
    event(QEvent::MouseButtonPress,first,Qt::LeftButton,Qt::LeftButton);
    event(QEvent::MouseMove,second,Qt::NoButton,Qt::LeftButton);
    event(QEvent::MouseButtonRelease,second,Qt::LeftButton,Qt::NoButton);
    settle();
    if(value("width").toDouble()!=40.||
       value("opacity")!=beforeRadialOpacity||!visible("radialQuickSettings")){
        std::fprintf(stderr,"Radial value or latched-sector isolation failed\n");return 8;
    }
    if(!capture("qt-radial-adjusted"))return 8;
    // Each grip uses the same scale, but retains its independent
    // pointer identity even when both share one pressure value.
    auto evalRadial=[&](const QString &code){
        QQmlExpression expression(qmlContext(radialPopup),radialPopup,code);
        return expression.evaluate();
    };
    const auto rangeIndex=evalRadial(QStringLiteral(
        "sectors.findIndex(s=>s.parameter.key==='pressure_range')")).toInt();
    if(rangeIndex<0||radialPopup->property("page").toInt()!=0)return 8;
    const auto rangeLabelWidth=evalRadial(QStringLiteral(
        "sectorTextBox(sectors[%1].start,sectors[%1].end,10,rangeEnd+8,outerRadius).halfWidth"
    ).arg(rangeIndex)).toDouble();
    if(rangeLabelWidth<20.){
        std::fprintf(stderr,"Radial pressure labels do not fit\n");return 8;
    }
    const auto rangeAngle=quickStep*(rangeIndex+.5);
    const auto rangeStart=radialPopup->property("rangeStart").toDouble();
    const auto rangeEnd=radialPopup->property("rangeEnd").toDouble();
    auto rangePoint=[&](int thumb){
        const auto point=evalRadial(QStringLiteral("rangeHandle(sectors[%1],%2)").arg(rangeIndex).arg(thumb)).toPointF();
        return radialInput->mapToScene((point+QPointF(designCenter,designCenter))*radialScale);
    };
    auto moveRange=[&](int thumb,double from,double to){
        const auto start=rangePoint(thumb);
        const auto at=radialPoint(rangeAngle,rangeStart);
        const auto end=start+(radialPoint(rangeAngle,rangeEnd)-at)*(to-from);
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        if(radialPopup->property("activeThumb").toInt()!=thumb)return false;
        event(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        event(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        settle();
        return true;
    };
    auto hasRange=[&](double lo,double hi){
        const auto pair=value("pressure_range").toList();
        return pair.size()==2&&std::abs(pair[0].toDouble()-lo)<.015&&std::abs(pair[1].toDouble()-hi)<.015;
    };
    auto *rangePreview=findUi("radialLiveStroke");
    const auto initialRangePreview=rangePreview?rangePreview->property("rendered").value<QImage>():QImage();
    QObject rangeObservation;
    int rangeWrites=0;
    QObject::connect(canvas,&CanvasItem::toolSettingsChanged,&rangeObservation,[&]{++rangeWrites;});
    if(!hasRange(0.,1.)||!moveRange(0,0.,.25)||!hasRange(.25,1.)||
       !moveRange(1,1.,.75)||!hasRange(.25,.75)||rangeWrites!=2||
       !moveRange(0,.25,.95)||!hasRange(.75,.75)||rangeWrites!=3||
       QLineF(rangePoint(0),rangePoint(1)).length()<8.||
       !moveRange(1,.75,.9)||!hasRange(.75,.9)||rangeWrites!=4||
       !moveRange(1,.9,.4)||!hasRange(.75,.75)||rangeWrites!=5||
       !moveRange(0,.75,.2)||!hasRange(.2,.75)||rangeWrites!=6||
       !visible("radialQuickSettings")||radialPopup->property("page").toInt()!=0||
       value("opacity")!=beforeRadialOpacity||
       !rangePreview||initialRangePreview.isNull()||
       rangePreview->property("rendered").value<QImage>()==initialRangePreview||
       !capture("qt-radial-pressure-range")){
        std::fprintf(stderr,"Ordered radial pressure range gesture, preview or deduplication failed (writes %d)\n",rangeWrites);
        return 8;
    }
    std::fprintf(stderr,"Ordered radial pressure range and equal-handle separation: PASS\n");
    if(!moveRange(0,.2,-.01)||!moveRange(1,.75,1.01)||!hasRange(0.,1.))return 8;
    const auto markerSectors=canvas->menu("phenix.ink.highlighter").value("radial").toMap().value("sectors").toList();
    if(std::any_of(markerSectors.begin(),markerSectors.end(),[](const QVariant &entry){
        return entry.toMap().value("parameter").toMap().value("key")=="pressure_range";
    }))return 8;
    QQmlExpression snapPolicy(qmlContext(window),window,QStringLiteral(
        "(() => {"
        "const fixed={kind:{min:0,max:10,choices:[3,7,5]}};"
        "const integer={integer:true,kind:{min:1,max:10,choices:[]}};"
        "const continuous={kind:{min:0,max:1,choices:[]}};"
        "return sliderValue(fixed,.37)===3 && sliderValue(fixed,.53)===5 &&"
        " sliderValue(fixed,.9)===7 && sliderValue(integer,.56)===6 &&"
        " sliderValue(continuous,.625)===.625;"
        "})()"));
    if(!snapPolicy.evaluate().toBool()||snapPolicy.hasError()){
        std::fprintf(stderr,"Shared slider snap policy failed: %s\n",qPrintable(snapPolicy.error().toString()));return 8;
    }
    // Use the popup's real geometry and event target, including
    // release-only commitment and the shared return guard.
    const auto colorBeforeArc=value("color");
    QQmlExpression swatches(qmlContext(radialPopup),radialPopup,QStringLiteral("JSON.stringify(swatches[0][1])"));
    const auto firstSwatch=QJsonDocument::fromJson(swatches.evaluate().toString().toUtf8()).array().toVariantList();
    if(firstSwatch.isEmpty()||swatches.hasError())return 8;
    const auto colorParentAngle=radialPopup->property("paletteAngle").toDouble();
    auto palettePoint=[&](const QString &key){
        const auto item=QStringLiteral("paletteItems.find(s=>s.key==='%1')").arg(key);
        return radialPoint(evalRadial(item+QStringLiteral(".mid")).toDouble(),
                           evalRadial(item+QStringLiteral(".inner+ringThickness/2")).toDouble());
    };
    const auto swatchPoint=palettePoint("swatch-0"),customPoint=palettePoint("custom");
    const auto swatchRadius=radialOuter+radialThickness/2.;
    auto colorPress=[&](QPointF p){event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);};
    auto colorMove=[&](QPointF p){event(QEvent::MouseMove,p,Qt::NoButton,Qt::LeftButton);};
    auto colorRelease=[&](QPointF p){event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);settle();};
    auto expandedPalette=[&]{return radialPopup->property("paletteOpen").toBool();};
    if(!expandedPalette()||!capture("qt-radial-color-arc"))return 8;
    colorPress(radialPoint(0.,0.));colorMove(swatchPoint);
    if(!expandedPalette()||value("color")!=colorBeforeArc)return 8;
    colorRelease(swatchPoint);
    if(visible("radialQuickSettings")||!checkValue("color",firstSwatch))return 8;
    // Custom replaces the home ring at the same anchor.
    const QPointF wheelOrigin(window->width()/2.,window->height()/2.);
    if(!canvas->requestToolPopup(wheelOrigin))return 8;
    settle();
    if(!expandedPalette())return 8;
    auto chooseCustom=[&]{
        colorPress(customPoint);colorRelease(customPoint);
        return visible("radialCustomPicker")&&visible("radialQuickSettings");
    };
    if(!chooseCustom()||!capture("qt-radial-color-custom")||
       !checkValue("color",firstSwatch))return 8;
    auto *picker=findUi("radialCustomPicker");
    if(!picker||QLineF(radialPoint(0.,0.),wheelOrigin).length()>1.)return 8;
    const auto huePoint=radialPoint(115.,170.);
    const auto shadePoint=radialPoint(59.,75.);
    const auto backPoint=radialPoint(207.,221.);
    const auto hexPoint=radialPoint(180.,221.);
    const auto applyPoint=radialPoint(153.,221.);
    const auto saturationBeforeHue=picker->property("saturation").toDouble();
    colorPress(huePoint);colorMove(shadePoint);colorRelease(shadePoint);
    if(picker->property("saturation").toDouble()!=saturationBeforeHue||
       !checkValue("color",firstSwatch))return 8;
    colorPress(shadePoint);colorRelease(shadePoint);
    if(picker->property("saturation").toDouble()==saturationBeforeHue||
       !checkValue("color",firstSwatch)||!capture("qt-radial-color-draft"))return 8;
    colorPress(backPoint);colorRelease(backPoint);
    if(visible("radialCustomPicker")||!expandedPalette()||
       !checkValue("color",firstSwatch)||!chooseCustom())return 8;
    colorPress(hexPoint);colorRelease(hexPoint);
    auto *radialHex=findUi("radialPickerHex");
    if(!visible("radialPickerHex")||!radialHex||
       !radialHex->setProperty("text","#248E74")||
       !invoke("radialPickerHex","accepted")||!checkValue("color",firstSwatch))return 8;
    colorPress(applyPoint);colorRelease(applyPoint);
    if(visible("radialQuickSettings")||!checkValue("color",QVariantList{36,142,116}))return 8;
    if(!canvas->setParameter("phenix.ink.pen","color",colorBeforeArc)||
       !canvas->setParameter("phenix.ink.pen","follow_guides",true)||
       !canvas->requestToolPopup(wheelOrigin))return 8;
    settle();

    const auto choiceBefore=value("snap_property");
    const auto choiceAngle=evalRadial(QStringLiteral(
        "sectors.find(s=>s.parameter.key==='snap_property').mid")).toDouble();
    const auto choiceParent=radialPoint(choiceAngle,(radialInner+radialOuter)/2.);
    colorPress(choiceParent);colorRelease(choiceParent);
    const auto expectedModeIndex=evalRadial(QStringLiteral(
        "services.choiceIndex(expandedChoice.parameter,panel.values.snap_property)===0?1:0")).toInt();
    const auto expectedMode=evalRadial(QStringLiteral("outerChoiceItems[%1].value").arg(expectedModeIndex));
    const auto modeTarget=radialPoint(evalRadial(QStringLiteral("outerChoiceItems[%1].mid").arg(expectedModeIndex)).toDouble(),swatchRadius);
    if(expandedPalette()||!expectedMode.isValid()||!capture("qt-radial-toggle-states"))return 8;
    colorPress(modeTarget);colorMove(radialPoint(0.,0.));colorRelease(radialPoint(0.,0.));
    if(!expandedPalette()||!checkValue("snap_property",choiceBefore))return 8;
    colorPress(choiceParent);colorMove(modeTarget);colorRelease(modeTarget);
    if(!checkValue("snap_property",expectedMode)||!expandedPalette()||
       !invoke("radialQuickSettings","close")||
       !canvas->setParameter("phenix.ink.pen","snap_property",choiceBefore)||
       !canvas->setParameter("phenix.ink.pen","follow_guides",false)||
       !canvas->requestToolPopup(wheelOrigin))return 8;
    settle();
    QQmlExpression wheelGroups(qmlContext(radialPopup),radialPopup,QStringLiteral("JSON.stringify(groups)"));
    const auto groups=QJsonDocument::fromJson(wheelGroups.evaluate().toString().toUtf8()).array().toVariantList();
    qsizetype groupIndex=-1,pencilIndex=-1;QVariantList members;
    for(qsizetype i=0;i<groups.size();++i){
        const auto candidates=groups[i].toMap().value("members").toList();
        for(qsizetype j=0;j<candidates.size();++j){
            if(candidates[j].toMap().value("id").toString()=="phenix.ink.pencil"){
                groupIndex=i;pencilIndex=j;members=candidates;
            }
        }
    }
    if(groupIndex<0||pencilIndex<0||groups.size()<2||members.size()<2)return 8;
    const auto productTools=canvas->tools();
    const auto splitId=QStringLiteral("phenix.ink.split");
    const auto isSplit=[&](const QVariant &entry){return entry.toMap().value("id").toString()==splitId;};
    if(std::any_of(productTools.begin(),productTools.end(),isSplit)||
       std::any_of(groups.begin(),groups.end(),[&](const QVariant &group){
           const auto children=group.toMap().value("members").toList();
           return isSplit(group)||std::any_of(children.begin(),children.end(),isSplit);
       })){
        std::fprintf(stderr,"Split nib leaked into the product tools or radial menu\n");return 8;
    }
    std::fprintf(stderr,"Split nib absent from product tools and radial menu: PASS\n");
    const auto centerTap=radialPoint(0.,0.);
    // The production catalog currently has two levels; the
    // child arc is centered on its root folder, not the screen.
    const double groupAngle=(groupIndex+.5)*360./groups.size();
    const double navThickness=radialPopup->property("navigationThickness").toDouble();
    const double boundary=radialInner+navThickness, childRadius=boundary+navThickness/2.;
    const double target=radialPopup->property("navigationTarget").toDouble();
    const double childStep=std::min(360./members.size(),std::max(24.,2.*std::asin(std::min(1.,target/(2.*childRadius)))*180./3.14159265358979323846));
    const double rootRadius=radialInner+navThickness/2.;
    const auto groupTap=radialPoint(groupAngle,rootRadius);
    const auto childCenter=radialPoint(groupAngle,childRadius);
    const auto pencilTap=radialPoint(groupAngle+(pencilIndex-(members.size()-1)/2.)*childStep,childRadius);
    // The production catalog has two levels; exercise a real
    // third-level layout in the same live popup at all headings.
    QQmlExpression deepRadialLabel(qmlContext(radialPopup),radialPopup,QStringLiteral(
        "[0, 90, 180, 270].every(angle => {"
        "const deep = layoutRing([{}, {}], 2, { mid: angle });"
        "return Math.abs((deep[0].start + deep[1].end)/2 - angle) < 0.01 && deep.every(entry => {"
        "const box = navigationTextBox(entry);"
        "const glyphBottom = box.glyphCenter + box.glyphSize/2;"
        "return entry.outer-entry.inner === navigationThickness && box.glyphSize === 20 &&"
        "box.halfWidth >= 10 && box.firstBaseline - 10 - glyphBottom >= 2.9;"
        "});"
        "})"));
    if(!deepRadialLabel.evaluate().toBool()||deepRadialLabel.hasError()){
        std::fprintf(stderr,"Deep radial sectors lost their glyph and label\n");return 8;
    }
    auto state=[&](int depth){
        const auto centerNow=radialPoint(0.,0.);
        return visible("radialQuickSettings")&&radialPopup->property("page").toInt()==depth&&
            canvas->tool()=="phenix.ink.pen"&&QLineF(centerNow,centerTap).length()<.5;
    };
    auto press=[&](QPointF p){event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);};
    auto move=[&](QPointF p){event(QEvent::MouseMove,p,Qt::NoButton,Qt::LeftButton);};
    auto release=[&](QPointF p){event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);settle();};
    // Only an explicit tap may switch the view; down is still Quick Settings.
    press(centerTap);
    if(!state(0))return 8;
    release(centerTap);
    if(!state(1)||!capture("qt-radial-tool-groups"))return 8;
    for(const auto &group:groups){
        const auto name=("radialLabel-"+group.toMap().value("id").toString()).toUtf8();
        const auto *label=findUi(name.constData());
        if(!visible(name.constData())||label->property("truncated").toBool()||
           label->property("text").toString().isEmpty()){
            std::fprintf(stderr,"Unreadable tool wheel label: %s\n",name.constData());return 8;
        }
    }
    // Compare two open-wheel captures so the intentional modal
    // scrim isn't mistaken for paint from an unused child sector.
    const auto rootRadialCanvas=window->grabWindow();
    // A folder opens during contact; releasing on it does not
    // select or close. Ancestor sectors remain rendered.
    press(groupTap);
    if(!state(2)||!capture("qt-radial-tool-family"))return 8;
    const auto radialFamily=window->grabWindow();
    const auto sameBackgroundAt=[&](QPointF scene){
        if(radialFamily.isNull()||radialFamily.size()!=rootRadialCanvas.size()||
            radialFamily.size()!=bareRadialCanvas.size())return false;
        const QPoint pixel(qRound(scene.x()*radialFamily.width()/window->width()),
                           qRound(scene.y()*radialFamily.height()/window->height()));
        return radialFamily.rect().contains(pixel)&&
            radialFamily.pixel(pixel)==rootRadialCanvas.pixel(pixel)&&
            rootRadialCanvas.pixel(pixel)!=bareRadialCanvas.pixel(pixel);
    };
    if(!sameBackgroundAt(radialPoint(groupAngle+180.,childRadius))){
        std::fprintf(stderr,"Unused radial space painted over the canvas\n");return 8;
    }
    for(const auto &brushId:brushIds){
        const auto rgb=canvas->menu(brushId).value("panel").toMap().value("values").toMap().value("color").toList();
        if(rgb.size()!=3||!checkBrushGlyph("radialGlyph-"+brushId,rgb))return 8;
    }
    release(groupTap);
    if(!state(2))return 8;
    // The selected tool keeps the strong accent, distinct from
    // both the live hover target and the muted ancestor tint.
    const auto penMember=std::find_if(members.begin(),members.end(),[](const QVariant &entry){
        return entry.toMap().value("id").toString()=="phenix.ink.pen";
    });
    if(penMember==members.end())return 8;
    const auto memberAngle=[&](int index){
        return groupAngle+(index-(members.size()-1)/2.)*childStep;
    };
    const auto penAngle=memberAngle(std::distance(members.begin(),penMember));
    const auto pencilAngle=memberAngle(pencilIndex);
    const auto frameColor=[&](const QImage &frame,double angle,double radius){
        const auto point=radialPoint(angle,radius);
        return frame.pixelColor(qRound(point.x()*frame.width()/window->width()),
                                qRound(point.y()*frame.height()/window->height()));
    };
    const auto surface=window->property("uiSurface").value<QColor>();
    const auto hot=window->property("uiSelected").value<QColor>();
    press(childCenter);
    move(pencilTap);
    if(!state(2)||!capture("qt-radial-single-hover"))return 8;
    const auto hoverFrame=window->grabWindow();
    if(hoverFrame.isNull())return 8;
    // Sample a small interior patch rather than a single pixel:
    // icon edges can overlap the nominal center at a smaller scale.
    const auto matchingPixels=[&](double angle,double inner,const QColor &expected){
        int matched=0;
        for(double da:{-6.,-3.,0.,3.,6.})
            for(double dr:{9.,13.,17.}){
                const auto pixel=frameColor(hoverFrame,angle+da,inner+dr);
                // The Qt Canvas and the window grab quantize separately.
                if(std::max({std::abs(pixel.red()-expected.red()),
                             std::abs(pixel.green()-expected.green()),
                             std::abs(pixel.blue()-expected.blue())})<=2)++matched;
            }
        return matched;
    };
    const auto tint=[](double base,double hover){return base+(hover-base)*.45;};
    const auto groupTint=QColor::fromRgbF(tint(surface.redF(),hot.redF()),
        tint(surface.greenF(),hot.greenF()),tint(surface.blueF(),hot.blueF()));
    const auto activeFill=window->property("uiFocus").value<QColor>();
    const auto folderFill=matchingPixels(groupAngle,radialInner,QColor(groupTint.name()));
    const auto currentFill=matchingPixels(penAngle,boundary,activeFill);
    const auto targetFill=matchingPixels(pencilAngle,boundary,hot);
    if(!surface.isValid()||!hot.isValid()||!activeFill.isValid()||
       surface==hot||surface==activeFill||activeFill==hot||
       folderFill<8||currentFill<8||targetFill<8){
        std::fprintf(stderr,"Radial highlight interior color matches: folder=%d/15 current=%d/15 target=%d/15 (accent %s, sample %s)\n",
                     folderFill,currentFill,targetFill,qPrintable(activeFill.name()),
                     qPrintable(frameColor(hoverFrame,penAngle,boundary+13).name()));
        return 8;
    }
    std::fprintf(stderr,"Radial group tint, readable selected accent and distinct hover highlight: PASS\n");
    // Cross shallowly into the entry sector and immediately
    // correct; a deep inward crossing closes only that ring.
    move(childCenter);
    move(radialPoint(groupAngle,boundary-2.));
    if(!shellStep(state(2),"shallow entry keeps child open"))return 8;
    move(childCenter);
    if(!shellStep(state(2),"return to child cancels shallow backtracking"))return 8;
    // A shallow return that settles can pop via the grace
    // timer. It still needs meaningful outward travel to reopen,
    // even when that travel has to continue past the old rim.
    move(radialPoint(groupAngle,boundary-2.));
    {
        QEventLoop grace;
        QTimer::singleShot(130,&grace,&QEventLoop::quit);
        grace.exec();
    }
    if(!shellStep(state(1),"stationary shallow entry closes child after grace"))return 8;
    move(radialPoint(groupAngle,boundary+2.));
    if(!shellStep(state(1),"small outward motion does not reopen child"))return 8;
    move(childCenter);
    if(!shellStep(state(2),"outward motion beyond the rim reopens child"))return 8;
    // Travel tangentially in the outer ring, then cross inward
    // through a different root sector: no sibling switch/pop.
    for(int i=1;i<=12;++i)move(radialPoint(groupAngle+15.*i,childRadius));
    move(radialPoint(groupAngle+180.,rootRadius));
    if(!shellStep(state(2),"crossing through a sibling does not switch parent"))return 8;
    // Sweep sideways at the parent radius. Entering the
    // original parent from either side must close the child.
    for(double angle=165.;angle>0.;angle-=15.)
        move(radialPoint(groupAngle+angle,rootRadius));
    move(groupTap);
    if(!state(1)){
        std::fprintf(stderr,"Radial backtracking through a side of the parent failed\n");return 8;
    }
    // A tiny outward turn at the middle of the parent must not
    // reopen the child, even if it is made across several events.
    for(int i=1;i<=4;++i){
        move(radialPoint(groupAngle+.15*i,rootRadius+i));
        if(!state(1)){
            std::fprintf(stderr,"Radial child reopened on outward jitter\n");return 8;
        }
    }
    move(radialPoint(groupAngle,boundary-2.));
    if(!state(2)){
        std::fprintf(stderr,"Radial child did not reopen on deliberate outward travel\n");return 8;
    }
    move(childCenter);
    move(groupTap);
    if(!shellStep(state(1),"deep drag to parent closes child ring"))return 8;
    release(groupTap);
    if(!shellStep(state(1),"releasing on parent keeps root visible"))return 8;
    // A new press is deliberate and need not travel first.
    press(groupTap);
    if(!shellStep(state(2),"fresh press opens the parent without dwell"))return 8;
    move(childCenter);
    move(radialPoint(groupAngle+180./groups.size()+8.,childRadius));
    move(radialPoint(groupAngle+180./groups.size()+8.,rootRadius));
    if(!shellStep(state(2),"deep trip through a sibling retains the open child"))return 8;
    move(groupTap);
    if(!shellStep(state(1),"explicit return to original parent closes child"))return 8;
    release(centerTap);
    if(!shellStep(state(1),"hub release after backtracking preserves tool view"))return 8;
    // Empty angular space inside the wheel's bounding rectangle
    // is outside. A tap dismisses without selecting or drawing.
    const auto transparentGap=radialPoint(groupAngle+180.,childRadius);
    press(groupTap);release(groupTap);
    if(!shellStep(state(2),"a separate tap opens the child ring"))return 8;
    press(transparentGap);release(transparentGap);
    if(visible("radialQuickSettings")||canvas->tool()!="phenix.ink.pen"){
        std::fprintf(stderr,"Outside tap in the transparent child-ring gap failed to dismiss\n");return 8;
    }
    if(!canvas->requestToolPopup(wheelOrigin))return 8;
    settle();
    // Check just beyond the quick ring too, not only outside
    // the whole popup. A tap in either place dismisses it.
    const auto nearQuickOutside=radialPoint(colorParentAngle+165.,radialOuter+4.);
    press(nearQuickOutside);release(nearQuickOutside);
    if(visible("radialQuickSettings"))return 8;
    if(!canvas->requestToolPopup(wheelOrigin))return 8;
    settle();
    press(centerTap);
    if(!shellStep(expandedPalette(),"quick wheel opens with palette"))return 8;
    move(swatchPoint);move(centerTap);
    if(!shellStep(expandedPalette()&&state(0),"return from a palette swatch preserves Quick Settings"))return 8;
    release(centerTap);
    if(!shellStep(state(0),"palette hub release does not toggle the view"))return 8;
    press(centerTap);release(centerTap);
    press(groupTap);
    if(!shellStep(state(2),"tap on the tool group expands it during press"))return 8;
    move(childCenter);
    // Crossing empty space on an active drag is not dismissal.
    for(int i=1;i<=12;++i)move(radialPoint(groupAngle+15.*i,childRadius));
    move(radialPoint(groupAngle+180.,rootRadius));
    if(!shellStep(state(2),"drag through empty space retains the child ring"))return 8;
    move(centerTap);
    if(!state(1)){
        std::fprintf(stderr,"Hub return through another angle did not reset to tool root\n");return 8;
    }
    move(radialPoint(groupAngle,3.));
    if(!shellStep(state(1),"move within the hub keeps root visible"))return 8;
    move(groupTap); // Explore again without lifting.
    if(!shellStep(state(2),"drag out again opens the group"))return 8;
    move(centerTap);
    release(centerTap);
    if(!shellStep(state(1),"releasing after hub return keeps root visible"))return 8;
    std::fprintf(stderr,"Radial outside taps and mode-preserving hub return: PASS\n");
    // Select a leaf by the original contact across both rings,
    // using the same stable anchor; no activation until release.
    press(centerTap);
    move(groupTap);
    if(!state(2))return 8;
    move(pencilTap);
    if(!state(2))return 8;
    release(pencilTap);
    if(canvas->tool()!="phenix.ink.pencil"||visible("radialQuickSettings")){
        std::fprintf(stderr,"Continuous radial leaf selection failed\\n");return 8;
    }
    if(!canvas->requestToolPopup({window->width()/2.,window->height()/2.})||
       !capture("qt-radial-pencil-settings")||!visible("radialQuickSettings")||
       radialPopup->property("page").toInt()!=0||
       radialPopup->property("toolId").toString()!="phenix.ink.pencil")return 8;
    // Normal is a root leaf, and its four scope choices use the
    // outer band just like every other four-choice quick control.
    auto liveWheelPoint=[&](double angle,double radius){
        const double a=qDegreesToRadians(angle-90.);
        const double center=radialPopup->property("center").toDouble();
        const double scale=radialPopup->property("wheelScale").toDouble();
        return radialInput->mapToScene({(center+radius*std::cos(a))*scale,
                                       (center+radius*std::sin(a))*scale});
    };
    const auto penHub=liveWheelPoint(0.,0.);
    press(penHub);release(penHub);
    const auto normalNode=std::find_if(groups.begin(),groups.end(),[](const QVariant &entry){
        return entry.toMap().value("id").toString()=="phenix.selection.select";
    });
    if(!shellStep(normalNode!=groups.end(),"Normal is a direct tool entry"))return 8;
    const auto normalPoint=liveWheelPoint((std::distance(groups.begin(),normalNode)+.5)*360./groups.size(),rootRadius);
    press(normalPoint);
    if(!shellStep(radialPopup->property("page").toInt()==1&&canvas->tool()=="phenix.ink.pencil",
                  "holding Normal does not activate or open a nested group"))return 8;
    release(normalPoint);
    if(!shellStep(canvas->tool()=="phenix.selection.select"&&!visible("radialQuickSettings")&&
                  canvas->requestToolPopup(wheelOrigin),"reopen the wheel for active Normal"))return 8;
    settle();
    const auto normalSettings=canvas->menu("phenix.selection.select").value("panel").toMap().value("values").toMap();
    QQmlExpression scopeSector(qmlContext(radialPopup),radialPopup,
        QStringLiteral("sectors.find(entry => entry.parameter.key === 'scope')?.mid"));
    const auto scopeMid=scopeSector.evaluate();
    if(!shellStep(radialPopup->property("page").toInt()==0&&scopeMid.isValid()&&!scopeSector.hasError(),
                  "Normal opens its own Scope quick setting"))return 8;
    const auto scopePoint=liveWheelPoint(scopeMid.toDouble(),(radialInner+radialOuter)/2.);
    press(scopePoint);release(scopePoint);
    QQmlExpression scopeChoices(qmlContext(radialPopup),radialPopup,
        QStringLiteral("JSON.stringify(outerChoiceItems)"));
    const auto scopeItems=QJsonDocument::fromJson(scopeChoices.evaluate().toString().toUtf8()).array();
    if(!shellStep(scopeItems.size()==4&&radialPopup->property("expandedChoiceKey").toString()=="scope",
                  "Scope opens four choices on the outer ring"))return 8;
    const auto scopeChoice=std::find_if(scopeItems.begin(),scopeItems.end(),[&](const QJsonValue &item){
        return item.toObject().value("value").toVariant()!=normalSettings.value("scope");
    });
    if(scopeChoice==scopeItems.end())return 8;
    const auto nextScope=(*scopeChoice).toObject();
    const auto nextScopePoint=liveWheelPoint(nextScope.value("mid").toDouble(),
        (nextScope.value("inner").toDouble()+nextScope.value("outer").toDouble())/2.);
    press(nextScopePoint);release(nextScopePoint);
    if(!shellStep(canvas->menu("phenix.selection.select").value("panel").toMap().value("values")
                      .toMap().value("scope")==nextScope.value("value").toVariant()&&
                  invoke("radialQuickSettings","close")&&
                  canvas->setParameter("phenix.selection.select","scope",normalSettings.value("scope")),
                  "choosing Scope applies to Normal and the wheel dismisses"))return 8;
    std::fprintf(stderr,"Normal is a direct radial choice with its own quick settings: PASS\n");
    if(visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel")){
        std::fprintf(stderr,"Radial tool selection opened the closed dock\n");return 8;
    }
    canvas->setTool("phenix.ink.pen");
    if(!canvas->setParameter("phenix.ink.pen","width",beforeRadialWidth))return 8;
    settle();
    if(visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel")||
       !pointerHold("dockTool-phenix.ink.pen")||!pointerHold("familyTool-phenix.ink.pen")||!visible("compactSettingsPanel")||
       !visible("toolFamilyRail")||visible("toolSettingsPanel")||canvas->tool()!="phenix.ink.pen"){
        std::fprintf(stderr,"Could not restore compact pen dock after radial test\n");return 8;
    }
    if(!capture("qt-tablet-side-dock"))return 8;
    auto *compactRail=qobject_cast<QQuickItem*>(findUi("compactSettingsPanel"));
    auto *toolButton=qobject_cast<QQuickItem*>(findUi("dockTool-phenix.ink.pen"));
    auto *sizeSlider=qobject_cast<QQuickItem*>(findUi("direct-width"));
    if(!compactRail||!toolButton||!sizeSlider||
       compactRail->width()>56||toolButton->width()!=48||sizeSlider->width()!=48||
       !toolButton->property("hasVariants").toBool()){
        std::fprintf(stderr,"Compact rail exceeds single-column width or variant indicator missing (rail %.1f, tool %.1f, slider %.1f, variants %d)\n",
            compactRail?double(compactRail->width()):-1.,toolButton?double(toolButton->width()):-1.,
            sizeSlider?double(sizeSlider->width()):-1.,int(toolButton&&toolButton->property("hasVariants").toBool()));return 8;
    }
    auto *palette=qobject_cast<QQuickItem*>(findUi("quickPaletteSection"));
    auto *colorButton=qobject_cast<QQuickItem*>(findUi("quick-color"));
    auto *dockItem=qobject_cast<QQuickItem*>(findUi("anchoredDock"));
    const auto isDescendant=[](QQuickItem *child,QQuickItem *parent){
        for(auto *item=child;item;item=item->parentItem())if(item==parent)return true;
        return false;
    };
    if(!palette||!colorButton||!palette->isVisible()||palette->width()>56||
       !isDescendant(palette,compactRail)||isDescendant(toolButton,compactRail)){
        std::fprintf(stderr,"Palette must belong to the tool-specific quick rail, not the main toolbar\n");return 8;
    }
    if(!dockItem||std::abs(dockItem->height()-window->height())>1.||
       std::abs(dockItem->y())>1.||std::abs(dockItem->x())>1.){
        std::fprintf(stderr,"Side dock chrome must reach the viewport edges\n");return 8;
    }
    if(toolButton->property("toolColorHex").toString()!=colorHex(value("color"))){
        std::fprintf(stderr,"Dock indicator must reflect tool color\n");return 8;
    }
    auto *swatchScroll=qobject_cast<QQuickItem*>(findUi("quickSwatchScroll"));
    if(!swatchScroll||!palette||swatchScroll->height()<48||
       std::abs(swatchScroll->height()+48+5-palette->height())>8){
        std::fprintf(stderr,"Palette must fill the remaining quick lane\n");return 8;
    }
    auto previewReady=[&](const char *name){
        QElapsedTimer deadline;deadline.start();
        do{
            settle();
            auto *track=findUi(name);
            if(track&&track->property("renderedPreview").toBool()&&
               track->property("renderedSignature")==track->property("signature"))return true;
        }while(deadline.elapsed()<5000);
        std::fprintf(stderr,"Brush parameter track missing latest rendered preview: %s\n",name);return false;
    };
    QVariant previewPriority;
    if(!QMetaObject::invokeMethod(window,"previewPrioritySelfTest",Qt::DirectConnection,Q_RETURN_ARG(QVariant,previewPriority))||
       !previewPriority.toBool()){
        std::fprintf(stderr,"Live reference preview must outrank optional help sweeps\n");return 8;
    }
    if(!previewReady("compact-live-stroke"))return 8;
    // A worker can return the right image while the QML item is
    // hidden. Sample inside the preview border on the actual window.
    const auto compactPixels=[&]() -> QImage {
        auto *track=qobject_cast<QQuickItem*>(findUi("compact-live-stroke"));
        if(!track||!track->isVisible())return {};
        const auto area=track->mapRectToScene(track->boundingRect().adjusted(5,5,-5,-5));
        const auto frame=window->grabWindow();
        const auto scale=frame.devicePixelRatio();
        const QRect pixels(qRound(area.x()*scale),qRound(area.y()*scale),
                           qRound(area.width()*scale),qRound(area.height()*scale));
        return frame.rect().contains(pixels)?frame.copy(pixels):QImage{};
    };
    const auto initialCompact=compactPixels();
    if(initialCompact.isNull()){
        std::fprintf(stderr,"Compact stroke preview is offscreen or hidden\n");return 8;
    }
    auto semanticTrack=[&](const char *name,const char *style){
        auto *track=findUi(name);
        if(!track)return false;
        const auto descriptor=track->property("descriptor");
        const auto field=descriptor.toMap().value("slider_style");
        return (field.isValid()?field.toString():descriptor.value<QJSValue>().property("slider_style").toString())==style;
    };
    if(!semanticTrack("direct-preview-width","width")||!semanticTrack("direct-preview-opacity","opacity"))return 8;
    if(!capture("qt-tablet-semantic-rail")||!capture("qt-tablet-dock-palette"))return 8;
    auto *direct=findUi("direct-opacity");
    if(!direct)return 8;
    // Simulate an input burst without delivering a display tick.
    // Intermediate values must not run native transactions.
    const auto opacityBeforeBurst=value("opacity");
    for(int i=0;i<100;++i){
        if(!direct->setProperty("value",double(i)/100.)||
           !QMetaObject::invokeMethod(direct,"moved",Qt::DirectConnection))return 8;
    }
    if(value("opacity")!=opacityBeforeBurst){
        std::fprintf(stderr,"Slider burst applied unsampled intermediate values\n");return 8;
    }
    if(!direct->setProperty("value",(.75-.01)/(.99))||
       !QMetaObject::invokeMethod(direct,"moved",Qt::DirectConnection))return 8;
    settle();
    if(std::abs(value("opacity").toDouble()-.75)>0.00001||!previewReady("compact-live-stroke"))return 8;
    const auto adjustedCompact=compactPixels();
    if(adjustedCompact.size()!=initialCompact.size()||adjustedCompact==initialCompact){
        std::fprintf(stderr,"Visible compact preview did not update with opacity\n");return 8;
    }
    std::fprintf(stderr,"Latest-value slider burst and preview: PASS\n");
    if(!invoke("direct-color-2","clicked")||!checkValue("color",QVariantList{185,45,45}))return 8;
    auto *selectedSwatch=findUi("direct-color-2");
    auto *otherSwatch=findUi("direct-color-1");
    if(!selectedSwatch||!otherSwatch||!selectedSwatch->property("selected").toBool()||
       otherSwatch->property("selected").toBool())return 8;
    if(!canvas->shellDeferredParameter()||!capture("qt-tablet-direct-adjustments")||
       !capture("qt-tablet-semantic-rail-adjusted"))return 8;
    if(!visible("compactSettingsPanel")||findUi("compactSettingsToggle"))return 8;
    if(!dragSidebarTo(window,"full")||!visible("toolSettingsPanel")||
       visible("compactSettingsPanel")||!canvas->isEnabled()||!canvas->secondaryInputExclusion()||
       !capture("qt-tablet-full-settings"))return 8;
    auto checkSettingsWidth=[&](const char *label){
        auto *panel=findUi("toolSettingsPanel");
        if(!panel||!visible("toolSettingsPanel"))return false;
        const double w=panel->property("width").toDouble();
        const double preferred=panel->property("preferredPanelWidth").toDouble();
        const double maximum=panel->property("maximumPanelWidth").toDouble();
        auto *panelItem=qobject_cast<QQuickItem*>(panel);
        auto *slot=qobject_cast<QQuickItem*>(findUi("dockSettingsContainer"));
        if(!panelItem||!slot||panelItem->parentItem()!=slot||!isDescendant(slot,dockItem)||
           std::abs(panelItem->width()-slot->width())>1.||std::abs(panelItem->height()-slot->height())>1.)return false;
        const double x=panelItem->mapToScene(QPointF()).x();
        const bool ok=w>0&&w<=340&&std::abs(w-std::min(preferred,maximum))<1
            &&x>=0&&x+w<=window->width()+1&&w<=window->width()-24;
        std::fprintf(stderr,"Settings width %s: %s (viewport %d, panel %.1f, preferred %.1f, cap %.1f)\n",
            label,ok?"PASS":"FAIL",window->width(),w,preferred,maximum);
        return ok;
    };
    if(!checkSettingsWidth("tablet 1280")||!previewReady("full-live-stroke")||
       !semanticTrack("preview-track-width","width")||!semanticTrack("preview-track-opacity","opacity")||findUi("full-value-flow")||
       !capture("qt-contextual-ink-sliders"))return 8;
    auto *widthTrack=findUi("preview-track-width");
    if(!widthTrack)return 8;
    const QImage sampleBefore=findUi("full-live-stroke")->property("rendered").value<QImage>();
    const auto beforeValues=canvas->menu("phenix.ink.pen").value("panel").toMap().value("values").toMap();
    auto changedValues=beforeValues;changedValues.insert("opacity",.2);
    const auto previewWidth=qRound(widthTrack->property("width").toDouble());
    const auto previewHeight=qRound(widthTrack->property("height").toDouble());
    auto previewSource=[&](const QVariantMap &v){return canvas->parameterPreview("phenix.ink.pen","width",v,previewWidth,previewHeight).value("frame").value<QImage>();};
    const auto widthActual=previewSource(beforeValues);
    const auto widthOther=previewSource(changedValues);
    changedValues=beforeValues;changedValues.insert("width",18.);
    if(widthActual.isNull()||sampleBefore.isNull()||widthOther.isNull()||widthOther==widthActual||
       previewSource(changedValues)!=widthActual||
       !checkValue("opacity",.75)){
        std::fprintf(stderr,"Context-dependent preview cache or non-mutating settings invariant failed\n");return 8;
    }
    const auto liveSource=[&](const QVariantMap &v){return canvas->parameterPreview("phenix.ink.pen","",v,previewWidth,64).value("frame").value<QImage>();};
    if(liveSource(beforeValues).isNull()||liveSource(changedValues)==liveSource(beforeValues))return 8;
    // A settings sample must stay ready and unchanged during zoom.
    auto *liveTrack=findUi("full-live-stroke");
    const auto signature=liveTrack->property("signature");
    const auto sampleScale=liveTrack->property("previewScale");
    const auto baseline=liveSource(beforeValues);
    const double initialScale=canvas->viewScale();
    for(double factor:{2.,2.,.5,.5}){
        const double previous=canvas->viewScale();
        if(!canvas->shellPreviewNavigation(factor)||canvas->viewScale()==previous)return 8;
        // Bypass the cache to verify the underlying plugin context too.
        canvas->shellClearParameterPreviews();
        if(liveSource(beforeValues)!=baseline)return 8;
        QCoreApplication::processEvents();
        if(liveTrack->property("signature")!=signature||liveTrack->property("rendered").value<QImage>()!=sampleBefore||
           liveTrack->property("previewScale")!=sampleScale||!liveTrack->property("renderedPreview").toBool())return 8;
    }
    if(std::abs(canvas->viewScale()-initialScale)>1e-8||!previewReady("full-live-stroke")||
       liveTrack->property("rendered").value<QImage>()!=sampleBefore){
        std::fprintf(stderr,"Settings preview changed during navigation\n");return 8;
    }
    std::fprintf(stderr,"Viewport-independent settings preview: PASS\n");
    // Verify continuity using the in-memory renderer output.
    const auto sampleImage=liveSource(beforeValues);
    if(sampleImage.isNull())return 8;
    for(int x=sampleImage.width()/4;x<sampleImage.width()*3/4;++x){
        bool covered=false;
        for(int y=0;y<sampleImage.height();++y){
            if(qAlpha(sampleImage.pixel(x,y))>16){covered=true;break;}
        }
        if(!covered){std::fprintf(stderr,"Normal pen reference has an empty column at %d\n",x);return 8;}
    }
    auto *opacitySlider=findUi("full-slider-opacity");
    if(!opacitySlider||!opacitySlider->setProperty("value",(.55-.01)/.99)||!invoke("full-slider-opacity","moved")||!checkValue("opacity",.5)||!previewReady("full-live-stroke"))return 8;
    if(findUi("full-live-stroke")->property("rendered").value<QImage>()==sampleBefore)return 8;
    if(!opacitySlider->setProperty("value",(.8-.01)/.99)||!invoke("full-slider-opacity","moved")||!checkValue("opacity",.75))return 8;
    if(!invoke("parameter-help-opacity","clicked")||!previewReady("help-preview-opacity")||
       !capture("qt-opacity-visual-help"))return 8;
    if(!invoke("parameter-help-opacity","clicked"))return 8;
    auto *range=findUi("full-range-pressure_range");
    if(!range||!visible("full-range-pressure_range")||!visible("full-slider-pressure_opacity"))return 8;
    auto pressure=range->property("first").value<QObject*>();
    auto pressureUpper=range->property("second").value<QObject*>();
    const auto moveEndpoint=[&](QObject *endpoint,double at){
        if(!endpoint||!endpoint->setProperty("value",at)||!QMetaObject::invokeMethod(endpoint,"moved",Qt::DirectConnection))return false;
        settle();return true;
    };
    if(!moveEndpoint(pressure,.25)||!moveEndpoint(pressureUpper,.75))return 8;
    const auto limits=value("pressure_range").toList();
    if(limits.size()!=2||std::abs(limits[0].toDouble()-.25)>1e-8||std::abs(limits[1].toDouble()-.75)>1e-8)return 8;
    if(!previewReady("full-live-stroke")||!capture("qt-pressure-effect-range"))return 8;
    if(!moveEndpoint(pressure,0.)||!moveEndpoint(pressureUpper,1.))return 8;
    if(visible("advancedSettingsHeading")||!visible("full-slider-pressure_opacity")||
       !capture("qt-advanced-ink-settings"))return 8;
    const char *brushRows[]={"full-slider-width","full-slider-opacity",
        "full-color-swatches-color","brushBasicSettingsDivider-color","full-range-pressure_range"};
    const QQuickItem *previousRow=nullptr;
    for(const char *name:brushRows){
        const auto *row=qobject_cast<QQuickItem*>(findUi(name));
        if(!row||!row->isVisible()||
           (previousRow&&previousRow->mapToScene(QPointF()).y()>=row->mapToScene(QPointF()).y())){
            std::fprintf(stderr,"Brush basics out of order or missing at %s\n",name);return 8;
        }
        previousRow=row;
    }
    auto *fullSwatch=qobject_cast<QQuickItem*>(findUi("full-swatch-color-0"));
    auto *lastSwatch=qobject_cast<QQuickItem*>(findUi("full-swatch-color-7"));
    if(!fullSwatch||!lastSwatch||!visible("full-palette-color")||
       lastSwatch->mapToScene(QPointF()).y()<=fullSwatch->mapToScene(QPointF()).y()||
       !pointerClick("full-swatch-color-7")||!checkValue("color",QVariantList{255,255,255})){
        std::fprintf(stderr,"Every contributed swatch must be selectable in the wrapping inline palette\n");return 8;
    }
    auto *settingsScroll=findUi("fullSettingsScroll");
    if(findUi("inspectorScrollbar")){
        std::fprintf(stderr,"Inspector must not paint an overlaid scrollbar\n");return 8;
    }
    if(!settingsScroll||settingsScroll->property("height").toDouble()<=420){
        std::fprintf(stderr,"Tablet inspector did not use available vertical space\n");return 8;
    }
    auto *inlineValue=qobject_cast<QQuickItem*>(findUi("full-input-opacity"));
    auto *inlineSlider=qobject_cast<QQuickItem*>(findUi("full-slider-opacity"));
    auto *opacityLabel=qobject_cast<QQuickItem*>(findUi("full-label-opacity"));
    auto *colorLabel=qobject_cast<QQuickItem*>(findUi("full-label-color"));
    if(!inlineValue||!inlineSlider||!opacityLabel||!colorLabel)return 8;
    const auto topLeft=[](const QQuickItem *item){return item->mapToScene(QPointF());};
    const auto fieldPos=topLeft(inlineValue);
    const auto sliderPos=topLeft(inlineSlider);
    const double labelGap=sliderPos.y()-(topLeft(opacityLabel).y()+opacityLabel->height());
    const double nextGap=topLeft(colorLabel).y()-(sliderPos.y()+inlineSlider->height());
    if(std::abs(fieldPos.y()+inlineValue->height()/2-sliderPos.y()-inlineSlider->height()/2)>1.||
       fieldPos.x()<sliderPos.x()+inlineSlider->width()||
       inlineSlider->width()<90.||inlineValue->height()<48.||
       labelGap>=nextGap){
        std::fprintf(stderr,"Opacity slider, exact value and label aren't one visual group\n");return 8;
    }
    if(!inlineValue->setProperty("text","60")||!invoke("full-input-opacity","accepted")||!checkValue("opacity",.6))return 8;
    if(!inlineValue->setProperty("text","75")||!invoke("full-input-opacity","accepted")||!checkValue("opacity",.75))return 8;
    if(inlineValue->property("text").toString()!="75"||findUi("full-value-opacity"))return 8;
    if(!invoke("full-swatch-color-3","clicked")||!checkValue("color",QVariantList{36,107,93})||!visible("toolSettingsPanel"))return 8;
    if(!pointerClick("full-tick-opacity-2")||!checkValue("opacity",.5)||!visible("toolSettingsPanel")||
       visible("quickSettingsPopup")||!capture("qt-full-opacity-ticks"))return 8;
    if(!invoke("full-palette-color","clicked")||!visible("quickSettingsPopup")||
       visible("toolSettingsPanel")||!capture("qt-full-color-palette")||
       !invoke("preset-color-2","clicked")||!checkValue("color",QVariantList{185,45,45})||!visible("toolSettingsPanel"))return 8;
    if(!capture("qt-full-settings-applied"))return 8;
    if(findUi("full-value-flow"))return 8;
    if(inlineValue->property("text").toString()!="50"||
       !inlineValue->setProperty("text","62.5")||
       !invoke("full-input-opacity","accepted")||!checkValue("opacity",.625)||
       !visible("toolSettingsPanel")||!capture("qt-full-precise-percent")||
       !capture("qt-full-settings-grouped"))return 8;
    window->resize(1920,1080);
    settle();
    if(!checkSettingsWidth("desktop 1920")||!capture("qt-desktop-full-settings-bounded"))return 8;
    window->resize(900,600);
    settle();
    if(!checkSettingsWidth("tablet 900")||!capture("qt-tablet-full-settings-bounded"))return 8;
    window->resize(1280,800);
    settle();
    // The shared dock palette is a reference into each tool's own settings.
    const auto penColor=value("color");
    const auto highlighterColor=canvas->menu("phenix.ink.highlighter").value("panel").toMap().value("values").toMap().value("color");
    if(highlighterColor!=initialHighlighterColor){
        std::fprintf(stderr,"Editing the pen must not change highlighter color\n");return 8;
    }
    // Width is a property of the column, not of individual tools.
    canvas->setTool("phenix.ink.highlighter");
    settle();
    if(canvas->tool()!="phenix.ink.highlighter"||!visible("toolSettingsPanel")||
       !checkSettingsWidth("highlighter")||!capture("qt-tablet-highlighter-full")||
       !dragSidebarTo(window,"quick")||
       !visible("compactSettingsPanel")||!capture("qt-tablet-highlighter-compact"))return 8;
    if(window->property("activeColorHex").toString()!=colorHex(highlighterColor)||
       !invoke("direct-color-1","clicked")||!checkValue("color",penColor)||
       !capture("qt-tablet-highlighter-palette")){
        std::fprintf(stderr,"Highlighter palette followed the wrong tool\n");return 8;
    }
    canvas->setTool("phenix.ink.pen");
    settle();
    if(window->property("activeColorHex").toString()!=colorHex(penColor)||!checkValue("color",penColor)||
       visible("toolSettingsPanel")||!visible("compactSettingsPanel"))return 8;
    window->resize(800,1280);
    if(!capture("qt-tablet-portrait-shell"))return 8;
    if(!dragSidebarTo(window,"full")||!checkSettingsWidth("portrait tablet 800")||
       !capture("qt-tablet-portrait-full-settings")||!dragSidebarTo(window,"quick"))return 8;
    // Creating a palette must not set a tool color.
    if(!invoke("quick-color","clicked")||!invoke("managePalettesButton","clicked")||!visible("paletteManager")){
        std::fprintf(stderr,"Palette manager did not open after portrait inspector collapse\n");return 8;
    }
    auto *name=findUi("paletteNameField");
    if(!name||!name->setProperty("text","CI palette")||!invoke("createPaletteButton","clicked")||
       window->property("activePaletteName").toString()!="CI palette"||!checkValue("color",penColor)){
        std::fprintf(stderr,"Palette creation failed: active=%s\n",qPrintable(window->property("activePaletteName").toString()));return 8;
    }
    auto *managerBody=qobject_cast<QQuickItem*>(findUi("paletteManagerBody"));
    for(const auto *buttonName:{"createPaletteButton","duplicatePaletteButton","renamePaletteButton","paletteAddSwatch","paletteEditSwatch","paletteRemoveSwatch"}){
        auto *item=qobject_cast<QQuickItem*>(findUi(buttonName));
        if(!managerBody||!item||item->mapToItem(managerBody,QPointF(item->width(),0)).x()>managerBody->width()+1){
            std::fprintf(stderr,"Palette control clipped horizontally: %s\n",buttonName);return 8;
        }
    }
    if(!invoke("paletteAddSwatch","clicked")||!checkValue("color",penColor)||
       !capture("qt-palette-manager")||!invoke("paletteManager","close")||
       !invoke("quickSettingsPopup","close"))return 8;
    // Textured brushes use their actual deposition model in previews.
    canvas->setTool("phenix.ink.pencil");
    settle();
    if(!dragSidebarTo(window,"full")||!previewReady("full-live-stroke")||
       !semanticTrack("preview-track-width","width")||!semanticTrack("preview-track-opacity","opacity")||!capture("qt-contextual-graphite-sliders"))return 8;
    auto *hardnessMarks=findUi("full-marks-hardness");
    auto *hardnessSlider=findUi("full-slider-hardness");
    if(!hardnessMarks||!visible("full-marks-hardness")||!hardnessSlider)return 8;
    if(!hardnessSlider->setProperty("value",.37)||!invoke("full-slider-hardness","moved"))return 8;
    auto graphiteHardness=[&]{return canvas->menu("phenix.ink.pencil").value("panel").toMap().value("values").toMap().value("hardness").toDouble();};
    if(std::abs(graphiteHardness()-.25)>1e-8||!previewReady("full-live-stroke")||!capture("qt-graphite-hardness-markers")){
        std::fprintf(stderr,"Graphite slider did not snap to 3B\n");return 8;
    }
    auto *hardnessValue=findUi("full-input-hardness");
    if(!hardnessValue||!hardnessValue->setProperty("text","37")||
       !invoke("full-input-hardness","accepted")||std::abs(graphiteHardness()-.37)>1e-8){
        std::fprintf(stderr,"Typed graphite hardness did not retain its exact value\n");return 8;
    }
    auto setCrisp=[&](bool enabled){
        auto *control=findUi("full-toggle-crisp");
        return control&&control->setProperty("checked",enabled)&&invoke("full-toggle-crisp","toggled")&&
            canvas->menu("phenix.ink.pencil").value("panel").toMap().value("values").toMap().value("crisp").toBool()==enabled;
    };
    if(!visible("full-toggle-crisp")||!setCrisp(true)||!previewReady("full-live-stroke")||
       !capture("qt-graphite-crisp")||!setCrisp(false)){
        std::fprintf(stderr,"Graphite crisp switch did not update settings and preview\n");return 8;
    }
    const auto graphiteValues=canvas->menu("phenix.ink.pencil").value("panel").toMap().value("values");
    const auto grain=canvas->parameterPreview("phenix.ink.pencil","grain",graphiteValues,192,40).value("frame").value<QImage>();
    if(grain.isNull()||
       !dragSidebarTo(window,"quick"))return 8;
    // The following assertions measure the side dock, not the
    // portrait bottom dock left over from the earlier test.
    window->resize(1280,800);
    settle();
    // Selection quick settings are independent, contributed icon choices.
    canvas->setTool("phenix.selection.select");
    settle();
    auto selectionValue=[&](const char *key){
        return canvas->menu("phenix.selection.select").value("panel").toMap().value("values").toMap().value(key);
    };
    auto *statusStrip=qobject_cast<QQuickItem*>(findUi("interactionStatusStrip"));
    auto centeredStatus=[&](){
        if(!statusStrip||!statusStrip->isVisible())return false;
        const bool right=dockItem->x()>1.;
        const double left=right?0.:dockItem->x()+dockItem->width();
        const double end=right?dockItem->x():window->width();
        return std::abs(statusStrip->x()+statusStrip->width()/2.-(left+end)/2.)<1.&&
            std::abs(statusStrip->y()-window->property("guidanceTop").toDouble()-window->property("guidanceContentInset").toDouble())<1.&&
            statusStrip->property("radius").toDouble()>0.;
    };
    if(!centeredStatus()||
       !QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
    settle();
    if(!centeredStatus()||
       !QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
    settle();
    if(!centeredStatus()||dockItem->width()>120.||!visible("interactionStatusStrip")||
       !dragSidebarTo(window,"full")||dockItem->width()>444.||
       !visible("inspectorReadiness")||!capture("qt-selection-bounded-inspector")||
       !dragSidebarTo(window,"quick")){
        std::fprintf(stderr,"Selection side-dock invariant failed: width=%.1f\n",dockItem->width());return 8;
    }
    if(visible("quickPaletteSection")||!visible("quick-segments-strategy")||!visible("quick-segments-operation")||
       !visible("quick-segments-contained")||!capture("qt-selection-new-rectangle")){
        std::fprintf(stderr,"Selection segmented controls missing\n");return 8;
    }
    if(!invoke("quick-segment-strategy-1","clicked")||selectionValue("strategy").toString()!="lasso"||
       !invoke("quick-segment-operation-1","clicked")||selectionValue("operation").toString()!="add"||
       !invoke("quick-segment-contained-1","clicked")||!selectionValue("contained").toBool()||
       !capture("qt-selection-add-contained-lasso"))return 8;
    if(!invoke("quick-segment-operation-2","clicked")||selectionValue("operation").toString()!="subtract"||
       selectionValue("strategy").toString()!="lasso"||!selectionValue("contained").toBool()||
       !capture("qt-selection-subtract-lasso")||
       !invoke("quick-segment-operation-0","clicked")||selectionValue("operation").toString()!="new")return 8;
    for(const auto *choice:{"quick-segment-strategy-0","quick-segment-strategy-1","quick-segment-operation-0","quick-segment-operation-1","quick-segment-operation-2","quick-segment-contained-0","quick-segment-contained-1"}){
        if(!visible(choice))return 8;
    }
    if(!invoke("quick-segment-strategy-0","clicked")||selectionValue("strategy").toString()!="rectangle"||
       !capture("qt-selection-strategy-choices"))return 8;
    // Real settings panels use the contributed icon assets.
    for(const auto &entry:std::vector<std::pair<const char*,int>>{
        {"phenix.geometry.circle-tool",3},{"phenix.geometry.rectangle-tool",3},
        {"phenix.geometry.ellipse-tool",4},{"phenix.geometry.oval-tool",4},
        {"phenix.geometry.construct.circle",3},{"phenix.geometry.construct.rectangle",3},
        {"phenix.geometry.construct.ellipse",4},{"phenix.geometry.construct.oval",4}}){
        canvas->setTool(entry.first);settle();
        if(!visible("toolSettingsPanel")&&!dragSidebarTo(window,"full"))return 8;
        if(!visible("constructionModeStrip"))return 8;
        for(int i=0;i<entry.second;++i){
            const auto name=QString("construction-glyph-%1").arg(i).toUtf8();
            auto *glyph=findUi(name.constData());
            // Image.Ready == 1. Check the actual image-provider
            // output rather than just the existence of a button.
            if(!glyph||glyph->property("status").toInt()!=1)return 8;
        }
        if(!capture(QString("qt-methods-")+entry.first))return 8;
        if(!dragSidebarTo(window,"quick"))return 8;
    }
    for(const auto *tool:{"phenix.ink.eraser","phenix.selection.select","phenix.geometry.line-tool"}){
        canvas->setTool(tool);settle();
        if(!visible("toolSettingsPanel")&&!dragSidebarTo(window,"full"))return 8;
        const char *key=QString(tool).contains("eraser")?"full-choice-grid-mode":QString(tool).contains("selection")?"full-choice-grid-strategy":"full-choice-grid-snap_property";
        if(!visible(key)||!capture(QString("qt-mode-icons-")+tool)||!dragSidebarTo(window,"quick"))return 8;
    }
    return 0;
}
