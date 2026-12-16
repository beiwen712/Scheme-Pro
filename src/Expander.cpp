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
        for(auto it = elems.rbegin(); it != elems.rend(); ++it) {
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
        if(a.getType() != b.getType()) return false;
        switch(a.getType()) {
            case Datum_Type::D_Integer:
                return std::dynamic_pointer_cast<IntegerDatum>(a.base)->value ==
                       std::dynamic_pointer_cast<IntegerDatum>(b.base)->value;
            case Datum_Type::D_Boolean:
                return std::dynamic_pointer_cast<BooleanDatum>(a.base)->value ==
                       std::dynamic_pointer_cast<BooleanDatum>(b.base)->value;
            case Datum_Type::D_Symbol:
                return std::dynamic_pointer_cast<SymbolDatum>(a.base)->value ==
                       std::dynamic_pointer_cast<SymbolDatum>(b.base)->value;
            case Datum_Type::D_Character:
                return std::dynamic_pointer_cast<CharacterDatum>(a.base)->value ==
                       std::dynamic_pointer_cast<CharacterDatum>(b.base)->value;
            case Datum_Type::D_String:
                return std::dynamic_pointer_cast<StringDatum>(a.base)->value ==
                       std::dynamic_pointer_cast<StringDatum>(b.base)->value;
            case Datum_Type::D_NIL: return true;
            case Datum_Type::D_Pair: {
                auto pa = std::dynamic_pointer_cast<PairDatum>(a.base);
                auto pb = std::dynamic_pointer_cast<PairDatum>(b.base);
                return same_datum(pa->value.first, pb->value.first) &&
                       same_datum(pa->value.second, pb->value.second);
            }
            default: return a.base == b.base;
        }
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
        std::optional<Datum> expand_top_level(const Datum& d) {
            if(d.getType() == Datum_Type::D_Pair) {
                auto p = std::dynamic_pointer_cast<PairDatum>(d.base);
                if(is_sym_named(p->value.first, "define-syntax")) {
                    if(!definition_section_open)
                        throw SchemeException::Expander_Error("define-syntax after first expression");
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
            if(se[1].getType() != Datum_Type::D_Pair && se[1].getType() != Datum_Type::D_NIL) {
                throw SchemeException::Expander_Error("define-rules: literals must be a list");
            }
                
            auto [lit_e, lit_t] = unlist(se[1]);
            if(lit_t.getType() != Datum_Type::D_NIL)
                throw SchemeException::Expander_Error("define-rules: literals must be proper list");
            Macro m;
            m.literals.insert(macro_name);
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
                    make_list({make_sym("if"), tmp_sym, tmp_sym, rest})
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
        // 模式匹配
        struct Binding {
            bool is_ell = false;
            Datum val = Datum(NilAccessor::nil_datum());
            std::vector<Binding> elems;
            // Binding(Datum val_) : val(val_) {}
        };
        using Bindings = std::unordered_map<std::string, Binding>;
        void collect_pattern_vars(const Datum& pat, const Macro& m, std::unordered_set<std::string>& out) {
            if(is_sym(pat)) {
                const std::string& s = sym_name(pat);
                if(s != "_" && s != "..." && !m.literals.count(s) && !is_keyword(s))
                    out.insert(s);
                return;
            }
            if(pat.getType() == Datum_Type::D_Pair) {
                auto [pe, pt] = unlist(pat);
                for(auto& e : pe) collect_pattern_vars(e, m, out);
                if(pt.getType() != Datum_Type::D_NIL) collect_pattern_vars(pt, m, out);
            }
        }
        bool match_pattern(const Datum& pat, const Datum& input, const Macro& m, Bindings& bindings) {
            if(is_sym(pat)) {
                const std::string& ps = sym_name(pat);
                if(ps == "_") return true;
                if(ps == "...") return false;
                if(m.literals.count(ps)) return is_sym_named(input, ps);
                if(is_keyword(ps)) return is_sym_named(input, ps);
                auto it = bindings.find(ps);
                if(it != bindings.end()) {
                    if(it->second.is_ell) return false;
                    return same_datum(it->second.val, input);
                }
                Binding b; b.val = input;
                bindings.insert_or_assign(ps, std::move(b));
                return true;
            }
            if(pat.getType() == Datum_Type::D_NIL) 
                return input.getType() == Datum_Type::D_NIL;
            
            if(pat.getType() == Datum_Type::D_Pair) {
                if(input.getType() != Datum_Type::D_Pair) return false;
                auto [pe, pt] = unlist(pat);
                int ell_pos = -1;
                for(size_t i = 0; i < pe.size(); ++i) {
                    if(is_sym_named(pe[i], "...")) { ell_pos = static_cast<int>(i) - 1; break; }
                }
                if(ell_pos < 0) {
                    auto [ie, it_tail] = unlist(input);
                    if(pt.getType() == Datum_Type::D_NIL) {
                        if(it_tail.getType() != Datum_Type::D_NIL) return false;
                        if(pe.size() != ie.size()) return false;
                    } else {
                        // pat 有尾巴，拆成 prefix + tail 来匹配
                        if(ie.size() < pe.size()) return false;
                        size_t prefix = pe.size();

                        Datum input_rest = make_nil();

                        std::vector<Datum> rest_elems;
                        for(size_t i = prefix; i < ie.size(); ++i) {
                            rest_elems.push_back(ie[i]);
                        }
                        input_rest = make_list(rest_elems);
                        input_rest = append_tail(input_rest, it_tail);
                        //匹配 pt
                        if(!match_pattern(pt, input_rest, m, bindings)) return false;
                        for(size_t i = 0; i < prefix; ++i)
                            if(!match_pattern(pe[i], ie[i], m, bindings)) return false;
                        return true;
                    }
                    for(size_t i = 0; i < pe.size(); ++i)
                        if(!match_pattern(pe[i], ie[i], m, bindings)) return false;
                    return true;
                } else {
                    // 有ellipsis
                    if(pt.getType() != Datum_Type::D_NIL)
                        return false; //不支持 ellipsis + dotted tail
                    auto [ie, it_tail] = unlist(input);
                    if(it_tail.getType() != Datum_Type::D_NIL) 
                        return false;
                    size_t prefix_len = static_cast<size_t>(ell_pos);
                    size_t suffix_len = pe.size() - (static_cast<size_t>(ell_pos) + 2);
                    if(ie.size() < prefix_len + suffix_len) return false;

                    for(size_t i = 0; i < prefix_len; ++i)
                        if(!match_pattern(pe[i], ie[i], m, bindings)) return false;
                    for(size_t i = 0; i < suffix_len; ++i)
                        if(!match_pattern(pe[ell_pos + 2 + i], ie[ie.size() - suffix_len + i], m, bindings)) return false;
                    size_t n_repeat = ie.size() - prefix_len - suffix_len;
                    std::unordered_set<std::string> ell_vars;
                    collect_pattern_vars(pe[ell_pos], m, ell_vars);
                    // std::unordered_map<std::string, std::vector<Datum>> collected;
                    // for(auto& v : ell_vars) collected[v] = {};
                    for(size_t k = 0; k < n_repeat; ++k) {
                        Bindings local;
                        if(!match_pattern(pe[ell_pos], ie[prefix_len + k], m, local))
                            return false;
                        for(auto& [v, b] : local) {
                            Binding& dst = bindings[v];
                            if(!dst.is_ell) { dst.is_ell = true; dst.elems.clear(); }
                            dst.elems.push_back(b);
                        }
                    }
                    if(n_repeat == 0) {
                        for(auto& v : ell_vars) {
                            if(bindings.find(v) == bindings.end()) {
                                Binding b; b.val = make_nil(); b.is_ell = true;
                                bindings.insert_or_assign(v, std::move(b));
                            }
                        }
                    }
                    return true;
                }
            }
            return same_datum(pat, input);
        }
        // 模板实例化
        Datum instantiate(const Datum& templ, const Macro& m, const Bindings& bindings, std::unordered_map<std::string, std::string>& intro_map) {
            if(is_sym(templ)) {
                const std::string& s = sym_name(templ);
                auto it = bindings.find(s);
                if(it != bindings.end()) {
                    if(it->second.is_ell)
                        throw SchemeException::Expander_Error("epllipsis var used at wrong depth: " + s);
                    return it->second.val;
                }
                if(is_keyword(s) || m.literals.count(s)) return templ;

                auto im = intro_map.find(s);
                if(im == intro_map.end()) {
                    std::string fresh = gensym(s);
                    intro_map[s] = fresh;
                    aliases[fresh] = s;
                    im = intro_map.find(s);
                }
                return make_sym(im->second);
            }

            if(templ.getType() == Datum_Type::D_Pair) {
                auto [te, tt] = unlist(templ);
                int ell_pos = -1;
                for(size_t i = 0; i < te.size(); ++i) {
                    if(is_sym_named(te[i], "...")) { ell_pos = static_cast<int>(i) - 1; break; }
                }
                if(ell_pos < 0) {
                    std::vector<Datum> out;
                    for(auto& e : te) out.push_back(instantiate(e, m, bindings, intro_map));
                    Datum tail_val = (tt.getType() == Datum_Type::D_NIL) ? make_nil() : instantiate(tt, m, bindings, intro_map);
                    Datum r = make_list(out);
                    return append_tail(r, tail_val);
                }

                size_t prefix_len = static_cast<int>(ell_pos);
                size_t suffix_len = te.size() - (static_cast<int>(ell_pos) + 2);
                std::unordered_set<std::string> ell_vars;
                collect_pattern_vars(te[ell_pos], m, ell_vars);
                
                size_t n_repeat = 0;
                bool first = true;
                for(auto& v : ell_vars) {
                    auto it = bindings.find(v);
                    if(it == bindings.end()) continue;
                    if(!it->second.is_ell)
                        throw SchemeException::Expander_Error("ellipsis depth mismatch: " + v);
                    
                    if(first) { n_repeat = it->second.elems.size(); first = false; }
                    else n_repeat = std::min(n_repeat, it->second.elems.size());
                }

                std::vector<Datum> out;
                for(size_t i = 0; i < prefix_len; ++i) 
                    out.push_back(instantiate(te[i], m, bindings, intro_map));
                for(size_t k = 0; k < n_repeat; ++k) {
                    Bindings local = bindings;
                    for(auto& v : ell_vars) {
                        auto it = bindings.find(v);
                        if(it == bindings.end()) continue;
                        local.insert_or_assign(v, it->second.elems[k]);
                    }
                    out.push_back(instantiate(te[ell_pos], m, local, intro_map));
                }
                for(size_t i = 0; i < suffix_len; ++i) 
                    out.push_back(instantiate(te[ell_pos + 2 + i], m, bindings, intro_map));
                Datum tail_val = (tt.getType() == Datum_Type::D_NIL) ? make_nil() : instantiate(tt, m, bindings, intro_map);
                Datum r = make_list(out);
                return append_tail(r, tail_val);
            }
            return templ;
        }
        Datum apply_macro(const Macro& m, const Datum& input) {
            for(const auto& rule : m.rules) {
                Bindings bindings;
                if(match_pattern(rule.pattern, input, m, bindings)) {
                    std::unordered_map<std::string, std::string> intro_map;
                    return instantiate(rule.templ, m, bindings, intro_map);
                }
            }
            throw SchemeException::Expander_Error("syntax-rules: no matching pattern");
        }
    };
    

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    Expander::~Expander() = default;
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& d)
    {
        return impl_->expand_top_level(d);
        // TODO Expander: use impl_ to expand one datum or record a macro definition.
        // throw SchemeException::Expander_Error("Expander implementation is incomplete");
    }

    void Expander::register_aliases(Frame::CompileEnv& env) const
    {
        for(auto& [intro, orig] : impl_->aliases) 
            env.add_alias(intro, orig);
        // TODO Expander: register definition-site aliases from impl_ in the compile environment.
        // throw SchemeException::Expander_Error("Expander alias registration is incomplete");
    }
}
