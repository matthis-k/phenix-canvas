// The panels around the canvas.
#include "verification.h"

// Light and dark, and the theme editor.
int ShellTest::appearancePanel() {
    auto check=[](bool ok,const char *label){
        std::fprintf(stderr,"Appearance %s: %s\n",label,ok?"PASS":"FAIL");return ok;
    };
    auto swatches=[&]{
        QQmlExpression expr(qmlContext(window),window,
            QStringLiteral("JSON.stringify(paletteEntries(activeColorParameter))"));
        return expr.evaluate().toString();
    };
    auto completeFlavor=[&](const QString &first,const QString &last){
        const auto colors=QJsonDocument::fromJson(swatches().toUtf8()).array();
        return colors.size()==26 && colors.first().toArray().at(0).toString()==first &&
            colors.last().toArray().at(0).toString()==last;
    };
    auto chrome=[&]{return window->property("uiSurface").value<QColor>().name();};
    auto select=[&](const char *name,int index){
        auto *item=findUi(name);
        if(!item||!item->setProperty("currentIndex",index))return false;
        const bool ok=QMetaObject::invokeMethod(item,"activated",Qt::DirectConnection,Q_ARG(int,index));
        settle();return ok;
    };
    auto shot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    canvas->setTool("phenix.ink.pen");
    const auto authored=QJsonDocument::fromJson(R"json({
                      "presets":{
                        "Day":{"Line":{"label":"Line","rgb":[41,93,155]},"Paper":{"label":"Paper","rgb":[249,244,232]}},
                        "Night":{"Line":{"label":"Line","rgb":[201,197,245]},"Paper":{"label":"Paper","rgb":[45,49,58]}}},
                      "active":"Day","paper":{"slot":"Paper","fallback":[249,244,232]}
                    })json").object();
    if(!canvas->setDocumentPaint(authored.toVariantMap())||
       !canvas->selectNamedBrushColor("phenix.ink.pen","Line"))return 8;
    const auto document=canvas->documentPaint();
    const auto color=window->property("activeColorHex");
    auto inkUntouched=[&]{return canvas->documentPaint()==document &&
        window->property("activeColorHex")==color && canvas->tool()=="phenix.ink.pen";};
    settle();
    if(!check(chrome()=="#e6e9ef"&&completeFlavor("#dc8a78","#dce0e8")&&
              window->property("activePaletteName").toString()=="@system","fresh light shows all 26 Latte colors")||
       !invoke("appSettingsSidebarButton","clicked")||!shot("qt-appearance-latte"))return 8;
    appearance.setTestScheme(Qt::ColorScheme::Dark);settle();
    if(!check(chrome()=="#181825"&&completeFlavor("#f5e0dc","#11111b")&&inkUntouched(),
              "all 26 Mocha colors follow a live OS change without recoloring ink or document")||
       !shot("qt-appearance-mocha"))return 8;
    if(!invoke("notebooksActionsButton","clicked")||
       !invoke("moreNotebookActionsButton","clicked")||
       !invoke("notebookPalettesButton","clicked"))return 8;
    auto *name=findUi("paletteNameField");
    if(!name||!name->setProperty("text","Studio")||!invoke("duplicatePaletteButton","clicked"))return 8;
    const auto chosen=swatches();
    appearance.setTestScheme(Qt::ColorScheme::Light);settle();
    if(!check(chosen==swatches()&&window->property("activePaletteName").toString()=="Studio"&&chrome()=="#e6e9ef",
              "explicit swatch selection does not follow system changes or affect UI"))return 8;
    if(!invoke("editThemeVariants","clicked"))return 8;
    auto edit=[&](const char *value){
        auto *field=findUi("themeRole-surface");
        return field&&field->setProperty("text",value)&&invoke("themeRole-surface","textEdited");
    };
    if(!edit("#14171b")||!check(findUi("saveThemeVariants")&&!findUi("saveThemeVariants")->property("enabled").toBool(),
               "unreadable custom colors rejected")||
       !edit("#dbe5ed")||!select("themeVariantEditorMode",1)||!edit("#191f30")||
       !invoke("saveThemeVariants","clicked")||!check(chrome()=="#e6e9ef","theme-capable swatch palette does not opt in automatically")||
       !shot("qt-appearance-theme-variants")||
       !invoke("paletteManager","close")||!invoke("appSettingsSidebarButton","clicked")||
       !select("appAppearancePalette",1)||!check(chrome()=="#dbe5ed"&&chosen==swatches()&&inkUntouched(),
           "custom palette opt-in applies its light UI variant only")||
       !shot("qt-appearance-custom-light"))return 8;
    appearance.setTestScheme(Qt::ColorScheme::Dark);settle();
    if(!check(chrome()=="#191f30"&&chosen==swatches()&&inkUntouched()&&
       QSettings().value("ui/themePaletteName").toString()=="Studio"&&
       QSettings().value("ui/activePaletteName").toString()=="Studio"&&
       QSettings().value("ui/namedPalettes").toString().contains("#191f30"),
       "dark variant live switch, independent brush/document, and preferences stored")||
       !shot("qt-appearance-custom-dark"))return 8;
    {
        QQmlApplicationEngine reopened;
        if(!loadShell(reopened,appearance))return 8;
        settle();
        auto *root=reopened.rootObjects().first();
        auto *reopenedCanvas=root->findChild<CanvasItem *>("canvasSurface");
        if(!reopenedCanvas||!reopenedCanvas->open(QUrl::fromLocalFile(dir.filePath("appearance-reopen.canvas"))))return 8;
        settle();
        if(!check(root->property("uiSurface").value<QColor>().name()=="#191f30" &&
                  root->property("themePaletteName").toString()=="Studio" &&
                  root->property("activePaletteName").toString()=="Studio",
                  "app opt-in and explicit swatches reload"))return 8;
    }
    if(!select("appAppearancePalette",0)||
       !check(chrome()=="#181825"&&chosen==swatches(),"built-in UI restored without changing explicit swatches"))return 8;
    return 0;
}

// The tool sidebar in all its sizes.
int ShellTest::sidebar() {
    auto check=[](bool pass,const char *label) {
        std::fprintf(stderr,"Sidebar %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    auto point=[&](const char *name) {
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        return item&&item->isVisible()?item->mapToScene({item->width()/2,item->height()/2}):QPointF(-1,-1);
    };
    auto event=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
        static ulong time=2000;
        time+=type==QEvent::MouseButtonPress?500:32;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
          window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
    };
    auto pause=[](int ms){
        QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();
    };
    auto clickAt=[&](QPointF p){
        if(!QRectF(0,0,window->width(),window->height()).contains(p))return false;
        event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        event(QEvent::MouseMove,{window->width()/2.,window->height()/2.},Qt::NoButton,Qt::NoButton);
        settle();
        return true;
    };
    auto click=[&](const char *name){return clickAt(point(name));};
    auto paletteOption=[&](const char *selector,int index){
        auto *control=findUi(selector);
        if(!control)return false;
        QQmlExpression option(qmlContext(control),control,
            QStringLiteral("popup.contentItem.itemAtIndex(%1)").arg(index));
        auto *row=qobject_cast<QQuickItem*>(option.evaluate().value<QObject*>());
        return row&&row->isVisible()&&clickAt(row->mapToScene({row->width()/2,row->height()/2}));
    };
    auto image=[&](const char *name){return artifacts.isEmpty()||capture(name);};

    auto drag=[&](const char *which,qreal dx,int dwell=0,qreal expectedPreview=-1,
                  const char *capture=nullptr,qreal startFraction=.5) {
        auto *target=qobject_cast<QQuickItem*>(findUi(which));
        if(!target||!target->isVisible())return false;
        const auto from=target->mapToScene({target->width()/2.,target->height()*startFraction});
        if(from.x()<0)return false;
        const auto committed=window->property("sidebarExtent").toDouble();
        // Utility panels keep their old commit-only behavior;
        // tool columns preview the complete matching layout.
        const auto *panel=qobject_cast<QQuickItem*>(findUi("colorsSidebar"));
        if(panel&&!panel->isVisible())panel=nullptr;
        const auto panelWidth=panel?panel->width():0.;
        const auto panelVisible=panel&&panel->isVisible();
        bool stable=true;
        event(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
        for(int i=1;i<=5;++i){
            pause(8);
            event(QEvent::MouseMove,from+QPointF(dx*i/5.,0),Qt::NoButton,Qt::LeftButton);
            stable &= window->property("sidebarExtent").toDouble()==committed &&
                (!panel||(panel->width()==panelWidth&&panel->isVisible()==panelVisible));
        }
        if(dwell>0)pause(dwell);
        const auto *preview=qobject_cast<QQuickItem*>(findUi("sidebarSnapPreview"));
        const auto predicted=window->property("sidebarSnapWidth").toDouble();
        const auto rail=window->property("compactRailWidth").toDouble();
        const bool right=window->property("dockX").toDouble()>0.5;
        const auto edge=right?window->width()-rail-predicted:rail+predicted;
        const bool show=preview&&preview->isVisible()&&
            std::abs(preview->mapToScene({right?0.:preview->width(),0.}).x()-edge)<1.&&
            (expectedPreview<0||predicted==expectedPreview)&&(!capture||image(capture));
        event(QEvent::MouseButtonRelease,from+QPointF(dx,0),Qt::LeftButton,Qt::NoButton);
        settle();
        return stable&&show&&!visible("sidebarSnapPreview");
    };
    auto stop=[&](const char *mode) {
        const auto widths=window->property("sidebarLayouts").value<QJSValue>();
        for(int i=0;i<widths.property("length").toInt();++i){
            const auto variant=widths.property(i);
            if(variant.property("mode").toString()==QString::fromUtf8(mode))
                return variant.property("minimum").toNumber();
        }
        return -1.;
    };
    auto width=[&]{return window->property("sidebarExtent").toDouble();};
    auto state=[&](bool family,bool quick,bool full){
        const bool ok=visible("toolFamilyRail")==family&&visible("compactSettingsPanel")==quick&&
            visible("toolSettingsPanel")==full;
        if(!ok)std::fprintf(stderr,"Sidebar state: family %d quick %d full %d span %.1f\n",
            int(visible("toolFamilyRail")),int(visible("compactSettingsPanel")),int(visible("toolSettingsPanel")),width());
        return ok;
    };
    const auto markerOnDivider=[&](bool right) {
        auto *marker=qobject_cast<QQuickItem*>(findUi("sidebarWidthGripMarker"));
        auto *divider=qobject_cast<QQuickItem*>(findUi("sidebarCanvasDivider"));
        auto *target=qobject_cast<QQuickItem*>(findUi("sidebarWidthGrip"));
        if(!marker||!divider||!target||!marker->isVisible()||target->width()<12.||
           qAbs(target->height()-divider->height())>.5)return false;
        const auto border=divider->mapToScene(QPointF(right?0.:divider->width(),0.)).x();
        const auto visibleEdge=marker->mapToScene(QPointF(marker->width()/2.,0.)).x();
        return qAbs(border-visibleEdge)<.5&&marker->width()==12.;
    };
    canvas->setTool("phenix.ink.pen");
    settle();
    if(!check(visible("variantLabel-notebooksActionsButton")&&visible("variantLabel-allToolsButton"),
              "Notebook and Tools have visible rail labels"))return 8;
    auto fingerCaption=[&](const char *expected){
        const auto *label=findUi("variantLabel-fingerDrawButton");
        return label&&label->property("visible").toBool()&&!label->property("truncated").toBool()&&
            label->property("text").toString()==QString::fromUtf8(expected);
    };
    if(!check(!visible("firstDrawingTip")&&visible("viewportRotationLock")&&fingerCaption("Pan")&&
              click("fingerDrawButton")&&canvas->fingerDraw()&&fingerCaption("Draw")&&
              click("fingerDrawButton")&&!canvas->fingerDraw()&&fingerCaption("Pan"),
              "brush touch mode follows the saved toggle and no empty hint blocks the canvas"))return 8;
    if(!check(click("appSettingsSidebarButton")&&click("openDrawingTips")&&visible("drawingTips")&&
              image("qt-drawing-tips")&&click("tipsFingerDrawing")&&canvas->fingerDraw()&&fingerCaption("Draw")&&
              click("tipsFingerDrawing")&&!canvas->fingerDraw()&&invoke("appSettingsSidebar","close"),
              "Settings reopens the guide with the same live finger drawing switch"))return 8;
    // Tap uses a tool, hold also opens what is behind it.
    const auto hold=[&](const QString &name){
        const auto p=point(qPrintable(name));
        if(p.x()<0)return false;
        event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        pause(QGuiApplication::styleHints()->mousePressAndHoldInterval()+120);
        event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        event(QEvent::MouseMove,{window->width()/2.,window->height()/2.},Qt::NoButton,Qt::NoButton);
        settle();
        return true;
    };
    if(!check(state(false,false,false)&&click("dockTool-phenix.ink.eraser")&&
              canvas->tool()=="phenix.ink.eraser"&&state(false,false,false)&&click("dockTool-phenix.ink.pen")&&
              canvas->tool()=="phenix.ink.pen"&&state(false,false,false)&&
              click("dockTool-phenix.ink.pen")&&state(false,false,false),
              "while the sidebar is folded a tap only selects"))return 8;
    if(!check(hold("dockTool-phenix.ink.eraser")&&canvas->tool()=="phenix.ink.eraser"&&state(false,true,false)&&
              hold("dockTool-phenix.ink.pen")&&canvas->tool()=="phenix.ink.pen"&&
              state(true,false,false)&&image("qt-sidebar-two-columns"),
              "holding a tool opens its settings, holding a group its tools"))return 8;
    if(!check(click("familyTool-phenix.ink.pencil")&&canvas->tool()=="phenix.ink.pencil"&&state(true,false,false)&&
              click("dockTool-phenix.ink.eraser")&&canvas->tool()=="phenix.ink.eraser"&&state(false,true,false)&&
              click("dockTool-phenix.ink.pen")&&canvas->tool()=="phenix.ink.pencil"&&state(true,false,false),
              "an open sidebar follows the tapped item and Brushes returns to Graphite"))return 8;
    if(!check(click("dockTool-phenix.ink.pen")&&canvas->tool()=="phenix.ink.pencil"&&state(false,false,false)&&
              click("dockTool-phenix.ink.eraser")&&click("dockTool-phenix.ink.pen")&&
              canvas->tool()=="phenix.ink.pencil"&&state(false,false,false),
              "a tap on the item in use folds the sidebar, and it stays folded"))return 8;
    if(!check(hold("dockTool-phenix.geometry.construct.point")&&
              canvas->tool()=="phenix.geometry.construct.point"&&state(true,false,false)&&
              click("dockGeometryMode-draw")&&canvas->tool()=="phenix.geometry.construct.point"&&
              visible("familyTool-phenix.geometry.line-tool")&&!visible("familyTool-phenix.geometry.construct.point")&&
              click("dockGeometryMode-construct")&&!visible("familyTool-phenix.geometry.line-tool")&&
              click("familyTool-phenix.geometry.construct.line")&&
              canvas->tool()=="phenix.geometry.construct.line"&&click("dockTool-phenix.ink.eraser")&&
              click("dockTool-phenix.geometry.construct.point")&&
              canvas->tool()=="phenix.geometry.construct.line"&&state(true,false,false)&&
              click("dockTool-phenix.ink.pen")&&click("familyTool-phenix.ink.pen")&&state(true,false,false),
              "Geometry opens with its first tool and later recalls the selected Line"))return 8;
    if(!check(hold("familyTool-phenix.ink.pen")&&state(true,true,false)&&
              click("familyTool-phenix.ink.pencil")&&canvas->tool()=="phenix.ink.pencil"&&state(true,true,false)&&
              click("familyTool-phenix.ink.pencil")&&state(true,false,false)&&
              click("familyTool-phenix.ink.pen")&&state(true,false,false),
              "the same holds inside a group: hold for settings, tap to select or fold"))return 8;
    if(!check(markerOnDivider(false)&&!findUi("fullSettingsToggle")&&!findUi("collapseFullSettings"),
              "full-height divider is the only settings width control; blue cue stays flush"))return 8;
    const auto cue=[&]{
        auto *grip=findUi("sidebarWidthGrip");
        return grip?grip->property("cue").toString():QString();
    };
    if(!check(!findUi("sidebarFamilyGrip")&&!findUi("sidebarSettingsGrip")&&cue()=="both",
              "only the moving boundary has a grip; the two fixed dividers are plain"))return 8;
    const auto family=stop("family"),quick=stop("quick"),full=stop("full");
    if(!check(family>0&&quick>family&&full>quick,"declared detents increase by actual layout width"))return 8;
    if(!check(visible("sidebarStepArrow")&&click("sidebarWidthGrip")&&state(true,true,false)&&
              click("sidebarWidthGrip")&&state(true,false,true)&&click("sidebarWidthGrip")&&
              state(true,true,false)&&canvas->tool()=="phenix.ink.pen"&&
              click("dockTool-phenix.ink.pen")&&state(false,false,false)&&hold("dockTool-phenix.ink.pen")&&state(true,false,false),
              "tapping the divider steps through Quick and Full without changing the brush"))return 8;
    // A single held drag crosses both thresholds in both
    // directions. Each layout appears immediately while its
    // actual controls retain their declared width.
    const auto dragOrigin=point("sidebarWidthGrip");
    if(dragOrigin.x()<0)return 8;
    const auto tool=canvas->tool();
    auto duringDrag=[&](qreal span,bool showQuick,bool showFull){
        event(QEvent::MouseMove,dragOrigin+QPointF(span-family,0),Qt::NoButton,Qt::LeftButton);
        pause(30);
        auto *panel=findUi("dockSettingsContainer");
        const auto shown=window->property("displayedSidebarExtent").toDouble();
        return width()==family&&canvas->tool()==tool&&state(true,showQuick,showFull)&&
            shown==(showFull?full:showQuick?quick:family)&&
            (!showQuick&&!showFull||(panel&&std::abs(panel->property("width").toDouble()-(shown-family))<1.));
    };
    event(QEvent::MouseButtonPress,dragOrigin,Qt::LeftButton,Qt::LeftButton);
    if(!check(duringDrag(quick+2,true,false)&&
              duringDrag((quick+full)/2,true,false)&&
              duringDrag(full+2,false,true)&&
              duringDrag(full-2,false,true)&&
              duringDrag(full-13,true,false)&&
              duringDrag(quick-2,true,false)&&
              duringDrag(quick-13,false,false),
              "held drag swaps visible tool settings in both directions without stretching them"))return 8;
    event(QEvent::MouseButtonRelease,dragOrigin,Qt::LeftButton,Qt::NoButton);
    settle();
    if(!check(state(true,false,false)&&width()==family,
              "releasing the preview back at the start leaves the original layout"))return 8;
    const auto partialQuick=std::ceil((quick-family)*.62);
    if(!check(drag("sidebarWidthGrip",partialQuick,145,family)&&state(true,false,false)&&width()==family,
              "pause above midpoint still settles to the smaller fitting width")||
       !check(drag("sidebarWidthGrip",partialQuick,0,family,nullptr,.04)&&state(true,false,false)&&width()==family&&
              drag("sidebarWidthGrip",quick-family,0,quick,nullptr,.04)&&state(true,true,false)&&width()==quick&&
              image("qt-sidebar-compact-vertical"),
              "fast and slow drags at the same width stay put; crossing opens Quick"))return 8;
    canvas->setTool("phenix.ink.eraser");settle();
    const auto side=[&](const char *name){auto *item=findUi(name);return item&&item->property("visible").toBool();};
    if(!check(side("direct-radius")&&image("qt-sidebar-compact-eraser"),"eraser size is a direct slider in Quick"))return 8;
    canvas->setTool("phenix.ink.pen");settle();
    const auto partialFull=std::ceil((full-quick)*.54);
    if(!check(drag("sidebarWidthGrip",partialFull,145,quick)&&state(true,true,false)&&width()==quick,
              "a paused drag previews Quick without reflowing the sidebar")||
       !check(drag("sidebarWidthGrip",partialFull,0,quick,nullptr,.96)&&state(true,true,false)&&width()==quick&&
              drag("sidebarWidthGrip",full-quick,0,full,nullptr,.96)&&state(true,false,true)&&width()==full&&
              !visible("advancedSettingsHeading")&&visible("full-live-stroke")&&
              cue()=="left"&&image("qt-sidebar-full-settings"),"Full shows only the collapse direction"))return 8;
    const auto previousInk=window->property("activeColorHex");
    if(!check(window->property("activePaletteName").toString()=="@system"&&
              visible("full-swatch-color-25")&&!findUi("full-swatch-color-26")&&
              image("qt-inline-system-palette")&&click("full-color-palette-color")&&
              image("qt-inline-palette-menu")&&paletteOption("full-color-palette-color",5)&&
              window->property("activePaletteName").toString()=="@catppuccin/macchiato"&&
              visible("full-swatch-color-25")&&window->property("activeColorHex")==previousInk&&
              click("full-color-palette-color")&&paletteOption("full-color-palette-color",1)&&
              window->property("activePaletteName").toString()=="@system"&&
              window->property("activeColorHex")==previousInk,
              "inline menu switches entire palettes without recoloring the brush or leaving settings"))return 8;
    if(!check(drag("sidebarWidthGrip",-(full-family)+4,145,family,"qt-sidebar-snap-preview")&&state(true,false,false)&&width()==family,
              "shrink previews the tool picker and settles at the same stop")||
       !check(drag("sidebarWidthGrip",quick-family,145,quick)&&state(true,true,false)&&width()==quick,
              "a crossed detent stays open without release velocity"))return 8;
    if(!check(click("quick-color")&&visible("quickSettingsPopup")&&
              visible("preset-color-25")&&!findUi("preset-color-26")&&
              image("qt-quick-system-palette")&&click("paletteSelector")&&
              paletteOption("paletteSelector",5)&&
              window->property("activePaletteName").toString()=="@catppuccin/macchiato"&&
              window->property("activeColorHex")==previousInk&&
              click("paletteSelector")&&paletteOption("paletteSelector",1)&&
              invoke("quickSettingsPopup","close")&&state(true,true,false),
              "compact color menu previews and selects the same full palette"))return 8;
    const auto activeColor=[&]{
        QQmlExpression expr(qmlContext(window),window,QStringLiteral("JSON.stringify(activeColor)"));
        return expr.evaluate().toString();
    };
    auto showColorCardChip=[&](const char *name){
        auto *scroll=findUi("colorsPaletteScroll");
        auto *flick=scroll?qobject_cast<QQuickItem*>(scroll->property("contentItem").value<QObject*>()):nullptr;
        if(!flick)return false;
        const auto local=flick->mapFromScene(point(name));
        if(local.y()>=flick->height()||local.y()<0){
            const auto y=flick->property("contentY").toDouble();
            const auto max=std::max(0.,flick->property("contentHeight").toDouble()-flick->height());
            flick->setProperty("contentY",std::clamp(y+local.y()-flick->height()/2,0.,max));
            settle();
        }
        return flick->contains(flick->mapFromScene(point(name)));
    };
    const auto colorBefore=activeColor();
    if(!check(click("colorsSidebarButton")&&visible("colorsSidebar")&&canvas->tool()=="phenix.ink.pen"&&
              visible("sidebar-palette-color-2-0")&&visible("sidebar-palette-color-2-11")&&
              point("sidebar-palette-color-2-11").y()>point("sidebar-palette-color-2-0").y()&&
              click("sidebar-palette-select-2")&&
              visible("sidebar-palette-color-3-25")&&visible("sidebar-palette-color-4-25")&&
              visible("sidebar-palette-color-5-25")&&visible("sidebar-palette-color-6-25")&&
              !findUi("sidebar-palette-color-5-26")&&
              window->property("activePaletteName").toString()=="Review swatches"&&
              activeColor()==colorBefore&&image("qt-sidebar-colors")&&
              click("sidebar-palette-select-0")&&window->property("activePaletteName").toString().isEmpty()&&
              showColorCardChip("sidebar-palette-color-2-11")&&
              click("sidebar-palette-color-2-11")&&activeColor()=="[240,198,198]"&&
              window->property("activePaletteName").toString()=="Review swatches",
              "Palette cards wrap every chip; headers select a collection without painting; chips set the tool color"))return 8;
    const auto wideColors=width(),compactColors=stop("utility");
    if(!check(wideColors>compactColors&&
              drag("sidebarWidthGrip",(compactColors-wideColors),145,compactColors)&&
              visible("colorsSidebar")&&width()==compactColors&&
              drag("sidebarWidthGrip",wideColors-compactColors,145,wideColors)&&width()==wideColors,
              "utility panels also keep their original width until release"))return 8;
    if(!check(click("sidebarManageSwatches")&&visible("paletteManager")&&
              canvas->tool()=="phenix.ink.pen"&&image("qt-sidebar-manage-swatches")&&invoke("paletteManager","close")&&
              state(true,true,false),"Colors and its editor do not change tools or discard the sidebar size"))return 8;
    if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
    settle();
    if(!check(markerOnDivider(true),"right resize marker mirrors exactly to the border"))return 8;
    if(!check(drag("sidebarWidthGrip",-((full-quick)+4))&&state(true,false,true)&&width()==full&&
              cue()=="right"&&image("qt-sidebar-right-full"),"right-edge resize and collapse cue mirror"))return 8;
    // Deliver fingers through Qt's platform input path.
    // This is not a QML click or synthesized mouse drag.
    const auto *touch=new QPointingDevice("Sidebar test touch",7899,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,QString(),
        QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(touch);
    auto touchEvent=[&](QEventPoint::State state,QPointF p) {
        static ulong time=8000;
        QWindowSystemInterface::TouchPoint contact;
        contact.id=1;
        contact.area=QRectF(QPointF(window->mapToGlobal(p.toPoint()))-QPointF(3,3),QSizeF(6,6));
        contact.normalPosition={p.x()/window->width(),p.y()/window->height()};
        contact.pressure=state==QEventPoint::State::Released?0.:1.;
        contact.state=state;
        return QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=32,touch,{contact});
    };
    auto *fullHeightGrip=qobject_cast<QQuickItem*>(findUi("sidebarWidthGrip"));
    if(!fullHeightGrip)return 8;
    const auto from=fullHeightGrip->mapToScene({fullHeightGrip->width()/2.,fullHeightGrip->height()*.94});
    if(!touchEvent(QEventPoint::State::Pressed,from))return 8;
    for(int i=1;i<=5;++i){
        pause(16);
        touchEvent(QEventPoint::State::Updated,from+QPointF((full-family-7)*i/5.,0));
    }
    touchEvent(QEventPoint::State::Released,from+QPointF(full-family-7,0));
    settle();
    if(!check(state(true,false,false)&&width()==family,"real Qt touch input folds Full and Quick from below the marker"))return 8;

    if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
    QQmlExpression reveal(qmlContext(window),window,QStringLiteral("(requestSidebar('full'),syncToolSettings())"));
    reveal.evaluate();settle();
    auto *scroll=qobject_cast<QQuickItem*>(findUi("fullSettingsScroll"));
    auto *viewport=scroll?scroll->property("contentItem").value<QQuickItem*>():nullptr;
    if(!check(!reveal.hasError()&&viewport&&viewport->height()>260&&
              viewport->property("contentHeight").toDouble()>viewport->height()&&
              !findUi("inspectorScrollbar"),"sidebar can overflow without a scrollbar"))return 8;
    const auto availableBottom=[&]{
        return viewport->mapToScene({0.,viewport->height()}).y();
    };
    const auto bottom=availableBottom();
    if(!check(window->height()-bottom<30.,"full settings reaches ordinary bottom padding"))return 8;
    canvas->setSystemBottomInsetPixels(qRound(32.*window->devicePixelRatio()));settle();
    if(!check(std::abs(availableBottom()-(bottom-32.))<1.,"native bottom inset reserves only the measured space"))return 8;
    canvas->setSystemBottomInsetPixels(0);settle();
    // Android's status bar becomes window padding.
    window->setProperty("topPadding",40.);settle();
    if(!check(std::abs(availableBottom()-bottom)<1.,"a status bar does not push the sidebar off screen"))return 8;
    window->setProperty("topPadding",0.);settle();
    const auto origin=viewport->property("originY").toDouble();
    auto offset=[&]{return viewport->property("contentY").toDouble()-origin;};
    const auto start=viewport->mapToScene({8.,viewport->height()-50});
    const QPointF delta(0,-205);
    if(!touchEvent(QEventPoint::State::Pressed,start))return 8;
    for(int i=1;i<=5;++i){
        pause(14);touchEvent(QEventPoint::State::Updated,start+delta*i/5.);
    }
    touchEvent(QEventPoint::State::Released,start+delta);settle();
    if(!check(offset()>70,"finger drag scrolls full settings"))return 8;
    QMetaObject::invokeMethod(viewport,"cancelFlick");
    viewport->setProperty("contentY",origin);settle();

    const auto *pen=new QPointingDevice("Sidebar test pen",7900,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,
        1,1,QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(pen);
    auto tablet=[&](QPointF p,bool pressed){
        static ulong time=12000;
        QWindowSystemInterface::handleTabletEvent(window,time+=20,pen,p,
            QPointF(window->mapToGlobal(p.toPoint())),pressed?Qt::LeftButton:Qt::NoButton,
            pressed?.35:0.,0,0,0.,0.,0);
        QWindowSystemInterface::flushWindowSystemEvents();
    };
    tablet(start,true);
    for(int i=1;i<=6;++i){pause(18);tablet(start+delta*i/6.,true);}
    tablet(start+delta,false);settle();
    if(!check(offset()>70,"native pen drag scrolls full settings"))return 8;
    viewport->setProperty("contentY",origin);settle();

    auto widthValue=[&]{return canvas->menu(canvas->tool()).value("panel").toMap()
        .value("values").toMap().value("width").toDouble();};
    if(!check(!findUi("full-value-width")&&click("full-tick-width-5")&&
              qAbs(widthValue()-7.)<1e-6&&qAbs(offset())<1.&&
              !visible("quickSettingsPopup")&&image("qt-sidebar-inline-presets"),
              "tap the inline tick to choose 7 without scrolling or opening a menu"))return 8;
    const auto frame=window->grabWindow();
    const auto s=frame.devicePixelRatio();
    const auto headerX=viewport->mapToScene({140.,0.}).x();
    if(!check(!frame.isNull()&&frame.pixelColor(qRound(headerX*s),qRound(2*s))==
              window->property("uiSurface").value<QColor>(),
              "scrolled sliders do not overpaint the fixed header"))return 8;
    const auto slider=point("full-slider-width");
    const auto oldTick=point("full-tick-width-5");
    const auto newTick=point("full-tick-width-7");
    if(slider.x()<0||oldTick.x()<0||newTick.x()<=oldTick.x())return 8;
    const QPointF slideFrom(oldTick.x(),slider.y()),slideTo(newTick.x(),slider.y());
    tablet(slideFrom,true);
    for(int i=1;i<=5;++i){pause(15);tablet(slideFrom+(slideTo-slideFrom)*i/5.,true);}
    tablet(slideTo,false);settle();
    if(!check(qAbs(widthValue()-16.)<1e-6&&qAbs(offset())<1.,
              "horizontal pen drag adjusts the slider without scrolling the panel")){
        qWarning()<<"Sidebar width and vertical scroll offset"<<widthValue()<<offset();
        return 8;
    }
    // Android may synthesize a mouse sequence when a pen
    // event hits a Qt control. The fallback must accept a
    // vertical drag without changing ordinary taps/sliders.
    if(!scroll->setProperty("penMouseFallback",true))return 8;
    const auto fromControl=point("full-swatch-color-3");
    if(!check(viewport->contains(viewport->mapFromScene(fromControl)),
              "a color button is visible within the settings viewport"))return 8;
    const auto colorValue=[&]{
        return canvas->menu(canvas->tool()).value("panel").toMap()
            .value("values").toMap().value("color");
    };
    const auto beforeColor=colorValue();
    event(QEvent::MouseButtonPress,fromControl,Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=5;++i){
        pause(15);
        event(QEvent::MouseMove,fromControl+QPointF(0,-100.*i/5.),
              Qt::NoButton,Qt::LeftButton);
    }
    event(QEvent::MouseButtonRelease,fromControl+QPointF(0,-100.),Qt::LeftButton,Qt::NoButton);settle();
    if(!check(offset()>50.&&colorValue()==beforeColor,
              "vertical stylus-to-mouse drag scrolls over a color button without selecting it")){
        qWarning()<<"Sidebar fallback scroll and swatch values"<<offset()<<beforeColor<<colorValue();
        return 8;
    }
    // Begin on the canvas half of the edge target: this must resize, not ink.
    const auto fromPen=fullHeightGrip->mapToScene({fullHeightGrip->width()/2.+3.,fullHeightGrip->height()*.08});
    const QPointF penDelta(quick-full,0.);
    tablet(fromPen,true);
    for(int i=1;i<=5;++i){
        pause(15);tablet(fromPen+penDelta*i/5.,true);
        if(width()!=full||!visible("sidebarSnapPreview"))return 8;
    }
    tablet(fromPen+penDelta,false);settle();
    if(!check(state(true,true,false)&&width()==quick,
              "native pen near the top previews and folds settings through the divider"))return 8;
    QQmlExpression choosePalette(qmlContext(window),window,
        QStringLiteral("selectSwatchPalette('@catppuccin/macchiato'); requestSidebar('rail'); syncToolSettings()"));
    choosePalette.evaluate();
    if(choosePalette.hasError())return 8;
    // Use the real wheel input even on a compact desktop viewport.
    window->resize(760,520);settle();
    const auto openWheel=[&]{
        const bool ok=canvas->requestToolPopup({window->width()/2.,window->height()/2.});
        settle();
        return ok&&visible("radialQuickSettings");
    };
    if(!openWheel())return 8;
    auto *wheel=findUi("radialQuickSettings");
    auto *wheelInput=qobject_cast<QQuickItem*>(findUi("radialSectorInput"));
    if(!wheel||!wheelInput)return 8;
    auto evalWheel=[&](const QString &code){
        QQmlExpression expr(qmlContext(wheel),wheel,code);
        return expr.evaluate();
    };
    auto atAngle=[&](double angle,double radius){
        const auto theta=qDegreesToRadians(angle-90.);
        const auto center=wheel->property("center").toDouble();
        const auto scale=wheel->property("wheelScale").toDouble();
        return wheelInput->mapToScene({(center+radius*std::cos(theta))*scale,
                                       (center+radius*std::sin(theta))*scale});
    };
    const auto hub=atAngle(0.,0.);
    const auto isQuick=[&]{return wheel->property("page").toInt()==0;};
    const auto palette=[&]{return wheel->property("paletteOpen").toBool();};
    auto ringPoint=[&](const QString &key,const QString &items=QStringLiteral("paletteItems")){
        const auto item=items+QStringLiteral(".find(s=>s.key==='%1')").arg(key);
        return atAngle(evalWheel(item+QStringLiteral(".mid")).toDouble(),
                       evalWheel(item+QStringLiteral(".inner+ringThickness/2")).toDouble());
    };
    auto press=[&](QPointF pos){event(QEvent::MouseButtonPress,pos,Qt::LeftButton,Qt::LeftButton);};
    auto move=[&](QPointF pos){event(QEvent::MouseMove,pos,Qt::NoButton,Qt::LeftButton);};
    auto lift=[&](QPointF pos){event(QEvent::MouseButtonRelease,pos,Qt::LeftButton,Qt::NoButton);settle();};
    const auto colorBeforeWheel=window->property("activeColorHex");
    if(!check(isQuick()&&palette()&&evalWheel(QStringLiteral(
            "paletteItems.length===28 && swatches.length===26 &&"
            "paletteItems.every(s=>{const t=(s.mid-90)*Math.PI/180,r=(s.inner+s.outer)/2;"
            "return currentHit(polarPosition(Math.cos(t)*r,Math.sin(t)*r))?.key===s.key})")).toBool()&&
              image("qt-radial-palette-first"),
              "the whole palette is immediately available in Quick Settings"))return 8;
    const auto *hubStroke=findUi("radialLiveStroke");
    if(!check(hubStroke&&hubStroke->property("renderedPreview").toBool()&&
              !hubStroke->property("showFrame").toBool()&&!hubStroke->property("showFitMarker").toBool(),
              "the hub keeps a rendered live stroke without a frame or fit marker"))return 8;
    press(hub);
    if(!check(isQuick()&&palette(),"touch-down in the hub does not switch modes"))return 8;
    lift(hub);
    if(!check(!isQuick()&&!palette()&&image("qt-radial-explicit-tools"),
              "a deliberate center tap switches to Tools"))return 8;
    const auto wheelTool=canvas->tool();
    // Snapping is offered only while the pen follows guides.
    if(!check(canvas->setParameter(wheelTool,"follow_guides",true)&&
              QMetaObject::invokeMethod(wheel,"refreshControls",Q_ARG(QVariant,wheelTool))&&(settle(),true),
              "pen follows guides"))return 8;
    const auto compactScale=wheel->property("wheelScale").toDouble();
    const auto tapGeometry=[&](const QString &nodeId,int depth){
        const auto entry=QStringLiteral("rings[%1].find(e=>e.node.id==='%2')").arg(depth).arg(nodeId);
        const auto mid=evalWheel(entry+QStringLiteral("?.mid ?? -999")).toDouble();
        const auto radius=evalWheel(entry+QStringLiteral(" ? (%1.inner+%1.outer)/2 : 0").arg(entry)).toDouble();
        return radius>0.&&mid!=-999.&&clickAt(atAngle(mid,radius));
    };
    if(!check(wheel->property("navigationDepth").toInt()==2&&
              visible("radialLabel-group:phenix.geometry.tools")&&
              tapGeometry("group:phenix.geometry.tools",0)&&
              visible("radialLabel-phenix.geometry.construct.point")&&
              tapGeometry("group:phenix.geometry.tools:switch-draw",1)&&
              visible("radialLabel-phenix.geometry.line-tool")&&
              !visible("radialLabel-phenix.geometry.construct.point")&&
              wheel->property("page").toInt()==2&&canvas->tool()==wheelTool&&
              wheel->property("wheelScale").toDouble()==compactScale&&
              image("qt-radial-geometry-draw")&&
              tapGeometry("group:phenix.geometry.tools:switch-construct",1)&&
              visible("radialLabel-phenix.geometry.construct.point")&&
              image("qt-radial-geometry-construct")&&
              clickAt(hub)&&isQuick()&&clickAt(hub)&&!isQuick(),
              "Geometry switches modes inside the same two radial bands at 760x520"))return 8;
    press(hub);move(atAngle(120.,36.));move(hub);lift(hub);
    if(!check(!isQuick()&&!palette()&&clickAt(hub)&&isQuick()&&palette(),
              "a hub drag stays in Tools; another tap returns to Quick Settings"))return 8;
    const auto choiceAngle=evalWheel(QStringLiteral(
        "sectors.find(s=>s.parameter.key==='snap_property').mid")).toDouble();
    const auto choice=atAngle(choiceAngle,(wheel->property("innerRadius").toDouble()+
                                           wheel->property("outerRadius").toDouble())/2.);
    if(!check(clickAt(choice)&&isQuick()&&!palette()&&
              evalWheel(QStringLiteral("outerChoiceItems.length===3")).toBool()&&
              image("qt-radial-option-replaces-palette"),
              "a multi-option setting temporarily takes the outer ring"))return 8;
    press(ringPoint("choice-1","outerChoiceItems"));move(hub);lift(hub);
    if(!check(isQuick()&&palette()&&window->property("activeColorHex")==colorBeforeWheel&&clickAt(choice)&&!palette(),
              "returning to the hub restores the palette without switching modes"))return 8;
    const auto choiceTarget=ringPoint("choice-1","outerChoiceItems");
    const auto choiceValue=evalWheel(QStringLiteral("outerChoiceItems[1].value"));
    press(hub);move(choiceTarget);
    if(!check(isQuick()&&!palette(),"a drag can also start in the hub with options already open"))return 8;
    lift(choiceTarget);
    if(!check(isQuick()&&palette()&&canvas->menu(canvas->tool()).value("panel").toMap()
              .value("values").toMap().value("snap_property")==choiceValue,
              "choosing from the outer ring commits the option and restores the palette"))return 8;
    const auto lastSwatch=ringPoint("swatch-25");
    press(hub);move(lastSwatch);
    if(!check(isQuick()&&palette()&&window->property("activeColorHex")==colorBeforeWheel,
              "dragging outward from the hub previews color without switching or committing"))return 8;
    lift(lastSwatch);
    if(!check(!visible("radialQuickSettings")&&window->property("activeColorHex").toString()=="#181926",
              "a center-to-ring drag selects the last swatch on release"))return 8;
    if(!check(openWheel()&&palette()&&clickAt(ringPoint("menu"))&&visible("quickSettingsPopup")&&
              visible("paletteSelector")&&!visible("radialQuickSettings"),
              "the radial Palette wedge opens the shared palette menu"))return 8;

    // Groups hold whatever was put in.
    const QString marker="phenix.ink.highlighter",rubber="phenix.ink.eraser";
    window->resize(1100,900);
    invoke("toolLibraryPopup","close");
    canvas->setTool("phenix.ink.pen");
    settle();
    if(!check(hold("dockTool-phenix.ink.eraser")&&click("dockTool-phenix.ink.eraser")&&state(false,false,false),
              "a single tool folds its settings again"))return 8;
    auto entries=[&]{return QSettings().value("ui/sidebar").toString();};
    auto shellCall=[&](const QString &code){
        QQmlExpression call(qmlContext(window),window,code);call.evaluate();settle();
        return !call.hasError();
    };
    if(!check(shellCall("openLibrary(addSidebarGroup())")&&visible("sidebarGroupName")&&
              invoke("library-pin-phenix.ink.highlighter","clicked")&&invoke("library-pin-phenix.ink.eraser","clicked")&&
              findUi("sidebarGroupName")->setProperty("text","Marking")&&invoke("sidebarGroupName","editingFinished")&&
              image("qt-sidebar-group-tools")&&
              entries().contains(R"("tools":["phenix.ink.highlighter","phenix.ink.eraser"])")&&entries().contains("Marking"),
              "any tools can go into a named group of one's own"))return 8;
    invoke("toolLibraryPopup","close");
    if(!check(hold("dockTool-phenix.ink.highlighter")&&state(true,false,false)&&
              findUi("dockTool-phenix.ink.highlighter")->property("label").toString()=="Marking"&&
              click("familyTool-phenix.ink.eraser")&&canvas->tool()==rubber&&state(true,false,false)&&
              image("qt-sidebar-own-group")&&
              click("familyTool-phenix.ink.highlighter")&&canvas->tool()==marker,
              "the group shows its tools and stays open while switching between them"))return 8;
    if(!check(shellCall("sidebarEditor.open()")&&visible("sidebarEditorPanel")&&image("qt-sidebar-arrange"),
              "the sidebar has a place to arrange it"))return 8;
    const auto group=entries().section(R"("id":"custom-)",1).section('"',0,0);
    if(auto *list=findUi("sidebarEntryList"))
        QMetaObject::invokeMethod(list,"positionViewAtEnd",Qt::DirectConnection);
    settle();
    const auto grip=point(qPrintable("sidebarEntryGrip-custom-"+group+":phenix.ink.eraser"));
    const auto end=point(qPrintable("sidebarEntry-end:custom-"+group));
    if(!check(grip.x()>0&&end.x()>0,"grips are visible"))return 8;
    event(QEvent::MouseButtonPress,grip,Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=6;++i){pause(20);event(QEvent::MouseMove,grip+QPointF(0,(end.y()-grip.y())*i/6.),Qt::NoButton,Qt::LeftButton);}
    pause(150);
    if(!check(image("qt-sidebar-arrange-drag"),"drag preview"))return 8;
    event(QEvent::MouseButtonRelease,QPointF(grip.x(),end.y()),Qt::LeftButton,Qt::NoButton);
    settle();
    if(!check(entries().contains(R"("tools":["phenix.ink.highlighter"])"),"dragging a tool past the end of a group takes it out"))return 8;
    invoke("sidebarEditorPanel","close");

    // The same in the sidebar itself while the tools are open.
    if(!check(shellCall("arrangeSidebar(['phenix.ink.pen','phenix.ink.eraser','phenix.ink.highlighter',"
                        "{id:'geometry',tag:'geometry'}]);openLibrary()"),"sidebar with single tools"))return 8;
    const QString penTile="dockTool-phenix.ink.pen",eraser="dockTool-phenix.ink.eraser",highlighter="dockTool-phenix.ink.highlighter",
        geometry="dockTool-phenix.geometry.construct.point";
    QString action;
    // `off` is measured from the middle of the target, in parts of an item.
    const auto carry=[&](const QString &source,const QString &target,double off,const char *shot,int holding=0,bool finish=true){
        const auto start=point(qPrintable(source));
        const auto *on=qobject_cast<QQuickItem*>(findUi(qPrintable(target)));
        if(start.x()<0||!on)return false;
        const auto end=point(qPrintable(target))+QPointF(0,(on->height()+2)*off);
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        if(holding)pause(holding);
        for(int i=1;i<=8;++i){pause(16);event(QEvent::MouseMove,start+(end-start)*i/8.,Qt::NoButton,Qt::LeftButton);}
        pause(60);
        const bool shown=image(shot)&&visible("dockDragCard");
        action=findUi("dockDragAction")->property("text").toString();
        if(!finish)QMetaObject::invokeMethod(findUi("toolLibraryPopup"),"close");
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        pause(60);settle();
        return shown;
    };
    if(!check(carry(highlighter,penTile,-.4,"qt-sidebar-drag-move")&&action=="Move here"&&
              entries().startsWith(R"(["phenix.ink.highlighter","phenix.ink.pen","phenix.ink.eraser",{)")&&
              visible("toolLibraryPopup"),
              "dragging between two items moves a tool and keeps the tools open"))return 8;
    if(!check(carry(eraser,penTile,.1,"qt-sidebar-drag-group")&&action=="Group with Ink pen"&&
              entries().contains(R"("tools":["phenix.ink.pen","phenix.ink.eraser"])")&&
              visible("sidebarGroupName")&&visible("familyTool-phenix.ink.eraser")&&image("qt-sidebar-dropped-group"),
              "dropping a tool on another makes a group, opens it and offers its name"))return 8;
    if(!check(carry(highlighter,"familyTool-phenix.ink.eraser",.4,"qt-sidebar-drag-across")&&action=="Move here"&&!visible("dockDragCard")&&
              entries().contains(R"("tools":["phenix.ink.pen","phenix.ink.eraser","phenix.ink.highlighter"])"),
              "a tool moves from the sidebar to a place in the open group"))return 8;
    if(!check(carry("familyTool-phenix.ink.pen",geometry,-.4,"qt-sidebar-drag-back")&&
              entries().contains(R"("tools":["phenix.ink.eraser","phenix.ink.highlighter"]},"phenix.ink.pen",{"id":"geometry")"),
              "and from the group to a place in the sidebar"))return 8;
    if(!check(carry(eraser,geometry,0,"qt-sidebar-drag-nest")&&action=="Add to Geometry"&&
              entries().startsWith(R"(["phenix.ink.pen",{"id":"geometry","name":"Geometry","tools":[)")&&entries().contains(R"("name":"My tools")"),
              "a group goes into another group"))return 8;
    // The first tile of a group leads back and takes things out.
    if(!check(click("leaveDockGroup")&&visible("familyTool-phenix.geometry.construct.line")&&click("leaveDockGroup")&&
              !visible("toolFamilyRail")&&hold(geometry)&&visible("familyTool-phenix.geometry.construct.line")&&
              visible(qPrintable(penTile))&&image("qt-sidebar-inside-group"),
              "holding a group while arranging opens it next to the sidebar"))return 8;
    // Too many to fit: the group scrolls, and holding lifts an item.
    auto *rail=qobject_cast<QQuickItem*>(findUi("toolFamilyRail"));
    auto *railView=rail?rail->property("contentItem").value<QQuickItem*>():nullptr;
    const auto lowest=railView?railView->property("contentHeight").toDouble()-railView->height():0.;
    if(!check(lowest>58&&railView->property("interactive").toBool(),"a long group scrolls"))return 8;
    const auto showLast=[&]{
        railView->setProperty("contentY",qMax(0.,railView->property("contentHeight").toDouble()-railView->height()));settle();return true;
    };
    const int held=QGuiApplication::styleHints()->mousePressAndHoldInterval()+120;
    const QString inner="familyTool-phenix.ink.eraser";
    showLast();
    const auto unmoved=entries();
    if(!check(carry(inner,inner,-1.4,"qt-sidebar-held-lift",held)&&
              entries()!=unmoved&&entries().count(R"("id":)")==2&&!entries().endsWith(R"(]}]}])"),
              "a held item moves within a long group"))return 8;
    showLast();
    if(!check(hold(inner)&&visible("familyTool-phenix.ink.highlighter")&&!visible("familyTool-phenix.geometry.construct.line"),
              "groups in groups open the same way"))return 8;
    if(!check(carry(inner,"leaveDockGroup",0,"qt-sidebar-drag-out")&&action=="Take out of My tools"&&
              entries().contains(R"("tools":["phenix.ink.highlighter"]},"phenix.ink.eraser",)")&&
              click("leaveDockGroup")&&findUi(qPrintable(inner))&&click("leaveDockGroup")&&!visible("toolFamilyRail"),
              "dropping a tool on the way back moves it to the outer group"))return 8;
    const auto settled=entries();
    if(!check(carry(penTile,geometry,.4,"qt-sidebar-drag-cancel",0,false)&&entries()==settled,
              "closing the tools gives up a drag"))return 8;
    // A group that is a tag has all of its tools, whatever else is done with them.
    if(!check(shellCall("arrangeSidebar(JSON.parse(canvas.defaultSidebar()));openLibrary('brushes')")&&
              carry("familyTool-phenix.ink.pencil",eraser,.4,"qt-sidebar-drag-copy")&&action=="Add here"&&
              entries()==R"([{"id":"brushes","name":"Brushes","tag":"brush"},"phenix.ink.eraser","phenix.ink.pencil"])"&&
              click("leaveDockGroup")&&click("tool-tag-geometry")&&invoke("pinTagGroup","clicked")&&visible(qPrintable(geometry))&&
              entries().endsWith(R"(,"tag":"geometry"}])")&&image("qt-sidebar-tag-group")&&
              invoke("pinTagGroup","clicked")&&!entries().contains("geometry"),
              "everything with a tag can be added as one group"))return 8;
    invoke("toolLibraryPopup","close");
    // Using nested groups: hold goes one level deeper, tap selects.
    if(!check(shellCall("arrangeSidebar([{id:'guides',name:'Guides',tools:['point','line','ray','infinite-line','angle','ellipse','arc','rectangle',"
                        "'parallelogram','polygon','oval'].map(id=>'phenix.geometry.construct.'+id)"
                        ".concat({id:'marks',name:'Marks',tools:['phenix.ink.pen','phenix.ink.highlighter']})}])"),"nested groups"))return 8;
    canvas->setTool("phenix.geometry.construct.point");settle();
    shellCall("sidebarNavigation.fold()");
    if(!check(state(false,false,false)&&hold(geometry)&&state(true,false,false)&&showLast()&&
              click("familyTool-phenix.ink.pen")&&canvas->tool()=="phenix.ink.pen"&&state(true,false,false)&&
              visible("familyTool-phenix.geometry.construct.point")&&!visible("leaveDockGroup")&&
              hold("familyTool-phenix.ink.pen")&&visible("leaveDockGroup")&&railView->property("contentY").toDouble()==0.&&!visible("familyTool-phenix.geometry.construct.point")&&
              click("familyTool-phenix.ink.highlighter")&&canvas->tool()==marker&&image("qt-sidebar-nested-group")&&
              hold("familyTool-phenix.ink.highlighter")&&state(true,true,false)&&
              click("leaveDockGroup")&&visible("familyTool-phenix.geometry.construct.point")&&
              click(qPrintable(geometry))&&state(false,false,false)&&canvas->tool()==marker,
              "groups in groups open one level at a time"))return 8;
    return 0;
}

// Tool menus and resources.
int ShellTest::menus() {
    const bool resourceTest=args.contains("--resources-test");
    auto check=[](bool ok,const char *label){
        std::fprintf(stderr,"Menus %s: %s\n",label,ok?"PASS":"FAIL");return ok;
    };
    auto point=[&](const char *name){
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        if(!item||!item->isVisible()){
            std::fprintf(stderr,"Menus control unavailable: %s\n",name);
            return QPointF(-1,-1);
        }
        auto center=[&]{return item->mapToScene(QPointF(item->width()/2,item->height()/2));};
        // The scroll area now includes frame and import actions;
        // a visible delegate may still be clipped below the screen.
        for(auto *ancestor=item->parentItem();ancestor;ancestor=ancestor->parentItem()){
            if(!ancestor->clip()||!ancestor->property("contentY").isValid())continue;
            const auto at=ancestor->mapFromScene(center());
            if(!ancestor->contains(at)){
                const auto y=ancestor->property("contentY").toDouble();
                const auto min=ancestor->property("originY").toDouble();
                const auto max=min+std::max(0.,ancestor->property("contentHeight").toDouble()-ancestor->height());
                ancestor->setProperty("contentY",std::clamp(y+at.y()-ancestor->height()/2.,min,max));
                settle();
            }
            if(!ancestor->contains(ancestor->mapFromScene(center()))){
                std::fprintf(stderr,"Menus control remains outside its scroll viewport: %s\n",name);
                return QPointF(-1,-1);
            }
        }
        return center();
    };
    auto event=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
        static ulong time=2000;
        time+=32;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
          window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
    };
    auto click=[&](const char *name){
        settle();
        const auto p=point(name);
        if(p.x()<0)return false;
        event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
        settle();
        return true;
    };
    auto drag=[&](QPointF start,QPointF end){
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        for(int i=1;i<=8;++i)
            event(QEvent::MouseMove,start+(end-start)*(i/8.),Qt::NoButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        settle();
    };
    auto attached=[&](const char *name,bool right){
        auto *dock=qobject_cast<QQuickItem*>(findUi("anchoredDock"));
        auto *panel=qobject_cast<QQuickItem*>(findUi(name));
        if(!dock||!panel||!panel->isVisible())return false;
        bool child=false;
        for(auto *parent=panel->parentItem();parent;parent=parent->parentItem())
            if(parent==dock){child=true;break;}
        const auto local=panel->mapToItem(dock,QPointF());
        const auto gutter=0.;
        return child&&local.x()>=0&&local.x()+panel->width()<=dock->width()+1&&
            qAbs((right?local.x():local.x()+panel->width())-(right?gutter:dock->width()-gutter))<1;
    };
    auto image=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    if(resourceTest){
        appearance.setTestScheme(Qt::ColorScheme::Dark);
        if(!canvas->open(QUrl::fromLocalFile(dir.filePath("resources-review.canvas"))))return 8;
        settle();
        auto findResources=[&](auto &&self,QQuickItem *item)->MediaFrameRuntime*{
            if(auto *found=item->findChild<MediaFrameRuntime *>("mediaFrameRuntime",Qt::FindDirectChildrenOnly))return found;
            for(auto *child:item->childItems())if(auto *result=self(self,child))return result;
            return nullptr;
        };
        auto *resources=findResources(findResources,window->contentItem());
        QImage sample(72,52,QImage::Format_ARGB32_Premultiplied);
        sample.fill(QColor("#779fba"));
        const auto source=dir.filePath("Palette sample.payload");
        if(!check(resources!=nullptr,"the real notebook resource runtime is loaded")||
           !check(sample.save(source,"PNG"),"create an image for resource testing")||
           !check(resources->addResourceSource(QVariantMap{{"kind","file"},{"url",QUrl::fromLocalFile(source)}}),
                  "save an image in Resources without placing it")){
            std::fprintf(stderr,"Resource fixture: canvas error '%s', diag %d, editing busy %d\n",
                qPrintable(canvas->error()),canvas->diagnosticRecording(),canvas->extensionEditingBusy());
            return 8;
        }
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        if(!check(!resources->resourceBusy()&&QFile::remove(source)&&
                  resources->addResourceLink("https://example.com/notes")&&resources->resources().size()==2&&
                  click("notebooksActionsButton")&&click("moreNotebookActionsButton")&&click("notebookResourcesTab")&&visible("resourceSearch"),
                  "resource rows include saved files and separate links"))return 8;
        const auto imageEntry=resources->resources().at(1).toMap();
        if(!check(imageEntry.value("mime")=="image/png",
                  "File import detects the actual PNG despite an unknown extension"))return 8;
        const auto rowName=("resourceRow-"+imageEntry.value("id").toString()).toUtf8();
        auto *search=findUi("resourceSearch");
        if(!check(search&&search->setProperty("text","palette"),"search resource names"))return 8;
        settle();
        if(!check(visible(rowName.constData())&&image("qt-notebook-resources-populated")&&
                  invoke("notebookSidebar","close"),"the named resource is found without its original file"))return 8;
        canvas->setTool("phenix.media.resources");
        settle();
        const QPointF insertion(870,405);
        const auto *resourceTouch=new QPointingDevice("Resource tablet touch",39473,QInputDevice::DeviceType::TouchScreen,
            QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,QString(),
            QPointingDeviceUniqueId(),QCoreApplication::instance());
        QWindowSystemInterface::registerInputDevice(resourceTouch);
        const auto tapResource=[&](QPointF at){
            static ulong t=36000;
            for(const auto state:{QEventPoint::Pressed,QEventPoint::Released}){
                QWindowSystemInterface::TouchPoint contact;
                contact.id=1;contact.area={QPointF(window->mapToGlobal(at.toPoint()))-QPointF(5,5),QSizeF(10,10)};
                contact.normalPosition={at.x()/window->width(),at.y()/window->height()};
                contact.pressure=state==QEventPoint::Pressed?1.:0.;contact.state=state;
                QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window,t+=30,resourceTouch,{contact});
            }
            settle();
        };
        tapResource(insertion);
        auto *resourceMenu=findUi("canvasContextBubble");
        if(!check(canvas->tool()=="phenix.media.resources"&&visible("canvasContextBubble")&&resourceMenu&&
                  resourceMenu->property("at").toPointF()==insertion&&image("qt-resources-insert-here"),
                  "finger tap opens the Resources insert menu at the input point"))return 8;
        if(!invoke("canvasContextBubble","close"))return 8;
        auto *pen=new QPointingDevice("Resource tablet pen",39474,QInputDevice::DeviceType::Stylus,
            QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,
            1,3,QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
        QWindowSystemInterface::registerInputDevice(pen);
        for(int i=0;i<2;++i){
            QWindowSystemInterface::handleTabletEvent(window,ulong(36100+i*30),pen,insertion,
                window->mapToGlobal(insertion),i==0?Qt::LeftButton:Qt::NoButton,
                i==0?.5:0.,0,0,0.,0.,0);
        }
        settle();
        if(!check(visible("canvasContextBubble")&&resourceMenu->property("at").toPointF()==insertion,
                  "pen tip opens the same anchored menu"))return 8;
        const auto linkEntry=resources->resources().front().toMap();
        const auto linkRow=("resourceRow-"+linkEntry.value("id").toString()).toUtf8();
        if(!check(click("canvasContextAction")&&visible("resourceSearch")&&
                  visible(rowName.constData())&&!visible(linkRow.constData())&&!visible("resourceAdd")&&
                  image("qt-resources-placement-picker"),
                  "place picker shows compatible items and no management actions"))return 8;
        auto *placeSearch=findUi("resourceSearch");
        if(!check(placeSearch&&placeSearch->setProperty("text","no matching resource"),
                  "filter the placement list"))return 8;
        settle();
        if(!check(!visible(rowName.constData())&&click("resourceClearSearch")&&visible(rowName.constData()),
                  "clear search restores matching resources")||
           !check(click("resourcePlacementClose")&&!visible("resourcePlacementTitle")&&
                  canvas->contextPlacement(insertion,false).value("type").toString().isEmpty(),
                  "closing the picker does not insert anything"))return 8;
        tapResource(insertion);
        if(!check(click("canvasContextAction")&&visible("resourceSearch")&&click(rowName.constData()),
                  "choose a saved image from the anchored menu after deleting the original"))return 8;
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        settle();
        if(!check(canvas->contextPlacement(insertion,false).value("type")=="phenix.media.raster"&&
                  !canvas->contextPlacement(QPointF(0,0),false).contains("type")&&image("qt-resource-placed-at-tap"),
                  "placed at the held document coordinate, not the origin"))return 8;
        if(!check(resources->removeResource(imageEntry.value("id").toString())&&
                  canvas->contextPlacement(insertion,false).value("type")=="phenix.media.raster",
                  "removing a saved source never deletes existing placements"))return 8;
        canvas->undo();
        settle();
        if(!check(canvas->contextPlacement(insertion,false).value("type").toString().isEmpty(),
                  "undo removes the placement without changing Resources"))return 8;
        const QString diagram="flowchart LR\nStart[Capture] --> End[Reuse]";
        auto *clipboard=QGuiApplication::clipboard();
        clipboard->setText(diagram);
        if(!check(click("notebooksActionsButton")&&click("moreNotebookActionsButton")&&click("notebookResourcesTab")&&
                  visible("resourceAdd")&&!visible("resourceAddFile")&&!visible("resourceAddLink")&&
                  image("qt-resources-add-button")&&click("resourceAdd")&&
                  visible("resourceSourcePicker")&&visible("resourceBrowseFile"),
                  "one bottom-of-panel Add opens the File and Clipboard chooser"))return 8;
        if(!check(visible("resourceClipboardChoice-text/x-mermaid")&&
                  visible("resourceClipboardChoice-text/plain")&&image("qt-resources-add-chooser"),
                  "the chooser offers both valid clipboard interpretations")||
           !check(click("resourceSourceBack")&&visible("resourceSearch")&&visible("resourceAdd")&&
                  !visible("resourceSourcePicker"),"Back returns to the saved resource list"))return 8;
        auto *addFill=findUi("resourceAddFill");
        auto *addAction=findUi("resourceAdd");
        const auto diameter=addFill ? addFill->property("width").toDouble() : 0.;
        const auto reverseAccent=[&]{
            const auto fill=addFill->property("color").value<QColor>();
            const auto ink=addAction->property("iconColor").value<QColor>();
            return fill.isValid()&&ink.isValid()&&fill.blue()>fill.red()&&
                qGray(fill.rgb())-qGray(ink.rgb())>90;
        };
        if(!check(addAction&&diameter>=48&&addFill->property("height").toDouble()==diameter&&
                  addFill->property("radius").toDouble()==diameter/2&&reverseAccent(),
                  "the Add action uses a blue circular fill and dark glyph with a full touch target"))return 8;
        appearance.setTestScheme(Qt::ColorScheme::Light);
        settle();
        if(!check(reverseAccent()&&image("qt-resources-light"),
                  "the reverse accent remains readable in light mode"))return 8;
        appearance.setTestScheme(Qt::ColorScheme::Dark);
        settle();
        clipboard->clear();
        if(!check(click("resourceAdd")&&!visible("resourceClipboardChoice-text/x-mermaid")&&
                  visible("resourceBrowseFile")&&image("qt-resources-empty-clipboard"),
                  "empty clipboard leaves the File action available"))return 8;
        clipboard->setText(diagram);
        if(!check(click("resourceRefreshClipboard")&&visible("resourceClipboardChoice-text/x-mermaid"),
                  "Refresh updates the visible clipboard choices without closing the picker"))return 8;
        clipboard->setText("Clipboard changed after opening");
        if(!check(click("resourceClipboardChoice-text/x-mermaid"),"save the selected clipboard interpretation"))return 8;
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        const auto fromClipboard=resources->resources().front().toMap();
        if(!check(!visible("resourceSourcePicker")&&fromClipboard.value("mime")=="text/x-mermaid"&&
                  canvas->frameRows("phenix.diagram.mermaid-frame").isEmpty(),
                  "saving Clipboard into Resources does not place it on the canvas")||
           !invoke("notebookSidebar","close"))return 8;
        if(!check(resources->placeResource(fromClipboard,QRectF(100,30,1000,700),
                    resources->captureResourcePlacement(insertion)),
                  "place the saved Mermaid source through its contributing provider"))return 8;
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        const auto placed=canvas->frameRows("phenix.diagram.mermaid-frame").value(0).toMap();
        if(!check(placed.value("payload").toMap().value("source").toString().contains("Start[Capture]"),
                  "the saved diagram uses the original clipboard snapshot"))return 8;
        canvas->undo();settle();
        QFile mmd(dir.filePath("Mermaid without extension"));
        const auto secondDiagram=diagram+"\nEnd --> Archive";
        if(!mmd.open(QIODevice::WriteOnly)||mmd.write(secondDiagram.toUtf8())<=0)return 8;
        mmd.close();
        if(!resources->addResourceSource(QVariantMap{{"kind","file"},{"url",QUrl::fromLocalFile(mmd.fileName())}}))return 8;
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        const auto fromFile=resources->resources().front().toMap();
        if(!check(fromFile.value("name")=="Mermaid without extension"&&fromFile.value("mime")=="text/x-mermaid",
                  "file source automatically selects Mermaid over its plain text fallback"))return 8;
        clipboard->setImage(sample);
        if(!check(click("notebooksActionsButton")&&click("moreNotebookActionsButton")&&click("notebookResourcesTab")&&click("resourceAdd")&&
                  visible("resourceClipboardChoice-image")&&click("resourceClipboardChoice-image"),
                  "choose the image interpretation of a clipboard bitmap"))return 8;
        for(int i=0;i<20&&resources->resourceBusy();++i)settle();
        if(!check(resources->resources().front().toMap().value("mime")=="image/png"&&
                  canvas->frameRows("phenix.media.raster").isEmpty(),
                  "the clipboard bitmap is saved inside the notebook without placing it"))return 8;
        clipboard->setText("https://example.invalid/research");
        if(!check(click("resourceAdd")&&visible("resourceClipboardChoice-link")&&
                  visible("resourceClipboardChoice-text/plain")&&click("resourceClipboardChoice-link")&&
                  resources->resources().front().toMap().value("url")=="https://example.invalid/research",
                  "offer Link and Text separately and save the link without fetching it")||
           !check(image("qt-resources-saved-mixed"),"render the saved resources with mixed source types"))return 8;
        return 0;
    }

    if(!check(canvas->setNotebookPageSize({{"size","iso"},{"number",4},{"pattern",1},{"x",32},{"y",32}})&&
              canvas->addNotebookPage({{"size","infinite"},{"pattern",4},{"x",32},{"y",32}})&&
              canvas->addNotebookPage({{"size","iso"},{"number",2},{"landscape",true},{"pattern",2},{"x",32},{"y",32}}),
              "create three notebook pages with distinct layouts")||
       !check(click("notebooksActionsButton"),"open Notebook from its dock action"))return 8;
    const auto previewSource=[&](const char *name){
        if(auto *item=findUi(name))return item->property("source").toUrl().toString();
        return QString{};
    };
    for(int i=0;i<20&&previewSource("notebookThumbnail-3").isEmpty();++i)settle();
    if(!check(attached("notebookSidebar",false)&&
              visible("openNotebookSidebarButton")&&visible("saveNotebookSidebarButton")&&
              visible("shareNotebookButton")&&
              previewSource("notebookThumbnail-3").startsWith("data:image/png")&&image("qt-notebook-sidebar"),
              "notebook is attached with quick file actions and rendered page previews")||
       !check(click("moreNotebookActionsButton")&&visible("importPdfNotebookButton")&&!visible("notebookPageList")&&
              image("qt-notebook-more")&&click("notebookResourcesTab")&&visible("notebookResourceLibrary")&&
              visible("resourceSearch")&&image("qt-notebook-resources")&&click("backToPages")&&click("backToPages")&&
              visible("notebookPageList"),
              "imports and resources are one level below the pages")||
       !check(click("notebookPage-1")&&canvas->notebookPages().value("active").toString()=="1"&&
              !visible("notebookSidebar")&&click("notebooksActionsButton"),
              "the unified Notebook list switches pages directly")||
       !check(click("openNotebookSidebarButton")&&visible("notebookExplorer")&&visible("browseNotebookButton")&&
              !visible("notebookPageList")&&image("qt-open-notebook-sidebar")&&
              invoke("notebookExplorer","close"),"the explorer has its own attached sidebar until Browse")||
       !check(click("notebooksActionsButton")&&attached("notebookSidebar",false)&&visible("notebookPageList")&&
              image("qt-notebook-pages-sidebar")&&click("notebookPage-2"),"page list is attached")||
       !check(window->property("activePaletteName").toString()=="@system","system palette is the clean default")||
       !check(click("notebooksActionsButton")&&click("moreNotebookActionsButton"),"open More notebook actions")||
       !check(click("notebookPalettesButton")&&attached("paletteManager",false)&&
              image("qt-swatches-sidebar")&&invoke("paletteManager","close"),"starter swatches are discoverable from Notebook")||
       !check(click("appSettingsSidebarButton")&&
              attached("appSettingsSidebar",false)&&!visible("diagnosticRecordButton")&&image("qt-app-settings-sidebar")&&
              invoke("appSettingsSidebar","close"),"app settings have a dedicated section")||
       !check(click("appSettingsSidebarButton")&&click("openDiagnosticsSidebarButton")&&
              visible("diagnosticRecordButton")&&image("qt-diagnostics-sidebar")&&
              invoke("appSettingsSidebar","close"),"diagnostics have a dedicated section")||
       !check(click("allToolsButton")&&attached("toolLibraryPopup",false)&&image("qt-tools-sidebar")&&
              invoke("toolLibraryPopup","close"),"tools are attached"))return 8;
    const auto diagnostics=[&]{
        return click("appSettingsSidebarButton")&&click("openDiagnosticsSidebarButton")&&visible("diagnosticRecordButton");
    };
    const auto beginRecording=[&]{
        return diagnostics()&&click("diagnosticRecordButton")&&
            invoke("diagnosticConsentDialog","accept")&&canvas->diagnosticRecording();
    };
    const auto stopRecording=[&]{
        return diagnostics()&&click("diagnosticRecordButton")&&
            invoke("diagnosticSaveFileDialog","reject")&&!canvas->diagnosticRecording()&&canvas->diagnosticAvailable();
    };
    if(!check(beginRecording(),"diagnostics starts a recording through consent"))return 8;
    if(!click("notebooksActionsButton"))return 8;
    auto *lockedPage=findUi("notebookPage-1");
    if(!check(lockedPage&&!lockedPage->property("enabled").toBool()&&
              canvas->notebookPages().value("active").toString()=="2"&&
              invoke("notebookSidebar","close"),"active recording preserves the page baseline"))return 8;
    canvas->setTool("phenix.ink.pen");
    drag({600,230},{700,230});
    if(!check(stopRecording(),"cancelling Save keeps the stopped recording pending")||
       !check(click("notebooksActionsButton")&&click("notebookPage-1")&&
              canvas->notebookPages().value("active").toString()=="1"&&canvas->diagnosticAvailable(),
              "a pending recording survives changing pages")||
       !check(diagnostics()&&click("discardDiagnosticSidebarButton")&&
              invoke("diagnosticDiscardDialog","reject")&&canvas->diagnosticAvailable(),
              "cancelling Discard keeps the pending capture")||
       !check(diagnostics()&&click("discardDiagnosticSidebarButton")&&click("confirmDiscardDiagnosticButton")&&
              !canvas->diagnosticAvailable()&&beginRecording(),
              "explicit discard clears the pending capture and allows restarting"))return 8;
    if(!stopRecording()||!diagnostics()||!click("discardDiagnosticSidebarButton")||
       !click("confirmDiscardDiagnosticButton")||!click("notebooksActionsButton")||
       !click("notebookPage-2"))return 8;
    constexpr auto layers="phenix.layers.manage";
    auto names=[&]{
        QStringList result;
        for(const auto &row:canvas->menu(layers).value("rows_panel").toMap().value("rows").toList())
            result.append(row.toMap().value("label").toString());
        return result;
    };
    if(!canvas->action(layers,QVariantMap{{"op","add"},{"name","Upper test layer"}})||
       !check(click("dockTool-phenix.layers.manage")&&attached("sidebarToolSettingsHost",false)&&
              names().size()>=2,"layers open in the sidebar"))return 8;
    const auto rows=canvas->menu(layers).value("rows_panel").toMap().value("rows").toList();
    auto gripName=[&](int i){return QString("reorderGrip-%1").arg(rows.at(i).toMap().value("key").toString()).toUtf8();};
    const auto before=names();
    const auto from=point(gripName(0).constData());
    const auto to=point(gripName(1).constData());
    if(!check(from.x()>=0&&to.y()>from.y(),"layer grips are visible"))return 8;
    drag(from,to);
    const auto after=names();
    if(!check(after.size()==before.size()&&after[0]==before[1]&&after[1]==before[0]&&image("qt-layers-sidebar"),
              "native pointer drag updates the layer order")||
       !invoke("sidebarToolSettingsHost","close"))return 8;
    // Request real plugin actions from a stroke rather than
    // constructing an artificial context menu fixture.
    canvas->setTool("phenix.ink.pen");
    drag({810,685},{1030,685});
    const QPointF at(980,685);
    if(!check(canvas->showContext(at),"a stroke offers context actions"))return 8;
    settle();
    auto *bubble=findUi("canvasContextBubble");
    if(!check(bubble&&visible("canvasContextBubble")&&!bubble->property("modal").toBool()&&
              qAbs(bubble->property("x").toDouble()+bubble->property("width").toDouble()/2-at.x())<2&&
              bubble->property("y").toDouble()<at.y()&&image("qt-context-speech-bubble"),
              "context bubble anchors and flips near the bottom")||
       !invoke("canvasContextBubble","close"))return 8;
    window->resize(800,600);
    if(!window->setProperty("dockX",1.0)||!check(click("notebooksActionsButton")&&
        attached("notebookSidebar",true)&&image("qt-notebook-sidebar-mirrored"),"mirrored compact sidebar"))return 8;
    return 0;
}

// Every tool has an icon that loads.
int ShellTest::icons() {
    settle();
    auto frame=window->grabWindow();
    const double scale=double(frame.width())/window->width();
    if(frame.isNull()||scale<1.9){
        std::fprintf(stderr,"High-DPI icon capture unavailable (scale %.2f)\n",scale);return 8;
    }
    if(!frame.save(artifacts+"/qt-hidpi-dock.png"))return 8;
    auto checkIcon=[&](const char *name,const char *file){
        auto *item=qobject_cast<QQuickItem*>(findUi(name));
        if(!item||!item->isVisible())return false;
        const auto center=item->mapToScene(QPointF(item->width()/2,item->height()/2));
        const int side=qRound(28*scale);
        QRect rect(qRound(center.x()*scale)-side/2,qRound(center.y()*scale)-side/2,side,side);
        if(!frame.rect().contains(rect))return false;
        auto crop=frame.copy(rect);
        int dark=0,edge=0;
        for(int y=0;y<crop.height();++y)for(int x=0;x<crop.width();++x){
            const auto color=crop.pixelColor(x,y);
            const int gray=qGray(color.rgb());
            if(gray<120)++dark;
            else if(gray<205)++edge;
        }
        const bool ok=dark>8&&edge>8&&crop.save(artifacts+"/"+file+".png");
        std::fprintf(stderr,"High-DPI icon %s: %s (%dx%d, ink %d, intermediate pixels %d)\n",name,ok?"PASS":"FAIL",side,side,dark,edge);
        return ok;
    };
    if(!checkIcon("dockTool-phenix.ink.pen","qt-hidpi-pen")||
       !checkIcon("allToolsButton","qt-hidpi-library-icon")||
       !checkIcon("fingerDrawButton","qt-hidpi-touch-icon")||
       !invoke("allToolsButton","clicked")||!capture("qt-hidpi-tool-library"))return 8;
    return 0;
}
