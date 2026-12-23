// Command line entry of all checks. See verification.h.
#include "verification.h"

void useScratchSettings(const QString &dir){
    QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,dir);
    QSettings().setValue("ui/sidebar",R"([{"id":"brushes","name":"Brushes","tag":"brush"},"phenix.ink.eraser",
        {"id":"geometry","tag":"geometry"},"phenix.selection.select","phenix.layers.manage","phenix.diagram.edit","phenix.text.edit"])");
}
void ShellTest::settle(){
    QEventLoop loop;QTimer::singleShot(350,&loop,&QEventLoop::quit);loop.exec();
}
bool ShellTest::capture(const QString &name){
    settle();
    auto image=window->grabWindow();
    if(image.isNull()||!image.save(artifacts+"/"+name+".png")){
        std::fprintf(stderr,"Shell capture unavailable: %s\n",qPrintable(name));return false;
    }
    std::fprintf(stderr,"Shell capture: %s\n",qPrintable(name));
    return true;
}
QObject *ShellTest::findUi(const char *name)const{
    const auto key=QString::fromUtf8(name);
    if(auto *found=window->findChild<QObject *>(key))return found;
    // Repeater delegates are visual children, not necessarily QObject
    // descendants of the window.
    const auto visual=[&](auto &&self,QQuickItem *item)->QObject*{
        if(item->objectName()==key)return item;
        for(auto *child:item->childItems())if(auto *found=self(self,child))return found;
        return nullptr;
    };
    return visual(visual,window->contentItem());
}
bool ShellTest::invoke(const char *name,const char *method){
    settle();
    auto *item=findUi(name);
    if(!item){std::fprintf(stderr,"Missing UI: %s\n",name);return false;}
    const bool ok=QMetaObject::invokeMethod(item,method,Qt::DirectConnection);
    settle();
    if(!ok)std::fprintf(stderr,"UI invocation failed: %s/%s\n",name,method);
    return ok;
}
bool ShellTest::visible(const char *name)const{
    auto *item=findUi(name);
    return item&&item->property("visible").toBool();
}

std::optional<int> runCanvasVerification(const QStringList &args, SystemAppearance &appearance) {
    const int parityIndex=args.indexOf("--compare-contact-scenes");
    if(parityIndex>=0)return parityIndex+1<args.size()&&compareContactScenes(args.at(parityIndex+1))?0:9;
    if(args.contains("--contact-accumulation-probe")){
#ifndef Q_OS_ANDROID
        return accumulationProbe()?0:9;
#else
        std::fprintf(stderr,"Native accumulation probe requires desktop OpenGL\n");return 9;
#endif
    }
    const int largeIndex=args.indexOf("--large-canvas-bench");
    const int contactIndex=args.indexOf("--contact-scene-bench");
    const bool contactHistoryTest=args.contains("--contact-history-test");
    if(largeIndex>=0||contactIndex>=0||contactHistoryTest){
        const int benchmarkIndex=largeIndex>=0?largeIndex:contactIndex;
        if(!contactHistoryTest&&benchmarkIndex+1>=args.size())return 9;
        const auto mode=contactHistoryTest?QString("cpu"):args.at(benchmarkIndex+1);
        if(mode!="cpu"&&mode!="gpu")return 9;
        if(mode=="cpu")QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
        qInstallMessageHandler(diagnostics);
        QTemporaryDir dir;
        if(!dir.isValid())return 9;
        QQuickWindow window;
        window.resize(640,480);
        auto *canvas=new CanvasItem(window.contentItem());
        canvas->setSize(QSizeF(640,480));
        window.show();
        QEventLoop loop;QTimer::singleShot(400,&loop,&QEventLoop::quit);loop.exec();
        if((window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)!=(mode=="cpu"))return 9;
        const auto output=qEnvironmentVariable("CANVAS_RENDER_ARTIFACT_DIR",contactHistoryTest?dir.path():QDir::currentPath());
        if(largeIndex>=0)return canvas->largeCanvasBench(dir.path(),output,mode=="gpu")?0:9;
        return canvas->contactSceneBench(dir.filePath("contact.canvas"),output,mode=="gpu",contactHistoryTest)?0:9;
    }
    const auto artifacts=qEnvironmentVariable("CANVAS_RENDER_ARTIFACT_DIR");
    if(args.contains("--appearance-test"))appearance.setTestScheme(Qt::ColorScheme::Light);
    Verification run{args,appearance,artifacts};
    const std::pair<const char*,int(Verification::*)()> checks[]={
        {"--graphite-gpu-probe",&Verification::graphiteProbe},
        {"--video-poster-test",&Verification::frames},
        {"--diagram-test",&Verification::frames},
        {"--clipboard-test",&Verification::frames},
        {"--design-test",&Verification::frames},
        {"--mermaid-frame-test",&Verification::frames},
        {"--quick-inspector-test",&Verification::frames},
        {"--radial-contrast-check",&Verification::radialContrast},
        {"--chain-review-test",&Verification::curveChain},
        {"--construction-variants-test",&Verification::constructionVariants},
        {"--pdf-import-test",&Verification::pdfImport},
        {"--presenters-test",&Verification::presenters},
        {"--pen-context-test",&Verification::penContext},
        {"--shape-accept-test",&Verification::acceptShape},
        {"--palette-drawing-test",&Verification::paletteDrawing},
        {"--rotation-sweep-test",&Verification::rotationSweep},
        {"--page-swipe-test",&Verification::pageSwipe},
    };
    for(const auto &[name,check]:checks)if(args.contains(name))return (run.*check)();
    const int nativeReplayIndex=args.indexOf("--diagnostic-native-replay");
    if(nativeReplayIndex>=0){
        if(nativeReplayIndex+1>=args.size())return 9;
        QTemporaryDir scratch;
        QFile file(args.at(nativeReplayIndex+1));
        if(!scratch.isValid()||!file.open(QIODevice::ReadOnly)||file.size()>64*1024*1024)return 9;
        const auto bytes=file.read(64*1024*1024+1);
        if(bytes.size()>64*1024*1024)return 9;
        QQuickWindow window;window.resize(640,480);
        auto *canvas=new CanvasItem(window.contentItem());
        canvas->setSize({640,480});
        if(!canvas->nativeDiagnosticReplay(bytes,scratch.filePath("replay.canvas"))){
            std::fprintf(stderr,"Native diagnostic replay: %s\n",qPrintable(canvas->error()));return 9;
        }
        return 0;
    }
    const std::pair<const char*,int(ShellTest::*)()> shellChecks[]={
        {"--live-viewports-test",&ShellTest::liveViewports},{"--frames-index-test",&ShellTest::framesIndex},
        {"--frame-layers-test",&ShellTest::frameLayers},{"--appearance-test",&ShellTest::appearancePanel},
        {"--sidebar-test",&ShellTest::sidebar},{"--tablet-ux-test",&ShellTest::tabletUx},{"--zoom-ux-test",&ShellTest::tabletUx},
        {"--menus-test",&ShellTest::menus},{"--resources-test",&ShellTest::menus},{"--icon-test",&ShellTest::icons},
        {"--notebook-test",&ShellTest::notebook},{"--palette-test",&ShellTest::palettesPanel},{"--paper-test",&ShellTest::paper},
    };
    const bool smoke=args.contains("--smoke-test");
    const bool bench=args.contains("--benchmark");
    const bool iconTest=args.contains("--icon-test");
    const bool paperTest=args.contains("--paper-test");
    const bool paletteTest=args.contains("--palette-test");
    const bool notebookTest=args.contains("--notebook-test");
    const bool menuTest=args.contains("--menus-test");
    const bool resourceTest=args.contains("--resources-test");
    const bool zoomUxTest=args.contains("--zoom-ux-test");
    const bool frameLayersTest=args.contains("--frame-layers-test");
    const bool liveViewportTest=args.contains("--live-viewports-test");
    const bool frameIndexTest=args.contains("--frames-index-test");
    const bool polishTest=args.contains("--tablet-ux-test")||zoomUxTest||frameLayersTest||frameIndexTest||liveViewportTest;
    const bool sidebarTest=args.contains("--sidebar-test");
    const bool themeTest=args.contains("--appearance-test");
    const bool shellTest=args.contains("--shell-test")||iconTest||paperTest||paletteTest||notebookTest||menuTest||themeTest||sidebarTest||polishTest||resourceTest;
    const bool gallery=args.contains("--plugin-gallery");
    const int scenarioIndex=args.indexOf("--input-scenario");
    const bool scenario=scenarioIndex>=0 && scenarioIndex+1<args.size();
    if(smoke||scenario||shellTest||bench||gallery) {
        qInstallMessageHandler(diagnostics);
        QTemporaryDir dir;
        if(!dir.isValid()){std::fprintf(stderr,"Temporary directory: %s\n",qPrintable(dir.errorString()));return 3;}
        if(QQuickStyle::name()!=QStringLiteral("Material")){
            std::fprintf(stderr,"Unexpected style: %s\n",qPrintable(QQuickStyle::name()));return 4;
        }
        // Test the actual canvas item independently of QML shell loading.
        // The shell is still a separate required test below.
        if(smoke||scenario||bench||gallery){
            QQuickWindow window;
            window.resize(640,480);
            auto *canvas=new CanvasItem(window.contentItem());
            canvas->setSize(QSizeF(640,480));
            // No event loop or window exposure is needed for direct event
            // scenarios. This avoids nondeterministic offscreen focus events.
            if(gallery)return canvas->pluginGallery(dir.filePath("gallery.canvas"),artifacts.isEmpty()?QDir::currentPath()+"/plugin-gallery":artifacts)?0:8;
            if(bench)return canvas->benchmark(dir.filePath("bench.canvas"),artifacts.isEmpty()?QDir::currentPath()+"/qt-bench":artifacts)?0:7;
            if(scenario)return canvas->inputScenario(args.at(scenarioIndex+1),dir.filePath("input.canvas"),artifacts)?0:6;
            std::fprintf(stderr,"Canvas smoke: document lifecycle\n");
            if(!canvas->smoke(dir.filePath("smoke.canvas")))return 3;
            std::fprintf(stderr,"Canvas smoke: rendering\n");
            return canvas->renderChecks(artifacts)?0:5;
        }
        useScratchSettings(dir.path());
        if(menuTest||themeTest||sidebarTest||paletteTest||polishTest||args.contains("--shell-test")){
            if(!menuTest&&!themeTest&&!sidebarTest){
                // Established color fixture pixels intentionally use contributed presets.
                QSettings().setValue("ui/activePaletteName",QString{});
            }
            if(sidebarTest){
                QSettings().setValue("ui/namedPalettes",QStringLiteral(
                    R"json([{"name":"Review swatches","colors":[[36,39,58],[202,211,245],[237,135,150],[245,169,127],[238,212,159],[166,218,149],[139,213,202],[138,173,244],[198,160,246],[183,189,248],[145,215,227],[240,198,198]]}])json"));
            }
        }
        QQmlApplicationEngine engine;
        if(!loadShell(engine,appearance))return 1;
        auto *canvas=engine.rootObjects().first()->findChild<CanvasItem *>("canvasSurface");
        if(!canvas){std::fprintf(stderr,"Canvas surface missing\n");return 2;}
        if(!polishTest&&!resourceTest&&!canvas->smoke(dir.filePath("shell.canvas")))return 3;
        QCoreApplication::processEvents();
        if(!args.contains("--paper-test")&&artifacts.isEmpty()&&!notebookTest&&!menuTest&&!themeTest&&!sidebarTest&&!polishTest&&!resourceTest)return 0;
        if(!artifacts.isEmpty())QDir().mkpath(artifacts);
        auto *window=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        if(!window)return 0;
        ShellTest test(run,dir,engine,window,canvas);
        window->resize(1280,800);
        for(const auto &[name,check]:shellChecks)if(args.contains(name))return (test.*check)();
        return test.states();
    }
    return std::nullopt;
}
