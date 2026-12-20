# SPDX-License-Identifier: GPL-3.0-or-later
# Source guard: Complete Dock no longer creates the old vertical dividers.
# Does not substitute for graphical rendering tests.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../panel/main.cpp" source)
string(FIND "${source}" "void Panel::arrangePieces()" begin)
if(begin LESS 0)
  message(FATAL_ERROR "Panel::arrangePieces not found; update the guard")
endif()
string(SUBSTRING "${source}" ${begin} -1 body)
# Check the whole source for the named obsolete widgets, and the dock branch
# for the old QFrame vertical divider primitive.
foreach(name dockSystemSeparator dockTasksSeparator dockTraySeparator)
  string(FIND "${source}" "${name}" found)
  if(NOT found LESS 0)
    message(FATAL_ERROR "Obsolete Dock divider: ${name}")
  endif()
endforeach()
string(FIND "${body}" "QFrame::VLine" found)
if(NOT found LESS 0)
  message(FATAL_ERROR "Vertical divider restored in panel arrangement")
endif()
# Do not remove the separate, user-configurable traditional-panel separator.
string(FIND "${source}" "new luvarek::PanelSeparator(this)" found)
if(found LESS 0)
  message(FATAL_ERROR "Traditional panel separator lost")
endif()
message(STATUS "PASS: obsolete Dock divider widgets absent; traditional panel separator retained")
