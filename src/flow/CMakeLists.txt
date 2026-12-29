# What happens at an open, a save, a close, a reload and after a crash, and which question comes
# next. It draws nothing and knows no toolkit: it is built without GTK's headers, asks through
# interfaces that src/ui fills in, and tools/check_layers.sh sees that it stays so.
add_library(vermilion_flow STATIC code_edit.cpp code_edit_lines.cpp external_change_controller.cpp external_change_look.cpp
    external_change_reload.cpp external_change_answers.cpp external_change_merge.cpp recovery_clock.cpp recovery_controller.cpp
    recovery_encrypted.cpp recovery_io.cpp replace_controller.cpp replace_controller_job.cpp replace_in_tabs.cpp replace_run.cpp
    search_controller.cpp search_session.cpp recovery_prompt.cpp argument_looks.cpp background_task.cpp
    document_events.cpp document_file.cpp document_file_save.cpp
    document_saver.cpp ending_signals.cpp file_inspector.cpp file_opener.cpp same_file.cpp file_probe.cpp file_watcher.cpp glib_timer.cpp
    look_limit.cpp merge_places.cpp save_controller.cpp save_controller_place.cpp save_controller_quit.cpp merge_places_settle.cpp
    save_controller_undecided.cpp spare_memory.cpp spell_adapter.cpp
    spell_adapter_marks.cpp spell_adapter_pass.cpp spell_checker.cpp spell_dictionary.cpp spell_pool.cpp
    text_words.cpp word_moves.cpp
    text_wishes.cpp late_paste.cpp document_loader.cpp text_counts.cpp text_passage.cpp line_jump.cpp block_lines.cpp bracket_pair.cpp checked_regions.cpp window_session.cpp)
target_include_directories(vermilion_flow PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(vermilion_flow
    PUBLIC PkgConfig::GIO2
           vermilion_core
           vermilion_gtkx
           vermilion_text
    PRIVATE vermilion_warnings vermilion_noexc PkgConfig::ENCHANT)
