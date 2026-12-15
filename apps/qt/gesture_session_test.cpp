#include "gesture_session.h"
#include "zoom_landmarks.h"

#include <cstdio>

int main() {
    bool ok = true;
    auto check = [&](bool condition, const char *name) {
        if (!condition) {
            std::fprintf(stderr, "Gesture session failed: %s\n", name);
            ok = false;
        }
    };
    CanvasGestureSession gesture;
    const QJsonObject invocation{{"operation", "add"}};
    gesture.begin("selection", invocation);
    const auto epoch = gesture.epoch();
    CanvasPointerSample first{}, second{};
    first.time_ms = 10;
    second.time_ms = 20;
    gesture.append(first);
    auto tail = gesture.previewTail();
    check(tail.epoch == epoch && tail.offset == 0 && tail.count == 1
        && tail.samples && tail.samples[0].time_ms == 10, "new gesture submits first sample");
    gesture.acceptPreview();
    tail = gesture.previewTail();
    check(tail.offset == 1 && tail.count == 0 && !tail.samples, "no new samples submit a null tail");

    gesture.append(second);
    tail = gesture.previewTail();
    check(tail.epoch == epoch && tail.offset == 1 && tail.count == 1
        && tail.samples && tail.samples[0].time_ms == 20, "next preview submits only the suffix");
    gesture.restartPreview();
    tail = gesture.previewTail();
    check(tail.epoch == epoch && tail.offset == 0 && tail.count == 2, "packet failure retries the full stream");
    check(gesture.tool() == "selection" && gesture.invocation() == invocation
        && gesture.samples().size() == 2 && gesture.samples().front().time_ms == 10,
        "recorded invocation and full sample stream survive preview adoption and retry");

    gesture.acceptPreview();
    gesture.clear();
    tail = gesture.previewTail();
    check(gesture.invocation().isEmpty() && gesture.samples().empty()
        && tail.count == 0 && tail.offset == 0, "cancel clears input and pending suffix");
    gesture.begin("ink", {});
    check(gesture.tool() == "ink" && gesture.epoch() == epoch + 1,
        "next stroke resolves its own tool and starts a distinct preview epoch");
    using namespace canvas_zoom;
    const auto close=[](double a,double b){return std::abs(a-b)<1.e-10;};
    check(close(tolerance(12.,5.,5.,40.),12.)&&close(tolerance(12.,40.,5.,40.),0.),"adaptive endpoints");
    check(close(tolerance(12.,22.5,5.,40.),6.),"smoothstep midpoint");
    AdaptiveMagnet pan;
    check(close(pan.apply(96.,100.,true,150.,panTuning),96.)&&!pan.latched(),"fast pan passes freely");
    check(close(pan.apply(97.,100.,true,5.,panTuning),100.)&&pan.latched(),"slow pan acquires");
    check(close(pan.apply(108.,100.,true,5.,panTuning),100.)&&pan.latched(),"slow pan holds within release");
    const auto release=pan.apply(111.,100.,true,5.,panTuning);
    check(!pan.latched()&&release>100.&&release<111.,"slow crossing releases with spatial transition");
    check(!pan.latched()&&close(pan.apply(130.,100.,true,5.,panTuning),130.),"residual fully decays");
    check(close(pan.apply(104.,100.,true,5.,panTuning),100.)&&pan.latched(),"reversal reacquires");
    check(close(pan.apply(104.,100.,false,5.,panTuning),104.)&&!pan.latched(),"toggle clears correction");
    AdaptiveMagnet rotate;
    check(close(rotate.apply(82.*degree,90.*degree,true,2.*degree,rotationTuning),90.*degree),"slow rotation captures");
    rotate.apply(83.*degree,90.*degree,true,80.*degree,rotationTuning);
    check(!rotate.latched(),"fast rotation releases");
    rotate.apply(84.*degree,90.*degree,true,1.*degree,rotationTuning);
    check(rotate.latched(),"reversal toward target permits reacquisition");
    Magnet zoom;
    check(close(zoom.apply(1.324,true,.9),1.324)&&!zoom.latched(),"fast zoom passes through landmark");
    check(close(zoom.apply(1.325,true,.04),4./3.)&&zoom.latched(),"slow zoom acquires landmark");
    check(close(zoom.apply(1.34,true,.2),4./3.)&&zoom.latched(),"adaptive retention");
    zoom.apply(1.341,true,.6);
    check(!zoom.latched(),"acceleration releases zoom");
    zoom.apply(1.342,true,.04);
    check(!zoom.latched(),"outward movement cannot re-latch");
    check(close(zoom.apply(1.42,true,.04),1.42)&&!zoom.latched(),"zoom recovery ends");
    check(speed(0.,0.)==0.&&!std::isfinite(speed(.01,0.)),"duplicate timestamp cannot acquire during movement");
    check(close(speed(.01,100.),.1),"velocity in seconds");
    return ok ? 0 : 1;
}
