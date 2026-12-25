#include "num.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static double p10(int n)
{
	double r = 1, b = 10;
	for (int m = n < 0 ? -n : n; m; m >>= 1, b *= b)
		if (m & 1)
			r *= b;
	return n < 0 ? 1 / r : r;
}

void fmt_sig(char *buf, double v, int sig)
{
	if (!isfinite(v)) {
		strcpy(buf, "undef");
		return;
	}
	double a = fabs(v);
	if (a < 1e-290) {
		strcpy(buf, "0");
		return;
	}
	/* a = digits x 10^(e - sig + 1), with sig digits */
	int e = (int)floor(log10(a));
	int s = sig - 1 - e;
	int64_t m = llround(s >= 0 ? a * p10(s) : a / p10(-s)), top = llround(p10(sig));
	if (m >= top) {
		m = (m + 5) / 10;
		e++;
	}
	else if (m < top / 10) {        /* log10 rounded up to a power of ten */
		m *= 10;
		e--;
	}
	char d[20];
	for (int i = sig - 1; i >= 0; i--, m /= 10)
		d[i] = '0' + m % 10;
	int n = sig;
	while (n > 1 && d[n - 1] == '0')
		n--;

	char *p = buf;
	if (v < 0)
		*p++ = '-';
	if (e < -4 || e >= sig) {
		*p++ = d[0];
		if (n > 1) {
			*p++ = '.';
			memcpy(p, d + 1, n - 1);
			p += n - 1;
		}
		sprintf(p, "e%d", e);
		return;
	}
	if (e < 0) {
		*p++ = '0';
		*p++ = '.';
		for (int i = -1; i > e; i--)
			*p++ = '0';
	}
	for (int i = 0; i < n || i <= e; i++) {
		if (i == e + 1 && e >= 0)
			*p++ = '.';
		*p++ = i < n ? d[i] : '0';
	}
	*p = 0;
}

void fmt_dec(char *buf, int n, int e)
{
	char d[12], *p = buf;
	if (!n) {
		strcpy(buf, "0");
		return;
	}
	if (n < 0) {
		*p++ = '-';
		n = -n;
	}
	while (n % 10 == 0) {
		n /= 10;
		e++;
	}
	int len = 0;
	for (; n; n /= 10)
		d[len++] = '0' + n % 10;        /* the last digit first */
	if (e >= 0 && len + e <= 5) {
		while (len)
			*p++ = d[--len];
		while (e--)
			*p++ = '0';
	}
	else if (e < 0 && e >= -5) {
		if (len <= -e)
			*p++ = '0';
		for (int i = len > -e ? len - 1 : -e - 1; i >= 0; i--) {
			if (i == -e - 1)
				*p++ = '.';
			*p++ = i < len ? d[i] : '0';
		}
	}
	else {
		int x = e + len - 1;
		*p++ = d[--len];
		if (len)
			*p++ = '.';
		while (len)
			*p++ = d[--len];
		sprintf(p, "e%d", x);
		return;
	}
	*p = 0;
}

void fmt_pi(char *buf, int num, int den)
{
	int a = num < 0 ? -num : num, b = den;
	while (b) {
		int t = a % b;
		a = b;
		b = t;
	}
	num /= a;
	den /= a;
	if (!num) {
		strcpy(buf, "0");
		return;
	}
	int k = num < 0 ? -num : num;
	char *p = buf;
	if (num < 0)
		*p++ = '-';
	if (k != 1)
		p += sprintf(p, "%d", k);
	p += sprintf(p, "pi");
	if (den != 1)
		sprintf(p, "/%d", den);
}

double nice_tick(double raw, int *m, int *e)
{
	*e = (int)floor(log10(raw));
	double p = p10(*e), q = raw / p * 0.9999;
	*m = q <= 1 ? 1 : q <= 2 ? 2 : q <= 5 ? 5 : 10;
	return *m * p;
}

double nice_step(double raw)
{
	int m, e;
	return nice_tick(raw, &m, &e);
}
