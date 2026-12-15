#include "Analyzer.h"
#include "Exception.h"
#include "Datum.h"

#include <utility>
#include <unordered_set>

namespace AST {
    ASTNode::ASTNode(ASTNodeBase* value) : root(value) {}
    ASTNode::ASTNode(std::shared_ptr<ASTNodeBase> value) : root(std::move(value)) {}
    ASTNodeBase* ASTNode::operator->() const { return root.get(); }
    ASTNodeBase& ASTNode::operator*() const { return *root; }
    ASTNodeBase* ASTNode::get() const { return root.get(); }
}

namespace Analyzer {
    using namespace Datum_Utility;
    // list to vector
    std::vector<Datum> list_to_vector(Datum list) {
        std::vector<Datum> res;
        while(list.getType() == Datum_Type::D_Pair) {
            auto pair = std::dynamic_pointer_cast<PairDatum>(list.base);
            res.push_back(pair->value.first);
            list = pair->value.second;
        }
        if(list.getType() != Datum_Type::D_NIL) {
            throw SchemeException::Analyzer_Error("proper list required");
        }
        return res;
        //Scheme 的列表是 pair 嵌套
    }
    void parse_params(Datum param_list, std::vector<std::string>& params, std::string& rest) {
        while(param_list.getType() == Datum_Type::D_Pair) {
            auto p = std::dynamic_pointer_cast<PairDatum>(param_list.base);
            if(p->value.first.getType() != Datum_Type::D_Symbol)
                throw SchemeException::Analyzer_Error("Parameter must be symbol");
            params.push_back(std::dynamic_pointer_cast<SymbolDatum>(p->value.first.base)->value);
            param_list = p->value.second;
        }
        if(param_list.getType() == Datum_Type::D_Symbol) {
            rest = std::dynamic_pointer_cast<SymbolDatum>(param_list.base)->value;
        } else if(param_list.getType() != Datum_Type::D_NIL) {
            throw SchemeException::Analyzer_Error("Invalid parameter list");
        }
    }
    // 你自己写const 还修改
    AST::ASTNode analyze_lambda_body(
        Datum param_datum,
        const std::vector<Datum>& body_dats,
        Frame::CompileEnv& env
    ) {
        std::vector<std::string> param_names;
        std::string rest_name = "";
        std::unordered_set<std::string> seen;
        while(param_datum.getType() == Datum_Type::D_Pair) {
            auto p = std::dynamic_pointer_cast<PairDatum>(param_datum.base);
            if(p->value.first.getType() != Datum_Type::D_Symbol)
                throw SchemeException::Analyzer_Error("Parameter must be a symbol");
            param_names.push_back(std::dynamic_pointer_cast<SymbolDatum>(p->value.first.base)->value);
            param_datum = p->value.second;
        }
        if(param_datum.getType() == Datum_Type::D_Symbol) {
            rest_name = std::dynamic_pointer_cast<SymbolDatum>(param_datum.base)->value;
        } else if(param_datum.getType() != Datum_Type::D_NIL) {
            throw SchemeException::Analyzer_Error("Invalid parameter list");
        }

        for(const auto& name : param_names) {
            if(seen.count(name)) 
                throw SchemeException::Analyzer_Error("Duplicate parameter: " + name);
            seen.insert(name);
        }
        if(!rest_name.empty()) {
            if(seen.count(rest_name))
                throw SchemeException::Analyzer_Error("Duplicate parameter: " + rest_name);
        }
        std::vector<std::string> all_params = param_names;
        if(!rest_name.empty()) all_params.push_back(rest_name);
        Frame::CompileEnv child_env(&env, all_params);
        std::vector<AST::ASTNode> body_exprs;
        for(const auto& b : body_dats) {
            body_exprs.push_back(analyze(b, child_env));
        }
        AST::ASTNode body_node = (body_exprs.size() == 1) ? body_exprs[0] :
            AST::ASTNode(std::make_shared<AST::BeginNode>(body_exprs));
        return AST::ASTNode(std::make_shared<AST::LambdaNode>(param_names, rest_name, body_node));
    }

    AST::ASTNode analyze(const Datum_Utility::Datum& expr, Frame::CompileEnv& env)
    {
        // TODO Analyzer: design the AST and analyze the core language.
        Datum_Type type = expr.getType();
        //1. 常量
        if(type == Datum_Type::D_Integer || type == Datum_Type::D_Rational ||
           type == Datum_Type::D_Boolean || type == Datum_Type::D_Character ||
           type == Datum_Type::D_String) {
            return AST::ASTNode(std::make_shared<AST::ConstantNode>(expr)); 
        }
        //2. 变量
        if(type == Datum_Type::D_Symbol) {
            auto sym = std::dynamic_pointer_cast<SymbolDatum>(expr.base);
            std::pair<int, int> loc = env.resolve(sym->value);
            if(loc.first == -1) { //确实是返回 -1
                throw SchemeException::Analyzer_Error("Unbound variable: " + sym->value);
            }
            return AST::ASTNode(std::make_shared<AST::VariableNode>(loc.first, loc.second));
        }
        //3. 复合表达式 Pair
        if(type == Datum_Type::D_Pair) {
            auto pair = std::dynamic_pointer_cast<PairDatum>(expr.base);
            Datum head = pair->value.first;
            auto args = list_to_vector(pair->value.second);
            if(head.getType() == Datum_Type::D_Symbol) {
                std::string kw = std::dynamic_pointer_cast<SymbolDatum>(head.base)->value;

                if(kw == "define") {
                    if(args.size() < 2) throw SchemeException::Analyzer_Error("define expects name and value");
                    // (define (f x) body) -> (define f (lambda (x) body))
                    //define 只能写在顶层 ？
                    if(!env.is_global()) {
                        throw SchemeException::Analyzer_Error("define is only allowed at the top level");
                    }
                    std::string name;
                    AST::ASTNode val_node;
                    if(args[0].getType() == Datum_Type::D_Pair) {
                        auto sig = std::dynamic_pointer_cast<PairDatum>(args[0].base);
                        if(sig->value.first.getType() != Datum_Type::D_Symbol) 
                            throw SchemeException::Analyzer_Error("Invalid define syntax");
                        name = std::dynamic_pointer_cast<SymbolDatum>(sig->value.first.base)->value;
                    } else if(args[0].getType() == Datum_Type::D_Symbol) {
                        name = std::dynamic_pointer_cast<SymbolDatum>(args[0].base)->value;
                    } else {
                        throw SchemeException::Analyzer_Error("define target must be a symbol");
                    }
                    if(env.resolve(name) != std::make_pair(-1, -1))
                        throw SchemeException::Analyzer_Error("the name is duplicated");

                    env.add(name);

                    try{
                        if(args[0].getType() == Datum_Type::D_Pair) {
                            auto sig = std::dynamic_pointer_cast<PairDatum>(args[0].base);
                            Datum param_datum = sig->value.second;
                            std::vector<Datum> body(args.begin() + 1, args.end());
                            val_node = analyze_lambda_body(param_datum, body, env);
                        } else if(args[0].getType() == Datum_Type::D_Symbol) {
                            if(args.size() > 2) {
                                throw SchemeException::Analyzer_Error("define expects name and value");
                            }
                            val_node = analyze(args[1], env);    
                        } 
                        return AST::ASTNode(std::make_shared<AST::DefineNode>(name, val_node));
                    } catch(...) {
                        //这里应该回滚环境
                        env.remove_last();
                        throw;
                    }
                }
                // lambda
                if(kw == "lambda") {
                    if(args.size() < 2) throw SchemeException::Analyzer_Error("lambda expects params and body");
                    if(args[0].getType() != Datum_Type::D_Pair && args[0].getType() != Datum_Type::D_NIL && args[0].getType() != Datum_Type::D_Symbol) 
                        throw SchemeException::Analyzer_Error("lambda params must be a list");
                    Datum param_datum = args[0];
                    std::vector<Datum> body(args.begin() + 1, args.end());
                    
                    return analyze_lambda_body(param_datum, body, env);
                }
                // quote
                if(kw == "quote") {
                    if(args.size() != 1) throw SchemeException::Analyzer_Error("quote expects exactly 1 argument");
                    return AST::ASTNode(std::make_shared<AST::QuoteNode>(args[0]));
                }

                // if
                if(kw == "if") {
                    if(args.size() != 2 && args.size() != 3) 
                        throw SchemeException::Analyzer_Error("if expects 2 or 3 arguments");
                    AST::ASTNode cond = analyze(args[0], env);
                    AST::ASTNode then_b = analyze(args[1], env);
                    AST::ASTNode else_b(nullptr);
                    if(args.size() == 3) else_b = analyze(args[2], env);
                    return AST::ASTNode(std::make_shared<AST::IfNode>(cond, then_b, else_b));
                }
                // begin
                if(kw == "begin") {
                    if(args.size() == 0) 
                        throw SchemeException::Analyzer_Error("begin expects at least 1 expression");
                    std::vector<AST::ASTNode> exprs; 
                    for(const auto& e : args) 
                        exprs.push_back(analyze(e, env));
                    return AST::ASTNode(std::make_shared<AST::BeginNode>(exprs));
                }
                
                // Set!
                if(kw == "set!") {
                    if(args.size() != 2) 
                        throw SchemeException::Analyzer_Error("set! expects exactly 2 arguments");
                    if(args[0].getType() != Datum_Type::D_Symbol)
                        throw SchemeException::Analyzer_Error("set! target must be a symbol");
                    std::string name = std::dynamic_pointer_cast<SymbolDatum>(args[0].base)->value;
                    std::pair<int, int> loc = env.resolve(name);
                    if(loc.first == -1) {
                        throw SchemeException::Analyzer_Error("Unbound variable: " + name);
                    }
                    AST::ASTNode val = analyze(args[1], env);
                    return AST::ASTNode(std::make_shared<AST::SetNode>(loc.first, loc.second, val));
                }
                if(kw == "and") {
                    std::vector<AST::ASTNode> exprs;
                    for(const auto& a : args) exprs.push_back(analyze(a, env));
                    return AST::ASTNode(std::make_shared<AST::AndNode>(exprs));
                }
                if(kw == "or") {
                    std::vector<AST::ASTNode> exprs;
                    for(const auto& a : args) exprs.push_back(analyze(a, env));
                    return AST::ASTNode(std::make_shared<AST::OrNode>(exprs));
                }
            }
            // ======== 普通函数调用 ========

            AST::ASTNode op = analyze(head, env);
            std::vector<AST::ASTNode> operands;
            for(const auto& a : args)
                operands.push_back(analyze(a, env));
            return AST::ASTNode(std::make_shared<AST::CallNode>(op, operands));
        }
        throw SchemeException::Analyzer_Error("Unknown expression type");
    }
    
    
}
namespace AST {
    using namespace Datum_Utility;
    Evaluator::EvalResult ConstantNode::eval(Frame::Env& env, bool tail_position) const {
        return Evaluator::EvalResult(value);
    }
    Evaluator::EvalResult VariableNode::eval(Frame::Env& env, bool tail_position) const {
        return Evaluator::EvalResult(env.get(depth, index));
    }
    Evaluator::EvalResult QuoteNode::eval(Frame::Env& env, bool tail_position) const {
        return Evaluator::EvalResult(datum);
    }
    Evaluator::EvalResult IfNode::eval(Frame::Env& env, bool tail_position) const {
        auto cond_res = cond->eval(env, false);
        Datum cond_val = std::get<Datum>(cond_res.result);
        bool is_true = !(cond_val.getType() == Datum_Type::D_Boolean &&
                       !std::dynamic_pointer_cast<BooleanDatum>(cond_val.base)->value);
        if(is_true) {
            return then_branch->eval(env, tail_position);
        } else if(else_branch.get() != nullptr) {
            return else_branch->eval(env, tail_position);
        } else {
            return Evaluator::EvalResult(Datum(std::make_shared<VoidDatum>()));
        }
    }
    Evaluator::EvalResult BeginNode::eval(Frame::Env& env, bool tail_position) const {
        if(exprs.empty()) return Datum(std::make_shared<VoidDatum>());
        for(size_t i = 0; i < exprs.size() - 1; ++i) {
            exprs[i]->eval(env, false); 
        }
        return exprs.back()->eval(env, tail_position);
    }
    Evaluator::EvalResult LambdaNode::eval(Frame::Env& env, bool tail_position) const {
        std::vector<AST::ASTNode> body_vec = { body };
        auto proc = std::make_shared<Evaluator::ClosureProcedure>(
            params,
            rest_param.empty() ? std::nullopt : std::make_optional(rest_param),
            body_vec,
            env.shared_from_this()
        );
        
        return Evaluator::EvalResult(Datum(proc));
    }
    Evaluator::EvalResult DefineNode::eval(Frame::Env& env, bool tail_position) const {
        auto val_res = value->eval(env, false);
        Datum val = std::get<Datum>(val_res.result);
        env.add(val);
        return Datum(std::make_shared<VoidDatum>());
    }
    Evaluator::EvalResult SetNode::eval(Frame::Env& env, bool tail_position) const {
        auto val_res = value->eval(env, false);
        Datum val = std::get<Datum>(val_res.result);
        env.set(depth, index, val);
        return Datum(std::make_shared<VoidDatum>());
    }
    bool is_truthy(const Datum& d) {
        return !(d.getType() == Datum_Type::D_Boolean &&
                !std::dynamic_pointer_cast<BooleanDatum>(d.base)->value);
    }
    Evaluator::EvalResult AndNode::eval(Frame::Env& env, bool tail_position) const {
        if(exprs.empty()) return Evaluator::EvalResult(Datum(std::make_shared<BooleanDatum>(true)));
        Datum res = std::get<Datum>(exprs[0]->eval(env, false).result);
        if(!is_truthy(res)) return Evaluator::EvalResult(res);
        for(size_t i = 1; i < exprs.size(); ++i) {
            auto r = exprs[i]->eval(env, i == exprs.size() - 1 && tail_position);
            res = std::get<Datum>(r.result);
            if(!is_truthy(res)) return Evaluator::EvalResult(res);
        }
        return Evaluator::EvalResult(res);
    }
    Evaluator::EvalResult OrNode::eval(Frame::Env& env, bool tail_position) const {
        if(exprs.empty()) return Evaluator::EvalResult(Datum(std::make_shared<BooleanDatum>(false)));
        Datum res = std::get<Datum>(exprs[0]->eval(env, false).result);
        if(is_truthy(res)) return Evaluator::EvalResult(res);
        for(size_t i = 1; i < exprs.size(); ++i) {
            auto r = exprs[i]->eval(env, i == exprs.size() - 1 && tail_position);
            res = std::get<Datum>(r.result);
            if(is_truthy(res)) return Evaluator::EvalResult(res);
        }
        return Evaluator::EvalResult(res);
    }
    Evaluator::EvalResult CallNode::eval(Frame::Env& env, bool tail_position) const {
        auto op_res = op->eval(env, false);
        Datum op_val = std::get<Datum>(op_res.result);

        std::vector<Datum> arg_vals;
        for(const auto& arg : args) {
            arg_vals.push_back(std::get<Datum>(arg->eval(env, false).result));
        }
        if(tail_position) {
            return Evaluator::EvalResult::tail_call(op_val, arg_vals, env.shared_from_this());
        }
        return Evaluator::EvalResult(Evaluator::apply(op_val, arg_vals, env));
    }
}
