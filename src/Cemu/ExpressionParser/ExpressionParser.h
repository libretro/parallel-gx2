#pragma once
#include "Common/precompiled.h"

#include <new>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

#include "Cemu/ExpressionParser/expr_eval.h"

// Cemu's expression parser over the C evaluator (expr_eval.c): doubles, or
// 32- or 64-bit integers by TType. An expression that does not evaluate
// throws std::runtime_error with what was wrong.
template<class TType = double>
class TExpressionParser
{
	static_assert(std::is_arithmetic_v<TType> && std::is_signed_v<TType>);
	static constexpr expr_mode kMode = std::is_floating_point_v<TType> ? EXPR_F64 : sizeof(TType) <= 4 ? EXPR_I32 : EXPR_I64;

public:
	using ConstantCallback_t = TType(*)(std::string_view var_name);
	using FunctionCallback_t = TType(*)(std::string_view var_name, TType parameter);

	TExpressionParser() { expr_init(&m_p, kMode); }
	TExpressionParser(const TExpressionParser& o) : m_constant_callback(o.m_constant_callback), m_function_callback(o.m_function_callback)
	{
		expr_init(&m_p, kMode);
		if (!expr_copy(&m_p, &o.m_p))
			throw std::bad_alloc();
	}
	TExpressionParser(TExpressionParser&& o) noexcept : m_p(o.m_p), m_constant_callback(o.m_constant_callback), m_function_callback(o.m_function_callback)
	{
		expr_init(&o.m_p, kMode);
	}
	TExpressionParser& operator=(TExpressionParser o) noexcept
	{
		std::swap(m_p, o.m_p);
		m_constant_callback = o.m_constant_callback;
		m_function_callback = o.m_function_callback;
		return *this;
	}
	~TExpressionParser() { expr_free(&m_p); }

	static TType ExpressionFuncHA(TType input) { return FromAddr(expr_ha(ToAddr(input))); }
	static TType ExpressionFuncHI(TType input) { return FromAddr(expr_hi(ToAddr(input))); }
	static TType ExpressionFuncLO(TType input) { return FromAddr(expr_lo(ToAddr(input))); }

	template<typename T>
	T Evaluate(std::string_view expression) const
	{
		static_assert(std::is_arithmetic_v<T>, "type T must be an arithmetic type");
		return (T)Evaluate(expression);
	}

	[[nodiscard]] TType Evaluate(std::string_view expression) const
	{
		expr_parser p = m_p; // the table shared, the callbacks this one's
		expr_num out;
		char err[512];
		p.constant_fn = m_constant_callback ? ConstantTrampoline : nullptr;
		p.function_fn = m_function_callback ? FunctionTrampoline : nullptr;
		p.user = const_cast<TExpressionParser*>(this);
		if (!expr_eval(&p, expression.data(), expression.size(), &out, err, sizeof(err)))
			throw std::runtime_error(err);
		return ToT(out);
	}

	[[nodiscard]] bool IsValidExpression(std::string_view expression) const
	{
		return expr_valid(kMode, expression.data(), expression.size());
	}

	[[nodiscard]] bool IsConstantExpression(std::string_view expression) const
	{
		try
		{
			static_cast<void>(this->Evaluate(expression));
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	void AddConstant(std::string_view name, TType value)
	{
		if (!expr_set_constant(&m_p, name.data(), name.size(), FromT(value), true))
			throw std::bad_alloc();
	}

	// only adds constant if not added yet
	void TryAddConstant(std::string_view name, TType value)
	{
		if (!expr_set_constant(&m_p, name.data(), name.size(), FromT(value), false))
			throw std::bad_alloc();
	}

	void AddConstant(std::string_view name, std::string_view value)
	{
		double d;
		char err[256];
		if (!expr_number(value.data(), value.size(), &d, nullptr, err, sizeof(err)))
			throw std::runtime_error(err);
		AddConstant(name, (TType)d);
	}

	void AddConstantCallback(ConstantCallback_t callback)
	{
		m_constant_callback = callback;
	}

	void SetFunctionCallback(FunctionCallback_t callback)
	{
		m_function_callback = callback;
	}

private:
	expr_parser m_p;
	ConstantCallback_t m_constant_callback = nullptr;
	FunctionCallback_t m_function_callback = nullptr;

	static expr_num FromT(TType v)
	{
		expr_num n;
		if constexpr (kMode == EXPR_F64)
			n.f = (double)v;
		else
			n.i = (int64_t)v;
		return n;
	}

	static TType ToT(expr_num n)
	{
		if constexpr (kMode == EXPR_F64)
			return (TType)n.f;
		else
			return (TType)n.i;
	}

	static uint32 ToAddr(TType v)
	{
		if constexpr (kMode == EXPR_F64)
			return (uint32)(uint64)(sint64)v;
		else
			return (uint32)v;
	}

	static TType FromAddr(uint32 a)
	{
		return (TType)a;
	}

	static expr_num ConstantTrampoline(void* user, const char* name, size_t len, bool* error)
	{
		const TExpressionParser* self = (const TExpressionParser*)user;
		try
		{
			return FromT(self->m_constant_callback(std::string_view(name, len)));
		}
		catch (...)
		{
			*error = true;
			return FromT((TType)0);
		}
	}

	static expr_num FunctionTrampoline(void* user, const char* name, size_t len, expr_num arg, bool* error)
	{
		const TExpressionParser* self = (const TExpressionParser*)user;
		try
		{
			return FromT(self->m_function_callback(std::string_view(name, len), ToT(arg)));
		}
		catch (...)
		{
			*error = true;
			return FromT((TType)0);
		}
	}
};

class ExpressionParser : public TExpressionParser<double> {};
