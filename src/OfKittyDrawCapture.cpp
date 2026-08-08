#include "OfKittyDrawCapture.h"

#include "Runtime.h"
#include "ofxEnTTKit_all.h"

#include "systems/paint_resolver.h"
#include "systems/shape_paint_helpers.h"

#include "ofRendererCollection.h"

#include <algorithm>

namespace ofkitty {
namespace {

enum class SlotKind { Rectangle, Path };

struct SlotState {
    SlotKind     kind     { SlotKind::Rectangle };
    entt::entity entity   { entt::null };

    // Last value code wrote for this slot, per primitive kind. A captured
    // field is considered user-edited ("pinned") when the live ECS field
    // diverges from this; see mergeField().
    ecs::rectangle_component  codeRect {};
    ecs::path_component       codePath {};
    ecs::ShapePaintParams     lastCodePaint {};
};

struct CaptureSession {
    int  depth      { 0 };
    int  slotIndex  { 0 };
    bool appliedView { false };

    std::vector<SlotState>                slots;
    std::shared_ptr<ofBaseRenderer>       savedRenderer;
    std::shared_ptr<ofRendererCollection>   captureRenderer;
};

CaptureSession& session()
{
    static CaptureSession s;
    return s;
}

ofBaseRenderer* drawTarget()
{
    auto& s = session();
    return s.savedRenderer ? s.savedRenderer.get() : nullptr;
}

static bool commandEqual(const ofPath::Command& x, const ofPath::Command& y)
{
    if (x.type != y.type) return false;
    switch (x.type) {
        case ofPath::Command::moveTo:
        case ofPath::Command::lineTo:
        case ofPath::Command::curveTo:
        case ofPath::Command::close:
            return x.to == y.to;
        case ofPath::Command::bezierTo:
        case ofPath::Command::quadBezierTo:
            return x.to == y.to && x.cp1 == y.cp1 && x.cp2 == y.cp2;
        case ofPath::Command::arc:
        case ofPath::Command::arcNegative:
            return x.to == y.to
                && x.radiusX == y.radiusX && x.radiusY == y.radiusY
                && x.angleBegin == y.angleBegin && x.angleEnd == y.angleEnd;
    }
    return false;
}

bool pathGeomEqual(const ofPath& a, const ofPath& b)
{
    const auto& ca = a.getCommands();
    const auto& cb = b.getCommands();
    if (ca.size() != cb.size()) return false;
    for (size_t i = 0; i < ca.size(); ++i)
        if (!commandEqual(ca[i], cb[i])) return false;
    return true;
}

ecs::ShapePaintParams paintParamsFromStyle(const ofStyle& style,
                                           const ecs::ShapePaintParams* prev)
{
    ecs::ShapePaintParams p;
    p.strokeWidth = style.lineWidth;
    p.strokeColor = ofColor(style.color);
    if (style.bFill) {
        p.filled    = true;
        p.stroked   = false;
        p.fillColor = ofColor(style.color);
    } else {
        p.filled  = false;
        p.stroked = true;
        if (prev)
            p.fillColor = prev->fillColor;
    }
    return p;
}

ecs::ShapePaintParams toShapePaintParams(const ecs::ResolvedShapePaint& paint)
{
    ecs::ShapePaintParams p;
    p.filled      = paint.fill;
    p.stroked     = paint.stroke;
    p.fillColor   = ofColor(paint.fillColor);
    p.strokeColor = ofColor(paint.strokeColor);
    p.strokeWidth = paint.strokeWidth;
    return p;
}

ecs::rectangle_component makeRect(float x, float y, float w, float h, const ofStyle& style)
{
    ecs::rectangle_component rc(x, y, w, h);
    rc.rectMode = style.rectMode;
    return rc;
}

ecs::path_component makePath(const ofPath& shape)
{
    ecs::path_component pc;
    pc.path   = shape;
    pc.closed = std::any_of(shape.getCommands().begin(), shape.getCommands().end(),
                            [](const ofPath::Command& c) {
                                return c.type == ofPath::Command::close;
                            });
    return pc;
}

// ---------------------------------------------------------------------------
// Code (+) overrides merge.
// ---------------------------------------------------------------------------
template <class T>
void mergeField(T& live, T& lastCode, const T& code)
{
    if (live == lastCode)
        live = code;
    lastCode = code;
}

void mergePaintParams(ecs::ShapePaintParams& live,
                      ecs::ShapePaintParams& lastCode,
                      const ecs::ShapePaintParams& code)
{
    mergeField(live.filled,      lastCode.filled,      code.filled);
    mergeField(live.stroked,     lastCode.stroked,     code.stroked);
    mergeField(live.fillColor,   lastCode.fillColor,   code.fillColor);
    mergeField(live.strokeColor, lastCode.strokeColor, code.strokeColor);
    mergeField(live.strokeWidth, lastCode.strokeWidth, code.strokeWidth);
}

void mergeRect(ecs::rectangle_component& live,
               ecs::rectangle_component& lastCode,
               const ecs::rectangle_component& code)
{
    mergeField(live.x,            lastCode.x,            code.x);
    mergeField(live.y,            lastCode.y,            code.y);
    mergeField(live.width,        lastCode.width,        code.width);
    mergeField(live.height,       lastCode.height,       code.height);
    mergeField(live.cornerRadius, lastCode.cornerRadius, code.cornerRadius);
    mergeField(live.rectMode,     lastCode.rectMode,     code.rectMode);
}

void mergePath(ecs::path_component& live,
               ecs::path_component& lastCode,
               const ecs::path_component& code)
{
    if (pathGeomEqual(live.path, lastCode.path))
        live.path = code.path;
    lastCode.path = code.path;

    mergeField(live.closed, lastCode.closed, code.closed);
}

void mergeEntityPaint(entt::registry& reg,
                      entt::entity e,
                      ecs::ShapePaintParams& lastCode,
                      const ecs::ShapePaintParams& code)
{
    ecs::ShapePaintParams live = reg.any_of<ecs::fill_component, ecs::stroke_component>(e)
        ? toShapePaintParams(ecs::resolveShapePaint(reg, e))
        : ecs::ShapePaintParams{};
    mergePaintParams(live, lastCode, code);
    ecs::setShapePaint(reg, e, live);
}

void applyPaintToTarget(ofBaseRenderer* target,
                        const ecs::ResolvedShapePaint& paint,
                        ofRectMode rectMode = OF_RECTMODE_CORNER)
{
    ofStyle style = target->getStyle();
    style.bFill     = paint.fill;
    style.color     = paint.fill ? paint.fillColor : paint.strokeColor;
    style.lineWidth = paint.strokeWidth;
    style.rectMode  = rectMode;
    target->setStyle(style);
}

void clearEntityPaint(entt::registry& reg, entt::entity e)
{
    if (reg.all_of<ecs::fill_component>(e))
        reg.remove<ecs::fill_component>(e);
    if (reg.all_of<ecs::stroke_component>(e))
        reg.remove<ecs::stroke_component>(e);
}

entt::entity ensureEntity(SlotKind kind, const std::string& label)
{
    auto& s   = session();
    auto& reg = runtime().registry();

    if (s.slotIndex >= static_cast<int>(s.slots.size()))
        s.slots.resize(s.slotIndex + 1);

    SlotState& slot = s.slots[s.slotIndex];

    if (slot.entity != entt::null && reg.valid(slot.entity) && slot.kind != kind) {
        if (slot.kind == SlotKind::Rectangle)
            reg.remove<ecs::rectangle_component>(slot.entity);
        else
            reg.remove<ecs::path_component>(slot.entity);
        clearEntityPaint(reg, slot.entity);
        slot.codeRect      = ecs::rectangle_component{};
        slot.codePath      = ecs::path_component{};
        slot.lastCodePaint = ecs::ShapePaintParams{};
    }
    slot.kind = kind;

    if (slot.entity == entt::null || !reg.valid(slot.entity)) {
        slot.entity = reg.create();
        reg.emplace<ecs::named_entity>(slot.entity, label);
        reg.emplace<ecs::selectable_component>(slot.entity, false);
        reg.emplace<ecs::render_component>(slot.entity, 0, false, true);
        reg.emplace<ecs::drawable>(slot.entity);
    }

    return slot.entity;
}

void captureRectangle(float x, float y, float z, float w, float h, const ofStyle& style)
{
    auto& s   = session();
    auto& reg = runtime().registry();
    auto* tgt = drawTarget();
    if (!tgt)
        return;

    const entt::entity e = ensureEntity(SlotKind::Rectangle, "Rectangle");
    SlotState& slot      = s.slots[s.slotIndex];

    const ecs::rectangle_component codeRect = makeRect(x, y, w, h, style);
    const ecs::ShapePaintParams codePaint   = paintParamsFromStyle(style, &slot.lastCodePaint);
    (void)z;

    if (!reg.all_of<ecs::rectangle_component>(e)) {
        reg.emplace<ecs::rectangle_component>(e, codeRect);
        slot.codeRect = codeRect;
        ecs::setShapePaint(reg, e, codePaint);
        slot.lastCodePaint = codePaint;
    } else {
        mergeRect(reg.get<ecs::rectangle_component>(e), slot.codeRect, codeRect);
        mergeEntityPaint(reg, e, slot.lastCodePaint, codePaint);
    }

    const ecs::rectangle_component& drawRect = reg.get<ecs::rectangle_component>(e);
    const ecs::ResolvedShapePaint   paint    = ecs::resolveShapePaint(reg, e);

    if (reg.all_of<ecs::named_entity>(e))
        reg.get<ecs::named_entity>(e).setName("Rectangle");

    const ofStyle saved = tgt->getStyle();
    applyPaintToTarget(tgt, paint, drawRect.rectMode);
    tgt->drawRectangle(drawRect.x, drawRect.y, 0.f, drawRect.width, drawRect.height);
    tgt->setStyle(saved);

    ++s.slotIndex;
}

void capturePath(const ofPath& shape, const ofStyle& style)
{
    auto& s   = session();
    auto& reg = runtime().registry();
    auto* tgt = drawTarget();
    if (!tgt)
        return;

    const entt::entity e = ensureEntity(SlotKind::Path, "Path");
    SlotState& slot      = s.slots[s.slotIndex];

    const ecs::path_component   codePath  = makePath(shape);
    const ecs::ShapePaintParams codePaint = paintParamsFromStyle(style, &slot.lastCodePaint);

    if (!reg.all_of<ecs::path_component>(e)) {
        reg.emplace<ecs::path_component>(e, codePath);
        slot.codePath = codePath;
        const int res = shape.getCurveResolution();
        if (res > 0 && res != ecs::kDefaultCurveResolution)
            reg.emplace<ecs::curve_resolution_component>(e, ecs::curve_resolution_component{res});
        ecs::setShapePaint(reg, e, codePaint);
        slot.lastCodePaint = codePaint;
    } else {
        mergePath(reg.get<ecs::path_component>(e), slot.codePath, codePath);
        mergeEntityPaint(reg, e, slot.lastCodePaint, codePaint);
    }

    auto& drawPath = reg.get<ecs::path_component>(e);
    drawPath.path.setCurveResolution(ecs::curveResolutionOf(reg, e));
    const ecs::ResolvedShapePaint paint = ecs::resolveShapePaint(reg, e);

    if (reg.all_of<ecs::named_entity>(e))
        reg.get<ecs::named_entity>(e).setName("Path");

    const ofStyle saved = tgt->getStyle();
    applyPaintToTarget(tgt, paint);
    tgt->draw(drawPath.path);
    tgt->setStyle(saved);

    ++s.slotIndex;
}

class OfKittyCaptureRenderer : public ofRendererCollection {
public:
    void drawRectangle(float x, float y, float z, float w, float h) const override
    {
        captureRectangle(x, y, z, w, h, getStyle());
    }

    void draw(const ofPath& shape) const override
    {
        capturePath(shape, getStyle());
    }
};

void trimStaleSlots()
{
    auto& s   = session();
    auto& reg = runtime().registry();

    while (static_cast<int>(s.slots.size()) > s.slotIndex) {
        const entt::entity doomed = s.slots.back().entity;
        s.slots.pop_back();
        if (doomed != entt::null && reg.valid(doomed))
            reg.destroy(doomed);
    }
}

} // namespace

void begin()
{
    auto& s = session();

    if (s.depth == 0) {
        s.slotIndex   = 0;
        s.appliedView = false;

        s.savedRenderer   = ofGetCurrentRenderer();
        if (auto* mv = runtime().mainView2D()) {
            const auto& v = mv->view2D;
            s.savedRenderer->pushMatrix();
            s.savedRenderer->translate(v.ox, v.oy, 0.f);
            s.savedRenderer->scale(v.zoom_, v.zoom_, 1.f);
            s.appliedView = true;
        }

        s.captureRenderer = std::make_shared<OfKittyCaptureRenderer>();
        s.captureRenderer->renderers.push_back(s.savedRenderer);
        ofSetCurrentRenderer(s.captureRenderer, false);
    }

    ++s.depth;
}

void end()
{
    auto& s = session();
    if (s.depth <= 0)
        return;

    --s.depth;
    if (s.depth > 0)
        return;

    trimStaleSlots();

    if (s.appliedView && s.savedRenderer) {
        s.savedRenderer->popMatrix();
        s.appliedView = false;
    }

    if (s.savedRenderer) {
        ofSetCurrentRenderer(s.savedRenderer, false);
        s.savedRenderer.reset();
    }
    s.captureRenderer.reset();
}

} // namespace ofkitty
