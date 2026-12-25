// Numbers as text: coordinates, axis labels.
#pragma once

/* v with up to sig (1..15) significant digits, trailing zeros removed: "3.464101615", "-1.5e-7";
   "undef" when it isn't finite. At most sig + 8 characters. */
void fmt_sig(char *buf, double v, int sig);

/* n x 10^e exactly: "0.25", "1500", "2e6". For axis labels: no floating point, so it's fast. */
void fmt_dec(char *buf, int n, int e);

/* num/den x pi, reduced: "pi/2", "-3pi/4", "2pi", "0" */
void fmt_pi(char *buf, int num, int den);

/* The smallest of 1, 2, 5 x 10^k that is at least raw (up to rounding errors) */
double nice_step(double raw);

/* The same step as m x 10^e */
double nice_tick(double raw, int *m, int *e);
