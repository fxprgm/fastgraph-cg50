// Evaluation with derivatives, for one number type: included by expr.c once with doubles and once
// with fast floats. A value is a truncated Taylor series, c[k] = f^(k) / k!, for k = 0..ord.
//
// Macros: T the type, J(name) the functions' names, LIT(double), INT(int), ADD SUB MUL DIV NEG,
// ISZERO, LESS, FINITE, and VAL_x for the functions' values.

static int J(flat)(const T *u, int ord)
{
	for (int k = 1; k <= ord; k++)
		if (!ISZERO(u[k]))
			return 0;
	return 1;
}

static void J(constant)(T *u, int ord, T v)
{
	u[0] = v;
	for (int k = 1; k <= ord; k++)
		u[k] = LIT(0);
}

static void J(mul)(T *a, const T *b, int ord)
{
	for (int k = ord; k >= 0; k--) {
		T s = MUL(a[k], b[0]);
		for (int i = 0; i < k; i++)
			if (!ISZERO(b[k - i]))
				s = ADD(s, MUL(a[i], b[k - i]));
		a[k] = s;
	}
}

static void J(div)(T *a, const T *b, int ord)
{
	for (int k = 0; k <= ord; k++) {
		T s = a[k];
		for (int i = 1; i <= k; i++)
			if (!ISZERO(b[i]))
				s = SUB(s, MUL(b[i], a[k - i]));
		a[k] = DIV(s, b[0]);
	}
}

/* (1/k) sum over i = 1..k of i a[i] w[k-i]: coefficient k of the integral of a' w */
static T J(integral)(const T *a, const T *w, int k)
{
	T s = LIT(0);
	for (int i = 1; i <= k; i++)
		if (!ISZERO(a[i]))
			s = ADD(s, MUL(MUL(INT(i), a[i]), w[k - i]));
	return DIV(s, INT(k));
}

/* The integral of a'/w, with value v at 0 */
static void J(integral_div)(T *a, const T *w, int ord, T v)
{
	T d[EXPR_ORDERS];
	for (int k = 0; k < ord; k++)
		d[k] = MUL(INT(k + 1), a[k + 1]);
	J(div)(d, w, ord - 1);
	a[0] = v;
	for (int k = 1; k <= ord; k++)
		a[k] = DIV(d[k - 1], INT(k));
}

static void J(sqrt)(T *a, int ord)
{
	T s[EXPR_ORDERS];
	s[0] = VAL_SQRT(a[0]);
	for (int k = 1; k <= ord; k++) {
		T r = a[k];
		for (int i = 1; i < k; i++)
			r = SUB(r, MUL(s[i], s[k - i]));
		s[k] = DIV(r, ADD(s[0], s[0]));
	}
	memcpy(a, s, (ord + 1) * sizeof(T));
}

static void J(exp)(T *a, int ord, T v)
{
	T e[EXPR_ORDERS];
	e[0] = v;
	for (int k = 1; k <= ord; k++)
		e[k] = J(integral)(a, e, k);
	memcpy(a, e, (ord + 1) * sizeof(T));
}

static void J(pow)(T *a, const T *b, int ord)
{
	T v = VAL_POW(a[0], b[0]);
	if (J(flat)(b, ord)) {
		if (J(flat)(a, ord)) {
			J(constant)(a, ord, v);
			return;
		}
		T n = b[0], r[EXPR_ORDERS];
		r[0] = v;
		if (!ISZERO(a[0])) {
			for (int k = 1; k <= ord; k++) {
				T s = LIT(0);
				for (int i = 1; i <= k; i++)
					if (!ISZERO(a[i]))
						s = ADD(s, MUL(MUL(SUB(MUL(n, INT(i)), INT(k - i)), a[i]), r[k - i]));
				r[k] = DIV(s, MUL(INT(k), a[0]));
			}
		}
		else if (LESS(n, INT(EXPR_ORDERS)) && ISZERO(SUB(VAL_FLOOR(n), n)) && !LESS(n, LIT(0))) {
			/* a small integer power, at 0 */
			J(constant)(r, ord, LIT(1));
			for (T i = LIT(0); LESS(i, n); i = ADD(i, LIT(1)))
				J(mul)(r, a, ord);
		}
		else
			for (int k = 1; k <= ord; k++)
				r[k] = LESS(INT(k), n) ? LIT(0) : LIT(INFINITY);
		memcpy(a, r, (ord + 1) * sizeof(T));
		return;
	}
	/* a^b = exp(b ln a) */
	T l[EXPR_ORDERS];
	memcpy(l, a, (ord + 1) * sizeof(T));
	if (J(flat)(a, ord))
		J(constant)(l, ord, VAL_LN(a[0]));
	else
		J(integral_div)(l, a, ord, VAL_LN(a[0]));
	J(mul)(l, b, ord);
	J(exp)(l, ord, v);
	memcpy(a, l, (ord + 1) * sizeof(T));
}

static void J(fn)(T *u, int fn, int ord)
{
	T a = u[0], w[EXPR_ORDERS], s[EXPR_ORDERS];
	int flat = J(flat)(u, ord);
	switch (fn) {
	case F_SIN:
	case F_COS:
		if (flat) {
			J(constant)(u, ord, fn == F_SIN ? VAL_SIN(a) : VAL_COS(a));
			break;
		}
		s[0] = VAL_SIN(a);
		w[0] = VAL_COS(a);
		for (int k = 1; k <= ord; k++) {
			s[k] = J(integral)(u, w, k);
			w[k] = NEG(J(integral)(u, s, k));
		}
		memcpy(u, fn == F_SIN ? s : w, (ord + 1) * sizeof(T));
		break;
	case F_TAN:
	case F_TANH:
		/* t' = (1 + t^2) u', or 1 - t^2 */
		s[0] = fn == F_TAN ? VAL_TAN(a) : VAL_TANH(a);
		for (int k = 1; k <= ord; k++) {
			T q = LIT(0);
			for (int i = 0; i < k; i++)
				q = ADD(q, MUL(s[i], s[k - 1 - i]));
			if (fn == F_TANH)
				q = NEG(q);
			w[k - 1] = k == 1 ? ADD(LIT(1), q) : q;
			s[k] = J(integral)(u, w, k);
		}
		memcpy(u, s, (ord + 1) * sizeof(T));
		break;
	case F_ASIN:
	case F_ACOS:
	case F_ATAN: {
		T v = fn == F_ASIN ? VAL_ASIN(a) : fn == F_ACOS ? VAL_ACOS(a) : VAL_ATAN(a);
		if (flat) {
			J(constant)(u, ord, v);
			break;
		}
		memcpy(w, u, (ord + 1) * sizeof(T));
		J(mul)(w, u, ord);
		if (fn != F_ATAN)
			for (int k = 0; k <= ord; k++)
				w[k] = NEG(w[k]);
		w[0] = ADD(w[0], LIT(1));
		if (fn != F_ATAN)
			J(sqrt)(w, ord);
		J(integral_div)(u, w, ord, v);
		if (fn == F_ACOS)
			for (int k = 1; k <= ord; k++)
				u[k] = NEG(u[k]);
		break;
	}
	case F_SINH:
	case F_COSH: {
		T p = VAL_EXP(a), m = DIV(LIT(1), p), h = LIT(0.5);
		s[0] = VAL_SINH(a, p, m);
		w[0] = MUL(ADD(p, m), h);
		for (int k = 1; k <= ord; k++) {
			s[k] = J(integral)(u, w, k);
			w[k] = J(integral)(u, s, k);
		}
		memcpy(u, fn == F_SINH ? s : w, (ord + 1) * sizeof(T));
		break;
	}
	case F_SQRT:
		if (flat)
			J(constant)(u, ord, VAL_SQRT(a));
		else
			J(sqrt)(u, ord);
		break;
	case F_ABS:
		if (LESS(a, LIT(0)))
			for (int k = 0; k <= ord; k++)
				u[k] = NEG(u[k]);
		else if (ISZERO(a) && !flat)
			for (int k = 1; k <= ord; k++)
				u[k] = LIT(NAN);
		break;
	case F_LN:
	case F_LOG:
		if (flat)
			J(constant)(u, ord, VAL_LN(a));
		else {
			memcpy(w, u, (ord + 1) * sizeof(T));
			J(integral_div)(u, w, ord, VAL_LN(a));
		}
		if (fn == F_LOG)
			for (int k = 0; k <= ord; k++)
				u[k] = MUL(u[k], LIT(0.43429448190325182765));
		break;
	case F_EXP:
		J(exp)(u, ord, VAL_EXP(a));
		break;
	case F_FLOOR:
		J(constant)(u, ord, VAL_FLOOR(a));
		break;
	case F_CEIL:
		J(constant)(u, ord, NEG(VAL_FLOOR(NEG(a))));
		break;
	}
}

static void J(eval)(const expr_t *e, const T *x, int ord, T *out);

/* u := the d-th derivative of equation r, at u */
static void J(call)(T *u, int r, int d, int ord)
{
	const expr_t *f = expr_refs[r];
	T t[EXPR_ORDERS];
	if (!f || ord + d >= EXPR_ORDERS) {
		J(constant)(u, ord, LIT(NAN));
		return;
	}
	if (!d) {
		J(eval)(f, u, ord, t);
		memcpy(u, t, (ord + 1) * sizeof(T));
		return;
	}
	T in[EXPR_ORDERS];
	J(constant)(in, ord + d, u[0]);
	in[1] = LIT(1);
	J(eval)(f, in, ord + d, t);
	/* t = the series of the d-th derivative around u[0] */
	for (int k = 0; k <= ord; k++) {
		int m = 1;
		for (int i = 1; i <= d; i++)
			m *= k + i;
		t[k] = MUL(t[k + d], INT(m));
	}
	/* its composition with u, by Horner's rule */
	T v[EXPR_ORDERS], s[EXPR_ORDERS];
	memcpy(v, u, (ord + 1) * sizeof(T));
	v[0] = LIT(0);
	J(constant)(s, ord, t[ord]);
	for (int k = ord - 1; k >= 0; k--) {
		J(mul)(s, v, ord);
		s[0] = ADD(s[0], t[k]);
	}
	memcpy(u, s, (ord + 1) * sizeof(T));
}

static void J(eval)(const expr_t *e, const T *x, int ord, T *out)
{
	T st[EXPR_MAX_STACK][EXPR_ORDERS];
	int sp = 0;
	size_t size = (ord + 1) * sizeof(T);
	for (int i = 0; i < e->n; i++) {
		const expr_insn_t *c = &e->code[i];
		T *b = sp ? st[sp - 1] : 0, *a = sp > 1 ? st[sp - 2] : 0;
		switch (c->op) {
		case OP_CONST:
			J(constant)(st[sp++], ord, CONSTANT(e, i));
			break;
		case OP_X:
			memcpy(st[sp++], x, size);
			break;
		case OP_Y:
			J(constant)(st[sp++], ord, Y_VALUE);
			break;
		case OP_PARAM:
			J(constant)(st[sp++], ord, PARAM(c->fn));
			break;
		case OP_LIST: {
			int k = i + 1 + (expr_member < c->fn ? expr_member : c->fn - 1);
			J(constant)(st[sp++], ord, e->code[k].op == OP_ITEM ? CONSTANT(e, k) : PARAM(e->code[k].fn));
			i += c->fn;
			break;
		}
		case OP_CALL:
			J(call)(b, c->fn & 15, c->fn >> 4, ord);
			break;
		case OP_ADD:
			for (int k = 0; k <= ord; k++)
				a[k] = ADD(a[k], b[k]);
			sp--;
			break;
		case OP_SUB:
			for (int k = 0; k <= ord; k++)
				a[k] = SUB(a[k], b[k]);
			sp--;
			break;
		case OP_MUL:
			J(mul)(a, b, ord);
			sp--;
			break;
		case OP_DIV:
			J(div)(a, b, ord);
			sp--;
			break;
		case OP_POW:
			J(pow)(a, b, ord);
			sp--;
			break;
		case OP_NEG:
			for (int k = 0; k <= ord; k++)
				b[k] = NEG(b[k]);
			break;
		case OP_SQR: {
			T q[EXPR_ORDERS];
			memcpy(q, b, size);
			J(mul)(b, q, ord);
			break;
		}
		case OP_FN:
			J(fn)(b, c->fn, ord);
			break;
		case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
			int r = 0;
			if (FINITE(a[0]) && FINITE(b[0]))
				r = c->op == OP_LT ? LESS(a[0], b[0]) : c->op == OP_GT ? LESS(b[0], a[0]) :
				    c->op == OP_LE ? !LESS(b[0], a[0]) : !LESS(a[0], b[0]);
			J(constant)(a, ord, r ? LIT(1) : LIT(0));
			sp--;
			break;
		}
		case OP_AND:
			if (ISZERO(b[0]))
				a[0] = LIT(0);
			sp--;
			break;
		case OP_WHERE:
			if (ISZERO(b[0]))
				J(constant)(a, ord, LIT(NAN));
			sp--;
			break;
		}
	}
	if (sp)
		memcpy(out, st[0], size);
	else
		J(constant)(out, ord, LIT(NAN));
}

#undef T
#undef J
#undef LIT
#undef INT
#undef ADD
#undef SUB
#undef MUL
#undef DIV
#undef NEG
#undef ISZERO
#undef LESS
#undef FINITE
#undef CONSTANT
#undef PARAM
#undef Y_VALUE
#undef VAL_SIN
#undef VAL_COS
#undef VAL_TAN
#undef VAL_ASIN
#undef VAL_ACOS
#undef VAL_ATAN
#undef VAL_SINH
#undef VAL_TANH
#undef VAL_SQRT
#undef VAL_LN
#undef VAL_EXP
#undef VAL_FLOOR
#undef VAL_POW
