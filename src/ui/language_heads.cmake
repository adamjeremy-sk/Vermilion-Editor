# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Writes OUT, the list of the language files in FOLDER: the start of each, up to the end of its
# <metadata>, which says what the language is called and which files are written in it. The program
# reads this list, and unpacks a whole file only when its language is used.
file(GLOB files ${FOLDER}/*.lang)
list(SORT files)
set(heads "<languages>\n")
foreach(path IN LISTS files)
    get_filename_component(name ${path} NAME)
    file(READ ${path} text)
    string(FIND "${text}" "<language " start)
    if(start EQUAL -1)
        message(FATAL_ERROR "${path} is no language file")
    endif()
    string(SUBSTRING "${text}" ${start} -1 text)
    set(end_tag "</metadata>")
    string(FIND "${text}" "${end_tag}" end)
    if(end EQUAL -1) # one that is only a part of others
        set(end_tag ">")
        string(FIND "${text}" "${end_tag}" end)
    endif()
    string(LENGTH "${end_tag}" more)
    math(EXPR end "${end} + ${more}")
    string(SUBSTRING "${text}" 0 ${end} text)
    string(APPEND heads "<file name=\"${name}\">${text}</language></file>\n")
endforeach()
file(WRITE ${OUT} "${heads}</languages>\n")
