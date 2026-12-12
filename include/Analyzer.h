#ifndef SCHEME_PRO_ANALYZER_H
#define SCHEME_PRO_ANALYZER_H

#include "Datum.h"
#include "Evaluator.h"
#include "Frame.h"

#include <memory>

namespace AST {
    class ASTNodeBase {
    public:
        virtual ~ASTNodeBase() = default;
        virtual Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const = 0;
    };

    class   ASTNode {
    public:
        std::shared_ptr<ASTNodeBase> root;
        ASTNode() = default;
        ASTNode(ASTNodeBase*);
        explicit ASTNode(std::shared_ptr<ASTNodeBase>);
        ASTNodeBase* operator->() const;
        ASTNodeBase& operator*() const;
        [[nodiscard]] ASTNodeBase* get() const;
    };

    // ======================== 
    struct ConstantNode : ASTNodeBase {
        Datum_Utility::Datum value;
        explicit ConstantNode(const Datum_Utility::Datum& v) : value(v) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };

    struct VariableNode : ASTNodeBase {
        int depth;
        int index;
        explicit VariableNode(int d, int i) : depth(d), index(i) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };

    struct QuoteNode : ASTNodeBase {
        Datum_Utility::Datum datum;
        explicit QuoteNode(const Datum_Utility::Datum& d) : datum(d) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };

    struct IfNode : ASTNodeBase {
        ASTNode cond, then_branch, else_branch;
        IfNode(ASTNode c, ASTNode t, ASTNode e) : cond(std::move(c)), then_branch(std::move(t)), else_branch(std::move(e)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const override;
    };

    struct BeginNode : ASTNodeBase {
        std::vector<ASTNode> exprs;
        explicit BeginNode(std::vector<ASTNode> e) : exprs(std::move(e)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const override;
    };

    struct LambdaNode : ASTNodeBase {
        bool has_rest = false;
        std::vector<std::string> params;
        std::string rest_param;
        ASTNode body;
        LambdaNode(std::vector<std::string> p, std::string r, ASTNode b) : params(std::move(p)), rest_param(std::move(r)), body(std::move(b)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };

    struct DefineNode : ASTNodeBase {
        std::string name;
        ASTNode value;
        DefineNode(std::string n, ASTNode v) : name(std::move(n)), value(std::move(v)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const override;
    };

    struct SetNode : ASTNodeBase {
        int depth;
        int index;
        ASTNode value;
        SetNode(int d, int i , ASTNode v) : depth(d), index(i), value(std::move(v)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const override;
    };

    struct CallNode : ASTNodeBase {
        ASTNode op;
        std::vector<ASTNode> args;
        CallNode(ASTNode o, std::vector<ASTNode> a) : op(std::move(o)), args(std::move(a)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool tail_position) const override;
    };

    struct AndNode : ASTNodeBase {
        std::vector<ASTNode> exprs;
        explicit AndNode(std::vector<ASTNode> e) : exprs(std::move(e)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };

    struct OrNode : ASTNodeBase {
        std::vector<ASTNode> exprs;
        explicit OrNode(std::vector<ASTNode> e) : exprs(std::move(e)) {}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override;
    };
}

namespace Analyzer {
    AST::ASTNode analyze(const Datum_Utility::Datum&, Frame::CompileEnv&);
}

#endif
