#include "filetype.h"
#include "icons.h"
#include "str.h"
#include <string.h>

static int listed(const char *list, const char *ext) { // names between spaces
    int n = strlen(ext);
    for (const char *p = list; (p = find_ignore_case(p, ext)); p++) if (p > list && p[-1] == ' ' && p[n] == ' ') return 1;
    return 0;
}

int file_icon(const char *name) {
    const char *ext = strrchr(name, '.');
    ext = ext && ext[1] ? ext + 1 : name; // Makefile, Dockerfile
    if (listed(" css scss sass less styl ", ext)) return ICON_CSS;
    if (listed(" html htm xhtml xml svg md markdown mdx rst vue svelte astro jsx tsx plist xsl tex erb ejs hbs ", ext)) return ICON_MARKUP;
    if (listed(" txt log csv tsv text rtf nfo ", ext)) return ICON_TEXT;
    if (listed(" c h cc cpp cxx hh hpp hxx m mm d di zig rs go js mjs cjs ts mts cts py pyi pyw rb php java kt kts scala "
               "swift cs fs vb lua pl pm r jl ex exs erl hs ml mli clj lisp el nim v odin asm s sh bash zsh fish ps1 bat "
               "cmd sql json jsonc yaml yml toml ini cfg conf cmake make mk makefile dockerfile gradle groovy dart "
               "glsl hlsl vert frag comp metal wgsl proto graphql tf nix diff patch awk sed vim "
               "sublime-settings sublime-keymap sublime-theme sublime-color-scheme sublime-project sublime-commands ", ext)) return ICON_SOURCE;
    return ICON_FILE;
}
