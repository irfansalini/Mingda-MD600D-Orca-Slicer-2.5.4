#include "I18N.hpp"
#include <wx/string.h>
#include <string>
#include <wx/translation.h>
#include <wx/strconv.h>

#include "libslic3r/libslic3r.h"

namespace Slic3r { namespace GUI { 

wxString I18N::use_app_name(const wxString &translated)
{
	size_t pos = translated.find(wxS("Orca"));
	if (pos == wxString::npos)
		return translated;

	wxString out = translated;
	for (; pos != wxString::npos; pos = out.find(wxS("Orca"), pos)) {
		size_t len = 0;
		for (const wxString &name : { wxString(wxS("OrcaSlicer")), wxString(wxS("Orca Slicer")) })
			if (out.compare(pos, name.length(), name) == 0)
				len = name.length();
		// "OrcaSlicer 2.3.1", "OrcaSlicer (GitHub)" and "OrcaSlicer Pte Ltd" are about the upstream project itself.
		const size_t end      = pos + len;
		const bool   upstream = end + 1 < out.length() && out[end] == ' ' &&
			(wxIsdigit(out[end + 1]) || out[end + 1] == '(' || out.compare(end + 1, 3, wxS("Pte")) == 0);
		if (len == 0 || upstream) {
			pos += 4;
			continue;
		}
		out.replace(pos, len, wxS(SLIC3R_APP_FULL_NAME));
		pos += wxStrlen(wxS(SLIC3R_APP_FULL_NAME));
	}
	return out;
}


wxString L_str(const std::string &str)
{
	//! Explicitly specify that the source string is already in UTF-8 encoding
	return I18N::translate(str);
}

} }
