# The text itself: what may be asked of it, and what follows its changes. No library but C++'s own
# (tools/check_layers.sh sees that it stays so).
add_library(vermilion_text STATIC changed_lines.cpp cursor_moves.cpp followed_range.cpp line_layout.cpp line_rows.cpp own_text.cpp text_history.cpp text_layout.cpp text_ranges.cpp text_state.cpp)
target_include_directories(vermilion_text PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(vermilion_text PRIVATE vermilion_warnings vermilion_noexc)
