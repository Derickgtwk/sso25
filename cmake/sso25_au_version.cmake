# SSO-25: the Audio Unit's version number, for a version of four parts (0.8.4.9).
# An AU carries its version as one integer: major in the top 16 bits, then minor and patch in a
# byte each. YUP fills it from the first three parts only, so 0.8.4.9 would say 0.8.4, the same
# number as the published 0.8.4, and Logic and GarageBand, which validate an AU again only when
# that number changes, would keep the 0.8.4 they knew. The patch byte here is patch x 10 + the
# fourth part: 0.8.4.9 -> 0.8.49, above every 0.8.4 and below 0.8.5 (0.8.50 by the same rule),
# so the number keeps going up. A patch of 26 or more does not fit the byte: the configure stops.
# The version everyone sees (zips, VST3, CLAP, Standalone, bundle version strings) stays 0.8.4.9.

# sso25_au_component_version (version out): the integer, as described above
function (sso25_au_component_version version out)
    string (REGEX MATCHALL "[0-9]+" parts "${version}")
    list (APPEND parts 0 0 0 0)
    list (GET parts 0 major)
    list (GET parts 1 minor)
    list (GET parts 2 patch)
    list (GET parts 3 build)
    math (EXPR dot "${patch} * 10 + ${build}")
    if (minor GREATER 255 OR dot GREATER 255 OR build GREATER 9)
        message (FATAL_ERROR "SSO-25: version ${version} does not fit the Audio Unit version number (cmake/sso25_au_version.cmake)")
    endif()
    math (EXPR value "(${major} << 16) | (${minor} << 8) | ${dot}")
    set (${out} "${value}" PARENT_SCOPE)
endfunction()

# sso25_fix_au_version (plist version): writes that integer into the AU's Info.plist made by YUP
function (sso25_fix_au_version plist version)
    if (NOT EXISTS "${plist}")
        message (FATAL_ERROR "SSO-25: the AU Info.plist is not where it was: ${plist}")
    endif()
    sso25_au_component_version ("${version}" value)
    file (READ "${plist}" src)
    string (REGEX REPLACE "(<key>version</key>[ \t\r\n]*<integer>)[0-9]+(</integer>)" "\\1${value}\\2" fixed "${src}")
    if (fixed STREQUAL src AND NOT src MATCHES "<integer>${value}</integer>")
        message (FATAL_ERROR "SSO-25: no AU version in ${plist}")
    endif()
    file (WRITE "${plist}" "${fixed}")
    message (STATUS "SSO-25: AU version ${version} -> ${value}")
endfunction()
