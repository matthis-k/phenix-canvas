#include <QScopeGuard>
#include "canvas_item.h"
#include "textured_mesh_item.h"
#include "construction_icon_provider.h"
#include <QQuickStyle>
#include <QQmlEngine>
#include <QQmlError>
#include <QQmlExpression>
#include <QLibraryInfo>
#include <cstdio>
#include <QEventLoop>
#include <QTimer>
#include <QMouseEvent>
#include <qpa/qwindowsysteminterface.h>
#include <initializer_list>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
namespace {
QPointer<CanvasItem> androidHoverCanvas;
void JNICALL nativeBarrelState(JNIEnv *,jclass,jfloat x,jfloat y,jboolean down,jboolean contact,jboolean reset){
    // Activity callbacks run on Android's UI thread, not Qt's GUI thread.
    // Forward normalized state, not a platform-specific menu decision.
    if(auto *app=QCoreApplication::instance()){
        QMetaObject::invokeMethod(app,[x,y,down,contact,reset]{
            if(androidHoverCanvas)androidHoverCanvas->observeNativeBarrel({x,y},down,contact,reset);
        },Qt::QueuedConnection);
    }
}
void installAndroidHoverBridge(CanvasItem *canvas){
    constexpr auto activity="dev/phenix/canvas/qtpreview/CanvasActivity";
    androidHoverCanvas=canvas;
    QJniEnvironment env;
    if(env.registerNativeMethods(activity,{{"nativeBarrelState","(FFZZZ)V",reinterpret_cast<void*>(&nativeBarrelState)}})){
        canvas->setNativeBarrelBridge(true);
        QJniObject::callStaticMethod<void>(activity,"setHoverBridgeReady","(Z)V",jboolean(true));
    }else{
        qWarning("Android native stylus hover bridge registration failed");
    }
}
}
#endif

#include "contact_accumulation.h"
#ifndef Q_OS_ANDROID
#include <rhi/qrhi_platform.h>
#include <QOffscreenSurface>

// Exercise the same native fragment shader in two persistent render
// passes and compare against one uninterrupted pass. Readback is only
// for verification, never part of the production accumulation target.
static bool accumulationProbe(){
    QRhiGles2InitParams params;
    std::unique_ptr<QOffscreenSurface> surface(QRhiGles2InitParams::newFallbackSurface());
    params.fallbackSurface=surface.get();
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::OpenGLES2,&params));
    if(!rhi)return false;
    const QSize size(128,128);
    ContactAccumulationTarget incremental,reference;
    if(!incremental.create(rhi.get(),size,1024*1024)||!reference.create(rhi.get(),size,1024*1024))return false;
    QMatrix4x4 matrix;
    matrix.ortho(0.f,float(size.width()),float(size.height()),0.f,-1.f,1.f);
    matrix=rhi->clipSpaceCorrMatrix()*matrix;
    const double first[]={15,64,105,64,10,8,1,0,0.8,0.2,0.7,0.2,0.25,0.4,0,0,0.9,0.1,0.2,1};
    const double second[]={64,15,64,105,10,8,1,0,0.8,0.2,0.7,0.2,0.25,0.4,0,0,0.1,0.2,0.9,1};
    std::unique_ptr<CanvasContactChunk,decltype(&canvas_contact_chunk_free)> a(canvas_contact_chunk(first,20),canvas_contact_chunk_free),b(canvas_contact_chunk(second,20),canvas_contact_chunk_free);
    if(!a||!b)return false;
    const auto av=canvas_contact_chunk_view(a.get()),bv=canvas_contact_chunk_view(b.get());
    // Verify packing preserves exact triangle order across real chunks.
    ContactUpload packed;
    if(!packed.pack({av,bv})||packed.batches.size()!=1||
       packed.vertices.size()!=av.vertex_count+bv.vertex_count||
       packed.indices.size()!=av.index_count+bv.index_count)return false;
    size_t cursor=0;
    for(const auto &chunk:{av,bv})for(size_t i=0;i<chunk.index_count;++i){
        if(std::memcmp(&packed.vertices[packed.indices[cursor++]],&chunk.vertices[chunk.indices[i]],sizeof(CanvasTexturedVertex))!=0)return false;
    }
    // Cross the UInt16 boundary and exercise alignment and invalid indices.
    std::vector<CanvasTexturedVertex> boundary(65536);
    const uint16_t last[]={0,65535,1};
    const CanvasContactChunkView wide{boundary.data(),boundary.size(),last,3};
    if(!packed.pack({wide,av})||packed.batches.size()!=2||
       packed.batches[1].vertexFirst!=65536||packed.batches[1].indexFirst!=4||
       packed.indices[1]!=65535||packed.indices[4]!=av.indices[0])return false;
    const uint16_t invalid[]={0,1,9};
    if(packed.pack({CanvasContactChunkView{av.vertices,av.vertex_count,invalid,3}}))return false;
    if(!packed.pack({})||!packed.batches.empty())return false;
    // Actual GPU split-draw parity: the wide batch is degenerate, so the
    // subsequent real mesh must render identically to a single-batch pass.
    auto frame=[&](ContactAccumulationTarget &target,bool clear,const std::vector<CanvasContactChunkView>& chunks,QByteArray *pixels){
        QRhiCommandBuffer *cb=nullptr;
        if(rhi->beginOffscreenFrame(&cb)!=QRhi::FrameOpSuccess)return false;
        const bool recorded=target.record(cb,matrix,clear,chunks);
        QRhiReadbackResult readback;
        if(recorded&&pixels){
            auto *batch=rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription(target.texture()),&readback);
            cb->resourceUpdate(batch);
        }
        const bool ended=rhi->endOffscreenFrame()==QRhi::FrameOpSuccess;
        if(recorded&&ended&&pixels)*pixels=readback.data;
        return recorded&&ended;
    };
    QByteArray prefix,actual,expected,reset,split;
    if(!frame(incremental,true,{av},&prefix)||!frame(incremental,false,{bv},&actual)||
       !frame(reference,true,{av,bv},&expected)||!frame(incremental,true,{av},&reset)||
       !frame(reference,true,{wide,av},&split)||split!=prefix)return false;
    std::fprintf(stderr,"native contact indexed upload: ordered packing and split-draw parity PASS\n");
    const bool nonempty=std::any_of(prefix.begin(),prefix.end(),[](char v){return v!=0;});
    const bool ok=prefix.size()==size.width()*size.height()*8&&nonempty&&actual!=prefix&&actual==expected&&reset==prefix;
    std::fprintf(stderr,"native contact accumulation: %s (ordered append and reset parity)\n",ok?"PASS":"FAIL");
    if(!ok)return false;
    // The production shader and target executor now consume the same
    // bounded spatial-cache API as ordinary native raster resources.
    // These are actual GPU readbacks, not a mock accumulation model.
    canvas_tiles::Cache<SceneTileResource> tiles(4u*1024u*1024u,128,8);
    const canvas_tiles::Key key{0,0};
    const std::string_view scope="contact/rgba16f/identity/1x";
    std::vector<CanvasCompositionMember> members{{1,1}};
    std::vector<std::vector<CanvasContactChunkView>> groups{{av}};
    ContactTileResource old;
    ContactTileWork work;
    uint8_t kind=255;
    std::vector<size_t> visitedMembers;
    auto tileFrame=[&](canvas_tiles::Key tile,std::string_view domain,QByteArray &pixels,ContactTileResource *lease=nullptr){
        QRhiCommandBuffer *cb=nullptr;
        if(rhi->beginOffscreenFrame(&cb)!=QRhi::FrameOpSuccess)return false;
        visitedMembers.clear();
        const auto visit=[&](size_t i,const auto &accept){
            visitedMembers.push_back(i);
            if(i>=groups.size())return false;
            for(const auto &chunk:groups[i])if(!accept(chunk))return false;
            return true;
        };
        const auto result=composeContactTile(tiles,tile,domain,members,visit,
            rhi.get(),cb,size,matrix,true,1024*1024,&kind,&work);
        QRhiReadbackResult readback;
        if(result){
            auto *batch=rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription((*result)->texture()),&readback);
            cb->resourceUpdate(batch);
        }
        const bool ended=rhi->endOffscreenFrame()==QRhi::FrameOpSuccess;
        if(!result||!ended)return false;
        pixels=readback.data;
        if(lease)*lease=*result;
        return true;
    };
    QByteArray tilePrefix,tileAppend,tileReuse,tileRemove,tileOther;
    if(!tileFrame(key,scope,tilePrefix,&old)||kind!=2||tilePrefix!=prefix||
       work.members!=1||work.copies!=0||visitedMembers!=std::vector<size_t>{0})return false;
    members.push_back({2,1});groups.push_back({bv});work={};
    if(!tileFrame(key,scope,tileAppend)||kind!=1||tileAppend!=expected||
       work.members!=1||work.chunks!=1||work.copies!=1||visitedMembers!=std::vector<size_t>{1})return false;
    // No target update on a warm same-resolution revisit.
    work={};
    if(!tileFrame(key,scope,tileReuse)||kind!=0||tileReuse!=expected||
       work.members||work.chunks||work.copies||!visitedMembers.empty())return false;
    // A different tile/level does not inherit the previous tile's prefix.
    if(!tileFrame({1,0},scope,tileOther)||kind!=2||tileOther!=expected||work.members!=2||visitedMembers!=std::vector<size_t>{0,1})return false;
    members.pop_back();groups.pop_back();work={};
    if(!tileFrame(key,scope,tileRemove)||kind!=2||tileRemove!=prefix||
       work.members!=1||work.copies||visitedMembers!=std::vector<size_t>{0})return false;
    // An existing scene lease remains immutable even after append/replay.
    QRhiCommandBuffer *cb=nullptr;
    if(rhi->beginOffscreenFrame(&cb)!=QRhi::FrameOpSuccess)return false;
    QRhiReadbackResult leased;
    auto *updates=rhi->nextResourceUpdateBatch();
    updates->readBackTexture(QRhiReadbackDescription(old->texture()),&leased);
    cb->resourceUpdate(updates);
    if(rhi->endOffscreenFrame()!=QRhi::FrameOpSuccess||leased.data!=prefix)return false;
    if(tiles.bytes()>4u*1024u*1024u)return false;
    std::fprintf(stderr,"native spatial contact executor: exact append, warm reuse, local replay, immutable lease PASS\n");
    return true;
}
#endif

// Nix/Qt logging filters may suppress qWarning. Preserve the actual QML
// component error regardless of logging configuration.
static void diagnostics(QtMsgType type,const QMessageLogContext &,const QString &message) {
    std::fprintf(stderr,"Qt[%d]: %s\n",int(type),qPrintable(message));
    std::fflush(stderr);
}
static bool loadShell(QQmlApplicationEngine &engine) {
    auto *icons=new ConstructionIconProvider;
    engine.addImageProvider("construction-icons",icons);
    // Exercise the actual provider when running the shell/visual tests.
    if(QCoreApplication::arguments().contains("--shell-test")||QCoreApplication::arguments().contains("--icon-test")){
        const auto id=QJsonDocument(QJsonArray{QStringLiteral("M 3 12 H 21"),QStringLiteral("M 12 12 V 3")}).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
        QSize extent;
        const auto first=icons->requestImage(QString::fromLatin1(id),&extent,QSize(144,144));
        const auto second=icons->requestImage(QString::fromLatin1(id),nullptr,QSize(144,144));
        if(first.isNull()||extent!=QSize(144,144)||first.cacheKey()!=second.cacheKey()){
            std::fprintf(stderr,"Construction icon asset cache failed\n");return false;
        }
    }
    QObject::connect(&engine,&QQmlApplicationEngine::warnings, &engine,
        [](const QList<QQmlError> &errors){
            for(const auto &error:errors)std::fprintf(stderr,"QML: %s\n",qPrintable(error.toString()));
        });
    std::fprintf(stderr,"QML imports: %s\n",qPrintable(engine.importPathList().join("; ")));
    engine.loadFromModule("Phenix.Canvas","Main");
    if(engine.rootObjects().isEmpty()){
        std::fprintf(stderr,"QML root missing\n");return false;
    }
    return true;
}
// Compare actual native scene images. Ignore untouched background when
// reporting mean error: otherwise a large blank canvas can mask material
// differences. Use each backend's own blank as its optical baseline.
static bool compareContactScenes(const QString &dir){
    const auto load=[&](const QString &mode,const QString &stage){
        return QImage(dir+"/contact-"+mode+"-"+stage+".png").convertToFormat(QImage::Format_RGB32);
    };
    const auto cpuBlank=load("cpu","blank"),gpuBlank=load("gpu-accum","blank");
    if(cpuBlank.isNull()||gpuBlank.isNull()||cpuBlank.size()!=gpuBlank.size())return false;
    QFile report(dir+"/contact-backend-parity.tsv");
    if(!report.open(QIODevice::WriteOnly|QIODevice::Text))return false;
    QTextStream out(&report);
    out<<"stage\tink_union_pixels\tmask_iou\tcpu_mass\tgpu_mass\tmass_ratio\tmean_rgb_error\tmax_rgb_error\tstatus\n";
    bool ok=true;
    for(const QString &stage:QStringList{"live","committed","mixed","partial-live","partial","layers"}){
        const auto cpu=load("cpu",stage),gpu=load("gpu-accum",stage);
        if(cpu.isNull()||gpu.isNull()||cpu.size()!=cpuBlank.size()||gpu.size()!=gpuBlank.size()){
            std::fprintf(stderr,"Missing or incompatible backend fixture: %s\n",qPrintable(stage));ok=false;continue;
        }
        size_t both=0,either=0;double sum=0.,cm=0.,gm=0.;int maximum=0;
        QImage diff(cpu.size(),QImage::Format_RGB32);diff.fill(Qt::black);
        const auto delta=[](QRgb a,QRgb b){
            return std::abs(qRed(a)-qRed(b))+std::abs(qGreen(a)-qGreen(b))+std::abs(qBlue(a)-qBlue(b));
        };
        for(int y=0;y<cpu.height();++y){
            const auto *c=reinterpret_cast<const QRgb*>(cpu.constScanLine(y));
            const auto *g=reinterpret_cast<const QRgb*>(gpu.constScanLine(y));
            const auto *cb=reinterpret_cast<const QRgb*>(cpuBlank.constScanLine(y));
            const auto *gb=reinterpret_cast<const QRgb*>(gpuBlank.constScanLine(y));
            auto *d=reinterpret_cast<QRgb*>(diff.scanLine(y));
            for(int x=0;x<cpu.width();++x){
                const int cd=delta(c[x],cb[x]),gd=delta(g[x],gb[x]);
                const bool ci=cd>12,gi=gd>12;
                cm+=cd/3.;gm+=gd/3.;
                if(!ci&&!gi)continue;
                ++either;both+=ci&&gi;
                const int r=std::abs(qRed(c[x])-qRed(g[x])),gg=std::abs(qGreen(c[x])-qGreen(g[x])),b=std::abs(qBlue(c[x])-qBlue(g[x]));
                sum+=r+gg+b;maximum=std::max({maximum,r,gg,b});
                d[x]=qRgb(qMin(r*4,255),qMin(gg*4,255),qMin(b*4,255));
            }
        }
        const double iou=either?double(both)/either:0.;
        const double mean=either?sum/(3.*either):255.;
        const double ratio=gm>0.?cm/gm:0.;
        // Provisional broad regression gates, not a claim of calibrated
        // visual equivalence. CPU center samples and GPU rasterization/
        // half-float blending have distinct rounding and antialiasing.
        // Tighten after collecting native fixtures, never hide the metrics.
        const bool passed=either>100&&iou>=0.80&&ratio>=0.80&&ratio<=1.25&&mean<=20.;
        ok=passed&&ok;
        out<<stage<<'\t'<<either<<'\t'<<iou<<'\t'<<cm<<'\t'<<gm<<'\t'<<ratio<<'\t'<<mean<<'\t'<<maximum<<'\t'<<(passed?"pass":"fail")<<'\n';
        if(!diff.save(dir+"/contact-parity-"+stage+"-diff.png"))ok=false;
        std::fprintf(stderr,"contact parity %s: IoU %.4f, mass ratio %.4f, active RGB MAE %.4f, max %d: %s\n",
            qPrintable(stage),iou,ratio,mean,maximum,passed?"PASS":"FAIL");
    }
    out.flush();return ok&&out.status()==QTextStream::Ok;
}
int main(int argc,char **argv) {
    // Use Qt's normal synthesized pointer stream for controls that do not
    // consume raw tablet events. Ink accepts its native pressure/tilt stream.
    QCoreApplication::setAttribute(Qt::AA_SynthesizeMouseForUnhandledTabletEvents,true);
    QGuiApplication app(argc,argv);
    QCoreApplication::setOrganizationName("Phenix");
    QCoreApplication::setApplicationName("Canvas");
    QCoreApplication::setApplicationVersion(QStringLiteral(CANVAS_BUILD_REVISION));
    QQuickStyle::setStyle("Material");
    const auto args=app.arguments();
    const int parityIndex=args.indexOf("--compare-contact-scenes");
    if(parityIndex>=0)return parityIndex+1<args.size()&&compareContactScenes(args.at(parityIndex+1))?0:9;
    if(args.contains("--contact-accumulation-probe")){
#ifndef Q_OS_ANDROID
        return accumulationProbe()?0:9;
#else
        std::fprintf(stderr,"Native accumulation probe requires desktop OpenGL\n");return 9;
#endif
    }
    // Diagnostic opt-in only: keep the default accelerated backend on real
    // devices. Compare emulator screenshots using the software scenegraph.
    if(args.contains("--software-scenegraph")){
        QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
        qWarning("Canvas diagnostic: software scenegraph requested");
    }
    const int largeIndex=args.indexOf("--large-canvas-bench");
    const int contactIndex=args.indexOf("--contact-scene-bench");
    if(largeIndex>=0||contactIndex>=0){
        const int benchmarkIndex=largeIndex>=0?largeIndex:contactIndex;
        if(benchmarkIndex+1>=args.size())return 9;
        const auto mode=args.at(benchmarkIndex+1);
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
        const auto output=qEnvironmentVariable("CANVAS_RENDER_ARTIFACT_DIR",QDir::currentPath());
        if(largeIndex>=0)return canvas->largeCanvasBench(dir.path(),output,mode=="gpu")?0:9;
        return canvas->contactSceneBench(dir.filePath("contact.canvas"),output,mode=="gpu")?0:9;
    }
    if(args.contains("--graphite-gpu-probe")){
        qInstallMessageHandler(diagnostics);
        QQuickWindow window;
        window.resize(640,640);window.setColor(Qt::white);
        auto *item=new TexturedMeshItem(window.contentItem());
        item->setSize(QSizeF(640,640));
        const auto stroke=[&](double y,double pressure,double tilt,bool softBlack=false){
            QJsonArray samples;
            for(int i=0;i<=50;++i){
                samples.append(QJsonObject{{"position",QJsonObject{{"x",40.+10.*i},{"y",y+8.*std::sin(i*0.15)}}},{"pressure",pressure},
                    {"tilt",QJsonObject{{"inclination",tilt},{"azimuth",1.0}}}});
            }
            const QJsonObject texture{{"strength",1.},{"grain",.32},{"coverage",.92},{"base",0.},{"edge",.25},{"variation",.55},{"seed",0},
                {"tilt_gain",2.8},{"pressure_width",.15},{"accumulation",1.},{"hardness",softBlack?0.:.25}};
            const QJsonObject ink{{"samples",samples},{"width",24.},{"smoothing",.35},{"color",softBlack?QJsonArray{0,0,0}:QJsonArray{90,90,90}},{"opacity",softBlack?1.:.95},{"pressure",false},{"pressure_opacity",1.},{"flow",softBlack?1.:.9},{"texture",texture}};
            return item->appendPayload(QJsonDocument(ink).toJson(QJsonDocument::Compact));
        };
        if(!stroke(90.,.2,0.)||!stroke(180.,.9,0.)||!stroke(270.,.9,1.)||!stroke(360.,.9,0.)||!stroke(360.,.9,0.))return 9;
        // Reference rows: maximum-pressure 6B with black pigment, one and five passes.
        if(!stroke(450.,1.,0.,true))return 9;
        for(int i=0;i<5;++i)if(!stroke(550.,1.,0.,true))return 9;
        window.show();
        QEventLoop loop;QTimer::singleShot(750,&loop,&QEventLoop::quit);loop.exec();
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software){
            std::fprintf(stderr,"GPU probe requires an accelerated scene graph\n");return 9;
        }
        const auto image=window.grabWindow();
        if(image.isNull())return 9;
        // Inspect optical mass and repeated-pass buildup, not just an image
        // file's existence. Use a central region away from stroke endcaps.
        auto mass=[&](int y){
            const double sx=double(image.width())/640.,sy=double(image.height())/640.;
            double total=0.;
            for(int j=qRound((y-18)*sy);j<qRound((y+18)*sy);++j)for(int x=qRound(100*sx);x<qRound(500*sx);++x)
                total+=255-qGray(image.pixel(x,j));
            return total;
        };
        const double light=mass(90),heavy=mass(180),repeat=mass(360);
        std::fprintf(stderr,"Contact shader optical mass light %.0f heavy %.0f repeat %.0f\n",light,heavy,repeat);
        const auto output=qEnvironmentVariable("CANVAS_RENDER_ARTIFACT_DIR");
        if(!output.isEmpty()){QDir().mkpath(output);if(!image.save(output+"/graphite-gpu-probe.png"))return 9;}
        // Report coverage relative to actual pigment color. Visual target is
        // observational until reference calibration.
        auto coverage=[&](int y,int pigment,const char *label){
            const double sx=double(image.width())/640.,sy=double(image.height())/640.;
            double total=0.,holes=0.;int n=0;
            for(int x=100;x<500;++x){
                const double center=y+8.*std::sin((x-40.)*.015);
                for(int dy=-3;dy<=3;++dy){
                    const int gray=qGray(image.pixel(qRound(x*sx),qRound((center+dy)*sy)));
                    total+=qBound(0.,double(255-gray)/(255-pigment),1.);
                    if(gray>=250)holes+=1.;
                    ++n;
                }
            }
            std::fprintf(stderr,"graphite-reference %s center_coverage=%.4f paper_fraction=%.4f samples=%d\n",label,total/n,holes/n,n);
            return total/n;
        };
        coverage(90,90,"light");coverage(180,90,"heavy");coverage(360,90,"repeat");
        const double soft=coverage(450,0,"6B_max_one_pass"),softRepeat=coverage(550,0,"6B_max_five_passes");
        // Adjacent-pixel contrast in a narrow central strip, with neither
        // the footprint edge nor antialiased boundary in the measurement.
        // The default .32 document-unit grain is smaller than one pixel.
        // Verify that ordinary zoom retains visible paper texture rather
        // than collapsing to spatially uniform material transfer.
        auto toothContrast=[&](int y){
            const double sx=double(image.width())/640.,sy=double(image.height())/640.;
            double sum=0.,squared=0.;size_t n=0;
            for(int x=100;x<499;++x){
                const auto at=[&](int u,int dy){
                    const double center=y+8.*std::sin((u-40.)*.015);
                    return qGray(image.pixel(qRound(u*sx),qRound((center+dy)*sy)));
                };
                for(int dy=-2;dy<=2;++dy){
                    const double difference=at(x,dy)-at(x+1,dy);
                    sum+=std::abs(difference);squared+=difference*difference;++n;
                }
            }
            const double rms=std::sqrt(squared/double(n));
            std::fprintf(stderr,"graphite-tooth row=%d mean_neighbor_contrast=%.4f rms=%.4f samples=%zu\n",y,sum/double(n),rms,n);
            return rms;
        };
        const double lightTooth=toothContrast(90),heavyTooth=toothContrast(180);
        const double softTooth=toothContrast(450),softRepeatTooth=toothContrast(550);
        std::fprintf(stderr,"graphite-default-grain overview contrast light=%.4f heavy=%.4f\n",lightTooth,heavyTooth);
        // Inspect the darkest residual paper valley, not merely the mean.
        int maxResidual=0;
        for(int x=100;x<500;++x){
            const double center=550.+8.*std::sin((x-40.)*.015);
            for(int dy=-3;dy<=3;++dy)maxResidual=std::max(maxResidual,qGray(image.pixel(
                qRound(x*image.width()/640.),qRound((center+dy)*image.height()/640.))));
        }
        std::fprintf(stderr,"graphite-saturation five_pass_max_residual=%d neighbor_rms=%.4f one_pass_rms=%.4f\n",
            maxResidual,softRepeatTooth,softTooth);
        for(int dy=-16;dy<=16;++dy){
            double total=0.;
            for(int x=100;x<500;++x){
                const double center=450.+8.*std::sin((x-40.)*.015);
                total+=(255-qGray(image.pixel(qRound(x*image.width()/640.),qRound((center+dy)*image.height()/640.))))/255.;
            }
            std::fprintf(stderr,"graphite-profile 6B offset=%d coverage=%.4f\n",dy,total/400.);
        }
        std::fprintf(stderr,"graphite-reference 95pct_center_target %s\n",soft>=.95?"PASS":"FAIL");
        // This is a material-regression gate, not a claim that the
        // material matches an artist's graphite reference.
        return light>0.&&heavy>light&&repeat>heavy&&soft>=.95&&softRepeat>=soft&&lightTooth>0.5&&heavyTooth>0.5
            &&maxResidual<=3&&softRepeatTooth<=softTooth+0.01?0:9;
    }
    const bool smoke=args.contains("--smoke-test");
    const bool bench=args.contains("--benchmark");
    const bool iconTest=args.contains("--icon-test");
    const bool paperTest=args.contains("--paper-test");
    const bool paletteTest=args.contains("--palette-test");
    const bool notebookTest=args.contains("--notebook-test");
    const bool shellTest=args.contains("--shell-test")||iconTest||paperTest||paletteTest||notebookTest;
    const bool gallery=args.contains("--plugin-gallery");
    const int scenarioIndex=args.indexOf("--input-scenario");
    const bool scenario=scenarioIndex>=0 && scenarioIndex+1<args.size();
    const auto artifacts=qEnvironmentVariable("CANVAS_RENDER_ARTIFACT_DIR");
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
        QQmlApplicationEngine engine;
        if(!loadShell(engine))return 1;
        auto *canvas=engine.rootObjects().first()->findChild<CanvasItem *>("canvasSurface");
        if(!canvas){std::fprintf(stderr,"Canvas surface missing\n");return 2;}
        if(!canvas->smoke(dir.filePath("shell.canvas")))return 3;
        QCoreApplication::processEvents();
        if(paperTest||notebookTest||!artifacts.isEmpty()){
            if(!artifacts.isEmpty())QDir().mkpath(artifacts);
            if(auto *window=qobject_cast<QQuickWindow *>(engine.rootObjects().first())){
                // Capture actual shell states, not just the primitive renderer.
                // Process animation frames and the render loop before
                // capture; processEvents alone does not advance transitions.
                auto settle=[](){
                    QEventLoop loop;QTimer::singleShot(350,&loop,&QEventLoop::quit);loop.exec();
                };
                auto capture=[&](const QString &name){
                    settle();
                    auto image=window->grabWindow();
                    if(image.isNull()||!image.save(artifacts+"/"+name+".png")){
                        std::fprintf(stderr,"Shell capture unavailable: %s\n",qPrintable(name));return false;
                    }
                    std::fprintf(stderr,"Shell capture: %s\n",qPrintable(name));
                    return true;
                };
                // Repeater delegates are visual children, not necessarily
                // QObject descendants of the window.
                auto findVisual=[&](auto &&self,QQuickItem *item,const QString &name)->QObject*{
                    if(item->objectName()==name)return item;
                    for(auto *child:item->childItems())if(auto *found=self(self,child,name))return found;
                    return nullptr;
                };
                auto findUi=[&](const char *name)->QObject*{
                    const auto key=QString::fromUtf8(name);
                    if(auto *found=window->findChild<QObject *>(key))return found;
                    return findVisual(findVisual,window->contentItem(),key);
                };
                auto invoke=[&](const char *name,const char *method){
                    settle();
                    auto *item=findUi(name);
                    if(!item){std::fprintf(stderr,"Missing UI: %s\n",name);return false;}
                    const bool ok=QMetaObject::invokeMethod(item,method,Qt::DirectConnection);
                    settle();
                    if(!ok)std::fprintf(stderr,"UI invocation failed: %s/%s\n",name,method);
                    return ok;
                };
                auto visible=[&](const char *name){
                    auto *item=findUi(name);
                    return item&&item->property("visible").toBool();
                };
                window->resize(1280,800);
                if(iconTest){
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
                if(notebookTest){
                    constexpr auto pen="phenix.ink.pen";
                    const auto file=QUrl::fromLocalFile(dir.filePath("mixed-pages.canvas"));
                    auto check=[](bool ok,const char *what){
                        std::fprintf(stderr,"Notebook %s: %s\n",what,ok?"PASS":"FAIL");return ok;
                    };
                    auto menu=[&](const char *name){return invoke("notebooksActionsButton","clicked")&&invoke(name,"clicked");};
                    auto picker=[&]{return menu("notebookPagesButton")&&visible("notebookPagePicker");};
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
                        if(!menu("paperSettingsButton"))return false;
                        auto *type=findUi("paperPattern");auto *x=findUi("paperX");
                        return type&&x&&type->setProperty("currentIndex",pattern)&&x->setProperty("value",spacing)&&invoke("applyPaperSettings","clicked");
                    };
                    auto size=[&](const char *button,int index,int orientation){
                        if(!picker()||!invoke(button,"clicked"))return false;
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
                            frame.pixelColor(outside*dpr)==QColor("#666b75")&&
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
                        qGray(turned.pixel(turnInside))<120&&turned.pixelColor(turnOutside)==QColor("#666b75"),"clip paper and crossing ink under zoom and rotation")||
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
                    if(!check(count()==1,"page switch clears old history rather than leaking another page’s commands"))return 8;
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
                if(paletteTest){
                    constexpr auto pen="phenix.ink.pen";
                    const auto file=QUrl::fromLocalFile(dir.filePath("paint.canvas"));
                    if(!canvas->open(file))return 8;
                    canvas->setTool(pen);
                    if(!canvas->setParameter(pen,"width",16.))return 8;
                    auto field=[&](const char *name,const char *value){
                        auto *item=findUi(name);return item&&item->setProperty("text",QString::fromUtf8(value));
                    };
                    auto openPalette=[&]{
                        return invoke("notebooksActionsButton","clicked")&&invoke("documentPalettesButton","clicked")&&visible("documentPaletteEditor");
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
                        return invoke("notebooksActionsButton","clicked")&&invoke("paperSettingsButton","clicked")&&visible("paperSettings");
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
                    if(!openPalette()||!create("Night")||!swatch("A","#329b55",true)||!swatch("C","#24385b",true)||
                       !invoke("applyDocumentPalette","clicked"))return 8;
                    if(!pixel({500,250},"#329b55")||!pixel({500,330},"#b92d2d")||!pixel({800,210},"#24385b")||
                       !capture("qt-document-colors-night"))return 8;
                    if(!canvas->requestRadial({700,450}))return 8;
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
                if(paperTest) {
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
                        return invoke("notebooksActionsButton","clicked")&&invoke("paperSettingsButton","clicked")&&visible("paperSettings");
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
                    // Select ruled paper through the real dialog and commit a
                    // line through the same typed bridge used for pointer input.
                    if(!openPaper()||!pattern->setProperty("currentIndex",1)||!invoke("applyPaperSettings","clicked"))return 8;
                    constexpr auto lineTool="phenix.geometry.line-tool";
                    if(!canvas->setParameter(lineTool,"snap_to_paper","lines"))return 8;
                    const std::array<CanvasPointerSample,2> samples{
                        canvas_detail::pointerSample(QPointF(90,98),.5,0),
                        canvas_detail::pointerSample(QPointF(185,98),.5,50),
                    };
                    if(!canvas_commit_samples(lineTool,samples.data(),samples.size()))return 8;
                    const auto scene=canvas_detail::object(canvas_scene(lineTool));
                    bool snappedLine=false;
                    for(const auto &group:scene.value("groups").toArray()){
                        if(group.toObject().value("object").isNull())continue;
                        for(const auto &path:group.toObject().value("paths").toArray()){
                            const auto commands=path.toObject().value("commands").toArray();
                            if(commands.size()==2&&commands.at(0).toArray()==QJsonArray{"M",90,96}&&
                                commands.at(1).toArray()==QJsonArray{"L",185,96})snappedLine=true;
                        }
                    }
                    if(!snappedLine){std::fprintf(stderr,"Native Line did not snap to the selected ruled paper\n");return 8;}
                    return 0;
                }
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
                if(!capture("qt-material-shell")||!visible("mainToolRail")||
                   visible("toolFamilyRail")||visible("compactSettingsPanel")||visible("toolSettingsPanel"))return 8;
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
                // Test actual gesture delivery independently of the semantic
                // transition scenarios; no native pen/touch validation implied.
                if(!pointerSwipe("dockTool-phenix.ink.pen",{QPointF(18,0),QPointF(42,0),QPointF(72,0)})||
                   !visible("toolFamilyRail")||visible("compactSettingsPanel")||
                   !capture("qt-dock-pointer-swipe")){
                    std::fprintf(stderr,"Root inward pointer swipe failed: family=%d settings=%d branch=%s\n",
                        int(visible("toolFamilyRail")),int(visible("compactSettingsPanel")),
                        qPrintable(window->property("openDockBranch").toString()));return 8;
                }
                // Each brush publishes a distinct vector body and in-place color
                // sample. Live color writes must only affect that brush.
                const QList<QString> brushIds{"phenix.ink.pen","phenix.ink.fineline","phenix.ink.highlighter","phenix.ink.pencil"};
                const QList<QVariantList> brushColors{{171,23,96},{24,113,179},{255,255,255},{41,47,51}};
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
                const auto *whiteGlyph=findUi("glyph-familyTool-phenix.ink.highlighter");
                if(bodies.size()!=4||samples.size()!=4||!whiteGlyph||!whiteGlyph->property("sampleOutline").toBool()||
                   !checkBrushGlyph("glyph-dockTool-phenix.ink.pen",brushColors[0])||!capture("qt-colored-brush-glyphs")){
                    std::fprintf(stderr,"Distinct brush glyphs or contrasting color accents missing\n");return 8;
                }
                for(qsizetype i=0;i<brushIds.size();++i)
                    if(!canvas->setParameter(brushIds[i],"color",previousColors[i]))return 8;
                settle();
                if(!pointerSwipe("dockTool-phenix.ink.pen",{QPointF(18,0),QPointF(48,0),QPointF(2,0)})||
                   !visible("toolFamilyRail")||!pointerSwipe("familyTool-phenix.ink.pen",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||
                   visible("toolFamilyRail")){
                    std::fprintf(stderr,"Root swipe reversal or hold toggle failed\n");return 8;
                }
                // A held pointer reveals the family provisionally, but must
                // not change the active tool until it is released over a choice.
                auto centerOf=[&](const char *name){
                    auto *item=qobject_cast<QQuickItem*>(findUi(name));
                    return item?item->mapToScene(QPointF(item->width()/2,item->height()/2)):QPointF(-1,-1);
                };
                auto start=centerOf("dockTool-phenix.ink.pen");
                if(start.x()<0)return 8;
                event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                event(QEvent::MouseMove,start+QPointF(18,0),Qt::NoButton,Qt::LeftButton);
                event(QEvent::MouseMove,start+QPointF(38,0),Qt::NoButton,Qt::LeftButton);
                settle();
                if(!visible("toolFamilyRail")||canvas->tool()!="phenix.ink.pen"||
                   !window->property("openDockBranch").toString().isEmpty()||
                   window->property("dockPreviewBranch").toString().isEmpty()){
                    std::fprintf(stderr,"Continuous swipe did not expose a provisional family\n");return 8;
                }
                const auto graphite=centerOf("familyTool-phenix.ink.pencil");
                auto *graphiteLabel=qobject_cast<QQuickItem*>(findUi("variantLabel-familyTool-phenix.ink.pencil"));
                auto *family=qobject_cast<QQuickItem*>(findUi("toolFamilyRail"));
                auto *graphiteTile=qobject_cast<QQuickItem*>(findUi("familyTool-phenix.ink.pencil"));
                if(graphite.x()<0||!graphiteLabel||!graphiteLabel->isVisible()||
                   graphiteLabel->property("truncated").toBool()||!family||family->width()!=68.||
                   !graphiteTile||graphiteTile->width()!=64.||graphiteTile->height()!=76.||
                   graphiteLabel->mapToItem(graphiteTile,QPointF()).y()<46.||
                   graphiteLabel->mapToItem(graphiteTile,QPointF(0,graphiteLabel->height())).y()>graphiteTile->height()){
                    std::fprintf(stderr,"Stacked variant tile label geometry invalid\n");return 8;
                }
                // The graphite row can align with the root after removing the drag handle.
                // Explore along the child rail before returning to that row.
                event(QEvent::MouseMove,graphite+QPointF(0,-24),Qt::NoButton,Qt::LeftButton);
                event(QEvent::MouseMove,graphite,Qt::NoButton,Qt::LeftButton);
                settle();
                if(window->property("dockPreviewTarget").toString()!="phenix.ink.pencil"||
                   canvas->tool()!="phenix.ink.pen"||
                   !capture("qt-dock-continuous-preview")){
                    std::fprintf(stderr,"Continuous preview target mismatch: %s\n",qPrintable(window->property("dockPreviewTarget").toString()));return 8;
                }
                event(QEvent::MouseButtonRelease,graphite,Qt::LeftButton,Qt::NoButton);
                event(QEvent::MouseMove,QPointF(window->width()/2,window->height()/2),Qt::NoButton,Qt::NoButton);
                settle();
                if(canvas->tool()!="phenix.ink.pencil"||!visible("toolFamilyRail")||
                   !window->property("dockPreviewBranch").toString().isEmpty()||
                   !capture("qt-dock-continuous-commit")||
                   !invoke("familyTool-phenix.ink.pen","clicked")||
                   !pointerSwipe("familyTool-phenix.ink.pen",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||visible("toolFamilyRail"))return 8;
                // One pointer may descend into settings before release.
                start=centerOf("dockTool-phenix.ink.pen");
                event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                event(QEvent::MouseMove,start+QPointF(38,0),Qt::NoButton,Qt::LeftButton);
                settle();
                const auto nextGraphite=centerOf("familyTool-phenix.ink.pencil");
                if(nextGraphite.x()<0)return 8;
                event(QEvent::MouseMove,nextGraphite,Qt::NoButton,Qt::LeftButton);
                const auto beyondFamily=[&](QPointF row){
                    auto *rail=qobject_cast<QQuickItem*>(findUi("toolFamilyRail"));
                    return QPointF(rail->mapToScene(QPointF(rail->width()+8,0)).x(),row.y());
                };
                const auto graphiteSettings=beyondFamily(nextGraphite);
                event(QEvent::MouseMove,graphiteSettings,Qt::NoButton,Qt::LeftButton);
                settle();
                if(canvas->tool()!="phenix.ink.pencil"||!visible("compactSettingsPanel")||
                   !capture("qt-dock-continuous-settings"))return 8;
                event(QEvent::MouseButtonRelease,graphiteSettings,Qt::LeftButton,Qt::NoButton);
                settle();
                if(!visible("compactSettingsPanel")||!invoke("familyTool-phenix.ink.pen","clicked")||
                   !pointerSwipe("familyTool-phenix.ink.pen",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||
                   visible("toolFamilyRail"))return 8;
                // Tablet feedback: enter pen family, move parallel to the
                // highlighter row while still near the root-side gutter,
                // then cross directly into its settings in one gesture.
                start=centerOf("dockTool-phenix.ink.pen");
                event(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                event(QEvent::MouseMove,start+QPointF(26,0),Qt::NoButton,Qt::LeftButton);
                settle();
                const auto highlighter=centerOf("familyTool-phenix.ink.highlighter");
                if(highlighter.x()<0)return 8;
                // The taller tiles can align the highlighter center with
                // the root. Explicitly explore the row before descending;
                // a straight root swipe must still open just the family.
                event(QEvent::MouseMove,QPointF(start.x()+26,highlighter.y()-20),Qt::NoButton,Qt::LeftButton);
                event(QEvent::MouseMove,QPointF(start.x()+26,highlighter.y()),Qt::NoButton,Qt::LeftButton);
                const auto highlighterSettings=beyondFamily(highlighter);
                event(QEvent::MouseMove,highlighterSettings,Qt::NoButton,Qt::LeftButton);
                event(QEvent::MouseButtonRelease,highlighterSettings,Qt::LeftButton,Qt::NoButton);
                settle();
                if(canvas->tool()!="phenix.ink.highlighter"||!visible("compactSettingsPanel")||
                   !capture("qt-dock-highlighter-continuous-settings")||
                   !invoke("familyTool-phenix.ink.pen","clicked")||
                   !pointerSwipe("familyTool-phenix.ink.pen",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||
                   visible("toolFamilyRail"))return 8;
                // The construction family replaces the global profile toggle
                // and remains available without activating a guide first.
                if(visible("interactionProfileButton")||!visible("dockTool-phenix.geometry.construct.line"))return 8;
                if(!pointerSwipe("dockTool-phenix.geometry.construct.line",{QPointF(18,0),QPointF(42,0),QPointF(72,0)})||
                   !visible("familyTool-phenix.geometry.construct.point")||visible("compactSettingsPanel"))return 8;
                if(!invoke("familyTool-phenix.geometry.construct.point","clicked")||
                   canvas->tool()!="phenix.geometry.construct.point"||
                   !capture("qt-dock-construction-family")||
                   !pointerSwipe("familyTool-phenix.geometry.construct.point",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||
                   !invoke("dockTool-phenix.ink.pen","clicked"))return 8;
                // Reverse a provisional opening gesture: no tool selection
                // and no permanently opened branch.
                if(!pointerSwipe("dockTool-phenix.ink.pen",{QPointF(18,0),QPointF(42,0),QPointF(2,0)})||
                   visible("toolFamilyRail")||canvas->tool()!="phenix.ink.pen"||
                   !window->property("dockPreviewBranch").toString().isEmpty())return 8;
                // Mirror the same real pointer gestures, not a second navigation policy.
                if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
                settle();
                auto *rightDock=qobject_cast<QQuickItem*>(findUi("anchoredDock"));
                if(!rightDock||std::abs(rightDock->x()+rightDock->width()-window->width())>1.||
                   !pointerSwipe("dockTool-phenix.ink.pen",{QPointF(-18,0),QPointF(-42,0),QPointF(-100,0)})||
                   !visible("toolFamilyRail")||visible("compactSettingsPanel"))return 8;
                auto *rightRoot=qobject_cast<QQuickItem*>(findUi("mainToolRail"));
                auto *rightFamily=qobject_cast<QQuickItem*>(findUi("toolFamilyRail"));
                if(!rightRoot||!rightFamily||std::abs(rightFamily->mapToScene(QPointF(rightFamily->width(),0)).x()-rightRoot->mapToScene(QPointF()).x())>1.||
                   !capture("qt-dock-right-anchor")||
                   !pointerSwipe("familyTool-phenix.ink.pen",{QPointF(18,0),QPointF(42,0),QPointF(100,0)})||
                   visible("toolFamilyRail")||
                   !QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
                settle();
                // Exercise the real press/hold path independently of signals.
                auto pointerHold=[&](const char *name){
                    auto at=centerOf(name);
                    if(at.x()<0)return false;
                    event(QEvent::MouseMove,at,Qt::NoButton,Qt::NoButton);
                    event(QEvent::MouseButtonPress,at,Qt::LeftButton,Qt::LeftButton);
                    QEventLoop wait;QTimer::singleShot(750,&wait,&QEventLoop::quit);wait.exec();
                    event(QEvent::MouseButtonRelease,at,Qt::LeftButton,Qt::NoButton);
                    event(QEvent::MouseMove,QPointF(window->width()/2,window->height()/2),Qt::NoButton,Qt::NoButton);
                    settle();
                    return true;
                };
                if(!pointerHold("dockTool-phenix.ink.pen")||!visible("compactSettingsPanel")||
                   visible("toolFamilyRail")||!capture("qt-dock-pointer-hold")||
                   !pointerHold("dockTool-phenix.ink.pen")||visible("compactSettingsPanel")){
                    std::fprintf(stderr,"Root pointer hold failed to toggle only settings\n");return 8;
                }
                // Navigation signals also exercise transitions independently
                // of the pointer event recognizers.
                const auto swipe=[&](const char *name,double distance){
                    settle();
                    auto *item=findUi(name);
                    if(!item)return false;
                    const bool ok=QMetaObject::invokeMethod(item,"navigationSwiped",Qt::DirectConnection,Q_ARG(double,distance));
                    settle();
                    return ok;
                };
                if(!invoke("dockTool-phenix.ink.pen","clicked")||canvas->tool()!="phenix.ink.pen"||
                   visible("toolFamilyRail")||visible("compactSettingsPanel")||
                   !capture("qt-dock-tap-select"))return 8;
                if(!swipe("dockTool-phenix.ink.pen",48)||!visible("toolFamilyRail")||
                   visible("compactSettingsPanel")||!capture("qt-dock-swipe-family"))return 8;
                if(!invoke("familyTool-phenix.ink.pencil","clicked")||canvas->tool()!="phenix.ink.pencil"||
                   !visible("toolFamilyRail")||visible("compactSettingsPanel")||
                   !swipe("familyTool-phenix.ink.pencil",48)||!visible("compactSettingsPanel")||
                   !invoke("familyTool-phenix.ink.pencil","pressAndHold")||visible("compactSettingsPanel")||
                   !invoke("familyTool-phenix.ink.pencil","pressAndHold")||!visible("compactSettingsPanel")||
                   !capture("qt-dock-hold-settings"))return 8;
                // Exercise physical pointer dispatch on the disclosure
                // affordance and header, on both anchored dock sides.
                // Compare committed render groups independently of the visible
                // dock and overlays: moving the dock can uncover old ink,
                // but a navigation gesture must never add or change ink.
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
                    if(!pointerSwipe("fullSettingsToggle",{QPointF(direction*18,0),QPointF(direction*42,0),QPointF(direction*72,0)})||
                       !visible("toolSettingsPanel")||!unchangedDisclosure()||!capture(right?"qt-settings-swipe-expanded-right":"qt-settings-swipe-expanded-left")||
                       !pointerSwipe("collapseFullSettings",{QPointF(-direction*18,0),QPointF(-direction*42,0),QPointF(-direction*72,0)})||
                       visible("toolSettingsPanel")||!visible("compactSettingsPanel")||!unchangedDisclosure()||
                       !capture(right?"qt-settings-swipe-compact-right":"qt-settings-swipe-compact-left")){
                        std::fprintf(stderr,"Settings disclosure swipe failed (%s dock)\n",right?"right":"left");return 8;
                    }
                    if(right){if(!QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;settle();}
                }
                if(!invoke("fullSettingsToggle","clicked")||!visible("toolSettingsPanel")||
                   !swipe("familyTool-phenix.ink.pencil",-48)||!visible("mainToolRail")||
                   visible("toolFamilyRail")||visible("toolSettingsPanel")||visible("compactSettingsPanel")||
                   canvas->tool()!="phenix.ink.pencil"||!capture("qt-dock-branch-closed")||
                   !swipe("dockTool-phenix.ink.pen",48)||!visible("toolFamilyRail")||
                   visible("toolSettingsPanel")||visible("compactSettingsPanel")||
                   !invoke("familyTool-phenix.ink.pencil","pressAndHold")||!visible("toolSettingsPanel")||
                   !capture("qt-dock-branch-restored-expanded")||
                   !invoke("collapseFullSettings","clicked")||
                   !swipe("familyTool-phenix.ink.pencil",-48)||visible("toolFamilyRail")||
                   !invoke("dockTool-phenix.ink.pen","pressAndHold")||!visible("mainToolRail")||
                   visible("toolFamilyRail")||!visible("compactSettingsPanel")||
                   canvas->tool()!="phenix.ink.pencil"||!capture("qt-dock-direct-settings")||
                   !invoke("dockTool-phenix.ink.pen","pressAndHold")||visible("compactSettingsPanel")||
                   !swipe("dockTool-phenix.ink.pen",48)||!visible("toolFamilyRail")||
                   visible("compactSettingsPanel")||!invoke("familyTool-phenix.ink.pen","clicked")||
                   !invoke("familyTool-phenix.ink.pen","pressAndHold")||
                   canvas->tool()!="phenix.ink.pen"||!visible("compactSettingsPanel"))return 8;
                auto checkTouchTarget=[&](const char *name){
                    auto *item=findUi(name);
                    const bool ok=item&&item->property("width").toDouble()>=48&&item->property("height").toDouble()>=48;
                    if(!ok)std::fprintf(stderr,"Material touch target below 48dp: %s\n",name);
                    return ok;
                };
                if(!checkTouchTarget("allToolsButton")||!checkTouchTarget("dockTool-phenix.ink.pen")||
                   !checkTouchTarget("familyTool-phenix.ink.pen")||!checkTouchTarget("fingerDrawButton")||!checkTouchTarget("fullSettingsToggle")||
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
                   visible("toolCategoryScroll")||visible("emptyToolSearch")||!capture("qt-tool-search"))return 8;
                if(!search->setProperty("text","no-such-tool-123")||!invoke("toolSearchField","textEdited")||
                   !visible("emptyToolSearch")||!capture("qt-tool-search-empty"))return 8;
                if(!invoke("clearToolSearch","clicked")||!visible("toolCategoryScroll")||visible("emptyToolSearch")||
                   !invoke("toolLibraryPopup","close"))return 8;
                canvas->setTool("phenix.ink.pen");
                // Subsequent settings-specific checks use direct access without a family rail.
                if(!swipe("dockTool-phenix.ink.pen",-48)||visible("toolFamilyRail")||
                   !pointerHold("dockTool-phenix.ink.pen"))return 8;
                if(!visible("compactSettingsPanel")||!invoke("fullSettingsToggle","clicked")||
                   !capture("qt-brush-options")||!visible("toolSettingsPanel")||
                   visible("inspectorVariants")||visible("compactSettingsPanel")||visible("quickPaletteSection")||findUi("toolOptionsPopup"))return 8;
                if(!invoke("full-palette-color","clicked")||!capture("qt-layered-palette")||!visible("toolSettingsPanel")||!visible("quickSettingsPopup"))return 8;
                if(!invoke("customColorButton","clicked")||!capture("qt-layered-custom-color")||!visible("toolSettingsPanel")||!visible("quickSettingsPopup")||!visible("advancedColorPopup"))return 8;
                if(!invoke("advancedColorPopup","close")||!visible("quickSettingsPopup")||!visible("toolSettingsPanel"))return 8;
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
                if(!capture("qt-brush-settings")||!invoke("collapseFullSettings","clicked")||visible("toolSettingsPanel"))return 8;
                if(!invoke("quick-width","clicked")||!capture("qt-quick-size")||!invoke("preset-width-6","clicked")||!checkValue("width",12.))return 8;
                if(!invoke("quick-opacity","clicked")||!capture("qt-quick-opacity"))return 8;
                if(auto *slider=findUi("quickParameterSlider");!slider||
                   !slider->setProperty("value",(.8-.01)/.99)||
                   !invoke("quickParameterSlider","moved")||!checkValue("opacity",.75))return 8;
                if(!invoke("preset-opacity-2","clicked")||!checkValue("opacity",0.5))return 8;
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
                if(!visible("compactSettingsPanel")||!swipe("dockTool-phenix.ink.pen",-48)||
                   visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel"))return 8;
                settle();
                const auto bareRadialCanvas=window->grabWindow();
                if(!canvas->requestRadial({window->width()/2.,window->height()/2.})||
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
                    "return sectors.length===5 && !!paletteParent && close(quickStep,60) &&"
                    " sectors.every((s,i)=>close(s.start,i*quickStep)&&close(s.end,(i+1)*quickStep)) &&"
                    " close(paletteParent.start,sectors[4].end)&&close(paletteParent.end,360)&&"
                    " close(paletteParent.end-paletteParent.start,quickStep);"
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
                const auto initialRangePreview=rangePreview?rangePreview->property("rendered").toString():QString();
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
                   !rangePreview||initialRangePreview.isEmpty()||
                   rangePreview->property("rendered").toString()==initialRangePreview||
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
                const auto radialMenu=canvas->menu(canvas->tool()).value("radial").toMap();
                const auto paletteChoices=radialMenu.value("palette").toMap().value("kind").toMap().value("choices").toList();
                if(paletteChoices.isEmpty())return 8;
                const auto firstSwatch=paletteChoices[0].toList().value(1);
                const auto colorParentAngle=radialPopup->property("paletteAngle").toDouble();
                const auto customAngle=radialPopup->property("paletteCustomAngle").toDouble();
                const auto swatchAngle=customAngle-radialPopup->property("paletteStep").toDouble();
                const auto swatchRadius=radialOuter+radialThickness/2.;
                const auto colorParentRadius=(radialInner+radialOuter)/2.;
                const auto colorParent=radialPoint(colorParentAngle,colorParentRadius);
                const auto swatchPoint=radialPoint(swatchAngle,swatchRadius);
                const auto customPoint=radialPoint(customAngle,swatchRadius);
                auto colorPress=[&](QPointF p){event(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);};
                auto colorMove=[&](QPointF p){event(QEvent::MouseMove,p,Qt::NoButton,Qt::LeftButton);};
                auto colorRelease=[&](QPointF p){event(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);settle();};
                auto expandedPalette=[&]{return radialPopup->property("paletteOpen").toBool();};
                const auto wheelBeforePalette=window->grabWindow();
                colorPress(colorParent);
                if(!expandedPalette()||radialPopup->property("page").toInt()!=0||
                   value("color")!=colorBeforeArc||!capture("qt-radial-color-arc"))return 8;
                QQmlExpression centeredFan(qmlContext(radialPopup),radialPopup,QStringLiteral(
                    "(() => {"
                    "const first=paletteItems[0],last=paletteItems[paletteItems.length-1];"
                    "const theta=(first.mid-90)*Math.PI/180,r=(first.inner+first.outer)/2;"
                    "return first.start>360 &&"
                    " Math.abs((first.end+last.start)/2-paletteParent.mid)<.001 &&"
                    " (currentHit(polarPosition(Math.cos(theta)*r,Math.sin(theta)*r))||{}).key==='custom';"
                    "})()"));
                if(!centeredFan.evaluate().toBool()||centeredFan.hasError()){
                    std::fprintf(stderr,"Color fan is not centered or does not hit across 360 degrees\n");return 8;
                }
                const auto wheelWithPalette=window->grabWindow();
                auto sameRadialPixel=[&](QPointF scene,const QImage &before,const QImage &after){
                    if(before.isNull()||before.size()!=after.size())return false;
                    const QPoint px(qRound(scene.x()*after.width()/window->width()),
                                    qRound(scene.y()*after.height()/window->height()));
                    return after.rect().contains(px)&&before.pixel(px)==after.pixel(px);
                };
                if(!sameRadialPixel(radialPoint(colorParentAngle+165.,swatchRadius),wheelBeforePalette,wheelWithPalette)||
                   QLineF(colorParent,radialPoint(colorParentAngle,colorParentRadius)).length()>.5){
                    std::fprintf(stderr,"Color arc moved the wheel or filled unused space\n");return 8;
                }
                colorMove(swatchPoint);
                if(!expandedPalette()||value("color")!=colorBeforeArc)return 8;
                colorMove(colorParent);
                if(expandedPalette())return 8;
                colorMove(radialPoint(colorParentAngle,colorParentRadius+2.));
                if(expandedPalette())return 8;
                colorMove(radialPoint(colorParentAngle,colorParentRadius+23.));
                if(!expandedPalette())return 8;
                colorMove(swatchPoint);
                if(value("color")!=colorBeforeArc)return 8;
                colorRelease(swatchPoint);
                if(visible("radialQuickSettings")||!checkValue("color",firstSwatch))return 8;
                // Custom replaces the home ring at the same anchor.
                const QPointF wheelOrigin(window->width()/2.,window->height()/2.);
                if(!canvas->requestRadial(wheelOrigin))return 8;
                settle();
                colorPress(colorParent);colorRelease(colorParent);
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
                   !canvas->requestRadial(wheelOrigin))return 8;
                settle();

                // The segmented setting is visible in the home wedge,
                // never a submenu. All states share one captured gesture.
                const auto choiceBefore=value("snap_property");
                auto *choiceWedge=findUi("radialChoiceWedge-snap_property");
                if(!choiceWedge||!visible("radialChoiceIcon-0"))return 8;
                QQmlExpression allStates(qmlContext(choiceWedge),choiceWedge,QStringLiteral(
                    "segments.length>=2 && segments.length===options.length &&"
                    " segments.every(s=>!!s.option.label && !!s.option.icon && s.start>sector.start && s.end<sector.end) &&"
                    " bandInner>sector.inner && bandOuter<sector.outer"));
                if(!allStates.evaluate().toBool()||allStates.hasError()||
                   !capture("qt-radial-toggle-states"))return 8;
                const auto bandStart=choiceWedge->property("bandStart").toDouble();
                const auto step=choiceWedge->property("step").toDouble();
                const auto bandRadius=(choiceWedge->property("bandInner").toDouble()+
                                       choiceWedge->property("bandOuter").toDouble())/2.;
                const int selected=choiceWedge->property("selectedIndex").toInt();
                if(selected<0)return 8;
                const int alternative=selected==0?1:0;
                QQmlExpression alternativeValue(qmlContext(radialPopup),radialPopup,QStringLiteral(
                    "sectors.find(entry=>entry.parameter.key==='snap_property').parameter.kind.choices[%1][1]").arg(alternative));
                const auto expectedMode=alternativeValue.evaluate();
                const auto committedPoint=radialPoint(bandStart+(selected+.5)*step,bandRadius);
                const auto modeTarget=radialPoint(bandStart+(alternative+.5)*step,bandRadius);
                colorPress(committedPoint);
                colorMove(modeTarget);
                if(choiceWedge->property("candidate").toInt()!=alternative||
                   !checkValue("snap_property",choiceBefore))return 8;
                colorRelease(radialPoint(0.,0.)); // Leaving the wedge cancels instead of changing another setting.
                if(!checkValue("snap_property",choiceBefore))return 8;
                colorPress(committedPoint);
                colorMove(modeTarget);
                colorRelease(modeTarget);
                if(!checkValue("snap_property",expectedMode)||!visible("radialQuickSettings")||
                   choiceWedge->property("selectedIndex").toInt()!=alternative||
                   !invoke("radialQuickSettings","close")||
                   !canvas->setParameter("phenix.ink.pen","snap_property",choiceBefore)||
                   !canvas->requestRadial(wheelOrigin))return 8;
                settle();
                const auto groups=canvas->menu(canvas->tool()).value("radial").toMap().value("groups").toList();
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
                const auto centerTap=radialPoint(0.,0.);
                // The production catalog currently has two levels; the
                // child arc is centered on its root folder, not the screen.
                const double groupAngle=(groupIndex+.5)*360./groups.size();
                const double boundary=radialInner+radialThickness, childRadius=boundary+radialThickness/2.;
                const double target=radialPopup->property("navigationTarget").toDouble();
                const double childStep=std::min(360./members.size(),std::max(24.,2.*std::asin(std::min(1.,target/(2.*childRadius)))*180./3.14159265358979323846));
                const double rootRadius=radialInner+radialThickness/2.;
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
                    "return entry.outer-entry.inner === ringThickness && box.glyphSize === 20 &&"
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
                // A stationary pointer-down must expose the root ring before
                // any movement or release. A tap leaves it visible.
                press(centerTap);
                if(!state(1)||!capture("qt-radial-tool-groups"))return 8;
                release(centerTap);
                if(!state(1))return 8;
                // A folder opens during contact; releasing on it does not
                // select or close. Ancestor sectors remain rendered.
                press(groupTap);
                if(!state(2)||!capture("qt-radial-tool-family"))return 8;
                const auto radialFamily=window->grabWindow();
                const auto sameBackgroundAt=[&](QPointF scene){
                    if(radialFamily.isNull()||radialFamily.size()!=bareRadialCanvas.size())return false;
                    const QPoint pixel(qRound(scene.x()*radialFamily.width()/window->width()),
                                       qRound(scene.y()*radialFamily.height()/window->height()));
                    return radialFamily.rect().contains(pixel)&&radialFamily.pixel(pixel)==bareRadialCanvas.pixel(pixel);
                };
                if(!sameBackgroundAt(centerTap)||!sameBackgroundAt(radialPoint(groupAngle+180.,childRadius))){
                    std::fprintf(stderr,"Unused radial space painted over the canvas\n");return 8;
                }
                for(const auto &brushId:brushIds){
                    const auto rgb=canvas->menu(brushId).value("panel").toMap().value("values").toMap().value("color").toList();
                    if(rgb.size()!=3||!checkBrushGlyph("radialGlyph-"+brushId,rgb))return 8;
                }
                release(groupTap);
                if(!state(2))return 8;
                // Cross shallowly into the entry sector and immediately
                // correct; a deep inward crossing closes only that ring.
                press(childCenter);
                move(radialPoint(groupAngle,boundary-2.));
                if(!state(2))return 8;
                move(childCenter);
                if(!state(2))return 8;
                // A shallow return that settles can pop via the grace
                // timer. It still needs meaningful outward travel to reopen,
                // even when that travel has to continue past the old rim.
                move(radialPoint(groupAngle,boundary-2.));
                {
                    QEventLoop grace;
                    QTimer::singleShot(130,&grace,&QEventLoop::quit);
                    grace.exec();
                }
                if(!state(1))return 8;
                move(radialPoint(groupAngle,boundary+2.));
                if(!state(1))return 8;
                move(childCenter);
                if(!state(2))return 8;
                // Travel tangentially in the outer ring, then cross inward
                // through a different root sector: no sibling switch/pop.
                for(int i=1;i<=12;++i)move(radialPoint(groupAngle+15.*i,childRadius));
                move(radialPoint(groupAngle+180.,rootRadius));
                if(!state(2))return 8;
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
                if(!state(1))return 8;
                release(groupTap);
                if(!state(1))return 8;
                // A new press is deliberate and need not travel first.
                press(groupTap);
                if(!state(2))return 8;
                move(childCenter);
                move(radialPoint(groupAngle+180./groups.size()+8.,childRadius));
                move(radialPoint(groupAngle+180./groups.size()+8.,rootRadius));
                if(!state(2))return 8;
                move(groupTap);
                if(!state(1))return 8;
                release(centerTap);
                if(!state(1))return 8;
                // The inner edge is a valid route too, but the hub
                // itself and a different sector do not close this child.
                press(groupTap);
                if(!state(2))return 8;
                move(childCenter);
                for(int i=1;i<=12;++i)move(radialPoint(groupAngle+15.*i,childRadius));
                move(centerTap);
                if(!state(2))return 8;
                move(radialPoint(groupAngle,radialInner+radialPopup->property("boundarySlop").toDouble()+3.));
                if(!state(1)){
                    std::fprintf(stderr,"Radial backtracking through the inner edge of the parent failed\n");return 8;
                }
                release(centerTap);
                if(!state(1))return 8;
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
                if(!canvas->requestRadial({window->width()/2.,window->height()/2.})||
                   !capture("qt-radial-pencil-settings")||!visible("radialQuickSettings")||
                   radialPopup->property("page").toInt()!=0||
                   radialPopup->property("toolId").toString()!="phenix.ink.pencil"||
                   !invoke("radialQuickSettings","close"))return 8;
                if(visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel")){
                    std::fprintf(stderr,"Radial tool selection opened the closed dock\n");return 8;
                }
                canvas->setTool("phenix.ink.pen");
                if(!canvas->setParameter("phenix.ink.pen","width",beforeRadialWidth))return 8;
                settle();
                if(visible("compactSettingsPanel")||visible("toolFamilyRail")||visible("toolSettingsPanel")||
                   !pointerHold("dockTool-phenix.ink.pen")||!visible("compactSettingsPanel")||
                   visible("toolFamilyRail")||visible("toolSettingsPanel")||canvas->tool()!="phenix.ink.pen"){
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
                auto semanticTrack=[&](const char *name,const char *style){
                    auto *track=findUi(name);
                    return track&&track->property("style").toString()==style;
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
                std::fprintf(stderr,"Latest-value slider burst and preview: PASS\n");
                if(!invoke("direct-color-2","clicked")||!checkValue("color",QVariantList{185,45,45}))return 8;
                auto *selectedSwatch=findUi("direct-color-2");
                auto *otherSwatch=findUi("direct-color-1");
                if(!selectedSwatch||!otherSwatch||!selectedSwatch->property("selected").toBool()||
                   otherSwatch->property("selected").toBool())return 8;
                if(!canvas->shellDeferredParameter()||!capture("qt-tablet-direct-adjustments")||
                   !capture("qt-tablet-semantic-rail-adjusted"))return 8;
                if(!visible("compactSettingsPanel")||findUi("compactSettingsToggle"))return 8;
                if(!invoke("fullSettingsToggle","clicked")||!visible("toolSettingsPanel")||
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
                const QString sampleBefore=findUi("full-live-stroke")->property("rendered").toString();
                const auto beforeValues=canvas->menu("phenix.ink.pen").value("panel").toMap().value("values").toMap();
                auto changedValues=beforeValues;changedValues.insert("opacity",.2);
                const auto previewWidth=qRound(widthTrack->property("width").toDouble());
                const auto previewHeight=qRound(widthTrack->property("height").toDouble());
                auto previewSource=[&](const QVariantMap &v){return canvas->parameterPreview("phenix.ink.pen","width",v,previewWidth,previewHeight).value("source").toString();};
                const auto widthActual=previewSource(beforeValues);
                const auto widthOther=previewSource(changedValues);
                changedValues=beforeValues;changedValues.insert("width",18.);
                if(widthActual.isEmpty()||sampleBefore.isEmpty()||widthOther.isEmpty()||widthOther==widthActual||
                   previewSource(changedValues)!=widthActual||
                   !checkValue("opacity",.75)){
                    std::fprintf(stderr,"Context-dependent preview cache or non-mutating settings invariant failed\n");return 8;
                }
                const auto liveSource=[&](const QVariantMap &v){return canvas->parameterPreview("phenix.ink.pen","",v,previewWidth,64).value("source").toString();};
                if(liveSource(beforeValues).isEmpty()||liveSource(changedValues)==liveSource(beforeValues))return 8;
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
                    if(liveTrack->property("signature")!=signature||liveTrack->property("rendered").toString()!=sampleBefore||
                       liveTrack->property("previewScale")!=sampleScale||!liveTrack->property("renderedPreview").toBool())return 8;
                }
                if(std::abs(canvas->viewScale()-initialScale)>1e-8||!previewReady("full-live-stroke")||
                   liveTrack->property("rendered").toString()!=sampleBefore){
                    std::fprintf(stderr,"Settings preview changed during navigation\n");return 8;
                }
                std::fprintf(stderr,"Viewport-independent settings preview: PASS\n");
                // Inspect the actual renderer output rather than trusting
                // that a nonempty PNG means the normal ink is continuous.
                const auto sampleImage=QImage::fromData(QByteArray::fromBase64(liveSource(beforeValues).section(',',1).toLatin1()),"PNG");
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
                if(findUi("full-live-stroke")->property("rendered").toString()==sampleBefore)return 8;
                if(!opacitySlider->setProperty("value",(.8-.01)/.99)||!invoke("full-slider-opacity","moved")||!checkValue("opacity",.75))return 8;
                if(!invoke("parameter-help-opacity","clicked")||!previewReady("help-preview-opacity")||
                   !capture("qt-opacity-visual-help"))return 8;
                if(!invoke("parameter-help-opacity","clicked"))return 8;
                auto *range=findUi("full-range-pressure_range");
                if(!range||!visible("full-range-pressure_range")||visible("full-slider-pressure_opacity"))return 8;
                auto pressure=range->property("first").value<QObject*>();
                if(!pressure||!pressure->setProperty("value",.3)||!QMetaObject::invokeMethod(pressure,"moved",Qt::DirectConnection))return 8;
                settle();
                const auto limits=value("pressure_range").toList();
                if(limits.size()!=2||std::abs(limits[0].toDouble()-.3)>1e-8||std::abs(limits[1].toDouble()-1.)>1e-8)return 8;
                if(!previewReady("full-live-stroke")||!capture("qt-pressure-effect-range"))return 8;
                if(!pressure->setProperty("value",0.)||!QMetaObject::invokeMethod(pressure,"moved",Qt::DirectConnection))return 8;
                if(!invoke("advancedSettingsHeading","clicked")||!visible("full-slider-pressure_opacity")||
                   !capture("qt-advanced-ink-settings"))return 8;
                auto *fullSwatch=qobject_cast<QQuickItem*>(findUi("full-swatch-color-0"));
                auto *fullPalette=qobject_cast<QQuickItem*>(findUi("full-palette-color"));
                if(!fullSwatch||!fullPalette||
                   std::abs(fullSwatch->mapToScene(QPointF()).y()-fullPalette->mapToScene(QPointF()).y())>1){
                    std::fprintf(stderr,"Full settings palette must fit on one row\n");return 8;
                }
                auto *settingsScroll=findUi("fullSettingsScroll");
                auto *scrollbar=qobject_cast<QQuickItem*>(findUi("inspectorScrollbar"));
                auto *scroll=qobject_cast<QQuickItem*>(settingsScroll);
                if(!scroll||!scrollbar||scrollbar->x()<scroll->width()-12){
                    std::fprintf(stderr,"Inspector scrollbar must occupy trailing gutter\n");return 8;
                }
                if(!settingsScroll||settingsScroll->property("height").toDouble()<=420){
                    std::fprintf(stderr,"Tablet inspector did not use available vertical space\n");return 8;
                }
                if(!invoke("advancedSettingsHeading","clicked")||visible("full-slider-pressure_opacity"))return 8;
                auto *inlineValue=qobject_cast<QQuickItem*>(findUi("full-input-opacity"));
                auto *inlineSlider=qobject_cast<QQuickItem*>(findUi("full-slider-opacity"));
                if(!inlineValue||!inlineSlider||
                   inlineValue->mapToScene(QPointF(0,inlineValue->height())).y()>inlineSlider->mapToScene(QPointF()).y()+1.||
                   inlineSlider->width()<inlineValue->width()*2.)return 8;
                if(!inlineValue->setProperty("text","60")||!invoke("full-input-opacity","accepted")||!checkValue("opacity",.6))return 8;
                if(!inlineValue->setProperty("text","75")||!invoke("full-input-opacity","accepted")||!checkValue("opacity",.75))return 8;
                auto *opacityLabel=findUi("full-value-opacity");
                if(!opacityLabel||opacityLabel->property("text").toString()!="75%")return 8;
                if(!invoke("full-swatch-color-3","clicked")||!checkValue("color",QVariantList{36,107,93})||!visible("toolSettingsPanel"))return 8;
                if(!invoke("full-value-opacity","clicked")||!visible("quickSettingsPopup")||
                   !visible("toolSettingsPanel")||!capture("qt-full-opacity-popup")||
                   !invoke("preset-opacity-2","clicked")||!checkValue("opacity",0.5)||!visible("toolSettingsPanel"))return 8;
                if(!invoke("full-palette-color","clicked")||!visible("quickSettingsPopup")||
                   !visible("toolSettingsPanel")||!capture("qt-full-color-palette")||
                   !invoke("preset-color-2","clicked")||!checkValue("color",QVariantList{185,45,45})||!visible("toolSettingsPanel"))return 8;
                if(!capture("qt-full-settings-applied"))return 8;
                if(findUi("full-value-flow"))return 8;
                if(!invoke("full-value-opacity","clicked"))return 8;
                auto *numericValue=findUi("quickNumericValue");
                if(!numericValue||numericValue->property("text").toString()!="50"||
                   !numericValue->setProperty("text","62.5")||
                   !invoke("quickNumericValue","accepted")||!checkValue("opacity",.625)||
                   !visible("toolSettingsPanel")||!capture("qt-full-precise-percent"))return 8;
                // Dismissing an uncommitted adjustment must restore the
                // actual setting even when the same popup opens again.
                if(!invoke("full-value-opacity","clicked"))return 8;
                numericValue=findUi("quickNumericValue");
                if(!numericValue||numericValue->property("text").toString()!="62.5"||
                   !numericValue->setProperty("text","20")||
                   !invoke("quickSettingsPopup","close")||!checkValue("opacity",.625)||
                   !invoke("full-value-opacity","clicked"))return 8;
                numericValue=findUi("quickNumericValue");
                if(!numericValue||numericValue->property("text").toString()!="62.5"||
                   !invoke("quickSettingsPopup","close")||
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
                // Different tools remember independent settings density.
                canvas->setTool("phenix.ink.highlighter");
                settle();
                if(canvas->tool()!="phenix.ink.highlighter"||visible("toolSettingsPanel")||
                   !visible("compactSettingsPanel")||!capture("qt-tablet-highlighter-compact")){
                    std::fprintf(stderr,"Highlighter density restore failed: tool=%s full=%d compact=%d branch=%s direct=%d settings=%d\n",
                        qPrintable(canvas->tool()),int(visible("toolSettingsPanel")),int(visible("compactSettingsPanel")),
                        qPrintable(window->property("openDockBranch").toString()),int(window->property("directDockAccess").toBool()),
                        int(window->property("settingsVisible").toBool()));return 8;
                }
                if(window->property("activeColorHex").toString()!=colorHex(highlighterColor)||
                   !invoke("direct-color-1","clicked")||!checkValue("color",penColor)||
                   !capture("qt-tablet-highlighter-palette")){
                    std::fprintf(stderr,"Highlighter palette restore failed: expected=%s actual=%s\n",qPrintable(colorHex(highlighterColor)),qPrintable(window->property("activeColorHex").toString()));return 8;
                }
                canvas->setTool("phenix.ink.pen");
                settle();
                if(window->property("activeColorHex").toString()!=colorHex(penColor)||!checkValue("color",penColor))return 8;
                settle();
                if(!visible("toolSettingsPanel")||visible("compactSettingsPanel")||
                   !capture("qt-tablet-pen-restored-full"))return 8;
                if(!invoke("collapseFullSettings","clicked")||visible("toolSettingsPanel")||
                   !visible("compactSettingsPanel")||canvas->secondaryInputExclusion())return 8;
                canvas->setTool("phenix.ink.highlighter");
                settle();
                if(!invoke("fullSettingsToggle","clicked")||!visible("toolSettingsPanel"))return 8;
                canvas->setTool("phenix.ink.pen");
                settle();
                if(visible("toolSettingsPanel")||!visible("compactSettingsPanel"))return 8;
                canvas->setTool("phenix.ink.highlighter");
                settle();
                if(!visible("toolSettingsPanel")||!checkSettingsWidth("highlighter")||
                   !capture("qt-tablet-highlighter-full")||!invoke("collapseFullSettings","clicked"))return 8;
                canvas->setTool("phenix.ink.pen");
                settle();
                window->resize(800,1280);
                if(!capture("qt-tablet-portrait-shell"))return 8;
                if(!invoke("fullSettingsToggle","clicked")||!checkSettingsWidth("portrait tablet 800")||
                   !capture("qt-tablet-portrait-full-settings")||!invoke("collapseFullSettings","clicked"))return 8;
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
                if(!invoke("fullSettingsToggle","clicked")||!previewReady("full-live-stroke")||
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
                const auto graphiteValues=canvas->menu("phenix.ink.pencil").value("panel").toMap().value("values");
                const auto grain=canvas->parameterPreview("phenix.ink.pencil","grain",graphiteValues,192,40).value("source").toString();
                if(grain.isEmpty()||!grain.startsWith("data:image/png;base64,")||
                   !invoke("collapseFullSettings","clicked"))return 8;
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
                        std::abs(statusStrip->y())<1.&&
                        statusStrip->property("topLeftRadius").toDouble()==0.&&
                        statusStrip->property("topRightRadius").toDouble()==0.&&
                        statusStrip->property("radius").toDouble()>0.;
                };
                if(!centeredStatus()||
                   !QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
                settle();
                if(!centeredStatus()||
                   !QMetaObject::invokeMethod(window,"changeDockSide",Qt::DirectConnection))return 8;
                settle();
                if(!centeredStatus()||dockItem->width()>120.||!visible("interactionStatusStrip")||
                   !invoke("fullSettingsToggle","clicked")||dockItem->width()>444.||
                   !visible("inspectorReadiness")||!capture("qt-selection-bounded-inspector")||
                   !invoke("collapseFullSettings","clicked")){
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
                    if(!visible("toolSettingsPanel")&&!invoke("fullSettingsToggle","clicked"))return 8;
                    if(!visible("constructionModeStrip"))return 8;
                    for(int i=0;i<entry.second;++i){
                        const auto name=QString("construction-glyph-%1").arg(i).toUtf8();
                        auto *glyph=findUi(name.constData());
                        // Image.Ready == 1. Check the actual image-provider
                        // output rather than just the existence of a button.
                        if(!glyph||glyph->property("status").toInt()!=1)return 8;
                    }
                    if(!capture(QString("qt-methods-")+entry.first))return 8;
                    if(!invoke("collapseFullSettings","clicked"))return 8;
                }
                for(const auto *tool:{"phenix.ink.eraser","phenix.selection.select","phenix.geometry.line-tool"}){
                    canvas->setTool(tool);settle();
                    if(!visible("toolSettingsPanel")&&!invoke("fullSettingsToggle","clicked"))return 8;
                    const char *key=QString(tool).contains("eraser")?"full-choice-grid-mode":QString(tool).contains("selection")?"full-choice-grid-strategy":"full-choice-grid-snap_property";
                    if(!visible(key)||!capture(QString("qt-mode-icons-")+tool)||!invoke("collapseFullSettings","clicked"))return 8;
                }
            }
        }
        return 0;
    }
    QQmlApplicationEngine engine;
    if(!loadShell(engine))return 1;
    auto *canvas=engine.rootObjects().first()->findChild<CanvasItem *>("canvasSurface");
    if(!canvas){std::fprintf(stderr,"Canvas surface missing\n");return 2;}
    if(!canvas->openDefault()) qWarning("Could not open default notebook");
#ifdef Q_OS_ANDROID
    installAndroidHoverBridge(canvas);
#endif
    return app.exec();
}
