#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "string_id.h"

namespace
{
struct string_registry {
    std::unordered_map<std::string, int> indices;
    std::vector<const std::string *> strings;
    // the same strings in order, to find the neighbors of a new one
    std::map<std::string_view, int> ordered;
    // Position of each string in byte order, by index. Spread out so that a new string
    // usually fits between its neighbors.
    std::vector<uint64_t> ranks;
    std::vector<std::size_t> hashes;
    int last_added = -1;
};
} // namespace

static string_registry &get_registry()
{
    // Use new so the registry is not destroyed at exit and ids can still be compared then.
    static string_registry *registry = new string_registry();
    return *registry;
}

void string_identity_static::register_interned( const std::string &s, const int index )
{
    string_registry &reg = get_registry();
    const auto it = reg.ordered.emplace( s, index ).first;
    const auto next = std::next( it );
    const bool first = it == reg.ordered.begin();
    const bool last = next == reg.ordered.end();
    const uint64_t low = first ? 0 : reg.ranks[std::prev( it )->second];
    const uint64_t high = last ? std::numeric_limits<uint64_t>::max() : reg.ranks[next->second];

    reg.ranks.push_back( 0 );
    reg.hashes.push_back( std::hash<std::string>()( s ) );
    const uint64_t gap = high - low;
    if( gap < 2 ) {
        // No room left here: spread all the ranks out again, keeping their order.
        const uint64_t spacing = std::numeric_limits<uint64_t>::max() / ( reg.ordered.size() + 1 );
        uint64_t rank = 0;
        for( const auto &elem : reg.ordered ) {
            rank += spacing;
            reg.ranks[elem.second] = rank;
        }
    } else {
        // Strings often arrive in ascending or descending runs; leave room on the far side.
        const uint64_t step = std::min<uint64_t>( gap / 2, uint64_t{ 1 } << 32 );
        if( !first && std::prev( it )->second == reg.last_added ) {
            reg.ranks[index] = low + step;
        } else if( !last && next->second == reg.last_added ) {
            reg.ranks[index] = high - step;
        } else {
            reg.ranks[index] = low + gap / 2;
        }
    }
    reg.last_added = index;
}

bool string_identity_static::less( const string_identity_static &rhs ) const
{
    const string_registry &reg = get_registry();
    return reg.ranks[_index] < reg.ranks[rhs._index];
}

std::size_t string_identity_static::hash() const
{
    return get_registry().hashes[_index];
}

template<typename S>
int string_identity_static::intern( S &&s )
{
    string_registry &reg = get_registry();
    const int next_index = reg.strings.size();
    const auto &pair = reg.indices.emplace( std::forward<S>( s ), next_index );
    if( pair.second ) { // inserted
        reg.strings.push_back( &pair.first->first );
        register_interned( pair.first->first, next_index );
    }
    return pair.first->second;
}

int string_identity_static::string_id_intern( const std::string &s )
{
    return intern( s );
}

int string_identity_static::string_id_intern( std::string &s )
{
    return intern( s );
}

int string_identity_static::string_id_intern( std::string &&s )
{
    return intern( std::move( s ) );
}

const std::string &string_identity_static::get_interned_string( int index )
{
    return *get_registry().strings[index];
}

int string_identity_static::empty_interned_string()
{
    static int empty_string_id = string_id_intern( "" );
    return empty_string_id;
}
