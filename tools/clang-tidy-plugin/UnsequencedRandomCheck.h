#ifndef CATA_TOOLS_CLANG_TIDY_PLUGIN_UNSEQUENCEDRANDOMCHECK_H
#define CATA_TOOLS_CLANG_TIDY_PLUGIN_UNSEQUENCEDRANDOMCHECK_H

#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <llvm/ADT/StringRef.h>

#include <clang-tidy/ClangTidy.h>
#include <clang-tidy/ClangTidyCheck.h>

namespace clang
{

namespace tidy
{
class ClangTidyContext;

namespace cata
{

class UnsequencedRandomCheck : public ClangTidyCheck
{
    public:
        UnsequencedRandomCheck( StringRef Name, ClangTidyContext *Context )
            : ClangTidyCheck( Name, Context ) {}
        /** Matches calls, constructions and binary operators. */
        void registerMatchers( ast_matchers::MatchFinder *Finder ) override;
        /** Reports an expression that makes random calls in two operands of unspecified order. */
        void check( const ast_matchers::MatchFinder::MatchResult &Result ) override;
};

} // namespace cata
} // namespace tidy
} // namespace clang

#endif // CATA_TOOLS_CLANG_TIDY_PLUGIN_UNSEQUENCEDRANDOMCHECK_H
