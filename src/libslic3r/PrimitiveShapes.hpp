#ifndef slic3r_PrimitiveShapes_hpp_
#define slic3r_PrimitiveShapes_hpp_

#include <array>
#include <string>
#include <vector>

#include "admesh/stl.h"

namespace Slic3r {

// Parametric solids which can be added to the plate (as an object, a part, a negative part or a modifier).
enum class PrimitiveType : int {
    Cube = 0,
    Cylinder,
    Sphere,
    Hemisphere,
    Cone,
    Pyramid,
    Prism,
    Wedge,
    Tube,
    Torus,
    Count
};

// Describes one editable dimension of a primitive.
struct PrimitiveParam
{
    const char *label;       // untranslated, marked for translation
    double      default_ratio; // default value relative to the nominal size; absolute value for a count
    double      min_value;
    double      max_value;
    bool        is_count { false }; // whole number without a unit (number of sides) instead of a length in mm
};

struct PrimitiveShape
{
    static constexpr size_t MAX_PARAMS = 4;

    PrimitiveType                  type { PrimitiveType::Cube };
    std::array<double, MAX_PARAMS> values {};

    // Shape with default proportions, where nominal_size [mm] is the approximate outer size.
    static PrimitiveShape make_default(PrimitiveType type, double nominal_size);

    static const std::vector<PrimitiveParam> &params(PrimitiveType type);
    // Untranslated name, marked for translation. Also used as an identifier by the "Add part" menus.
    static const char *name(PrimitiveType type);
    // Returns false if there is no shape of this name.
    static bool type_from_name(const std::string &name, PrimitiveType &type);

    // Clamp all the dimensions so that the shape is a valid solid
    // (e.g. the inner diameter of a tube is smaller than its outer diameter).
    void sanitize();

    // Closed, outward oriented mesh of the sanitized shape, centered in XY and sitting on Z = 0.
    indexed_triangle_set make_mesh() const;
};

} // namespace Slic3r

#endif // slic3r_PrimitiveShapes_hpp_
