#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "libslic3r/Utils.hpp"
#include "libslic3r/libslic3r.h"
#include "slic3r/GUI/I18N.hpp"

#include <string>
#include <wx/string.h>

using Slic3r::GUI::I18N::use_app_name;

static std::string shown(const char *text) { return use_app_name(wxString::FromUTF8(text)).ToStdString(wxConvUTF8); }

TEST_CASE("Text for the user carries the name of this application", "[AppName]")
{
    const std::string name = SLIC3R_APP_FULL_NAME;
    CHECK(shown("Welcome to Orca Slicer") == "Welcome to " + name);
    CHECK(shown("OrcaSlicer and OrcaSlicer.") == name + " and " + name + ".");
    CHECK(shown("欢迎使用OrcaSlicer") == "欢迎使用" + name);
    CHECK(shown("Slice plate") == "Slice plate");
    CHECK(shown("").empty());
}

TEST_CASE("Text about the upstream project keeps its name", "[AppName]")
{
    const std::string text = GENERATE(as<std::string>{},
        "created with an OrcaSlicer 2.3.1-alpha",
        "Test OrcaSlicer (GitHub)",
        "Copyright(C) 2026 OrcaSlicer Pte Ltd",
        "Orca Cloud",
        "Orca");
    CHECK(shown(text.c_str()) == text);
}

TEST_CASE("G-code names a producer that printers recognize", "[AppName]")
{
    CHECK(Slic3r::header_slic3r_generated().rfind("OrcaSlicer ", 0) == 0);
}
