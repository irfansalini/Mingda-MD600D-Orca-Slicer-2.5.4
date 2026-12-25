#include "PrimitiveShapes.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "Point.hpp"
#include "libslic3r.h"

//! macro used to mark string used at localization, the GUI translates it when displaying
#define L(s) (s)

namespace Slic3r {
namespace {

constexpr double MIN_SIZE  = 0.1;   // [mm]
constexpr double MAX_SIZE  = 2000.; // [mm]
constexpr double MIN_WALL  = 0.05;  // [mm], minimal difference of two diameters
constexpr int    MIN_SIDES = 3;
constexpr int    MAX_SIDES = 64;

// Number of segments approximating a circle, so that the chord error stays invisible in a print.
int circle_segments(double radius)
{
    constexpr double max_deviation = 0.005; // [mm]
    const double angle = 2. * std::acos(1. - std::min(max_deviation / std::max(radius, 0.01), 0.5));
    const int    count = std::clamp(int(std::ceil(2. * PI / angle)), 48, 360);
    return (count + 3) / 4 * 4; // extremes lie on the axes, thus the bounding box is exact
}

// Revolve a profile (x = radius, y = z) around the Z axis.
// The profile is either closed (tube, torus), or it starts and ends on the axis.
// It has to be counter-clockwise when looking at the half plane with the radius pointing to the right.
indexed_triangle_set revolve(const std::vector<Vec2d> &profile, int segments, bool closed, double start_angle = 0.)
{
    indexed_triangle_set its;
    struct Ring { int first; bool pole; };
    std::vector<Ring> rings;
    rings.reserve(profile.size());
    for (const Vec2d &p : profile) {
        const bool pole = p.x() < EPSILON;
        assert(!pole || !closed);
        rings.push_back({ int(its.vertices.size()), pole });
        if (pole)
            its.vertices.emplace_back(0.f, 0.f, float(p.y()));
        else
            for (int i = 0; i < segments; ++i) {
                const double a = start_angle + 2. * PI * i / segments;
                its.vertices.emplace_back(float(p.x() * std::cos(a)), float(p.x() * std::sin(a)), float(p.y()));
            }
    }

    const size_t bands = closed ? rings.size() : rings.size() - 1;
    for (size_t r = 0; r < bands; ++r) {
        const Ring &a = rings[r];
        const Ring &b = rings[(r + 1) % rings.size()];
        for (int i = 0; i < segments; ++i) {
            const int j = (i + 1) % segments;
            if (!a.pole)
                its.indices.emplace_back(a.first + i, a.first + j, b.pole ? b.first : b.first + j);
            if (!b.pole)
                its.indices.emplace_back(a.pole ? a.first : a.first + i, b.first + j, b.first + i);
        }
    }
    return its;
}

// Regular polygon with an edge facing the front, i.e. four sides are parallel with the axes.
double polygon_start_angle(int sides) { return -0.5 * PI - PI / sides; }

indexed_triangle_set build_sphere(double diameter)
{
    const double       r        = 0.5 * diameter;
    const int          segments = circle_segments(r);
    const int          stacks   = segments / 2;
    std::vector<Vec2d> profile;
    profile.reserve(stacks + 1);
    for (int i = 0; i <= stacks; ++i) {
        const double a = -0.5 * PI + PI * i / stacks;
        profile.emplace_back(i == 0 || i == stacks ? 0. : r * std::cos(a), r + r * std::sin(a));
    }
    return revolve(profile, segments, false);
}

indexed_triangle_set build_hemisphere(double diameter)
{
    const double       r        = 0.5 * diameter;
    const int          segments = circle_segments(r);
    const int          stacks   = segments / 4;
    std::vector<Vec2d> profile { Vec2d(0., 0.) };
    for (int i = 0; i <= stacks; ++i) {
        const double a = 0.5 * PI * i / stacks;
        profile.emplace_back(i == stacks ? 0. : r * std::cos(a), r * std::sin(a));
    }
    return revolve(profile, segments, false);
}

indexed_triangle_set build_torus(double outer_diameter, double ring_thickness)
{
    const double       tube = 0.5 * ring_thickness;
    const double       axis = 0.5 * outer_diameter - tube;
    const int          tube_segments = circle_segments(tube);
    std::vector<Vec2d> profile;
    profile.reserve(tube_segments);
    for (int i = 0; i < tube_segments; ++i) {
        const double a = 2. * PI * i / tube_segments;
        profile.emplace_back(axis + tube * std::cos(a), tube + tube * std::sin(a));
    }
    return revolve(profile, circle_segments(0.5 * outer_diameter), true);
}

// Box with all edges and corners rounded.
indexed_triangle_set build_box(double x, double y, double z, double radius)
{
    indexed_triangle_set its;
    if (radius < 0.01) {
        const float hx = float(0.5 * x), hy = float(0.5 * y), h = float(z);
        its.vertices = { { -hx, -hy, 0.f }, { hx, -hy, 0.f }, { hx, hy, 0.f }, { -hx, hy, 0.f },
                         { -hx, -hy, h },   { hx, -hy, h },   { hx, hy, h },   { -hx, hy, h } };
        its.indices  = { { 0, 2, 1 }, { 0, 3, 2 }, { 4, 5, 6 }, { 4, 6, 7 }, { 0, 1, 5 }, { 0, 5, 4 },
                         { 1, 2, 6 }, { 1, 6, 5 }, { 2, 3, 7 }, { 2, 7, 6 }, { 3, 0, 4 }, { 3, 4, 7 } };
        return its;
    }

    // Stack of rounded rectangles from the bottom to the top. The bottommost and topmost are plain rectangles.
    const int    quarter = std::max(4, circle_segments(radius) / 8);
    const int    ring    = 4 * (quarter + 1);
    const double cx = 0.5 * x - radius, cy = 0.5 * y - radius;
    const double sx[4] = { 1., -1., -1., 1. }, sy[4] = { 1., 1., -1., -1. };

    auto add_corners = [&](double pz) {
        const int first = int(its.vertices.size());
        for (int c = 0; c < 4; ++c)
            its.vertices.emplace_back(float(sx[c] * cx), float(sy[c] * cy), float(pz));
        return first;
    };
    auto add_ring = [&](double r, double pz) {
        const int first = int(its.vertices.size());
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i <= quarter; ++i) {
                const double a = 0.5 * PI * (c + double(i) / quarter);
                its.vertices.emplace_back(float(sx[c] * cx + r * std::cos(a)), float(sy[c] * cy + r * std::sin(a)), float(pz));
            }
        return first;
    };

    std::vector<int> rings;
    const int bottom = add_corners(0.);
    for (int i = 1; i <= quarter; ++i) {
        const double a = 0.5 * PI * i / quarter;
        rings.push_back(add_ring(radius * std::sin(a), radius - radius * std::cos(a)));
    }
    for (int i = quarter; i >= 1; --i) {
        const double a = 0.5 * PI * i / quarter;
        rings.push_back(add_ring(radius * std::sin(a), z - radius + radius * std::cos(a)));
    }
    const int top = add_corners(z);

    its.indices.emplace_back(bottom, bottom + 2, bottom + 1);
    its.indices.emplace_back(bottom, bottom + 3, bottom + 2);
    its.indices.emplace_back(top, top + 1, top + 2);
    its.indices.emplace_back(top, top + 2, top + 3);
    for (int i = 0; i < ring; ++i) {
        const int j  = (i + 1) % ring;
        const int ci = i / (quarter + 1), cj = j / (quarter + 1);
        const int b  = rings.front(), t = rings.back();
        // connect the flat bottom and top with the closest ring
        its.indices.emplace_back(bottom + ci, b + j, b + i);
        its.indices.emplace_back(top + ci, t + i, t + j);
        if (ci != cj) {
            its.indices.emplace_back(bottom + ci, bottom + cj, b + j);
            its.indices.emplace_back(top + ci, t + j, top + cj);
        }
        for (size_t r = 0; r + 1 < rings.size(); ++r) {
            its.indices.emplace_back(rings[r] + i, rings[r] + j, rings[r + 1] + j);
            its.indices.emplace_back(rings[r] + i, rings[r + 1] + j, rings[r + 1] + i);
        }
    }
    return its;
}

// Ramp rising towards +X
indexed_triangle_set build_wedge(double x, double y, double z)
{
    const float hx = float(0.5 * x), hy = float(0.5 * y), h = float(z);
    indexed_triangle_set its;
    its.vertices = { { -hx, -hy, 0.f }, { hx, -hy, 0.f }, { hx, hy, 0.f }, { -hx, hy, 0.f }, { hx, -hy, h }, { hx, hy, h } };
    its.indices  = { { 0, 2, 1 }, { 0, 3, 2 }, { 1, 2, 5 }, { 1, 5, 4 }, { 0, 1, 4 }, { 3, 5, 2 }, { 0, 4, 5 }, { 0, 5, 3 } };
    return its;
}

} // namespace

const char *PrimitiveShape::name(PrimitiveType type)
{
    switch (type) {
    case PrimitiveType::Cube:       return L("Cube");
    case PrimitiveType::Cylinder:   return L("Cylinder");
    case PrimitiveType::Sphere:     return L("Sphere");
    case PrimitiveType::Hemisphere: return L("Hemisphere");
    case PrimitiveType::Cone:       return L("Cone");
    case PrimitiveType::Pyramid:    return L("Pyramid");
    case PrimitiveType::Prism:      return L("Prism");
    case PrimitiveType::Wedge:      return L("Wedge");
    case PrimitiveType::Tube:       return L("Tube");
    case PrimitiveType::Torus:      return L("Torus");
    default:                        assert(false); return "";
    }
}

bool PrimitiveShape::type_from_name(const std::string &shape_name, PrimitiveType &type)
{
    for (int i = 0; i < int(PrimitiveType::Count); ++i)
        if (shape_name == name(PrimitiveType(i))) {
            type = PrimitiveType(i);
            return true;
        }
    return false;
}

const std::vector<PrimitiveParam> &PrimitiveShape::params(PrimitiveType type)
{
    static const PrimitiveParam width    { L("Width (X)"), 1., MIN_SIZE, MAX_SIZE };
    static const PrimitiveParam depth    { L("Depth (Y)"), 1., MIN_SIZE, MAX_SIZE };
    static const PrimitiveParam height   { L("Height (Z)"), 1., MIN_SIZE, MAX_SIZE };
    static const PrimitiveParam diameter { L("Diameter"), 1., MIN_SIZE, MAX_SIZE };
    static const std::vector<PrimitiveParam> tables[size_t(PrimitiveType::Count)] = {
        /* Cube       */ { width, depth, height, { L("Corner radius"), 0., 0., MAX_SIZE } },
        /* Cylinder   */ { diameter, height },
        /* Sphere     */ { diameter },
        /* Hemisphere */ { diameter },
        /* Cone       */ { { L("Bottom diameter"), 1., MIN_SIZE, MAX_SIZE }, { L("Top diameter"), 0., 0., MAX_SIZE }, height },
        /* Pyramid    */ { { L("Sides"), 4., double(MIN_SIDES), double(MAX_SIDES), true }, { L("Diameter (corners)"), 1., MIN_SIZE, MAX_SIZE }, height },
        /* Prism      */ { { L("Sides"), 6., double(MIN_SIDES), double(MAX_SIDES), true }, { L("Diameter (corners)"), 1., MIN_SIZE, MAX_SIZE }, height },
        /* Wedge      */ { width, depth, height },
        /* Tube       */ { { L("Outer diameter"), 1., MIN_SIZE + MIN_WALL, MAX_SIZE }, { L("Inner diameter"), 0.75, MIN_SIZE, MAX_SIZE }, height },
        /* Torus      */ { { L("Outer diameter"), 1., MIN_SIZE, MAX_SIZE }, { L("Ring thickness"), 0.25, 0.04, MAX_SIZE } }
    };
    assert(type >= PrimitiveType::Cube && type < PrimitiveType::Count);
    return tables[size_t(type)];
}

PrimitiveShape PrimitiveShape::make_default(PrimitiveType type, double nominal_size)
{
    PrimitiveShape shape;
    shape.type = type;
    const std::vector<PrimitiveParam> &defs = params(type);
    for (size_t i = 0; i < defs.size(); ++i)
        shape.values[i] = defs[i].is_count ? defs[i].default_ratio : defs[i].default_ratio * nominal_size;
    shape.sanitize();
    return shape;
}

void PrimitiveShape::sanitize()
{
    const std::vector<PrimitiveParam> &defs = params(type);
    for (size_t i = 0; i < defs.size(); ++i) {
        double &v = values[i];
        if (!std::isfinite(v))
            v = defs[i].min_value;
        if (defs[i].is_count)
            v = std::round(v);
        v = std::clamp(v, defs[i].min_value, defs[i].max_value);
    }

    switch (type) {
    case PrimitiveType::Cube:
        // keep a small flat face so that no edge collapses
        values[3] = std::min(values[3], 0.49 * std::min({ values[0], values[1], values[2] }));
        break;
    case PrimitiveType::Tube:
        values[1] = std::min(values[1], values[0] - MIN_WALL);
        break;
    case PrimitiveType::Torus:
        // keep the hole open
        values[1] = std::min(values[1], 0.49 * values[0]);
        break;
    default: break;
    }
}

indexed_triangle_set PrimitiveShape::make_mesh() const
{
    PrimitiveShape s = *this;
    s.sanitize();
    const auto &v = s.values;
    switch (type) {
    case PrimitiveType::Cube:       return build_box(v[0], v[1], v[2], v[3]);
    case PrimitiveType::Cylinder:   return revolve({ { 0., 0. }, { 0.5 * v[0], 0. }, { 0.5 * v[0], v[1] }, { 0., v[1] } }, circle_segments(0.5 * v[0]), false);
    case PrimitiveType::Sphere:     return build_sphere(v[0]);
    case PrimitiveType::Hemisphere: return build_hemisphere(v[0]);
    case PrimitiveType::Cone: {
        const int segments = circle_segments(0.5 * std::max(v[0], v[1]));
        if (v[1] < 0.01) // sharp tip
            return revolve({ { 0., 0. }, { 0.5 * v[0], 0. }, { 0., v[2] } }, segments, false);
        return revolve({ { 0., 0. }, { 0.5 * v[0], 0. }, { 0.5 * v[1], v[2] }, { 0., v[2] } }, segments, false);
    }
    case PrimitiveType::Pyramid:
        return revolve({ { 0., 0. }, { 0.5 * v[1], 0. }, { 0., v[2] } }, int(v[0]), false, polygon_start_angle(int(v[0])));
    case PrimitiveType::Prism:
        return revolve({ { 0., 0. }, { 0.5 * v[1], 0. }, { 0.5 * v[1], v[2] }, { 0., v[2] } }, int(v[0]), false, polygon_start_angle(int(v[0])));
    case PrimitiveType::Wedge:      return build_wedge(v[0], v[1], v[2]);
    case PrimitiveType::Tube:
        return revolve({ { 0.5 * v[1], 0. }, { 0.5 * v[0], 0. }, { 0.5 * v[0], v[2] }, { 0.5 * v[1], v[2] } }, circle_segments(0.5 * v[0]), true);
    case PrimitiveType::Torus:      return build_torus(v[0], v[1]);
    default:                        assert(false); return {};
    }
}

} // namespace Slic3r
