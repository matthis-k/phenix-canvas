// Pixels of the GPU against exact references.
#include "verification.h"
#include "../contact_accumulation.h"
#ifndef Q_OS_ANDROID
#include <rhi/qrhi_platform.h>
#include <QOffscreenSurface>

// Exercise the same native fragment shader in two persistent render
// passes and compare against one uninterrupted pass. Readback is only
// for verification, never part of the production accumulation target.
bool accumulationProbe(){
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
void diagnostics(QtMsgType type,const QMessageLogContext &,const QString &message) {
    std::fprintf(stderr,"Qt[%d]: %s\n",int(type),qPrintable(message));
    std::fflush(stderr);
}
// Compare actual native scene images. Ignore untouched background when
// reporting mean error: otherwise a large blank canvas can mask material
// differences. Use each backend's own blank as its optical baseline.
bool compareContactScenes(const QString &dir){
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


// The pencil on the GPU: grain, overlap and tilt, compared with exact samples.
int Verification::graphiteProbe() {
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
