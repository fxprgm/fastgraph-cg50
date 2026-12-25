// The screens of the statistics: the table of data, the plots, regressions, one-variable
// statistics; and the file the data are kept in.
#pragma once
#include "app.h"

/* The table, from which the others are reached. Returns S_GRAPH_FIT to draw the data, or back. */
screen_t data_screen(screen_t back);

/* The data are kept in FastGraph.csv in the storage memory, which a spreadsheet can open; what the
   plots are, in FastGraph.txt with the equations. */
void data_load(void);
void data_save(void);
