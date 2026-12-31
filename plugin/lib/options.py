"""What the user set in the settings of Sublime Ex."""
import sublime

SETTINGS = "sublime-ex.sublime-settings"


def get(name, default=True):
    return sublime.load_settings(SETTINGS).get(name, default)


def on_change(name, done):
    settings = sublime.load_settings(SETTINGS)
    settings.clear_on_change("stmod_" + name)
    settings.add_on_change("stmod_" + name, done)
