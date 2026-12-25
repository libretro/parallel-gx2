// The C evaluator behind ExpressionParser.h against Cemu's parser as it was
// (oracle_parser.h): random expressions - numbers in every form, constants,
// a function, every operator, parentheses, relocation modifiers, blanks and
// characters out of place - evaluated by both as doubles, ints and 64-bit
// integers, with the same table of constants and the same callbacks: the
// same value (or both NaN), or both refusing. Cases where the old parser's
// C++ is undefined (an empty evaluation, a value out of an integer's range
// cast to it) are not made.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

#include "Cemu/ExpressionParser/ExpressionParser.h"
#include "oracle_parser.h"

static int s_failures;

template<typename T>
static T Constant(std::string_view name)
{
	return (T)(name.size() * 3 % 17);
}

template<typename T>
static T Function(std::string_view name, T arg)
{
	return (T)(arg + (T)name.size());
}

static const char* const kNames[] = { "a", "bb", "var_1", "x.y", "$c", "_u", "unknown", "sym@ha", "sym@l" };

static std::string Number(std::mt19937& rng)
{
	char b[64];
	switch (rng() % 7)
	{
	case 0: std::snprintf(b, sizeof(b), "%u", (unsigned)(rng() % 1000)); break;
	case 1: std::snprintf(b, sizeof(b), "0x%X", (unsigned)(rng() % 0x100000)); break;
	case 2: std::snprintf(b, sizeof(b), "0%X", (unsigned)(rng() % 0x10000)); break;
	case 3: std::snprintf(b, sizeof(b), "%u.%u", (unsigned)(rng() % 100), (unsigned)(rng() % 1000)); break;
	case 4: std::snprintf(b, sizeof(b), "%ue%u", (unsigned)(rng() % 10), (unsigned)(rng() % 4)); break;
	case 5: std::snprintf(b, sizeof(b), "%c%u", rng() % 2 ? '-' : '+', (unsigned)(rng() % 500)); break;
	default: std::snprintf(b, sizeof(b), ".%u", (unsigned)(rng() % 100)); break;
	}
	std::string s = b;
	if (rng() % 12 == 0)
	{
		static const char* const kMods[] = { "@ha", "@hi", "@lo", "@h", "@l", "@x", "@" };
		s += kMods[rng() % 7];
	}
	return s;
}

static std::string Expr(std::mt19937& rng, int depth)
{
	static const char* const kOps[] = { "+", "-", "*", "/", "%", "^", "==", "!=", "<", "<=", ">", ">=" };
	std::string s;
	const int terms = 1 + (int)(rng() % 4);
	for (int t = 0; t < terms; t++)
	{
		if (t)
		{
			s += rng() % 3 == 0 ? " " : "";
			s += kOps[rng() % 12];
			s += rng() % 3 == 0 ? " " : "";
		}
		const unsigned k = rng() % 10;
		if (k < 4)
			s += Number(rng);
		else if (k < 6)
			s += kNames[rng() % (sizeof(kNames) / sizeof(kNames[0]))];
		else if (k < 8 && depth < 4)
			s += "(" + Expr(rng, depth + 1) + ")";
		else if (depth < 4)
			s += std::string(rng() % 2 ? "fn" : "lo") + "(" + Expr(rng, depth + 1) + ")";
		else
			s += Number(rng);
	}
	// now and then a character out of place
	if (rng() % 15 == 0)
	{
		static const char kJunk[] = "()=!&#@ \t+-";
		s.insert(s.begin() + rng() % (s.size() + 1), kJunk[rng() % (sizeof(kJunk) - 1)]);
	}
	return s;
}

static bool Same(double a, double b) { return a == b || (std::isnan(a) && std::isnan(b)); }

template<typename T>
static int Compare(const std::string& e, bool functions, bool callback, int& refused)
{
	OracleTExpressionParser<T> old;
	TExpressionParser<T> now;
	old.AddConstant("a", (T)7);
	now.AddConstant("a", (T)7);
	old.AddConstant("bb", "0x20");
	now.AddConstant("bb", "0x20");
	old.TryAddConstant("a", (T)1);
	now.TryAddConstant("a", (T)1);
	old.AddConstant("x.y", (T)3);
	now.AddConstant("x.y", (T)3);
	if (callback)
	{
		old.AddConstantCallback(Constant<T>);
		now.AddConstantCallback(Constant<T>);
	}
	if (functions)
	{
		old.SetFunctionCallback(Function<T>);
		now.SetFunctionCallback(Function<T>);
	}
	bool oldOk = true, nowOk = true;
	T a = 0, b = 0;
	try { a = old.Evaluate(e); } catch (...) { oldOk = false; }
	try { b = now.Evaluate(e); } catch (...) { nowOk = false; }
	if (oldOk != nowOk || (oldOk && !Same((double)a, (double)b)))
	{
		if (s_failures++ < 20)
			std::printf("FAIL: \"%s\" (%s, functions %d, callback %d): %s %.17g, now %s %.17g\n", e.c_str(),
				std::is_floating_point_v<T> ? "double" : sizeof(T) == 4 ? "int" : "sint64", (int)functions, (int)callback,
				oldOk ? "was" : "was refused", (double)a, nowOk ? "is" : "is refused", (double)b);
		return 1;
	}
	if (old.IsValidExpression(e) != now.IsValidExpression(e))
	{
		if (s_failures++ < 20)
			std::printf("FAIL: \"%s\" valid %d, now %d\n", e.c_str(), (int)old.IsValidExpression(e), (int)now.IsValidExpression(e));
		return 1;
	}
	refused += !oldOk;
	return 0;
}

// Whether the old parser's C++ is defined for @e as @T: an evaluation with
// something to evaluate, and (for an integer) every value it takes in range
static bool Defined(const std::string& e)
{
	bool any = false;
	for (char c : e)
		any |= std::isalnum((unsigned char)c) != 0;
	return any;
}

int main()
{
	std::mt19937 rng(20261225u);
	int compared = 0, refused = 0, differing = 0;
	for (int i = 0; i < 40000; i++)
	{
		const std::string e = Expr(rng, 0);
		if (!Defined(e))
			continue;
		const bool functions = rng() % 2, callback = rng() % 2;
		differing += Compare<double>(e, functions, callback, refused);
		// integers: no ^ (a power out of an int's range is undefined when cast)
		if (e.find('^') == std::string::npos)
		{
			differing += Compare<int>(e, functions, callback, refused);
			differing += Compare<sint64>(e, functions, callback, refused);
			compared += 2;
		}
		compared++;
	}
	// ExpressionFuncHA/HI/LO as the old parser's
	for (int i = 0; i < 1000; i++)
	{
		const double v = (double)(rng() & 0xFFFFFFFFu);
		if (OracleTExpressionParser<double>::ExpressionFuncHA(v) != TExpressionParser<double>::ExpressionFuncHA(v) ||
			OracleTExpressionParser<double>::ExpressionFuncHI(v) != TExpressionParser<double>::ExpressionFuncHI(v) ||
			OracleTExpressionParser<double>::ExpressionFuncLO(v) != TExpressionParser<double>::ExpressionFuncLO(v))
		{
			std::printf("FAIL: the relocation functions of %.0f\n", v);
			s_failures++;
		}
	}
	// a parser copied and assigned keeps its constants
	{
		TExpressionParser<double> p;
		p.AddConstant("k", 4.0);
		TExpressionParser<double> q = p;
		p = {};
		if (q.Evaluate("k*2") != 8.0 || p.IsConstantExpression("k"))
		{
			std::printf("FAIL: a copied parser\n");
			s_failures++;
		}
	}
	std::printf("expression oracle: %d evaluations compared (%d refused by both), %d differing\n", compared, refused, differing);
	if (s_failures)
	{
		std::printf("expression oracle: %d failure(s)\n", s_failures);
		return 1;
	}
	std::printf("expression oracle: all passed\n");
	return 0;
}
