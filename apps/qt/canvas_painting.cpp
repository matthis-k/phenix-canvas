// Painting the page without a GPU, for screens, previews and tests, and the
// index that finds visible content.
#include "canvas_item.h"

void CanvasItem::paint(QPainter *p) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    const auto previewView = m_preview.value("view").toObject();
    const auto view=viewTransform(previewView.isEmpty() ? m_view : previewView);
    if(!m_sheet.isEmpty()){
        QPainterPath sheet;sheet.addPolygon(view.map(QPolygonF(m_sheet)));sheet.closeSubpath();
        p->fillRect(boundingRect(),pageDeskColor());
        p->setClipPath(sheet,Qt::IntersectClip);
        p->fillPath(sheet,effectivePaper().color);
    }
    if(m_paper.pattern!=canvas_paper::Pattern::Plain && !m_hybrid)
        canvas_paper::paint(p,effectivePaper(),view,boundingRect());
    p->setWorldTransform(view, true);
    QSet<QString> hidden;
    for (const auto &id : m_preview.value("hidden_objects").toArray()) hidden.insert(key(id));
    if(!m_inlineHiddenObject.isEmpty())hidden.insert(m_inlineHiddenObject);
    const auto transforms = m_preview.value("object_transforms").toObject();
    const bool unionPreview=coveragePreview();
    // Live coverage, contacts and edits blend with the page itself.
    const bool blended=!hidden.isEmpty()||!transforms.isEmpty()||unionPreview||
        std::any_of(m_preparedPreview.begin(),m_preparedPreview.end(),[](const auto &g){return g.contact||!g.replacement.isEmpty();});
    // Compose on a transparent image. Translucent ink drawn directly onto
    // opaque paper would round differently from the saved page.
    const auto compose=[&]{
        QImage image(p->device()->width(),p->device()->height(),QImage::Format_ARGB32_Premultiplied);
        if(image.isNull())return image;
        image.fill(Qt::transparent);
        QPainter backing(&image);
        backing.setRenderHint(QPainter::Antialiasing);
        backing.setRenderHint(QPainter::SmoothPixmapTransform);
        backing.setWorldTransform(p->deviceTransform());
        drawScene(&backing,hidden,transforms,blended);
        return image;
    };
    if(blended)blitDevice(p,compose(),QPoint(0,0));
    else{
        const PageImage wanted{{},p->deviceTransform(),m_sceneRevision};
        if(m_pageImage.image.size()!=QSize(p->device()->width(),p->device()->height())||
           m_pageImage.transform!=wanted.transform||m_pageImage.revision!=wanted.revision){
            m_pageImage=wanted;m_pageImage.image=compose();
        }
        blitDevice(p,m_pageImage.image,QPoint(0,0));
    }
    if(!m_preview.value("replace_overlay").toBool()){
        for(const auto &g:m_preparedOverlay)drawPreparedGroup(p,g);
    }
    for(const auto &g:m_preparedPreview){
        if(!g.replacement.isEmpty()||g.contact)continue; // contact already composed within its layer
        if(!unionPreview||!g.coverageCount)drawPreparedGroup(p,g);
        else{
            p->save();p->setWorldTransform(g.transform,true);
            for(size_t i=g.coverageCount;i<g.primitives.size();++i)paintPrepared(p,g.primitives[i]);
            p->restore();
        }
    }
    if (!m_drawing) for (const auto &g : m_hover.value("groups").toArray()) drawPreparedGroup(p,prepareGroup(g.toObject()));
    p->restore();
}

void CanvasItem::drawScene(QPainter *p,const QSet<QString> &hidden,const QJsonObject &transforms,bool includePreview) {
    std::vector<CoverageColor> colors;
    QSet<QString> composed;
    auto draw=[&](const PreparedGroup &g,const QJsonArray &replacement,bool preview){
        const auto transform=replacement.isEmpty()?g.transform:canvas_detail::decodeTransform(replacement);
        const bool visible=groupVisible(p,transform,g.hasBounds,g.bounds);
        if(visible&&g.contact){
            p->save();p->setWorldTransform(transform,true);
            if(!paintContact(p,g))qWarning("CPU contact tile paint failed");
            p->restore();
        }
        for(size_t i=0;i<g.primitives.size();++i){
            const auto &d=g.primitives[i];
            if(i<g.coverageCount&&collectCoverage(d,transform,colors))continue;
            if(!visible||preview)continue; // guide overlays are drawn later
            p->save();p->setWorldTransform(transform,true);paintPrepared(p,d);p->restore();
        }
    };
    auto flush=[&](const QString &layer){
        if(composed.contains(layer))return;
        if(includePreview)for(const auto &g:m_preparedPreview)
            if(g.replacement.isEmpty()&&(g.contact||g.coverageCount)&&g.layer==layer)draw(g,{},true);
        paintCoverage(p,colors,m_cull);composed.insert(layer);
    };
    auto drawObject=[&](const QString &k,const PreparedGroup &g){
        if(hidden.contains(k)){
            if(includePreview)for(const auto &replacement:m_preparedPreview)
                if(replacement.replacement==k)draw(replacement,{},false);
            return;
        }
        draw(g,transforms.value(k).toArray(),false);
    };
    // Coverage and contact groups remain unconditional candidates.
    // Explicit preview sources may have moved beyond their old bounds.
    walkScene(sceneCandidates(p->deviceTransform(),QRectF(0,0,p->device()->width(),p->device()->height()),4.,
        true,previewSceneSlots(hidden,transforms)),drawObject,flush);
    if(includePreview)for(const auto &g:m_preparedPreview)
        if(g.replacement.isEmpty()&&(g.contact||g.coverageCount))flush(g.layer);
}

void CanvasItem::drawPreparedGroup(QPainter *p,const PreparedGroup &g) {
    if(!groupVisible(p,g.transform,g.hasBounds,g.bounds))return;
    p->save();p->setWorldTransform(g.transform,true);
    if(g.contact&&!paintContact(p,g))qWarning("CPU contact tile paint failed");
    for(const auto &d:g.primitives)paintPrepared(p,d);
    p->restore();
}

bool CanvasItem::groupVisible(QPainter *p,const QTransform &transform,bool hasBounds,const QRectF &bounds) const {
    if(!m_cull||!hasBounds)return true;
    const auto device=(transform*p->deviceTransform()).mapRect(bounds).adjusted(-2,-2,2,2);
    const auto clipped=device.intersected(QRectF(0,0,p->device()->width(),p->device()->height()));
    return !clipped.isEmpty();
}

CanvasDamageRect CanvasItem::sceneSlotBounds(qsizetype slot) const {
    const auto unknown=[](){return CanvasDamageRect{std::numeric_limits<double>::quiet_NaN(),0.,0.,0.};};
    const auto g=m_preparedGroups.constFind(key(m_order.at(slot)));
    if(g==m_preparedGroups.cend()||!g->hasBounds||!g->transform.isAffine()||g->coverageCount||(m_hybrid&&g->contact))return unknown();
    // GPU contact runs need unconditional boundaries. The CPU paints
    // contacts in place, so their known support can be queried directly.
    if(m_hybrid&&slot>0){
        const auto prior=m_preparedGroups.constFind(key(m_order.at(slot-1)));
        if(prior!=m_preparedGroups.cend()&&prior->contact)return unknown();
    }
    const auto b=g->transform.mapRect(g->contact?g->bounds.united(g->committedContactBounds):g->bounds);
    return {b.left(),b.top(),b.right(),b.bottom()};
}

void CanvasItem::rebuildSceneBounds() {
    m_sceneSlots.clear();
    std::vector<CanvasDamageRect> bounds;bounds.reserve(size_t(m_order.size()));
    for(qsizetype i=0;i<m_order.size();++i){
        m_sceneSlots.insert(key(m_order.at(i)),i);bounds.push_back(sceneSlotBounds(i));
    }
    m_sceneBounds.reset(canvas_ordered_bounds_new(bounds.data(),bounds.size()));
}

void CanvasItem::updateSceneBounds(const QJsonArray &old,const QJsonArray &groups,bool reset,qsizetype appendFrom) {
    if(reset||!m_sceneBounds){rebuildSceneBounds();return;}
    const auto common=appendFrom>=0?appendFrom:std::min(old.size(),m_order.size());
    if(appendFrom<0&&old!=m_order)for(qsizetype i=0;i<common;++i){
        if(old.at(i)!=m_order.at(i)){rebuildSceneBounds();return;}
    }
    QSet<qsizetype> changed;
    for(qsizetype i=common;i<old.size();++i){
        m_sceneSlots.remove(key(old.at(i)));canvas_ordered_bounds_remove(m_sceneBounds.get(),size_t(i));
    }
    for(qsizetype i=common;i<m_order.size();++i){
        m_sceneSlots.insert(key(m_order.at(i)),i);changed.insert(i);
    }
    for(const auto &value:groups){
        const auto id=value.toObject().value("object");
        if(id.isNull())continue;
        const auto slot=m_sceneSlots.constFind(key(id));
        if(slot==m_sceneSlots.cend())continue;
        changed.insert(slot.value());
        if(slot.value()+1<m_order.size())changed.insert(slot.value()+1);
    }
    for(auto slot:changed)canvas_ordered_bounds_set(m_sceneBounds.get(),size_t(slot),sceneSlotBounds(slot));
    if(canvas_ordered_bounds_should_rebuild(m_sceneBounds.get()))rebuildSceneBounds();
}

std::vector<size_t> CanvasItem::previewSceneSlots(const QSet<QString> &hidden,const QJsonObject &transforms) const {
    std::vector<size_t> required;
    auto add=[&](const QString &id){
        const auto it=m_sceneSlots.constFind(id);
        if(it==m_sceneSlots.cend())return;
        const auto slot=it.value();
        required.push_back(size_t(slot));
        if(slot+1<m_order.size())required.push_back(size_t(slot+1));
    };
    for(const auto &id:hidden)add(id);
    for(auto it=transforms.begin();it!=transforms.end();++it)add(it.key());
    return required;
}

CanvasItem::SceneQuery CanvasItem::sceneCandidates(const QTransform &device,const QRectF &extent,double padding,bool permitted,const std::vector<size_t> &required) const {
    SceneQuery result(nullptr,canvas_ordered_query_free);
    if(!permitted||!m_cull||!m_sceneBounds||!device.isAffine())return result;
    bool invertible=false;
    const auto inverse=device.inverted(&invertible);
    if(!invertible||!std::isfinite(padding)||padding<0.)return result;
    // The inverse of all four corners encloses a rotated device region.
    const auto b=inverse.mapRect(extent.adjusted(-padding,-padding,padding,padding));
    result.reset(canvas_ordered_bounds_query(m_sceneBounds.get(),{b.left(),b.top(),b.right(),b.bottom()},required.data(),required.size()));
    return result;
}
