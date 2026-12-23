// Notebooks, pages and their paper.
#include "verification.h"

// Importing PDF pages, as sheets and as a grid.
int Verification::pdfImport() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QStandardPaths::setTestModeEnabled(true);
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("untouched.canvas"))))return 8;
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"PDF notebook: %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    QString toolId;
    for(const auto &candidate:canvas->tools()){
        const auto tool=candidate.toMap();
        if(tool.value("file_input").toStringList().contains("application/pdf")){
            toolId=tool.value("id").toString();
            break;
        }
    }
    if(!check(!toolId.isEmpty(),"published a PDF import capability"))return 8;
    const auto source=scratch.filePath("Field notes.pdf");
    {
        QPdfWriter pdf(source);
        pdf.setResolution(72);
        pdf.setPageSize(QPageSize(QSizeF(110,155),QPageSize::Millimeter,"Portrait fixture",QPageSize::ExactMatch));
        pdf.setPageMargins(QMarginsF(),QPageLayout::Millimeter);
        QPainter paint(&pdf);
        if(!paint.isActive())return 8;
        paint.fillRect(QRect(55,80,130,100),QColor("#c54249"));
        paint.drawText(QPoint(50,45),"First PDF page");
        pdf.setPageSize(QPageSize(QSizeF(180,100),QPageSize::Millimeter,"Landscape fixture",QPageSize::ExactMatch));
        pdf.setPageMargins(QMarginsF(),QPageLayout::Millimeter);
        if(!pdf.newPage())return 8;
        paint.fillRect(QRect(55,80,130,100),QColor("#316c52"));
        paint.drawText(QPoint(50,45),"Second PDF page");
    }
    auto waitForImport=[&](const QString &file,bool expected,bool grid=false,const QString &pages=QString(),
                           bool intoCurrent=false,const std::function<bool()> &afterStart={}){
        bool finished=false,result=false;
        QEventLoop loop;
        const auto c=QObject::connect(canvas,&CanvasItem::fileImportFinished,&loop,[&](bool ok,const QString &){
            result=ok;finished=true;loop.quit();
        });
        QTimer::singleShot(20000,&loop,&QEventLoop::quit);
        const auto accepted=canvas->startPdfImport(QUrl::fromLocalFile(file),grid,pages,2,intoCurrent,toolId);
        const bool stayed=!(accepted&&afterStart)||afterStart();
        if(accepted&&!finished)loop.exec();
        QObject::disconnect(c);
        const bool pass=accepted&&stayed&&finished&&result==expected&&!canvas->fileImportBusy();
        if(!pass)qWarning()<<"PDF import outcome:"
            <<"accepted"<<accepted<<"stayed"<<stayed<<"finished"<<finished
            <<"result"<<result<<"expected"<<expected<<"busy"<<canvas->fileImportBusy()
            <<"error"<<canvas->error();
        return pass;
    };
    const auto file=scratch.filePath("Not a PDF.pdf");
    {QFile invalid(file);if(!invalid.open(QIODevice::WriteOnly)||invalid.write("not a PDF")<0)return 8;}
    if(!check(waitForImport(file,false)&&canvas->notebookName()=="untouched",
              "reject mixed file type without modifying or replacing the current notebook")||
       !check(waitForImport(source,true)&&canvas->notebookName().startsWith("Field notes"),
              "import native PDF through the file-dialog action and open the new notebook"))return 8;
    const auto pageHasSize=[&](int index,double w,double h){
        const auto pages=canvas->notebookPages().value("pages").toList();
        if(pages.size()!=2)return false;
        const auto page=pages.at(index).toMap();
        return qAbs(page.value("width_mm").toDouble()-w)<1&&qAbs(page.value("height_mm").toDouble()-h)<1;
    };
    const auto pen="phenix.ink.pen";
    const auto groups=[&]{
        const auto scene=canvas_detail::object(canvas_scene(pen)).value("groups").toArray();
        return std::count_if(scene.cbegin(),scene.cend(),[](const auto &entry){return entry.toObject().value("object").isDouble();});
    };
    const auto settle=[](){QEventLoop loop;QTimer::singleShot(250,&loop,&QEventLoop::quit);loop.exec();};
    const auto capture=[&](const QString &name,const QColor &sample){
        settle();
        const auto frame=window->grabWindow();
        if(frame.isNull())return false;
        int samples=0;
        const auto expected=sample.rgb();
        for(int y=0;y<frame.height();y+=4)for(int x=0;x<frame.width();x+=4)
            if(frame.pixel(x,y)==expected)++samples;
        return samples>100&&(artifacts.isEmpty()||(QDir().mkpath(artifacts)&&frame.save(artifacts+"/"+name+".png")));
    };
    if(!check(pageHasSize(0,110,155)&&pageHasSize(1,180,100)&&
              canvas->notebookPages().value("active").toString()=="1"&&groups()==1,
              "two differently sized PDF sheets have independent backgrounds and open on page one"))return 8;
    canvas->setTool(pen);
    window->requestActivate();canvas->forceActiveFocus();
    const auto evt=[&](QEvent::Type type,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
        static ulong time=49500;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=30,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,type,Qt::NoModifier);
    };
    settle();
    evt(QEvent::MouseButtonPress,{480,465},Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=12;++i){
        QCoreApplication::processEvents();
        evt(QEvent::MouseMove,{480.+i*12.,465.+qSin(i*.3)*18.},Qt::NoButton,Qt::LeftButton);
    }
    evt(QEvent::MouseButtonRelease,{630,461},Qt::LeftButton,Qt::NoButton);
    if(!check(groups()==2&&capture("pdf-import-first-annotated",QColor("#c54249")),
              "ink draws above the PDF without editing the background"))return 8;
    if(!check(canvas->selectNotebookPage("2")&&groups()==1&&capture("pdf-import-second",QColor("#316c52")),
              "a separate second page shows its own decoded raster without first-page ink"))return 8;
    if(!check(canvas->selectNotebookPage("1")&&groups()==2,"return to the annotated page without losing edits"))return 8;
    if(!check(!canvas->startPdfImport(QUrl::fromLocalFile(source),false,"2–1",2)&&groups()==2,
              "reject reversed ranges before changing or writing the current notebook")||
       !check(waitForImport(source,false,false,"3")&&groups()==2,
              "reject out-of-range pages without replacing the annotated notebook"))return 8;
    if(!check(waitForImport(source,true,false,"2")&&groups()==1&&
              canvas->notebookPages().value("pages").toList().size()==1&&
              capture("pdf-import-only-second",QColor("#316c52")),
              "single-page selection imports only the second PDF page at native dimensions"))return 8;
    const auto uri=QJsonDocument(QJsonArray{QUrl::fromLocalFile(source).toString(),toolId}).toJson(QJsonDocument::Compact);
    const auto setup=QStringLiteral(
        "(()=>{pdfImportPanel.begin(%1[0],%1[1]);pdfLayout.currentIndex=1;pdfGridColumns.value=2;"
        "pdfPageScope.currentIndex=1;pdfPageRange.text='1–2';return pdfImportPanel.opened})()").arg(QString::fromUtf8(uri));
    // The names inside of the panel are only visible from within it.
    auto *confirm=window->findChild<QObject*>("confirmPdfImportButton");
    if(!confirm)return 8;
    QQmlExpression options(qmlContext(confirm),confirm,setup);
    const bool panelOpened=options.evaluate().toBool();
    if(options.hasError())qWarning()<<options.error();
    if(!check(panelOpened&&!options.hasError(),"PDF options expose the grid and range in the sidebar"))return 8;
    settle();
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/pdf-import-options.png"))return 8;
    bool gridOpened=false;
    QEventLoop gridImport;
    QObject::connect(canvas,&CanvasItem::fileImportFinished,&gridImport,[&](bool ok,const QString &){
        gridOpened=ok;gridImport.quit();
    });
    QTimer::singleShot(20000,&gridImport,&QEventLoop::quit);
    if(!QMetaObject::invokeMethod(confirm,"clicked"))return 8;
    gridImport.exec();
    if(!check(gridOpened&&groups()==2&&canvas->error().isEmpty(),"confirming the range in the sidebar creates a grid and clears the old error")||
       !check(canvas->notebookPages().value("pages").toList().size()==1&&
              canvas->notebookPages().value("pages").toList().first().toMap().value("width_mm").toDouble()==0.&&
              capture("pdf-import-infinite-grid",QColor("#316c52")),
              "grid uses one unbounded page and shows both decoded pages"))return 8;
    const auto combined=QUrl::fromLocalFile(scratch.filePath("Combined notes.canvas"));
    if(!canvas->open(combined))return 8;
    settle();
    evt(QEvent::MouseButtonPress,{480,465},Qt::LeftButton,Qt::LeftButton);
    evt(QEvent::MouseMove,{555,476},Qt::NoButton,Qt::LeftButton);
    evt(QEvent::MouseButtonRelease,{630,461},Qt::LeftButton,Qt::NoButton);
    if(!check(groups()==1&&canvas->addNotebookPage({{"size","infinite"}})&&canvas->selectNotebookPage("1"),
              "existing notebook has a drawing and a following page"))return 8;
    const auto order=[&]{
        QStringList result;
        for(const auto &item:canvas->notebookPages().value("pages").toList())
            result.push_back(item.toMap().value("id").toString());
        return result;
    };
    QQmlExpression destination(qmlContext(confirm),confirm,QStringLiteral(
        "(()=>{pdfImportPanel.begin(%1[0],%1[1]);pdfDestination.currentIndex=1;return pdfImportPanel.opened})()")
        .arg(QString::fromUtf8(uri)));
    if(!check(destination.evaluate().toBool()&&!destination.hasError(),
              "the in-place destination can be chosen in the sidebar"))return 8;
    settle();
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/pdf-import-into-current-options.png"))return 8;
    bool inserted=false;
    QEventLoop currentImport;
    QObject::connect(canvas,&CanvasItem::fileImportFinished,&currentImport,[&](bool ok,const QString &){
        inserted=ok;currentImport.quit();
    });
    QTimer::singleShot(20000,&currentImport,&QEventLoop::quit);
    if(!QMetaObject::invokeMethod(confirm,"clicked"))return 8;
    currentImport.exec();
    const auto combinedPages=canvas->notebookPages().value("pages").toList();
    if(!check(inserted&&canvas->notebookName()=="Combined notes"&&order()==QStringList{"1","3","4","2"}&&
              canvas->notebookPages().value("active").toString()=="3"&&
              qAbs(combinedPages.at(1).toMap().value("width_mm").toDouble()-110.)<1.&&
              qAbs(combinedPages.at(2).toMap().value("height_mm").toDouble()-100.)<1.&&
              groups()==1&&capture("pdf-import-into-current",QColor("#c54249")),
              "Qt confirms an in-place import, inserts both native-sized pages after the active page, and opens the first"))return 8;
    if(!check(canvas->selectNotebookPage("1")&&groups()==1,"existing note ink survives in-place PDF import")||
       !check(waitForImport(source,true,true,"2",true)&&order()==QStringList{"1","5","3","4","2"}&&
              canvas->notebookPages().value("active").toString()=="5"&&groups()==1&&
              canvas->notebookPages().value("pages").toList().at(1).toMap().value("width_mm").toDouble()==0.&&
              capture("pdf-import-current-single-grid",QColor("#316c52")),
              "single selected PDF page can also become one infinite page in the current notebook"))return 8;
    const auto stagedOrder=order();
    if(!check(waitForImport(source,false,false,"1",true,[&]{return canvas->selectNotebookPage("2");})&&
              order()==stagedOrder&&canvas->notebookPages().value("active").toString()=="2",
              "switching pages while decoding prevents writing to the stale target")||
       !check(waitForImport(source,false,false,"1",true,[&]{
                  return canvas->open(QUrl::fromLocalFile(scratch.filePath("Another notebook.canvas")));
              })&&order()==QStringList{"1"}&&canvas->open(combined)&&order()==stagedOrder,
              "switching notebooks while decoding changes neither notebook"))return 8;
    return 0;
}

// Turning pages with a finger.
int Verification::pageSwipe() {
    QTemporaryDir scratch;
    if(!scratch.isValid())return 8;
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,scratch.path());
    QQmlApplicationEngine engine;
    if(!loadShell(engine,appearance))return 8;
    auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto *canvas=window?window->findChild<CanvasItem*>("canvasSurface"):nullptr;
    if(!canvas||!canvas->open(QUrl::fromLocalFile(scratch.filePath("pages.canvas"))))return 8;
    canvas->setFingerDraw(false);
    canvas->setTool("phenix.ink.pen");
    const auto settle=[](){QEventLoop loop;QTimer::singleShot(70,&loop,&QEventLoop::quit);loop.exec();};
    const auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Page swipe: %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    auto active=[&]{return canvas->notebookPages().value("active").toString();};
    auto *device=new QPointingDevice("Page turn touchscreen",3950,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,
        5,0,QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(device);
    using State=QEventPoint::State;
    struct Point {int id;State state;QPointF delta;};
    ulong time=9000;
    auto frame=[&](std::initializer_list<Point> contacts,ulong delay=35){
        QList<QWindowSystemInterface::TouchPoint> points;
        for(const auto &[id,state,delta]:contacts){
            const QPointF at=QPointF(620+36*id,340+18*id)+delta;
            QWindowSystemInterface::TouchPoint contact;
            contact.id=id;
            contact.area={QPointF(window->mapToGlobal(at.toPoint()))-QPointF(5,5),QSizeF(10,10)};
            contact.normalPosition={at.x()/window->width(),at.y()/window->height()};
            contact.pressure=state==State::Released?0.:1.;
            contact.state=state;
            points.append(contact);
        }
        QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=delay,device,points);
        // Qt Quick coalesces updates before a frame. Let it process
        // each sample so a later valid-looking frame cannot hide the
        // intermediate pinch or divergent contact in this replay.
        settle();
    };
    auto together=[&](State state,QPointF delta){
        frame({{1,state,delta},{2,state,delta},{3,state,delta}});
    };
    auto swipe=[&](QPointF delta){
        together(State::Pressed,{});
        together(State::Updated,delta*.45);
        together(State::Updated,delta);
        together(State::Released,delta);
        settle();
    };
    window->requestActivate();canvas->forceActiveFocus();
    const auto key=[&](int code,Qt::KeyboardModifiers modifiers=Qt::NoModifier,bool repeat=false){
        QKeyEvent press(QEvent::KeyPress,code,modifiers,QString(),repeat);
        QCoreApplication::sendEvent(window,&press);
        QKeyEvent release(QEvent::KeyRelease,code,modifiers);
        QCoreApplication::sendEvent(window,&release);
        settle();
    };
    auto *pageSize=window->findChild<QObject*>("notebookPageSizeDialog");
    const auto addOpen=[&]{return pageSize&&pageSize->property("opened").toBool();};
    const auto pageCount=[&]{return canvas->notebookPages().value("pages").toList().size();};
    const QPointF left(-170,5),right(175,4);
    if(!check(canvas->threeFingerPageSwipe()&&pageSize&&pageCount()==1,"page swipe is enabled by default on a new single-page notebook"))return 8;
    swipe(right);
    if(!check(active()=="1"&&!addOpen(),"right swipe at the first page never opens Add page"))return 8;
    swipe(left);
    if(!check(active()=="1"&&pageCount()==1&&addOpen()&&pageSize->property("adding").toBool(),
              "left swipe on a single page opens Add page without appending"))return 8;
    key(Qt::Key_Escape);
    if(!check(active()=="1"&&pageCount()==1&&!addOpen(),"cancel leaves the single-page notebook untouched"))return 8;
    for(int i=0;i<3;++i)if(!canvas->addNotebookPage({{"size","infinite"}}))return 8;
    if(!canvas->selectNotebookPage("1"))return 8;
    key(Qt::Key_PageUp);
    if(!check(active()=="1","Page Up at the first page leaves the notebook in place"))return 8;
    key(Qt::Key_PageDown);
    auto *notice=window->findChild<QObject*>("pageTurnNotice");
    if(!check(active()=="2"&&notice&&notice->property("visible").toBool()&&
              notice->property("text").toString()=="Page 2 of 4","Page Down advances with visible confirmation"))return 8;
    key(Qt::Key_PageDown,Qt::NoModifier,true);
    key(Qt::Key_PageDown,Qt::ControlModifier);
    if(!check(active()=="2","holding or modifying Page Down does not skip pages"))return 8;
    key(Qt::Key_PageUp);
    if(!check(active()=="1","Page Up goes back one page"))return 8;
    if(!canvas->selectNotebookPage("2"))return 8;
    settle();
    together(State::Pressed,{});
    together(State::Updated,left*.5);
    together(State::Updated,left);
    together(State::Updated,left*1.25);
    if(!check(active()=="2","no page turn while fingers are still down"))return 8;
    together(State::Released,left*1.25);
    settle();
    if(!check(active()=="3"&&notice&&notice->property("visible").toBool()&&
              notice->property("text").toString()=="Page 3 of 4","left turn advances one page and announces position"))return 8;
    if(!artifacts.isEmpty()){
        QDir().mkpath(artifacts);
        if(!window->grabWindow().save(artifacts+"/qt-page-swipe-confirmation.png"))return 8;
    }

    // Natural staggered placement and lift, with contact list reordered.
    frame({{1,State::Pressed,{}}});
    frame({{2,State::Pressed,{}},{1,State::Stationary,{}}});
    frame({{3,State::Pressed,{}},{1,State::Stationary,{}},{2,State::Stationary,{}}});
    together(State::Updated,right);
    frame({{3,State::Released,right},{2,State::Stationary,right},{1,State::Stationary,right}});
    frame({{1,State::Stationary,right},{2,State::Released,right}});
    frame({{1,State::Released,right}});
    settle();
    if(!check(active()=="2","staggered right swipe goes back exactly one page"))return 8;

    swipe({2,170});
    if(!check(active()=="2","vertical swipe is rejected"))return 8;
    together(State::Pressed,{});
    frame({{1,State::Updated,left},{2,State::Updated,{}},{3,State::Updated,left}});
    together(State::Updated,left);together(State::Released,left);
    if(!check(active()=="2","spread contacts cannot rearm as a swipe"))return 8;
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}},{3,State::Pressed,{}},{4,State::Pressed,{}}});
    frame({{1,State::Updated,left},{2,State::Updated,left},{3,State::Updated,left},{4,State::Updated,left}});
    frame({{1,State::Released,left},{2,State::Released,left},{3,State::Released,left},{4,State::Released,left}});
    if(!check(active()=="2","four fingers cannot turn a page"))return 8;

    // Pure two-finger pan keeps the guide on the physical contacts, even
    // while the camera is deciding whether a page landmark can latch.
    const auto panScale=canvas->viewScale();
    const auto panRotation=canvas->viewRotation();
    auto *guide=window->findChild<QQuickItem*>("viewportZoomActiveRing");
    auto *axis=window->findChild<QQuickItem*>("viewportContactAxis");
    const auto guideTracks=[&](QPointF one,QPointF two){
        const auto contacts=two-one;
        const auto angle=axis?axis->property("angle").toDouble():0.;
        const auto expected=std::atan2(contacts.y(),contacts.x());
        return guide&&guide->isVisible()&&axis&&axis->isVisible()&&
            std::abs(std::remainder(angle-expected,3.14159265358979323846))<.035&&
            axis->property("extension").toDouble()==12.&&
            std::abs(guide->width()-QLineF(one,two).length())<2.1&&
            QLineF(guide->mapToScene({guide->width()/2,guide->height()/2}),(one+two)*.5).length()<2.1;
    };
    const auto recording=qEnvironmentVariable("CANVAS_RECORD_FRAMES_DIR");
    if(!recording.isEmpty()){
        // Draw a real sample on the active page so proof shows how the
        // translucent guides compose over ink, not only a blank view.
        auto draw=[&](std::initializer_list<QPointF> points){
            auto mouse=[&](QEvent::Type phase,QPointF at,Qt::MouseButton trigger,Qt::MouseButtons held){
                QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window,time+=20,at,QPointF(window->mapToGlobal(at.toPoint())),held,trigger,phase,Qt::NoModifier);
            };
            mouse(QEvent::MouseButtonPress,*points.begin(),Qt::LeftButton,Qt::LeftButton);
            for(const auto at:points)mouse(QEvent::MouseMove,at,Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,*std::prev(points.end()),Qt::LeftButton,Qt::NoButton);
        };
        draw({{484,369},{520,320},{561,349},{616,280},{648,311},{688,276},{735,339},{779,297},{810,356},{852,320},{888,365}});
        draw({{473,408},{514,419},{559,401},{613,421},{661,409},{707,424},{754,407},{810,411},{853,398},{899,412}});
        draw({{498,452},{547,442},{588,463},{644,446},{686,459},{737,440},{791,458},{835,453}});
        settle();
    }
    int recordingFrame=0;
    const auto record=[&]{
        if(recording.isEmpty())return true;
        QDir().mkpath(recording);
        return window->grabWindow().save(QString("%1/frame-%2.png").arg(recording).arg(recordingFrame++,4,10,QChar('0')));
    };
    const QPointF one{656.,358.},two{692.,376.},pan{34.,-48.};
    const auto findRing=[&](auto &&self,QQuickItem *item,const QString &name)->QQuickItem*{
        if(item->objectName()==name)return item;
        for(auto *child:item->childItems())if(auto *result=self(self,child,name))return result;
        return nullptr;
    };
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}}});
    auto *landmark=findRing(findRing,window->contentItem(),"viewportZoomGuide-4");
    auto *landmarksOverlay=findRing(findRing,window->contentItem(),"viewportZoomLandmarksCanvas");
    auto *localHud=window->findChild<QQuickItem*>("viewportFeedback");
    if(!check(landmark&&landmark->isVisible()&&landmarksOverlay&&localHud&&guideTracks(one,two),
              "a narrow initial contact span starts both the blue guide and landmarks narrow"))return 8;
    const double narrowWidth=landmark->width();
    if(!artifacts.isEmpty()){
        QDir().mkpath(artifacts);
        if(!window->grabWindow().save(artifacts+"/qt-navigation-narrow-start.png"))return 8;
    }
    QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
    QWindowSystemInterface::flushWindowSystemEvents();settle();
    const QPointF wideLeft{-50.,0.},wideRight{50.,0.};
    frame({{1,State::Pressed,wideLeft},{2,State::Pressed,wideRight}});
    const double spanRatio=QLineF(one+wideLeft,two+wideRight).length()/QLineF(one,two).length();
    if(!check(guideTracks(one+wideLeft,two+wideRight)&&landmark->isVisible()&&localHud->width()<landmark->width()&&
              landmarksOverlay->width()>landmark->width()&&landmarksOverlay->clip()&&
              std::abs(landmark->width()-narrowWidth*spanRatio)<8.,
              "a wider start scales the whole ring set, including arcs outside the local HUD"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/qt-navigation-wide-start.png"))return 8;
    if(!record())return 8;
    QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
    QWindowSystemInterface::flushWindowSystemEvents();settle();
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}}});
    if(!record())return 8;
    frame({{1,State::Updated,pan},{2,State::Updated,pan}},180);
    if(!check(guideTracks(one+pan,two+pan)&&std::abs(canvas->viewScale()-panScale)<1.e-8&&
            std::abs(canvas->viewRotation()-panRotation)<1.e-8,
            "pure two-finger pan follows physical contacts without zooming or rotating"))return 8;
    if(!artifacts.isEmpty()){
        QDir().mkpath(artifacts);
        if(!window->grabWindow().save(artifacts+"/qt-navigation-contact-guide.png"))return 8;
    }
    if(!record())return 8;
    const auto scaleBeforeMotion=canvas->viewScale();
    const auto viewBeforeMotion=canvas->extensionView();
    QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
    QWindowSystemInterface::flushWindowSystemEvents();settle();
    if(!check(!guide->isVisible(),"touch cancellation removes the guide and releases the gesture"))return 8;
    // Stationary midpoint isolates ring movement from translation. Start
    // wide enough that there is ample physical separation in both paths.
    auto pinch=[&](double factor,const std::string &chapter){
        const auto center=(one+two)*.5;
        const auto half=(two-one)*1.6;
        frame({{1,State::Pressed,center-half-one},{2,State::Pressed,center+half-two}});
        const auto before=canvas->viewScale();
        const auto beforeRing=landmark->width();
        if(beforeRing<=0||!record())return false;
        const auto limit=recording.isEmpty()?3:18;
        for(int i=1;i<=limit;++i){
            const auto spread=1.+(factor-1.)*i/limit;
            frame({{1,State::Updated,center-half*spread-one},{2,State::Updated,center+half*spread-two}},70);
            if(!guideTracks(center-half*spread,center+half*spread)||!record())return false;
        }
        const auto after=canvas->viewScale();
        const auto expected=beforeRing*factor*std::sqrt(before/after);
        if(!check(active()=="2"&&pageCount()==4&&
                  (factor>1.?after>before:after<before)&&
                  (factor>1.?landmark->width()>beforeRing:landmark->width()<beforeRing)&&
                  std::abs(landmark->width()-expected)<3.,
                  chapter.c_str()))return false;
        if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+
            (factor>1.?"/qt-navigation-pinch-out.png":"/qt-navigation-pinch-in.png")))return false;
        QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
        QWindowSystemInterface::flushWindowSystemEvents();settle();
        if(!canvas_view(QJsonDocument(viewBeforeMotion).toJson(QJsonDocument::Compact).constData()))return false;
        canvas->extensionViewChanged();
        return std::abs(canvas->viewScale()-scaleBeforeMotion)<1e-8;
    };
    if(!pinch(1.85,"pinch-out expands faint landmarks around an unchanged center")||
       !pinch(.60,"pinch-in contracts faint landmarks around an unchanged center"))return 8;

    const auto scale=canvas->viewScale();
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}}});
    frame({{1,State::Updated,{-48,0}},{2,State::Updated,{48,0}}},180);
    if(!check(active()=="2"&&canvas->viewScale()>scale*1.3,"two fingers retain normal pinch zoom"))return 8;
    frame({{1,State::Stationary,{-48,0}},{2,State::Stationary,{48,0}},{3,State::Pressed,{}}});
    together(State::Updated,left);together(State::Released,left);
    if(!check(active()=="2","adding a late finger to a pinch cannot turn a page"))return 8;
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}}});
    frame({{1,State::Updated,{11,0}},{2,State::Updated,{11,0}}});
    frame({{1,State::Stationary,{11,0}},{2,State::Stationary,{11,0}},{3,State::Pressed,{}}});
    together(State::Updated,left);together(State::Released,left);
    if(!check(active()=="2","even a quick third finger cannot take over a pan already in progress"))return 8;

    together(State::Pressed,{});together(State::Updated,left);
    QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
    QWindowSystemInterface::flushWindowSystemEvents();
    if(!check(active()=="2","native touch cancellation cannot turn a page"))return 8;
    if(!canvas->selectNotebookPage("4"))return 8;
    key(Qt::Key_PageDown);
    if(!check(active()=="4"&&!addOpen(),"Page Down at the last page does not open Add page"))return 8;
    swipe(left);
    if(!check(active()=="4"&&pageCount()==4&&addOpen(),"left swipe at the last page opens Add page without wrapping or appending"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/qt-page-swipe-add-page.png"))return 8;
    key(Qt::Key_Escape);
    if(!check(active()=="4"&&pageCount()==4&&!addOpen(),"cancel leaves the last page selected"))return 8;
    if(!canvas->selectNotebookPage("1"))return 8;
    swipe(right);
    if(!check(active()=="1"&&!addOpen(),"first page does not wrap or open Add page"))return 8;
    auto *notebookButton=window->findChild<QObject*>("notebooksActionsButton");
    auto *notebook=window->findChild<QObject*>("notebookSidebar");
    if(!notebookButton||!notebook||!QMetaObject::invokeMethod(notebookButton,"clicked",Qt::DirectConnection))return 8;
    settle();
    swipe(left);
    if(!check(active()=="2"&&notebook->property("opened").toBool(),
              "three-finger swipe on the canvas also updates the open Notebook list"))return 8;
    auto *pageList=window->findChild<QObject*>("notebookPageList");
    if(!check(pageList&&pageList->property("currentIndex").toInt()==1,
              "the thumbnail list selects the page reached by swiping"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/qt-page-swipe-notebook.png"))return 8;
    const auto findVisual=[&](auto &&self,QQuickItem *item,const QString &name) -> QQuickItem* {
        if(item->objectName()==name&&item->isVisible())return item;
        for(auto *child:item->childItems())if(auto *result=self(self,child,name))return result;
        return nullptr;
    };
    const auto visual=[&](const QString &name){return findVisual(findVisual,window->contentItem(),name);};
    const auto sceneCenter=[](QQuickItem *item){return item->mapToScene({item->width()/2.,item->height()/2.});};
    const auto mouse=[&](QEvent::Type phase,QPointF at,Qt::MouseButton trigger,Qt::MouseButtons held){
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,time+=35,at,QPointF(window->mapToGlobal(at.toPoint())),held,trigger,phase,Qt::NoModifier);
        settle();
    };
    const auto pageOrder=[&]{
        QStringList result;
        for(const auto &row:canvas->notebookPages().value("pages").toList())
            result.append(row.toMap().value("id").toString());
        return result;
    };
    const auto initialOrder=pageOrder();
    auto *firstGrip=visual("notebookPageGrip-1");
    auto *secondGrip=visual("notebookPageGrip-2");
    if(!check(firstGrip&&secondGrip,"page grips are visible before reordering"))return 8;
    const auto dragFrom=sceneCenter(firstGrip), dragTo=sceneCenter(secondGrip);
    if(!record())return 8;
    mouse(QEvent::MouseButtonPress,dragFrom,Qt::LeftButton,Qt::LeftButton);
    const int dragSamples=recording.isEmpty()?3:16;
    for(int i=1;i<=dragSamples;++i){
        mouse(QEvent::MouseMove,dragFrom+(dragTo-dragFrom)*(double(i)/dragSamples),Qt::NoButton,Qt::LeftButton);
        if(!record())return 8;
    }
    if(!check(pageList->property("reordering").toBool()&&pageList->property("dragTarget").toInt()==1&&pageOrder()==initialOrder,
              "neighbor moves in the preview without mutating saved page order"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/qt-page-reorder-preview.png"))return 8;
    mouse(QEvent::MouseButtonRelease,dragTo,Qt::LeftButton,Qt::NoButton);
    if(!record())return 8;
    auto reordered=initialOrder;
    reordered.swapItemsAt(0,1);
    if(!check(pageOrder()==reordered&&active()=="2","release saves exactly one move and preserves the active page"))return 8;
    firstGrip=visual("notebookPageGrip-1");
    secondGrip=visual("notebookPageGrip-2");
    if(!firstGrip||!secondGrip)return 8;
    const auto touchFrom=sceneCenter(firstGrip)-QPointF(656,358),touchTo=sceneCenter(secondGrip)-QPointF(656,358);
    frame({{1,State::Pressed,touchFrom}});
    frame({{1,State::Updated,touchFrom+(touchTo-touchFrom)*.35}});
    frame({{1,State::Updated,touchTo}});
    if(!check(pageList->property("reordering").toBool(),"touch can start a reorder in the opposite direction"))return 8;
    QWindowSystemInterface::handleTouchCancelEvent(window,time+=35,device);
    QWindowSystemInterface::flushWindowSystemEvents();
    settle();
    if(!check(!pageList->property("reordering").toBool()&&pageOrder()==reordered,
              "a cancelled touch drag leaves the preview and saves no move"))return 8;
    if(!canvas->selectNotebookPage("4"))return 8;
    swipe(left);
    if(!check(addOpen()&&pageCount()==4,"last swipe opens Add page from the open Notebook view"))return 8;
    key(Qt::Key_Escape);
    if(!check(!addOpen()&&notebook->property("opened").toBool()&&active()=="4"&&pageCount()==4,
              "cancel returns to the same Notebook list without creating a page"))return 8;
    QMetaObject::invokeMethod(notebook,"close",Qt::DirectConnection);
    if(!canvas->selectNotebookPage("1"))return 8;
    canvas->setThreeFingerPageSwipe(false);swipe(left);
    if(!check(active()=="1"&&!QSettings().value("input/threeFingerPageSwipe",true).toBool(),
              "opt-out persists and leaves the notebook on its current page"))return 8;
    canvas->setThreeFingerPageSwipe(true);
    if(!canvas->startDiagnostic())return 8;
    swipe(left);
    key(Qt::Key_PageDown);
    if(!check(active()=="1"&&canvas->diagnosticRecording(),"page gestures and keys cannot switch during a diagnostic capture")||
       !canvas->stopDiagnostic())return 8;
    canvas->discardDiagnostic();

    auto *pen=new QPointingDevice("Page turn test stylus",3951,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,
        1,1,QString(),QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(pen);
    auto tablet=[&](QPointF p,bool pressed){
        QWindowSystemInterface::handleTabletEvent(window,time+=35,pen,p,
            QPointF(window->mapToGlobal(p.toPoint())),pressed?Qt::LeftButton:Qt::NoButton,
            pressed?.5:0.,0,0,0.,0.,0);
        QWindowSystemInterface::flushWindowSystemEvents();
    };
    auto count=[&]{
        const auto groups=canvas_detail::object(canvas_scene("phenix.ink.pen")).value("groups").toArray();
        return std::count_if(groups.cbegin(),groups.cend(),[](const auto &entry){
            return entry.toObject().value("object").isDouble();
        });
    };
    const auto original=count();
    tablet({330,229},true);
    swipe(left);
    key(Qt::Key_PageDown);
    tablet({430,270},true);tablet({460,270},false);settle();
    if(!check(active()=="1"&&count()>original,"touch and page keys cannot interrupt an in-flight stylus stroke"))return 8;
    const auto ink=count();
    frame({{1,State::Pressed,{}},{2,State::Pressed,{}}});
    frame({{1,State::Released,{}},{2,State::Released,{}}});
    if(!check(active()=="1"&&count()==original,"two-finger tap still undoes drawing"))return 8;
    together(State::Pressed,{});together(State::Released,{});
    if(!check(active()=="1"&&count()==ink,"three-finger tap still redoes without a page turn"))return 8;
    // Hold blank paper by touch, then use the real context action.
    const QPointF paperAt{790,520},paperDelta=paperAt-QPointF(656,358);
    frame({{1,State::Pressed,paperDelta}});
    QEventLoop hold;QTimer::singleShot(700,&hold,&QEventLoop::quit);hold.exec();
    frame({{1,State::Released,paperDelta}});
    auto *paperAction=visual("canvasPagePaperAction");
    if(!check(paperAction,"touch-hold on empty paper offers background settings"))return 8;
    const auto paperButton=sceneCenter(paperAction);
    mouse(QEvent::MouseButtonPress,paperButton,Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,paperButton,Qt::LeftButton,Qt::NoButton);
    if(!check(visual("paperPattern"),"background action opens the page pattern picker"))return 8;
    if(!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/qt-touch-page-paper.png"))return 8;
    return 0;
}

// Adding, moving, naming and removing pages.
int ShellTest::notebook() {
    constexpr auto pen="phenix.ink.pen";
    const auto file=QUrl::fromLocalFile(dir.filePath("mixed-pages.canvas"));
    auto check=[](bool ok,const char *what){
        std::fprintf(stderr,"Notebook %s: %s\n",what,ok?"PASS":"FAIL");return ok;
    };
    auto picker=[&]{
        return visible("notebookPageList")||
            (invoke("notebooksActionsButton","clicked")&&visible("notebookPageList"));
    };
    auto menu=[&](const char *name){return picker()&&invoke(name,"clicked");};
    auto select=[&](const char *id){return picker()&&invoke(id,"clicked");};
    auto page=[&](const char *id,double width,double height,int pattern,double x=32.){
        const auto catalog=canvas->notebookPages();
        if(catalog.value("active").toString()!=id)return false;
        for(const auto &item:catalog.value("pages").toList()){
            const auto row=item.toMap();
            if(row.value("id").toString()==id)return row.value("width_mm").toDouble()==width&&
                row.value("height_mm").toDouble()==height&&row.value("pattern").toInt()==pattern&&
                row.value("x").toDouble()==x;
        }
        return false;
    };
    auto paper=[&](int pattern,int spacing){
        if(!menu("moreNotebookActionsButton")||!invoke("paperSettingsButton","clicked"))return false;
        auto *type=findUi("paperPattern");auto *x=findUi("paperX");
        return type&&x&&type->setProperty("currentIndex",pattern)&&x->setProperty("value",spacing)&&invoke("applyPaperSettings","clicked");
    };
    auto size=[&](const char *button,int index,int orientation){
        const bool add=QByteArray(button)=="addNotebookPageButton";
        if(!picker()||!(add?invoke(button,"triggered"):
           QMetaObject::invokeMethod(findUi("notebookPageSizeDialog"),"begin",Q_ARG(QVariant,QVariant(false)))))return false;
        settle();
        auto *model=findUi("notebookSheetSize"),*direction=findUi("notebookSheetOrientation");
        return model&&direction&&model->setProperty("currentIndex",index)&&direction->setProperty("currentIndex",orientation)&&invoke("applyNotebookSheetSize","clicked");
    };
    auto view=[]{
        return canvas_detail::object(canvas_scene("phenix.ink.pen")).value("view").toObject();
    };
    auto count=[]{
        int n=0;
        for(const auto &group:canvas_detail::object(canvas_scene("phenix.ink.pen")).value("groups").toArray()){
            const auto id=group.toObject().value("object");
            if(!id.isUndefined()&&!id.isNull())++n;
        }
        return n;
    };
    auto stroke=[&](QPointF start,QPointF end){
        static ulong time=2000;
        auto event=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
            time+=32;
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
              window,time,p,QPointF(window->mapToGlobal(p.toPoint())),buttons,button,type,Qt::NoModifier);
        };
        event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        event(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        event(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
    };
    auto saveShot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    // A page's layout and palette are persisted separately.
    // Exercise the color API with real shell layout changes
    // and inspect the committed rendering, not just labels.
    auto linkedPaint=QJsonDocument::fromJson(R"json({
                      "presets":{
                        "Day":{"Ink":{"label":"Ink","rgb":[27,49,90]},"Paper":{"label":"Paper","rgb":[241,226,189]}},
                        "Night":{"Ink":{"label":"Ink","rgb":[28,96,43]},"Paper":{"label":"Paper","rgb":[205,225,215]}}},
                      "active":"Day","paper":{"slot":"Paper","fallback":[241,226,189]}
                    })json").object();
    const auto fixedPaint=QJsonDocument::fromJson(R"json({
                      "presets":{},"active":null,"paper":{"slot":null,"fallback":[213,235,250]}
                    })json").object();
    auto paperRgb=[&](const QJsonObject &expected,const QJsonArray &rgb){
        const auto state=QJsonDocument::fromVariant(canvas->documentPaint()).object();
        return state.value("catalog").toObject()==expected&&state.value("paper_rgb").toArray()==rgb;
    };
    auto inkRgb=[&](const QJsonArray &rgb){
        for(const auto &entry:canvas_detail::object(canvas_scene(pen)).value("groups").toArray()){
            const auto group=entry.toObject();
            if(group.value("object").isNull()||group.value("object").isUndefined())continue;
            for(const auto &item:group.value("paths").toArray()){
                const auto path=item.toObject();
                if(path.value("color").toArray()==rgb||path.value("stroke").toObject().value("color").toArray()==rgb)
                    return true;
            }
        }
        return false;
    };
    if(!check(canvas->open(file)&&size("editNotebookPageButton",5,0)&&
              canvas->setDocumentPaint(linkedPaint.toVariantMap())&&paper(1,32)&&page("1",210,297,1)&&
              paperRgb(linkedPaint,{241,226,189}),"create A4 ruled without replacing linked paper"))return 8;
    canvas->setTool(pen);
    if(!canvas->selectNamedBrushColor(pen,"Ink"))return 8;
    const auto a4View=view();
    const auto a4=canvas_detail::viewTransform(a4View);
    stroke(a4.map(QPointF(200,180)),a4.map(QPointF(950,180)));
    if(!check(count()==1&&inkRgb({27,49,90}),"linked ink starts inside and crosses the edge"))return 8;
    const auto outside=a4.map(QPointF(835,180)).toPoint();
    const auto inside=a4.map(QPointF(700,180)).toPoint();
    stroke(outside,QPointF(outside)+QPointF(20,30));
    if(!check(count()==1,"reject a press outside the sheet"))return 8;
    settle();
    const auto frame=window->grabWindow();
    const auto dpr=frame.devicePixelRatio();
    if(!check(frame.rect().contains(outside*dpr)&&frame.rect().contains(inside*dpr)&&
            frame.pixelColor(outside*dpr)==window->property("uiPasteboard").value<QColor>()&&
            qGray(frame.pixel(inside*dpr))<120,"clip crossing ink on screen")||
        !saveShot("qt-notebook-a4"))return 8;
    // Rotate and zoom around the same on-sheet anchor, then
    // sample opposite sides along the same retained stroke.
    const auto anchor=QPointF(700,180);
    auto rotated=a4View;
    rotated["scale"]=a4View.value("scale").toDouble()*1.12;
    rotated["rotation"]=.32;
    const auto origin=a4.map(anchor)-canvas_detail::viewTransform(rotated).map(anchor)+
        canvas_detail::viewTransform(rotated).map(QPointF());
    rotated["offset"]=QJsonObject{{"x",origin.x()},{"y",origin.y()}};
    auto setView=[&](const QJsonObject &data){
        if(!canvas_view(QJsonDocument(data).toJson(QJsonDocument::Compact).constData()))return false;
        canvas->setTool("phenix.navigation.pan");canvas->setTool(pen);settle();return true;
    };
    if(!setView(rotated))return 8;
    const auto posed=canvas_detail::viewTransform(rotated);
    const auto turned=window->grabWindow();
    const auto turnInside=posed.map(QPointF(700,180)).toPoint()*turned.devicePixelRatio();
    const auto turnOutside=posed.map(QPointF(835,180)).toPoint()*turned.devicePixelRatio();
    if(!check(turned.rect().contains(turnInside)&&turned.rect().contains(turnOutside)&&
        qGray(turned.pixel(turnInside))<120&&turned.pixelColor(turnOutside)==window->property("uiPasteboard").value<QColor>(),"clip paper and crossing ink under zoom and rotation")||
        !saveShot("qt-notebook-a4-rotated"))return 8;
    canvas->setTool("phenix.navigation.pan");
    stroke(turnOutside,turnOutside+QPoint(42,35));
    if(!check(view()!=rotated&&count()==1,"allow navigation starting beyond paper")||!setView(a4View))return 8;
    if(!check(size("addNotebookPageButton",0,0)&&paper(4,24)&&page("2",0,0,4,24)&&count()==0,"append isolated infinite dots page"))return 8;
    canvas->undo();
    if(!check(count()==0,"must not undo previous-page ink"))return 8;
    if(!canvas->setDocumentPaint(fixedPaint.toVariantMap())||!paper(4,24)||
       !canvas->setParameter(pen,"color",QVariantList{103,35,20}))return 8;
    stroke({380,365},{640,365});
    if(!check(count()==1&&inkRgb({103,35,20})&&paperRgb(fixedPaint,{213,235,250}),"store literal ink and fixed paper on infinite page")||
       !saveShot("qt-notebook-infinite"))return 8;
    if(!check(size("addNotebookPageButton",3,1)&&paper(2,40)&&page("3",594,420,2,40)&&count()==0,"append A2 landscape rectangular grid"))return 8;
    const auto a2View=view();
    const auto sheet=canvas_detail::viewTransform(a2View);
    stroke(sheet.map(QPointF(500,400)),sheet.map(QPointF(900,440)));
    if(!check(count()==1,"paint distinct ink on A2")||!saveShot("qt-notebook-a2"))return 8;
    if(!check(select("notebookPage-1")&&page("1",210,297,1)&&view()==a4View&&count()==1,"return to A4 with its ink, pattern and view"))return 8;
    canvas->undo();
    if(!check(count()==0,"undo uses the reopened page’s own in-session history"))return 8;
    canvas->redo();
    if(!check(count()==1,"redo restores only the active page’s ink"))return 8;
    linkedPaint["active"]="Night";
    if(!check(canvas->setDocumentPaint(linkedPaint.toVariantMap())&&page("1",210,297,1)&&
        paperRgb(linkedPaint,{205,225,215})&&inkRgb({28,96,43}),"palette switch recolors only the linked finite page"))return 8;
    if(!check(select("notebookPage-2")&&page("2",0,0,4,24)&&count()==1&&
        paperRgb(fixedPaint,{213,235,250})&&inkRgb({103,35,20}),"other page retains its own layout and literal colors"))return 8;
    if(!check(select("notebookPage-3")&&canvas->save()&&canvas->open(file)&&page("3",594,420,2,40)&&view()==a2View&&count()==1,"reopen restores A2 active page and its local view"))return 8;
    if(!check(select("notebookPage-2")&&page("2",0,0,4,24)&&count()==1&&
        paperRgb(fixedPaint,{213,235,250})&&inkRgb({103,35,20}),"reopen restores infinite page layout and literal colors"))return 8;
    if(!check(select("notebookPage-1")&&page("1",210,297,1)&&count()==1&&
        paperRgb(linkedPaint,{205,225,215})&&inkRgb({28,96,43}),"reopen restores finite page layout, links and fallbacks")||
        !picker()||!saveShot("qt-notebook-pages"))return 8;
    return 0;
}

// Paper colors, patterns and sizes.
int ShellTest::paper() {
    using namespace canvas_paper;
    // Verify pattern phase stays in document space under a
    // rotated/panned view, including negative coordinates.
    const auto view=QTransform::fromTranslate(90,60).rotate(27).scale(1.5,1.5);
    const QRectF sampleBounds(0,0,200,180);
    Style probe;probe.pattern=Pattern::Dots;probe.x=24.;probe.y=16.;
    int dotted=0,lined=0;
    bool expectedMark=false;
    auto inspectDot=[&](QPointF p){
        ++dotted;
        expectedMark|=QLineF(p,view.map(QPointF(-24,16))).length()<1e-8;
    };
    auto inspectLine=[&](QPointF,QPointF){++lined;};
    visit(probe,view,sampleBounds,inspectLine,inspectDot);
    if(!expectedMark||dotted<10||lined)return 8;
    dotted=0;
    visit(probe,QTransform::fromScale(.1,.1),sampleBounds,inspectLine,inspectDot);
    if(dotted||lined)return 8;
    probe.pattern=Pattern::Ruled;
    visit(probe,view,sampleBounds,[&](QPointF a,QPointF b){
        const auto inv=view.inverted();
        if(std::abs(inv.map(a).y()-inv.map(b).y())>1e-8)expectedMark=false;
        ++lined;
    },inspectDot);
    if(dotted||lined<3||!expectedMark)return 8;
    // Drive the production dialog, then check the persisted
    // preference and rendered scene (not only a model value).
    const QVariant previous=canvas->uiPreference("paperStyle",QString("{}"));
    const auto restore=qScopeGuard([&]{canvas->setUiPreference("paperStyle",previous);});
    auto openPaper=[&]{
        return invoke("notebooksActionsButton","clicked")&&invoke("moreNotebookActionsButton","clicked")&&
               invoke("paperSettingsButton","clicked")&&visible("paperSettings");
    };
    if(!openPaper())return 8;
    if(!artifacts.isEmpty()&&!capture("qt-canvas-paper-settings"))return 8;
    auto *pattern=findUi("paperPattern");
    auto *customPaper=findUi("customPaper");
    auto *paperColor=findUi("paperColor");
    if(!pattern||!customPaper||!paperColor||!customPaper->setProperty("checked",true)||
       !paperColor->setProperty("text","#384c6a"))return 8;
    for(const auto &[index,name]:std::vector<std::pair<int,QString>>{
            {1,"ruled"},{2,"rectangular"},{3,"hexagonal"},{4,"dots"}}) {
        if(index!=1&&!openPaper())return 8;
        if(!pattern->setProperty("currentIndex",index)||!invoke("applyPaperSettings","clicked"))return 8;
        const auto style=QJsonObject::fromVariantMap(canvas->pagePaperStyle());
        if(style.value("pattern").toInt()!=index)return 8;
        // The generic tool controls consume this descriptor.
        // It must offer only modes supported by the selected paper.
        const QString lineTool="phenix.geometry.line-tool";
        const auto params=canvas->menu(lineTool).value("panel").toMap().value("parameters").toList();
        QStringList modes;
        for(const auto &parameter:params){
            const auto p=parameter.toMap();
            if(p.value("key").toString()!="snap_to_paper")continue;
            for(const auto &choice:p.value("kind").toMap().value("choices").toList())
                modes.append(choice.toList().value(1).toString());
        }
        const QStringList expected=index==1?QStringList{"off","lines"}:
            index==4?QStringList{"off","points"}:QStringList{"off","lines","points","both"};
        if(modes!=expected){
            std::fprintf(stderr,"Paper snap descriptor mismatch for %s: %s\n",qPrintable(name),qPrintable(modes.join(",")));
            return 8;
        }
        const auto frame=window->grabWindow();
        if(frame.isNull())return 8;
        const QRect region=frame.rect().adjusted(frame.width()/3,frame.height()/3,
                                               -frame.width()/3,-frame.height()/3);
        const auto applied=canvas_paper::Style::fromPreferences(style.toVariantMap());
        if(applied.color!=QColor("#384c6a"))return 8;
        const int delta=applied.mark().red()-applied.color.red();
        int marks=0,base=0;
        for(int y=region.top();y<=region.bottom();++y)
            for(int x=region.left();x<=region.right();++x)
                {
                    const auto pixel=frame.pixelColor(x,y);
                    const int diff=pixel.red()-applied.color.red();
                    if(pixel==applied.color)++base;
                    else if(diff>=delta/4&&diff<=delta &&
                            pixel.blue()-applied.color.blue()>0 &&
                            pixel.blue()-applied.color.blue()<=delta)++marks;
                }
        if(marks<20||base<region.width()*region.height()/2){
            std::fprintf(stderr,"Paper did not paint %s: %d mark pixels\n",qPrintable(name),marks);
            return 8;
        }
        if(!artifacts.isEmpty()&&!capture(QString("qt-canvas-paper-")+name))return 8;
    }
    // Exercise the named chip and the live Qt pointer route,
    // not a programmatically pre-enabled parameter. Check a
    // finite first page, an infinite second page, and return.
    constexpr auto lineTool="phenix.geometry.line-tool";
    constexpr auto penTool="phenix.ink.pen";
    const auto patternStyle=[](int kind){return QVariantMap{{"pattern",kind},{"x",32.},{"y",32.}};};
    auto paperMode=[&]{return window->property("paperSnapMode").toString();};
    auto setIdentity=[&]{
        if(!canvas_view("{\"offset\":{\"x\":0,\"y\":0},\"scale\":1}"))return false;
        canvas->setTool(penTool);
        settle();
        if(visible("paperSnapToggle"))return false; // no freehand snap control
        canvas->setTool(lineTool); settle();
        return visible("paperSnapToggle");
    };
    auto choose=[&](const QString &mode){
        if(paperMode()==mode)return true;
        const auto item=QString("paperSnapChoice-%1").arg(mode).toUtf8();
        if(!invoke("paperSnapToggle","clicked")||!visible("paperSnapMenu")||
           !visible(item.constData())||!invoke(item.constData(),"triggered")||
           !invoke("paperSnapMenu","close"))return false;
        return paperMode()==mode;
    };
    QPointingDevice pen("Paper test pen",4567,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1);
    auto line=[&](QPointF from,QPointF to,QPointF expectedStart,QPointF expectedEnd,bool stylus,bool checkMarker){
        static ulong ms=1500;
        auto send=[&](QPointF point,QEvent::Type mouse,QEvent::Type tablet,Qt::MouseButton button,Qt::MouseButtons buttons){
            const auto pos=canvas->mapToScene(point);
            const auto global=QPointF(window->mapToGlobal(pos.toPoint()));
            ms+=40;
            if(stylus){
                QTabletEvent event(tablet,&pen,pos,global,buttons?0.65:0.,0,0,0,0,0,Qt::NoModifier,button,buttons);
                event.setTimestamp(ms);
                QCoreApplication::sendEvent(window,&event);
            }else{
                QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
                    window,ms,pos,global,buttons,button,mouse,Qt::NoModifier);
            }
            QCoreApplication::processEvents();
        };
        if(!stylus)send(from,QEvent::MouseMove,QEvent::TabletMove,Qt::NoButton,Qt::NoButton);
        send(from,QEvent::MouseButtonPress,QEvent::TabletPress,Qt::LeftButton,Qt::LeftButton);
        send(to,QEvent::MouseMove,QEvent::TabletMove,Qt::NoButton,Qt::LeftButton);
        settle();
        bool marker=true;
        if(checkMarker){
            const auto frame=window->grabWindow();
            const auto spot=canvas->mapToScene(expectedEnd);
            const double ratio=frame.devicePixelRatio();
            const QPoint pixel(qRound(spot.x()*ratio),qRound(spot.y()*ratio));
            const auto area=QRect(pixel-QPoint(10,10),QSize(21,21)).intersected(frame.rect());
            marker=false;
            for(int y=area.top();y<=area.bottom()&&!marker;++y)
                for(int x=area.left();x<=area.right()&&!marker;++x){
                    const auto c=frame.pixelColor(x,y);
                    // Match the construction accent, not a coincident ink
                    // line or the previous green snap theme.
                    const auto close=[&](const QColor &tone){
                        return std::abs(c.red()-tone.red())<=10&&std::abs(c.green()-tone.green())<=10&&
                            std::abs(c.blue()-tone.blue())<=10;
                    };
                    marker=close(QColor(28,73,165))||close(QColor(163,203,255))||
                        close(QColor(9,24,65))||close(QColor(232,242,255));
                }
            if(!artifacts.isEmpty()&&!capture("qt-canvas-paper-snap-target"))return false;
            if(!marker)std::fprintf(stderr,"Paper snap target marker absent at %d,%d\n",pixel.x(),pixel.y());
        }
        send(to,QEvent::MouseButtonRelease,QEvent::TabletRelease,Qt::LeftButton,Qt::NoButton);
        settle();
        const auto scene=canvas_detail::object(canvas_scene(lineTool));
        auto pointMatches=[](const QJsonArray &cmd,const QString &verb,const QPointF &expected){
            return cmd.size()==3&&cmd.at(0).toString()==verb&&
                QLineF({cmd.at(1).toDouble(),cmd.at(2).toDouble()},expected).length()<.05;
        };
        for(const auto &group:scene.value("groups").toArray()){
            if(group.toObject().value("object").isNull())continue;
            for(const auto &path:group.toObject().value("paths").toArray()){
                const auto commands=path.toObject().value("commands").toArray();
                if(commands.size()==2&&pointMatches(commands.at(0).toArray(),"M",expectedStart)&&
                    pointMatches(commands.at(1).toArray(),"L",expectedEnd))return marker;
            }
        }
        std::fprintf(stderr,"Paper snap %s failed: %s to %s (marker %d, enabled %d): %s\n",qPrintable(paperMode()),
            qPrintable(QString::number(expectedStart.x())),qPrintable(QString::number(expectedEnd.x())),int(marker),
            int(canvas->isEnabled()),QJsonDocument(scene).toJson(QJsonDocument::Compact).constData());
        return false;
    };
    if(!canvas->setNotebookPageSize({{"size","iso"},{"number",4}})||
       !canvas->setPaperStyle(patternStyle(4))||!setIdentity()||paperMode()!="off"){
        std::fprintf(stderr,"Finite dotted page setup failed (mode %s): %s\n",
            qPrintable(paperMode()),qPrintable(canvas->error()));return 8;
    }
    if(!choose("points")){
        std::fprintf(stderr,"Dotted opt-in control didn't select Points (mode %s): %s\n",
            qPrintable(paperMode()),qPrintable(canvas->error()));return 8;
    }
    if(!line({98,98},{194,162},{96,96},{192,160},true,true)){
        std::fprintf(stderr,"Finite dotted stylus snap or indicator failed\n");return 8;
    }
    if(!canvas->addNotebookPage({{"size","infinite"},{"pattern",1},{"x",32.},{"y",32.}})||
       !setIdentity()||paperMode()!="off"||!canvas->selectNotebookPage("1")||
       !setIdentity()||paperMode()!="points"||!canvas->selectNotebookPage("2")||
       !setIdentity()||!choose("lines")||!line({250,354},{410,354},{250,352},{410,352},false,false)){
        std::fprintf(stderr,"Paper mode filtering/restoration or ruled capture failed\n");return 8;
    }
    if(!canvas->setPaperStyle(patternStyle(2))||!choose("both")||
       !line({258,226},{418,258},{256,224},{416,256},false,false)){
        std::fprintf(stderr,"Rectangular grid Both capture failed\n");return 8;
    }
    // Two distant hex edge midpoints verify nearby projection
    // without an existing artwork target nearby.
    if(!canvas->setPaperStyle(patternStyle(3))||!choose("lines")||
       !line({288,307},{384,307},{288,176.*std::sqrt(3.)},{384,176.*std::sqrt(3.)},false,false)){
        std::fprintf(stderr,"Hex edge capture failed\n");return 8;
    }
    return 0;
}
