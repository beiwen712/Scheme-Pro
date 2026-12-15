#include "Expander.h"
#include "Exception.h"

#include <unordered_set>
using namespace Datum_Utility;
namespace {
    Datum make_sym(const std::string& s) {
        return Datum(std::make_shared<SymbolDatum>(s));
    }
    Datum make_pair(const Datum& a, const Datum& b) {
        return Datum(std::make_shared<PairDatum>(std::make_pair(a, b)));
    }
    Datum make_nil() {return Datum(NilAccessor::nil_datum());}
    Datum make_bool(bool b) {
        return Datum(std::make_shared<BooleanDatum>(b));
    }
    Datum make_list(const std::vector<Datum>& elems) {
        Datum r = make_nil();
        for(auto it = elems.begin(); it != elems.end(); ++it) {
            r = make_pair(*it, r);
        }
        return r;
    }
    std::pair<std::vector<Datum>, Datum> unlist(const Datum& d) {
        std::vector<Datum> v;
        Datum cur = d;
        while(cur.getType() == Datum_Type::D_Pair) {
            auto p = std::dynamic_pointer_cast<PairDatum>(cur.base);
            v.push_back(p->value.first);
            cur = p->value.second;
        }
        return {v, cur};
    }
    bool is_sym(const Datum& d) {
        return d.getType() == Datum_Type::D_Symbol;
    }
    bool is_sym_named(const Datum& d, const std::string& name) {
        return is_sym(d) && std::dynamic_pointer_cast<SymbolDatum>(d.base)->value == name;
    }
    const std::string& sym_name(const Datum& d) {
        return std::dynamic_pointer_cast<SymbolDatum>(d.base)->value;
    }
    bool is_keyword(const std::string& s) {
        static const std::unordered_set<std::string> kw = {
            "define", "lambda", "if", "begin", "set!", "quote",
            "let", "letrec", "cond", "and", "or", "else", "=>", 
            "define-syntax", "syntax-rules"
        };
        return kw.count(s) > 0;
    }
    bool same_datum(const Datum& a, const Datum& b) {

    }
    Datum append_tail(Datum list, const Datum& tail) {
        if(tail.getType() == Datum_Type::D_NIL) return list;
        if(list.getType() == Datum_Type::D_NIL) return tail;
        Datum cur = list;
        while(true) {
            auto pp = std::dynamic_pointer_cast<PairDatum>(cur.base);
            if(pp->value.second.getType() == Datum_Type::D_NIL) {
                pp->value.second = tail;
                return list;
            }
            cur = pp->value.second;
        }
    }
}

namespace Expander {
    struct Expander::Impl {
        // TODO Expander: design persistent macro, definition-section and hygiene state.
        struct Rule {Datum pattern; Datum templ;};
        struct Macro {
            std::unordered_set<std::string> literals;
            std::vector<Rule> rules;
        };
        std::unordered_map<std::string, Macro> macros;
        std::unordered_map<std::string, std::string> aliases;
        int gensym_counter = 0;
        bool definition_section_open = true;
        int expansion_depth = 0;
        std::string gensym(const std::string& base) {
            return base + "__g" + std::to_string(++gensym_counter);
        }
        // 顶层展开
        std::optional<Datum> expand_top_leval(const Datum& d) {
            if(d.getType() == Datum_Type::D_Pair) {
                auto p = std::dynamic_pointer_cast<PairDatum>(d.base);
                if(is_sym_named(p->value.first, "define-syntax")) {
                    if(!definition_section_open)
                        throw SchemeException::Expander_Error("define-syntax atfer first expression");
                    handle_define_syntax(d); //?
                    return std::nullopt;
                }
            }
            definition_section_open = false;
            return expand(d);
        }
        //define-syntax
        void handle_define_syntax(const Datum& d) {
            auto [elems, tail] = unlist(d);
            if(tail.getType() != Datum_Type::D_NIL || elems.size() != 3)    
                throw SchemeException::Expander_Error("define-syntax: bad form");
            if(!is_sym(elems[1]))
                throw SchemeException::Expander_Error("define-syntax: name must be symbol");
            std::string macro_name = sym_name(elems[1]);
            auto [se, st] = unlist(elems[2]);
            if(st.getType() != Datum_Type::D_NIL || se.size() < 2 || !is_sym_named(se[0], "syntax-rules"))
                throw SchemeException::Expander_Error("define-syntax: expected syntax-rules");
            if(se[1].getType() != Datum_Type::D_NIL)
                throw SchemeException::Expander_Error("define-rules: literals must be a list");
            Macro m;
            auto [lit_e, lit_t] = unlist(se[1]);
            for(auto& lit : lit_e) {
                if(!is_sym(lit))
                    throw SchemeException::Expander_Error("syntax-rules: literal must be symbol");
                m.literals.insert(sym_name(lit));
            }
            for(size_t i = 2; i < se.size(); ++i) {
                auto [re, rt] = unlist(se[i]);
                if(rt.getType() != Datum_Type::D_NIL || re.size() != 2) 
                    throw SchemeException::Expander_Error("syntax-rules: bad rule");
                m.rules.push_back({re[0], re[1]});
            }
            macros[macro_name] = std::move(m);
        }
        Datum expand(const Datum& d) {
            if(d.getType() != Datum_Type::D_Pair) return d;
            auto p = std::dynamic_pointer_cast<PairDatum>(d.base);
            const Datum& head = p->value.first;
            if(is_sym(head)) {
                const std::string& kw = sym_name(head);
                if(kw == "quote") return d;
                if(kw == "let") return expand_let(d);
                if(kw == "letrec") return expand_letrec(d);
                if(kw == "cond") return expand_cond(d);
                if(kw == "define-syntax") 
                    throw SchemeException::Expander_Error("define-syntax only at top level");
                if(kw == "define" || kw == "lambda" || kw == "set!") {
                    auto [elems, tail] = unlist(d);
                    if(elems.size() < 2) return d;
                    std::vector<Datum> new_elems;
                    new_elems.push_back(elems[0]);
                    new_elems.push_back(elems[1]);
                    for(size_t i = 2; i < elems.size(); ++i) 
                        new_elems.push_back(expand(elems[i]));
                    return make_list(new_elems);
                }
                auto it = macros.find(kw);
                if(it != macros.end()) {
                    if(++expansion_depth > 1000) {
                        --expansion_depth;
                        throw SchemeException::Expander_Error("macro expansion too deep");
                    }
                    try {
                        Datum result = apply_macro(it->second, d);
                        Datum expanded = expand(result);
                        --expansion_depth;
                        return expanded;
                    } catch(...) {
                        --expansion_depth;
                        throw;
                    }
                }
            }
            auto [elems, tail] = unlist(d);
            std::vector<Datum> new_elems;
            for(auto& e : elems) new_elems.push_back(expand(e));
            Datum new_tail = expand(tail);
            Datum r = make_list(new_elems);
            return append_tail(r, new_tail);
        }
        Datum expand_let(const Datum& d) {
            auto [elems, tail] = unlist(d);
            if(tail.getType() != Datum_Type::D_NIL || elems.size() < 2)
                throw SchemeException::Expander_Error("let: bad form");
            auto [bindings, bt] = unlist(elems[1]);
            if(bt.getType() != Datum_Type::D_NIL)
                throw SchemeException::Expander_Error("let: bindings must be a proper list");
            std::vector<Datum> params, inits;
            for(auto& b : bindings) {
                auto [be, btail] = unlist(b);
                if(btail.getType() != Datum_Type::D_NIL || be.size() != 2)
                    throw SchemeException::Expander_Error("let: bad binding");
                if(!is_sym(be[0]))
                    throw SchemeException::Expander_Error("let: binding name must be a symbol");
                params.push_back(be[0]);
                inits.push_back(be[1]);
            }
            std::vector<Datum> lambda_form;
            lambda_form.push_back(make_sym("lambda"));
            lambda_form.push_back(make_list(params));
            for(size_t i = 2; i < elems.size(); ++i)    
                lambda_form.push_back(elems[i]);
            std::vector<Datum> call;
            call.push_back(make_list(lambda_form));
            for(auto& i : inits) call.push_back(i);
            return expand(make_list(call));
        }
        Datum expand_letrec(const Datum& d) {
            auto [elems, tail] = unlist(d);
            if(tail.getType() != Datum_Type::D_NIL || elems.size() < 2)
                throw SchemeException::Expander_Error("letrec: bad form");
            auto [bindings, bt] = unlist(elems[1]);
            if(bt.getType() != Datum_Type::D_NIL)
                throw SchemeException::Expander_Error("letrec: bindings must be a proper list");
            
            std::vector<Datum> names, inits;
            for(auto& b : bindings) {
                auto [be, btail] = unlist(b);
                if(btail.getType() != Datum_Type::D_NIL || be.size() != 2) 
                    throw SchemeException::Expander_Error("letrec: bad binding");
                if(!is_sym(be[0]))  
                    throw SchemeException::Expander_Error("letrec: binding must be symbol");
                names.push_back(be[0]);
                inits.push_back(be[1]);
            }

            std::vector<Datum> let_bindings;
            for(auto& n : names) 
                let_bindings.push_back(make_list({n, make_bool(false)}));
            
            std::vector<Datum> let_body;
            for(size_t i = 0; i < names.size(); ++i) 
                let_body.push_back(make_list({make_sym("set!"), names[i], inits[i]}));
            for(size_t i = 2; i < elems.size(); ++i)
                let_body.push_back(elems[i]);
            
            std::vector<Datum> let_form;
            let_form.push_back(make_sym("let"));
            let_form.push_back(make_list(let_bindings));
            for(auto& b : let_body) let_form.push_back(b);
            return expand(make_list(let_form));
        }
        Datum expand_cond(const Datum& d) {
            auto [elems, tail] = unlist(d);
            if(tail.getType() != Datum_Type::D_NIL)
                throw SchemeException::Expander_Error("cond: must be proper list");
            if(elems.size() == 1)
                return make_list({make_sym("if"), make_bool(false), make_bool(false)});
            const Datum& first = elems[1];
            if(first.getType() != Datum_Type::D_Pair) 
                throw SchemeException::Expander_Error("cond: clause must be a list");
            auto [ce, ct] = unlist(first);
            if(ct.getType() != Datum_Type::D_NIL || ce.empty())
                throw SchemeException::Expander_Error("cond: bad clause");
            // else
            if(is_sym_named(ce[0], "else")) {
                if(elems.size() != 2)
                    throw SchemeException::Expander_Error("cond: else must be a list");
                if(ce.size() < 2)  
                    throw SchemeException::Expander_Error("cond: else needs body");
                std::vector<Datum> res;
                res.push_back(make_sym("begin"));
                for(size_t i = 1; i < ce.size(); ++i)
                    res.push_back(ce[i]);
                return expand(make_list(res));
            }
            std::vector<Datum> rest_form;
            rest_form.push_back(make_sym("cond"));
            for(size_t i = 2; i < elems.size(); ++i)
                rest_form.push_back(elems[i]);
            Datum rest = make_list(rest_form);
            const Datum& test = ce[0];

            if(ce.size() == 1) {
                std::string tmp = gensym("cond_tmp");
                Datum tmp_sym = make_sym(tmp);
                return expand(make_list({
                    make_sym("let"),
                    make_list({make_list({tmp_sym, test})}),
                    make_list({make_sym("if"), tmp_sym, rest})
                }));
            }

            // =>
            if(ce.size() == 3 && is_sym_named(ce[1], "=>")) {
                std::string tmp = gensym("cond_tmp");
                Datum tmp_sym = make_sym(tmp);
                return expand(make_list({
                    make_sym("let"),
                    make_list({make_list({tmp_sym, test})}),
                    make_list({make_sym("if"), tmp_sym,
                               make_list({ce[2], tmp_sym}), rest})
                }));
            } 
            std::vector<Datum> then_branch;
            then_branch.push_back(make_sym("begin"));
            for(size_t i = 1; i < ce.size(); ++i)
                then_branch.push_back(ce[i]);
            return expand(make_list({
                make_sym("if"), test, make_list(then_branch), rest
            }));
        }
        Datum apply_macro(const Macro& m, const Datum& input) {
            
        }
    };
    

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    Expander::~Expander() = default;
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum&)
    {
        // TODO Expander: use impl_ to expand one datum or record a macro definition.
        throw SchemeException::Expander_Error("Expander implementation is incomplete");
    }

    void Expander::register_aliases(Frame::CompileEnv&) const
    {
        // TODO Expander: register definition-site aliases from impl_ in the compile environment.
        throw SchemeException::Expander_Error("Expander alias registration is incomplete");
    }
}
