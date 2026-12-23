#pragma once
// Highlighter-like ink: shapes of one color blend as a single area instead of
// darkening where they overlap.
#include "canvas_app.h"
#include <QCache>
#include <QColor>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

namespace canvas_detail {
inline CanvasDamageRect nativeRect(const QRectF &r){return {r.left(),r.top(),r.right(),r.bottom()};}
// Members of each group of touching rectangles, both in input order.
inline std::vector<std::vector<size_t>> touchingGroups(const std::vector<CanvasDamageRect> &bounds){
    std::vector<size_t> numbers(bounds.size());
    std::vector<std::vector<size_t>> groups;
    canvas_render_touching(bounds.data(),bounds.size(),numbers.data());
    for(size_t i=0;i<numbers.size();++i){
        if(numbers[i]>=groups.size())groups.resize(numbers[i]+1);
        groups[numbers[i]].push_back(i);
    }
    return groups;
}
struct CoverageShape { int alpha; QPainterPath path; QString identity; };
struct CoverageColor {
    QRgb rgb;
    std::vector<CoverageShape> shapes;
};
using CoverageFills=std::vector<std::pair<QColor,QPainterPath>>;
using CoveragePlan=std::shared_ptr<const CoverageFills>;
using CoveragePartitions=std::vector<std::vector<std::vector<size_t>>>;

inline void addCoveragePath(QPainterPath &combined,const QPainterPath &shape){
    if(shape.isEmpty())return;
    if(combined.isEmpty())combined=shape;
    else if(combined.boundingRect().intersects(shape.boundingRect())||combined.fillRule()!=shape.fillRule())
        combined=combined.united(shape);
    else{
        // Disjoint paths with the same fill rule need no boolean operation.
        // Never turn odd-even holes into filled contours by appending.
        combined.addPath(shape);
    }
}
inline void addCoverageShape(std::vector<CoverageColor> &colors,const QColor &color,const QPainterPath &path,const QString &identity){
    const auto rgb=color.rgb();
    auto found=std::find_if(colors.begin(),colors.end(),[&](const auto &entry){return entry.rgb==rgb;});
    if(found==colors.end()){colors.push_back({rgb,{}});found=std::prev(colors.end());}
    found->shapes.push_back({color.alpha(),path,identity});
}
// The device area whose pixels a shape can change.
inline CanvasDamageRect coverageReach(const CoverageShape &shape,const QTransform &device){
    return nativeRect(device.isAffine()?device.mapRect(shape.path.controlPointRect()).adjusted(-2.,-2.,2.,2.):QRectF(qQNaN(),0.,0.,0.));
}
// Split a color into parts that share no pixels, before doing expensive
// vector operations. Independent of clipping and of the tile origin.
inline std::vector<std::vector<size_t>> coverageComponents(const std::vector<CoverageShape> &shapes,const QTransform &device){
    std::vector<CanvasDamageRect> bounds;bounds.reserve(shapes.size());
    for(const auto &shape:shapes)bounds.push_back(coverageReach(shape,device));
    return touchingGroups(bounds);
}
inline QTransform coverageDevice(const QTransform &device){
    // Neither overlap nor union depend on the position. Neighboring tiles
    // share a plan.
    if(!device.isAffine())return device;
    return QTransform(device.m11(),device.m12(),device.m21(),device.m22(),0.,0.);
}
inline CoveragePartitions coveragePartitions(const std::vector<CoverageColor> &colors,const QTransform &device){
    CoveragePartitions result;result.reserve(colors.size());
    for(const auto &entry:colors)result.push_back(coverageComponents(entry.shapes,coverageDevice(device)));
    return result;
}
// Exact ordered members, independent of other components. A live member makes
// the component unfit for reuse.
inline QString coverageComponentKey(const CoverageColor &entry,const std::vector<size_t> &component){
    QString result=QString::number(entry.rgb)+":";
    for(auto index:component){
        const auto &identity=entry.shapes[index].identity;
        if(identity.isEmpty())return {};
        result+=QString::number(identity.size())+":"+identity;
    }
    return result;
}
inline qsizetype coverageElements(const QPainterPath &path){return path.elementCount();}
inline qsizetype coverageElements(const CoveragePlan &plan){
    qsizetype count=0;for(const auto &fill:*plan)count+=2+fill.second.elementCount();return count;
}
// Immutable paths by exact identity, charged by estimated size.
template<class Value> struct CoverageCache{
    static constexpr qsizetype budget=8*1024*1024;
    QCache<QString,Value> entries{budget};
    size_t hits=0,builds=0;
    const Value *get(const QString &key){
        const auto *value=key.isEmpty()?nullptr:entries.object(key);
        if(value)++hits;
        return value;
    }
    void put(const QString &key,const Value &value){
        ++builds;
        const auto elements=coverageElements(value);
        if(key.isEmpty()||key.size()>budget/2||elements>budget/64)return;
        const auto cost=key.size()*2+128+elements*64;
        if(cost<=budget)entries.insert(key,new Value(value),cost);
    }
};
using CoverageUnionCache=CoverageCache<QPainterPath>;
using CoveragePlanCache=CoverageCache<CoveragePlan>;
struct CoverageUnionNode{QPainterPath path;QString identity;};
// A balanced reduction, so that a changed member only redoes the unions above
// it. Exact subtree identities keep the evaluation order of the plain path.
inline QPainterPath balancedCoverageUnion(std::vector<CoverageUnionNode> paths,CoverageUnionCache *cache=nullptr){
    if(paths.empty())return {};
    while(paths.size()>1){
        size_t out=0;
        for(size_t i=0;i<paths.size();i+=2){
            if(out!=i)paths[out]=std::move(paths[i]);
            if(i+1<paths.size()){
                auto &left=paths[out];const auto &right=paths[i+1];
                QString key;
                if(cache&&!left.identity.isEmpty()&&!right.identity.isEmpty())
                    key="("+QString::number(left.identity.size())+":"+left.identity+right.identity+")";
                if(const auto *known=cache?cache->get(key):nullptr)left.path=*known;
                else{
                    addCoveragePath(left.path,right.path);
                    if(cache)cache->put(key,left.path);
                }
                left.identity=std::move(key);
            }
            ++out;
        }
        paths.resize(out);
    }
    return std::move(paths.front().path);
}
inline CoverageFills prepareCoverageComponent(const CoverageColor &entry,const std::vector<size_t> &component,CoverageUnionCache *cache=nullptr){
    CoverageFills fills;
    QMap<int,std::vector<CoverageUnionNode>> byAlpha;
    for(auto index:component){
        const auto &shape=entry.shapes[index];
        byAlpha[shape.alpha].push_back({shape.path,shape.identity.isEmpty()?QString{}:"L"+QString::number(shape.identity.size())+":"+shape.identity});
    }
    QPainterPath stronger;
    for(auto it=byAlpha.end();it!=byAlpha.begin();){
        --it;
        auto shape=balancedCoverageUnion(std::move(it.value()),cache);
        const auto visible=stronger.isEmpty()?shape:shape.subtracted(stronger);
        QColor color=QColor::fromRgb(entry.rgb);color.setAlpha(it.key());
        fills.emplace_back(color,visible);
        addCoveragePath(stronger,shape);
    }
    return fills;
}
// A remote shape can affect a union through a chain of overlaps. Test the
// complete component, not individual shapes.
inline bool coverageComponentVisible(const CoverageColor &entry,const std::vector<size_t> &component,const QTransform &device,const QRectF &extent){
    return std::any_of(component.begin(),component.end(),[&](size_t index){
        const auto b=coverageReach(entry.shapes[index],device);
        return !(b.left>=extent.right()||b.right<=extent.left()||b.top>=extent.bottom()||b.bottom<=extent.top());
    });
}
inline CoverageFills prepareCoverage(const std::vector<CoverageColor> &colors,const CoveragePartitions &partitions,
                                     const QTransform *device=nullptr,const QRectF &extent={}){
    CoverageFills fills;
    for(size_t i=0;i<colors.size();++i)for(const auto &component:partitions[i]){
        if(device&&!coverageComponentVisible(colors[i],component,*device,extent))continue;
        auto local=prepareCoverageComponent(colors[i],component);
        fills.insert(fills.end(),std::make_move_iterator(local.begin()),std::make_move_iterator(local.end()));
    }
    return fills;
}
inline CoverageFills prepareCoverage(const std::vector<CoverageColor> &colors,const QTransform &device){
    return prepareCoverage(colors,coveragePartitions(colors,device));
}
inline void paintCoverageFills(QPainter *p,const CoverageFills &fills){
    p->save();p->setPen(Qt::NoPen);
    for(const auto &[color,path]:fills)p->fillPath(path,color);
    p->restore();
}
inline void paintCoverage(QPainter *p,std::vector<CoverageColor> &colors,bool cull=false){
    const auto device=p->deviceTransform();
    const QRectF extent(0.,0.,p->device()->width(),p->device()->height());
    paintCoverageFills(p,prepareCoverage(colors,coveragePartitions(colors,device),cull?&device:nullptr,extent));
    colors.clear();
}
}
