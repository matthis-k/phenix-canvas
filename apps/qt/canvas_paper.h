#pragma once

#include <QColor>
#include <QLineF>
#include <QList>
#include <QPainter>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QTransform>
#include <QVariantMap>
#include <cmath>

namespace canvas_paper {
enum class Pattern { Plain, Ruled, Grid, Hex, Dots };

struct Style {
    Pattern pattern = Pattern::Plain;
    QColor color = QColor("#faf9f4");
    double x = 32., y = 32.;

    static Style fromPreferences(const QVariantMap &values) {
        Style s;
        const int pattern = values.value("pattern").toInt();
        if (pattern >= int(Pattern::Plain) && pattern <= int(Pattern::Dots))
            s.pattern = Pattern(pattern);
        if (values.value("customColor").toBool()) {
            const QColor custom(values.value("color").toString());
            if (custom.isValid() && custom.alpha() == 255) s.color = custom;
        }
        auto pitch = [&](const char *key) {
            bool valid = false;
            const double n = values.value(key).toDouble(&valid);
            return valid && std::isfinite(n) ? qBound(8., n, 512.) : 32.;
        };
        s.x = pitch("x");
        s.y = pitch("y");
        return s;
    }

    QColor mark() const {
        // Opaque low-contrast marks, equally usable on light and dark paper.
        auto channel = [light = qGray(color.rgb()) < 128](int c) {
            return (c * 82 + (light ? 255 : 0) * 18) / 100;
        };
        return QColor(channel(color.red()), channel(color.green()), channel(color.blue()));
    }

    bool operator==(const Style &other) const {
        return pattern == other.pattern && color == other.color && x == other.x && y == other.y;
    }
};

inline double firstMark(double min, double pitch) { return std::floor(min / pitch) * pitch; }

// Enumerate visible marks only. The view and pattern phase share the
// document origin; no paper geometry enters the retained artwork renderer.
template<class Line, class Dot>
void visit(const Style &s, const QTransform &view, const QRectF &bounds, Line line, Dot dot) {
    if (s.pattern == Pattern::Plain || bounds.isEmpty()) return;
    bool invertible = false;
    const auto inverse = view.inverted(&invertible);
    const auto scale = QLineF(view.map(QPointF()), view.map(QPointF(1, 0))).length();
    if (!invertible || !std::isfinite(scale) || scale <= 0.) return;
    const auto visible = inverse.mapRect(bounds);
    // Bound the density and suppress patterns once marks visually merge.
    const double minimum = s.pattern == Pattern::Dots || s.pattern == Pattern::Hex ? 10. : 5.;
    const bool usesX = s.pattern == Pattern::Grid || s.pattern == Pattern::Hex || s.pattern == Pattern::Dots;
    const bool usesY = s.pattern != Pattern::Hex;
    if ((usesX && s.x * scale < minimum) || (usesY && s.y * scale < minimum)) return;
    const auto world = visible.adjusted(-2*s.x, -2*s.y, 2*s.x, 2*s.y);
    // Convert to a bounded integral iteration count, not a floating-point
    // loop termination condition (adjacent pitches can coincide at extremes).
    if (!std::isfinite(world.left()) || !std::isfinite(world.top()) ||
        !std::isfinite(world.width()) || !std::isfinite(world.height())) return;
    auto count = [](double extent, double pitch) { return int(qBound(0., std::ceil(extent/pitch)+1., 2048.)); };
    const double x0 = firstMark(world.left(), s.x), y0 = firstMark(world.top(), s.y);
    const int nx = count(world.width(),s.x), ny = count(world.height(),s.y);
    const QRectF expanded=bounds.adjusted(-2,-2,2,2);
    auto segment = [&](QPointF a, QPointF b) { line(view.map(a),view.map(b)); };
    if (s.pattern == Pattern::Ruled || s.pattern == Pattern::Grid) {
        for (int i=0; i<ny; ++i) {
            const double y=y0+i*s.y;
            segment({world.left(),y},{world.right(),y});
        }
        if (s.pattern == Pattern::Grid) for (int i=0; i<nx; ++i) {
            const double x=x0+i*s.x;
            segment({x,world.top()},{x,world.bottom()});
        }
    } else if (s.pattern == Pattern::Dots) {
        if (nx*ny > 180000) return;
        for(int j=0;j<ny;++j) for(int i=0;i<nx;++i) {
            const QPointF point=view.map(QPointF(x0+i*s.x,y0+j*s.y));
            if (expanded.contains(point)) dot(point);
        }
    } else {
        // Flat-top hexagon side length is x. Emit three edges per
        // center from the staggered lattice, so shared edges draw once.
        const double a=s.x, b=a*std::sqrt(3.)/2., dx=1.5*a, dy=2*b;
        const double col=std::floor(world.left()/dx), row=std::floor(world.top()/dy);
        const int cols=count(world.width(),dx), rows=count(world.height(),dy);
        if (cols*rows > 60000) return;
        for(int i=0;i<cols;++i) for(int j=0;j<rows;++j) {
            const QPointF c((col+i)*dx,(row+j)*dy+(std::fmod(std::abs(col+i),2.)>=1.?b:0.));
            segment(c+QPointF(-a/2.,b),c+QPointF(a/2.,b));
            segment(c+QPointF(a/2.,b),c+QPointF(a,0));
            segment(c+QPointF(a,0),c+QPointF(a/2.,-b));
        }
    }
}

inline void paint(QPainter *p, const Style &style, const QTransform &view, const QRectF &bounds) {
    p->save();
    const auto color=style.mark();
    p->setPen(QPen(color,1.));
    visit(style,view,bounds,
        [&](QPointF a,QPointF b){p->drawLine(a,b);},
        [&](QPointF c){p->fillRect(QRectF(c-QPointF(1.25,1.25),QSizeF(2.5,2.5)),color);});
    p->restore();
}

class SceneMarks : public QSGGeometryNode {
public:
    SceneMarks():m_geometry(QSGGeometry::defaultAttributes_Point2D(),0) {
        m_geometry.setDrawingMode(QSGGeometry::DrawTriangles);
        setGeometry(&m_geometry);
        setMaterial(&m_material);
    }
    void sync(const Style &style, const QTransform &view, const QRectF &bounds) {
        if (m_ready && style==m_style && view==m_view && bounds==m_bounds) return;
        m_ready=true;m_style=style;m_view=view;m_bounds=bounds;
        QList<QPointF> vertices;
        auto quad=[&](QPointF a,QPointF b,QPointF c,QPointF d){vertices<<a<<b<<c<<a<<c<<d;};
        visit(style,view,bounds,
            [&](QPointF a,QPointF b){
                const QPointF delta=b-a;
                const double len=std::hypot(delta.x(),delta.y());
                if (len>0.) {
                    const QPointF n(-delta.y()*.5/len,delta.x()*.5/len);
                    quad(a+n,b+n,b-n,a-n);
                }
            },
            [&](QPointF c){quad(c+QPointF(-1.25,-1.25),c+QPointF(1.25,-1.25),
                               c+QPointF(1.25,1.25),c+QPointF(-1.25,1.25));});
        m_geometry.allocate(int(vertices.size()));
        auto *points=m_geometry.vertexDataAsPoint2D();
        for(const auto &v:vertices) (points++)->set(float(v.x()),float(v.y()));
        m_material.setColor(style.mark());
        markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    }

private:
    bool m_ready=false;
    Style m_style;
    QTransform m_view;
    QRectF m_bounds;
    QSGGeometry m_geometry;
    QSGFlatColorMaterial m_material;
};
} // namespace canvas_paper
