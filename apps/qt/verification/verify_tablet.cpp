// Everyday work on a tablet.
#include "verification.h"

// Everyday work on a tablet: zoom, rotation, menus and gestures.
int ShellTest::tabletUx() {
    const bool zoomUxTest=args.contains("--zoom-ux-test");
    auto check=[](bool pass,const char *label){
        std::fprintf(stderr,"Tablet UX: %s: %s\n",label,pass?"PASS":"FAIL");
        return pass;
    };
    auto point=[&](const char *name){
        auto *q=qobject_cast<QQuickItem*>(findUi(name));
        return q&&q->isVisible()?q->mapToScene(QPointF(q->width()/2,q->height()/2)):QPointF(-1,-1);
    };
    auto m=[&](QEvent::Type phase,QPointF p,Qt::MouseButton trigger,Qt::MouseButtons held){
        static ulong t=12000;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window,t+=20,p,QPointF(window->mapToGlobal(p.toPoint())),held,trigger,phase,Qt::NoModifier);
    };
    auto drag=[&](QPointF a,QPointF b){
        m(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
        for(int i=1;i<=8;++i)m(QEvent::MouseMove,a+(b-a)*i/8.,Qt::NoButton,Qt::LeftButton);
        m(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
        settle();
    };
    auto click=[&](const char *name){
        const auto p=point(name);if(p.x()<0)return false;drag(p,p);return true;
    };
    auto shot=[&](const char *name){return artifacts.isEmpty()||capture(name);};
    const auto fixture=QUrl::fromLocalFile(dir.filePath("Design notebook.canvas"));
    if(!canvas->open(fixture)||!canvas->setNotebookPageSize({{"size","iso"},{"number",4},{"pattern",1},{"x",32},{"y",32}}))
        return 8;
    canvas->setTool("phenix.ink.pen");
    const auto rotateAt=canvas->mapToScene({canvas->width()/2.,canvas->height()/2.});
    ulong nativeStamp=100000;
    const auto rotate=[&](Qt::NativeGestureType kind,double amount){
        QNativeGestureEvent event(kind,QPointingDevice::primaryPointingDevice(),2,rotateAt,rotateAt,
                                  QPointF(window->mapToGlobal(rotateAt.toPoint())),amount,{});
        event.setTimestamp(nativeStamp+=10000); // deterministic low-velocity fixture
        QCoreApplication::sendEvent(window,&event);
    };
    const auto originalScale=canvas->viewScale();
    settle();
    rotate(Qt::BeginNativeGesture,0.);
    rotate(Qt::RotateNativeGesture,27.);
    if(!check(visible("viewportContactAxis"),"the shared angle rim appears while twisting")||
       (!artifacts.isEmpty()&&!window->grabWindow().save(artifacts+"/tablet-ux-rotation-level.png")))return 8;
    rotate(Qt::EndNativeGesture,0.);
    settle();
    const auto previousRotation=canvas->viewRotation();
    if(!check(visible("viewportRotationLock")&&click("viewportRotationLock")&&
              !canvas->rotationEnabled()&&canvas->viewRotation()==previousRotation&&
              click("viewportRotationLock")&&canvas->rotationEnabled()&&
              canvas->viewRotation()==previousRotation,
              "rotation lock is reachable and preserves the current angle"))return 8;
    if(!check(click("viewportZoomLock")&&!canvas->zoomEnabled()&&canvas->rotationEnabled()&&
              shot("tablet-ux-zoom-locked")&&click("viewportZoomLock")&&canvas->zoomEnabled(),
              "zoom has its own lock"))return 8;
    auto *rotationReadout=findUi("viewportRotationReadout");
    if(!check(!visible("viewportContactAxis")&&rotationReadout&&visible("viewportRotationReadout")&&
              rotationReadout->property("text").toString().contains("27°")&&shot("tablet-ux-rotation-readout"),
              "canvas status shows the current free rotation")||
       !check(click("viewportRotationReadout")&&qAbs(canvas->viewRotation())<1.e-8&&
              qAbs(canvas->viewScale()-originalScale)<1.e-8&&
              rotationReadout->property("text").toString()=="0°",
              "tapping rotation status resets only the angle"))return 8;
    const auto priorView=canvas->extensionView();
    const auto near=[](double a,double b){return qAbs(a-b)<1.e-8;};
    const auto setView=[&](const QJsonObject &v){
        if(!canvas_view(QJsonDocument(v).toJson(QJsonDocument::Compact).constData()))return false;
        canvas->extensionViewChanged();return true;
    };
    const QJsonObject zoomView{{"scale",1.},{"offset",QJsonObject{{"x",0.},{"y",0.}}}};
    const auto zoomShot=[&](const QString &file){
        QEventLoop frame;QTimer::singleShot(45,&frame,&QEventLoop::quit);frame.exec();
        return artifacts.isEmpty()||window->grabWindow().save(artifacts+'/'+file+".png");
    };
    canvas->setSnapViewZoom(true);
    if(!setView(zoomView))return 8;
    rotate(Qt::BeginNativeGesture,0.);
    rotate(Qt::ZoomNativeGesture,-.06); // 94%, before any snap.
    const auto *zoomRing=findUi("viewportZoomActiveRing");
    const auto *innerLabel=findUi("viewportZoomGuideLabel-0.3333333333333333");
    const double fixedSize=zoomRing?zoomRing->property("width").toDouble():0.;
    if(!check(fixedSize>0.&&innerLabel&&!visible("viewportZoomGuideLabel-0.3333333333333333")&&
              visible("viewportZoomGuide-0.75")&&visible("viewportZoomGuide-1")&&
              !visible("viewportZoomGuide-3")&&visible("viewportZoomGuide-4")&&
              near(canvas->viewScale(),.94)&&zoomShot("tablet-ux-zoom-free-near-unity"),
              "nearby stops remain visible, while far minor rings thin before the major landmarks"))return 8;
    rotate(Qt::ZoomNativeGesture,.5/.94-1.);
    const auto *unityRing=findUi("viewportZoomGuide-1");
    const auto *unityLabel=qobject_cast<const QQuickItem *>(findUi("viewportZoomGuideLabel-1"));
    const auto *unityShape=qobject_cast<const QQuickItem *>(unityRing);
    const auto *cue=findUi("viewportZoomSnapCue");
    const auto labelFits=[](const QQuickItem *label,const QQuickItem *ring){
        if(!label||!ring)return false;
        const QPointF center(ring->width()/2.,ring->height()/2.);
        for(const auto x:{0.,label->width()})for(const auto y:{0.,label->height()}) {
            const auto corner=label->mapToItem(ring,{x,y})-center;
            if(std::hypot(corner.x(),corner.y())>=ring->width()/2.)return false;
        }
        return true;
    };
    if(!check(zoomRing&&unityRing&&unityLabel&&visible("viewportZoomGuide-1")&&
              visible("viewportZoomGuideLabel-1")&&
              unityLabel->property("text").toString()=="100%"&&
              labelFits(unityLabel,unityShape)&&near(canvas->viewScale(),.5)&&
              near(zoomRing->property("width").toDouble(),fixedSize)&&
              near(unityRing->property("width").toDouble(),std::sqrt(2.)*fixedSize)&&
              cue&&cue->property("wasLatched").toBool()&&zoomShot("tablet-ux-zoom-50-and-100"),
              "at 50% the current ring is unchanged and 100% uses square-root spacing and labeled inside"))return 8;
    rotate(Qt::ZoomNativeGesture,-.26); // 50% × .74 = 37%.
    if(!check(visible("viewportZoomGuideLabel-0.3333333333333333")&&
              near(zoomRing->property("width").toDouble(),fixedSize)&&
              zoomShot("tablet-ux-zoom-37-and-33"),
              "deeper pinch brings the smaller 33.3% guide out from the center"))return 8;
    rotate(Qt::ZoomNativeGesture,1.25/.37-1.);
    zoomRing=findUi("viewportZoomActiveRing");
    unityRing=findUi("viewportZoomGuide-1");
    if(!check(zoomRing&&unityRing&&visible("viewportZoomGuide-1")&&
              near(canvas->viewScale(),1.25)&&near(zoomRing->property("width").toDouble(),fixedSize)&&
              near(unityRing->property("width").toDouble(),fixedSize/std::sqrt(1.25))&&cue&&
              canvas->viewZoomSnapLatched()&&cue->property("wasLatched").toBool()&&
              near(cue->property("lastStop").toDouble(),1.25)&&zoomShot("tablet-ux-zoom-125-and-100"),
              "at 125% the 100% guide has moved inward while the fixed ring signals the new snap"))return 8;
    rotate(Qt::EndNativeGesture,0.);
    if(!setView(zoomView))return 8;
    rotate(Qt::BeginNativeGesture,0.);
    rotate(Qt::ZoomNativeGesture,.324); // 132.4% raw, 4/3 exact.
    auto *zoomCenter=findUi("viewportZoomCenterValue");
    if(!check(canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),4./3.)&&
              visible("viewportZoomRings")&&zoomCenter&&zoomCenter->property("text").toString()=="133.3%"&&
              zoomShot("tablet-ux-zoom-rings"),
              "zoom shows rings and the actual percent at an exact 4:3 stop"))return 8;
    rotate(Qt::ZoomNativeGesture,.013);
    if(!check(canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),4./3.),
              "small movement near the guide does not flicker"))return 8;
    rotate(Qt::RotateNativeGesture,24.);
    if(!check(visible("viewportContactAxis")&&visible("viewportZoomRings")&&zoomShot("tablet-ux-zoom-and-rotation"),
              "one blue rim shows both zoom and rotation"))return 8;
    rotate(Qt::ZoomNativeGesture,.035);
    if(!check(!canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),1.324*1.013*1.035),
              "incremental zoom escapes the guide without trapping the camera"))return 8;
    rotate(Qt::EndNativeGesture,0.);
    if(!check(!visible("viewportZoomRings")&&visible("viewportZoomReadout")&&
              click("viewportZoomReadout")&&near(canvas->viewScale(),1.)&&qAbs(canvas->viewRotation())>.1,
              "zoom status resets the scale without resetting the angle"))return 8;
    canvas->setSnapViewZoom(false);
    if(!setView(zoomView))return 8;
    rotate(Qt::BeginNativeGesture,0.);rotate(Qt::ZoomNativeGesture,.324);
    zoomRing=findUi("viewportZoomActiveRing");
    const auto *freeGuide=findUi("viewportZoomGuide-1.25");
    if(!check(!canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),1.324)&&visible("viewportZoomRings")&&
              zoomRing&&freeGuide&&visible("viewportZoomGuide-1.25")&&near(freeGuide->property("width").toDouble(),
                  zoomRing->property("width").toDouble()*std::sqrt(1.25/1.324)),
              "free zoom keeps blended guide proportions when snapping is off"))return 8;
    rotate(Qt::EndNativeGesture,0.);
    canvas->setSnapViewZoom(true);
    auto wheelView=zoomView;wheelView["scale"]=.99;
    if(!setView(wheelView))return 8;
    ulong wheelStamp=500000;
    const auto zoomWheel=[&](int delta){
        QWheelEvent event(rotateAt,QPointF(window->mapToGlobal(rotateAt.toPoint())),{},QPoint(0,delta),
                          Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        event.setTimestamp(wheelStamp+=100);
        QCoreApplication::sendEvent(canvas,&event);
    };
    zoomWheel(7);zoomWheel(7);
    if(!check(canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),1.)&&visible("viewportZoomRings"),
              "small wheel events acquire a 100% stop without hiding the HUD"))return 8;
    zoomWheel(30);
    if(!check(!canvas->viewZoomSnapLatched()&&near(canvas->viewScale(),.99*std::pow(1.0015,44)),
              "wheel zoom releases from accumulated raw motion"))return 8;
    settle();
    if(!check(!visible("viewportZoomRings"),"wheel feedback clears after the gesture becomes idle"))return 8;
    if(zoomUxTest)return 0;
    if(!setView(priorView))return 8;
    drag({450,210},{755,340});
    drag({470,255},{720,520});
    if(!canvas->renameNotebookPage("1","Lecture notes")||
       !canvas->addNotebookPage({{"size","infinite"},{"pattern",4},{"x",32},{"y",32}}))return 8;
    drag({770,180},{980,290});
    drag({815,363},{983,208});
    if(!canvas->renameNotebookPage("2","Idea board")||
       !canvas->addNotebookPage({{"size","iso"},{"number",2},{"landscape",true},{"pattern",2},{"x",32},{"y",32}}))return 8;
    drag({570,420},{862,520});
    if(!canvas->renameNotebookPage("3","Diagram")||!canvas->save())return 8;
    if(!check(click("notebooksActionsButton")&&visible("currentNotebookName")&&shot("tablet-ux-notebook"),
              "notebook title and document actions are visible")||
       !check(visible("notebookPagePicker")&&visible("addNotebookPageButton"),"page controls are in the first Notebook view"))return 8;
    const auto pageView=[&]{
        return canvas_detail::object(canvas_scene("phenix.ink.pen")).value("view").toObject();
    };
    const auto projectedPaper=[&](double w,double h){
        const auto v=pageView();
        const auto origin=v.value("offset").toObject();
        const auto scale=v.value("scale").toDouble()*96./25.4;
        return QRectF(origin.value("x").toDouble(),origin.value("y").toDouble(),w*scale,h*scale);
    };
    const auto edge=[&](const char *name){return window->property(name).toReal();};
    const auto widthMatches=[&](QRectF paper){
        return qAbs(paper.left()-edge("guidanceLeft")-16.)<1.&&
               qAbs(paper.right()-edge("guidanceRight")+16.)<1.;
    };
    if(!check(click("fitNotebookPage")&&widthMatches(projectedPaper(594.,420.))&&
              projectedPaper(594.,420.).bottom()<canvas->height(),
              "Fit page contains an A2 landscape page in the dock-adjusted canvas"))return 8;
    if(!canvas->selectNotebookPage("1"))return 8;
    settle();
    if(!canvas_view(R"({"offset":{"x":200,"y":110},"scale":2,"rotation":0.65})"))return 8;
    if(!check(click("fitNotebookPage")&&qAbs(canvas->viewRotation())<1.e-6&&
              projectedPaper(210.,297.).right()<edge("guidanceRight")&&
              projectedPaper(210.,297.).bottom()<canvas->height(),
              "Fit page restores an upright A4 page after zoom and rotation"))return 8;
    const double a4FitScale=canvas->viewScale();
    // A zoom status tab can be visible even on an upright page.
    // Fit Width starts below that actual chrome, not an assumed top.
    const auto *status=findUi("interactionStatusStrip");
    const double statusHeight=visible("interactionStatusStrip")&&status?status->property("height").toReal():0.;
    const double fitWidthTop=std::max(edge("safeMargin"),edge("guidanceTop")+edge("guidanceContentInset")+statusHeight)+16.;
    if(!check(click("fitNotebookWidth")&&canvas->viewScale()>a4FitScale&&
              widthMatches(projectedPaper(210.,297.))&&
              qAbs(projectedPaper(210.,297.).top()-fitWidthTop)<1.&&
              projectedPaper(210.,297.).bottom()>canvas->height(),
              "Fit width leaves the top of a tall page visible at reading width")||
       !shot("tablet-ux-fit-width"))return 8;
    const auto a4ReadingView=pageView();
    if(!click("nextNotebookPage")||
       !check(!visible("fitNotebookPage")&&!visible("fitNotebookWidth"),
              "Infinite pages offer neither finite-paper action")||
       !click("previousNotebookPage")||
       !check(pageView()==a4ReadingView,"Fitted viewport is restored when revisiting its page")||
       !canvas->selectNotebookPage("3"))return 8;
    settle();
    for(int i=0;i<20;++i){
        auto *one=findUi("notebookThumbnail-1");
        auto *two=findUi("notebookThumbnail-2");
        if(one&&two&&one->property("status").toInt()==1&&two->property("status").toInt()==1)break;
        settle();
    }
    const auto thumb=[&](const char *id){
        if(auto *item=findUi(id))return item->property("source").toUrl().toString();
        return QString{};
    };
    const auto first=thumb("notebookThumbnail-1"),second=thumb("notebookThumbnail-2");
    if(!check(first.startsWith("data:image/png")&&second.startsWith("data:image/png")&&first!=second,
              "stored pages have distinct thumbnail images")||
       !check(canvas->notebookPages().value("active").toString()=="3","thumbnails do not switch pages"))return 8;
    if(!click("keepPagesOpen")||!click("notebookPage-2")||
       !check(visible("notebookPagePicker")&&canvas->notebookPages().value("active").toString()=="2",
              "wide sidebar stays open while navigating")||!shot("tablet-ux-pages")||
       !invoke("notebookPagePicker","close"))return 8;
    if(!click("notebooksActionsButton")||!click("shareNotebookButton")||
       !check(visible("shareNotebookPanel")&&shot("tablet-ux-share"),"Share is in the Notebook panel"))return 8;
    if(!click("chooseExportRegion")||!visible("exportFrameArea"))return 8;
    m(QEvent::MouseButtonPress,{718,150},Qt::LeftButton,Qt::LeftButton);
    m(QEvent::MouseMove,{1070,465},Qt::NoButton,Qt::LeftButton);
    if(!shot("tablet-ux-export-frame"))return 8;
    m(QEvent::MouseButtonRelease,{1070,465},Qt::LeftButton,Qt::NoButton);
    settle();
    auto *share=findUi("shareNotebookPanel");
    const auto frame=share?share->property("frame").toRectF():QRectF{};
    if(!check(!frame.isEmpty()&&visible("shareNotebookPanel")&&shot("tablet-ux-selected-region"),"region drag returns to Share with a frame"))return 8;
    const auto out=artifacts.isEmpty()?dir.path():artifacts;
    const auto png=out+"/tablet-ux-output-region.png";
    const auto whole=out+"/tablet-ux-output-page.png";
    const auto awaitOutput=[&]{
        for(int i=0;i<30&&canvas->pageExportBusy();++i)settle();
        return !canvas->pageExportBusy();
    };
    if(!canvas->exportPages(QUrl::fromLocalFile(png),"png",{},frame,false)||!awaitOutput())return 8;
    const QImage exported(png);
    if(!check(!exported.isNull()&&exported.width()==2400&&exported.height()>1500&&
              exported.pixelColor(0,0).alpha()==0,"framed output PNG has the requested ratio and transparent paper"))return 8;
    qsizetype painted=0;
    for(int y=0;y<exported.height();y+=9)for(int x=0;x<exported.width();x+=9)
        if(exported.pixelColor(x,y).alpha()>100)++painted;
    if(!check(painted>25,"export contains actual ink"))return 8;
    auto *format=findUi("exportFormat");
    auto *scope=findUi("exportPageScope");
    const auto jpeg=out+"/tablet-ux-output-region.jpg";
    if(!format||!scope||!format->setProperty("currentIndex",1)||
       !canvas->exportPages(QUrl::fromLocalFile(jpeg),"jpeg",{},frame,false)||!awaitOutput())return 8;
    const QImage lossy(jpeg);
    if(!check(!lossy.isNull()&&lossy.size()==exported.size()&&!lossy.hasAlphaChannel()&&
              qGray(lossy.pixel(0,0))>245,"JPEG matches the selected region and uses a white matte"))return 8;
    if(!format->setProperty("currentIndex",2)||!scope->setProperty("currentIndex",1)||
       !check(!visible("chooseExportRegion")&&click("chooseExportPages")&&visible("exportPagePicker"),
              "PDF selection exposes page scope instead of region controls")||
       !click("exportPageChoice-3")||!click("exportPageChoice-1")||
       !invoke("exportPagePicker","accept")||
       !check(share->property("selectedIds").toList().size()==2&&shot("tablet-ux-pdf-selected"),
              "selection from the PDF page picker appears in the export panel"))return 8;
#ifndef Q_OS_ANDROID
    const auto selectedPdf=out+"/tablet-ux-selected-pages.pdf";
    const auto completePdf=out+"/tablet-ux-notebook.pdf";
    if(!canvas->exportPages(QUrl::fromLocalFile(selectedPdf),"pdf",{"3","1"},{},false)||!awaitOutput()||
       !canvas->exportPages(QUrl::fromLocalFile(completePdf),"pdf",{"1","2","3"},{},false)||!awaitOutput())return 8;
    QPdfDocument picked(nullptr),book(nullptr);
    const auto pageSize=[&](QPdfDocument &pdf,int n,double w,double h){
        const auto size=pdf.pagePointSize(n);
        return std::abs(size.width()-w*72/25.4)<2&&std::abs(size.height()-h*72/25.4)<2;
    };
    if(!check(picked.load(selectedPdf)==QPdfDocument::Error::None&&picked.pageCount()==2&&
              pageSize(picked,0,210,297)&&pageSize(picked,1,594,420),
              "selected PDF follows notebook order and preserves both physical sheet sizes")||
       !check(book.load(completePdf)==QPdfDocument::Error::None&&book.pageCount()==3&&
              pageSize(book,0,210,297)&&pageSize(book,1,297,210)&&pageSize(book,2,594,420),
              "whole notebook PDF fits infinite artwork to landscape A4 among fixed pages"))return 8;
    for(int i=0;i<book.pageCount();++i){
        const auto size=book.pagePointSize(i);
        const auto preview=book.render(i,(size*(480/qMax(size.width(),size.height()))).toSize());
        int inkPixels=0;
        if(!preview.isNull())for(int y=0;y<preview.height();++y)for(int x=0;x<preview.width();++x)
            if(auto pixel=preview.pixel(x,y);qAlpha(pixel)>128&&qGray(pixel)<170)++inkPixels;
        if(!check(inkPixels>20,"PDF page contains the committed drawing"))return 8;
        if(!artifacts.isEmpty()&&!preview.save(out+QString("/tablet-ux-pdf-page-%1.png").arg(i+1)))return 8;
    }
#endif
    if(!invoke("shareNotebookPanel","close")||!canvas->selectNotebookPage("1")||!canvas->exportPages(QUrl::fromLocalFile(whole),"png",{},{},true)||!awaitOutput())return 8;
    const QImage page(whole);
    if(!check(page.height()==2400&&page.width()==1697&&page.pixelColor(0,0).alpha()==255,
              "A4 export uses sheet proportions independent of view"))return 8;
    canvas->setTool("phenix.geometry.line-tool");
    settle(); // The status strip has a new control; wait for its layout before hit testing.
    if(!click("paperSnapToggle")||!check(visible("paperSnapChoice-lines")&&!visible("paperSnapChoice-points"),"ruled paper limits the picker to supported targets")||
       !shot("tablet-ux-snap")||!invoke("paperSnapMenu","close"))return 8;
    if(!canvas->action(canvas->tool(),QVariantMap{{"construction",QVariantMap{{"kind","capture"},
          {"points",QVariantList{QVariantMap{{"x",90},{"y",140}},QVariantMap{{"x",315},{"y",280}}}}}}}))return 8;
    settle();
    const auto *touchDevice=new QPointingDevice("UX tablet touch",12345,QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger,QInputDevice::Capability::Position,1,0,QString(),
        QPointingDeviceUniqueId(),QCoreApplication::instance());
    QWindowSystemInterface::registerInputDevice(touchDevice);
    const auto tap=[&](const char *name){
        const auto p=point(name);if(p.x()<0)return false;
        static ulong t=24000;
        for(const auto state:{QEventPoint::Pressed,QEventPoint::Released}){
            QWindowSystemInterface::TouchPoint contact;
            contact.id=1;contact.area={QPointF(window->mapToGlobal(p.toPoint()))-QPointF(5,5),QSizeF(10,10)};
            contact.normalPosition={p.x()/window->width(),p.y()/window->height()};
            contact.pressure=state==QEventPoint::Pressed?1.:0.;
            contact.state=state;
            QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                window,t+=30,touchDevice,{contact});
        }
        settle();return true;
    };
    auto *done=findUi("interactionStatusConfirm");
    if(!check(done&&done->property("text").toString()=="Done"&&done->property("height").toReal()>=48&&
              shot("tablet-ux-done"),"Done is visible with a 48-unit target"))return 8;
    if(!tap("interactionStatusConfirm"))return 8;
    const auto adjustment=canvas->interaction().value("accept_adjustment");
    if(!check(!adjustment.isValid()||adjustment.isNull(),"finger tap accepts geometry without Tab"))return 8;
    const auto title="Field notes "+QFileInfo(dir.path()).fileName().right(6);
    if(!click("notebooksActionsButton")||!click("openNotebookSidebarButton")||!click("newNotebookSidebarButton")||
       !findUi("notebookNameInput")||!findUi("notebookNameInput")->setProperty("text",title)||
       !click("createNotebookButton")||!check(canvas->notebookName()==title&&canvas->recentNotebooks().size()>0,
                                            "new notebook is independent and previous notebook is recent"))return 8;
    if(!click("notebooksActionsButton")||!click("openNotebookSidebarButton")||
       !check(visible("notebookExplorer")&&!visible("notebookPagePicker")&&
              visible("explorerCurrentNotebook")&&shot("tablet-ux-notebook-explorer"),
              "the notebook explorer is separate from the current page order"))return 8;
    const auto previousBook=point("notebookSearchResult-Design notebook");
    if(previousBook.x()<0)return 8;
    m(QEvent::MouseButtonPress,previousBook,Qt::LeftButton,Qt::LeftButton);
    QEventLoop notebookHold;
    QTimer::singleShot(1050,&notebookHold,&QEventLoop::quit);notebookHold.exec();
    m(QEvent::MouseButtonRelease,previousBook,Qt::LeftButton,Qt::NoButton);
    settle();
    if(!check(canvas->notebookName()==title&&visible("notebookExplorerContext")&&
              shot("tablet-ux-notebook-context")&&click("notebookContextOpen")&&
              canvas->notebookName()=="Design notebook"&&canvas->pageTitle("2")=="Idea board",
              "hold shows notebook actions without switching; Open restores its existing pages"))return 8;
    // Push the managed note out of the recent list. Title search should still find it.
    for(int i=0;i<8;++i)
        if(!canvas->open(QUrl::fromLocalFile(dir.filePath(QString("Scratch %1.canvas").arg(i)))))return 8;
    const auto resultName=QString("notebookSearchResult-%1").arg(title).toUtf8();
    if(!click("notebooksActionsButton")||!click("openNotebookSidebarButton")||
       !click("notebookSearchField"))return 8;
    auto *notebookSearch=findUi("notebookSearchField");
    if(!notebookSearch||!notebookSearch->property("activeFocus").toBool())return 8;
    auto typeSearch=[&](const QString &value){
        QKeyEvent key(QEvent::KeyPress,0,Qt::NoModifier,value);
        QCoreApplication::sendEvent(window,&key);
        settle();
    };
    typeSearch("no match xyz");
    if(!check(visible("emptyNotebookSearch")&&visible("browseNotebookButton")&&
              shot("tablet-ux-notebook-search-empty"),"unmatched notebook search keeps Browse files available")||
       !click("clearNotebookSearch")||
       !check(notebookSearch->property("text").toString().isEmpty()&&!visible("emptyNotebookSearch"),
              "clearing notebook search restores all entries"))return 8;
    typeSearch("  FiELD NoTeS  ");
    if(!check(visible(resultName.constData())&&!visible("notebookSearchResult-Scratch 0")&&
              shot("tablet-ux-notebook-search"),"case-insensitive title search includes managed notebooks beyond recents")||
       !click(resultName.constData())||!check(canvas->notebookName()==title&&!visible("notebookSidebar")&&!visible("notebookExplorer"),
              "title search opens the matching notebook and returns to the canvas")||
       !canvas->open(fixture))return 8;
    const auto ids=[&]{
        QStringList order;
        for(const auto &value:canvas->notebookPages().value("pages").toList())
            order.append(value.toMap().value("id").toString());
        return order;
    };
    const auto active=[&]{return canvas->notebookPages().value("active").toString();};
    if(!canvas->selectNotebookPage("1")||!click("notebooksActionsButton")||!click("quickNotebookPage")||
        !check(ids()==QStringList{"1","4","2","3"}&&active()=="4"&&canvas->pagePaperStyle().value("pattern")==1,
               "one-tap matching page preserves ruled layout and inserts after current"))return 8;
    if((!visible("notebookPagePicker")&&!click("notebooksActionsButton"))||
        !click("previousNotebookPage")||!check(active()=="1"&&visible("notebookPagePicker"),"previous page keeps page navigation in place")||
        !click("nextNotebookPage")||!check(active()=="4","next page follows the displayed order")||
        !click("previousNotebookPage")||!click("duplicateNotebookPage")||
        !check(ids()==QStringList{"1","5","4","2","3"}&&active()=="5"&&canvas->pageTitle("5")=="Lecture notes (copy)",
               "duplicate selects an independent copy after the original"))return 8;
    if(!shot("tablet-ux-ordered-pages"))return 8;
    auto from=point("notebookPageGrip-5"),to=point("notebookPageGrip-2");
    if(from.x()<0||to.x()<0)return 8;
    drag(from,to);
    if(!check(ids()==QStringList{"1","4","2","5","3"}&&active()=="5",
              "dragging the grip changes order without losing the active page")||
       !invoke("notebookPagePicker","close")||!canvas->openRecentNotebook(fixture)||
       !check(ids()==QStringList{"1","4","2","5","3"}&&active()=="5",
              "order, local labels and active page survive reopening"))return 8;
    if(!click("notebooksActionsButton")||
       !click("showBookmarkedPages")||
       !check(visible("emptyPageBookmarks"),"empty bookmarks filter explains how to add one")||
       !click("bookmarkCurrentPage")||
       !check(!visible("emptyPageBookmarks")&&visible("notebookPage-5")&&
              !visible("notebookPage-4"),"bookmark filter shows only the bookmarked page"))return 8;
    if(!click("previousNotebookPage")||
       !check(active()=="2"&&visible("notebookPage-5"),"previous page still follows notebook order while filtering"))return 8;
    if(!shot("tablet-ux-bookmarked-pages")||
       !click("notebookPage-5")||!check(active()=="5","tapping a bookmark jumps to its page"))return 8;
    if(!invoke("notebookPagePicker","close")||!canvas->open(fixture)||
       !click("notebooksActionsButton")||
       !click("showBookmarkedPages")||
       !check(visible("notebookPage-5"),"bookmark survives reopening the notebook")||
       !click("bookmarkCurrentPage")||
       !check(visible("emptyPageBookmarks"),"removing a bookmark updates the filtered list")||
       !click("showBookmarkedPages")||
       !check(visible("notebookPage-5"),"clearing the bookmark filter shows all pages again"))return 8;
    // Add enough pages that the destination cannot be reached on the visible list.
    for(int i=0;i<10;++i)if(!canvas->addNotebookPage({{"size","infinite"}}))return 8;
    const auto destination=ids().last();
    if(!canvas->selectNotebookPage("5")||!click("bookmarkCurrentPage")||
       !click("showBookmarkedPages")||!click("openPageJump"))return 8;
    auto *jumpInput=findUi("pageNumberInput");
    auto *jumpConfirm=findUi("confirmPageJump");
    if(!jumpInput||!jumpConfirm||!jumpInput->property("activeFocus").toBool())return 8;
    QKeyEvent pageDown(QEvent::KeyPress,Qt::Key_PageDown,Qt::NoModifier);
    QCoreApplication::sendEvent(window,&pageDown);
    if(!check(active()=="5"&&jumpInput->property("activeFocus").toBool(),
              "page keys do not hijack a focused number field"))return 8;
    typeSearch("0");
    if(!check(!jumpConfirm->property("enabled").toBool()&&active()=="5",
              "invalid page number cannot navigate"))return 8;
    QKeyEvent backspace(QEvent::KeyPress,Qt::Key_Backspace,Qt::NoModifier);
    QCoreApplication::sendEvent(window,&backspace);
    typeSearch("15");
    if(!check(jumpConfirm->property("enabled").toBool()&&shot("tablet-ux-page-jump"),
              "page count opens a numeric jump with the correct range"))return 8;
    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
    QCoreApplication::sendEvent(window,&enter);
    settle();
    if(!check(active()==destination&&visible("notebookPage-5")&&
              visible("returnFromPageJump")&&!visible("pageNumberInput"),
              "Enter jumps to an offscreen page without losing the Bookmarks filter"))return 8;
    if(!canvas->moveNotebookPage("5","1"))return 8;
    settle();
    auto *jumpBack=findUi("returnFromPageJump");
    if(!check(jumpBack&&jumpBack->property("text").toString()=="Back to page 1"&&
              click("returnFromPageJump")&&active()=="5"&&!visible("returnFromPageJump"),
              "one-tap return follows the original page after reorder"))return 8;
    const auto originalOrder=ids();
    const auto originalActive=active();
    const auto originalPaper=canvas->pagePaperStyle();
    const auto editablePath=dir.filePath("Portable review notes.canvas");
    if(!invoke("notebookPagePicker","close")||!click("notebooksActionsButton")||!click("shareNotebookButton")||
       !check(click("saveNotebookCopyButton")&&visible("notebookCopyFileDialog"),
              "editable notebook copy is available from Share / Export")||
       !invoke("notebookCopyFileDialog","reject"))return 8;
    if(!check(!canvas->saveNotebookCopy(fixture),
              "saving a copy cannot replace its original notebook")||
       !canvas->saveNotebookCopy(QUrl::fromLocalFile(editablePath))||
       !check(canvas->error().isEmpty(),"retrying a copy clears the previous file error")||
       !awaitOutput()||!QFileInfo::exists(editablePath))return 8;
    const auto waitImport=[&]{
        for(int i=0;i<30&&canvas->fileImportBusy();++i)settle();
        return !canvas->fileImportBusy();
    };
    if(!canvas->openNotebookFile(QUrl::fromLocalFile(editablePath),true)||!waitImport()||
       !check(canvas->notebookName()=="Portable review notes"&&ids()==originalOrder&&
              active()==originalActive&&canvas->pagePaperStyle()==originalPaper,
              "an editable copy reopens with the same page order, active page and paper"))return 8;
    if(!canvas->addNotebookPage({{"size","infinite"}})||!canvas->save()||
       !check(ids().size()==originalOrder.size()+1,
              "the imported notebook copy can be edited")||
       !canvas->openRecentNotebook(fixture)||
       !check(ids()==originalOrder&&active()==originalActive&&canvas->pagePaperStyle()==originalPaper,
              "editing the copy leaves the original mixed-page notebook untouched"))return 8;
    window->resize(800,600);
    if(!window->setProperty("dockX",1.))return 8;
    settle();
    if(!click("notebooksActionsButton"))return 8;
    auto *fitWidth=findUi("fitNotebookWidth");
    if(!check(fitWidth&&visible("fitNotebookWidth")&&
              fitWidth->property("width").toDouble()>=48.&&
              fitWidth->property("height").toDouble()>=48.,
              "compact right-sidebar reading controls retain a 48-unit target")||
       !check(tap("fitNotebookWidth")&&widthMatches(projectedPaper(210.,297.))&&
              projectedPaper(210.,297.).right()<edge("guidanceRight"),
              "touch fits the sheet in the visible area when the sidebar is on the right")||
       !shot("tablet-ux-fit-width-compact")||!invoke("notebookPagePicker","close"))return 8;
    const auto corrupt=dir.filePath("Not a notebook.canvas");
    {QFile invalid(corrupt);if(!invalid.open(QIODevice::WriteOnly)||invalid.write("invalid")!=7)return 8;}
    if(!canvas->openNotebookFile(QUrl::fromLocalFile(corrupt),true)||!waitImport()||
       !check(ids()==originalOrder&&active()==originalActive,
              "an invalid provider copy never replaces the open notebook"))return 8;
    return 0;
}
