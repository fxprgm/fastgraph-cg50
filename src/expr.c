// Recursive-descent parser emitting postfix code, and its evaluator.
//
//   expr    := term (('+' | '-') term)*
//   term    := unary (('*' | '/') unary | unary)*      -- the bare case is 2x, 3sin(x), (x+1)(x-1)
//   unary   := ('-' | '+') unary | power
//   power   := primary ('^' unary)?                    -- right-associative, 2^-x allowed
//   primary := number | x | y | t | pi | e | parameter | name '(' expr ')' | '(' expr ')'
//            | '{' item (',' item)* '}' | 'Y' digit "'"* ('(' expr ')')?
//   where   := expr ('|' expr (('<' | '<=' | '>' | '>=') expr)+)*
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
	OP_Y,
	OP_PARAM,       /* fn: which */
	OP_LIST,        /* fn: length; that many items follow, of which one is taken */
	OP_ITEM, OP_ITEM_PARAM,
	OP_CALL,        /* fn: equation | derivative << 4 */
	OP_LT, OP_LE, OP_GT, OP_GE, OP_AND,
	OP_WHERE,       /* value, condition: undefined where that is 0 */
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

const char expr_param_names[EXPR_PARAMS + 1] = "abcdkn";
double expr_param[EXPR_PARAMS] = {1, 1, 1, 1, 1, 1};
static ff param_ff[EXPR_PARAMS] = {FF_ONE, FF_ONE, FF_ONE, FF_ONE, FF_ONE, FF_ONE};
const expr_t *expr_refs[EXPR_REFS];
int expr_member;
ff expr_y;
static double y_d;

void expr_set_param(int i, double v)
{
	expr_param[i] = v;
	param_ff[i] = ff_of((float)v);
}

void expr_set_y(double y)
{
	y_d = y;
	expr_y = ff_of((float)y);
}

typedef struct {
	expr_t *e;
	const char *src;
	const char *p;
	const char *err;
	const char *errp;
	int depth;
	int maxdepth;
	unsigned vars;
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

static int foldable(int op)
{
	return op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_DIV || op == OP_POW;
}

/* After an operator: if its operands are constants, replace the lot by the result; a division
   by a constant becomes a multiplication by its reciprocal. */
static void fold(expr_t *e)
{
	expr_insn_t *c = e->code;
	int n = e->n, op = c[n - 1].op;
	int arity = foldable(op) ? 2 : (op == OP_NEG || op == OP_SQR || op == OP_FN) ? 1 : 0;
	if (!arity || n < arity + 1)
		return;
	int consts = c[n - 2].op == OP_CONST && (arity == 1 || c[n - 3].op == OP_CONST);
	if (consts) {
		expr_t tmp = {0};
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
	if (op == OP_CONST || op == OP_X || op == OP_Y || op == OP_PARAM || op == OP_LIST)
		ps->depth++;
	else if (foldable(op) || (op >= OP_LT && op <= OP_WHERE))
		ps->depth--;
	if (ps->depth > ps->maxdepth)
		ps->maxdepth = ps->depth;
	fold(ps->e);
}

// Whether the next token can start a primary (for implicit multiplication)
static int starts_primary(parser_t *ps)
{
	char c = *ps->p;
	return (c >= '0' && c <= '9') || c == '.' || c == '(' || c == '{' || c == 'Y' || (c >= 'a' && c <= 'z');
}

static void parse_expr(parser_t *ps);
static void parse_unary(parser_t *ps);

static int param_index(char c)
{
	const char *p = c ? strchr(expr_param_names, c) : NULL;
	return p ? (int)(p - expr_param_names) : -1;
}

static void variable(parser_t *ps, int op, unsigned use, unsigned need, const char *msg)
{
	if (!(ps->vars & need)) {
		fail(ps, msg);
		return;
	}
	ps->p++;
	ps->e->uses |= use;
	emit(ps, op, 0, 0);
}

/* {1,2,3}: constants or parameters */
static void parse_list(parser_t *ps)
{
	static int inside;      /* an item is an expression of its own, which takes much stack */
	expr_t *e = ps->e;
	int at = e->n, count = 0;
	if (inside) {
		fail(ps, "a list in a list");
		return;
	}
	emit(ps, OP_LIST, 0, 0);
	do {
		ps->p++;
		expr_t item;
		const char *err, *start = ps->p;
		inside = 1;
		int bad = expr_scan(&item, &ps->p, 0, 0, 0, &err);
		inside = 0;
		if (bad) {
			fail(ps, err);
			return;
		}
		if (item.n != 1 || (item.code[0].op != OP_CONST && item.code[0].op != OP_PARAM)) {
			ps->p = start;
			fail(ps, "a number or one letter expected");
			return;
		}
		if (++count > EXPR_MAX_MEMBERS) {
			fail(ps, "too many in the list");
			return;
		}
		e->params |= item.params;
		e->uses |= item.uses;
		emit(ps, item.code[0].op == OP_CONST ? OP_ITEM : OP_ITEM_PARAM, item.code[0].fn, item.dval[0]);
		skip(ps);
	} while (*ps->p == ',');
	if (*ps->p != '}') {
		fail(ps, "'}' expected");
		return;
	}
	ps->p++;
	if (ps->err)
		return;
	e->code[at].fn = count;
	if (count > e->members)
		e->members = count;
}

/* Y1, Y1', Y1''(2x) */
static void parse_reference(parser_t *ps)
{
	int k = ps->p[1] - '1', primes = 0;
	if (k < 0 || k >= EXPR_REFS) {
		fail(ps, "Y1 to Y6 expected");
		return;
	}
	ps->p += 2;
	while (*ps->p == '\'') {
		ps->p++;
		primes++;
	}
	if (primes > 2) {
		fail(ps, "at most two '");
		return;
	}
	ps->e->refs |= 1 << k;
	if (primes > ps->e->primes[k])
		ps->e->primes[k] = primes;
	if (*ps->p == '(') {
		ps->p++;
		parse_expr(ps);
		skip(ps);
		if (*ps->p != ')') {
			fail(ps, "')' expected");
			return;
		}
		ps->p++;
	}
	else if (!(ps->vars & EXPR_X)) {
		fail(ps, "'(' expected");
		return;
	}
	else {
		ps->e->uses |= EXPR_X;
		emit(ps, OP_X, 0, 0);
	}
	emit(ps, OP_CALL, k | primes << 4, 0);
}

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
		variable(ps, OP_X, EXPR_X, EXPR_X, ps->vars & EXPR_T ? "t expected, not x" : "a number, without x");
		return;
	}
	if (*p == 't') {
		variable(ps, OP_X, EXPR_X, EXPR_T, "t is for r= and xy= curves");
		return;
	}
	if (*p == 'y') {
		variable(ps, OP_Y, EXPR_Y, EXPR_Y, "y can't be used here");
		return;
	}
	if (*p == 'Y') {
		parse_reference(ps);
		return;
	}
	if (*p == '{') {
		parse_list(ps);
		return;
	}
	if (param_index(*p) >= 0) {
		int i = param_index(*p);
		ps->p = p + 1;
		ps->e->uses |= EXPR_PARAM;
		ps->e->params |= 1 << i;
		emit(ps, OP_PARAM, i, 0);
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

static int parse_relop(parser_t *ps)
{
	skip(ps);
	int op = *ps->p == '<' ? OP_LT : *ps->p == '>' ? OP_GT : -1;
	if (op < 0)
		return op;
	ps->p++;
	if (*ps->p == '=') {
		ps->p++;
		op++;
	}
	return op;
}

/* a < b < c: a<b and b<c, for which the code of b is repeated */
static void parse_condition(parser_t *ps)
{
	expr_t *e = ps->e;
	parse_expr(ps);
	int op = parse_relop(ps);
	if (op < 0) {
		fail(ps, "'<' or '>' expected");
		return;
	}
	for (int first = 1; op >= 0 && !ps->err; first = 0) {
		int from = e->n;
		parse_expr(ps);
		int to = e->n;
		emit(ps, op, 0, 0);
		if (!first)
			emit(ps, OP_AND, 0, 0);
		op = parse_relop(ps);
		if (op < 0 || ps->err)
			break;
		if (e->n + to - from > EXPR_MAX_CODE) {
			fail(ps, "expression too long");
			return;
		}
		memcpy(e->code + e->n, e->code + from, (to - from) * sizeof *e->code);
		memcpy(e->dval + e->n, e->dval + from, (to - from) * sizeof *e->dval);
		e->n += to - from;
		ps->depth++;    /* and what it needed before is one deeper now */
		ps->maxdepth++;
	}
}

int expr_scan(expr_t *e, const char **src, unsigned vars, int where, int append, const char **err)
{
	parser_t ps = {.e = e, .src = *src, .p = *src, .vars = vars};
	if (append)
		ps.depth = ps.maxdepth = 1;
	else {
		memset(e, 0, sizeof *e);
		e->members = 1;
	}
	skip(&ps);
	if (!*ps.p)
		fail(&ps, append ? "unexpected end" : "empty");
	else
		parse_expr(&ps);
	skip(&ps);
	while (where && !ps.err && *ps.p == '|') {
		ps.p++;
		parse_condition(&ps);
		emit(&ps, OP_WHERE, 0, 0);
		skip(&ps);
	}
	if (!ps.err && ps.maxdepth > EXPR_MAX_STACK)
		fail(&ps, "expression too deep");
	if (ps.err) {
		*src = ps.errp;
		*err = ps.err;
		e->n = 0;
		return -1;
	}
	*src = ps.p;
	return 0;
}

void expr_subtract(expr_t *e)
{
	if (e->n < EXPR_MAX_CODE) {
		e->dval[e->n] = 0;
		e->code[e->n++] = (expr_insn_t){OP_SUB, 0, 0};
	}
}

int expr_compile(expr_t *e, const char *src, const char **err, int *errpos)
{
	const char *p = src;
	while (*p == ' ')
		p++;
	// A leading "y=" is accepted and ignored
	if (p[0] == 'y' && p[1] == '=')
		p += 2;
	int r = expr_scan(e, &p, EXPR_X, 1, 0, err);
	if (!r && *p) {
		*err = *p == ')' ? "too many ')'" : "unexpected character";
		r = -1;
	}
	if (r) {
		*errpos = p - src;
		e->n = 0;
	}
	return r;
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

static ff ff_sinh(ff p, ff m)
{
	return ff_mul(ff_sub(p, m), ff_of(0.5f));
}

static ff ff_tanh(ff a)
{
	if (ff_lt(ff_of(9.0f), ff_abs(a)))
		return (a & FF_SIGN) | FF_ONE;
	ff t = ff_exp(ff_add(a, a));
	return ff_div(ff_sub(t, FF_ONE), ff_add(t, FF_ONE));
}

/* sinh, given exp(a) and exp(-a), which cancel near 0 */
static double dsinh(double a, double p, double m)
{
	return fabs(a) < 1e-3 ? a * (1 + a * a / 6) : (p - m) / 2;
}

/* One more than the highest order: 2 for the analysis, and the 's in the expressions */
#define EXPR_ORDERS (2 + EXPR_MAX_PRIMES + 1)

#define T double
#define J(name) dj_##name
#define LIT(v) (v)
#define INT(i) ((double)(i))
#define ADD(a, b) ((a) + (b))
#define SUB(a, b) ((a) - (b))
#define MUL(a, b) ((a) * (b))
#define DIV(a, b) ((a) / (b))
#define NEG(a) (-(a))
#define ISZERO(a) ((a) == 0)
#define LESS(a, b) ((a) < (b))
#define FINITE(a) isfinite(a)
#define CONSTANT(e, i) ((e)->dval[i])
#define PARAM(i) expr_param[i]
#define Y_VALUE y_d
#define VAL_SIN sin
#define VAL_COS cos
#define VAL_TAN tan
#define VAL_ASIN asin
#define VAL_ACOS acos
#define VAL_ATAN atan
#define VAL_SINH dsinh
#define VAL_TANH tanh
#define VAL_SQRT sqrt
#define VAL_LN log
#define VAL_EXP exp
#define VAL_FLOOR floor
#define VAL_POW dpower
#include "taylor.inc"

#define T ff
#define J(name) fj_##name
#define LIT(v) ff_of((float)(v))
#define INT(i) ff_from_int(i)
#define ADD ff_add
#define SUB ff_sub
#define MUL ff_mul
#define DIV ff_div
#define NEG ff_neg
#define ISZERO(a) (!((a) & ~FF_SIGN))
#define LESS ff_lt
#define FINITE ff_finite
#define CONSTANT(e, i) ((e)->code[i].val)
#define PARAM(i) param_ff[i]
#define Y_VALUE expr_y
#define VAL_SIN ff_sin
#define VAL_COS ff_cos
#define VAL_TAN ff_tan
#define VAL_ASIN ff_asin
#define VAL_ACOS ff_acos
#define VAL_ATAN ff_atan
#define VAL_SINH(a, p, m) ff_sinh(p, m)
#define VAL_TANH ff_tanh
#define VAL_SQRT ff_sqrt
#define VAL_LN ff_log
#define VAL_EXP ff_exp
#define VAL_FLOOR ff_floor
#define VAL_POW power
#include "taylor.inc"

void expr_eval_jet(const expr_t *e, double x, int order, double out[3])
{
	double in[EXPR_ORDERS] = {x, 1}, c[EXPR_ORDERS];
	dj_eval(e, in, order, c);
	out[0] = c[0];
	if (order >= 1)
		out[1] = c[1];
	if (order >= 2)
		out[2] = 2 * c[2];
}

int expr_const(const expr_t *e, double *v)
{
	double out[3];
	if (e->uses & (EXPR_X | EXPR_Y))
		return 0;
	expr_eval_jet(e, 0, 0, out);
	*v = out[0];
	return 1;
}

/* The rarer instructions of expr_eval, on its stack; *pc is left at the last one used. Apart, so
   that the fast path stays small. Returns the new stack pointer. */
static int __attribute__((noinline)) eval_other(ff *st, int sp, const expr_insn_t **pc)
{
	const expr_insn_t *c = *pc;
	switch (c->op) {
	case OP_LIST: {
		const expr_insn_t *i = c + 1 + (expr_member < c->fn ? expr_member : c->fn - 1);
		st[sp++] = i->op == OP_ITEM ? i->val : param_ff[i->fn];
		*pc = c + c->fn;
		break;
	}
	case OP_CALL: {
		int d = c->fn >> 4;
		const expr_t *f = expr_refs[c->fn & 15];
		if (!f)
			st[sp - 1] = FF_NAN;
		else if (!d)
			st[sp - 1] = expr_eval(f, st[sp - 1]);
		else {
			ff in[EXPR_ORDERS] = {st[sp - 1], FF_ONE}, out[EXPR_ORDERS];
			fj_eval(f, in, d, out);
			st[sp - 1] = d == 2 ? ff_add(out[2], out[2]) : out[1];
		}
		break;
	}
	case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
		ff a = st[sp - 2], b = st[sp - 1];
		int r = 0;
		if (ff_finite(a) && ff_finite(b))
			r = c->op == OP_LT ? ff_lt(a, b) : c->op == OP_GT ? ff_lt(b, a) :
			    c->op == OP_LE ? !ff_lt(b, a) : !ff_lt(a, b);
		sp--;
		st[sp - 1] = r ? FF_ONE : 0;
		break;
	}
	case OP_AND:
		sp--;
		if (!st[sp])
			st[sp - 1] = 0;
		break;
	case OP_WHERE:
		sp--;
		if (!st[sp])
			st[sp - 1] = FF_NAN;
		break;
	}
	return sp;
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
			case F_TANH:  a = ff_tanh(a); break;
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
		case OP_Y:     st[sp++] = expr_y; break;
		case OP_PARAM: st[sp++] = param_ff[c->fn]; break;
		default:       sp = eval_other(st, sp, &c); break;
		}
	}
	return st[0];
}
