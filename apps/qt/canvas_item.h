#pragma once
#include "prepared_scene.h"
#include "canvas_build_revision.h"
#include "canvas_paper.h"
#include "file_import.h"
#include "canvas_app.h"
#include <array>
#include "media_cache.h"
#include "page_export.h"
#include "tile_cache.h"
#include "input_adapter.h"
#include "gesture_session.h"
#include "page_swipe.h"
#include "zoom_landmarks.h"
#include <functional>
#include <QtMath>
#include <QFocusEvent>
#include <QNativeGestureEvent>
#include <QSettings>
#include <QtQuick/QQuickPaintedItem>
#include <QtQuick/QQuickWindow>
#include <QtQml/QQmlApplicationEngine>
#include <QtQml/QJSValue>
#include <QtQml/qqmlregistration.h>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QHoverEvent>
#include <QTabletEvent>
#include <QWheelEvent>
#include <QTouchEvent>
#include <QPointer>
#include <QPolygonF>
#include <QLineF>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDir>
#include <QDebug>
#include <cstdio>
#include <cstring>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QTextStream>
#include <vector>
#include <memory>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QThreadPool>
#include <QHash>
#include <QCache>
#include <QSet>
#include <QImage>
#include <QImageReader>
#include <QBuffer>
#include <atomic>
#include <QCryptographicHash>
#include <QMimeDatabase>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#else
#include <QPdfDocument>
#endif
#include <QPdfWriter>
#include <QUrl>
#include <QVariant>
#include <algorithm>
#include <utility>
#include <iterator>
#include <cmath>

namespace canvas_detail {
// Qt tilt uses degrees projected onto each axis. Android Qt 6.10
// forwards zeroes instead; recover the original platform inclination and
// orientation by exact device ID and event time, without injecting events.
inline void tabletTilt(const QTabletEvent &event,CanvasPointerSample &sample){
    double inclination=0.,azimuth=0.;
    bool available=false,direction=false;
    const auto *device=event.pointingDevice();
    const auto capabilities=device->capabilities();
    const double x=event.xTilt(),y=event.yTilt();
    if(std::isfinite(x)&&std::isfinite(y)&&
        (x!=0.||y!=0.||(capabilities.testFlag(QInputDevice::Capability::XTilt)&&capabilities.testFlag(QInputDevice::Capability::YTilt)))){
        const double tx=std::tan(std::clamp(x,-89.999,89.999)*3.14159265358979323846/180.);
        const double ty=std::tan(std::clamp(y,-89.999,89.999)*3.14159265358979323846/180.);
        inclination=std::atan(std::hypot(tx,ty));azimuth=std::atan2(tx,-ty);
        available=true;direction=inclination>1e-6;
    }
#ifdef Q_OS_ANDROID
    // Android device id is carried in Qt's tablet uniqueId, not systemId.
    // Always consume a matched record, including when a newer Qt provides
    // native tilt. Do not retain or reuse metadata from another event.
    if(device->uniqueId().isValid()){
        const auto packed=QJniObject::callStaticMethod<jlong>(
            "dev/phenix/canvas/qtpreview/CanvasActivity","takeTilt","(JJ)J",
            jlong(device->uniqueId().numericId()),jlong(event.timestamp()));
        // Some Android Qt builds advertise tilt capability but still return
        // zero on both axes. Prefer a matched native record in that case;
        // retain real nonzero Qt tilt when the bridge supplies it.
        if((!available||(x==0.&&y==0.))&&packed!=jlong(-1)){
            const auto bits=quint64(packed);
            const quint32 a=quint32(bits>>32),b=quint32(bits);
            float tilt=0.f,orientation=0.f;
            std::memcpy(&tilt,&a,sizeof(float));std::memcpy(&orientation,&b,sizeof(float));
            if(std::isfinite(tilt)&&tilt>=0.f&&tilt<=3.14159265358979323846/2.+1e-6){
                inclination=std::min(double(tilt),3.14159265358979323846/2.);
                azimuth=orientation;available=true;
                direction=inclination>1e-6&&std::isfinite(azimuth)&&std::abs(azimuth)<=3.14159265358979323846+1e-6;
            }
        }
    }
#endif
    if(available){sample.flags|=CANVAS_SAMPLE_TILT;sample.inclination=inclination;}
    if(direction){sample.flags|=CANVAS_SAMPLE_AZIMUTH;sample.azimuth=std::clamp(azimuth,-3.14159265358979323846,3.14159265358979323846);}
}
inline QJsonObject object(char *raw) {
    if (!raw) return {};
    const QByteArray bytes(raw);
    canvas_free_string(raw);
    return QJsonDocument::fromJson(bytes).object();
}
inline QByteArray json(const QJsonArray &value) { return QJsonDocument(value).toJson(QJsonDocument::Compact); }
inline QByteArray json(const QJsonObject &value) { return QJsonDocument(value).toJson(QJsonDocument::Compact); }
inline QJsonValue actionValue(const QVariant &value) {
    // QML object literals passed to a QVariant parameter can arrive as
    // QJSValue. QJsonValue::fromVariant alone silently converts them to null.
    if(value.metaType()==QMetaType::fromType<QJSValue>())
        return actionValue(value.value<QJSValue>().toVariant());
    if(value.metaType()==QMetaType::fromType<QVariantMap>()){
        QJsonObject result;
        const auto map=value.toMap();
        for(auto it=map.cbegin();it!=map.cend();++it)result.insert(it.key(),actionValue(it.value()));
        return result;
    }
    if(value.metaType()==QMetaType::fromType<QVariantList>()){
        QJsonArray result;
        for(const auto &item:value.toList())result.append(actionValue(item));
        return result;
    }
    return QJsonValue::fromVariant(value);
}
inline QByteArray payload(const QVariant &value) {
    return json(QJsonArray{actionValue(value)}).mid(1).chopped(1);
}
inline QTransform viewTransform(const QJsonObject &v) {
    const auto offset = v.value("offset").toObject();
    const auto scale = v.value("scale").toDouble(1.0);
    const auto angle=v.value("rotation").toDouble();
    if(angle==0.)return {scale,0,0,scale,offset.value("x").toDouble(),offset.value("y").toDouble()};
    const double c=std::cos(angle)*scale,s=std::sin(angle)*scale;
    return {c,s,-s,c,offset.value("x").toDouble(),offset.value("y").toDouble()};
}
// A camera's uniform scale is the length of its transformed unit axis,
// not its horizontal projection. This remains positive at quarter turns.
inline double cameraScale(const QTransform &t){return std::hypot(t.m11(),t.m12());}
inline QJsonObject sample(QPointF pos, double pressure, quint64 time) {
    return {{"position", QJsonObject{{"x", pos.x()}, {"y", pos.y()}}},
            {"pressure", std::clamp(pressure, 0.0, 1.0)}, {"time_ms", qint64(time)}};
}
using GeometryPacket=std::unique_ptr<CanvasGeometryPacket,decltype(&canvas_geometry_free)>;
inline QJsonObject packetMetadata(const CanvasGeometryPacket *packet){
    const auto *text=canvas_geometry_metadata(packet);
    return text?QJsonDocument::fromJson(QByteArray::fromRawData(text,qsizetype(std::strlen(text)))).object():QJsonObject();
}
inline CanvasPointerSample pointerSample(QPointF pos,double pressure,quint64 time){
    CanvasPointerSample out{};
    out.x=pos.x();out.y=pos.y();out.pressure=std::clamp(pressure,0.,1.);
    out.flags=CANVAS_SAMPLE_TIME;out.time_ms=double(time);return out;
}
inline CanvasPointerSample typedSample(const QJsonObject &s){
    CanvasPointerSample out{};
    const auto position=s.value("position").toObject();
    out.x=position.value("x").toDouble();out.y=position.value("y").toDouble();
    out.pressure=s.value("pressure").toDouble();
    const auto tilt=s.value("tilt");
    if(tilt.isObject()){
        out.flags|=CANVAS_SAMPLE_TILT;const auto t=tilt.toObject();
        out.inclination=t.value("inclination").toDouble();
        if(t.value("azimuth").isDouble()){out.flags|=CANVAS_SAMPLE_AZIMUTH;out.azimuth=t.value("azimuth").toDouble();}
    }
    if(s.value("time_ms").isDouble()){out.flags|=CANVAS_SAMPLE_TIME;out.time_ms=s.value("time_ms").toDouble();}
    if(s.value("input_speed").isDouble()){out.flags|=CANVAS_SAMPLE_SPEED;out.input_speed=s.value("input_speed").toDouble();}
    return out;
}
}

using namespace canvas_detail;

class CanvasItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(CanvasSurface)
    Q_PROPERTY(QVariantMap documentPaint READ documentPaint NOTIFY documentPaintChanged)
    Q_PROPERTY(QVariantMap paletteDrawingDefaults READ paletteDrawingDefaults WRITE setPaletteDrawingDefaults)
    Q_PROPERTY(QQuickItem* inputExclusion READ inputExclusion WRITE setInputExclusion)
    Q_PROPERTY(QQuickItem* secondaryInputExclusion READ secondaryInputExclusion WRITE setSecondaryInputExclusion)
    Q_PROPERTY(QString toolPopupCapability READ toolPopupCapability WRITE setToolPopupCapability)
    Q_PROPERTY(QJSValue extensionInputHitTest READ extensionInputHitTest WRITE setExtensionInputHitTest)
    Q_PROPERTY(QJSValue extensionPasteHandler READ extensionPasteHandler WRITE setExtensionPasteHandler)
    Q_PROPERTY(QJSValue extensionContextProvider READ extensionContextProvider WRITE setExtensionContextProvider)
    Q_PROPERTY(QJSValue extensionDestinationHandler READ extensionDestinationHandler WRITE setExtensionDestinationHandler)
    Q_PROPERTY(QQuickItem* auxiliaryInputExclusion READ auxiliaryInputExclusion WRITE setAuxiliaryInputExclusion)
    Q_PROPERTY(QVariantList tools READ tools NOTIFY toolsChanged)
    Q_PROPERTY(QString tool READ tool WRITE setTool NOTIFY toolChanged)
    Q_PROPERTY(QVariantMap interaction READ interaction NOTIFY interactionChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyAvailabilityChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyAvailabilityChanged)
    Q_PROPERTY(QVariantList documentToItem READ documentToItem NOTIFY documentToItemChanged)
    Q_PROPERTY(QString inlineHiddenObject READ inlineHiddenObject WRITE setInlineHiddenObject)
    Q_PROPERTY(QQuickItem* inlineInputExclusion READ inlineInputExclusion WRITE setInlineInputExclusion)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool quickDraw READ quickDraw WRITE setQuickDraw NOTIFY quickDrawChanged)
    Q_PROPERTY(bool fingerDraw READ fingerDraw WRITE setFingerDraw NOTIFY fingerDrawChanged)
    Q_PROPERTY(bool threeFingerPageSwipe READ threeFingerPageSwipe WRITE setThreeFingerPageSwipe NOTIFY threeFingerPageSwipeChanged)
    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
    Q_PROPERTY(double viewScale READ viewScale NOTIFY viewScaleChanged)
    Q_PROPERTY(bool snapViewZoom READ snapViewZoom WRITE setSnapViewZoom NOTIFY snapViewZoomChanged)
    Q_PROPERTY(bool snapViewPan READ snapViewPan WRITE setSnapViewPan NOTIFY snapViewPanChanged)
    Q_PROPERTY(QVariantList viewPanGuides READ viewPanGuides NOTIFY viewPanGuidesChanged)
    Q_PROPERTY(bool viewZoomGestureActive READ viewZoomGestureActive NOTIFY viewZoomGestureChanged)
    Q_PROPERTY(QPointF viewZoomGestureCenter READ viewZoomGestureCenter NOTIFY viewZoomGestureChanged)
    Q_PROPERTY(double viewGuideRadius READ viewGuideRadius NOTIFY viewZoomGestureChanged)
    Q_PROPERTY(double viewGuideAngle READ viewGuideAngle NOTIFY viewZoomGestureChanged)
    Q_PROPERTY(bool viewZoomSnapLatched READ viewZoomSnapLatched NOTIFY viewZoomGestureChanged)
    Q_PROPERTY(QVariantList viewZoomGuides READ viewZoomGuides CONSTANT)
    Q_PROPERTY(bool rotationEnabled READ rotationEnabled WRITE setRotationEnabled NOTIFY rotationEnabledChanged)
    Q_PROPERTY(bool zoomEnabled READ zoomEnabled WRITE setZoomEnabled NOTIFY zoomEnabledChanged)
    Q_PROPERTY(bool snapViewRotation READ snapViewRotation WRITE setSnapViewRotation NOTIFY snapViewRotationChanged)
    Q_PROPERTY(double viewRotation READ viewRotation NOTIFY viewRotationChanged)
    Q_PROPERTY(bool viewRotationGestureActive READ viewRotationGestureActive NOTIFY viewRotationGestureChanged)
    Q_PROPERTY(QPointF viewRotationGestureCenter READ viewRotationGestureCenter NOTIFY viewRotationGestureChanged)
    Q_PROPERTY(double viewRotationGestureStart READ viewRotationGestureStart NOTIFY viewRotationGestureChanged)
    Q_PROPERTY(bool viewRotationSnapLatched READ viewRotationSnapLatched NOTIFY viewRotationGestureChanged)
    Q_PROPERTY(bool gpuTexturesActive READ gpuTexturesActive CONSTANT)
    Q_PROPERTY(QString graphitePath READ graphitePath NOTIFY graphitePathChanged)
    Q_PROPERTY(QString rendererVersion READ rendererVersion CONSTANT)
    Q_PROPERTY(bool diagnosticRecording READ diagnosticRecording NOTIFY diagnosticChanged)
    Q_PROPERTY(bool diagnosticAvailable READ diagnosticAvailable NOTIFY diagnosticChanged)
    Q_PROPERTY(bool diagnosticPartial READ diagnosticPartial NOTIFY diagnosticChanged)
    Q_PROPERTY(QVariantList savedDestinations READ savedDestinations NOTIFY savedDestinationsChanged)
    Q_PROPERTY(QVariantMap notebookPages READ notebookPages NOTIFY notebookPagesChanged)
    Q_PROPERTY(QString notebookName READ notebookName NOTIFY notebookChanged)
    Q_PROPERTY(QString notebookStatus READ notebookStatus NOTIFY notebookStatusChanged)
    Q_PROPERTY(QVariantList recentNotebooks READ recentNotebooks NOTIFY notebookLibraryChanged)
    Q_PROPERTY(QVariantList availableNotebooks READ availableNotebooks NOTIFY notebookLibraryChanged)
    Q_PROPERTY(bool pageExportBusy READ pageExportBusy NOTIFY pageExportBusyChanged)
    Q_PROPERTY(bool fileImportBusy READ fileImportBusy NOTIFY fileImportBusyChanged)
    Q_PROPERTY(QVariantMap pagePaperStyle READ pagePaperStyle NOTIFY paperStyleChanged)
    Q_PROPERTY(qreal systemBottomInset READ systemBottomInset NOTIFY systemBottomInsetChanged)
    Q_PROPERTY(QColor effectivePaperColor READ effectivePaperColor NOTIFY paperAppearanceChanged)
public:
    explicit CanvasItem(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent) {
        setAcceptedMouseButtons(Qt::LeftButton|Qt::MiddleButton|Qt::RightButton|Qt::BackButton|Qt::ForwardButton);
        setAcceptHoverEvents(true);
        connect(this,&QQuickItem::enabledChanged,this,[this]{if(!isEnabled())clearHover();});
        setAcceptTouchEvents(true);
        setAntialiasing(true);
        setFillColor(QColor("#faf9f4"));
        connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *next) {
            if (m_window) m_window->removeEventFilter(this);
            m_window = next;
            if (m_window) m_window->installEventFilter(this);
        });
        // A C++-created item may already belong to its window before the
        // windowChanged connection is established (including test fixtures).
        m_window=window();
        if(m_window)m_window->installEventFilter(this);
        m_quickDraw=QSettings().value("input/quickDraw",false).toBool();
        m_fingerDraw=QSettings().value("input/fingerInk",false).toBool();
        m_threeFingerPageSwipe=QSettings().value("input/threeFingerPageSwipe",true).toBool();
        m_rotationEnabled=QSettings().value("input/viewportRotation",true).toBool();
        m_zoomEnabled=QSettings().value("input/viewportZoom",true).toBool();
        m_snapViewRotation=QSettings().value("input/snapViewportRotation",true).toBool();
        m_snapViewZoom=QSettings().value("input/snapViewportZoom",true).toBool();
        m_snapViewPan=QSettings().value("input/snapViewportPan",true).toBool();

        m_hold.setSingleShot(true);
        m_hold.setInterval(550);
        connect(&m_hold,&QTimer::timeout,this,[this]{
            if(!m_touchContacts||m_touchBlocked||m_tablet||m_navCount>1||m_holdMoved)return;
            // A long press is an alternate invocation of the same context
            // menu as a mouse right click. Do not commit the held gesture.
            const auto pos=m_holdOrigin;
            const auto tool=m_touchDrawing?m_gesture.tool():m_tool;
            const auto settings=holdSettings(tool,pos);
            if(!settings.isEmpty()){
                cancel();m_touchBlocked=true;emit contextRequested(settings,pos);
            }else if(showContext(pos,false)){cancel();m_touchBlocked=true;}
        });
        m_penHold.setSingleShot(true);
        m_penHold.setTimerType(Qt::PreciseTimer);
        m_penHold.setInterval(m_hold.interval());
        connect(&m_penHold,&QTimer::timeout,this,[this]{consumePenContext(true);});
        m_frame.setSingleShot(true);
        m_frame.setInterval(16);
        connect(&m_frame, &QTimer::timeout, this, &CanvasItem::preview);
        m_zoomHudIdle.setSingleShot(true);
        m_zoomHudIdle.setInterval(320);
        connect(&m_zoomHudIdle,&QTimer::timeout,this,&CanvasItem::endZoomGesture);
        m_panHudIdle.setSingleShot(true);m_panHudIdle.setInterval(320);
        connect(&m_panHudIdle,&QTimer::timeout,this,&CanvasItem::endPanGesture);
        m_nativeRotationIdle.setSingleShot(true);
        m_nativeRotationIdle.setInterval(240);
        connect(&m_nativeRotationIdle,&QTimer::timeout,this,&CanvasItem::hideRotationLevel);
        m_zoomSettle.setSingleShot(true);
        m_zoomSettle.setInterval(120);
        connect(&m_zoomSettle,&QTimer::timeout,this,[this]{
            m_rasterInteractive=false;
            update(); // exact raster resolution after interaction settles
        });
        m_preloadIdle.setSingleShot(true);
        m_preloadIdle.setInterval(16);
        connect(&m_preloadIdle,&QTimer::timeout,this,[this]{
            if(*m_preloadPending&&m_open&&!m_drawing&&!m_rasterInteractive)QQuickPaintedItem::update();
        });
        m_save.setSingleShot(true);
        m_save.setInterval(350);
        m_pageWorkers.setMaxThreadCount(1);
        m_saveWorker.setMaxThreadCount(1);
        connect(&m_save, &QTimer::timeout, this, [this]{ autosave(); });
        connect(qApp, &QCoreApplication::aboutToQuit, this, &CanvasItem::preserveOnShutdown);
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state){
            if(state==Qt::ApplicationSuspended||state==Qt::ApplicationHidden) preserveOnShutdown();
        });
    }
    QQuickItem *inputExclusion() const {return m_inputExclusion.data();}
    void setInputExclusion(QQuickItem *item){m_inputExclusion=item;}
    QQuickItem *secondaryInputExclusion() const {return m_secondaryInputExclusion.data();}
    void setSecondaryInputExclusion(QQuickItem *item){m_secondaryInputExclusion=item;}
    QJSValue extensionPasteHandler()const{return m_extensionPasteHandler;}
    void setExtensionPasteHandler(const QJSValue &handler){m_extensionPasteHandler=handler;}
    QJSValue extensionContextProvider()const{return m_extensionContextProvider;}
    void setExtensionContextProvider(const QJSValue &provider){m_extensionContextProvider=provider;}
    QJSValue extensionInputHitTest()const{return m_extensionInputHitTest;}
    QJSValue extensionDestinationHandler()const{return m_extensionDestinationHandler;}
    void setExtensionDestinationHandler(const QJSValue &handler){m_extensionDestinationHandler=handler;}
    void setExtensionInputHitTest(const QJSValue &callback){m_extensionInputHitTest=callback;}
    QQuickItem *auxiliaryInputExclusion() const{return m_auxiliaryInputExclusion.data();}
    void setAuxiliaryInputExclusion(QQuickItem *item){m_auxiliaryInputExclusion=item;}
    bool gpuTexturesActive()const{return m_hybrid;}
    QString rendererVersion()const{return QStringLiteral("Contact accumulation / ") + QString::fromLatin1(canvas_build::revision());}
    QString graphitePath()const{return m_graphitePath.isEmpty()?(m_hybrid?"Accelerated backend":"Software backend"):m_graphitePath;}
    void updateGraphitePath(const QString &path){
        if(m_graphitePath==path)return;
        m_graphitePath=path;emit graphitePathChanged();
        qInfo("Graphite stroke path: %s",qPrintable(path));
    }
    QVariantList tools() const { return m_tools; }
    QString tool() const { return m_tool; }
    QVariantMap interaction() const { return m_interaction; }
    bool canUndo() const{return m_canUndo;}
    bool canRedo() const{return m_canRedo;}
    QVariantList documentToItem() const {
        const auto m=viewTransform(m_view);
        return {m.m11(),m.m12(),m.m21(),m.m22(),m.dx(),m.dy()};
    }
    QString inlineHiddenObject() const {return m_inlineHiddenObject;}
    void setInlineHiddenObject(const QString &id){
        if(m_inlineHiddenObject==id)return;
        m_inlineHiddenObject=id;
        update();
    }
    QQuickItem *inlineInputExclusion() const{return m_inlineInputExclusion.data();}
    void setInlineInputExclusion(QQuickItem *item){m_inlineInputExclusion=item;}
    QString error() const { return m_error; }
    bool diagnosticRecording()const{return m_diagnosticRecording;}
    bool diagnosticAvailable()const{return !m_diagnosticBytes.isEmpty();}
    bool diagnosticPartial()const{return diagnosticAvailable()&&m_diagnosticPartial;}
    Q_INVOKABLE bool startDiagnostic();
    Q_INVOKABLE bool stopDiagnostic();
    Q_INVOKABLE bool saveDiagnostic(const QUrl &url);
    Q_INVOKABLE void discardDiagnostic();
    QVariantList bindings() const { return m_profile.toVariantList(); }
    Q_INVOKABLE QVariantList defaultBindings() const { return InputAdapter::defaults().toVariantList(); }
    Q_INVOKABLE bool setBindings(const QVariantList &bindings) {
        const auto profile=QJsonArray::fromVariantList(bindings);
        if (!installBindings(profile)) return false;
        QSettings().setValue("input/profile",QJsonDocument(profile).toJson(QJsonDocument::Compact));
        return true;
    }
    bool quickDraw() const { return m_quickDraw; }
    void setQuickDraw(bool value) {
        if(m_quickDraw==value||m_diagnosticRecording||m_nativeReplay)return;
        cancel();
        if(m_open&&!canvas_set_quick_draw(value))return;
        m_quickDraw=value;
        QSettings().setValue("input/quickDraw",value);
        emit quickDrawChanged();
    }
    bool fingerDraw() const { return m_fingerDraw; }
    void setFingerDraw(bool value) { if (m_fingerDraw != value) { cancel(); m_fingerDraw = value; QSettings().setValue("input/fingerInk",value); emit fingerDrawChanged(); } }
    bool threeFingerPageSwipe() const { return m_threeFingerPageSwipe; }
    void setThreeFingerPageSwipe(bool value){
        if(m_threeFingerPageSwipe==value)return;
        m_threeFingerPageSwipe=value;
        m_pageSwipe.reset();
        QSettings().setValue("input/threeFingerPageSwipe",value);
        emit threeFingerPageSwipeChanged();
    }
    void setTool(const QString &id);
    QVariantMap paletteDrawingDefaults() const {
        return {{"paper",m_defaultPaper.name()},{"pencil",m_defaultPencil.name()},{"pasteboard",pageDeskColor().name()}};
    }
    QColor effectivePaperColor() const {return effectivePaper().color;}
    void setPaletteDrawingDefaults(const QVariantMap &values);
    void enablePaletteDrawingDefaults() {
        m_usePaletteDrawingDefaults=true;
        m_explicitForegrounds=QSettings().value("ui/explicitBrushColors").toMap();
        queuePaletteForeground();
    }
    Q_INVOKABLE bool canUsePaletteForeground(const QString &tool,const QString &key) const {
        return m_usePaletteDrawingDefaults&&isPaletteForeground(tool,key);
    }
    Q_INVOKABLE bool usePaletteForeground(const QString &tool,const QString &key);
    bool hasOpenNotebook() const { return m_open; }
    QString defaultNotebookPath() const {
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/default.canvas";
    }
    Q_INVOKABLE bool open(const QUrl &url);
    QString notebookName() const {
        return m_notebookPath==defaultNotebookPath()?tr("My notebook"):QFileInfo(m_notebookPath).completeBaseName();
    }
    QString notebookStatus()const{return m_notebookStatus;}
    QVariantList recentNotebooks() const;
    QVariantList availableNotebooks() const;
    QVariantMap notebookEntry(const QString &path) const;
    Q_INVOKABLE bool forgetRecentNotebook(const QUrl &url);
    Q_INVOKABLE bool openRecentNotebook(const QUrl &url){
        if(!url.isLocalFile()||!QFileInfo(url.toLocalFile()).isFile())return fail(tr("This notebook is no longer on this device"));
        return open(url);
    }
    Q_INVOKABLE bool createNotebook(const QString &title);
    Q_INVOKABLE bool openDefault();
    Q_INVOKABLE bool openNotebookFile(const QUrl &url,bool importAsCopy=false);
    Q_INVOKABLE bool saveNotebookCopy(const QUrl &destination,bool recovery=false);
#ifdef Q_OS_ANDROID
    Q_INVOKABLE bool chooseNotebookCopy(bool recovery);
    void resumeNotebookCopy(const QString &token, const QString &uri);
#endif
    Q_INVOKABLE bool flushForClose();
    Q_INVOKABLE void finishClose();
    Q_INVOKABLE bool saveWithInlineEdit() {
        emit inlineEditCommitRequested();
        return !(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible()) && save();
    }
    Q_INVOKABLE bool save();
private:
    QString saveFailureMessage() const;
    bool reportSaveFailure();
    void reportSaveSuccess();
    bool beginNotebookCopy(bool recovery);
    void finishNotebookCopy(bool ok, const QUrl &destination, bool recovery,
                            std::optional<quint64> revision, bool canceled = false);
#ifdef Q_OS_ANDROID
    QString m_copyToken;
    quint64 m_copyRevision = 0;
    bool m_copyRecovery = false;
#endif
    void autosave();
    void drainAutosave();
    void preserveOnShutdown();
    QString m_recoveryPath;
    bool m_closeHandled=false;
    void queueDocumentSave();
public:
    Q_INVOKABLE void undo() {
        emit inlineEditCommitRequested();
        if(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible())return;
        if(m_diagnosticRecording)diagnosticEvent("undo",{{"routed",m_routeDepth>0}});
        cancel(); if (canvas_undo()) {const bool paint=refreshDocumentPaint();changed();if(paint)repaintDocumentPaint();emit toolSettingsChanged();}
    }
    Q_INVOKABLE void redo() {
        emit inlineEditCommitRequested();
        if(m_inlineInputExclusion&&m_inlineInputExclusion->isVisible())return;
        if(m_diagnosticRecording)diagnosticEvent("redo",{{"routed",m_routeDepth>0}});
        cancel(); if (canvas_redo()) {const bool paint=refreshDocumentPaint();changed();if(paint)repaintDocumentPaint();emit toolSettingsChanged();}
    }
    Q_SIGNAL void contextRequested(const QVariantList &sections,QPointF position);
    QString toolPopupCapability() const { return m_toolPopupCapability; }
    void setToolPopupCapability(const QString &value) { m_toolPopupCapability=value; }
    Q_SIGNAL void toolPopupRequested(const QString &tool,QPointF position);
    Q_INVOKABLE bool requestToolPopup(QPointF pos){
        if(!isEnabled()||!m_open||m_drawing||m_navigating||!contains(pos)||overInputExclusion(mapToScene(pos)))return false;
        if(m_toolPopupCapability.isEmpty())return false;
        const auto tool=std::find_if(m_tools.begin(),m_tools.end(),[&](const QVariant &entry){
            return entry.toMap().value("id").toString()==m_tool;
        });
        if(tool==m_tools.end()||!tool->toMap().value("surfaces").toStringList().contains(m_toolPopupCapability))return false;
        emit toolPopupRequested(m_tool,mapToScene(pos));return true;
    }
    // Native Android hover positions are physical global pixels; Qt
    // item geometry and the wheel anchor use logical scene coordinates.
    void setNativeBarrelBridge(bool enabled){m_nativeBarrelBridge=enabled;m_nativePenHoverActive=false;m_barrel.reset();}
    void observeNativeBarrel(QPointF raw,bool down,bool contact,bool reset);
    QVariantList holdSettings(const QString &tool,QPointF pos) const {
        return object(canvas_hold_settings(tool.toUtf8().constData(),pos.x(),pos.y())).value("sections").toArray().toVariantList();
    }
    bool showContext(QPointF pos,bool includeSettings=true);
    bool fingerGesture(const QString &tool,QPointF pos) const {
        for(const auto &entry:m_tools){
            const auto t=entry.toMap();
            if(t.value("id").toString()==tool)
                return t.value("gesture").toBool() && (m_fingerDraw || !t.value("requires_finger_ink").toBool() || canvas_control_hit(tool.toUtf8().constData(),pos.x(),pos.y()));
        }
        return false;
    }
    bool fileImportBusy() const{return m_fileImportBusy;}
    Q_INVOKABLE QStringList imageImportFilters() const;
    Q_INVOKABLE bool importFile(const QString &id,const QUrl &url);
    bool importFileAt(const QString &id,const QUrl &url,std::optional<QPointF> anchor);
    Q_INVOKABLE bool startPdfImport(const QUrl &url,bool grid,const QString &pages,int columns,bool intoCurrent=false,const QString &toolId={});
    qreal systemBottomInset()const{return m_systemBottomInset;}
    void setSystemBottomInsetPixels(int pixels) {
        const qreal value=qMax(0,pixels)/(m_window?m_window->devicePixelRatio():1.);
        if(qFuzzyCompare(1.+value,1.+m_systemBottomInset))return;
        m_systemBottomInset=value;
        emit systemBottomInsetChanged();
    }
    Q_INVOKABLE void setDockGestureEdge(bool right) {
#ifdef Q_OS_ANDROID
        // Android View and Window mutations must run on its UI thread.
        QNativeInterface::QAndroidApplication::runOnAndroidMainThread([right]() -> QVariant {
            if(!QNativeInterface::QAndroidApplication::isActivityContext())return {};
            const auto context=QNativeInterface::QAndroidApplication::context();
            QJniObject::callStaticMethod<void>("dev/phenix/canvas/qtpreview/DockGestures","apply",
                "(Landroid/content/Context;Z)V",context.object<jobject>(),jboolean(right));
            return {};
        });
#else
        Q_UNUSED(right);
#endif
    }
    Q_INVOKABLE QVariantMap captureViewport(const QRectF &area);
    Q_INVOKABLE bool openViewport(const QVariantMap &target,const QRectF &area);
    Q_INVOKABLE QVariantMap requestViewportPreview(const QString &context,const QString &id,const QVariantMap &target);
    QVariantList savedDestinations()const;
    Q_INVOKABLE bool saveViewportDestination(const QString &label,const QRectF &area);
    Q_INVOKABLE bool saveExternalDestination(const QString &label,const QUrl &url);
    Q_INVOKABLE bool followSavedDestination(const QString &id,const QRectF &area);
    Q_INVOKABLE bool renameSavedDestination(const QString &id,const QString &label);
    Q_INVOKABLE bool removeSavedDestination(const QString &id);
    Q_INVOKABLE QVariantList clipboardObjectChoices(const QString &tool,QPointF at) const;
    Q_INVOKABLE QVariantMap contextPlacement(QPointF at,bool selected)const {
        if(!m_open)return {};
        auto hit=object(canvas_context_placement(at.x(),at.y(),selected)).toVariantMap();
        hit["context"]=extensionContextKey();
        return hit;
    }
    Q_INVOKABLE QVariantList indexPlacements(const QStringList &types)const;
    Q_INVOKABLE QVariantMap managePlacement(const QString &context,const QString &id,const QString &op,const QString &name);
    Q_INVOKABLE bool revealPlacement(const QString &context,const QString &id,const QRectF &area);
    Q_INVOKABLE bool duplicateSavedDestination(const QString &id,const QString &label);
    Q_INVOKABLE QVariantList frameRows(const QString &typeId) const;
    Q_INVOKABLE QString extensionContextKey()const {
        return QString::number(m_notebookGeneration)+'/'+m_pages.value("active").toString();
    }
    const QJsonObject &extensionView()const { return m_view; }
    const QString &extensionNotebookPath()const { return m_notebookPath; }
    bool extensionEditingBusy()const { return !m_open||m_drawing||m_navigating||m_diagnosticRecording; }
    void extensionDocumentChanged(){changed();}
    bool extensionError(const QString &message){return fail(message);}
    void extensionViewChanged(){reload();savePageView();}
    void extensionDestinationsChanged(){emit savedDestinationsChanged();}
    QVariantMap notebookPages()const{return m_pages;}
    Q_INVOKABLE QString pageTitle(const QString &id)const{
        return QSettings().value(m_notebookViewKey+"/title/"+id).toString();
    }
    Q_INVOKABLE bool renameNotebookPage(const QString &id,const QString &requested);
    Q_INVOKABLE bool setNotebookPageBookmarked(const QString &id,bool bookmarked);
    bool pageExportBusy()const{return m_pageExportBusy;}
    Q_INVOKABLE QString pagePreview(const QString &id);
    Q_INVOKABLE QRectF exportPlane(qreal x1,qreal y1,qreal x2,qreal y2)const;
    Q_INVOKABLE bool exportPages(const QUrl &url,const QString &kind,const QStringList &ids,
                                 const QRectF &region,bool paper);
    QVariantMap pagePaperStyle()const{return {
        {"pattern",int(m_paper.pattern)},{"x",m_paper.x},{"y",m_paper.y},
        {"customColor",m_customDevicePaper},{"color",devicePaperColor().name()},
        {"ink",m_paper.ink.isValid()?QVariant(rgbList(m_paper.ink)):QVariant()},
        {"mark",effectivePaper().mark().name()}
    };}
    Q_INVOKABLE bool selectNotebookPage(const QString &id){
        if(id==m_pages.value("active").toString())return true;
        return changeNotebookPage({{"action","switch"},{"id",id}});
    }
    Q_INVOKABLE bool fitNotebookPage(QRectF unobscured,bool widthOnly);
    Q_INVOKABLE bool stepNotebookPage(int delta){
        return turnNotebookPage(delta,false);
    }
private:
    bool turnNotebookPage(int delta,bool offerNewPage);
    static QString pageStore(const QString &name);
    bool storePages(const QStringList &ids,const QString &name);
    bool insertStoredPages(const QString &name,const QString &before);
    QStringList pageIds()const;
    // Where removed pages go when they are restored, and in which notebook.
    struct RemovedPages{quint64 notebook=0;QString before;} m_removedPages;
public:
    Q_INVOKABLE bool addNotebookPage(QVariantMap options);
    Q_INVOKABLE bool insertNotebookPage(QVariantMap options);
    Q_INVOKABLE bool continueNotebook(){
        return changeNotebookPage({{"action","continue"}});
    }
    Q_INVOKABLE bool duplicateNotebookPage(const QString &source);
    // Before a page, or to the end without one.
    Q_INVOKABLE bool moveNotebookPages(const QStringList &ids,const QString &before);
    Q_INVOKABLE bool setNotebookPagesHidden(const QStringList &ids,bool hidden);
    // Copied pages can be pasted into any notebook. Removed ones come back with
    // restoreNotebookPages until the next removal.
    Q_INVOKABLE bool copyNotebookPages(const QStringList &ids);
    Q_INVOKABLE bool canPasteNotebookPages()const{return QFileInfo::exists(pageStore("copied"));}
    Q_INVOKABLE bool pasteNotebookPages(const QString &after);
    Q_INVOKABLE bool removeNotebookPages(const QStringList &ids);
    Q_INVOKABLE bool restoreNotebookPages();
    Q_INVOKABLE bool setNotebookPageSize(QVariantMap options);
    Q_INVOKABLE bool setPaperStyle(const QVariantMap &values);
    QVariantMap documentPaint() const {return m_documentPaint;}
    Q_INVOKABLE bool setDocumentPaint(const QVariantMap &catalog);
    Q_INVOKABLE bool selectNamedBrushColor(const QString &tool,const QString &key);
    Q_INVOKABLE QVariant uiPreference(const QString &key,const QVariant &fallback) const {
        return QSettings().value("ui/"+key,fallback);
    }
    Q_INVOKABLE void setUiPreference(const QString &key,const QVariant &value) {
        QSettings().setValue("ui/"+key,value);
    }
    // Tool ids to pin before anything was arranged: an older setting or the defaults.
    Q_INVOKABLE QVariantList sidebarPins() const;
    Q_INVOKABLE QVariantMap menu(const QString &id) {
        return object(canvas_menu(id.toUtf8().constData())).toVariantMap();
    }
    double viewScale() const {return m_view.value("scale").toDouble(1.);}
    bool snapViewZoom()const{return m_snapViewZoom;}
    bool snapViewPan()const{return m_snapViewPan;}
    QVariantList viewPanGuides()const{return m_panGuides;}
    void setSnapViewPan(bool value){
        if(m_snapViewPan==value)return;
        m_navCount=0;endPanGesture();m_snapViewPan=value;
        QSettings().setValue("input/snapViewportPan",value);emit snapViewPanChanged();
    }
    void setSnapViewZoom(bool enabled);
    bool viewZoomGestureActive()const{return m_zoomGestureActive;}
    QPointF viewZoomGestureCenter()const{return m_zoomGestureCenter;}
    double viewGuideRadius()const{return m_viewGuideRadius;}
    double viewGuideAngle()const{return m_viewGuideAngle;}
    bool viewZoomSnapLatched()const{return m_zoomGestureLatched;}
    QVariantList viewZoomGuides() const;
    Q_INVOKABLE bool resetViewZoom();
    double viewRotation() const {return m_view.value("rotation").toDouble();}
    bool rotationEnabled() const {return m_rotationEnabled;}
    void setRotationEnabled(bool value);
    bool zoomEnabled() const {return m_zoomEnabled;}
    void setZoomEnabled(bool value);
    bool snapViewRotation()const{return m_snapViewRotation;}
    void setSnapViewRotation(bool value);
    bool viewRotationGestureActive()const{return m_rotationGestureActive;}
    QPointF viewRotationGestureCenter()const{return m_rotationGestureCenter;}
    double viewRotationGestureStart()const{return m_rotationGestureStart;}
    bool viewRotationSnapLatched()const{return m_rotationGestureLatched;}
    Q_INVOKABLE bool resetViewRotation();
    ~CanvasItem() override {
        drainAutosave();
        if(m_previewCancel)m_previewCancel->store(true,std::memory_order_relaxed);
        m_previewWorkers.waitForDone();
        m_pageStopping.store(true,std::memory_order_relaxed);
        m_pageWorkers.waitForDone();
    }
    QVariantList parameterPreviews(const QVariantList &requests) {
        return parameterPreviewsImpl(requests,true);
    }
    struct ParameterPreviewJob {qsizetype index;QString key;int w,h;};
    struct ParameterPreviewBatch {
        QVariantList results;
        std::vector<ParameterPreviewJob> pending;
        QJsonArray wire;
        double dpr=1.;
        qint64 prepareNs=0,pluginNs=0,rasterNs=0;
    };
    using ParameterSnapshot=std::shared_ptr<CanvasParameterPreviewSnapshot>;
    ParameterPreviewBatch prepareParameterPreviews(const QVariantList &requests);
    static ParameterSnapshot captureParameterSnapshot(){
        return ParameterSnapshot(canvas_parameter_preview_snapshot(),canvas_parameter_preview_snapshot_free);
    }
    // Shared renderer; all mutable caches, painters and pixels used here
    // are job-local. Never access a live editor or CanvasItem from a worker.
    static std::vector<QVariantMap> renderParameterPreviews(ParameterPreviewBatch &batch,
            const ParameterSnapshot &snapshot,bool parallelRaster,const std::atomic_bool *cancel=nullptr);
    QVariantList publishParameterPreviews(ParameterPreviewBatch &batch,const std::vector<QVariantMap> &rendered);
    QVariantList parameterPreviewsImpl(const QVariantList &requests,bool parallelRaster);
    // A single outstanding batch. QML keeps a single replaceable pending
    // request per visible track; no worker queue can grow with input rate.
    Q_INVOKABLE bool requestParameterPreviews(const QVariantList &requests);
    Q_INVOKABLE void cancelParameterPreviews(){
        if(m_previewCancel)m_previewCancel->store(true,std::memory_order_relaxed);
    }
    QVariantMap parameterPreview(const QString &id,const QString &key,const QVariant &values,int w,int h) {
        return parameterPreviews({QVariantMap{{"tool",id},{"key",key},{"values",values},{"width",w},{"height",h}}}).value(0).toMap();
    }
    Q_INVOKABLE bool setParameter(const QString &id,const QString &key,const QVariant &value) {
        return applyParameterValue(id,key,value,true);
    }
    bool applyParameterValue(const QString &id,const QString &key,const QVariant &value,bool explicitEdit);
    Q_INVOKABLE QVariantMap objectProperties(const QString &tool,const QString &id){
        return object(canvas_object_properties(tool.toUtf8().constData(),id.toUtf8().constData())).toVariantMap();
    }
    Q_INVOKABLE QVariantMap actionResult(const QString &id,const QVariant &input);
    Q_INVOKABLE bool action(const QString &id, const QVariant &input);
    Q_INVOKABLE void activate(const QString &id) {
        if (isGesture(id)||hasPointPresenter(id)) setTool(id);
        else action(id, QVariant());
    }
    bool smoke(const QString &path);
    bool shellDeferredParameter();
    bool shellPreviewNavigation(double factor);
    void shellClearParameterPreviews();
    bool shellParameterStroke();
    bool pluginGallery(const QString &path,const QString &artifactDir);
    bool nativeDiagnosticReplay(const QByteArray &bytes,const QString &scratch);
    bool inputScenario(const QString &name,const QString &path,const QString &artifactDir);
    bool contactSceneBench(const QString &path,const QString &artifactDir,bool expectGpu,bool historyOnly=false);
    bool largeCanvasBench(const QString &directory,const QString &artifactDir,bool expectGpu);
    bool benchmark(const QString &path,const QString &artifactDir);
    bool renderChecks(const QString &artifactDir);

    void paint(QPainter *p) override;
signals:
    void toolsChanged();
    void toolChanged();
    void frontendPointTapped(const QString &tool,QPointF point);
    void interactionChanged();
    void historyAvailabilityChanged();
    void toolSettingsChanged();
    void toolMenuContextChanged();
    void systemBottomInsetChanged();
    void documentPaintChanged();
    void paperAppearanceChanged();
    void paperStyleChanged();
    void devicePaperChanged();
    void notebookPagesChanged();
    void notebookPagesRemoved(int count);
    void documentToItemChanged();
    void inlineEditCommitRequested();
    void notebookChanged();
    void notebookLibraryChanged();
    void extensionSceneChanged();
    void viewportPreviewReady(const QString &key,const QImage &frame,const QString &status);
    void savedDestinationsChanged();
    void notebookStatusChanged();
    void notebookPageSaved(const QString &id);
    void pagePreviewReady(const QString &id,const QString &source);
    void pageExportFinished(bool ok,const QUrl &url);
    void notebookCopyFinished(bool ok,const QUrl &url);
    void pageExportBusyChanged();
    void fileImportBusyChanged();
    void fileImportFinished(bool ok,const QString &name);
    void parameterPreviewsReady(const QVariantList &results,bool valid);
    void errorChanged();
    void diagnosticChanged();
    void quickDrawChanged();
    void fingerDrawChanged();
    void threeFingerPageSwipeChanged();
    void notebookPageSwiped();
    void notebookAddPageRequested();
    void bindingsChanged();
    void viewScaleChanged();
    void snapViewZoomChanged();
    void snapViewPanChanged();
    void viewPanGuidesChanged();
    void viewZoomGestureChanged();
    void viewRotationChanged();
    void rotationEnabledChanged();
    void zoomEnabledChanged();
    void snapViewRotationChanged();
    void viewRotationGestureChanged();
    void graphitePathChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *data) override{
        if(!m_hybrid)return QQuickPaintedItem::updatePaintNode(old,data);
        return updateHybridScene(old);
    }
    void geometryChange(const QRectF &now,const QRectF &old) override {
        QQuickPaintedItem::geometryChange(now,old);
        if(now.size()!=old.size()&&m_open)QTimer::singleShot(0,this,[this]{reload();});
    }
    void inputPrecision(double factor){
        if(m_precision==factor||!m_open)return;
        if(canvas_input_precision(factor)){m_precision=factor;reload();}
    }
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void hoverLeaveEvent(QHoverEvent *) override;
    void touchEvent(QTouchEvent *e) override;
    // The Qt event adapter owns contact extraction; the same normalized
    // frame can be replayed without requiring a physical touchscreen.
    void handleTouch(QEvent::Type phase,const QList<QPointF> &points,QPointF release,
                     quint64 timestamp,Qt::KeyboardModifiers modifiers,const QJsonArray &nativeContacts={});
    void touchUngrabEvent() override;
    bool navigate(const QJsonObject &base,QPointF from,QPointF to,double factor,bool interactive=false,double rotation=0.);
    void wheelEvent(QWheelEvent *e) override;
    double magneticRotation(double raw,double speed){
        return canvas_zoom::rotationSnap(m_rotationMagnet,raw,
            m_snapViewRotation&&!m_nativeReplay&&!m_diagnosticRecording,speed);
    }
    void endPanGesture(){
        m_panHudIdle.stop();m_panX.reset();m_panY.reset();m_panGuideX=m_panGuideY=-1;
        m_panVelocityClock.invalidate();m_panSampleTime=0;
        if(!m_panGuides.isEmpty()){m_panGuides.clear();emit viewPanGuidesChanged();}
    }
    QPointF panCorrection(const QRectF &sheet,QPointF speed,bool xMoved,bool yMoved);
    QPointF touchPanTarget(QPointF center,double factor,double rotation,QPointF speed);
    bool incrementalPan(QPointF pivot,QPointF delta,quint64 timestamp);
    void showRotationGesture(QPointF center,double start);
    void hideRotationLevel();
    void endRotationGesture();
    enum class ZoomInput { None, Native, Wheel };
    bool zoomSnapAllowed()const{
        // Native trace replay and recording remain independent of local settings.
        return m_snapViewZoom&&!m_nativeReplay&&!m_diagnosticRecording;
    }
    void showZoomGesture(QPointF center,double radius=44.,double angle=0.);
    void endZoomGesture();
    static double velocityInterval(QElapsedTimer &clock,quint64 &previous,quint64 timestamp);
    bool incrementalZoom(QPointF pivot,double factor,ZoomInput input,quint64 timestamp=0);
    bool handleNativeGesture(Qt::NativeGestureType kind,QPointF pivot,double value,QPointF delta,quint64 timestamp=0);
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool handleTablet(QTabletEvent *e,NativePenContact native);
private:
    QVariantList extensionContextSections(QPointF pos,bool selected=false,bool allowCreation=false){
        if(!m_open||m_diagnosticRecording||!m_extensionContextProvider.isCallable())return {};
        const auto result=m_extensionContextProvider.call({QJSValue(pos.x()),QJSValue(pos.y()),QJSValue(selected),QJSValue(allowCreation)});
        return result.isArray()?result.toVariant().toList():QVariantList{};
    }
    void stopPenContext(){m_penHold.stop();m_penHoldSections.clear();m_pointerSettingsMouse=false;}
    bool consumePenContext(bool present);
    bool hoverEligible(QPointF local,QPointF scene) const {
        return isEnabled()&&m_open&&!m_drawing&&!m_navigating&&contains(local)&&!overInputExclusion(scene);
    }
    void clearHover();
    bool overInputExclusion(QPointF scene) const;
    bool smokeFailure(const char *stage,const QString &detail) { std::fprintf(stderr,"Canvas smoke failed: %s %s\n",stage,qPrintable(detail)); return false; }
    static QString mouseSignal(Qt::MouseButton button) {
        switch(button) {
            case Qt::LeftButton:return "mouse.left"; case Qt::MiddleButton:return "mouse.middle";
            case Qt::RightButton:return "mouse.right"; case Qt::BackButton:return "mouse.back";
            case Qt::ForwardButton:return "mouse.forward"; default:return {};
        }
    }
    bool installBindings(const QJsonArray &profile);
    QJsonObject routeInput();
    bool hasPointPresenter(const QString &id)const {
        for(const auto &item:m_tools){
            const auto tool=item.toMap();
            if(tool.value("id").toString()==id)
                return tool.value("surfaces").toStringList().contains("canvas.surface.point-presenter");
        }
        return false;
    }
    bool hasTool(const QString &id) const {
        return std::any_of(m_tools.begin(),m_tools.end(),[&](const auto &t){return t.toMap().value("id").toString()==id;});
    }
    bool isGesture(const QString &id) const {
        for (const auto &t : m_tools) {
            const auto map = t.toMap();
            if (map.value("id").toString() == id) return map.value("gesture").toBool();
        }
        return false;
    }
    bool fail(const QString &message) {
        if(m_diagnosticRecording)diagnosticEvent("error",{{"message",message.left(512)}});
        m_error = message; emit errorChanged(); return false;
    }
    void resetPageScene();
    static constexpr double UnitsPerMillimetre=96./25.4;
    QColor pageDeskColor() const{return m_pageDesk;}
    QColor devicePaperColor() const {
        return !m_customDevicePaper&&m_defaultPaper.isValid()?m_defaultPaper:m_paper.color;
    }
    void refreshDevicePaper(const QColor &previous);
    void syncPaperFill();
    void refreshPages();
    void savePageView();
    void restorePageView();
    void fitPageView(){
        const QSizeF size(std::max(width()-112.,1.),std::max(height()-80.,1.));
        fitPageView(QRectF(QPointF((width()-size.width())/2.,(height()-size.height())/2.),size),false,1.);
    }
    bool fitPageView(const QRectF &region,bool widthOnly,double maxScale);
    bool applyPageAction(const QVariantMap &options);
    bool changeNotebookPage(const QVariantMap &options);
    static QVariantList rgbList(const QColor &c){return {c.red(),c.green(),c.blue()};}
    QColor newPaperColor() const;
    bool isPaletteForeground(const QString &tool,const QString &key) const;
    QColor defaultPencilOnPaper() const;
    void queuePaletteForeground(){
        if(!m_usePaletteDrawingDefaults||m_paletteForegroundPending)return;
        m_paletteForegroundPending=true;
        QTimer::singleShot(0,this,[this]{applyPaletteForeground();});
    }
    void applyPaletteForeground();
    canvas_paper::Style effectivePaper() const {
        auto style=m_paper;
        style.color=m_documentPaper.isValid()?m_documentPaper:devicePaperColor();
        return style;
    }
    void repaintDocumentPaint(){
        update();
        if(window())window()->update();
    }
    bool refreshDocumentPaint();
    void changed() {
        reload();
        if(!m_nativeReplay){
            invalidatePagePreview();
            queueDocumentSave();
        }
    }
    bool importPdfNotebook(const QUrl &url,bool grid,canvas_import::PdfRange range,int columns,bool intoCurrent,const QString &toolId);
    void fitPdfGrid();
    void rememberNotebook(const QString &path);
    void setNotebookStatus(const QString &status){
        if(m_notebookStatus==status)return;
        m_notebookStatus=status;emit notebookStatusChanged();
    }
    QString pagePreviewKey(const QString &id)const{
        return QString::number(m_notebookGeneration)+"/"+id+"/"+QString::number(m_previewRevisions.value(id))
            +"/"+QString::number(m_paperAppearanceRevision);
    }
    void invalidatePagePreview();
    using PageOutput=std::shared_ptr<CanvasPageOutput>;
    static PageOutput pageOutput(const QString &id){
        return PageOutput(canvas_page_output(id.toUtf8().constData()),canvas_page_output_free);
    }
    void reload(bool reset = false);
    bool pageAcceptsInput(QPointF point,const QString &tool) const;
    void begin(const QJsonObject &s,const QString &resolved={}){begin(typedSample(s),resolved);}
    void begin(const CanvasPointerSample &s,const QString &resolved={},const QJsonObject &invocation={});
    void append(const QJsonObject &s){append(typedSample(s));}
    void append(const CanvasPointerSample &s);
    static QString nativeGestureError(const QString &stage,const QString &fallback);
    void preview();
    QHash<QString,QVariantMap> m_pendingParameters;
    void finish();
    void cancel();
    void hover(QPointF pos,const QString &resolved={},const CanvasPointerSample *sample=nullptr);
    CanvasDamageRect sceneSlotBounds(qsizetype slot) const;
    void rebuildSceneBounds();
    void updateSceneBounds(const QJsonArray &old,const QJsonArray &groups,bool reset,qsizetype appendFrom);
    using SceneQuery=std::unique_ptr<CanvasOrderedQuery,decltype(&canvas_ordered_query_free)>;
    // A replacement may enter from outside the committed viewport, or
    // change the contact/raster boundary. Retain every changed slot and
    // its immediate successor. Consecutive hidden slots automatically
    // retain the first surviving successor as well.
    std::vector<size_t> previewSceneSlots(const QSet<QString> &hidden,const QJsonObject &transforms) const;
    SceneQuery sceneCandidates(const QTransform &device,const QRectF &extent,double padding,bool permitted,const std::vector<size_t> &required={}) const;
    bool prepareTypedPreview(const QJsonObject &next,const double *data,size_t size,bool reuse);
    bool groupVisible(QPainter *p,const QTransform &transform,bool hasBounds,const QRectF &bounds) const;
    void paintPrepared(QPainter *p,const PreparedPrimitive &d){
        paintPreparedWith(p,d,m_cull,m_images,liveAsset);
    }
    void drawPreparedGroup(QPainter *p,const PreparedGroup &g);
    // Paint an independent committed scene, without overlays or viewport
    // state. Both outputs reuse the native geometry and coverage routines.
    static QImage renderPage(CanvasPageOutput *snapshot,QColor fallback,int longest,const QRectF &region,bool paper,
                             QSizeF *physicalSize=nullptr,double rotation=0.,
                             const std::function<void(QPainter&,const QString&,const QJsonObject&)> &composite={},
                             const char *placementType=nullptr,bool camera=false);
    struct ViewportComposition {
        int remaining=12,cycles=0,limited=0;
        QSet<QString> path;
        bool incomplete=false;
        const std::atomic_bool *stopping=nullptr;
        QCache<QByteArray,QImage> cameras{16*1024*1024};
    };
    static QImage renderViewportScene(CanvasPageOutput *root,CanvasPageOutput *snapshot,const QString &page,
                                      QColor surface,int longest,const QRectF &region,bool paper,
                                      QSizeF *physicalSize,double rotation,int depth,ViewportComposition &state);
    static QImage renderViewportCamera(CanvasPageOutput *root,const QJsonObject &camera,QColor surface,
                                       int longest,int depth,ViewportComposition &state);
    bool coveragePreview()const{
        return std::any_of(m_preparedPreview.begin(),m_preparedPreview.end(),[](const auto &g){return g.coverageCount>0;});
    }
    // Visit objects in paint order, limited to the candidates if there are
    // any. Every layer is finished once, also an empty one.
    template<class Object,class Layer> void walkScene(const SceneQuery &candidates,Object object,Layer finish)const{
        const auto query=canvas_ordered_query_view(candidates.get());
        const size_t count=candidates?query.count:size_t(m_order.size());
        size_t position=0;
        // Objects of one layer are consecutive. Skip ids without content.
        const auto layerRun=[&](const QString *wanted){
            QString layer;
            for(;position<count;++position){
                const auto id=key(m_order.at(qsizetype(candidates?query.indices[position]:position)));
                const auto it=m_preparedGroups.constFind(id);
                if(it==m_preparedGroups.cend())continue;
                if(wanted?it->layer!=*wanted:!layer.isEmpty()&&it->layer!=layer)break;
                layer=it->layer;object(id,*it);
            }
            return layer;
        };
        for(const auto &id:m_layerOrder){const auto layer=key(id);layerRun(&layer);finish(layer);}
        // An older or incomplete packet must not drop content.
        while(position<count){const auto layer=layerRun(nullptr);if(!layer.isEmpty())finish(layer);}
    }
    // The whole page in paint order, with the live preview blended in.
    void drawScene(QPainter *p,const QSet<QString> &hidden={},const QJsonObject &transforms={},bool includePreview=false);
    // The GPU scene, see hybrid_scene.cpp.
    struct HybridRoot;
    class HybridFrame;
    QSGNode *updateHybridScene(QSGNode *old);
    // Select the native backend from Qt's graphics capabilities, once per
    // item lifetime. There is no persisted renderer selection or feature flag.
    canvas_paper::Style m_paper;
    QVariantMap m_documentPaint;
    QColor m_documentPaper,m_defaultPaper,m_defaultPencil,m_pageDesk=QColor("#666b75");
    bool m_customDevicePaper=false;
    quint64 m_paperAppearanceRevision=0;
    QVariantMap m_explicitForegrounds;
    bool m_usePaletteDrawingDefaults=false,m_paletteForegroundPending=false,m_paletteForegroundDeferred=false;
    const bool m_hybrid=qEnvironmentVariable("QT_QUICK_BACKEND")!="software"
        &&QQuickWindow::sceneGraphBackend()!="software"
        &&QQuickWindow::graphicsApi()!=QSGRendererInterface::Software;
    quint64 m_sceneRevision=0,m_hybridFrame=0,m_hybridGroupGeneration=0;
    bool m_hybridTiles=true;
    bool m_contactCull=true,m_measureContactCull=false;
    // Only the in-process parity benchmark can force direct reference replay.
    // Application rendering always uses automatic accumulation admission.
    bool m_contactReferenceReplay=false;
    std::shared_ptr<std::atomic<size_t>> m_contactAccumulationCheckpoint=std::make_shared<std::atomic<size_t>>(0);
    std::shared_ptr<std::atomic<size_t>> m_contactAccumulationCulled=std::make_shared<std::atomic<size_t>>(0);
    std::shared_ptr<std::atomic<size_t>> m_contactTargetAllocations=std::make_shared<std::atomic<size_t>>(0);
    std::atomic<size_t> m_contactVisibleChunks{0};
    std::shared_ptr<ContactRunCounters> m_contactRunCounters=std::make_shared<ContactRunCounters>();
    std::atomic<quint64> m_hybridTileHits{0},m_hybridTileRasters{0};
    std::atomic<quint64> m_hybridTextureUploads{0},m_hybridTextureReuses{0};
    std::atomic<quint64> m_hybridFullRasterBuilds{0},m_hybridFullRasterPaintNs{0};
    // Benchmark-only stage attribution; counters are collected on the
    // scene render thread and sampled around the actual frame readback.
    bool m_measureFrameStages=false;
    std::atomic<quint64> m_sceneVisited{0},m_sceneTraversalNs{0},m_sceneRasterFlushNs{0},
        m_sceneContactFlushNs{0},m_sceneCoverageFlushNs{0},m_scenePlanNs{0},m_sceneRasterEntries{0};
    std::atomic<quint64> m_hybridCoverageCompiles{0},m_hybridCoverageReuses{0};
    std::atomic<quint64> m_hybridPreloaded{0},m_hybridCameraFrames{0};
    QString m_graphitePath;
    InputAdapter m_input;
    QJsonArray m_profile;
    bool m_profileLoaded=false;
    Qt::MouseButton m_mouseButton=Qt::NoButton;
    qint64 m_pointerDeviceId=0;
    bool m_touchContacts=false,m_touchBlocked=false,m_threeFingerPageSwipe=true;
    PageSwipe m_pageSwipe;
    QPointer<QQuickWindow> m_window;
    qreal m_systemBottomInset=0.;
    QString m_toolPopupCapability;
    QJSValue m_extensionInputHitTest,m_extensionDestinationHandler;
    QJSValue m_extensionContextProvider;
    QJSValue m_extensionPasteHandler;
    QPointer<QQuickItem> m_inputExclusion,m_secondaryInputExclusion,m_auxiliaryInputExclusion,m_inlineInputExclusion;
    QString m_inlineHiddenObject;
    std::optional<qint64> m_uiTabletDevice;
    struct FrontendPenTap {qint64 device;QPointF origin;QString tool;bool moved=false;};
    std::optional<FrontendPenTap> m_frontendPenTap;
    QVariantList m_tools;
    static constexpr size_t parameterPreviewBudget=16u*1024u*1024u;
    bool m_fileImportBusy=false;
    QThreadPool m_previewWorkers,m_pageWorkers;
    QCache<QString,QString> m_pagePreviews{4*1024*1024};
    QSet<QString> m_pagePreviewPending;
    QHash<QString,quint64> m_previewRevisions;
    quint64 m_notebookGeneration=0;
    QString m_notebookPath,m_notebookStatus;
    bool m_pageExportBusy=false;
    std::atomic_bool m_pageStopping{false};
    void publishPlacementRaster(const QString &id,const QImage &image);
    QCache<QString,QVariantMap> m_viewportPreviews{16*1024*1024};
    QSet<QString> m_viewportPending;
    quint64 m_viewportRevision=0;
    bool m_previewInFlight=false;
    std::shared_ptr<std::atomic_bool> m_previewCancel;
    canvas_tiles::Cache<QVariantMap> m_parameterPreviews{parameterPreviewBudget,int(canvas_tiles::side),64};
    QString m_tool, m_error;
    CanvasGestureSession m_gesture;
    bool m_diagnosticRecording=false,m_nativeReplay=false,m_quickDraw=false;
    bool m_acceptTabDown=false;
    int m_routeDepth=0;
    QByteArray m_diagnosticBytes;
    bool m_diagnosticPartial=false;
    QElapsedTimer m_diagnosticClock;
    QJsonObject m_diagnosticMetadata;
    QJsonArray m_diagnosticEvents;
    QHash<qint64,int> m_diagnosticDevices;
    bool m_diagnosticRawTruncated=false;
    QMetaObject::Connection m_diagnosticFrameConnection;
    quint64 m_diagnosticGeneration=0,m_diagnosticPreviewRequest=0;
    qsizetype m_diagnosticLastStage=-1;
    int diagnosticDevice(const QPointingDevice *device);
    void diagnosticEvent(const QString &kind,QJsonObject data);
    void diagnosticMouse(const QMouseEvent *e);
    void diagnosticKey(const QKeyEvent *e);

    QVariantMap m_interaction;
    bool m_canUndo=false,m_canRedo=false;
    QHash<QString,PreparedGroup> m_preparedGroups;
    std::unique_ptr<CanvasOrderedBounds,decltype(&canvas_ordered_bounds_free)> m_sceneBounds{nullptr,canvas_ordered_bounds_free};
    QHash<QString,qsizetype> m_sceneSlots;
    std::vector<PreparedGroup> m_preparedPreview,m_preparedOverlay,m_hover;
    canvas_media::Cache m_images;
    // One finished page for painting without a GPU, until it changes.
    struct PageImage{QImage image;QTransform transform;quint64 revision=0;};
    PageImage m_pageImage;
    QJsonArray m_order, m_liveIds, m_layerOrder;
    QString m_sceneWireRevision;
    QJsonObject m_view, m_preview;
    QString m_viewPreference,m_notebookViewKey;
    QVariantMap m_pages;
    QRectF m_sheet;
    quint64 m_pageEpoch=1;
    QThreadPool m_saveWorker;
    quint64 m_autosaveToken=0,m_saveRevision=0;
    bool m_autosaveRunning=false,m_autosavePending=false;
    QTimer m_frame, m_save, m_hold,m_penHold,m_zoomSettle,m_preloadIdle,m_nativeRotationIdle,m_zoomHudIdle,m_panHudIdle;
    QPointF m_penHoldOrigin;
    QVariantList m_penHoldSections;
    bool m_pointerSettingsMouse=false;
    std::optional<qint64> m_contextPenDevice;
    // Neighboring content is still missing; written by the render thread.
    std::shared_ptr<std::atomic<bool>> m_preloadPending=std::make_shared<std::atomic<bool>>(false);
    // Anything but the camera changed since the scene was last built.
    bool m_sceneTouched=true;
    bool m_rasterInteractive=false;
    QPointF m_holdOrigin;
    QPointF m_penHoverPosition;
    bool m_penHoverValid=false,m_nativeBarrelBridge=false,m_nativePenHoverActive=false;
    PenBarrelGesture m_barrel;
    bool m_holdMoved=false;
    int m_navCount=0;
    double m_precision=1.;
    bool m_cull=true;
    QJsonObject m_navBase;
    QPointF m_navCenter;
    double m_navSpan=1.;
    QList<qint64> m_navIds;
    bool m_rotationEnabled=true,m_zoomEnabled=true,m_snapViewRotation=true,m_navRotationAcquired=false,m_navZoomAcquired=false;
    quint64 m_navSampleTime=0;
    double m_navLastSpan=1.,m_navLastAngle=0.;
    double m_viewGuideRadius=44.,m_viewGuideAngle=0.;
    QElapsedTimer m_rotationVelocityClock,m_zoomVelocityClock;
    quint64 m_rotationSampleTime=0,m_zoomSampleTime=0,m_nativeBeginTime=0;
    std::optional<double> m_nativeRawRotation;
    canvas_zoom::AdaptiveMagnet m_rotationMagnet,m_panX,m_panY;
    bool m_snapViewPan=true;
    int m_panGuideX=-1,m_panGuideY=-1;
    QVariantList m_panGuides;
    QElapsedTimer m_panVelocityClock;
    quint64 m_panSampleTime=0;
    QPointF m_navLastCenter;
    double m_navRawRotation=0.;
    canvas_zoom::Magnet m_zoomMagnet;
    canvas_zoom::MotionGate m_motion;
    ZoomInput m_zoomInput=ZoomInput::None;
    QPointF m_zoomGestureCenter;
    double m_zoomGestureStop=0.,m_zoomRaw=1.;
    bool m_snapViewZoom=true,m_zoomGestureActive=false,m_zoomGestureLatched=false;
    QPointF m_rotationGestureCenter;
    double m_rotationGestureStart=0.;
    bool m_rotationGestureActive=false,m_rotationGestureLatched=false;
    bool m_open=false, m_drawing=false, m_tablet=false, m_navigating=false, m_fingerDraw=false, m_touchDrawing=false;
};
