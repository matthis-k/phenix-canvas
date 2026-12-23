#include "canvas_item.h"

// Synchronize retained scene geometry on the GUI thread.
void CanvasItem::reload(bool reset) {
    if (!m_open || m_tool.isEmpty()) return;
    emit extensionSceneChanged();
    if(width()>0.&&height()>0.)canvas_screen_extent(width(),height());
    using Packet=std::unique_ptr<CanvasGeometryPacket,decltype(&canvas_geometry_free)>;
    Packet packet(canvas_scene_geometry(m_tool.toUtf8().constData(),reset),canvas_geometry_free);
    QJsonObject scene;
    if(const auto *meta=packet?canvas_geometry_metadata(packet.get()):nullptr)
        scene=QJsonDocument::fromJson(QByteArray::fromRawData(meta,qsizetype(std::strlen(meta)))).object();
    // Validate every group before mutating frontend state. A failed
    // delta must be recovered from the authoritative Rust snapshot.
    const auto groups=scene.value("groups").toArray();
    std::vector<PreparedGroup> incoming;
    incoming.reserve(size_t(groups.size()));
    bool valid=scene.value("groups").isArray();
    if(valid)for(const auto &value:groups){
        PreparedGroup prepared;
        if(!prepareTypedGroup(value.toObject(),nullptr,canvas_geometry_data(packet.get()),canvas_geometry_count(packet.get()),prepared,false)){valid=false;break;}
        incoming.push_back(std::move(prepared));
    }
    const bool appendPacket=scene.contains("order_append");
    const auto append=scene.value("order_append").toObject();
    const auto suffix=append.value("ids").toArray();
    const auto oldCount=m_order.size();
    const auto revision=scene.value("scene_revision").toString();
    QSet<QString> appendedIds;
    if(valid&&appendPacket){
        // Reject a mismatched suffix before
        // mutating groups, indices, caches or raster damage.
        valid=!reset&&!scene.contains("order")&&!scene.contains("live_ids")&&
            !revision.isEmpty()&&!m_sceneWireRevision.isEmpty()&&
            append.value("base_revision").toString()==m_sceneWireRevision&&
            append.value("order_prefix").toInteger(-1)==oldCount&&
            append.value("live_prefix").toInteger(-1)==m_liveIds.size()&&!suffix.isEmpty();
        auto high=m_liveIds.isEmpty()?qint64(0):m_liveIds.at(m_liveIds.size()-1).toInteger(-1);
        for(const auto &id:suffix){
            const auto next=id.toInteger(-1);
            if(next<=high||m_preparedGroups.contains(key(id))){valid=false;break;}
            high=next;appendedIds.insert(key(id));
        }
        QSet<QString> seen;
        for(const auto &value:groups){
            const auto id=value.toObject().value("object");
            if(id.isNull())continue;
            const auto k=key(id);
            if(!appendedIds.contains(k)||seen.contains(k)){valid=false;break;}
            seen.insert(k);
        }
    }
    if(!valid){
        if(!reset){reload(true);return;}
        fail("Scene update failed");return;
    }
    const auto nextOrder = appendPacket?QJsonArray{}:(scene.contains("order")?scene.value("order").toArray():m_order);
    bool sceneChanged=reset||appendPacket||nextOrder!=m_order;
    for(const auto &value:scene.value("groups").toArray()){
        if(!value.toObject().value("object").isNull()){sceneChanged=true;break;}
    }
    if(sceneChanged)++m_sceneRevision;
    if (reset) m_preparedGroups.clear();
    const auto previousOrder=appendPacket?QJsonArray{}:m_order;
    m_sceneWireRevision=revision;
    if(appendPacket){
        for(const auto &id:suffix){m_order.append(id);m_liveIds.append(id);}
    }else m_order=nextOrder;
    bool cameraOnly=!sceneChanged;
    if(scene.contains("layer_order")){
        const auto layers=scene.value("layer_order").toArray();
        cameraOnly=cameraOnly&&layers==m_layerOrder;m_layerOrder=layers;
    }
    const auto liveIds=!appendPacket&&scene.contains("live_ids")?scene.value("live_ids").toArray():m_liveIds;
    if(!appendPacket&&(reset||liveIds!=m_liveIds)){
        QSet<QString> live;
        for(const auto &id:liveIds)live.insert(key(id));
        for(auto it=m_preparedGroups.begin();it!=m_preparedGroups.end();){
            if(!live.contains(it.key()))it=m_preparedGroups.erase(it);else ++it;
        }
        m_liveIds=liveIds;
    }
    // The core always sends an overlay; often it draws nothing.
    const auto extras=[&]{
        return std::any_of(m_preparedOverlay.begin(),m_preparedOverlay.end(),[](const PreparedGroup &g){return !g.primitives.empty()||g.contact;});
    };
    const bool hadExtras=extras()||!m_hover.isEmpty();
    m_preparedOverlay.clear();
    for(qsizetype i=0;i<groups.size();++i){
        const auto group=groups.at(i).toObject();
        if(group.value("object").isNull()){
            m_preparedOverlay.push_back(std::move(incoming[size_t(i)]));
        }else{
            const auto id=key(group.value("object"));
            auto &next=incoming[size_t(i)];
            next.generation=++m_hybridGroupGeneration;
            // Keep the last complete preview across a placement move or
            // resize while its replacement is computed. A full reset
            // (including notebook/page changes) never carries it over.
            if(const auto prior=m_preparedGroups.constFind(id);prior!=m_preparedGroups.cend()&&next.hasBounds&&next.bounds.isValid()){
                for(const auto &p:prior->primitives)if(p.kind==PreparedPrimitive::Kind::PlacementRaster){
                    auto resized=p;resized.placementRect=next.bounds.adjusted(1.5,1.5,-1.5,-1.5);
                    next.primitives.push_back(std::move(resized));break;
                }
            }
            m_preparedGroups.insert(id,std::move(next));
        }
    }
    if(sceneChanged){
        // The GUI thread owns index mutation. Qt's scene sync runs
        // while that thread is blocked, so the renderer sees one snapshot.
        updateSceneBounds(previousOrder,groups,reset,appendPacket?oldCount:-1);
    }
    const double oldScale=viewScale(),oldRotation=viewRotation();
    const auto nextView=scene.value("view").toObject();
    const bool viewChanged=nextView!=m_view;
    if(viewChanged){m_view=nextView;emit documentToItemChanged();}
    if(viewScale()!=oldScale){
        emit viewScaleChanged();
    }
    if(viewRotation()!=oldRotation)emit viewRotationChanged();
    const bool canUndo=scene.value("can_undo").toBool(),canRedo=scene.value("can_redo").toBool();
    if(m_canUndo!=canUndo||m_canRedo!=canRedo){
        m_canUndo=canUndo;m_canRedo=canRedo;emit historyAvailabilityChanged();
    }
    const auto interaction=scene.value("interaction").toObject().toVariantMap();
    if(interaction!=m_interaction){m_interaction=interaction;emit interactionChanged();}
    const auto requested = scene.value("requested_tool").toString();
    if (!requested.isEmpty() && isGesture(requested) && requested != m_tool) { m_tool = requested; emit toolChanged(); }
    m_hover = {};
    // A moved camera alone keeps the prepared scene.
    if(cameraOnly&&!hadExtras&&!extras())QQuickPaintedItem::update();
    else update();
}
