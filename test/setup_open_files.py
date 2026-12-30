# Copied into the throwaway config by render.sh when OPEN_FILES is set.
import sublime

def plugin_loaded():
    def show():
        w = sublime.active_window()
        w.set_sidebar_visible(True)
        w.run_command("toggle_show_open_files")
    sublime.set_timeout(show, 700)
