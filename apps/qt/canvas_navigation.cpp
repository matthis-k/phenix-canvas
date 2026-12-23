// Moving the camera: pan, zoom and rotation, with their snapping.
#include "canvas_item.h"

bool CanvasItem::resetViewZoom() {
    if(!m_open||m_drawing||m_navigating)return false;
    const QPointF center(width()/2.,height()/2.);
    endZoomGesture();
    return std::abs(viewScale()-1.)<1.e-10||navigate(m_view,center,center,1./viewScale());
}

bool CanvasItem::resetViewRotation() {
    if(!m_open||m_drawing||m_navigating)return false;
    const QPointF center(width()/2.,height()/2.);
    endRotationGesture();
    return std::abs(viewRotation())<1.e-10||navigate(m_view,center,center,1.,false,-viewRotation());
}

QVariantList CanvasItem::viewZoomGuides() const {
    QVariantList values;
    for(const auto landmark:canvas_zoom::landmarks)values.append(landmark);
    return values;
}

void CanvasItem::setSnapViewZoom(bool enabled) {
    if(m_snapViewZoom==enabled)return;
    // The current camera is unchanged; rebase an in-progress touch session.
    m_navCount=0;endZoomGesture();m_snapViewZoom=enabled;
    QSettings().setValue("input/snapViewportZoom",enabled);emit snapViewZoomChanged();
}

void CanvasItem::setSnapViewRotation(bool value) {
    if(m_snapViewRotation==value)return;
    // Apply the new rule on the next twist, not to an existing view.
    m_navCount=0;endRotationGesture();m_snapViewRotation=value;
    QSettings().setValue("input/snapViewportRotation",value);emit snapViewRotationChanged();
}

void CanvasItem::setRotationEnabled(bool value) {
    if(m_rotationEnabled==value)return;
    // Rebase any navigation on the next contact frame; never cancel ink.
    m_navCount=0;endRotationGesture();m_rotationEnabled=value;
    QSettings().setValue("input/viewportRotation",value);emit rotationEnabledChanged();
}

void CanvasItem::setZoomEnabled(bool value) {
    if(m_zoomEnabled==value)return;
    m_navCount=0;endZoomGesture();m_zoomEnabled=value;
    QSettings().setValue("input/viewportZoom",value);emit zoomEnabledChanged();
}

bool CanvasItem::navigate(const QJsonObject &base,QPointF from,QPointF to,double factor,bool interactive,double rotation) {
    if(!canvas_navigate(json(base).constData(),from.x(),from.y(),to.x(),to.y(),factor,rotation))return false;
    reload();
    if(interactive&&m_hybrid){
        m_rasterInteractive=true;
        m_zoomSettle.start();
    }else{
        m_rasterInteractive=false;m_zoomSettle.stop();
    }
    // Coalesce pan/zoom updates rather than writing on every input event.
    if(!m_viewPreference.isEmpty())m_save.start();
    return true;
}

QPointF CanvasItem::panCorrection(const QRectF &sheet,QPointF speed,bool xMoved,bool yMoved) {
    if(!m_snapViewPan||m_sheet.isEmpty()||m_nativeReplay||m_diagnosticRecording){endPanGesture();return {};}
    // Snap the actual sheet centre or matching edges to the viewport.
    // Coordinates are Qt logical pixels (dp); infinite pages stay free.
    auto axis=[&](canvas_zoom::AdaptiveMagnet &magnet,int &guide,double center,double extent,double viewport,double velocity,bool moved){
        if(!moved&&!magnet.active())return 0.;
        const std::array<double,3> candidates{viewport/2.,extent/2.,viewport-extent/2.};
        const int nearest=int(std::min_element(candidates.begin(),candidates.end(),[&](double a,double b){
            return std::abs(a-center)<std::abs(b-center);
        })-candidates.begin());
        if(guide<0||(!magnet.active()&&guide!=nearest)){magnet.reset();guide=nearest;}
        // Express the value relative to its identified alignment guide,
        // so changing zoom/rotation cannot leave a stale edge target.
        const double error=center-candidates[guide];
        return magnet.apply(error,0.,true,velocity,canvas_zoom::panTuning)-error;
    };
    const QPointF correction(axis(m_panX,m_panGuideX,sheet.center().x(),sheet.width(),width(),speed.x(),xMoved),
                             axis(m_panY,m_panGuideY,sheet.center().y(),sheet.height(),height(),speed.y(),yMoved));
    QVariantList guides;
    auto guide=[&](const canvas_zoom::AdaptiveMagnet &magnet,int index,double viewport,bool vertical){
        if(magnet.latched()){
            const double at=index==0?viewport/2.:index==1?0.:viewport;
            guides.append(QVariantMap{{"vertical",vertical},{"position",at}});
        }
    };
    guide(m_panX,m_panGuideX,width(),true);guide(m_panY,m_panGuideY,height(),false);
    if(guides!=m_panGuides){m_panGuides=guides;emit viewPanGuidesChanged();}
    return correction;
}

QPointF CanvasItem::touchPanTarget(QPointF center,double factor,double rotation,QPointF speed) {
    if(!m_snapViewPan||m_sheet.isEmpty())return center;
    QTransform gesture;gesture.translate(center.x(),center.y());gesture.rotateRadians(rotation);
    gesture.scale(factor,factor);gesture.translate(-m_navCenter.x(),-m_navCenter.y());
    const auto sheet=gesture.map(viewTransform(m_navBase).map(QPolygonF(m_sheet))).boundingRect();
    const auto delta=center-m_navCenter;
    return center+panCorrection(sheet,speed,std::abs(delta.x())>=2.,std::abs(delta.y())>=2.);
}

bool CanvasItem::incrementalPan(QPointF pivot,QPointF delta,quint64 timestamp) {
    const auto dt=velocityInterval(m_panVelocityClock,m_panSampleTime,timestamp);
    if(dt>250.){endPanGesture();m_panSampleTime=timestamp;}
    const QPointF previous(m_panX.correction(),m_panY.correction());
    const auto rawSheet=viewTransform(m_view).mapRect(m_sheet).translated(delta-previous);
    const QPointF own(canvas_zoom::speed(delta.x(),dt),canvas_zoom::speed(delta.y(),dt));
    m_motion.update(std::hypot(own.x(),own.y()),0.,0.,dt);
    const auto correction=panCorrection(rawSheet,{m_motion.speed(own.x()),m_motion.speed(own.y())},
        delta.x()!=0.,delta.y()!=0.);
    m_panHudIdle.start();
    return navigate(m_view,pivot,pivot+delta+correction-previous,1.,true);
}

void CanvasItem::showRotationGesture(QPointF center,double start) {
    const bool latched=m_rotationMagnet.latched();
    if(m_rotationGestureActive&&m_rotationGestureCenter==center&&m_rotationGestureLatched==latched)return;
    if(!m_rotationGestureActive)m_rotationGestureStart=start;
    m_rotationGestureActive=true;
    m_rotationGestureCenter=center;
    m_rotationGestureLatched=latched;
    emit viewRotationGestureChanged();
}

void CanvasItem::hideRotationLevel() {
    if(!m_rotationGestureActive)return;
    m_rotationGestureActive=false;
    m_rotationGestureLatched=false;
    emit viewRotationGestureChanged();
}

void CanvasItem::endRotationGesture() {
    m_nativeRotationIdle.stop();
    m_nativeRawRotation.reset();
    m_rotationVelocityClock.invalidate();m_rotationSampleTime=0;
    m_rotationMagnet.reset();
    hideRotationLevel();
}

void CanvasItem::showZoomGesture(QPointF center,double radius,double angle) {
    const bool latched=m_zoomMagnet.latched();
    const double stop=latched?viewScale():0.;
    if(m_zoomGestureActive&&m_zoomGestureCenter==center&&m_zoomGestureStop==stop&&m_viewGuideRadius==radius&&m_viewGuideAngle==angle)return;
    m_viewGuideRadius=radius;m_viewGuideAngle=angle;
    m_zoomGestureStop=stop;
    m_zoomGestureActive=true;m_zoomGestureCenter=center;m_zoomGestureLatched=latched;
    emit viewZoomGestureChanged();
}

void CanvasItem::endZoomGesture() {
    m_zoomHudIdle.stop();m_zoomMagnet.reset();m_zoomInput=ZoomInput::None;m_zoomVelocityClock.invalidate();m_zoomSampleTime=0;
    if(!m_zoomGestureActive)return;
    m_zoomGestureActive=false;m_zoomGestureLatched=false;m_zoomGestureStop=0.;
    emit viewZoomGestureChanged();
}

double CanvasItem::velocityInterval(QElapsedTimer &clock,quint64 &previous,quint64 timestamp) {
    const auto elapsed=clock.isValid()?clock.restart():0;
    if(!clock.isValid())clock.start();
    const auto dt=timestamp?(timestamp>previous&&previous?timestamp-previous:0):elapsed;
    previous=timestamp;
    return double(dt);
}

bool CanvasItem::incrementalZoom(QPointF pivot,double factor,ZoomInput input,quint64 timestamp) {
    if(!std::isfinite(factor)||factor<=0.)return false;
    if(factor==1.||!m_zoomEnabled)return true;
    const double current=viewScale();
    if(m_zoomInput!=input){endZoomGesture();m_zoomInput=input;m_zoomRaw=current;
        if(input==ZoomInput::Native)m_zoomSampleTime=m_nativeBeginTime;
    }
    // Accumulate unsnapped input. Otherwise repeated small increments
    // never escape a rendered scale that has latched to a landmark.
    const double beforeRaw=m_zoomRaw;
    m_zoomRaw=std::clamp(m_zoomRaw*factor,.01,100.);
    const auto dt=velocityInterval(m_zoomVelocityClock,m_zoomSampleTime,timestamp);
    const auto own=canvas_zoom::speed(std::log(m_zoomRaw/beforeRaw),dt);
    m_motion.update(0.,own,0.,dt);
    const auto speed=m_motion.speed(own);
    const auto target=m_zoomMagnet.apply(m_zoomRaw,zoomSnapAllowed(),speed);
    if(target!=current&&!navigate(m_view,pivot,pivot,target/current,true))return false;
    showZoomGesture(pivot);
    m_zoomHudIdle.start();
    return true;
}

bool CanvasItem::handleNativeGesture(Qt::NativeGestureType kind,QPointF pivot,double value,QPointF delta,quint64 timestamp) {
    if(!m_open||m_drawing||m_navigating)return false;
    if(kind==Qt::BeginNativeGesture||kind==Qt::EndNativeGesture){
        endRotationGesture();endZoomGesture();endPanGesture();m_motion.reset();
        m_nativeBeginTime=kind==Qt::BeginNativeGesture?timestamp:0;
        m_rotationSampleTime=m_nativeBeginTime;m_panSampleTime=m_nativeBeginTime;
        return true;
    }
    if(kind==Qt::ZoomNativeGesture)return incrementalZoom(pivot,1+value,ZoomInput::Native,timestamp);
    if(kind==Qt::PanNativeGesture)return incrementalPan(pivot,delta,timestamp);
    if(kind==Qt::RotateNativeGesture){
        if(!m_rotationEnabled)return true;
        if(!std::isfinite(value))return false;
        if(value==0.)return true;
        constexpr double pi=3.14159265358979323846,turn=2.*pi;
        const auto before=viewRotation();
        double change=value*pi/180.;
        if(m_snapViewRotation){
            // Native trackpads emit incremental packets. Retain the
            // unsnapped value even while the rendered angle is latched.
            m_nativeRawRotation=m_nativeRawRotation.value_or(before)+change;
            const auto dt=velocityInterval(m_rotationVelocityClock,m_rotationSampleTime,timestamp);
            const auto own=canvas_zoom::speed(change,dt);
            m_motion.update(0.,0.,own,dt);
            const auto target=magneticRotation(*m_nativeRawRotation,m_motion.speed(own));
            change=std::remainder(target-before,turn);
        }
        showRotationGesture(pivot,before);
        // Backends should send EndNativeGesture; do not keep transient
        // chrome on-screen if an adapter omits the terminal packet.
        m_nativeRotationIdle.start();
        return std::abs(change)<1.e-10||navigate(m_view,pivot,pivot,1.,true,change);
    }
    return false;
}
