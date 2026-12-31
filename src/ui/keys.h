// Which of our parts has the keys, and telling Sublime about it, so that the editor knows it lost the focus.
#pragma once

void keys_check(void *win);  // before a key or click: gives them up if Sublime moved the focus, as the palette does
void keys_settle(void *win); // after one, or after a part took or left them: gives Sublime's focus away, or back to the file
void keys_free(void *win);   // only the latter
