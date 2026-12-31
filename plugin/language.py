"""Sublime's events and commands for language servers."""
import os

import sublime
import sublime_plugin

try:
    from Default.symbol import GotoDefinition as _GotoDefinition, GotoReference as _GotoReference
except ImportError:
    _GotoDefinition = _GotoReference = None

from .lib import colors, complete, language, names, options, parameters, sticky

ON = "STMOD_HOOK_SOCKET" in os.environ


def clicked(view, event):
    """Where a command is to work: under the mouse if it is from the menu, else at the caret."""
    if event and "x" in event:
        return view.window_to_text((event["x"], event["y"]))
    return view.sel()[0].b if view and view.sel() else 0


if ON:
    class StmodLanguageEvents(sublime_plugin.EventListener):
        def on_load(self, view):
            language.attach(view)

        def on_activated(self, view):
            language.attach(view)

        def on_post_save(self, view):
            language.saved(view)

        def on_pre_close(self, view):
            language.closed(view)
            colors.closed(view)

        def on_modified(self, view):
            if view.element() is None:
                colors.refresh(view)

        def on_query_completions(self, view, prefix, locations):
            return complete.query(view, prefix, locations)

        def on_selection_modified(self, view):  # also after typing
            if view.element() is None:
                parameters.typed(view)

        def on_deactivated(self, view):
            parameters.hide()

        def on_query_context(self, view, key, operator, operand, match_all):
            if key == "stmod_symbols":  # operand: "file" or "project"
                can = language.server_for(view, "documentSymbolProvider" if operand == "file" else "workspaceSymbolProvider")[1]
                return bool(can)
            if key == "stmod_details":
                return complete.is_ours(view)
            if key in ("stmod_parameters", "stmod_overloads"):
                on = parameters.shown(view) if key == "stmod_parameters" else parameters.several(view) and not view.is_auto_complete_visible()
                return on == (operand if operator == sublime.OP_EQUAL else not operand)
            return None

    class StmodLanguageText(sublime_plugin.TextChangeListener):
        def on_text_changed(self, changes):
            language.changed(self.buffer, changes)

        def on_reload(self):
            language.changed(self.buffer, None)

        def on_revert(self):
            language.changed(self.buffer, None)

    class GotoDefinition(_GotoDefinition or sublime_plugin.WindowCommand):
        """Sublime's own command, answered by the language server if there is one."""

        def run(self, event=None, symbol=None, side_by_side=False, **args):
            view = self.window.active_view()
            if symbol or not view or not language.goto(self.window, view, clicked(view, event), "definition", side_by_side):
                super().run(event=event, symbol=symbol, side_by_side=side_by_side, **args)

        def is_visible(self, event=None, **args):
            view = self.window.active_view()
            return bool(language.server_for(view, "definitionProvider")[1]) or super().is_visible(event=event, **args)

        def want_event(self):
            return True


    class GotoReference(_GotoReference or sublime_plugin.WindowCommand):
        """Sublime's own command too, with the references a server knows."""

        def run(self, event=None, symbol=None, side_by_side=False, **args):
            view = self.window.active_view()
            if symbol or not view or not names.references(self.window, view, clicked(view, event), False, side_by_side):
                super().run(symbol=symbol, side_by_side=side_by_side, **args)

        def is_visible(self, event=None, **args):
            return not event or bool(language.server_for(self.window.active_view(), "referencesProvider")[1])

        def want_event(self):
            return True


class _AtName(sublime_plugin.WindowCommand):
    """Works on the name under the mouse or at the caret, if a server can do it."""
    needs = ""

    def run(self, event=None, **args):
        view = self.window.active_view()
        self.work(view, clicked(view, event), **args)

    def is_enabled(self, event=None, **args):
        return bool(language.server_for(self.window.active_view(), self.needs)[1])

    def is_visible(self, event=None, **args):
        return self.is_enabled(event=event, **args)

    def want_event(self):
        return True


class StmodGotoCommand(_AtName):
    """what: implementation, typeDefinition or declaration."""

    def work(self, view, point, what):
        language.goto(self.window, view, point, what)

    def is_enabled(self, event=None, what=""):
        return bool(language.server_for(self.window.active_view(), what + "Provider")[1])


class StmodReferencesCommand(_AtName):
    """Show them in the side bar, to go through."""
    needs = "referencesProvider"

    def work(self, view, point):
        names.references(self.window, view, point, True)


class StmodRenameCommand(_AtName):
    needs = "renameProvider"

    def work(self, view, point):
        names.rename(self.window, view, point)


class StmodFixCommand(_AtName):
    """Correct the error at a place."""

    def work(self, view, point):
        def found(fixes):
            if len(fixes) == 1:
                language.run_action(self.window, *fixes[0])
            elif fixes:
                self.window.show_quick_panel([a["title"] for _, a in fixes], lambda i: i >= 0 and language.run_action(self.window, *fixes[i]))
            else:
                self.window.status_message("The server has no fix for this")
        language.fixes(view, point, found)

    def is_enabled(self, event=None):
        view = self.window.active_view()
        return bool(view) and language.fixable(view, clicked(view, event))


class StmodSymbolsCommand(_AtName):
    needs = "documentSymbolProvider"

    def work(self, view, point, project=False):
        (names.project_symbols if project else names.file_symbols)(self.window, view)


class StmodFormatCommand(_AtName):
    needs = "documentFormattingProvider"

    def work(self, view, point):
        language.format_file(view)


class StmodLanguageServersCommand(sublime_plugin.WindowCommand):
    """Start the servers of this window again."""

    def run(self):
        language.restart(self.window)


class StmodCompleteCommand(sublime_plugin.TextCommand):
    def run(self, edit, id):
        complete.insert(self.view, edit, id)


class StmodDetailsCommand(sublime_plugin.TextCommand):
    """Show the code of the chosen completion too, or not."""

    def run(self, edit):
        complete.toggle_details()


class StmodParametersCommand(sublime_plugin.TextCommand):
    """Help with the parameters at the caret. forward: another overload; hide: enough."""

    def run(self, edit, forward=None, hide=False):
        if hide:
            parameters.hide()
        elif forward is None:
            parameters.ask(self.view)
        else:
            parameters.other(forward)


class StmodEditsCommand(sublime_plugin.TextCommand):
    def run(self, edit, edits):
        language.edit(self.view, edit, edits)


def ready(view, run):
    complete.triggers(view, run)
    colors.refresh(view)
    sticky.ready(view)


def plugin_loaded():
    if ON:
        language.on_ready = ready
        settings = sublime.load_settings(language.SETTINGS)
        settings.clear_on_change("stmod")
        settings.add_on_change("stmod", lambda: sublime.set_timeout(language.settings_changed, 100))
        options.on_change("lsp_completion", complete.refresh)
        for window in sublime.windows():
            language.attach_window(window)
        if language.has_lsp_package():
            sublime.set_timeout(lambda: sublime.status_message("LSP package found, language servers of Sublime Ex are off"), 1000)


def plugin_unloaded():
    if ON:
        language.stop_all()
