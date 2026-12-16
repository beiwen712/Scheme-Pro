#include "Evaluator.h"
#include "Analyzer.h"
#include "Exception.h"

#include <ostream>
#include <stdexcept>
#include <utility>
#include <numeric>

using namespace Datum_Utility;

namespace {
    [[noreturn]] void evaluation_not_implemented()
    {
        throw std::logic_error("TODO Evaluation: evaluator is not implemented");
    }
    
    const int64_t kIntMin = -2147483648LL;
    const int64_t kIntMax = 2147483647LL;
    Datum make_rational(int64_t num, int64_t den) {
        if(den == 0) throw SchemeException::Evaluator_Error("Division by zero");
        if(den < 0) { num = -num, den = -den; }
        int64_t g = std::gcd(std::abs(num), den);
        num /= g; den /= g;
        if(num < kIntMin || num > kIntMax)
            throw SchemeException::Evaluator_Error("Integer overflow: numerator out of range");
        if(den < 0 || den > kIntMax)
            throw SchemeException::Evaluator_Error("Integer overflow: denominator out of range");
        if(den == 1) return Datum(std::make_shared<IntegerDatum>(static_cast<int>(num)));
        return Datum(std::make_shared<RationalNumberDatum>(std::make_pair(static_cast<int>(num), static_cast<int>(den))));
    }
    std::pair<int64_t, int64_t> get_ratio(const Datum& d) {
        if(d.getType() == Datum_Type::D_Integer) 
            return {std::dynamic_pointer_cast<IntegerDatum>(d.base)->value, 1};
        if(d.getType() == Datum_Type::D_Rational) {
            auto p = std::dynamic_pointer_cast<RationalNumberDatum>(d.base)->value;
            return{p.first, p.second}; 
        }
        throw SchemeException::Evaluator_Error("Not a number");
    }
    bool is_equal(const Datum& a, const Datum& b) {
        if(a.getType() != b.getType()) {
            if((a.getType() == Datum_Type::D_Integer && b.getType() == Datum_Type::D_Rational) ||
               (b.getType() == Datum_Type::D_Integer && a.getType() == Datum_Type::D_Rational)) {
                auto [n1, d1] = get_ratio(a);
                auto [n2, d2] = get_ratio(b);
                return n1 * d2 == n2 * d1;
            }
            return false;
        }
        switch(a.getType()) {
            case Datum_Type::D_Integer: 
                return std::dynamic_pointer_cast<IntegerDatum>(a.base)->value == std::dynamic_pointer_cast<IntegerDatum>(b.base)->value;
            case Datum_Type::D_Rational: {
                auto [n1, d1] = std::dynamic_pointer_cast<RationalNumberDatum>(a.base)->value;
                auto [n2, d2] = std::dynamic_pointer_cast<RationalNumberDatum>(b.base)->value;
                return n1 * d2 == n2 * d1;
            }
            case Datum_Type::D_Boolean:
                return std::dynamic_pointer_cast<BooleanDatum>(a.base)->value == std::dynamic_pointer_cast<BooleanDatum>(b.base)->value;
            case Datum_Type::D_Symbol:
                return std::dynamic_pointer_cast<SymbolDatum>(a.base)->value == std::dynamic_pointer_cast<SymbolDatum>(b.base)->value;
            case Datum_Type::D_String:
                return std::dynamic_pointer_cast<StringDatum>(a.base)->value == std::dynamic_pointer_cast<StringDatum>(b.base)->value;
            case Datum_Type::D_Character:
                return std::dynamic_pointer_cast<CharacterDatum>(a.base)->value == std::dynamic_pointer_cast<CharacterDatum>(b.base)->value;
            case Datum_Type::D_Pair: {
                auto p1 = std::dynamic_pointer_cast<PairDatum>(a.base);
                auto p2 = std::dynamic_pointer_cast<PairDatum>(b.base);
                return is_equal(p1->value.first, p2->value.first) && is_equal(p1->value.second, p2->value.second);
            }
            case Datum_Type::D_NIL: return true;
            default: return a.base == b.base;
        }
    }
    bool is_eq(const Datum& a, const Datum &b) {
        if(a.getType() == b.getType()) {
            switch(a.getType()) {
                case Datum_Type::D_Integer:
                    return std::dynamic_pointer_cast<IntegerDatum>(a.base)->value ==
                           std::dynamic_pointer_cast<IntegerDatum>(b.base)->value;
                case Datum_Type::D_Rational:
                    return std::dynamic_pointer_cast<RationalNumberDatum>(a.base)->value ==
                           std::dynamic_pointer_cast<RationalNumberDatum>(b.base)->value;
                case Datum_Type::D_Boolean:
                    return std::dynamic_pointer_cast<BooleanDatum>(a.base)->value ==
                           std::dynamic_pointer_cast<BooleanDatum>(b.base)->value;
                case Datum_Type::D_Symbol:
                    return std::dynamic_pointer_cast<SymbolDatum>(a.base)->value ==
                           std::dynamic_pointer_cast<SymbolDatum>(b.base)->value;
                default:
                    break;
            }
        }
        return a.base == b.base;
    }
}

namespace Evaluator {
    EvalResult::EvalResult(Datum value) : result(std::move(value)) {}
    EvalResult::EvalResult(TailCall call) : result(std::move(call)) {}
    EvalResult EvalResult::tail_call(Datum procedure, std::vector<Datum> arguments,
                                     std::shared_ptr<Env> environment)
    {
        return TailCall{std::move(procedure), std::move(arguments), std::move(environment)};
    }

    ProcedureDatum::ProcedureDatum(Datum_Type type) : DatumBase(type) {}
    void ProcedureDatum::write(std::ostream& output) const { output << "#<procedure>"; }

    PrimitiveProcedure::PrimitiveProcedure(
        std::string name, std::function<Datum(const std::vector<Datum>&)> function)
        : ProcedureDatum(Datum_Type::D_Primitive), name(std::move(name)),
          function(std::move(function)) {}
    EvalResult PrimitiveProcedure::apply(const std::vector<Datum>& args, Env&) const
    {
        // TODO Evaluation: validate arguments and invoke the primitive.
        return EvalResult(function(args));
    }

    ClosureProcedure::ClosureProcedure(std::vector<std::string> parameters,
                                       std::optional<std::string> rest_parameter,
                                       std::vector<ASTNode> body,
                                       std::shared_ptr<Env> captured_environment)
        : ProcedureDatum(Datum_Type::D_Closure), parameters(std::move(parameters)),
          rest_parameter(std::move(rest_parameter)), body(std::move(body)),
          captured_environment(std::move(captured_environment)) {}
    EvalResult ClosureProcedure::apply(const std::vector<Datum>& args, Env&) const
    {
        // TODO Evaluation: bind arguments in the captured lexical environment.
        auto new_env = std::make_shared<Env>(captured_environment);

        if(args.size() < parameters.size() || (!rest_parameter && args.size() > parameters.size())) {
            throw SchemeException::Evaluator_Error("Arity mismatch");
        }
        for(size_t i = 0; i < parameters.size(); ++i) {
            new_env->add(args[i]);
        }
        if(rest_parameter) {
            Datum rest_list = Datum(NilAccessor::nil_datum());
            for(size_t i = args.size(); i > parameters.size(); --i) {
                rest_list = Datum(std::make_shared<PairDatum>(std::make_pair(args[i - 1], rest_list)));
            }
            new_env->add(rest_list);
        }
        if(body.empty()) throw SchemeException::Evaluator_Error("Empty body");
        EvalResult res = body[0]->eval(*new_env, 0 == body.size() - 1);
        for(size_t i = 1; i < body.size(); ++i) {
            res = body[i]->eval(*new_env, i == body.size() - 1);
        }
        return res;
    }

    Datum evaluate(const ASTNodeBase& ast, Env& env, bool tail_position)
    {
        // TODO Evaluation: evaluate an AST, including tail calls if implemented.
        EvalResult res = ast.eval(env, tail_position);
        while(std::holds_alternative<TailCall>(res.result)) {
            
            auto tc = std::get<TailCall>(res.result);
            auto proc = std::dynamic_pointer_cast<ProcedureDatum>(tc.procedure.base);
            if(!proc) throw SchemeException::Evaluator_Error("TailCall target is not a procedure");
            res = proc->apply(tc.arguments, *tc.environment);
        }
        return std::get<Datum>(res.result);
    }

    Datum apply(const Datum& proc_datum, const std::vector<Datum>& args, Env& env)
    {
        // TODO Evaluation: validate and invoke a procedure.
        auto proc = std::dynamic_pointer_cast<ProcedureDatum>(proc_datum.base);
        if(!proc) throw SchemeException::Evaluator_Error("Attempt to call non-procedure");
        EvalResult res = proc->apply(args, env);
        while(std::holds_alternative<TailCall>(res.result)) {
            auto tc = std::get<TailCall>(res.result);
            auto next_proc = std::dynamic_pointer_cast<ProcedureDatum>(tc.procedure.base);
            res = next_proc->apply(tc.arguments, *tc.environment);
        }
        return std::get<Datum>(res.result);
    }

    std::shared_ptr<Env> make_global_environment(CompileEnv& compile_env)
    {
        // TODO Evaluation: install primitive names and values in matching slots.
        auto global_env = std::make_shared<Env>();
        auto add_prim = [&](const std::string& name, std::function<Datum(const std::vector<Datum>&)> func) {
            compile_env.add(name);
            global_env->add(Datum(std::make_shared<PrimitiveProcedure>(name, func)));
        };

        add_prim("+", [](const std::vector<Datum>& args) {
            int64_t n = 0, d = 1;
            for(auto& a : args) {
                auto [an, ad] = get_ratio(a);
                n = n * ad + an * d;
                d = d * ad;
            }
            return make_rational(n, d);
        });

        add_prim("-", [](const std::vector<Datum>& args) {
            if(args.empty()) 
                throw SchemeException::Evaluator_Error("-: arity mismatch");
            auto [n, d] = get_ratio(args[0]);
            if(args.size() == 1) return make_rational(-n, d);
            for(size_t i = 1; i < args.size(); ++i) {
                auto [an, ad] = get_ratio(args[i]);
                n = n * ad - an * d;
                d = d * ad;
            }
            return make_rational(n, d);
        });
        
        add_prim("*", [](const std::vector<Datum>& args) {
            int64_t n = 1, d = 1;
            for(auto& a : args) {
                auto [an, ad] = get_ratio(a);
                n = n * an;
                d = d * ad;
            }
            return make_rational(n, d);
        });

        add_prim("/", [](const std::vector<Datum>& args) {
            if(args.empty()) 
                throw SchemeException::Evaluator_Error("/: arity mismatch");
            auto [n, d] = get_ratio(args[0]);
            if(args.size() == 1) return make_rational(d, n);
            for(size_t i = 1; i < args.size(); ++i) {
                auto [an, ad] = get_ratio(args[i]);
                n = n * ad;
                d = d * an;
            }
            return make_rational(n, d);
        });

        auto num_cmp = [](const std::vector<Datum>& args, auto cmp) {
            if(args.size() < 2) 
                throw SchemeException::Evaluator_Error("comparison: expects at least 2 arguments");
            for(size_t i = 0; i < args.size() - 1; ++i) {
                auto [n1, d1] = get_ratio(args[i]);
                auto [n2, d2] = get_ratio(args[i + 1]);
                if(!cmp(n1 * d2, n2 * d1)) return Datum(std::make_shared<BooleanDatum>(false));
            }
            return Datum(std::make_shared<BooleanDatum>(true));
        };
        add_prim("=", [num_cmp](const std::vector<Datum>& args) { return num_cmp(args, [](auto a, auto b) {return a == b;}); });
        add_prim("<", [num_cmp](const std::vector<Datum>& args) { return num_cmp(args, [](auto a, auto b) {return a < b;}); });
        add_prim(">", [num_cmp](const std::vector<Datum>& args) { return num_cmp(args, [](auto a, auto b) {return a > b;}); });
        add_prim("<=", [num_cmp](const std::vector<Datum>& args) { return num_cmp(args, [](auto a, auto b) {return a <= b;}); });
        add_prim(">=", [num_cmp](const std::vector<Datum>& args) { return num_cmp(args, [](auto a, auto b) {return a >= b;}); });
        
        add_prim("cons", [](const std::vector<Datum>& args) {
            if(args.size() != 2)
                throw SchemeException::Evaluator_Error("cons: expects exactly 2 arguments");
            return Datum(std::make_shared<PairDatum>(std::make_pair(args[0], args[1])));
        });
        add_prim("car", [](const std::vector<Datum>& args) {
            if(args.size() != 1)
                throw SchemeException::Evaluator_Error("car: artiy mismatch");
            if(args[0].getType() != Datum_Type::D_Pair) 
                throw SchemeException::Evaluator_Error("car: not a pair");
            return std::dynamic_pointer_cast<PairDatum>(args[0].base)->value.first;
        });
        add_prim("cdr", [](const std::vector<Datum>& args) {
            if(args.size() != 1)
                throw SchemeException::Evaluator_Error("cdr: arity mismatch");
            if(args[0].getType() != Datum_Type::D_Pair) 
                throw SchemeException::Evaluator_Error("cdr: not a pair");
            return std::dynamic_pointer_cast<PairDatum>(args[0].base)->value.second;
        });
        add_prim("list", [](const std::vector<Datum>& args) {
            Datum res = Datum(NilAccessor::nil_datum());
            for(size_t i = args.size(); i > 0; --i) {
                res = Datum(std::make_shared<PairDatum>(std::make_pair(args[i - 1], res)));
            }
            return res;
        });

        add_prim("pair?", [](const std::vector<Datum>& args) {
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_Pair));
        } );
        add_prim("null?", [](const std::vector<Datum>& args) {
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_NIL));
        } );
        add_prim("not", [](const std::vector<Datum>& args) {
            bool is_false = (args[0].getType() == Datum_Type::D_Boolean &&
                            !std::dynamic_pointer_cast<BooleanDatum>(args[0].base)->value);
            return Datum(std::make_shared<BooleanDatum>(is_false));
        } );
        add_prim("boolean?", [](const std::vector<Datum>& args) {
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_Boolean));
        } );
        add_prim("number?", [](const std::vector<Datum>& args) {
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_Integer || args[0].getType() == Datum_Type::D_Rational));
        } );
        add_prim("symbol?", [](const std::vector<Datum>& args) {
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_Symbol));
        } );
        add_prim("list?", [](const std::vector<Datum>& args) {
            if(args.size() != 1) throw SchemeException::Evaluator_Error("list?: arity mismatch");
            Datum curr = args[0];
            while(curr.getType() == Datum_Type::D_Pair) curr = std::dynamic_pointer_cast<PairDatum>(curr.base)->value.second;
            return Datum(std::make_shared<BooleanDatum>(curr.getType() == Datum_Type::D_NIL));    
        } );
        add_prim("eq?", [](const std::vector<Datum>& args) {
            if(args.size() != 2) throw SchemeException::Evaluator_Error("eq?: arity mismatch");
            return Datum(std::make_shared<BooleanDatum>(is_eq(args[0], args[1])));    
        } );
        add_prim("equal?", [](const std::vector<Datum>& args) {
            if(args.size() != 2) throw SchemeException::Evaluator_Error("equal?: arity mismatch");
            return Datum(std::make_shared<BooleanDatum>(is_equal(args[0], args[1])));    
        } );
        add_prim("write", [](const std::vector<Datum>& args) {
            if(args.size() != 1) 
                throw SchemeException::Evaluator_Error("write expects exactly 1 arity");
            args[0].base->write(std::cout);
            return Datum(std::make_shared<VoidDatum>());    
        } );
        add_prim("newline", [](const std::vector<Datum>& args) {
            if(args.size() != 0)
                throw SchemeException::Evaluator_Error("newline expects no arity");
            std::cout << "\n";
            return Datum(std::make_shared<VoidDatum>());    
        } );
        return global_env;
    }
    
}
