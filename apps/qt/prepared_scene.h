#pragma once
// Document content as Qt can paint it, without any state of the editor. The
// screen, page export, previews and the GPU tiles share these functions.
#include "canvas_app.h"
#include "coverage_fills.h"
#include "media_cache.h"
#include "path_paint.h"
#include "ribbon_raster.h"
#include "textured_mesh_item.h"
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <atomic>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

namespace canvas_detail {
inline QColor color(const QJsonArray &rgb, double alpha = 1.0) {
    QColor c(rgb.at(0).toInt(), rgb.at(1).toInt(), rgb.at(2).toInt());
    c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    return c;
}
inline QTransform decodeTransform(const QJsonArray &a) {
    if (a.size() != 6) return {};
    return {a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble(),
        a.at(3).toDouble(), a.at(4).toDouble(), a.at(5).toDouble()};
}
inline QString key(const QJsonValue &id) { return QString::number(id.toInteger()); }
inline QPointF point(const QJsonArray &a, qsizetype index) { return {a.at(index).toDouble(), a.at(index+1).toDouble()}; }
// Copy device pixels, whatever transform the caller draws with.
inline bool blitDevice(QPainter *p,const QImage &image,QPoint at){
    p->save();p->resetTransform();
    bool invertible=false;
    const auto inverse=p->deviceTransform().inverted(&invertible);
    if(!invertible){p->restore();return false;}
    p->setWorldTransform(inverse);
    p->setRenderHint(QPainter::SmoothPixmapTransform,false);
    p->drawImage(at,image);p->restore();return true;
}
struct PreparedPrimitive {
    enum class Kind { Dynamic, Path, Points, Ribbon, PlacementRaster } kind=Kind::Dynamic;
    std::shared_ptr<CanvasRenderGeometry> geometry;
    QString sequenceField;
    bool live=false;
    // These native caches are lazy presentation artifacts, not scene data.
    mutable QPainterPath path,checkpoint;
    mutable size_t checkpointCount=0;
    mutable bool pathReady=false;
    mutable QPolygonF points;
    mutable size_t pointStart=0;
    mutable bool pointsReady=false;
    QPen pen{Qt::NoPen};
    QBrush brush{Qt::NoBrush};
    QJsonObject paint;
    std::shared_ptr<const canvas_path_paint::Band> paintBand;
    canvas_path_paint::Raster paintRaster;
    QJsonObject dynamic;
    QImage placementRaster;
    QRectF placementRect;
    canvas_ribbon::Geometry ribbon;
    QColor ribbonColor;
};
struct PreparedGroup {
    QTransform transform;
    QRectF bounds;
    bool hasBounds=false;
    QString layer;
    QString replacement;
    quint64 generation=0;
    size_t coverageCount=0;
    std::vector<PreparedPrimitive> primitives;
    std::shared_ptr<const TexturedContactNode::Chunks> contact;
    // Committed contact bounds include the native mesh footprint as
    // well as the provider's semantic bounds. They are local-space,
    // immutable for this prepared group, and independent of the view.
    QRectF committedContactBounds;
};
inline void paintPoints(QPainter *p,const PreparedPrimitive &d,bool cull){
    const auto view=canvas_render_geometry_view(d.geometry.get());
    CanvasPointSpan span{0,view.count/2};
    if(cull&&p->deviceTransform().isAffine()){
        bool invertible=false;
        const auto inverse=p->deviceTransform().inverted(&invertible);
        if(invertible){
            auto extent=QRect(0,0,p->device()->width(),p->device()->height());
            if(extent.isEmpty())return;
            const double pad=d.pen.isCosmetic()?0.:std::max(0.,d.pen.widthF()/2.);
            const auto query=inverse.mapRect(QRectF(extent).adjusted(-2,-2,2,2)).adjusted(-pad,-pad,pad,pad);
            span=canvas_render_visible_points(d.geometry.get(),{query.left(),query.top(),query.right(),query.bottom()});
        }
    }
    if(!span.count)return;
    // Materialize only the visible span and reuse it on repeated paints.
    if(!d.pointsReady||d.pointStart!=span.start||size_t(d.points.size())!=span.count){
        d.points.clear();d.points.reserve(qsizetype(span.count));
        for(size_t i=span.start;i<span.start+span.count;++i)
            d.points.append(QPointF(view.values[i*2],view.values[i*2+1]));
        d.pointStart=span.start;d.pointsReady=true;
    }
    p->drawPoints(d.points);
}
inline const QPainterPath &preparedPath(const PreparedPrimitive &d){
    if(!d.pathReady){
        const auto view=canvas_render_geometry_view(d.geometry.get());
        const size_t length=view.count/7;
        const size_t stable=d.live&&length>32?length-32:0;
        size_t start=0;
        d.path=QPainterPath();d.path.setFillRule(Qt::WindingFill);
        if(d.checkpointCount&&d.checkpointCount<=stable){d.path=d.checkpoint;start=d.checkpointCount;}
        auto append=[&](size_t i){
            const auto *v=view.values+i*7;
            if(v[0]==0.)d.path.moveTo(v[1],v[2]);
            else if(v[0]==1.)d.path.lineTo(v[1],v[2]);
            else if(v[0]==2.)d.path.cubicTo(v[1],v[2],v[3],v[4],v[5],v[6]);
            else if(v[0]==3.)d.path.closeSubpath();
        };
        for(size_t i=start;i<stable;++i)append(i);
        if(stable){d.checkpoint=d.path;d.checkpointCount=stable;}
        for(size_t i=stable;i<length;++i)append(i);
        d.pathReady=true;
    }
    return d.path;
}
inline void paintPath(QPainter *p,const PreparedPrimitive &d){
    const auto &path=preparedPath(d);
    if(d.paintBand&&d.paintBand->valid)canvas_path_paint::drawBand(p,path,*d.paintBand);
    else if(!d.paintRaster.pixels.isNull())canvas_path_paint::draw(p,path,d.paintRaster);
    else p->drawPath(path);
}
inline void prepareStyle(PreparedPrimitive &out,const QJsonObject &d){
    const auto stroke=d.value("stroke").toObject();
    if(!stroke.isEmpty())out.pen=QPen(color(stroke.value("color").toArray(),stroke.value("opacity").toDouble(1)),stroke.value("width").toDouble(),Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
    if(d.value("fill").isArray())out.brush=QBrush(color(d.value("fill").toArray()));
    out.paint=d.value("paint").toObject();
    if(!out.paint.isEmpty())out.brush=canvas_path_paint::brush(out.paint);
}
inline PreparedPrimitive retainGeometry(const QJsonObject &d,const QString &field,const PreparedPrimitive *prior,size_t keep,const double *tail,size_t count,bool live){
    PreparedPrimitive out;
    out.live=live;
    out.sequenceField=field;
    out.kind=field=="points"?PreparedPrimitive::Kind::Points:PreparedPrimitive::Kind::Path;
    prepareStyle(out,d);
    const auto kind=field=="points"?CANVAS_GEOMETRY_POINTS:CANVAS_GEOMETRY_COMMANDS;
    out.geometry=std::shared_ptr<CanvasRenderGeometry>(
        canvas_render_geometry_prepare(kind,prior?prior->geometry.get():nullptr,keep,tail,count),canvas_render_geometry_free);
    if(!out.geometry)return out;
    if(prior&&prior->kind==out.kind){
        if(out.kind==PreparedPrimitive::Kind::Path&&prior->checkpointCount<=keep){
            out.checkpoint=prior->checkpoint;out.checkpointCount=prior->checkpointCount;
            // Exact empty-tail patches can retain the complete native
            // path. Style is prepared separately, so recoloring is safe.
            if(count==0&&keep==canvas_render_geometry_view(prior->geometry.get()).count/7){
                out.path=prior->path;out.pathReady=prior->pathReady;
            }
        }else if(out.kind==PreparedPrimitive::Kind::Points&&prior->pointsReady&&prior->pointStart<=keep&&size_t(prior->points.size())<=keep-prior->pointStart){
            out.points=prior->points;out.pointStart=prior->pointStart;out.pointsReady=true;
        }
    }
    const auto mode=out.paint.value("mode").toString();
    if(mode=="band"){
        if(prior&&prior->paint==out.paint)out.paintBand=prior->paintBand;
        else out.paintBand=std::make_shared<const canvas_path_paint::Band>(canvas_path_paint::prepareBand(out.paint));
    }
    else if(mode=="pins"){
        if(prior&&prior->paint==out.paint&&count==0&&out.pathReady)
            out.paintRaster=prior->paintRaster;
        else out.paintRaster=canvas_path_paint::field(out.paint,preparedPath(out),live);
    }
    return out;
}
inline PreparedPrimitive preparePrimitive(const QJsonObject &d,const PreparedPrimitive *prior=nullptr,const QJsonObject &patch={},bool live=false) {
    PreparedPrimitive out;
    if(d.contains("label")||d.contains("image")){out.dynamic=d;return out;}
    if(d.contains("ribbon")){
        const auto a=d.value("ribbon").toArray();
        const auto keep=patch.value("field").toString()=="ribbon"?patch.value("keep").toInteger(0):0;
        out.ribbon=canvas_ribbon::prepareSequence(size_t(a.size()),[&](size_t i){return a.at(qsizetype(i)).toDouble();},prior?&prior->ribbon:nullptr,keep>=0&&keep%5==0?size_t(keep/5):0,live);
        out.kind=PreparedPrimitive::Kind::Ribbon;
        out.ribbonColor=color(d.value("color").toArray());
        return out;
    }
    // The JSON reference and typed transport share one retained model.
    const bool points=d.contains("points");
    const QString field=points?"points":"commands";
    const auto a=d.value(field).toArray();
    const size_t stride=points?2:7;
    const size_t length=points?size_t(a.size())/2:size_t(a.size());
    const auto prefix=patch.value("field").toString()==field?patch.value("keep").toInteger(0):0;
    size_t keep=prefix>=0?(points?size_t(prefix)/2:size_t(prefix)):0;
    if(!prior||prior->sequenceField!=field||keep>length||keep>canvas_render_geometry_view(prior->geometry.get()).count/stride)keep=0;
    std::vector<double> tail;tail.reserve((length-keep)*stride);
    if(points){
        for(size_t i=keep*2;i<length*2;++i)tail.push_back(a.at(qsizetype(i)).toDouble());
    }else{
        for(size_t i=keep;i<length;++i){
            const auto c=a.at(qsizetype(i)).toArray();
            const auto op=c.at(0).toString();
            const double code=op=="M"?0.:op=="L"?1.:op=="C"?2.:op=="Z"?3.:-1.;
            tail.push_back(code);
            for(qsizetype j=1;j<7;++j)tail.push_back(j<c.size()?c.at(j).toDouble():0.);
        }
    }
    return retainGeometry(d,field,prior,keep,tail.data(),tail.size(),live);
}
inline PreparedGroup decodeGroup(const QJsonObject &wire){
    PreparedGroup group;
    group.transform=decodeTransform(wire.value("transform").toArray());
    group.layer=key(wire.value("layer"));
    group.coverageCount=size_t(std::max<qint64>(0,wire.value("coverage_count").toInteger()));
    const auto b=wire.value("bounds").toArray();
    if(b.size()==4){
        group.hasBounds=true;
        group.bounds=QRectF(QPointF(b[0].toDouble(),b[1].toDouble()),QPointF(b[2].toDouble(),b[3].toDouble()));
    }
    return group;
}
inline PreparedGroup prepareGroup(const QJsonObject &g,const PreparedGroup *prior=nullptr,const QJsonObject &wire={},bool live=false){
    auto group=decodeGroup(g);
    const auto paths=g.value("paths").toArray();
    group.primitives.reserve(paths.size());
    const auto patches=wire.value("paths").toArray();
    for(qsizetype i=0;i<paths.size();++i){
        const auto *old=prior&&size_t(i)<prior->primitives.size()?&prior->primitives[size_t(i)]:nullptr;
        const auto patch=i<patches.size()?patches.at(i).toObject().value("sequence_patch").toObject():QJsonObject{};
        group.primitives.push_back(preparePrimitive(paths.at(i).toObject(),old,patch,live));
    }
    return group;
}
// Resolve a borrowed numeric span and its retained prefix before the
// Rust packet is released. Native rendering never parses per-vertex JSON.
inline bool prepareTypedGroup(const QJsonObject &wire,const PreparedGroup *prior,const double *data,size_t size,PreparedGroup &out,bool live=true){
    out=decodeGroup(wire);
    if(!wire.value("replacement").isUndefined()&&!wire.value("replacement").isNull())out.replacement=key(wire.value("replacement"));
    if(wire.contains("contacts")){
        const auto span=wire.value("contacts").toObject();
        const auto offset=span.value("offset").toInteger(-1),count=span.value("count").toInteger(-1);
        constexpr size_t stride=20,chunk=128;
        if(offset<0||count<0||uint64_t(offset)>size||uint64_t(count)>size-size_t(offset)||size_t(count)%stride||(count&&!data))return false;
        auto chunks=std::make_shared<TexturedContactNode::Chunks>();
        const auto patch=wire.value("contact_patch").toObject();
        size_t keep=0;
        if(!patch.isEmpty()){
            const auto prefix=patch.value("keep").toInteger(-1),base=patch.value("base").toInteger(-1);
            if(!live||!prior||!prior->contact||prefix<0||base<0||prefix>base||size_t(base)!=prior->contact->contacts||size_t(prefix)%chunk)return false;
            keep=size_t(prefix);
            if(keep/chunk>prior->contact->meshes.size())return false;
            chunks->predecessor=prior->contact;
            chunks->retainedPrefix=keep/chunk;
        }
        if(size_t(count)/stride>std::numeric_limits<size_t>::max()-keep)return false;
        chunks->contacts=keep+size_t(count)/stride;
        if(!patch.isEmpty()&&keep==prior->contact->contacts&&count==0){
            // Identical complete geometry: keep the same scene identity.
            out.contact=prior->contact;
        }else{
            chunks->meshes.reserve(chunks->contacts/chunk+(chunks->contacts%chunk!=0));
            if(!patch.isEmpty()){
                chunks->meshes.assign(prior->contact->meshes.begin(),prior->contact->meshes.begin()+keep/chunk);
                chunks->meshBounds.assign(prior->contact->meshBounds.begin(),prior->contact->meshBounds.begin()+keep/chunk);
            }
            for(size_t i=0;i<size_t(count);i+=chunk*stride){
                const auto n=std::min(chunk*stride,size_t(count)-i);
                auto *handle=canvas_contact_chunk(data+size_t(offset)+i,n);
                if(!handle)return false;
                // Own the immutable native allocation directly. Retained
                // previews share it with the render thread; there is no
                // intermediate QVector allocation or vertex/index copy.
                std::shared_ptr<const TexturedContactNode::Mesh> mesh(handle,canvas_contact_chunk_free);
                chunks->meshBounds.push_back(TexturedContactNode::Chunks::bounds(canvas_contact_chunk_view(mesh.get())));
                chunks->meshes.push_back(std::move(mesh));
            }
            out.contact=std::move(chunks);
        }
        // Only committed groups participate in document tile runs.
        // Do not add a prefix scan to the growing live stroke path.
        if(!live){
            out.committedContactBounds=out.bounds;
            for(const auto &b:out.contact->meshBounds)if(b)out.committedContactBounds=out.committedContactBounds.united(*b);
        }
    }
    const auto paths=wire.value("paths").toArray();
    out.primitives.reserve(paths.size());
    for(qsizetype i=0;i<paths.size();++i){
        auto path=paths.at(i).toObject();
        const auto *old=prior&&size_t(i)<prior->primitives.size()?&prior->primitives[size_t(i)]:nullptr;
        if(path.contains("label")||path.contains("image")){out.primitives.push_back(preparePrimitive(path));continue;}
        const auto patch=path.value("sequence_patch").toObject();
        QString field;
        QJsonObject span;
        size_t keep=0;
        if(!patch.isEmpty()){
            field=patch.value("field").toString();
            span=patch.value("tail").toObject();
        }else{
            for(const auto &name:QStringList{"commands","points","ribbon"})if(path.contains(name)){field=name;span=path.value(name).toObject();break;}
        }
        if(field!="commands"&&field!="points"&&field!="ribbon")return false;
        const size_t unit=field=="commands"?7:1;
        const size_t stride=field=="commands"?7:field=="points"?2:5;
        if(!patch.isEmpty()){
            const auto base=patch.value("base_len").toInteger(-1),prefix=patch.value("keep").toInteger(-1);
            if(!live||!old||old->sequenceField!=field||base<0||prefix<0||prefix>base||uint64_t(base)>std::numeric_limits<size_t>::max()/unit)return false;
            const size_t previousLength=field=="ribbon"?old->ribbon.count()*5:canvas_render_geometry_view(old->geometry.get()).count;
            if(size_t(base)*unit!=previousLength)return false;
            keep=size_t(prefix)*unit;
            if(keep%stride)return false;
        }
        const auto offset=span.value("offset").toInteger(-1),count=span.value("count").toInteger(-1);
        if(offset<0||count<0||uint64_t(offset)>size||uint64_t(count)>size-size_t(offset)||size_t(count)%stride||size_t(count)>std::numeric_limits<size_t>::max()-keep)return false;
        if(count&&!data)return false;
        // A committed group has no retained sequence patch. Prepare
        // Qt geometry directly from the Rust-owned span; only a live
        // preview keeps coordinates for reconstructing later patches.
        const auto *tail=count?data+size_t(offset):nullptr;
        if(field=="ribbon"){
            // Rust already retains the canonical sections. Do not
            // reconstruct and keep another complete wire sequence.
            PreparedPrimitive prepared;
            prepared.kind=PreparedPrimitive::Kind::Ribbon;
            prepared.ribbonColor=color(path.value("color").toArray());
            prepared.ribbon=canvas_ribbon::prepareTail(tail,size_t(count),old?&old->ribbon:nullptr,keep/5,live);
            if(!prepared.ribbon.retained)return false;
            if(live)prepared.sequenceField=field;
            out.primitives.push_back(std::move(prepared));
            continue;
        }
        auto prepared=retainGeometry(path,field,old,keep/stride,tail,size_t(count),live);
        if(!prepared.geometry)return false;
        out.primitives.push_back(std::move(prepared));
    }
    return true;
}
template<class LoadAsset>
inline void paintDynamic(QPainter *p,const QJsonObject &d,canvas_media::Cache &images,LoadAsset load){
    if (d.contains("label")) {
        const auto pos = point(d.value("position").toArray(), 0);
        // Presentation labels follow their document anchor, but their
        // glyphs and background stay upright in the display frame.
        p->save();
        const auto linear=p->worldTransform();
        const double degrees=std::atan2(linear.m12(),linear.m11())*180./3.14159265358979323846;
        if(degrees!=0.){
            p->translate(pos);p->rotate(-degrees);p->translate(-pos);
        }
        QFont font = p->font(); font.setPixelSize(std::max(1, int(d.value("size").toDouble(12))));
        p->setFont(font);
        const QString label = d.value("label").toString();
        const auto metrics = p->fontMetrics();
        QRectF r = metrics.boundingRect(label);
        r.moveCenter(pos);
        const QRectF box = r.adjusted(-3,-3,3,3);
        p->setBrush(QColor(255,255,255,238)); p->drawRoundedRect(box,3,3);
        p->setPen(color(d.value("color").toArray())); p->drawText(box, Qt::AlignCenter, label);
        p->restore();
    } else if (d.contains("image")) {
        const auto id = d.value("image").toInteger();
        const auto r=d.value("rect").toArray();
        const QRectF rect(r.at(0).toDouble(),r.at(1).toDouble(),r.at(2).toDouble(),r.at(3).toDouble());
        const auto image=images.getEncoded(id,rect,p->deviceTransform(),[&]{return load(id);});
        p->drawImage(rect,image);
    } else if(d.contains("ribbon")) {
        canvas_ribbon::paint(*p,d.value("ribbon").toArray(),color(d.value("color").toArray()));
    }
}
inline QByteArray liveAsset(qint64 id){
    const auto size=canvas_asset_len(uint64_t(id));
    if(!size||size>128*1024*1024)return {};
    QByteArray bytes(qsizetype(size),Qt::Uninitialized);
    if(!canvas_asset_copy(uint64_t(id),reinterpret_cast<uint8_t *>(bytes.data()),size))return {};
    return bytes;
}
template<class LoadAsset>
inline void paintPreparedWith(QPainter *p,const PreparedPrimitive &d,bool cull,
                              canvas_media::Cache &images,LoadAsset load,bool parallel=true){
    p->save();
    p->setPen(d.pen);p->setBrush(d.brush);
    switch(d.kind){
    case PreparedPrimitive::Kind::Path:paintPath(p,d);break;
    case PreparedPrimitive::Kind::Points:paintPoints(p,d,cull);break;
    case PreparedPrimitive::Kind::Dynamic:paintDynamic(p,d.dynamic,images,load);break;
    case PreparedPrimitive::Kind::PlacementRaster:{
        if(!d.placementRaster.isNull()&&d.placementRect.isValid()){
            auto fit=QSizeF(d.placementRaster.size());
            fit.scale(d.placementRect.size(),Qt::KeepAspectRatio);
            const auto center=d.placementRect.center();
            p->drawImage(QRectF(center-QPointF(fit.width()/2.,fit.height()/2.),fit),d.placementRaster);
        }
        break;
    }
    case PreparedPrimitive::Kind::Ribbon:
        if(d.ribbon.uniformAlpha()&&d.ribbon.contourSafe())canvas_ribbon::paintUniform(*p,d.ribbon,d.ribbonColor);
        else canvas_ribbon::paint(*p,d.ribbon,d.ribbonColor,true,true,parallel);
        break;
    }
    p->restore();
}
// Rasterize only visible physical tiles. Retain pigment in float
// through all chunks of one object, then composite once into the
// existing QPainter scene.
inline bool paintContact(QPainter *p,const PreparedGroup &g,const std::atomic_bool *cancel=nullptr){
    if(!g.contact||!p->device())return false;
    const auto device=p->deviceTransform();
    bool invertible=false;
    const auto inverse=device.inverted(&invertible);
    if(!device.isAffine()||!invertible)return false;
    const QRect viewport(0,0,p->device()->width(),p->device()->height());
    if(viewport.isEmpty())return true;
    QRectF extent=QRectF(viewport);
    if(g.hasBounds)extent=extent.intersected(device.mapRect(g.bounds).adjusted(-2,-2,2,2));
    if(extent.isEmpty())return true;
    if(!std::isfinite(extent.left())||!std::isfinite(extent.top())||
       !std::isfinite(extent.right())||!std::isfinite(extent.bottom()))return false;
    const QRect area=extent.toAlignedRect().intersected(viewport);
    constexpr int side=128;
    using Pixel=float[4];
    std::unique_ptr<Pixel[]> pixels(new Pixel[side*side]{});
    const auto byte=[](float v){return qBound(0,qRound(v*255.f),255);};
    for(int y=area.top()/side*side;y<=area.bottom();y+=side){
        for(int x=area.left()/side*side;x<=area.right();x+=side){
            if(cancel&&cancel->load(std::memory_order_relaxed))return false;
            const QRect tile=QRect(x,y,side,side).intersected(viewport);
            const size_t n=size_t(tile.width())*size_t(tile.height());
            std::memset(pixels.get(),0,n*sizeof(Pixel));
            const auto origin=inverse.map(QPointF(tile.topLeft()));
            const CanvasRenderAffine paper{inverse.m11(),inverse.m12(),inverse.m21(),inverse.m22(),origin.x(),origin.y()};
            const auto visible=[&](size_t i){
                return i>=g.contact->meshBounds.size()||!g.contact->meshBounds[i]||
                    device.mapRect(*g.contact->meshBounds[i]).adjusted(-2,-2,2,2).intersects(QRectF(tile));
            };
            for(size_t i=0;i<g.contact->meshes.size();++i)if(visible(i)){
                if((cancel&&cancel->load(std::memory_order_relaxed))||
                   !canvas_contact_chunk_paint_tile(g.contact->meshes[i].get(),paper,
                       size_t(tile.width()),size_t(tile.height()),pixels.get(),n))return false;
            }
            QImage image(tile.size(),QImage::Format_ARGB32_Premultiplied);
            if(image.isNull())return false;
            for(int row=0;row<tile.height();++row){
                auto *out=reinterpret_cast<QRgb*>(image.scanLine(row));
                for(int col=0;col<tile.width();++col){
                    const auto &v=pixels[size_t(row)*size_t(tile.width())+size_t(col)];
                    out[col]=qRgba(byte(v[0]),byte(v[1]),byte(v[2]),byte(v[3]));
                }
            }
            if(!blitDevice(p,image,tile.topLeft()))return false;
        }
    }
    return true;
}
inline bool collectCoverage(const PreparedPrimitive &d,const QTransform &transform,std::vector<CoverageColor> &colors,const QString &identity={}){
    if(d.pen.style()==Qt::NoPen||d.brush.style()!=Qt::NoBrush)return false;
    QPainterPath shape;
    if(d.kind==PreparedPrimitive::Kind::Path){
        QPainterPathStroker stroker;
        stroker.setWidth(d.pen.widthF());stroker.setCapStyle(d.pen.capStyle());stroker.setJoinStyle(d.pen.joinStyle());
        shape=stroker.createStroke(preparedPath(d));
    }else if(d.kind==PreparedPrimitive::Kind::Points){
        const auto view=canvas_render_geometry_view(d.geometry.get());
        const double radius=d.pen.widthF()/2.;
        for(size_t i=0;i+1<view.count;i+=2){
            QPainterPath dot;dot.addEllipse(QPointF(view.values[i],view.values[i+1]),radius,radius);
            addCoveragePath(shape,dot);
        }
    }else return false;
    addCoverageShape(colors,d.pen.color(),transform.map(shape),identity);
    return true;
}
}
