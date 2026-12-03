#include "gesture_session.h"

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
    return ok ? 0 : 1;
}
