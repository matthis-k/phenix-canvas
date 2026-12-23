// Notebooks and their pages.
#include "canvas_item.h"

bool CanvasItem::open(const QUrl &url) {
    emit inlineEditCommitRequested();
    if(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible())return false;
    if(m_pageExportBusy)return fail(tr("Wait for the export before opening another notebook."));
    if(m_diagnosticRecording)return fail("Stop diagnostic recording before switching notebooks");
    if (!url.isLocalFile()) return fail("A local notebook path is required");
    cancel();
    if(m_open && !save()) return false;
    const auto path=QFileInfo(url.toLocalFile()).absoluteFilePath();
    const auto paper=newPaperColor();
    const auto filename=path.toUtf8();
    const bool opened=paper.isValid()?canvas_open_with_paper(filename.constData(),paper.red(),paper.green(),paper.blue()):canvas_open(filename.constData());
    if(!opened)return fail("Could not open notebook");
    // Compact analytic contacts are shared by both native backends.
    if(!canvas_contact_rendering(true))return fail("Could not configure renderer");
    qInfo("Canvas contact renderer: %s",m_hybrid?"GPU":"CPU");
    m_save.stop();
    m_open = true;
    refreshDocumentPaint();
    cancelParameterPreviews();m_parameterPreviews.clear();
    // View state is a local presentation preference, not a document
    // edit or an undo entry. Separate notebooks retain separate views.
    m_notebookPath=path;
    ++m_notebookGeneration;
    m_pagePreviews.clear();m_previewRevisions.clear();
    m_notebookViewKey="notebookView/"+QString::fromLatin1(QCryptographicHash::hash(QDir::cleanPath(path).toUtf8(),QCryptographicHash::Sha256).toHex());
    refreshPages();
    restorePageView();
    canvas_input_precision(m_precision);
    // Explicit reference tools own construction intent. Start each
    // editor in normal interaction mode; no persisted global toggle.
    if(!canvas_set_quick_draw(m_quickDraw)||!canvas_interaction_profile(false))return fail("Could not initialize interaction mode");
    const auto catalog = object(canvas_tools());
    m_tools = catalog.value("tools").toArray().toVariantList();
    emit toolsChanged();
    if (!m_profileLoaded) {
        const auto saved=QSettings().value("input/profile").toByteArray();
        if (saved.isEmpty() || !installBindings(QJsonDocument::fromJson(saved).array()))
            installBindings(InputAdapter::defaults());
        m_profileLoaded=true;
    }
    m_input.reset();
    if (!isGesture(m_tool)) {
        m_tool.clear();
        for (const auto &id : catalog.value("default_shortcuts").toArray()) {
            if (isGesture(id.toString())) { m_tool=id.toString(); break; }
        }
        if (m_tool.isEmpty()) for (const auto &t : m_tools) {
            const auto map = t.toMap();
            if (map.value("gesture").toBool()) { m_tool = map.value("id").toString(); break; }
        }
        emit toolChanged();
    }
    if(!m_tool.isEmpty()&&!canvas_activate_tool(m_tool.toUtf8().constData()))return fail("Could not restore active tool");
    applyPaletteForeground();
    resetPageScene();
    reload(true);
    repaintDocumentPaint();
    emit toolSettingsChanged();
    const bool ok=save();
    if(ok)rememberNotebook(path);
    emit notebookChanged();
    emit notebookLibraryChanged();
    emit savedDestinationsChanged();
    return ok;
}

QVariantList CanvasItem::recentNotebooks() const {
    QVariantList result;
    const auto paths=QSettings().value("ui/recentNotebooks").toStringList();
    for(const auto &path:paths){
        if(path==m_notebookPath||!QFileInfo(path).isFile())continue;
        auto entry=notebookEntry(path);
        entry.insert("canForget",!entry.value("managed").toBool());
        result.push_back(entry);
    }
    return result;
}

QVariantList CanvasItem::availableNotebooks() const {
    auto result=recentNotebooks();
    QSet<QString> seen{m_notebookPath};
    for(const auto &entry:result)
        seen.insert(entry.toMap().value("path").toUrl().toLocalFile());

    const QString defaultPath=defaultNotebookPath();
    auto append=[&](const QString &path){
        if(seen.contains(path))return;
        seen.insert(path);
        result.push_back(notebookEntry(path));
    };
    if(QFileInfo(defaultPath).isFile())append(defaultPath);
    const QDir folder(QFileInfo(defaultPath).absolutePath()+"/notebooks");
    for(const auto &entry:folder.entryInfoList({"*.canvas"},QDir::Files|QDir::Readable,QDir::Name|QDir::IgnoreCase))
        append(entry.absoluteFilePath());
    return result;
}

QVariantMap CanvasItem::notebookEntry(const QString &path) const {
    const QFileInfo file(path);
    const QFileInfo defaultFile(defaultNotebookPath());
    const bool isDefault=path==defaultFile.absoluteFilePath();
    const bool isManaged=isDefault||file.absolutePath()==defaultFile.absolutePath()+"/notebooks";
    return {{"name",isDefault?tr("My notebook"):file.completeBaseName()},
            {"path",QUrl::fromLocalFile(path)},
            {"folder",QUrl::fromLocalFile(file.absolutePath())},
            {"managed",isManaged},
            {"location",isManaged?tr("In Canvas"):QDir::toNativeSeparators(file.absolutePath())}};
}

bool CanvasItem::forgetRecentNotebook(const QUrl &url) {
    if(!url.isLocalFile())return false;
    const auto path=url.toLocalFile();
    if(path==m_notebookPath||notebookEntry(path).value("managed").toBool())return false;
    QSettings prefs;
    auto paths=prefs.value("ui/recentNotebooks").toStringList();
    if(!paths.removeAll(path))return false;
    prefs.setValue("ui/recentNotebooks",paths);
    emit notebookLibraryChanged();
    return true;
}

bool CanvasItem::createNotebook(const QString &title) {
    const auto name=title.trimmed();
    const QString invalid=QStringLiteral("/\\:*?\"<>|");
    if(name.isEmpty()||name.size()>80||name=="."||name==".."||
        std::any_of(name.begin(),name.end(),[&](QChar c){return c.unicode()<32||invalid.contains(c);}))
        return fail(tr("Choose a notebook name without path punctuation"));
    const auto folder=QFileInfo(defaultNotebookPath()).absolutePath()+"/notebooks";
    if(!QDir().mkpath(folder))return fail(tr("Could not create the notebooks folder"));
    const auto path=QDir(folder).filePath(name+".canvas");
    if(QFileInfo::exists(path))return fail(tr("A notebook with this name already exists"));
    return open(QUrl::fromLocalFile(path));
}

void CanvasItem::rememberNotebook(const QString &path) {
    QSettings prefs;
    auto paths=prefs.value("ui/recentNotebooks").toStringList();
    paths.removeAll(path);paths.prepend(path);
    while(paths.size()>8)paths.removeLast();
    prefs.setValue("ui/recentNotebooks",paths);
}

bool CanvasItem::renameNotebookPage(const QString &id,const QString &requested) {
    const auto title=requested.trimmed();
    const auto pages=m_pages.value("pages").toList();
    if(!m_open||title.size()>80||!std::any_of(pages.begin(),pages.end(),[&](const auto &p){return p.toMap().value("id")==id;}))return false;
    QSettings prefs;
    const auto key=m_notebookViewKey+"/title/"+id;
    if(title.isEmpty())prefs.remove(key);else prefs.setValue(key,title);
    refreshPages();
    return true;
}

bool CanvasItem::setNotebookPageBookmarked(const QString &id,bool bookmarked) {
    auto pages=m_pages.value("pages").toList();
    const auto it=std::find_if(pages.begin(),pages.end(),[&](const auto &p){return p.toMap().value("id")==id;});
    if(!m_open||m_diagnosticRecording||it==pages.end())return false;
    auto page=it->toMap();
    if(page.value("bookmarked").toBool()==bookmarked)return true;
    QSettings prefs;
    const auto key=m_notebookViewKey+"/bookmarks";
    auto ids=prefs.value(key).toStringList();
    ids.removeAll(id);
    if(bookmarked)ids.append(id);
    if(ids.isEmpty())prefs.remove(key);else prefs.setValue(key,ids);
    page["bookmarked"]=bookmarked;
    *it=page;
    m_pages["pages"]=pages;
    emit notebookPagesChanged();
    return true;
}

bool CanvasItem::fitNotebookPage(QRectF unobscured,bool widthOnly) {
    if(!m_open||!isEnabled()||m_drawing||m_navigating||m_tablet||m_touchContacts||
       m_diagnosticRecording||m_fileImportBusy||m_pageExportBusy)return false;
    constexpr qreal gutter=16.;
    if(!fitPageView(unobscured.intersected(boundingRect()).adjusted(gutter,gutter,-gutter,-gutter),
                    widthOnly,100.))return false;
    clearHover();
    reload();
    savePageView();
    return true;
}

bool CanvasItem::turnNotebookPage(int delta,bool offerNewPage) {
    if((delta!=1&&delta!=-1)||m_drawing||m_navigating||
       m_tablet||m_diagnosticRecording||m_pageExportBusy||m_fileImportBusy)return false;
    const auto active=m_pages.value("active");
    const auto pages=m_pages.value("pages").toList();
    for(qsizetype i=0;i<pages.size();++i){
        if(pages[i].toMap().value("id")!=active)continue;
        auto next=i+delta;
        while(next>=0&&next<pages.size()&&pages[next].toMap().value("hidden").toBool())next+=delta;
        if(next<0)return false;
        if(next>=pages.size()){
            if(offerNewPage)emit notebookAddPageRequested();
            return false;
        }
        return selectNotebookPage(pages[next].toMap().value("id").toString());
    }
    return false;
}

bool CanvasItem::addNotebookPage(QVariantMap options) {
    options["action"]="append";
    const auto paper=newPaperColor();
    if(paper.isValid())options["default_paper"]=rgbList(paper);
    return changeNotebookPage(options);
}

bool CanvasItem::insertNotebookPage(QVariantMap options) {
    options["action"]="insert";
    options["after"]=m_pages.value("active");
    const auto paper=newPaperColor();
    if(paper.isValid())options["default_paper"]=rgbList(paper);
    return changeNotebookPage(options);
}

bool CanvasItem::duplicateNotebookPage(const QString &source) {
    const auto title=pageTitle(source);
    if(!changeNotebookPage({{"action","duplicate"},{"id",source}}))return false;
    if(!title.isEmpty())
        renameNotebookPage(m_pages.value("active").toString(),tr("%1 (copy)").arg(title.left(65)).left(80));
    return true;
}

QStringList CanvasItem::pageIds()const {
    QStringList ids;
    for(const auto &page:m_pages.value("pages").toList())ids.push_back(page.toMap().value("id").toString());
    return ids;
}

bool CanvasItem::moveNotebookPages(const QStringList &ids,const QString &before) {
    if(!m_open||m_drawing||m_navigating||m_diagnosticRecording)return false;
    if(!applyPageAction({{"action","move"},{"ids",ids},{"before",before.isEmpty()?QVariant():QVariant(before)}}))return false;
    refreshPages();
    return true;
}

bool CanvasItem::setNotebookPagesHidden(const QStringList &ids,bool hidden) {
    if(!m_open||m_drawing||m_navigating||m_diagnosticRecording)return false;
    bool ok=true;
    for(const auto &id:ids)ok&=applyPageAction({{"action","layout"},{"id",id},{"hidden",hidden}});
    refreshPages();
    return ok;
}

QString CanvasItem::pageStore(const QString &name) {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/pages-"+name+".canvas";
}

// Titles and bookmarks belong to this device, not to the file.
bool CanvasItem::storePages(const QStringList &ids,const QString &name) {
    emit inlineEditCommitRequested();
    if(!m_open||m_drawing||m_navigating||m_diagnosticRecording||ids.isEmpty())return false;
    const auto path=pageStore(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    for(const char *suffix:{"","-wal","-shm"})QFile::remove(path+QLatin1String(suffix));
    drainAutosave();
    QStringList ordered,titles;
    for(const auto &id:pageIds())if(ids.contains(id)){ordered.push_back(id);titles.push_back(pageTitle(id));}
    if(!applyPageAction({{"action","copy"},{"ids",ordered},{"path",path}}))return false;
    QSettings().setValue("pages/"+name,titles);
    return true;
}

bool CanvasItem::insertStoredPages(const QString &name,const QString &before) {
    const auto path=pageStore(name);
    if(!QFileInfo::exists(path))return false;
    if(!changeNotebookPage({{"action","import_staged"},{"staged",path},{"notebook",m_notebookPath},
        {"id",m_pages.value("active")},{"before",before.isEmpty()?QVariant():QVariant(before)}}))return false;
    // The first new page is open now; the others follow it.
    const auto ids=pageIds();
    auto at=ids.indexOf(m_pages.value("active").toString());
    QSettings preferences;
    for(const auto &title:preferences.value("pages/"+name).toStringList()){
        if(at>=ids.size())break;
        if(!title.isEmpty())preferences.setValue(m_notebookViewKey+"/title/"+ids[at],title);
        ++at;
    }
    refreshPages();
    return true;
}

bool CanvasItem::copyNotebookPages(const QStringList &ids) {
    if(!storePages(ids,"copied"))return false;
    emit notebookPagesChanged();
    return true;
}

bool CanvasItem::pasteNotebookPages(const QString &after) {
    return insertStoredPages("copied",pageIds().value(pageIds().indexOf(after)+1));
}

bool CanvasItem::removeNotebookPages(const QStringList &ids) {
    const auto order=pageIds();
    if(ids.isEmpty()||std::all_of(order.begin(),order.end(),[&](const auto &id){return ids.contains(id);}))
        return fail(tr("A notebook needs at least one page."));
    if(!storePages(ids,"removed"))return false;
    RemovedPages removed{m_notebookGeneration};
    const auto first=std::find_if(order.begin(),order.end(),[&](const auto &id){return ids.contains(id);});
    const auto next=std::find_if(first,order.end(),[&](const auto &id){return !ids.contains(id);});
    if(next!=order.end())removed.before=*next;
    const QVariantMap action{{"action","remove"},{"ids",ids}};
    if(ids.contains(m_pages.value("active").toString())){
        if(!changeNotebookPage(action))return false;
    }else{
        if(!applyPageAction(action))return false;
        refreshPages();
    }
    QSettings preferences;
    for(const auto &id:ids){
        setNotebookPageBookmarked(id,false);
        preferences.remove(m_notebookViewKey+"/title/"+id);
        preferences.remove(m_notebookViewKey+"/page-"+id);
    }
    m_removedPages=removed;
    emit notebookPagesRemoved(int(ids.size()));
    return true;
}

bool CanvasItem::restoreNotebookPages() {
    if(m_removedPages.notebook!=m_notebookGeneration)return false;
    const auto before=pageIds().contains(m_removedPages.before)?m_removedPages.before:QString();
    if(!insertStoredPages("removed",before))return false;
    m_removedPages={};
    return true;
}

bool CanvasItem::setNotebookPageSize(QVariantMap options) {
    options["action"]="layout";
    const bool wasInfinite=m_sheet.isEmpty();
    if(!applyPageAction(options))return false;
    invalidatePagePreview();
    refreshPages();
    if(wasInfinite&&!m_sheet.isEmpty())fitPageView();
    reload();repaintDocumentPaint();queueDocumentSave();return true;
}

bool CanvasItem::setPaperStyle(const QVariantMap &values) {
    auto next=canvas_paper::Style::fromPreferences(values);
    if(!values.contains("ink"))next.ink=m_paper.ink;
    const QColor requested(values.value("color").toString());
    const bool custom=values.value("customColor").toBool()&&requested.isValid()&&requested.alpha()==255;
    if(next==m_paper&&custom==m_customDevicePaper)return true;
    const auto oldDevice=devicePaperColor();
    const bool changedGrid=next.pattern!=m_paper.pattern||next.x!=m_paper.x||next.y!=m_paper.y||next.ink!=m_paper.ink;
    if(m_open&&changedGrid&&!applyPageAction({{"action","layout"},{"pattern",int(next.pattern)},{"x",next.x},{"y",next.y},
        {"ink",next.ink.isValid()?QVariant(rgbList(next.ink)):QVariant()}}))return false;
    m_paper=next;m_customDevicePaper=custom;
    invalidatePagePreview();
    refreshDevicePaper(oldDevice);
    emit paperStyleChanged();
    queuePaletteForeground();
    syncPaperFill();
    if(m_open&&changedGrid){m_hover.clear();refreshPages();emit toolSettingsChanged();}
    else emit notebookPagesChanged();
    repaintDocumentPaint();return true;
}

bool CanvasItem::setDocumentPaint(const QVariantMap &catalog) {
    cancel();
    if(!canvas_set_document_paint(payload(catalog).constData()))return fail("Could not save document palette");
    const bool paint=refreshDocumentPaint();
    changed();
    if(paint)repaintDocumentPaint();
    emit toolSettingsChanged();
    return true;
}

void CanvasItem::refreshPages() {
    m_pages=object(canvas_notebook_pages()).toVariantMap();
    const auto pages=m_pages.value("pages").toList();
    const auto id=m_pages.value("active").toString();
    m_sheet={};
    for(const auto &entry:pages){
        const auto page=entry.toMap();
        if(page.value("id").toString()!=id)continue;
        const double w=page.value("width_mm").toDouble(),h=page.value("height_mm").toDouble();
        if(w>0.&&h>0.)m_sheet=QRectF(0.,0.,w*UnitsPerMillimetre,h*UnitsPerMillimetre);
        m_paper.pattern=canvas_paper::Pattern(page.value("pattern").toInt());
        m_paper.x=page.value("x").toDouble();
        m_paper.y=page.value("y").toDouble();
        m_paper.ink=canvas_paper::Style::rgb(page.value("ink"));
        break;
    }
    syncPaperFill();
    auto catalog=m_pages.value("pages").toList();
    const auto bookmarks=QSettings().value(m_notebookViewKey+"/bookmarks").toStringList();
    const QSet<QString> bookmarked(bookmarks.cbegin(),bookmarks.cend());
    for(auto &entry:catalog){
        auto page=entry.toMap();
        const auto id=page.value("id").toString();
        page["title"]=pageTitle(id);
        page["bookmarked"]=bookmarked.contains(id);
        entry=page;
    }
    m_pages["pages"]=catalog;
    emit paperStyleChanged();
    emit notebookPagesChanged();
}

void CanvasItem::savePageView() {
    if(!m_viewPreference.isEmpty()&&!m_view.isEmpty()){
        QSettings preferences;
        const auto encoded=json(m_view);
        if(preferences.value(m_viewPreference).toByteArray()!=encoded){
            preferences.setValue(m_viewPreference,encoded);
            preferences.sync();
        }
    }
}

void CanvasItem::restorePageView() {
    const auto id=m_pages.value("active").toString();
    m_viewPreference=m_notebookViewKey+"/page-"+id;
    QSettings preferences;
    const auto raw=preferences.value(m_viewPreference,id=="1"?preferences.value(m_notebookViewKey):QVariant()).toByteArray();
    if(!raw.isEmpty()&&canvas_view(raw.constData()))return;
    fitPageView();
}

bool CanvasItem::fitPageView(const QRectF &region,bool widthOnly,double maxScale) {
    if(m_sheet.isEmpty()||region.isEmpty()||!qIsFinite(region.x())||!qIsFinite(region.y())||
       !qIsFinite(region.width())||!qIsFinite(region.height()))return false;
    const double wide=region.width()/m_sheet.width(),tall=region.height()/m_sheet.height();
    const double scale=std::clamp(widthOnly?wide:std::min(wide,tall),.01,maxScale);
    const auto top=region.center().y()-m_sheet.height()*scale/2.;
    const QPointF offset(region.center().x()-m_sheet.width()*scale/2.,
                         widthOnly?std::max(region.top(),top):top);
    return canvas_view(json(QJsonObject{{"offset",QJsonObject{{"x",offset.x()},{"y",offset.y()}}},{"scale",scale}}).constData());
}

bool CanvasItem::applyPageAction(const QVariantMap &options) {
    if(m_pageExportBusy)return fail(tr("Wait for the export before changing pages."));
    cancel();
    if(!canvas_notebook_page_action(payload(options).constData()))return fail(nativeGestureError("Could not change notebook page","Invalid page operation"));
    return true;
}

bool CanvasItem::changeNotebookPage(const QVariantMap &options) {
    emit inlineEditCommitRequested();
    if(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible())return false;
    if(m_diagnosticRecording)return fail("Stop diagnostic recording before changing pages");
    if(!m_open || m_navigating)return false;
    const bool saving=m_autosaveRunning||m_save.isActive();
    drainAutosave();
    if(!applyPageAction(options)){
        if(saving)m_save.start();
        return false;
    }
    savePageView();
    setNotebookStatus(tr("Saved on this device"));
    m_save.stop();
    m_input.reset();m_navCount=0;
    m_touchContacts=false;m_touchBlocked=false;m_pageSwipe.reset();
    cancelParameterPreviews();m_parameterPreviews.clear();
    m_precision=1.;canvas_input_precision(m_precision);
    refreshPages();restorePageView();refreshDocumentPaint();
    applyPaletteForeground();
    resetPageScene();reload(true);repaintDocumentPaint();
    emit toolSettingsChanged();
    return true;
}

QColor CanvasItem::newPaperColor() const {
    if(!m_usePaletteDrawingDefaults)return {};
    const auto saved=QJsonDocument::fromJson(QSettings().value("ui/paperStyle").toString().toUtf8()).object();
    if(saved.value("customColor").toBool()){
        const QColor manual(saved.value("color").toString());
        if(manual.isValid()&&manual.alpha()==255)return manual;
    }
    // An unset document paper follows the current device palette. Do not
    // write the resolved RGB into the notebook just because it was created.
    return {};
}

void CanvasItem::refreshDevicePaper(const QColor &previous) {
    if(previous==devicePaperColor())return;
    ++m_paperAppearanceRevision;
    m_pagePreviews.clear();
    // Stale workers have distinct keys and cannot populate the new cache.
    m_pagePreviewPending.clear();
    emit paperAppearanceChanged();
    emit paperStyleChanged();
    emit devicePaperChanged();
}

void CanvasItem::syncPaperFill() {
    setFillColor(m_sheet.isEmpty()?effectivePaper().color:pageDeskColor());
    const auto color=devicePaperColor();
    if(m_open&&canvas_set_fallback_paper(color.red(),color.green(),color.blue())&&!m_documentPaper.isValid()){
        m_hover.clear();
        QTimer::singleShot(0,this,[this]{if(m_open&&!m_drawing)reload();});
    }
}

bool CanvasItem::refreshDocumentPaint() {
    const auto data=object(canvas_document_paint());
    const auto next=data.toVariantMap();
    if(next==m_documentPaint)return false;
    const auto rgb=data.value("paper_rgb").toArray();
    m_documentPaper=rgb.size()==3?QColor(rgb[0].toInt(),rgb[1].toInt(),rgb[2].toInt()):QColor();
    m_documentPaint=next;
    queuePaletteForeground();
    syncPaperFill();
    update();
    emit documentPaintChanged();
    emit paperAppearanceChanged();
    return true;
}

void CanvasItem::resetPageScene() {
    ++m_pageEpoch;
    m_zoomSettle.stop();m_preloadIdle.stop();
    m_rasterInteractive=false;
    m_preparedGroups.clear();
    m_pageImage={};
    m_order = {};m_sceneBounds.reset();m_sceneSlots.clear();
    m_liveIds = {};m_sceneWireRevision.clear();
    m_images.clear();
}

void CanvasItem::invalidatePagePreview() {
    const auto id=m_pages.value("active").toString();
    m_pagePreviews.remove(pagePreviewKey(id));
    ++m_previewRevisions[id];
    ++m_viewportRevision;
}

QVariantList CanvasItem::clipboardObjectChoices(const QString &tool,QPointF at) const {
    if(!m_open||tool.isEmpty())return {};
    const auto data=object(canvas_touch_context_menu(tool.toUtf8().constData(),at.x(),at.y()));
    QVariantList choices;
    for(const auto &section:data.value("sections").toArray()){
        const auto part=section.toObject();
        for(const auto &value:part.value("menu").toObject().value("choices").toArray()){
            auto row=value.toObject().toVariantMap();
            if(row.value("input").toMap().value("context").toString()!="paste")continue;
            row["clipboardTool"]=part.value("tool").toString();
            choices.append(row);
        }
    }
    return choices;
}

QVariantList CanvasItem::frameRows(const QString &typeId) const {
    if(!m_open || typeId.isEmpty() || typeId.size()>96)return {};
    auto *raw=canvas_frame_rows(typeId.toUtf8().constData());
    if(!raw)return {};
    const auto snapshot=QJsonDocument::fromJson(raw).array();
    canvas_free_string(raw);
    QVariantList rows;
    const auto context=extensionContextKey();
    for(const auto &value:snapshot){
        auto row=value.toObject().toVariantMap();
        row.insert(QStringLiteral("context"),context);
        rows.append(row);
    }
    return rows;
}
