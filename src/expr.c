// Recursive-descent parser emitting postfix code, and its evaluator.
//
//   expr    := term (('+' | '-') term)*
//   term    := unary (('*' | '/') unary | unary)*      -- the bare case is 2x, 3sin(x), (x+1)(x-1)
//   unary   := ('-' | '+') unary | power
//   power   := primary ('^' unary)?                    -- right-associative, 2^-x allowed
//   primary := number | x | pi | e | name '(' expr ')' | '(' expr ')'
//
// So -x^2 = -(x^2) and 2x^2 = 2(x^2), as on a calculator. Numbers are single-precision floats in
// our own fast arithmetic (ff.h): the CPU has no FPU. Constant sub-expressions are folded while
// compiling (2pi is one constant) and a division by a constant becomes a multiplication.
//
// The same program can also be run in double precision with derivatives (expr_eval_jet), which is
// what trace and the analysis tools use; for that every constant is kept in both precisions.

#include "expr.h"
#include <math.h>
#include <string.h>

#define PI_D 3.14159265358979323846
#define E_D 2.71828182845904523536

enum {
	OP_CONST, OP_X, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_POW, OP_NEG, OP_SQR, OP_FN,
};

enum {
	F_SIN, F_COS, F_TAN, F_ASIN, F_ACOS, F_ATAN, F_SINH, F_COSH, F_TANH,
	F_SQRT, F_ABS, F_LN, F_LOG, F_EXP, F_FLOOR, F_CEIL,
};

// Longest names first, so "sinh" is not read as "sin" followed by "h"
static const struct { const char *name; int fn; } functions[] = {
	{"asin", F_ASIN}, {"acos", F_ACOS}, {"atan", F_ATAN},
	{"sinh", F_SINH}, {"cosh", F_COSH}, {"tanh", F_TANH},
	{"sqrt", F_SQRT}, {"floor", F_FLOOR}, {"ceil", F_CEIL},
	{"sin", F_SIN}, {"cos", F_COS}, {"tan", F_TAN},
	{"abs", F_ABS}, {"exp", F_EXP}, {"log", F_LOG}, {"ln", F_LN},
};

typedef struct {
	expr_t *e;
	const char *src;
	const char *p;
	const char *err;
	const char *errp;
	int depth;
	int maxdepth;
} parser_t;

static void fail(parser_t *ps, const char *msg)
{
	if (!ps->err) {
		ps->err = msg;
		ps->errp = ps->p;
	}
}

static void skip(parser_t *ps)
{
	while (*ps->p == ' ')
		ps->p++;
}

static int is_binary(int op)
{
	return op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_DIV || op == OP_POW;
}

/* After an operator: if its operands are constants, replace the lot by the result; a division
   by a constant becomes a multiplication by its reciprocal. */
static void fold(expr_t *e)
{
	expr_insn_t *c = e->code;
	int n = e->n, op = c[n - 1].op;
	int arity = is_binary(op) ? 2 : (op == OP_NEG || op == OP_SQR || op == OP_FN) ? 1 : 0;
	if (!arity || n < arity + 1)
		return;
	int consts = c[n - 2].op == OP_CONST && (arity == 1 || c[n - 3].op == OP_CONST);
	if (consts) {
		expr_t tmp;
		memcpy(tmp.code, c + n - 1 - arity, (arity + 1) * sizeof *c);
		memcpy(tmp.dval, e->dval + n - 1 - arity, (arity + 1) * sizeof *e->dval);
		tmp.n = arity + 1;
		double v[3];
		expr_eval_jet(&tmp, 0, 0, v);
		e->n -= arity;
		c[e->n - 1] = (expr_insn_t){OP_CONST, 0, ff_of((float)v[0])};
		e->dval[e->n - 1] = v[0];
		return;
	}
	if (op == OP_DIV && c[n - 2].op == OP_CONST) {
		e->dval[n - 2] = 1 / e->dval[n - 2];
		c[n - 2].val = ff_of((float)e->dval[n - 2]);
		c[n - 1].op = OP_MUL;
	}
}

static void emit(parser_t *ps, int op, int fn, double val)
{
	if (ps->e->n >= EXPR_MAX_CODE) {
		fail(ps, "expression too long");
		return;
	}
	ps->e->dval[ps->e->n] = val;
	ps->e->code[ps->e->n++] = (expr_insn_t){op, fn, ff_of((float)val)};
	if (op == OP_CONST || op == OP_X)
		ps->depth++;
	else if (is_binary(op))
		ps->depth--;
	if (ps->depth > ps->maxdepth)
		ps->maxdepth = ps->depth;
	fold(ps->e);
}

// Whether the next token can start a primary (for implicit multiplication)
static int starts_primary(parser_t *ps)
{
	char c = *ps->p;
	return (c >= '0' && c <= '9') || c == '.' || c == '(' || (c >= 'a' && c <= 'z');
}

static void parse_expr(parser_t *ps);
static void parse_unary(parser_t *ps);

static void parse_primary(parser_t *ps)
{
	skip(ps);
	const char *p = ps->p;
	if ((*p >= '0' && *p <= '9') || *p == '.') {
		double v = 0, scale = 1;
		int digits = 0;
		while (*p >= '0' && *p <= '9')
			v = v * 10 + (*p++ - '0'), digits++;
		if (*p == '.') {
			p++;
			while (*p >= '0' && *p <= '9')
				v = v * 10 + (*p++ - '0'), scale *= 10, digits++;
		}
		if (!digits) {
			fail(ps, "number expected");
			return;
		}
		ps->p = p;
		emit(ps, OP_CONST, 0, v / scale);
		return;
	}
	if (*p == '(') {
		ps->p++;
		parse_expr(ps);
		skip(ps);
		if (*ps->p != ')') {
			fail(ps, "')' expected");
			return;
		}
		ps->p++;
		return;
	}
	for (unsigned i = 0; i < sizeof functions / sizeof *functions; i++) {
		size_t n = strlen(functions[i].name);
		if (strncmp(p, functions[i].name, n))
			continue;
		ps->p = p + n;
		skip(ps);
		if (*ps->p != '(') {
			fail(ps, "'(' expected after the function name");
			return;
		}
		ps->p++;
		parse_expr(ps);
		skip(ps);
		if (*ps->p != ')') {
			fail(ps, "')' expected");
			return;
		}
		ps->p++;
		emit(ps, OP_FN, functions[i].fn, 0);
		return;
	}
	if (!strncmp(p, "pi", 2)) {
		ps->p = p + 2;
		emit(ps, OP_CONST, 0, PI_D);
		return;
	}
	if (*p == 'x') {
		ps->p = p + 1;
		emit(ps, OP_X, 0, 0);
		return;
	}
	if (*p == 'e') {
		ps->p = p + 1;
		emit(ps, OP_CONST, 0, E_D);
		return;
	}
	fail(ps, *p ? "unexpected character" : "unexpected end");
}

static void parse_power(parser_t *ps)
{
	parse_primary(ps);
	skip(ps);
	if (*ps->p == '^') {
		ps->p++;
		skip(ps);
		// x^2 is so common that it gets its own instruction
		if (ps->p[0] == '2' && !(ps->p[1] >= '0' && ps->p[1] <= '9') && ps->p[1] != '.') {
			ps->p++;
			emit(ps, OP_SQR, 0, 0);
			return;
		}
		parse_unary(ps);
		emit(ps, OP_POW, 0, 0);
	}
}

static void parse_unary(parser_t *ps)
{
	skip(ps);
	if (*ps->p == '-') {
		ps->p++;
		parse_unary(ps);
		emit(ps, OP_NEG, 0, 0);
	}
	else if (*ps->p == '+') {
		ps->p++;
		parse_unary(ps);
	}
	else
		parse_power(ps);
}

static void parse_term(parser_t *ps)
{
	parse_unary(ps);
	for (;;) {
		skip(ps);
		char c = *ps->p;
		if (c == '*' || c == '/') {
			ps->p++;
			parse_unary(ps);
			emit(ps, c == '*' ? OP_MUL : OP_DIV, 0, 0);
		}
		else if (starts_primary(ps)) {
			parse_power(ps);
			emit(ps, OP_MUL, 0, 0);
		}
		else
			return;
		if (ps->err)
			return;
	}
}

static void parse_expr(parser_t *ps)
{
	parse_term(ps);
	for (;;) {
		skip(ps);
		char c = *ps->p;
		if (c != '+' && c != '-')
			return;
		ps->p++;
		parse_term(ps);
		emit(ps, c == '+' ? OP_ADD : OP_SUB, 0, 0);
		if (ps->err)
			return;
	}
}

int expr_compile(expr_t *e, const char *src, const char **err, int *errpos)
{
	parser_t ps = {.e = e, .src = src, .p = src};
	e->n = 0;
	skip(&ps);
	// A leading "y=" is accepted and ignored
	if (ps.p[0] == 'y' && ps.p[1] == '=')
		ps.p += 2;
	skip(&ps);
	if (!*ps.p)
		fail(&ps, "empty");
	else
		parse_expr(&ps);
	skip(&ps);
	if (!ps.err && *ps.p)
		fail(&ps, *ps.p == ')' ? "too many ')'" : "unexpected character");
	if (!ps.err && ps.maxdepth > EXPR_MAX_STACK)
		fail(&ps, "expression too deep");
	if (ps.err) {
		*err = ps.err;
		*errpos = ps.errp - src;
		e->n = 0;
		return -1;
	}
	return 0;
}

static ff power(ff a, ff b)
{
	/* Small integer exponents by multiplication: exact for negative bases, and much faster */
	if (ff_lt(ff_abs(b), ff_of(16.5f))) {
		int32_t k = ff_trunc_int(b);
		if (ff_from_int(k) == b || (!k && !(b & ~FF_SIGN))) {
			ff r = FF_ONE;
			int m = k < 0 ? -k : k;
			while (m--)
				r = ff_mul(r, a);
			return k < 0 ? ff_div(FF_ONE, r) : r;
		}
	}
	/* A larger integer exponent of a negative base (integers up to 2^24 are exact) */
	if ((a & FF_SIGN) && (a & ~FF_SIGN) && ff_finite(b) && ff_floor(b) == b) {
		ff r = ff_pow(ff_abs(a), b);
		int odd = ff_lt(ff_abs(b), ff_of(16777216.0f)) && (ff_trunc_int(b) & 1);
		return odd ? ff_neg(r) : r;
	}
	return ff_pow(a, b);
}

ff expr_eval(const expr_t *e, ff x)
{
	ff st[EXPR_MAX_STACK];
	int sp = 0;
	const expr_insn_t *c = e->code, *end = e->code + e->n;
	if (c == end)
		return FF_NAN;
	for (; c < end; c++) {
		switch (c->op) {
		case OP_CONST: st[sp++] = c->val; break;
		case OP_X:     st[sp++] = x; break;
		case OP_ADD:   sp--; st[sp - 1] = ff_add(st[sp - 1], st[sp]); break;
		case OP_SUB:   sp--; st[sp - 1] = ff_sub(st[sp - 1], st[sp]); break;
		case OP_MUL:   sp--; st[sp - 1] = ff_mul(st[sp - 1], st[sp]); break;
		case OP_DIV:   sp--; st[sp - 1] = ff_div(st[sp - 1], st[sp]); break;
		case OP_POW:   sp--; st[sp - 1] = power(st[sp - 1], st[sp]); break;
		case OP_NEG:   st[sp - 1] = ff_neg(st[sp - 1]); break;
		case OP_SQR:   st[sp - 1] = ff_mul(st[sp - 1], st[sp - 1]); break;
		case OP_FN: {
			ff a = st[sp - 1], t;
			switch (c->fn) {
			case F_SIN:   a = ff_sin(a); break;
			case F_COS:   a = ff_cos(a); break;
			case F_TAN:   a = ff_tan(a); break;
			case F_ASIN:  a = ff_asin(a); break;
			case F_ACOS:  a = ff_acos(a); break;
			case F_ATAN:  a = ff_atan(a); break;
			case F_SINH:
				t = ff_exp(a);
				a = ff_mul(ff_sub(t, ff_div(FF_ONE, t)), ff_of(0.5f));
				break;
			case F_COSH:
				t = ff_exp(a);
				a = ff_mul(ff_add(t, ff_div(FF_ONE, t)), ff_of(0.5f));
				break;
			case F_TANH:
				if (ff_lt(ff_of(9.0f), ff_abs(a)))
					a = (a & FF_SIGN) | FF_ONE;
				else {
					t = ff_exp(ff_add(a, a));
					a = ff_div(ff_sub(t, FF_ONE), ff_add(t, FF_ONE));
				}
				break;
			case F_SQRT:  a = ff_sqrt(a); break;
			case F_ABS:   a = ff_abs(a); break;
			case F_LN:    a = ff_log(a); break;
			case F_LOG:   a = ff_mul(ff_log(a), ff_of(0.43429448f)); break;
			case F_EXP:   a = ff_exp(a); break;
			case F_FLOOR: a = ff_floor(a); break;
			case F_CEIL:  a = ff_ceil(a); break;
			}
			st[sp - 1] = a;
			break;
		}
		}
	}
	return st[0];
}

static double dpower(double a, double b)
{
	/* The same rule as power(), so both precisions have the same domain */
	if (fabs(b) < 16.5 && b == (int)b) {
		double r = 1;
		int k = (int)b, m = k < 0 ? -k : k;
		while (m--)
			r *= a;
		return k < 0 ? 1 / r : r;
	}
	return pow(a, b);
}

/* u := g(u), given g and its derivatives at u: the chain rule. Where u is constant the result is
   too, even if g's derivative is infinite there. */
static void chain(double *u, int order, double g0, double g1, double g2)
{
	double d1 = u[1], d2 = u[2];
	u[0] = g0;
	if (order >= 1)
		u[1] = d1 != 0 ? g1 * d1 : 0;
	if (order >= 2)
		u[2] = (d1 != 0 ? g2 * d1 * d1 : 0) + (d2 != 0 ? g1 * d2 : 0);
}

static void jet_mul(double *u, const double *v, int order)
{
	if (order >= 2)
		u[2] = u[2] * v[0] + 2 * u[1] * v[1] + u[0] * v[2];
	if (order >= 1)
		u[1] = u[1] * v[0] + u[0] * v[1];
	u[0] *= v[0];
}

static void jet_pow(double *a, const double *b, int order)
{
	double v = dpower(a[0], b[0]);
	if (order == 0) {
		a[0] = v;
		return;
	}
	if (b[1] == 0 && b[2] == 0) {
		double n = b[0];
		chain(a, order, v, n == 0 ? 0 : n * dpower(a[0], n - 1),
			order < 2 || n == 0 || n == 1 ? 0 : n * (n - 1) * dpower(a[0], n - 2));
		return;
	}
	/* a^b = exp(b ln a) */
	double t[3] = {b[0], b[1], b[2]}, l = log(a[0]);
	chain(a, order, l, 1 / a[0], -1 / (a[0] * a[0]));
	jet_mul(t, a, order);
	chain(t, order, v, v, v);
	memcpy(a, t, sizeof t);
}

static void jet_fn(double *u, int fn, int order)
{
	double a = u[0], g, h;
	/* A constant argument, or no derivatives asked: only the value */
	int o = order && (u[1] != 0 || (order >= 2 && u[2] != 0));
	switch (fn) {
	case F_SIN:
		g = sin(a);
		chain(u, order, g, o ? cos(a) : 0, -g);
		break;
	case F_COS:
		g = cos(a);
		chain(u, order, g, o ? -sin(a) : 0, -g);
		break;
	case F_TAN:
		g = tan(a);
		h = 1 + g * g;
		chain(u, order, g, h, 2 * g * h);
		break;
	case F_ASIN:
	case F_ACOS:
		g = fn == F_ASIN ? asin(a) : acos(a);
		h = o ? 1 / sqrt(1 - a * a) : 0;
		if (fn == F_ACOS)
			h = -h;
		chain(u, order, g, h, o ? a * h / (1 - a * a) : 0);
		break;
	case F_ATAN:
		h = o ? 1 / (1 + a * a) : 0;
		chain(u, order, atan(a), h, -2 * a * h * h);
		break;
	case F_SINH:
	case F_COSH: {
		double p = exp(a), m = 1 / p, s = (p - m) / 2, c = (p + m) / 2;
		if (fn == F_SINH && fabs(a) < 1e-3)
			s = a * (1 + a * a / 6);        /* p - m would cancel */
		if (fn == F_SINH)
			chain(u, order, s, c, s);
		else
			chain(u, order, c, s, c);
		break;
	}
	case F_TANH:
		g = tanh(a);
		h = 1 - g * g;
		chain(u, order, g, h, -2 * g * h);
		break;
	case F_SQRT:
		g = sqrt(a);
		h = o ? 0.5 / g : 0;
		chain(u, order, g, h, o ? -0.5 * h / a : 0);
		break;
	case F_ABS:
		chain(u, order, fabs(a), a < 0 ? -1 : a > 0 ? 1 : NAN, 0);
		break;
	case F_LN:
	case F_LOG:
		h = fn == F_LN ? 1 : 0.43429448190325182765;
		chain(u, order, log(a) * h, o ? h / a : 0, o ? -h / (a * a) : 0);
		break;
	case F_EXP:
		g = exp(a);
		chain(u, order, g, g, g);
		break;
	case F_FLOOR:
		chain(u, order, floor(a), 0, 0);
		break;
	case F_CEIL:
		chain(u, order, ceil(a), 0, 0);
		break;
	}
}

void expr_eval_jet(const expr_t *e, double x, int order, double out[3])
{
	double st[EXPR_MAX_STACK][3];
	int sp = 0;
	out[0] = out[1] = out[2] = NAN;
	for (int i = 0; i < e->n; i++) {
		double *b = sp ? st[sp - 1] : NULL, *a = sp > 1 ? st[sp - 2] : NULL;
		switch (e->code[i].op) {
		case OP_CONST:
			st[sp][0] = e->dval[i];
			st[sp][1] = st[sp][2] = 0;
			sp++;
			break;
		case OP_X:
			st[sp][0] = x;
			st[sp][1] = 1;
			st[sp][2] = 0;
			sp++;
			break;
		case OP_ADD:
			for (int k = 0; k <= order; k++)
				a[k] += b[k];
			sp--;
			break;
		case OP_SUB:
			for (int k = 0; k <= order; k++)
				a[k] -= b[k];
			sp--;
			break;
		case OP_MUL:
			jet_mul(a, b, order);
			sp--;
			break;
		case OP_DIV:
			if (order == 0)
				a[0] /= b[0];
			else {
				double q = a[0] / b[0], r = 1 / b[0];
				chain(b, order, r, -r * r, 2 * r * r * r);
				jet_mul(a, b, order);
				a[0] = q;       /* correctly rounded, unlike a * (1/b) */
			}
			sp--;
			break;
		case OP_POW:
			jet_pow(a, b, order);
			sp--;
			break;
		case OP_NEG:
			for (int k = 0; k <= order; k++)
				b[k] = -b[k];
			break;
		case OP_SQR:
			chain(b, order, b[0] * b[0], 2 * b[0], 2);
			break;
		case OP_FN:
			jet_fn(b, e->code[i].fn, order);
			break;
		}
	}
	if (sp)
		memcpy(out, st[0], (order + 1) * sizeof(double));
}

int expr_const(const expr_t *e, double *v)
{
	/* folding leaves a single constant when there is no x */
	if (e->n != 1 || e->code[0].op != OP_CONST)
		return 0;
	*v = e->dval[0];
	return 1;
}
