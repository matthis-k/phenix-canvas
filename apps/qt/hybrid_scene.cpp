// The page on the GPU. Committed content becomes tiles and textures that stay
// valid while the camera moves; live content is painted for the exact camera.
// Rust decides what to keep, prepare and repaint (canvas-render/camera.rs).
#include "canvas_item.h"
#include <QSGClipNode>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <cstring>
#include <type_traits>

namespace {
constexpr int side=CANVAS_RASTER_TILE_SIDE,gutter=CANVAS_RASTER_TILE_GUTTER;
// The generic resource cache owns shared texture handles. Scene nodes pin
// visible resources independently of eviction. Both live on the render thread.
using RasterTexture=std::shared_ptr<QSGTexture>;
struct RasterTileNode : QSGSimpleTextureNode {
    explicit RasterTileNode(RasterTexture resource):texture(std::move(resource)){
        setOwnsTexture(false);
        setTexture(texture.get());
    }
private:
    RasterTexture texture;
};
// Presents content painted for the frozen camera at the current one.
struct FrozenNode : QSGTransformNode {
    explicit FrozenNode(QSGNode *content){appendChildNode(content);}
    template<class T> T *content(){return static_cast<T*>(firstChild());}
    void place(const QTransform &drift){
        const QMatrix4x4 next(drift);
        if(matrix()!=next)setMatrix(next);
    }
};
// The last pixels of a tile and what they show, so that a small edit
// repaints only its own area.
struct TileBase { QImage image; std::vector<CanvasTileMember> members; };

CanvasRenderAffine nativeTransform(const QTransform &t){return {t.m11(),t.m12(),t.m21(),t.m22(),t.dx(),t.dy()};}
QTransform qtTransform(const CanvasRenderAffine &a){return {a.xx,a.xy,a.yx,a.yy,a.tx,a.ty};}
QRectF qtRect(const CanvasDamageRect &r){return {QPointF(r.left,r.top),QPointF(r.right,r.bottom)};}
bool finite(const QRectF &r){return std::isfinite(r.left())&&std::isfinite(r.top())&&std::isfinite(r.right())&&std::isfinite(r.bottom());}
// Cache identities are the exact bytes of what determines the pixels.
template<class T> void identify(QByteArray &out,const T *values,size_t count){
    static_assert(std::is_trivially_copyable_v<T>);
    out.append(reinterpret_cast<const char*>(values),qsizetype(count*sizeof(T)));
}
QByteArray identity(std::initializer_list<double> values){QByteArray out;identify(out,values.begin(),values.size());return out;}
std::string_view scopeOf(const QByteArray &bytes){return {bytes.constData(),size_t(bytes.size())};}
quint64 combine(quint64 seed,quint64 value){
    value+=seed+0x9e3779b97f4a7c15ull;
    value=(value^(value>>30))*0xbf58476d1ce4e5b9ull;value=(value^(value>>27))*0x94d049bb133111ebull;
    return value^(value>>31);
}
// Inclusive elapsed time; stages nest, so they do not add up.
struct StageTimer {
    std::atomic<quint64> *counter;
    QElapsedTimer clock;
    StageTimer(bool enabled,std::atomic<quint64> &c):counter(enabled?&c:nullptr){if(counter)clock.start();}
    ~StageTimer(){if(counter)counter->fetch_add(quint64(clock.nsecsElapsed()),std::memory_order_relaxed);}
};
}

struct CanvasItem::HybridRoot : QSGClipNode {
    // Keeps several screens, so returning to a place needs no painting.
    explicit HybridRoot(double screenBytes):tiles(size_t(std::clamp(6.*screenBytes,64.*(1<<20),128.*(1<<20))),side){
        appendChildNode(desk);
        appendChildNode(sheet);
        sheet->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(),4));
        sheet->geometry()->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        sheet->setFlag(QSGNode::OwnsGeometry,true);
    }
    QSGSimpleRectNode *desk=new QSGSimpleRectNode;
    QSGClipNode *sheet=new QSGClipNode;
    quint64 pageEpoch=0;
    QHash<QByteArray,QSGNode*> nodes;
    // One demand pool for both native and raster tiles, charged by estimated
    // RGBA storage. Visible pinned resources can exceed it.
    canvas_tiles::Cache<SceneTileResource> tiles;
    canvas_tiles::Cache<TileBase> bases{32u*1024u*1024u,side};
    CoveragePlanCache coveragePlans;
    CoverageUnionCache coverageUnions;
    std::unique_ptr<CanvasCamera,decltype(&canvas_camera_free)> camera{canvas_camera_new(),canvas_camera_free};
    QRectF sheetRect;
    canvas_paper::Style paper;
    // What a pure camera movement has to update.
    std::vector<FrozenNode*> placed;
    std::vector<std::function<void(const QTransform&)>> followers;
};

// Builds the scene for one frame. Nodes that are still right are kept in
// place: detaching them would dirty Qt's batching on every pen update.
class CanvasItem::HybridFrame {
public:
    HybridFrame(CanvasItem &canvas,HybridRoot &scene):item(canvas),root(scene),sheet(scene.sheet),
        dpr(canvas.window()->devicePixelRatio()),device(QTransform::fromScale(dpr,dpr)),
        screen(canvas.boundingRect()),viewport(0,0,qCeil(canvas.width()*dpr),qCeil(canvas.height()*dpr)),
        moving(canvas.m_rasterInteractive&&!canvas.m_drawing){
        const auto preview=item.m_preview.value("view").toObject();
        view=viewTransform(preview.isEmpty()?item.m_view:preview);
    }
    void update(){
        placeSheet();
        const auto paper=item.effectivePaper();
        const bool cached=item.m_hybridTiles&&item.m_cull&&item.m_contactCull&&!item.m_measureContactCull;
        camera=canvas_camera_frame(root.camera.get(),{nativeTransform(view),screen.width(),screen.height(),dpr,moving,
            !cached||item.m_sceneTouched||*item.m_preloadPending||root.sheetRect!=item.m_sheet||!(root.paper==paper),cached});
        frozen=qtTransform(camera.frozen);drift=qtTransform(camera.drift);
        if(camera.reuse){
            for(auto *node:root.placed)node->place(drift);
            for(const auto &follow:root.followers)follow(view);
            ++item.m_hybridCameraFrames;
            return;
        }
        wide=qtRect(camera.prepare).toRect();
        wideArea=QRectF(QPointF(wide.topLeft())/dpr,QSizeF(wide.size())/dpr);
        root.placed.clear();root.followers.clear();
        previous=std::exchange(root.nodes,{});
        paperNodes(paper);
        committed();
        overlays();
        for(auto *node:std::as_const(previous)){sheet->removeChildNode(node);delete node;}
        canvas_camera_painted(root.camera.get(),!dynamic);
        root.sheetRect=item.m_sheet;root.paper=paper;
        *item.m_preloadPending=missing;item.m_sceneTouched=false;
        // Graphite reports missing neighbors only once it has rendered.
        if(cached&&!moving&&!item.m_drawing)QMetaObject::invokeMethod(&item,[item=&item]{item->m_preloadIdle.start();},Qt::QueuedConnection);
    }
private:
    using Paint=std::function<void(QPainter*)>;
    // Bounds in the frozen camera's pixels. The identity names the exact
    // content; zero means that it may differ in the next frame.
    struct Entry{Paint paint;QRectF bounds;quint64 identity;};
    struct Coverage{const PreparedGroup *group;QTransform transform;quint64 identity;};
    struct Contact{QByteArray key;quint64 id;const PreparedGroup *group;QTransform transform;};

    CanvasItem &item;
    HybridRoot &root;
    QSGClipNode *sheet;
    double dpr;
    QTransform device;
    QRectF screen;
    QRect viewport;
    bool moving;
    QTransform view,frozen,drift;
    CanvasCameraFrame camera{};
    QRect wide;
    QRectF wideArea;
    QHash<QByteArray,QSGNode*> previous;
    QSGNode *last=nullptr;
    // Content for the current camera alone needs a full pass per frame.
    bool dynamic=false,missing=false;
    QElapsedTimer preloadClock;
    size_t preloads=0;
    std::vector<Entry> run;
    QRectF liveBounds;
    bool unbounded=false;
    int runIndex=0;
    std::vector<Coverage> coverage;
    std::vector<Contact> contacts;
    int contactIndex=0;
    // Bounded for the whole committed scene, not per stroke. Live drawing
    // reserves its own two targets.
    size_t contactBudget=32u*1024u*1024u;

    template<class Create> QSGNode *retain(const QByteArray &key,Create create){
        QSGNode *node=previous.take(key);
        if(!node)node=create();
        if(!node)return node;
        auto *expected=last?last->nextSibling():sheet->firstChild();
        if(node!=expected){
            if(node->parent()==sheet)sheet->removeChildNode(node);
            if(expected)sheet->insertChildNodeBefore(node,expected);
            else sheet->appendChildNode(node);
        }
        last=node;
        root.nodes.insert(key,node);
        return node;
    }
    // Optional work has its own small budget. It must not depend on how
    // long the visible content took, or busy pages would never prepare.
    bool preload(){
        if(!preloadClock.isValid())preloadClock.start();
        if(item.m_drawing||!canvas_render_preload_allowed(uint64_t(preloadClock.nsecsElapsed()),preloads,!moving)){missing=true;return false;}
        ++preloads;++item.m_hybridPreloaded;return true;
    }
    void place(FrozenNode *node){node->place(drift);root.placed.push_back(node);}

    void placeSheet(){
        root.setIsRectangular(true);root.setClipRect(screen);
        root.desk->setRect(item.m_sheet.isEmpty()?QRectF():screen);
        root.desk->setColor(item.pageDeskColor());
        sheet->setIsRectangular(item.m_sheet.isEmpty());
        sheet->setClipRect(screen);
        if(item.m_sheet.isEmpty())return;
        auto *vertices=sheet->geometry()->vertexDataAsPoint2D();
        for(const auto &corner:{item.m_sheet.topLeft(),item.m_sheet.bottomLeft(),item.m_sheet.topRight(),item.m_sheet.bottomRight()}){
            const auto at=view.map(corner);
            (vertices++)->set(float(at.x()),float(at.y()));
        }
        sheet->markDirty(QSGNode::DirtyGeometry);
    }
    void paperNodes(const canvas_paper::Style &style){
        auto *paper=static_cast<QSGSimpleRectNode*>(retain("paper",[]{return new QSGSimpleRectNode;}));
        paper->setRect(screen);paper->setColor(style.color);
        if(style.pattern==canvas_paper::Pattern::Plain)return;
        auto *marks=static_cast<canvas_paper::SceneMarks*>(retain("paper-marks",[]{return new canvas_paper::SceneMarks;}));
        const auto follow=[marks,style,area=screen](const QTransform &v){marks->sync(style,v,area);};
        follow(view);root.followers.push_back(follow);
    }

    // Queue ordinary painting. Runs of finished content keep the frozen
    // camera, everything else is painted for the exact one.
    void add(Paint paint,const PreparedGroup &g,const QTransform &transform,quint64 identity){
        add(std::move(paint),g.hasBounds?deviceBounds(g,transform):QRectF(),identity,g.hasBounds?exactBounds(g,transform):QRectF());
    }
    void add(Paint paint,const QRectF &bounds,quint64 identity,const QRectF &exact){
        if(bounds.isNull()||!finite(bounds)||!finite(exact))unbounded=true;
        else liveBounds=liveBounds.united(exact.intersected(QRectF(viewport)));
        run.push_back({std::move(paint),bounds,identity});
    }
    QRectF deviceBounds(const PreparedGroup &g,const QTransform &t)const{return (t*frozen*device).mapRect(g.bounds).adjusted(-4,-4,4,4);}
    QRectF exactBounds(const PreparedGroup &g,const QTransform &t)const{return (t*view*device).mapRect(g.bounds).adjusted(-4,-4,4,4);}

    void flush(){
        if(run.empty())return;
        StageTimer stage(item.m_measureFrameStages,item.m_sceneRasterFlushNs);
        if(item.m_measureFrameStages)item.m_sceneRasterEntries.fetch_add(quint64(run.size()),std::memory_order_relaxed);
        const auto index=runIndex++;
        const bool stable=std::all_of(run.begin(),run.end(),[](const Entry &e){return e.identity!=0;});
        dynamic=dynamic||!stable;
        QRectF bounds=liveBounds;
        if(stable){
            bounds={};
            for(const auto &entry:run)bounds=bounds.united(entry.bounds.intersected(QRectF(wide)));
        }
        const QRect area=stable?wide:viewport;
        const QRect extent=unbounded?area:bounds.toAlignedRect().intersected(area);
        const bool large=qint64(extent.width())*extent.height()>=side*side||run.size()>=8;
        if(!extent.isEmpty()&&!(stable&&item.m_hybridTiles&&!unbounded&&large&&tiles(extent)))whole(extent,stable,index);
        run.clear();liveBounds={};unbounded=false;
    }
    // One image for the complete run.
    void whole(const QRect &extent,bool stable,int index){
        const QRectF at(QPointF(extent.topLeft())/dpr,QSizeF(extent.size())/dpr);
        const auto &camera=stable?frozen:view;
        QByteArray key="live:"+QByteArray::number(index)+":"+QByteArray::number(item.m_hybridFrame);
        if(stable){
            key="run:"+identity({dpr,camera.m11(),camera.m12(),camera.m21(),camera.m22(),camera.dx(),camera.dy(),
                double(extent.x()),double(extent.y()),double(extent.width()),double(extent.height())});
            for(const auto &entry:run)identify(key,&entry.identity,1);
            if(!previous.contains(key)&&!drift.mapRect(at).intersects(screen)&&!preload())return;
        }
        auto *node=static_cast<FrozenNode*>(retain(key,[&]()->QSGNode*{
            QElapsedTimer clock;clock.start();
            const auto image=raster(extent.size(),camera*QTransform::fromTranslate(-at.x(),-at.y()),[&](QPainter &painter){
                for(auto &entry:run)entry.paint(&painter);
            });
            if(image.isNull())return nullptr;
            ++item.m_hybridFullRasterBuilds;
            item.m_hybridFullRasterPaintNs.fetch_add(quint64(clock.nsecsElapsed()),std::memory_order_relaxed);
            RasterTexture texture(item.window()->createTextureFromImage(image));
            if(!texture)return nullptr;
            auto *content=new RasterTileNode(std::move(texture));
            content->setRect(at);
            return new FrozenNode(content);
        }));
        if(!node)return;
        node->content<RasterTileNode>()->setFiltering(!stable||drift.isIdentity()?QSGTexture::Nearest:QSGTexture::Linear);
        if(stable)place(node);
    }
    template<class Draw> QImage raster(const QSize &size,const QTransform &transform,Draw draw)const{
        QImage image(size,QImage::Format_ARGB32_Premultiplied);
        if(image.isNull())return image;
        image.setDevicePixelRatio(dpr);image.fill(Qt::transparent);
        {
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setWorldTransform(transform,true);
            draw(painter);
        }
        return image;
    }

    // Finished content as tiles on the physical pixel lattice. A fractional
    // position is part of a tile's identity, a whole-pixel pan is not.
    // Returns false when the run needs one complete image instead.
    bool tiles(const QRect &extent){
        const auto x=canvas_render_phase(frozen.dx()*dpr),y=canvas_render_phase(frozen.dy()*dpr);
        const auto lattice=identity({dpr,x.phase,y.phase,frozen.m11(),frozen.m12(),frozen.m21(),frozen.m22()});
        std::vector<CanvasDamageRect> objects;objects.reserve(run.size());
        for(const auto &entry:run)objects.push_back(nativeRect(entry.bounds));
        std::unique_ptr<CanvasRasterPlan,decltype(&canvas_raster_plan_free)> plan(nullptr,canvas_raster_plan_free);
        {
            StageTimer stage(item.m_measureFrameStages,item.m_scenePlanNs);
            plan.reset(canvas_raster_plan(nativeRect(QRectF(extent)),x.grid,y.grid,objects.data(),objects.size()));
        }
        if(!plan)return false;
        const auto work=canvas_raster_plan_view(plan.get());
        const auto memberOf=[&](const CanvasRasterWork &w,size_t n)->Entry&{return run[work.members[w.member_start+n]];};
        struct Tile{canvas_tiles::Key key;QByteArray scope,node,first,last;bool known;QImage image;RasterTexture texture;};
        std::vector<Tile> tiles;tiles.reserve(work.count);
        for(size_t i=0;i<work.count;++i){
            const auto &w=work.work[i];
            Tile tile{{w.tile.key_x,w.tile.key_y},lattice,{},lattice,lattice,false,{},{}};
            for(size_t n=0;n<w.member_count;++n)identify(tile.scope,&memberOf(w,n).identity,1);
            // An edit rarely removes both ends of a tile's content, so
            // either one finds its last pixels again.
            identify(tile.first,&memberOf(w,0).identity,1);
            identify(tile.last,&memberOf(w,w.member_count-1).identity,1);
            tile.node="tile:"+tile.scope;identify(tile.node,&w.tile.key_x,1);identify(tile.node,&w.tile.key_y,1);
            tile.known=previous.contains(tile.node);
            tiles.push_back(std::move(tile));
        }
        const auto transformAt=[&](const CanvasRasterTile &tile,QPoint origin){
            return QTransform(frozen.m11(),frozen.m12(),frozen.m21(),frozen.m22(),
                (gutter-double(tile.key_x)*side+x.phase-origin.x())/dpr,(gutter-double(tile.key_y)*side+y.phase-origin.y())/dpr);
        };
        const auto membersOf=[&](const CanvasRasterWork &w){
            std::vector<CanvasTileMember> result;result.reserve(w.member_count);
            for(size_t n=0;n<w.member_count;++n){
                const auto &entry=memberOf(w,n);
                result.push_back({nativeRect(entry.bounds.translated(-x.grid,-y.grid)),entry.identity});
            }
            return result;
        };
        // Repaint only what differs from the tile's last pixels.
        const auto patch=[&](size_t i){
            const auto &w=work.work[i];
            const auto *base=root.bases.get(tiles[i].key,scopeOf(tiles[i].first));
            if(!base)base=root.bases.get(tiles[i].key,scopeOf(tiles[i].last));
            if(!base)return QImage{};
            const auto members=membersOf(w);
            CanvasTilePatch area{};
            if(!canvas_render_patch(base->members.data(),base->members.size(),members.data(),members.size(),w.tile.key_x,w.tile.key_y,&area))return QImage{};
            QImage image=base->image;
            if(area.width==0)return image;
            const QRectF reach(area.x+double(w.tile.key_x)*side-gutter,area.y+double(w.tile.key_y)*side-gutter,area.width,area.height);
            const auto part=raster({area.width,area.height},transformAt(w.tile,{area.x,area.y}),[&](QPainter &painter){
                for(size_t n=0;n<w.member_count;++n)if(qtRect(members[n].bounds).intersects(reach))memberOf(w,n).paint(&painter);
            });
            if(part.isNull())return QImage{};
            for(int row=0;row<area.height;++row)
                std::memcpy(image.scanLine(area.y+row)+qsizetype(area.x)*4,part.constScanLine(row),size_t(area.width)*4);
            return image;
        };
        const auto strip=[&](const CanvasRasterTile &tile,size_t count,const size_t *members,size_t memberCount){
            return raster({int(count)*side+2*gutter,side+2*gutter},transformAt(tile,{}),[&](QPainter &painter){
                for(size_t n=0;n<memberCount;++n)run[members[n]].paint(&painter);
            });
        };
        const auto acquire=[&](size_t i){
            auto &tile=tiles[i];const auto &w=work.work[i];
            bool hit=false;
            const auto resource=root.tiles.acquire(tile.key,scopeOf(tile.scope),[&]()->std::optional<std::pair<SceneTileResource,size_t>>{
                const auto image=tile.image.isNull()?strip(w.tile,1,work.members+w.member_start,w.member_count):tile.image;
                if(image.isNull())return std::nullopt;
                ++item.m_hybridTileRasters;
                // Both entries share one image.
                const TileBase base{image,membersOf(w)};
                const auto bytes=size_t(image.sizeInBytes());
                for(const auto &end:{tile.first,tile.last})root.bases.put(tile.key,base,bytes/2,scopeOf(end));
                RasterTexture texture(item.window()->createTextureFromImage(image));
                if(!texture)return std::nullopt;
                ++item.m_hybridTextureUploads;
                return std::make_pair(SceneTileResource{std::move(texture)},bytes);
            },&hit);
            tile.image={};
            if(hit){++item.m_hybridTileHits;++item.m_hybridTextureReuses;}
            const auto *texture=resource?std::get_if<RasterTexture>(&*resource):nullptr;
            if(texture)tile.texture=*texture;
            return bool(tile.texture);
        };
        // Visible tiles first, then the neighbors in the direction of travel.
        std::vector<size_t> order(work.count);
        const auto shown=canvas_raster_plan_priority(plan.get(),nativeRect(device.mapRect(qtRect(camera.shown))),camera.ahead_x*dpr,camera.ahead_y*dpr,order.data(),order.size());
        std::vector<uint8_t> cold(work.count);
        for(size_t n=0;n<shown;++n){
            auto &tile=tiles[order[n]];
            if(tile.known||root.tiles.contains(tile.key,scopeOf(tile.scope)))continue;
            tile.image=patch(order[n]);cold[order[n]]=tile.image.isNull();
        }
        // Neighboring cold tiles share one painted strip.
        std::unique_ptr<CanvasRasterBatches,decltype(&canvas_raster_batches_free)> batches(
            canvas_raster_batches(plan.get(),cold.data(),cold.size()),canvas_raster_batches_free);
        const auto batch=canvas_raster_batches_view(batches.get());
        // Everything visible must exist before any node is published: a
        // failure falls back to one image, never to holes.
        size_t next=0;
        for(size_t n=0;n<shown;++n){
            const auto i=order[n];
            if(next<batch.count&&batch.work[next].first==i){
                const auto &b=batch.work[next++];
                const auto image=strip(work.work[i].tile,b.count,batch.members+b.member_start,b.member_count);
                for(size_t k=0;!image.isNull()&&k<b.count;++k)
                    tiles[i+k].image=b.count==1?image:image.copy(int(k)*side,0,side+2*gutter,side+2*gutter);
            }
            if(!tiles[i].known&&!acquire(i))return false;
        }
        for(size_t n=shown;n<order.size();++n){
            auto &tile=tiles[order[n]];
            if(tile.known)continue;
            if(!root.tiles.contains(tile.key,scopeOf(tile.scope))){
                if(!preload())continue;
                tile.image=patch(order[n]);
            }
            acquire(order[n]);
        }
        for(size_t i=0;i<work.count;++i){
            auto &tile=tiles[i];
            if(tile.known)++item.m_hybridTileHits;
            else if(!tile.texture)continue;
            auto *node=static_cast<FrozenNode*>(retain(tile.node,[&]()->QSGNode*{
                auto *content=new RasterTileNode(tile.texture);
                content->setSourceRect(QRectF(gutter,gutter,side,side));
                content->setFiltering(QSGTexture::Linear);
                return new FrozenNode(content);
            }));
            const auto &at=work.work[i].tile;
            node->content<RasterTileNode>()->setRect(QRectF(at.screen_x/dpr,at.screen_y/dpr,side/dpr,side/dpr));
            place(node);
        }
        return true;
    }

    // Highlights of one layer blend as one area, after all of the layer's
    // ordinary content. Ones that do not touch are painted separately, so an
    // edit leaves the others alone.
    void flushCoverage(){
        StageTimer stage(item.m_measureFrameStages,item.m_sceneCoverageFlushNs);
        if(coverage.empty())return;
        const auto all=std::exchange(coverage,{});
        std::vector<CanvasDamageRect> bounds;bounds.reserve(all.size());
        for(const auto &entry:all)bounds.push_back(nativeRect(entry.group->hasBounds?deviceBounds(*entry.group,entry.transform):QRectF(qQNaN(),0.,0.,0.)));
        auto groups=touchingGroups(bounds);
        // Finished content must not be repainted with a live stroke.
        const auto live=std::stable_partition(groups.begin(),groups.end(),[&](const auto &members){
            return std::all_of(members.begin(),members.end(),[&](size_t i){return all[i].identity!=0;});
        });
        for(auto group=groups.begin();group!=groups.end();++group){
            const bool settled=group<live;
            std::vector<Coverage> members;quint64 id=combine(1,group->size());
            QRectF area,exact;
            for(auto i:*group){
                const auto &entry=all[i];
                members.push_back(entry);id=combine(id,entry.identity);
                area=area.united(qtRect(bounds[i]));exact=exact.united(exactBounds(*entry.group,entry.transform));
                if(!entry.group->hasBounds)unbounded=true;
            }
            if(!settled)flush();
            add(blend(std::move(members)),area,settled?id:0,exact);
            if(!settled)flush();
        }
    }
    // Several tiles may ask for the same blend. Compile it once per scale and
    // rotation, for everything that this frame can show.
    Paint blend(std::vector<Coverage> members){
        const auto pixels=frozen*device;
        const bool cull=item.m_cull&&item.m_hybridTiles&&pixels.isAffine();
        constexpr double margin=side+2.*gutter+8.;
        const auto reach=QRectF(wide).adjusted(-margin,-margin,margin,margin);
        return [item=&item,root=&root,members=std::move(members),compiled=std::optional<QTransform>{},fills=CoverageFills{},
                rest=std::vector<std::pair<const PreparedPrimitive*,QTransform>>{},cull,pixels,reach](QPainter *p) mutable {
            const auto target=coverageDevice(p->deviceTransform());
            if(compiled&&*compiled==target)++item->m_hybridCoverageReuses;
            else{
                compiled=target;fills.clear();rest.clear();
                std::vector<CoverageColor> colors;
                for(const auto &[g,t,identity]:members)for(size_t i=0;i<g->coverageCount&&i<g->primitives.size();++i){
                    const auto member=identity?QString::number(identity)+"/"+QString::number(qulonglong(i)):QString{};
                    if(!collectCoverage(g->primitives[i],t,colors,member))rest.emplace_back(&g->primitives[i],t);
                }
                const auto partitions=coveragePartitions(colors,target);
                for(size_t i=0;i<colors.size();++i)for(const auto &component:partitions[i]){
                    if(cull&&!coverageComponentVisible(colors[i],component,pixels,reach))continue;
                    const auto key=coverageComponentKey(colors[i],component);
                    CoveragePlan plan;
                    if(const auto *known=root->coveragePlans.get(key)){plan=*known;++item->m_hybridCoverageReuses;}
                    else{
                        plan=std::make_shared<const CoverageFills>(prepareCoverageComponent(colors[i],component,&root->coverageUnions));
                        root->coveragePlans.put(key,plan);++item->m_hybridCoverageCompiles;
                    }
                    fills.insert(fills.end(),plan->begin(),plan->end());
                }
            }
            for(const auto &[primitive,t]:rest){
                p->save();p->setWorldTransform(t,true);item->paintPrepared(p,*primitive);p->restore();
            }
            paintCoverageFills(p,fills);
        };
    }

    // Graphite. Long runs become tiles, short ones do not pay for that.
    void flushContacts(){
        StageTimer stage(item.m_measureFrameStages,item.m_sceneContactFlushNs);
        if(contacts.empty())return;
        const auto pending=std::exchange(contacts,{});
        const auto scope="contact-run:"+pending.front().group->layer.toUtf8()+":"+QByteArray::number(contactIndex++);
        if(pending.size()<3){
            for(const auto &entry:pending)mesh(entry.key,*entry.group,entry.transform,false);
            return;
        }
        flush();
        std::vector<ContactRunNode::Member> members;members.reserve(pending.size());
        for(const auto &entry:pending)
            members.push_back({{entry.id,entry.group->generation},entry.group->contact,entry.group->committedContactBounds});
        auto *node=static_cast<FrozenNode*>(retain(scope,[&]{
            return new FrozenNode(new ContactRunNode(item.window(),&root.tiles,item.m_contactRunCounters,item.m_preloadPending));
        }));
        node->content<ContactRunNode>()->sync(std::move(members),scope,pending.front().transform,frozen,qtRect(camera.shown),wideArea,
            {camera.ahead_x,camera.ahead_y},dpr,item.m_drawing,!moving);
        place(node);
    }
    void mesh(const QByteArray &key,const PreparedGroup &g,const QTransform &transform,bool live){
        flush();
        const auto screenBounds=[&](const QRectF &bounds){return (transform*view).mapRect(bounds).adjusted(-4.,-4.,4.,4.);};
        // Skip what cannot be seen, but keep the boundary flushed above. The
        // exhaustive reference and the culling measurement stay complete.
        if(!live&&item.m_hybridTiles&&item.m_contactCull&&!item.m_measureContactCull&&g.hasBounds){
            const auto b=screenBounds(g.bounds.united(g.committedContactBounds));
            if(finite(b)&&!b.intersects(drift.mapRect(wideArea)))return;
        }
        const auto bytes=viewport.isEmpty()?0:canvas_contact_accumulation_bytes(uint32_t(viewport.width()),uint32_t(viewport.height()),8,contactBudget);
        const bool admit=!live&&bytes>0&&g.contact->meshes.size()>=4&&(!g.hasBounds||screenBounds(g.bounds).intersects(screen));
        // The camera moves graphite by drawing it again, not by its pixels.
        const auto follow=[&](auto sync){root.followers.push_back(std::move(sync));};
        if(live||admit){
            if(admit)contactBudget-=bytes;
            auto *node=static_cast<AccumulatedContactNode*>(retain("accumulated:"+key,[&]{
                return new AccumulatedContactNode(item.window(),live?item.m_contactAccumulationCheckpoint:nullptr,item.m_contactAccumulationCulled,item.m_contactTargetAllocations);
            }));
            node->sync(g.contact,transform*view,screen,dpr,item.m_contactCull,live&&item.m_contactReferenceReplay);
            if(item.m_measureContactCull)item.m_contactVisibleChunks.fetch_add(node->visibleChunks());
            if(live)dynamic=true;
            else follow([node,contact=g.contact,transform,area=screen,dpr=dpr](const QTransform &v){node->sync(contact,transform*v,area,dpr,true);});
            return;
        }
        auto *node=static_cast<TexturedContactNode*>(retain("contact:"+key,[]{return new TexturedContactNode;}));
        node->sync(g.contact,transform*view,screen,item.m_contactCull);
        if(item.m_measureContactCull)item.m_contactVisibleChunks.fetch_add(node->visibleChunks());
        follow([node,contact=g.contact,transform,area=screen](const QTransform &v){node->sync(contact,transform*v,area,true);});
    }

    // One object in paint order. Without an identity it may change next frame.
    void draw(const QByteArray &key,quint64 object,const PreparedGroup &g,const QTransform &transform,quint64 identity){
        if(g.contact){
            if(identity&&object&&g.hasBounds){
                if(!contacts.empty()&&(contacts.back().group->layer!=g.layer||contacts.back().transform!=transform))flushContacts();
                contacts.push_back({key,object,&g,transform});
            }else{flushContacts();mesh(key,g,transform,false);}
            return;
        }
        flushContacts();
        if(g.coverageCount)coverage.push_back({&g,transform,identity});
        if(g.primitives.size()>g.coverageCount)add(rest(g,transform,g.coverageCount),g,transform,identity);
    }
    Paint rest(const PreparedGroup &g,const QTransform &transform,size_t first)const{
        return [item=&item,g=&g,transform,first](QPainter *p){
            p->save();p->setWorldTransform(transform,true);
            for(size_t i=first;i<g->primitives.size();++i)item->paintPrepared(p,g->primitives[i]);
            p->restore();
        };
    }
    void committed(){
        ++item.m_hybridFrame;
        QSet<QString> hidden,finished;
        for(const auto &id:item.m_preview.value("hidden_objects").toArray())hidden.insert(key(id));
        const auto transforms=item.m_preview.value("object_transforms").toObject();
        // New ink belongs at the end of its layer, before that layer's
        // highlights and before every higher layer.
        const auto finish=[&](const QString &layer){
            if(finished.contains(layer))return;
            finished.insert(layer);
            flushContacts();
            for(size_t i=0;i<item.m_preparedPreview.size();++i){
                const auto &g=item.m_preparedPreview[i];
                if(!g.replacement.isEmpty()||g.layer!=layer)continue;
                if(g.contact)mesh("preview:"+layer.toUtf8()+":"+QByteArray::number(qulonglong(i)),g,g.transform,true);
                else if(g.coverageCount)coverage.push_back({&g,g.transform,0});
            }
            flushCoverage();
        };
        quint64 visited=0;
        const auto object=[&](const QString &k,const PreparedGroup &g){
            ++visited;
            if(hidden.contains(k)){
                int fragment=0;
                for(const auto &replacement:item.m_preparedPreview)if(replacement.replacement==k)
                    draw("replacement:"+k.toUtf8()+":"+QByteArray::number(fragment++),0,replacement,replacement.transform,++item.m_hybridGroupGeneration);
                return;
            }
            const auto moved=transforms.value(k).toArray();
            draw(k.toUtf8(),k.toULongLong(),g,moved.isEmpty()?g.transform:canvas_detail::decodeTransform(moved),moved.isEmpty()?g.generation:0);
        };
        {
            StageTimer stage(item.m_measureFrameStages,item.m_sceneTraversalNs);
            // Everything that this frame can show or prepare. The direct
            // comparison visits all content.
            constexpr double margin=side+2.*gutter+8.;
            item.walkScene(item.sceneCandidates(frozen*device,QRectF(wide),margin,item.m_hybridTiles,item.previewSceneSlots(hidden,transforms)),object,finish);
            flushContacts();
        }
        if(item.m_measureFrameStages)item.m_sceneVisited.fetch_add(visited,std::memory_order_relaxed);
        for(const auto &g:item.m_preparedPreview)if(g.replacement.isEmpty()&&(g.contact||g.coverageCount))finish(g.layer);
        flush();
    }
    void overlays(){
        const auto complete=[&](const PreparedGroup &g){
            if(!g.primitives.empty())add([item=&item,g=&g](QPainter *p){item->drawPreparedGroup(p,*g);},g,g.transform,0);
        };
        if(!item.m_preview.value("replace_overlay").toBool())for(const auto &g:item.m_preparedOverlay)complete(g);
        const bool blended=item.coveragePreview();
        for(const auto &g:item.m_preparedPreview){
            if(!g.replacement.isEmpty()||g.contact)continue; // drawn within its layer
            const size_t first=blended?g.coverageCount:0;
            if(g.primitives.size()>first)add(rest(g,g.transform,first),g,g.transform,0);
        }
        std::vector<PreparedGroup> hover;
        if(!item.m_drawing)for(const auto &value:item.m_hover.value("groups").toArray())hover.push_back(prepareGroup(value.toObject()));
        for(const auto &g:hover)complete(g);
        flush();
    }
};

QSGNode *CanvasItem::updateHybridScene(QSGNode *old){
    auto *root=static_cast<HybridRoot*>(old);
    if(!root||root->pageEpoch!=m_pageEpoch){
        delete root;
        const double ratio=window()?window()->devicePixelRatio():0.;
        root=new HybridRoot(std::max(0.,width()*height()*ratio*ratio*4.));
        root->pageEpoch=m_pageEpoch;
    }
    if(window()&&width()>0.&&height()>0.)HybridFrame(*this,*root).update();
    return root;
}
