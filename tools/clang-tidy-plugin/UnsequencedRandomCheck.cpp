#include "UnsequencedRandomCheck.h"

#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/DiagnosticIDs.h>
#include <clang/Basic/OperatorKinds.h>
#include <llvm/ADT/SmallVector.h>
#include <string>
#include <unordered_set>

using namespace clang::ast_matchers;

namespace clang::tidy::cata
{

static bool IsRandomFunction( const FunctionDecl *Function )
{
    static const std::unordered_set<std::string> random_functions = {
        "Random::bits", "Random::binomial", "Random::chi_squared", "Random::discrete",
        "Random::exponential", "Random::normal", "Random::poisson", "Random::shuffle",
        "Random::uniform_int", "Random::uniform_real",
        "chi_squared_roll", "dice", "exponential_roll", "normal_roll", "one_in", "one_turn_in",
        "random_direction", "random_entry", "random_entry_opt", "random_entry_ref",
        "random_entry_removed", "random_point", "random_point_on_level", "random_string",
        "rng", "rng_binomial", "rng_bits", "rng_discrete", "rng_exponential", "rng_float",
        "rng_map_coord", "rng_map_point", "rng_normal", "rng_poisson", "rng_shuffle",
        "roll_remainder", "x_in_y"
    };
    return Function && random_functions.count( Function->getQualifiedNameAsString() ) > 0;
}

static const CallExpr *FindRandomCall( const Stmt *Node )
{
    if( !Node || isa<UnaryExprOrTypeTraitExpr>( Node ) || isa<CXXNoexceptExpr>( Node ) ) {
        return nullptr;
    }
    if( const LambdaExpr *Lambda = dyn_cast<LambdaExpr>( Node ) ) {
        for( const Expr *Capture : Lambda->capture_inits() ) {
            if( const CallExpr *Found = FindRandomCall( Capture ) ) {
                return Found;
            }
        }
        return nullptr;
    }
    if( const CallExpr *Call = dyn_cast<CallExpr>( Node ) ) {
        if( IsRandomFunction( Call->getDirectCallee() ) ) {
            return Call;
        }
    }
    for( const Stmt *Child : Node->children() ) {
        if( const CallExpr *Found = FindRandomCall( Child ) ) {
            return Found;
        }
    }
    return nullptr;
}

static bool SequencesOperands( OverloadedOperatorKind Operator )
{
    switch( Operator ) {
        case OO_Equal:
        case OO_PlusEqual:
        case OO_MinusEqual:
        case OO_StarEqual:
        case OO_SlashEqual:
        case OO_PercentEqual:
        case OO_CaretEqual:
        case OO_AmpEqual:
        case OO_PipeEqual:
        case OO_LessLessEqual:
        case OO_GreaterGreaterEqual:
        case OO_LessLess:
        case OO_GreaterGreater:
        case OO_AmpAmp:
        case OO_PipePipe:
        case OO_Comma:
        case OO_ArrowStar:
        case OO_Subscript:
            return true;
        default:
            return false;
    }
}

static llvm::SmallVector<const Expr *, 8> GetUnsequencedOperands( const Expr *Node )
{
    llvm::SmallVector<const Expr *, 8> Operands;
    if( const CXXOperatorCallExpr *Operator = dyn_cast<CXXOperatorCallExpr>( Node ) ) {
        if( SequencesOperands( Operator->getOperator() ) ) {
            return Operands;
        }
        const unsigned First = Operator->getOperator() == OO_Call ? 1 : 0;
        for( unsigned i = First; i < Operator->getNumArgs(); ++i ) {
            Operands.push_back( Operator->getArg( i ) );
        }
    } else if( const CallExpr *Call = dyn_cast<CallExpr>( Node ) ) {
        Operands.append( Call->arg_begin(), Call->arg_end() );
    } else if( const CXXConstructExpr *Construct = dyn_cast<CXXConstructExpr>( Node ) ) {
        if( !Construct->isListInitialization() ) {
            Operands.append( Construct->arg_begin(), Construct->arg_end() );
        }
    } else if( const BinaryOperator *Binary = dyn_cast<BinaryOperator>( Node ) ) {
        if( Binary->isAdditiveOp() || Binary->isMultiplicativeOp() || Binary->isComparisonOp() ||
            Binary->isBitwiseOp() ) {
            Operands.push_back( Binary->getLHS() );
            Operands.push_back( Binary->getRHS() );
        }
    }
    return Operands;
}

void UnsequencedRandomCheck::registerMatchers( MatchFinder *Finder )
{
    Finder->addMatcher(
        expr( anyOf( callExpr(), cxxConstructExpr(), binaryOperator() ) ).bind( "expr" ),
        this
    );
}

void UnsequencedRandomCheck::check( const MatchFinder::MatchResult &Result )
{
    const Expr *Node = Result.Nodes.getNodeAs<Expr>( "expr" );
    if( !Node ) {
        return;
    }

    llvm::SmallVector<const CallExpr *, 8> RandomCalls;
    for( const Expr *Operand : GetUnsequencedOperands( Node ) ) {
        if( const CallExpr *Found = FindRandomCall( Operand ) ) {
            RandomCalls.push_back( Found );
        }
    }
    if( RandomCalls.size() < 2 ) {
        return;
    }

    diag( Node->getBeginLoc(),
          "Random calls in operands that are evaluated in an unspecified order.  "
          "Draw each value into a local variable first." );
    for( const CallExpr *Call : RandomCalls ) {
        diag( Call->getBeginLoc(), "Call to random function %0", DiagnosticIDs::Note )
                << Call->getDirectCallee();
    }
}

} // namespace clang::tidy::cata
