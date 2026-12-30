// Earlier texts of the search fields, until Sublime quits.
#pragma once

void history_keep(void);            // remember what the fields hold now
void history_leave(int field);      // the text was edited, so it is no longer an old one
int history_move(int field, int dir); // -1 older, 1 newer; returns whether the text changed
