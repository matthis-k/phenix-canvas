// One gesture of the current tool, from the first sample to the commit.
#include "canvas_item.h"

void CanvasItem::begin(const CanvasPointerSample &s,const QString &resolved,const QJsonObject &invocation) {
    const auto tool=isGesture(resolved)?resolved:m_tool;
    if (tool.isEmpty()) return;
    if(!pageAcceptsInput(QPointF(s.x,s.y),tool))return;
    const auto wire=invocation.isEmpty()?QByteArray("null"):json(invocation);
    if(!canvas_gesture_invocation(tool.toUtf8().constData(),wire.constData())){
        fail("Invalid gesture invocation");return;
    }
    m_rasterInteractive=false;m_zoomSettle.stop();
    m_preloadIdle.stop();
    m_gesture.begin(tool,invocation);
    m_drawing = true;
    m_preview = {};m_preparedPreview.clear();
    // The hover disappears when a gesture starts, even before the
    // first preview arrives.
    m_hover.clear();update();
    if(m_diagnosticRecording)diagnosticEvent("gesture_begin",{{"epoch",double(m_gesture.epoch())},{"tool",m_gesture.tool()},{"invocation",m_gesture.invocation()}});
    append(s);
}

void CanvasItem::append(const CanvasPointerSample &s) {
    // Retain every delivered sample; never silently truncate a gesture.
    m_gesture.append(s);
    if (!m_frame.isActive()) m_frame.start();
}

void CanvasItem::preview() {
    if (!m_drawing) return;
    const auto tail=m_gesture.previewTail();
    if(tail.count==0 && m_preview.contains("groups"))return;
    QElapsedTimer diagnosticTiming;if(m_diagnosticRecording)diagnosticTiming.start();
    GeometryPacket packet(canvas_preview_geometry(m_gesture.tool().toUtf8().constData(),tail.samples,tail.count,tail.epoch,tail.offset),canvas_geometry_free);
    const auto next=packetMetadata(packet.get());
    if(!packet||!prepareTypedPreview(next,canvas_geometry_data(packet.get()),canvas_geometry_count(packet.get()),tail.offset!=0)){
        // The previous prepared packet is immutable until a complete
        // replacement succeeds. Keep it visible and retry from zero.
        m_gesture.restartPreview();
        fail(nativeGestureError("Preview failed",packet?"invalid native geometry packet":"no native preview packet"));
    }else{
        m_preview=next;m_gesture.acceptPreview();
        if(m_gesture.tool()=="phenix.ink.pencil"){
            const bool shader=std::any_of(m_preparedPreview.begin(),m_preparedPreview.end(),[](const auto &g){return g.contact&&!g.contact->meshes.empty();});
            updateGraphitePath(shader?(m_hybrid?"GPU contact shader — automatic accumulation":"CPU analytic contact tiles"):"Portable brush evaluation");
        }
    }
    update();
    if(m_diagnosticRecording)diagnosticEvent("preview",{{"epoch",double(m_gesture.epoch())},{"start",double(tail.offset)},
        {"count",double(tail.count)},{"accepted",m_gesture.previewTail().count==0},{"duration_us",double(diagnosticTiming.nsecsElapsed()/1000)}});
}

bool CanvasItem::prepareTypedPreview(const QJsonObject &next,const double *data,size_t size,bool reuse) {
    if(!next.value("groups").isArray())return false;
    std::vector<PreparedGroup> prepared;
    const auto groups=next.value("groups").toArray();
    prepared.reserve(groups.size());
    for(qsizetype i=0;i<groups.size();++i){
        const auto wire=groups.at(i).toObject();
        const PreparedGroup *prior=nullptr;
        if(reuse){
            if(wire.contains("contacts")){
                const auto source=wire.contains("replacement")?key(wire.value("replacement")):QString();
                const auto match=std::find_if(m_preparedPreview.begin(),m_preparedPreview.end(),[&](const auto &g){return g.contact&&g.replacement==source;});
                if(match!=m_preparedPreview.end())prior=&*match;
            }else if(size_t(i)<m_preparedPreview.size()&&!m_preparedPreview[size_t(i)].contact)prior=&m_preparedPreview[size_t(i)];
        }
        PreparedGroup group;
        if(!prepareTypedGroup(wire,prior,data,size,group))return false;
        prepared.push_back(std::move(group));
    }
    m_preparedPreview=std::move(prepared);
    return true;
}

void CanvasItem::finish() {
    m_frame.stop();
    const auto pending=std::exchange(m_pendingParameters,{});
    QElapsedTimer diagnosticTiming;if(m_diagnosticRecording)diagnosticTiming.start();
    const bool ok=canvas_commit_samples(m_gesture.tool().toUtf8().constData(),m_gesture.samples().data(),m_gesture.samples().size());
    if(m_diagnosticRecording)diagnosticEvent("commit",{{"epoch",double(m_gesture.epoch())},{"tool",m_gesture.tool()},
        {"count",double(m_gesture.samples().size())},{"ok",ok},{"duration_us",double(diagnosticTiming.nsecsElapsed()/1000)}});
    const auto error=ok?QString():nativeGestureError("Gesture failed","native commit returned false");
    cancel();
    if (ok) {changed();emit toolMenuContextChanged();} else fail(error);
    for(auto tool=pending.cbegin();tool!=pending.cend();++tool)
        for(auto parameter=tool.value().cbegin();parameter!=tool.value().cend();++parameter)
            setParameter(tool.key(),parameter.key(),parameter.value());
}

void CanvasItem::cancel() {
    if(m_diagnosticRecording&&(m_drawing||m_navigating))diagnosticEvent("gesture_end",{{"epoch",double(m_gesture.epoch())},
        {"samples",double(m_gesture.samples().size())},{"navigation",m_navigating}});
    if(m_open)canvas_gesture_invocation(nullptr,nullptr);
    m_gesture.clear();
    endRotationGesture();endZoomGesture();endPanGesture();
    m_pendingParameters.clear();
    m_frame.stop(); m_hold.stop(); stopPenContext(); m_navCount=0; m_drawing = false; m_tablet = false; m_navigating = false; m_touchDrawing = false; m_mouseButton=Qt::NoButton;
    m_preview = {};m_preparedPreview.clear(); m_hover.clear(); update();
    if(m_paletteForegroundDeferred)queuePaletteForeground();
}

void CanvasItem::hover(QPointF pos,const QString &resolved,const CanvasPointerSample *sample) {
    if (m_open && !m_drawing && !m_tool.isEmpty()) {
        const auto tool=isGesture(resolved)?resolved:m_tool;
        const auto plain=canvas_detail::pointerSample(pos,0.,0);
        const GeometryPacket packet(canvas_hover_geometry(tool.toUtf8().constData(),sample?sample:&plain),canvas_geometry_free);
        std::vector<PreparedGroup> next;
        for(const auto &wire:packetMetadata(packet.get()).value("groups").toArray()){
            PreparedGroup group;
            if(prepareTypedGroup(wire.toObject(),nullptr,canvas_geometry_data(packet.get()),canvas_geometry_count(packet.get()),group))next.push_back(std::move(group));
        }
        // Most tools show nothing while hovering. Keep the page as it is then.
        if(m_hover.empty()&&next.empty())return;
        m_hover=std::move(next);update();
    }
}

QString CanvasItem::nativeGestureError(const QString &stage,const QString &fallback) {
    auto *raw=canvas_take_error();
    if(!raw)return stage+": "+fallback;
    const auto detail=QString::fromUtf8(raw);
    canvas_free_string(raw);
    return stage+": "+detail;
}

bool CanvasItem::pageAcceptsInput(QPointF point,const QString &tool) const {
    if(m_sheet.isEmpty()||tool=="phenix.navigation.pan"||tool=="phenix.navigation.zoom")return true;
    bool ok=false;
    const auto inverse=viewTransform(m_view).inverted(&ok);
    return ok&&m_sheet.contains(inverse.map(point));
}

void CanvasItem::observeNativeBarrel(QPointF raw,bool down,bool contact,bool reset) {
    if(reset||!m_window||!m_window->isActive()){
        m_nativePenHoverActive=false;
        m_barrel.cancel();
        clearHover();
        return;
    }
    m_nativePenHoverActive=!contact;
    const auto global=raw/m_window->devicePixelRatio();
    const auto pos=mapFromScene(m_window->mapFromGlobal(global));
    const bool eligible=hoverEligible(pos,mapToScene(pos));
    const bool click=m_barrel.update(down,contact,eligible);
    if(down)stopPenContext();
    // Use the raw Android hover position but resolve its temporary
    // tool via the same router used by native desktop tablet events.
    if(!contact&&eligible){
        inputPrecision(1.);
        m_penHoverPosition=pos;m_penHoverValid=true;
        m_input.penHover(down,QGuiApplication::keyboardModifiers());
        hover(pos,routeInput().value("tool").toString(m_tool));
    }else if(!contact)clearHover();
    if(click)requestToolPopup(pos);
}

bool CanvasItem::showContext(QPointF pos,bool includeSettings) {
    if(includeSettings){
        const auto settings=holdSettings(m_tool,pos);
        if(!settings.isEmpty()){emit contextRequested(settings,pos);return true;}
    }
    const auto tool=m_tool.toUtf8();
    const auto menu=object(includeSettings
        ?canvas_context_menu(tool.constData(),pos.x(),pos.y(),true)
        :canvas_touch_context_menu(tool.constData(),pos.x(),pos.y()));
    if(menu.value("blocked").toBool())return false;
    auto sections=menu.value("sections").toArray().toVariantList();
    sections=extensionContextSections(pos,false,true)+sections;
    // Paper is a page action, not an object/tool action. Preserve hit and handle precedence.
    if(!includeSettings&&!m_diagnosticRecording&&pageAcceptsInput(pos,QString{})&&
       !object(canvas_context_placement(pos.x(),pos.y(),false)).value("occupied").toBool(true)){
        QVariantMap choice{{"label",tr("Background / paper…")},{"pagePaper",true}};
        QVariantMap menu{{"title",tr("Page")},{"choices",QVariantList{choice}}};
        sections.append(QVariantMap{{"menu",menu}});
    }
    if(sections.isEmpty())return false;
    emit contextRequested(sections,pos);return true;
}

bool CanvasItem::consumePenContext(bool present) {
    if((!m_tablet&&!m_pointerSettingsMouse)||!m_drawing)return false;
    const auto pos=m_penHoldOrigin;
    if(!isEnabled()||!contains(pos)||overInputExclusion(mapToScene(pos))){
        stopPenContext();
        return false;
    }
    auto sections=std::exchange(m_penHoldSections,{});
    // A held resize handle remains available for a deliberate drag.
    if(sections.isEmpty()&&canvas_control_hit(m_gesture.tool().toUtf8().constData(),pos.x(),pos.y()))return false;
    if(!sections.isEmpty()&&sections.front().toMap().contains("open_settings")){
        // Keep the existing direct-settings hold for an object control.
    }else sections=extensionContextSections(pos)+sections;
    if(sections.isEmpty())return false;
    if(m_tablet)m_contextPenDevice=m_pointerDeviceId;
    if(m_diagnosticRecording)diagnosticEvent("pen_context_hold",{});
    cancel();
    if(present)emit contextRequested(sections,pos);
    return true;
}

QJsonObject CanvasItem::routeInput() {
    struct RouteScope{int &depth;explicit RouteScope(int &d):depth(d){++depth;}~RouteScope(){--depth;}} scope(m_routeDepth);
    const auto result=m_input.route(m_tool,m_drawing||m_navigating);
    for(const auto &value:result.value("effects").toArray()){
        const auto effect=value.toObject(); const auto target=effect.value("target").toString();
        if(effect.value("kind").toString()=="select") { if(isGesture(target)) setTool(target); continue; }
        if(target=="app.undo") undo();
        else if(target=="app.redo") redo();
        else if(target=="app.save") saveWithInlineEdit();
        else if(target=="app.paste"||(target=="phenix.selection.select"&&
            effect.value("input").toObject().value("context").toString()=="paste")){
            // Saved bindings from earlier builds still invoke the original
            // selection command. Give both forms the same frontend route.
            const auto input=effect.value("input").toObject();
            const auto provider=target=="app.paste"?input.value("target").toString():target;
            if(!m_diagnosticRecording&&m_extensionPasteHandler.isCallable()){
                const auto result=m_extensionPasteHandler.call({QJSValue(provider)});
                if(result.isError())fail(result.toString());
            }else if(!provider.isEmpty())
                action(provider,target=="app.paste"?input.value("input").toVariant():input.toVariantMap());
        }
        else if(target=="app.confirm"||target=="app.cancel") {
            const bool canceling=target=="app.cancel";
            if(m_drawing||m_navigating) { if(canceling) cancel(); }
            else {
                const auto input=m_interaction.value(canceling?"cancel":"confirm");
                if(input.isValid()&&!input.isNull()) action(m_tool,input);
                else if(canceling && effect.value("input").isObject()) {
                    const auto fallback=effect.value("input").toObject();
                    if(fallback.contains("target")) action(fallback.value("target").toString(),fallback.value("input").toVariant());
                }
            }
        } else if(hasTool(target)) action(target,effect.value("input").toVariant());
    }
    return result;
}

bool CanvasItem::overInputExclusion(QPointF scene) const {
    const auto hit=[scene](const QPointer<QQuickItem> &item){
        return item&&item->isVisible()&&item->contains(item->mapFromScene(scene));
    };
    if(hit(m_inputExclusion)||hit(m_secondaryInputExclusion)||hit(m_auxiliaryInputExclusion)||
       hit(m_inlineInputExclusion))return true;
    if(!m_extensionInputHitTest.isCallable())return false;
    const auto result=m_extensionInputHitTest.call({QJSValue(scene.x()),QJSValue(scene.y())});
    return result.isBool()&&result.toBool();
}

bool CanvasItem::installBindings(const QJsonArray &profile) {
    // Saved bindings may name a disabled tool. Keep them stored, but inactive.
    QJsonArray usable;
    for(const auto &value:profile){
        const auto b=value.toObject();
        if(b.value("mode").toString()=="action"||isGesture(b.value("target").toString()))usable.append(value);
    }
    if(!m_input.configure(usable)) return fail("Invalid or duplicate input binding");
    m_profile=profile; emit bindingsChanged(); return true;
}

void CanvasItem::clearHover() {
    m_penHoverValid=false;
    if(m_hover.empty())return;
    m_hover.clear();update();
}
