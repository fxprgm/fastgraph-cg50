#include "eqn.h"
#include <math.h>
#include <string.h>

equation_t eqs[NEQ];

static bool fail(equation_t *e, const char *at, const char *msg)
{
	e->err = msg;
	e->errpos = at - e->text;
	e->ok = false;
	return false;
}

static const char *spaces(const char *p)
{
	while (*p == ' ')
		p++;
	return p;
}

/* The first comma, relation sign or | outside parentheses and lists; NULL if there is none.
   *has_y: whether the variable y occurs. */
static const char *separator(const char *p, bool *has_y)
{
	int depth = 0;
	const char *found = NULL;
	*has_y = false;
	for (; *p; p++) {
		if (*p == '(' || *p == '{')
			depth++;
		else if (*p == ')' || *p == '}')
			depth--;
		else if (*p == 'y')
			*has_y = true;
		else if (!found && depth <= 0 && strchr(",=<>|", *p))
			found = p;
	}
	return found;
}

static bool scan(equation_t *e, expr_t *x, const char **p, unsigned vars, int where, int append)
{
	const char *err;
	if (expr_scan(x, p, vars, where, append, &err))
		return fail(e, *p, err);
	return true;
}

static bool finish(equation_t *e, const char *p)
{
	p = spaces(p);
	if (*p)
		return fail(e, p, *p == ')' ? "too many ')'" : "unexpected character");
	return true;
}

/* |0<t<6pi */
static bool scan_range(equation_t *e, const char **p)
{
	*p = spaces(*p);
	if (**p != '|')
		return true;
	++*p;
	if (!scan(e, &e->lo, p, 0, 0, 0))
		return false;
	for (int i = 0; i < 2; i++) {
		*p = spaces(*p);
		if (**p != '<')
			return fail(e, *p, "a range such as |0<t<6pi expected");
		++*p;
		if (**p == '=')
			++*p;
		*p = spaces(*p);
		if (!i) {
			if (**p != 't')
				return fail(e, *p, "a range such as |0<t<6pi expected");
			++*p;
		}
	}
	if (!scan(e, &e->hi, p, 0, 0, 0))
		return false;
	e->has_lo = true;
	return true;
}

static bool parse(equation_t *e)
{
	const char *p = spaces(e->text);
	bool y;

	if (!strncmp(p, "r=", 2)) {
		e->kind = K_POLAR;
		p += 2;
		return scan(e, &e->code, &p, EXPR_T, 0, 0) && scan_range(e, &p) && finish(e, p);
	}
	if (!strncmp(p, "y'=", 3)) {
		e->kind = K_SLOPES;
		p += 3;
		if (!scan(e, &e->code, &p, EXPR_X | EXPR_Y, 0, 0))
			return false;
		p = spaces(p);
		if (*p == '|') {
			p++;
			if (!scan(e, &e->lo, &p, 0, 0, 0))
				return false;
			p = spaces(p);
			if (*p != ',')
				return fail(e, p, "a point such as |0,1 expected");
			p++;
			if (!scan(e, &e->hi, &p, 0, 0, 0))
				return false;
			e->has_lo = true;
		}
		return finish(e, p);
	}
	bool xy = !strncmp(p, "xy=", 3);
	const char *sep = separator(p, &y);
	if (xy || (sep && *sep == ',')) {
		e->kind = K_PARAMETRIC;
		p += xy ? 3 : 0;
		if (!scan(e, &e->code, &p, EXPR_T, 0, 0))
			return false;
		p = spaces(p);
		if (*p != ',')
			return fail(e, p, "',' and y(t) expected");
		p++;
		return scan(e, &e->code2, &p, EXPR_T, 0, 0) && scan_range(e, &p) && finish(e, p);
	}

	/* y=... without another y is a function */
	if (p[0] == 'y' && *spaces(p + 1) == '=') {
		const char *right = spaces(p + 1) + 1;
		sep = separator(right, &y);
		if (!y && (!sep || *sep == '|'))
			p = right;
		else
			sep = right - 1, y = true;
	}
	if (y || (sep && *sep != '|')) {
		e->kind = K_RELATION;
		if (!scan(e, &e->code, &p, EXPR_X | EXPR_Y, 0, 0))
			return false;
		p = spaces(p);
		if (!*p || !strchr("=<>", *p))
			return fail(e, p, *p ? "unexpected character" : "'=', '<' or '>' expected");
		e->rel = *p == '=' ? R_EQUAL : *p == '<' ? R_LESS : R_GREATER;
		if (*p++ != '=' && *p == '=') {
			p++;
			e->rel++;
		}
		if (!scan(e, &e->code, &p, EXPR_X | EXPR_Y, 1, 1))
			return false;
		if (e->code.n >= EXPR_MAX_CODE)
			return fail(e, p, "expression too long");
		expr_subtract(&e->code);
		return finish(e, p);
	}
	e->kind = K_FUNCTION;
	return scan(e, &e->code, &p, EXPR_X, 1, 0) && finish(e, p);
}

bool eq_parse(equation_t *e)
{
	e->err = NULL;
	e->errpos = 0;
	e->has_lo = false;
	e->members = 1;
	e->params = 0;
	e->kind = K_FUNCTION;
	memset(&e->code, 0, sizeof e->code);
	memset(&e->code2, 0, sizeof e->code2);
	memset(&e->lo, 0, sizeof e->lo);
	memset(&e->hi, 0, sizeof e->hi);
	e->ok = e->text[0] != 0;
	return e->ok && parse(e);
}

/* What x and the equations it refers to use. Returns the derivatives taken along the longest
   chain; -1: refers to itself, -2: to something that isn't a function. */
static int closure(const expr_t *x, unsigned visiting, int *members, unsigned *params)
{
	int deepest = 0;
	if (x->members > *members)
		*members = x->members;
	*params |= x->params;
	for (int i = 0; i < NEQ; i++) {
		if (!(x->refs >> i & 1))
			continue;
		if (visiting >> i & 1)
			return -1;
		if (!eqs[i].ok || eqs[i].kind != K_FUNCTION)
			return -2;
		int d = closure(&eqs[i].code, visiting | 1 << i, members, params);
		if (d < 0)
			return d;
		d += x->primes[i];
		if (d > deepest)
			deepest = d;
	}
	return deepest;
}

void eqs_compile(void)
{
	bool bad[NEQ];
	const char *why[NEQ];
	for (int i = 0; i < NEQ; i++)
		eq_parse(&eqs[i]);
	for (int i = 0; i < NEQ; i++) {
		equation_t *e = &eqs[i];
		const expr_t *part[4] = {&e->code, &e->code2, &e->lo, &e->hi};
		bad[i] = false;
		if (!e->ok)
			continue;
		for (int k = 0; k < 4 && !bad[i]; k++) {
			int d = closure(part[k], e->kind == K_FUNCTION ? 1 << i : 0, &e->members, &e->params);
			bad[i] = d < 0 || d > EXPR_MAX_PRIMES;
			why[i] = d == -1 ? "refers to itself" : d == -2 ? "refers to an equation that isn't y=f(x)" :
				"too many derivatives";
		}
	}
	for (int i = 0; i < NEQ; i++) {
		if (bad[i])
			fail(&eqs[i], eqs[i].text, why[i]);
		expr_refs[i] = NULL;
	}
	for (int i = 0; i < NEQ; i++)
		if (eqs[i].ok && eqs[i].kind == K_FUNCTION)
			expr_refs[i] = &eqs[i].code;
}

bool eq_range(const equation_t *e, double *lo, double *hi)
{
	*lo = 0;
	*hi = 6.28318530717958647692;
	if (e->has_lo && !(expr_const(&e->lo, lo) && expr_const(&e->hi, hi)))
		return false;
	return isfinite(*lo) && isfinite(*hi) && *lo < *hi;
}

bool eq_start(const equation_t *e, double *x, double *y)
{
	return e->has_lo && expr_const(&e->lo, x) && expr_const(&e->hi, y) && isfinite(*x) && isfinite(*y);
}

void eq_point(const equation_t *e, double t, int order, double x[3], double y[3])
{
	if (e->kind == K_PARAMETRIC) {
		expr_eval_jet(&e->code, t, order, x);
		expr_eval_jet(&e->code2, t, order, y);
	}
	else if (e->kind == K_POLAR) {
		double r[3], c = cos(t), s = sin(t);
		expr_eval_jet(&e->code, t, order, r);
		x[0] = r[0] * c;
		y[0] = r[0] * s;
		if (order >= 1) {
			x[1] = r[1] * c - r[0] * s;
			y[1] = r[1] * s + r[0] * c;
		}
	}
	else {
		x[0] = t;
		x[1] = 1;
		expr_eval_jet(&e->code, t, order, y);
	}
}

bool eq_point_ff(const equation_t *e, ff t, ff *x, ff *y)
{
	if (e->kind == K_PARAMETRIC) {
		*x = expr_eval(&e->code, t);
		*y = expr_eval(&e->code2, t);
	}
	else if (e->kind == K_POLAR) {
		ff r = expr_eval(&e->code, t);
		*x = ff_mul(r, ff_cos(t));
		*y = ff_mul(r, ff_sin(t));
	}
	else {
		*x = t;
		*y = expr_eval(&e->code, t);
	}
	return ff_finite(*x) && ff_finite(*y);
}
