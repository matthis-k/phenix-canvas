// Tool settings, their previews, and the colors that follow the paper.
#include "canvas_item.h"

CanvasItem::ParameterPreviewBatch CanvasItem::prepareParameterPreviews(const QVariantList &requests) {
    QElapsedTimer timer;timer.start();
    ParameterPreviewBatch batch;
    for(qsizetype i=0;i<requests.size();++i)batch.results.append(QVariantMap{});
    if(!m_open||requests.size()>64)return batch;
    batch.dpr=window()?std::clamp(window()->devicePixelRatio(),1.,3.):1.;
    // The worker retains the finished frames until batch publication.
    // Bound raw allocations independently of the persistence/cache budget.
    size_t pendingBytes=0;
    constexpr size_t batchByteBudget=24u*1024u*1024u;
    for(qsizetype i=0;i<requests.size();++i){
        const auto request=actionValue(requests[i]).toObject();
        const auto id=request.value("tool").toString(),key=request.value("key").toString();
        const auto w=request.value("width").toInt(),h=request.value("height").toInt();
        if(id.isEmpty()||w<8||w>1024||h<8||h>256)continue;
        const auto settings=request.value("values").toObject();
        auto context=settings;if(!key.isEmpty())context.remove(key);
        const auto cacheKey=id+"|"+key+"|"+QString::number(w)+"x"+QString::number(h)+"|"+QString::number(batch.dpr)+"|"+QString::fromUtf8(json(context));
        if(const auto *cached=m_parameterPreviews.get(cacheKey.toStdString())){batch.results[i]=*cached;continue;}
        const auto frameBytes=4u*size_t(std::ceil(w*batch.dpr))*size_t(std::ceil(h*batch.dpr));
        if(frameBytes>batchByteBudget-pendingBytes)continue;
        pendingBytes+=frameBytes;
        batch.pending.push_back({i,cacheKey,w,h});
        batch.wire.append(QJsonObject{{"tool",id},{"key",key},{"values",settings},{"viewport",QJsonObject{{"width",w},{"height",h}}}});
    }
    batch.prepareNs=timer.nsecsElapsed();
    return batch;
}

std::vector<QVariantMap> CanvasItem::renderParameterPreviews(ParameterPreviewBatch &batch,
            const ParameterSnapshot &snapshot,bool parallelRaster,const std::atomic_bool *cancel) {
    std::vector<QVariantMap> rendered(batch.pending.size());
    const auto stopped=[&]{return cancel&&cancel->load(std::memory_order_relaxed);};
    if(!snapshot||batch.pending.empty()||stopped())return rendered;
    QElapsedTimer timer;timer.start();
    const auto sweeps=object(canvas_parameter_preview_sweeps(snapshot.get(),json(batch.wire).constData())).value("items").toArray();
    batch.pluginNs=timer.nsecsElapsed();timer.restart();
    if(size_t(sweeps.size())!=batch.pending.size()||stopped())return rendered;
    const double dpr=batch.dpr;
    canvas_work::rendererWorkers().run(batch.pending.size(),[&](size_t i){
        if(stopped())return;
        const auto &job=batch.pending[i];
        const auto sweep=sweeps.at(qsizetype(i)).toObject();
        const auto scale=sweep.value("scale").toDouble();
        if(!sweep.contains("paths")||!std::isfinite(scale)||scale<=0.)return;
        QImage image(int(std::ceil(job.w*dpr)),int(std::ceil(job.h*dpr)),QImage::Format_ARGB32_Premultiplied);
        if(image.isNull())return;
        image.setDevicePixelRatio(dpr);image.fill(Qt::transparent);
        QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.scale(scale,scale);
        const auto wire=sweep.value("contacts").toArray();
        if(!wire.isEmpty()){
            std::vector<double> data;data.reserve(size_t(wire.size()));
            for(const auto &v:wire)data.push_back(v.toDouble());
            PreparedGroup group;
            const QJsonObject packet{{"contacts",QJsonObject{{"offset",0},{"count",wire.size()}}},{"paths",QJsonArray{}}};
            if(!prepareTypedGroup(packet,nullptr,data.data(),data.size(),group,false)||
               !paintContact(&painter,group,cancel))return;
        }
        // Dynamic image primitives resolve bytes against the same
        // immutable notebook snapshot, never the active session.
        canvas_media::Cache images(8ll*1024*1024);
        const auto loadAsset=[&](qint64 id)->QByteArray{
            const auto size=canvas_parameter_preview_asset_len(snapshot.get(),uint64_t(id));
            if(!size||size>128*1024*1024)return {};
            QByteArray bytes(qsizetype(size),Qt::Uninitialized);
            if(!canvas_parameter_preview_asset_copy(snapshot.get(),uint64_t(id),reinterpret_cast<uint8_t*>(bytes.data()),size))return {};
            return bytes;
        };
        for(const auto &path:sweep.value("paths").toArray()){
            if(stopped())return;
            paintPreparedWith(&painter,preparePrimitive(path.toObject()),true,images,loadAsset,false);
        }
        painter.end();
        if(stopped())return;
        rendered[i]={{"frame",QVariant::fromValue(std::move(image))},{"scale",scale}};
    },parallelRaster);
    batch.rasterNs=timer.nsecsElapsed();
    return rendered;
}

QVariantList CanvasItem::publishParameterPreviews(ParameterPreviewBatch &batch,const std::vector<QVariantMap> &rendered) {
    for(size_t i=0;i<batch.pending.size()&&i<rendered.size();++i){
        const auto frame=rendered[i].value("frame").value<QImage>();
        if(!frame.isNull()){
            const auto bytes=size_t(frame.sizeInBytes())+sizeof(QVariantMap)+size_t(batch.pending[i].key.size())*sizeof(QChar);
            m_parameterPreviews.put(batch.pending[i].key.toStdString(),rendered[i],bytes);
        }
        batch.results[batch.pending[i].index]=rendered[i];
    }
    return batch.results;
}

QVariantList CanvasItem::parameterPreviewsImpl(const QVariantList &requests,bool parallelRaster) {
    auto batch=prepareParameterPreviews(requests);
    if(batch.pending.empty())return batch.results;
    const auto rendered=renderParameterPreviews(batch,captureParameterSnapshot(),parallelRaster);
    return publishParameterPreviews(batch,rendered);
}

bool CanvasItem::requestParameterPreviews(const QVariantList &requests) {
    if(m_previewInFlight){
        if(m_diagnosticRecording)diagnosticEvent("parameter_preview_busy",{{"requests",double(requests.size())}});
        return false;
    }
    const quint64 diagnosticGeneration=m_diagnosticRecording?m_diagnosticGeneration:0;
    const quint64 diagnosticRequest=diagnosticGeneration?++m_diagnosticPreviewRequest:0;
    if(diagnosticGeneration)diagnosticEvent("parameter_preview_request",{{"request",double(diagnosticRequest)},{"count",double(requests.size())}});
    auto batch=std::make_shared<ParameterPreviewBatch>(prepareParameterPreviews(requests));
    m_previewInFlight=true;
    const auto cancel=std::make_shared<std::atomic_bool>(false);
    m_previewCancel=cancel;
    const auto snapshot=batch->pending.empty()?ParameterSnapshot{}:captureParameterSnapshot();
    m_previewWorkers.setMaxThreadCount(1);
    m_previewWorkers.start([this,batch,snapshot,cancel,diagnosticGeneration,diagnosticRequest]{
        std::vector<QVariantMap> rendered;
        try{rendered=renderParameterPreviews(*batch,snapshot,false,cancel.get());}
        catch(...){qWarning("Parameter preview worker failed");}
        QMetaObject::invokeMethod(this,[this,batch,cancel,diagnosticGeneration,diagnosticRequest,rendered=std::move(rendered)]{
            m_previewInFlight=false;m_previewCancel.reset();
            const bool valid=!cancel->load(std::memory_order_relaxed);
            if(qEnvironmentVariableIsSet("PHENIX_PREVIEW_PROFILE")||batch->pluginNs+batch->rasterNs>100000000)
                qInfo("parameter preview: prepare=%.2fms plugin=%.2fms raster=%.2fms jobs=%zu cancelled=%d",
                    batch->prepareNs/1e6,batch->pluginNs/1e6,batch->rasterNs/1e6,batch->pending.size(),!valid);
            QElapsedTimer publishTiming;publishTiming.start();
            emit parameterPreviewsReady(valid?publishParameterPreviews(*batch,rendered):QVariantList{},valid);
            if(m_diagnosticRecording&&diagnosticGeneration==m_diagnosticGeneration)
                diagnosticEvent("parameter_preview_result",{{"request",double(diagnosticRequest)},
                    {"prepare_us",double(batch->prepareNs/1000)},{"plugin_us",double(batch->pluginNs/1000)},
                    {"raster_us",double(batch->rasterNs/1000)},{"publish_notify_us",double(publishTiming.nsecsElapsed()/1000)},
                    {"jobs",double(batch->pending.size())},{"cancelled",!valid}});
        },Qt::QueuedConnection);
    });
    return true;
}

bool CanvasItem::applyParameterValue(const QString &id,const QString &key,const QVariant &value,bool explicitEdit) {
    QElapsedTimer timing;timing.start();
    const auto next=actionValue(value);
    if(next.isNull()||next.isUndefined())return fail("Invalid tool parameter");
    if(m_drawing){
        const auto descriptor=object(canvas_menu(id.toUtf8().constData())).value("panel").toObject();
        if(!descriptor.value("values").toObject().contains(key))return fail("Unknown tool parameter");
        m_pendingParameters[id].insert(key,next.toVariant());
        return true;
    }
    const auto encoded=QJsonDocument(QJsonArray{next}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
    const auto outcome=object(canvas_set_parameter(id.toUtf8().constData(),key.toUtf8().constData(),encoded.constData()));
    const auto applyNs=timing.nsecsElapsed();timing.restart();
    if(!outcome.value("ok").toBool())return fail(outcome.value("error").toString("Invalid tool parameter"));
    if(m_usePaletteDrawingDefaults&&explicitEdit&&isPaletteForeground(id,key)){
        m_explicitForegrounds.insert(id,next.toVariant());
        QSettings().setValue("ui/explicitBrushColors",m_explicitForegrounds);
    }
    if(outcome.value("changed").toBool()){
        m_error.clear();emit errorChanged();
        if(outcome.value("refresh_scene").toBool()){
            cancel();changed();
        }else if(!m_hover.empty()){
            // Brush settings change the next hover footprint, not
            // committed geometry. Invalidate only the transient paint.
            m_hover.clear();update();
        }
        emit toolSettingsChanged();
    }
    const auto notifyNs=timing.nsecsElapsed();
    if(m_diagnosticRecording)diagnosticEvent("parameter_apply",{{"tool",id},{"key",key},{"value",next},
        {"apply_us",double(applyNs/1000)},{"notify_us",double(notifyNs/1000)},{"refresh_scene",outcome.value("refresh_scene").toBool()}});
    if(qEnvironmentVariableIsSet("PHENIX_PREVIEW_PROFILE")||applyNs+notifyNs>16000000)
        qInfo("parameter apply: %s/%s apply=%.2fms reload+notify=%.2fms scene=%d",
            qPrintable(id),qPrintable(key),applyNs/1e6,notifyNs/1e6,outcome.value("refresh_scene").toBool());
    return true;
}

QVariantMap CanvasItem::actionResult(const QString &id,const QVariant &input) {
    cancel();
    auto result=object(canvas_action_result(id.toUtf8().constData(),payload(input).constData()));
    if(result.value("ok").toBool()){
        m_error.clear();emit errorChanged();changed();emit toolSettingsChanged();
    }else if(result.isEmpty()){
        result=QJsonObject{{"ok",false},{"error","Unable to apply object edit"}};
    }
    return result.toVariantMap();
}

bool CanvasItem::action(const QString &id, const QVariant &input) {
    cancel();
    if (!canvas_action(id.toUtf8().constData(), payload(input).constData())) return fail("Tool action failed");
    m_error.clear();emit errorChanged();
    changed();
    emit toolSettingsChanged();
    return true;
}

QVariantList CanvasItem::sidebarPins() const {
    QSettings prefs;
    const auto defaults=object(canvas_tools()).value("default_shortcuts").toArray();
    const auto read=[&](const char *key){
        return QJsonDocument::fromJson(prefs.value(QString::fromLatin1(key)).toByteArray());
    };
    const auto saved=read("ui/sidebarPins");
    if(saved.isArray())return saved.array().toVariantList();
    const auto legacy=read("ui/pins");
    if(!legacy.isArray())return defaults.toVariantList();

    // The former Qt rail always replaced the construction family with
    // a representative after Erase. Materialize that visible order
    // once; future pin edits, including removing Geometry, are ordinary.
    const QString preferred="phenix.geometry.construct.line";
    const QString eraser="phenix.ink.eraser";
    QSet<QString> guides;
    QString representative;
    for(const auto &entry:m_tools){
        const auto tool=entry.toMap();
        if(!tool.value("gesture").toBool() ||
           tool.value("group").toMap().value("mode").toString()!=QStringLiteral("construct") ||
           !tool.value("surfaces").toStringList().contains("canvas.surface.sidebar"))continue;
        const auto id=tool.value("id").toString();
        guides.insert(id);
        if(representative.isEmpty()||id==preferred)representative=id;
    }
    auto pins=legacy.array().toVariantList();
    if(!representative.isEmpty()){
        pins.erase(std::remove_if(pins.begin(),pins.end(),[&](const QVariant &pin){
            return guides.contains(pin.toString());
        }),pins.end());
        const auto at=pins.indexOf(eraser);
        pins.insert(at<0?pins.size():at+1,representative);
    }
    saveSidebarPins(pins);
    return pins;
}

void CanvasItem::setPaletteDrawingDefaults(const QVariantMap &values) {
    const QColor paper(values.value("paper").toString()),pencil(values.value("pencil").toString());
    const QColor desk(values.value("pasteboard").toString());
    if(!paper.isValid()||!pencil.isValid()||!desk.isValid()||paper.alpha()!=255||pencil.alpha()!=255||desk.alpha()!=255)return;
    if(paper==m_defaultPaper&&pencil==m_defaultPencil&&desk==m_pageDesk)return;
    const auto oldDevice=devicePaperColor();
    m_defaultPaper=paper;m_defaultPencil=pencil;m_pageDesk=desk;
    queuePaletteForeground();
    syncPaperFill();
    refreshDevicePaper(oldDevice);
    repaintDocumentPaint();
}

bool CanvasItem::usePaletteForeground(const QString &tool,const QString &key) {
    if(!canUsePaletteForeground(tool,key)||m_drawing||!m_defaultPencil.isValid())return false;
    if(!applyParameterValue(tool,key,rgbList(defaultPencilOnPaper()),false))return false;
    m_explicitForegrounds.remove(tool);
    QSettings().setValue("ui/explicitBrushColors",m_explicitForegrounds);
    return true;
}

bool CanvasItem::selectNamedBrushColor(const QString &tool,const QString &key) {
    cancel();
    if(!canvas_select_named_brush_color(tool.toUtf8().constData(),key.toUtf8().constData()))return fail("Could not select named brush color");
    emit toolSettingsChanged();
    return true;
}

bool CanvasItem::isPaletteForeground(const QString &tool,const QString &key) const {
    if(key.isEmpty())return false;
    return std::any_of(m_tools.cbegin(),m_tools.cend(),[&](const QVariant &entry){
        const auto t=entry.toMap();
        return t.value("id").toString()==tool&&t.value("palette_foreground").toString()==key;
    });
}

QColor CanvasItem::defaultPencilOnPaper() const {
    const auto luminance=[](const QColor &c){
        const auto linear=[](double n){return n<=.04045?n/12.92:std::pow((n+.055)/1.055,2.4);};
        return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF());
    };
    const double paper=luminance(effectivePaper().color);
    const auto contrast=[&](const QColor &c) {
        const double ink=luminance(c);
        return (std::max(ink,paper)+.05)/(std::min(ink,paper)+.05);
    };
    if(contrast(m_defaultPencil)>=4.5)return m_defaultPencil;
    if(contrast(m_defaultPaper)>=4.5)return m_defaultPaper;
    return contrast(Qt::white)>contrast(Qt::black)?QColor(Qt::white):QColor(Qt::black);
}

void CanvasItem::applyPaletteForeground() {
    m_paletteForegroundPending=false;
    if(!m_usePaletteDrawingDefaults||!m_open||!m_defaultPencil.isValid())return;
    if(m_drawing){m_paletteForegroundDeferred=true;return;}
    m_paletteForegroundDeferred=false;
    const auto color=rgbList(defaultPencilOnPaper());
    for(const auto &entry:m_tools){
        const auto t=entry.toMap();
        const auto key=t.value("palette_foreground").toString();
        if(key.isEmpty())continue;
        const auto id=t.value("id").toString();
        const auto values=menu(id).value("panel").toMap().value("values").toMap();
        if(!values.value("color_slot").toString().isEmpty())continue;
        const auto wanted=m_explicitForegrounds.value(id,color).toList();
        if(wanted.size()==3&&values.value(key).toList()!=wanted)
            applyParameterValue(id,key,wanted,false);
    }
}

void CanvasItem::setTool(const QString &id) {
    if (id == m_tool || !(isGesture(id)||hasPointPresenter(id))) return;
    emit inlineEditCommitRequested();
    if(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible())return;
    cancel();
    if(!canvas_activate_tool(id.toUtf8().constData())){
        fail("Could not activate tool");return;
    }
    m_tool = id;
    if(m_diagnosticRecording)diagnosticEvent("tool_select",{{"tool",id}});
    updateGraphitePath({});
    emit toolChanged();
    reload();
}
