# The application icon: every build renders the two SVG masters in res/vedt to PNG with
# rsvg-convert (a build tool only; the program reads PNG with GTK's own loader). The small badge
# serves 16 and 24 px, the page 32 px and up. The PNGs are written into the build folder in the
# icon theme layout <n>x<n>/apps/<application ID>.png and compiled into the resources below, under
# icons/, where GtkApplication looks for the application's own icons.
find_program(RSVG_CONVERT rsvg-convert)
if(NOT RSVG_CONVERT)
    message(FATAL_ERROR "rsvg-convert was not found. Install the librsvg2-bin package.")
endif()
set(VERMILION_ICON_NAME io.github.adamjeremy_sk.Vermilion)
set(VERMILION_ICON_SMALL ${PROJECT_SOURCE_DIR}/res/vedt/vedticon.svg)
set(VERMILION_ICON_LARGE ${PROJECT_SOURCE_DIR}/res/vedt/vermilion-icon.svg)
set(VERMILION_ICON_BUILD_DIR ${CMAKE_CURRENT_BINARY_DIR}/rendered)
set(VERMILION_ICON_PNGS)
foreach(size 16 24 32 48 64 128 256)
    if(size LESS 32)
        set(master ${VERMILION_ICON_SMALL})
    else()
        set(master ${VERMILION_ICON_LARGE})
    endif()
    set(icon_dir ${VERMILION_ICON_BUILD_DIR}/icons/${size}x${size}/apps)
    set(icon_png ${icon_dir}/${VERMILION_ICON_NAME}.png)
    add_custom_command(
        OUTPUT ${icon_png}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${icon_dir}
        COMMAND ${RSVG_CONVERT} --width=${size} --height=${size} --format=png
                --output=${icon_png} ${master}
        DEPENDS ${master}
        VERBATIM)
    list(APPEND VERMILION_ICON_PNGS ${icon_png})
endforeach()
# The light program installs the rendered icons (src/apps/vermilion).
set(VERMILION_ICON_BUILD_DIR ${VERMILION_ICON_BUILD_DIR} PARENT_SCOPE)

# The stylesheets, the menu bar and the icons are compiled into the program
# (glib-compile-resources ships with GLib); the rendered icons come from the second --sourcedir.
# --manual-register keeps the static library from being dropped by the linker.
find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
set(VERMILION_RESOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/resources)
set(VERMILION_RESOURCE_XML ${VERMILION_RESOURCE_DIR}/vermilion.gresource.xml)
set(VERMILION_RESOURCE_CPP ${CMAKE_CURRENT_BINARY_DIR}/vermilion_resources.cpp)
set(VERMILION_RESOURCE_H ${CMAKE_CURRENT_BINARY_DIR}/vermilion_resources.h)
add_custom_command(
    OUTPUT ${VERMILION_RESOURCE_CPP} ${VERMILION_RESOURCE_H}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${VERMILION_RESOURCE_DIR}
            --sourcedir=${VERMILION_ICON_BUILD_DIR} --c-name=vermilion
            --manual-register --generate-source --target=${VERMILION_RESOURCE_CPP}
            ${VERMILION_RESOURCE_XML}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${VERMILION_RESOURCE_DIR}
            --sourcedir=${VERMILION_ICON_BUILD_DIR} --c-name=vermilion
            --manual-register --generate-header --target=${VERMILION_RESOURCE_H}
            ${VERMILION_RESOURCE_XML}
    DEPENDS ${VERMILION_RESOURCE_XML}
            ${VERMILION_RESOURCE_DIR}/classic_light.css
            ${VERMILION_RESOURCE_DIR}/classic_dark.css
            ${VERMILION_RESOURCE_DIR}/classic_structure.css
            ${VERMILION_RESOURCE_DIR}/standard_light.css
            ${VERMILION_RESOURCE_DIR}/standard_dark.css
            ${VERMILION_RESOURCE_DIR}/standard_structure.css
            ${VERMILION_RESOURCE_DIR}/menus.ui
            ${VERMILION_ICON_PNGS}
    VERBATIM)
# The user manual (Adam, 2026-11-11): every docs/manual/*.md is compiled into the program as a
# second resource, under /io/github/adamjeremy_sk/Vermilion/manual/, so a new topic needs no code
# change. The file list is written at configure time; CONFIGURE_DEPENDS makes the build run CMake
# again when a topic is added or removed. The tests read the same folder (VERMILION_MANUAL_DIR).
file(GLOB VERMILION_MANUAL_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/docs/manual/*.md)
list(SORT VERMILION_MANUAL_FILES)
set(VERMILION_MANUAL_ENTRIES "")
foreach(topic IN LISTS VERMILION_MANUAL_FILES)
    get_filename_component(topic_name ${topic} NAME)
    string(APPEND VERMILION_MANUAL_ENTRIES "    <file>${topic_name}</file>\n")
endforeach()
set(VERMILION_MANUAL_XML ${CMAKE_CURRENT_BINARY_DIR}/manual.gresource.xml)
file(CONFIGURE OUTPUT ${VERMILION_MANUAL_XML} CONTENT [=[<?xml version="1.0" encoding="UTF-8"?>
<gresources>
  <gresource prefix="/io/github/adamjeremy_sk/Vermilion/manual">
@VERMILION_MANUAL_ENTRIES@  </gresource>
</gresources>
]=] @ONLY)
set(VERMILION_MANUAL_CPP ${CMAKE_CURRENT_BINARY_DIR}/vermilion_manual.cpp)
set(VERMILION_MANUAL_H ${CMAKE_CURRENT_BINARY_DIR}/vermilion_manual.h)
add_custom_command(
    OUTPUT ${VERMILION_MANUAL_CPP} ${VERMILION_MANUAL_H}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${PROJECT_SOURCE_DIR}/docs/manual
            --c-name=vermilion_manual --manual-register --generate-source
            --target=${VERMILION_MANUAL_CPP} ${VERMILION_MANUAL_XML}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${PROJECT_SOURCE_DIR}/docs/manual
            --c-name=vermilion_manual --manual-register --generate-header
            --target=${VERMILION_MANUAL_H} ${VERMILION_MANUAL_XML}
    DEPENDS ${VERMILION_MANUAL_XML} ${VERMILION_MANUAL_FILES}
    VERBATIM)
# What colours the text is a third resource, made in the same way: the language files
# (res/languages) and the colour schemes (res/schemes). One file more there is one language more.
# ui/languages.cpp registers it when it is first needed. Each language file is packed on its own
# (zlib), beside a list of what languages there are (language_heads.cmake).
file(GLOB VERMILION_COLOUR_FILES CONFIGURE_DEPENDS RELATIVE ${PROJECT_SOURCE_DIR}/res
    ${PROJECT_SOURCE_DIR}/res/languages/*.lang ${PROJECT_SOURCE_DIR}/res/schemes/*.xml)
list(SORT VERMILION_COLOUR_FILES)
set(VERMILION_COLOUR_ENTRIES "")
foreach(file IN LISTS VERMILION_COLOUR_FILES)
    set(packed "")
    if(file MATCHES "\\.lang$")
        set(packed " compressed=\"true\"")
    endif()
    string(APPEND VERMILION_COLOUR_ENTRIES "    <file${packed}>${file}</file>\n")
endforeach()
set(VERMILION_COLOURS_XML ${CMAKE_CURRENT_BINARY_DIR}/colours.gresource.xml)
file(CONFIGURE OUTPUT ${VERMILION_COLOURS_XML} CONTENT [=[<?xml version="1.0" encoding="UTF-8"?>
<gresources>
  <gresource prefix="/io/github/adamjeremy_sk/Vermilion">
    <file compressed="true">language_heads.xml</file>
@VERMILION_COLOUR_ENTRIES@  </gresource>
</gresources>
]=] @ONLY)
set(VERMILION_COLOURS_CPP ${CMAKE_CURRENT_BINARY_DIR}/vermilion_colours.cpp)
set(VERMILION_COLOURS_H ${CMAKE_CURRENT_BINARY_DIR}/vermilion_colours.h)
list(TRANSFORM VERMILION_COLOUR_FILES PREPEND ${PROJECT_SOURCE_DIR}/res/)
set(VERMILION_LANGUAGE_HEADS ${CMAKE_CURRENT_BINARY_DIR}/language_heads.xml)
add_custom_command(
    OUTPUT ${VERMILION_LANGUAGE_HEADS}
    COMMAND ${CMAKE_COMMAND} -DFOLDER=${PROJECT_SOURCE_DIR}/res/languages
            -DOUT=${VERMILION_LANGUAGE_HEADS} -P ${CMAKE_CURRENT_SOURCE_DIR}/language_heads.cmake
    DEPENDS ${VERMILION_COLOUR_FILES} language_heads.cmake
    VERBATIM)
add_custom_command(
    OUTPUT ${VERMILION_COLOURS_CPP} ${VERMILION_COLOURS_H}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${PROJECT_SOURCE_DIR}/res
            --sourcedir=${CMAKE_CURRENT_BINARY_DIR}
            --c-name=vermilion_colours --manual-register --generate-source
            --target=${VERMILION_COLOURS_CPP} ${VERMILION_COLOURS_XML}
    COMMAND ${GLIB_COMPILE_RESOURCES} --sourcedir=${PROJECT_SOURCE_DIR}/res
            --sourcedir=${CMAKE_CURRENT_BINARY_DIR}
            --c-name=vermilion_colours --manual-register --generate-header
            --target=${VERMILION_COLOURS_H} ${VERMILION_COLOURS_XML}
    DEPENDS ${VERMILION_COLOURS_XML} ${VERMILION_COLOUR_FILES} ${VERMILION_LANGUAGE_HEADS}
    VERBATIM)
add_library(vermilion_resources STATIC ${VERMILION_RESOURCE_CPP} ${VERMILION_RESOURCE_H}
                                      ${VERMILION_MANUAL_CPP} ${VERMILION_MANUAL_H}
                                      ${VERMILION_COLOURS_CPP} ${VERMILION_COLOURS_H})
target_include_directories(vermilion_resources PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(vermilion_resources
    PUBLIC PkgConfig::GTK4
    PRIVATE vermilion_warnings vermilion_noexc)

# The editor base: every source of the editor, compiled once into a static
# library that each program links; a program adds only its own main() (src/apps/<program>/).
add_library(vermilion_editor STATIC main_window.cpp document_tabs.cpp document_tabs_pages.cpp
    document_tabs_select.cpp main_window_commands.cpp menus.cpp tab_label.cpp status_bar.cpp style.cpp close_dialog.cpp early_keys.cpp check_question.cpp editor_page.cpp view_place.cpp kept_by_gtk.cpp clipboard_reader.cpp statistics_window.cpp word_completion.cpp word_list.cpp main_window_words.cpp main_window_languages.cpp editor_page_load.cpp editor_page_merge.cpp editor_page_choice.cpp open_dialog.cpp recent_forget.cpp tabs_save_host.cpp format_commands.cpp window_actions.cpp help_window.cpp help_window_actions.cpp help_window_search.cpp main_window_recovery.cpp find_window.cpp ask_missing.cpp own_names.cpp launch_elsewhere.cpp main_window_search.cpp replace_window.cpp replace_window_scope.cpp tabs_question.cpp goto_line_window.cpp editor_scheme.cpp change_banner.cpp tabs_external_host.cpp command_line.cpp appearance_controller.cpp font_css.cpp font_style.cpp editor_page_look.cpp editor_page_edit.cpp document_tabs_look.cpp appearance_host.cpp main_window_appearance.cpp system_theme.cpp settings_window.cpp settings_page_appearance.cpp settings_page_editor.cpp settings_page_writing.cpp settings_page_files.cpp window_shortcuts.cpp main_window_settings.cpp help_page_view.cpp help_page_view_zoom.cpp help_page_view_layout.cpp help_page_view_colours.cpp help_page_view_search.cpp manual_library.cpp help_contents.cpp help_search.cpp diff_colours.cpp diff_choice_column.cpp diff_gutter.cpp diff_pane.cpp diff_pane_folds.cpp diff_scroll.cpp diff_view.cpp diff_view_folds.cpp diff_window.cpp diff_find.cpp diff_launcher.cpp compare_target.cpp main_window_diff.cpp main_window_quick_compare.cpp diff_appearance.cpp languages.cpp own_colours.cpp page_looks.cpp own_view.cpp own_view_class.cpp own_view_accessible.cpp own_view_input.cpp own_view_keys.cpp view_cursor.cpp view_typing.cpp view_typing_keys.cpp view_clipboard.cpp view_drag.cpp text_content.cpp row_scroll.cpp selection_look.cpp view_painter.cpp row_painter.cpp piece_layout.cpp pango_measure.cpp pango_words.cpp gutter_text.cpp text_gutter.cpp line_numbers.cpp start_size.cpp start_language.cpp recent_menu.cpp menu_focus.cpp main_window_recent.cpp program.cpp window_addresses.cpp early_answer.cpp window_title.cpp start_report.cpp open_report.cpp spell_view_of_page.cpp spell_menu.cpp document_tabs_spelling.cpp main_window_spelling.cpp spell_commands.cpp typewriter_scroll.cpp file_drop.cpp print_text.cpp print_layout.cpp print_setup.cpp print_job.cpp print_preview_window.cpp print_preview_pages.cpp print_controller.cpp main_window_print.cpp main_window_zoom.cpp quick_press.cpp)
target_include_directories(vermilion_editor PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(vermilion_editor
    PUBLIC PkgConfig::GTK4
           vermilion_core
           vermilion_flow
           vermilion_gtkx
           vermilion_resources
    PRIVATE vermilion_warnings vermilion_noexc)

# Where the translations are when they do not lie beside the program (ui/start_language.h).
set_source_files_properties(start_language.cpp PROPERTIES COMPILE_DEFINITIONS
    "VERMILION_LOCALE_DIR=\"${CMAKE_INSTALL_FULL_LOCALEDIR}\"")
