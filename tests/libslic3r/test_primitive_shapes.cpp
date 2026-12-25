#include <catch2/catch_all.hpp>

#include <cmath>

#include "libslic3r/PrimitiveShapes.hpp"
#include "libslic3r/TriangleMesh.hpp"

using namespace Slic3r;
using Catch::Approx;

namespace {

PrimitiveShape shape(PrimitiveType type, std::array<double, 4> values)
{
    PrimitiveShape s;
    s.type   = type;
    s.values = values;
    return s;
}

// Every directed edge has to be matched by exactly one opposite edge: closed, manifold and consistently oriented.
bool is_closed_and_oriented(const indexed_triangle_set &its)
{
    std::map<std::pair<int, int>, int> edges;
    for (const auto &t : its.indices)
        for (int i = 0; i < 3; ++i)
            ++edges[{ t[i], t[(i + 1) % 3] }];
    for (const auto &e : edges) {
        auto opposite = edges.find({ e.first.second, e.first.first });
        if (e.second != 1 || opposite == edges.end() || opposite->second != 1)
            return false;
    }
    return true;
}

void check_solid(const PrimitiveShape &s)
{
    const indexed_triangle_set its = s.make_mesh();
    INFO(PrimitiveShape::name(s.type) << " " << s.values[0] << " " << s.values[1] << " " << s.values[2] << " " << s.values[3]);
    REQUIRE(!its.indices.empty());
    CHECK(is_closed_and_oriented(its));
    CHECK(its_num_open_edges(its) == 0);
    CHECK(its_volume(its) > 0.f);
    indexed_triangle_set copy = its;
    CHECK(its_remove_degenerate_faces(copy) == 0);
    CHECK(its_merge_vertices(copy) == 0);
    CHECK(bounding_box(its).min.z() == Approx(0.).margin(1e-4));
}

} // namespace

TEST_CASE("Default primitives are valid solids", "[PrimitiveShapes]")
{
    for (int i = 0; i < int(PrimitiveType::Count); ++i)
        for (double size : { 1., 20., 300. })
            check_solid(PrimitiveShape::make_default(PrimitiveType(i), size));
}

TEST_CASE("Nonsense dimensions are fixed to a valid solid", "[PrimitiveShapes]")
{
    const double nan = std::nan("");
    for (int i = 0; i < int(PrimitiveType::Count); ++i)
        for (const std::array<double, 4> &values : { std::array<double, 4>{ 0., 0., 0., 0. }, { -5., -5., -5., -5. }, { 1e9, 1e9, 1e9, 1e9 },
                                                     { 10., 10., 10., 10. }, { 5., 50., 5., 50. }, { nan, nan, nan, nan } })
            check_solid([&] { auto s = shape(PrimitiveType(i), values); s.sanitize(); return s; }());
}

TEST_CASE("Primitives have the requested size", "[PrimitiveShapes]")
{
    auto size = [](const PrimitiveShape &s) { return Vec3d(bounding_box(s.make_mesh()).size()); };
    auto check = [&](const PrimitiveShape &s, const Vec3d &expected) {
        INFO(PrimitiveShape::name(s.type));
        CHECK((size(s) - expected).norm() < 1e-3);
    };
    check(shape(PrimitiveType::Cube, { 10., 20., 30., 0. }), { 10., 20., 30. });
    check(shape(PrimitiveType::Cube, { 10., 20., 30., 3. }), { 10., 20., 30. });
    check(shape(PrimitiveType::Cylinder, { 10., 25. }), { 10., 10., 25. });
    check(shape(PrimitiveType::Sphere, { 15. }), { 15., 15., 15. });
    check(shape(PrimitiveType::Hemisphere, { 15. }), { 15., 15., 7.5 });
    check(shape(PrimitiveType::Cone, { 10., 0., 12. }), { 10., 10., 12. });
    check(shape(PrimitiveType::Cone, { 10., 16., 12. }), { 16., 16., 12. });
    check(shape(PrimitiveType::Wedge, { 10., 20., 5. }), { 10., 20., 5. });
    check(shape(PrimitiveType::Tube, { 30., 20., 8. }), { 30., 30., 8. });
    check(shape(PrimitiveType::Torus, { 30., 6. }), { 30., 30., 6. });
    // A square prism is aligned with the axes.
    const double side = 10. / std::sqrt(2.);
    check(shape(PrimitiveType::Prism, { 4., 10., 7. }), { side, side, 7. });
}

TEST_CASE("Primitives have the expected volume", "[PrimitiveShapes]")
{
    auto volume = [](const PrimitiveShape &s) { return double(its_volume(s.make_mesh())); };
    CHECK(volume(shape(PrimitiveType::Cube, { 10., 20., 30., 0. })) == Approx(6000.));
    CHECK(volume(shape(PrimitiveType::Wedge, { 10., 20., 30. })) == Approx(3000.));
    CHECK(volume(shape(PrimitiveType::Cylinder, { 20., 10. })) == Approx(PI * 1000.).epsilon(0.005));
    CHECK(volume(shape(PrimitiveType::Sphere, { 20. })) == Approx(4. / 3. * PI * 1000.).epsilon(0.005));
    CHECK(volume(shape(PrimitiveType::Hemisphere, { 20. })) == Approx(2. / 3. * PI * 1000.).epsilon(0.005));
    CHECK(volume(shape(PrimitiveType::Cone, { 20., 0., 30. })) == Approx(PI * 1000.).epsilon(0.005));
    CHECK(volume(shape(PrimitiveType::Tube, { 20., 10., 10. })) == Approx(PI * 750.).epsilon(0.005));
    // 2 * pi^2 * R * r^2
    CHECK(volume(shape(PrimitiveType::Torus, { 30., 10. })) == Approx(2. * PI * PI * 10. * 25.).epsilon(0.01));
    // Rounding all the edges removes material: box + faces + quarter cylinders + sphere (Steiner formula)
    const double r = 2., a = 10. - 2. * r;
    CHECK(volume(shape(PrimitiveType::Cube, { 10., 10., 10., r })) ==
          Approx(a * a * a + 6. * a * a * r + 3. * PI * r * r * a + 4. / 3. * PI * r * r * r).epsilon(0.005));
}

TEST_CASE("Primitives are found by name", "[PrimitiveShapes]")
{
    for (int i = 0; i < int(PrimitiveType::Count); ++i) {
        PrimitiveType type = PrimitiveType::Count;
        CHECK(PrimitiveShape::type_from_name(PrimitiveShape::name(PrimitiveType(i)), type));
        CHECK(type == PrimitiveType(i));
        CHECK(PrimitiveShape::params(type).size() <= PrimitiveShape::MAX_PARAMS);
    }
    PrimitiveType type = PrimitiveType::Sphere;
    CHECK(!PrimitiveShape::type_from_name("Slab", type));
    CHECK(type == PrimitiveType::Sphere);
}
