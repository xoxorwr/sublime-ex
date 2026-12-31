// Sublime Text build 4215, Linux x86-64: where things are in the program (RVA_, relative
// to its load address), in vtables (SLOT_) and in objects (AT_).
// See docs/journey.md for how these were found.
#pragma once
#define HOST_PROGRAM "sublime_text"

enum {
    RVA_WINDOW_VT = 0x94cf78, RVA_WINDOW_VT2 = 0x94d0c8, AT_WINDOW_VT2 = 8, // second base class
    RVA_DRAW = 0x6a9f3c, RVA_DRAW_THUNK = 0x6aa402, SLOT_DRAW = 28, SLOT_DRAW2 = 3,
    RVA_EVENT = 0x6a9dce, RVA_EVENT_THUNK = 0x6aa3f8, SLOT_EVENT = 27, SLOT_EVENT2 = 2,
    AT_WINDOW_ROOT = 0x20, AT_WINDOW_PLATFORM = 0x18, AT_PLATFORM_NATIVE = 0x28,

    // Render contexts
    RVA_SKIA_VT = 0x94dc58, RVA_GL_VT = 0x94df88,
    RVA_SKIA_FILL = 0x6c70fa, RVA_GL_FILL = 0x6d0c04, SLOT_FILL = 2, SLOT_TEXT = 6,
    SLOT_MOVE = 13, SLOT_CLIP = 15, SLOT_SAVE = 16, SLOT_RESTORE = 17, // (x, y), (rect), (0), ()
    AT_SKIA_TRANSFORM = 0x20, AT_GL_TRANSFORM = 0x40,

    // Controls
    RVA_CONTROL_SLOT0 = 0x681830, SLOT_CTL_DRAW = 29, SLOT_CTL_DRAW_AFTER = 30, SLOT_LAYOUT = 43,
    AT_PARENT = 0x30, AT_CHILD = 0x38, AT_LAST_CHILD = 0x40, AT_SIBLING = 0x48, AT_FOCUS = 0x58, AT_BOUNDS = 0xc0,
    RVA_SET_BOUNDS = 0x47515a, RVA_MARK_LAYOUT = 0x47512e,
    RVA_PANE_VT = 0x92de58, RVA_PANE_DRAW = 0x57c940, AT_PANE_TABS = 0x130,
    RVA_BOX_VT = 0x96b880, RVA_BOX_DRAW = 0x6a3804, RVA_BOX_LAYOUT = 0x6a2cb0, // themed_container_control
    AT_LAYER_TINT = 0x13c, AT_LAYER_OPACITY = 0x144, LAYER_SIZE = 0x40, LAYERS = 4, // what the theme paints on it
    RVA_EDIT_WINDOW_VT = 0x929d20, AT_SIDE_BAR = 0x280, AT_PANES = 0x258,
    RVA_EDIT_WINDOW_DRAW = 0x57c940, RVA_EDIT_WINDOW_LAYOUT = 0x57da50,
    RVA_STATUS_BAR_VT = 0x936658, RVA_SET_FOCUS = 0x663bf4, // void(control *, NULL)
    RVA_THUMB_VT = 0x947e18, // puck_control; draws with RVA_BOX_DRAW
    RVA_TAB_VT = 0x9355e8, RVA_TAB_CLOSE_VT = 0x948c40, // sheet_tab_control, tab_close_button

    // Tabs: pane > (tab strip, all boxes) > one box per visible sheet > viewport > text
    AT_PANE_BOXES = 0x140, RVA_SHEET_BOX_VT = 0x93a3e0, RVA_SHEET_BOX_LAYOUT = 0x688dac, RVA_SHEET_BOX_DRAW_AFTER = 0x688280, AT_BOX_SHEET = 0x2c0,
    RVA_SHEET_TEXT_VT = 0x939ec8, RVA_SHEET_TEXT_DRAW = 0x8279b2, RVA_SHEET_TEXT_DRAW_AFTER = 0x834638, // sheet_text_control
    RVA_SHEET_VT = 0x939c78, RVA_SHEET_FREE = 0x608e24, SLOT_SHEET_FREE = 1, AT_SHEET_NAME = 0x128, // text_sheet

    // Completion list: title bar > text_control_popup_shadow > auto_complete_window
    RVA_COMPLETIONS_VT = 0x968730, AT_COMPLETIONS_SOURCE = 0x338, AT_COMPLETIONS_HANDLER = 0x388,
    AT_SOURCE_ORDER = 0x38, AT_SOURCE_COUNT = 0x4c, AT_SOURCE_CHOSEN = 0x50, // order: per row, its score and its entry
    AT_HANDLER_ENTRIES = 0x118, AT_HANDLER_TEXTS_END = 0x138, ENTRY_SIZE = 0x40, AT_ENTRY_TEXT = 0x20, // text: what it inserts, or a command

    RVA_ROW_VT = 0x943698, RVA_ROW_DRAW = 0x665c7a, // filter_label_control, also in other lists; draws from its own corner
    AT_ROW_FONTS = 0x180, AT_ROW_TEXT = 0x1a0, AT_ROW_MATCHED = 0x1b0, // two fonts: of the text, of what matches; start and end; 192 bits

    // Text
    RVA_LABEL_VT = 0x9462d0, RVA_LABEL_DRAW = 0x67b472, AT_LABEL_FONT = 0x110, AT_LABEL_COLOR = 0x168,
    RVA_HEADING_VT = 0x9450e8, // header_label_control
    RVA_LABEL_FONT = 0x6706fa, RVA_LOAD_FONT = 0x6b9044, // void *(face, flags, size)
    RVA_THEME_COLOR = 0x42aadc, RVA_PACK_COLOR = 0x429210,
    AT_FONT_SHAPER = 0x28, SLOT_SHAPE = 4, RVA_FREE = 0x35fdf0,

    // Search
    RVA_NEW = 0x91e100, RVA_SEARCH_FILES = 0x5d50f3, // void(search_spec *), returns at once
    RVA_SEARCH_TASK_VT = 0x9332c8, RVA_SEARCH_TASK_RUN = 0x5d5128, SLOT_TASK_RUN = 2,
    RVA_REPLACE_VT = 0x932f80, RVA_REPLACE_RESULT = 0x5cc67a, RVA_REPLACE_DONE = 0x5cc81c, // Sublime's own handler
    SLOT_SEARCH_START = 2, SLOT_SEARCH_RESULT, SLOT_SEARCH_DONE, SLOT_SEARCH_ERROR, SEARCH_SLOTS,
    RVA_FREE_ARENA = 0x3606d6,   // void(arena *)
    RVA_FILTER_MATCH = 0x5d319a, // bool(string_view *path, filter *)
    RVA_FIND_PATTERN = 0x4302d7, // void(u32string *out, from, to, regex, case, word, int *flags)
    RVA_REGEX_COMPILE = 0x413940, RVA_REGEX_FREE = 0x413118, // void(expected *out, from, to, flags)
    RVA_REGEX_REPLACE = 0x368270, RVA_TEXT_FREE = 0x368128,  // void(expected *out, regex *, u32string *text, u32string *with, flags)
    RVA_U32_FREE = 0x31a3d0,
};

typedef struct { uint8_t color[4]; uint32_t texture; uint64_t pad[5]; } paint;
_Static_assert(sizeof(paint) == 48, "paint is passed by value on the stack");

struct event {
    int type, pad0[3];
    union {
        struct { // EV_BUTTON, EV_MOTION, EV_WHEEL
            double x, y;
            int pad1[2];
            union { struct { int button; uint8_t pressed; }; double wheel; }; // at 0x28
            uint32_t mods;
        } mouse;
        struct { uint32_t code, key, mods; } key; // EV_KEY: code's low byte is 1 for a press; EV_TEXT: a character
    };
    uint64_t pad2[4]; // real size unknown; room for events we create
};
_Static_assert(__builtin_offsetof(struct event, mouse.x) == 0x10 && __builtin_offsetof(struct event, mouse.button) == 0x28 &&
               __builtin_offsetof(struct event, mouse.mods) == 0x30 && __builtin_offsetof(struct event, key.key) == 0x14, "event layout");

// C++ values that go into and come out of a search. Strings are either long, or short
// and stored in place; in ours the lowest bit of `cap` is always set, for long.
typedef struct { uint64_t cap, len; void *s; } cxx_string;
typedef struct { const char *from, *to; } cxx_view;
typedef struct { void *from, *to, *end; } cxx_vector;
typedef struct { cxx_string pattern; int kind, pad; } filter_pattern;
enum { FILTER_SUFFIX, FILTER_NAME, FILTER_PATH }; // *suffix, a file name, anything with a /
typedef struct { cxx_vector include, exclude; } filter; // of filter_pattern
typedef struct map_node { struct map_node *left, *right, *parent; uint64_t black; cxx_string path, text; } map_node;
typedef struct { char ok; void *value; uint64_t rest[14]; } expected; // more than its real size

typedef struct {
    uint64_t arena[5];             // blocks that hold the paths it finds
    cxx_vector files, folders;     // of cxx_view; it frees `files`
    filter folder_filter, file_filter;
    uint8_t cancel; int id;
    cxx_string query;              // UTF-32
    uint8_t regex, match_case, word, follow_links, project_filters, gitignore, keep_case;
    int context;                   // lines around a match
    int64_t max_file, max_result, max_line, result_size;
    int fallback_encoding;
    void *handler;                 // object with a vtable of SEARCH_SLOTS; called on the main thread
    map_node *first, *root; uint64_t nodes; // text of files with unsaved edits, by path
} search_spec;
_Static_assert(sizeof(search_spec) == 0x130 && __builtin_offsetof(search_spec, folder_filter) == 0x58 &&
               __builtin_offsetof(search_spec, cancel) == 0xb8 && __builtin_offsetof(search_spec, regex) == 0xd8 &&
               __builtin_offsetof(search_spec, max_file) == 0xe8 && __builtin_offsetof(search_spec, handler) == 0x110 &&
               __builtin_offsetof(search_spec, root) == 0x120, "search_spec layout");

typedef struct { int64_t from, to; double x; } search_region; // characters in the line
typedef struct { int number, pad; cxx_string text; cxx_vector regions; } search_line; // number from 0, text UTF-32
typedef struct { int matches, problem; cxx_string path; cxx_vector lines; } search_result;
enum { SEARCH_REGEX_PROBLEM = 4 }; // 4 and 5: the pattern is too much work
_Static_assert(sizeof(search_line) == 0x38 && sizeof(search_result) == 0x38 && sizeof(map_node) == 0x50, "search results layout");
