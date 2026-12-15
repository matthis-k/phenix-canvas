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
    canvas_zoom::Magnet zoom;
    check(zoom.apply(1.324,true,.9)==1.324&&!zoom.latched(),"fast zoom passes through landmark");
    check(zoom.apply(1.325,true,.04)==4./3.&&zoom.latched(),"slow zoom acquires landmark");
    check(zoom.apply(1.34,true,.3)==4./3.&&zoom.latched(),"velocity hysteresis holds existing snap");
    check(zoom.apply(1.34,true,.6)==1.34&&!zoom.latched(),"acceleration immediately releases zoom snap");
    check(zoom.apply(1.34,true,.3)==1.34&&!zoom.latched(),"release band does not acquire a new snap");
    check(zoom.apply(1.34,true,.04)==4./3.&&zoom.latched(),"slowing down can reacquire");
    check(zoom.apply(1.42,true,.04)==1.42&&!zoom.latched(),"distance releases even at low velocity");
    check(canvas_zoom::speed(0.,0.)==0.&&!std::isfinite(canvas_zoom::speed(.01,0.)),"duplicate timestamp cannot acquire during movement");
    check(std::abs(canvas_zoom::speed(.01,100.)-.1)<1.e-12,"raw velocity uses elapsed seconds");
    return ok ? 0 : 1;
}
